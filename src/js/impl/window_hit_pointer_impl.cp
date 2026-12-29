// src/js/impl/window_hit_pointer_impl.cp
// Native CP implementation for window.js lines 14900-16250:
// - HTML Named Access on Window (syncNamedGlobals, __capsurf_defer_timers, setTimeout hook)
// - Window own event-handler IDL accessors, __capsurf_invalidateWindowEventHandler, reportError, window.length
// - Dedicated Worker & SharedWorker (structured clone encoding/decoding, __capsurf_worker_on_upstream)
// - WebRTC & MediaDevices & Permissions stubs (MediaStreamTrack, MediaStream, RTCPeerConnection, etc.)
// - IdleDetector & __capsurf_autofill_trigger

import { OwnedBytes, ManagedVec, ManagedStringMap } from "cap:col";
import { attachMessagePortBridge, deliverBridgedPortMessage, closeBridgedPort } from "./messaging_impl.cp";
import { recordResourceTimingForWindow } from "./performance_impl.cp";

@tls let g_next_port_bridge_id: u32 = 1;
import {
    JSRuntime,
    JS_GetRuntime,
    JSContext,
    JSValue,
    JSPropertyDescriptor,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_BOOL,
    JS_TAG_UNDEFINED,
    JS_TAG_NULL,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_GetProperty,
    JS_DefinePropertyValue,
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
    JS_SetConstructorBit,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_ToInt32,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_Throw,
    JS_NewError,
    JS_IsArray,
    JS_IsFunction,
    JS_JSONStringify,
    JS_ParseJSON,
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
    webidlDefineToStringTag,
    webidlThrowTypeError,
    webidlThrowDOMException,
} from "../webidl_runtime.cp";
import { computeActiveWindowStorageKey } from "./messaging_impl.cp";
import {
    wasmModuleCloneId,
    wasmModuleFromCloneId,
} from "./window_tail_globals_impl.cp";
import { ttRequireScriptUrl } from "./trusted_types_impl.cp";

@c {
    "quickjs.h",
    fn JS_NewAtomLen(ctx: *JSContext, str: [*]const u8, len: usize): u32;
    fn JS_ValueToAtom(ctx: *JSContext, val: JSValue): u32;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
    fn JS_GetPrototype(ctx: *JSContext, val: JSValue): JSValue;
    fn JS_IsConstructor(ctx: *JSContext, val: JSValue): bool;
    fn JS_GetTypedArrayType(ctx: *JSContext, obj: JSValue): i32;
    fn JS_GetArrayBuffer(ctx: *JSContext, psize: *usize, obj: JSValue): [*]u8!?;
    fn JS_DetachArrayBuffer(ctx: *JSContext, obj: JSValue);
}

const WHP_CFUNC_CONSTRUCTOR_OR_FUNC: i32 = 4;
const WHP_PROP_GETSET: i32 = 1 << 4;

const WHP_WINDOW_REFLECTING_ATTRS: [22][:0]const u8 = [
    "onafterprint", "onbeforeprint", "onbeforeunload", "onblur",
    "onerror", "onfocus", "onhashchange", "onlanguagechange",
    "onload", "onmessage", "onmessageerror", "onoffline",
    "ononline", "onpagehide", "onpageshow", "onpopstate",
    "onrejectionhandled", "onresize", "onscroll", "onstorage",
    "onunhandledrejection", "onunload",
];

const WHP_WINDOW_EVENT_HANDLER_NAMES: [99][:0]const u8 = [
    "onabort", "onafterprint", "onanimationcancel", "onanimationend", "onanimationiteration", "onanimationstart",
    "onauxclick", "onbeforeinput", "onbeforeprint", "onbeforeunload", "onblur", "oncancel", "oncanplay",
    "oncanplaythrough", "onchange", "onclick", "onclose", "oncontextmenu",
    "ondblclick", "ondrag", "ondragend", "ondragenter",
    "ondragleave", "ondragover", "ondragstart", "ondrop", "ondurationchange",
    "onemptied", "onended", "onerror", "onfocus", "onformdata", "ongotpointercapture",
    "onhashchange", "oninput", "oninvalid", "onkeydown", "onkeypress", "onkeyup", "onlanguagechange", "onload",
    "onloadeddata", "onloadedmetadata", "onloadstart", "onlostpointercapture",
    "onmessage", "onmessageerror", "onmousedown", "onmouseenter", "onmouseleave", "onmousemove", "onmouseout",
    "onmouseover", "onmouseup", "onoffline", "ononline", "onpagehide", "onpagereveal", "onpageshow", "onpageswap",
    "onpause", "onplay", "onplaying",
    "onpointercancel", "onpointerdown", "onpointerenter", "onpointerleave",
    "onpointermove", "onpointerout", "onpointerover", "onpointerup", "onpopstate", "onprogress",
    "onratechange", "onrejectionhandled", "onreset", "onresize", "onscroll", "onscrollend", "onseeked",
    "onseeking", "onselect", "onselectionchange", "onselectstart", "onstalled", "onstorage",
    "onsubmit", "onsuspend", "ontimeupdate", "ontoggle", "ontransitioncancel",
    "ontransitionend", "ontransitionrun", "ontransitionstart", "onunhandledrejection", "onunload",
    "onvolumechange", "onwaiting", "onwheel",
];

// ============================================================================
// Common Helpers
// ============================================================================

fn whpGetArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < argc) return unsafe { argv[idx] };
    return jsUndefined();
}

fn JS_SetProperty(ctx: *JSContext, obj: JSValue, atom: u32, val: JSValue): i32 {
    return JS_DefinePropertyValue(ctx, obj, atom, val, 7);
}

fn whpIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !jsIsNull(v);
}

fn whpSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn whpClearExc(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn whpToStr(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        whpClearExc(ctx);
        return unsafe { alloc.alloc(u8, 0) } catch "";
    }
    defer JS_FreeCString(ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    // Arena-scoped string copy owned by caller's ArenaAllocator
    const out = unsafe { alloc.alloc(u8, len) } catch return "";
    std.mem.copyForwards(u8, out, slice);
    return out;
}

fn whpToStrZ(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): [:0]u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        whpClearExc(ctx);
        return unsafe { alloc.allocSentinel(u8, 0, 0) } catch unreachable;
    }
    defer JS_FreeCString(ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    // Arena-scoped NUL-terminated string copy owned by caller's ArenaAllocator
    const out = unsafe { alloc.allocSentinel(u8, len, 0) } catch return unsafe { alloc.allocSentinel(u8, 0, 0) } catch unreachable;
    std.mem.copyForwards(u8, out, slice);
    return out;
}

fn whpLowerAscii(alloc: std.mem.Allocator, s: []const u8): []u8 {
    // Arena-scoped lowercase string copy owned by caller's ArenaAllocator
    let out = unsafe { alloc.alloc(u8, s.len) } catch return "";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = std.ascii.toLower(s[i]);
    }
    return out;
}

fn whpTrimAscii(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\r\n\x0b\x0c");
}

fn whpContains(hay: []const u8, needle: []const u8): bool {
    return std.mem.indexOf(u8, hay, needle) != null;
}

fn whpSetGlobalAll(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, global, name, JS_DupValue(ctx, val)); }
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (whpIsObj(win) && !whpSameObj(win, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, win, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, win);
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (whpIsObj(gt) && !whpSameObj(gt, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, gt);
}

fn whpSetGlobalIfUndefAll(ctx: *JSContext, global: JSValue, name: [*:0]const u8, val: JSValue) {
    const cur_g = unsafe { JS_GetPropertyStr(ctx, global, name) };
    if (jsIsUndefined(cur_g)) {
        unsafe { * = JS_SetPropertyStr(ctx, global, name, JS_DupValue(ctx, val)); }
    }
    JS_FreeValue(ctx, cur_g);

    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (whpIsObj(win) && !whpSameObj(win, global)) {
        const cur_w = unsafe { JS_GetPropertyStr(ctx, win, name) };
        if (jsIsUndefined(cur_w)) {
            unsafe { * = JS_SetPropertyStr(ctx, win, name, JS_DupValue(ctx, val)); }
        }
        JS_FreeValue(ctx, cur_w);
    }
    JS_FreeValue(ctx, win);

    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (whpIsObj(gt) && !whpSameObj(gt, global)) {
        const cur_gt = unsafe { JS_GetPropertyStr(ctx, gt, name) };
        if (jsIsUndefined(cur_gt)) {
            unsafe { * = JS_SetPropertyStr(ctx, gt, name, JS_DupValue(ctx, val)); }
        }
        JS_FreeValue(ctx, cur_gt);
    }
    JS_FreeValue(ctx, gt);
}

fn whpGetWinTarget(ctx: *JSContext, global: JSValue): JSValue {
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (whpIsObj(gt)) return gt;
    JS_FreeValue(ctx, gt);
    return JS_DupValue(ctx, global);
}

fn whpCheckGlobalThis(ctx: *JSContext, global: JSValue, this_val: JSValue): bool {
    if (jsIsUndefined(this_val) || jsIsNull(this_val)) return true;
    if (!whpIsObj(this_val)) return false;
    if (whpSameObj(this_val, global)) return true;
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    defer JS_FreeValue(ctx, win);
    if (whpIsObj(win) && whpSameObj(this_val, win)) return true;
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    if (whpIsObj(gt) && whpSameObj(this_val, gt)) return true;
    const self_v = unsafe { JS_GetPropertyStr(ctx, global, "self") };
    defer JS_FreeValue(ctx, self_v);
    if (whpIsObj(self_v) && whpSameObj(this_val, self_v)) return true;
    const win_proto = unsafe { JS_GetPropertyStr(ctx, global, "Window") };
    defer JS_FreeValue(ctx, win_proto);
    if (whpIsObj(win_proto)) {
        const proto = unsafe { JS_GetPropertyStr(ctx, win_proto, "prototype") };
        defer JS_FreeValue(ctx, proto);
        if (whpIsObj(proto) && whpSameObj(this_val, proto)) return true;
        if (JS_IsInstanceOf(ctx, this_val, win_proto) == 1) return true;
    }
    return false;
}

fn whpMarkNative(ctx: *JSContext, global: JSValue, func: JSValue, name_str: []const u8) {
    let mark_fn = unsafe { JS_GetPropertyStr(ctx, global, "markNative") };
    if (!JS_IsFunction(ctx, mark_fn)) {
        JS_FreeValue(ctx, mark_fn);
        mark_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_markNative") };
    }
    if (JS_IsFunction(ctx, mark_fn)) {
        const nv = jsNewString(ctx, name_str);
        const args: [2]JSValue = [ func, nv ];
        const res = unsafe { JS_Call(ctx, mark_fn, jsUndefined(), 2, @ptrCast(&args[0])) };
        if (jsIsException(res)) whpClearExc(ctx);
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, nv);
    }
    JS_FreeValue(ctx, mark_fn);
}

fn whpPromiseResolve(ctx: *JSContext, global: JSValue, val: JSValue): JSValue {
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const res_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
    defer JS_FreeValue(ctx, res_fn);
    if (!JS_IsFunction(ctx, res_fn)) return JS_DupValue(ctx, val);
    const args: [1]JSValue = [ val ];
    return unsafe { JS_Call(ctx, res_fn, p_ctor, 1, @ptrCast(&args[0])) };
}

fn whpPromiseReject(ctx: *JSContext, global: JSValue, err_val: JSValue): JSValue {
    const p_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, p_ctor);
    const rej_fn = unsafe { JS_GetPropertyStr(ctx, p_ctor, "reject") };
    defer JS_FreeValue(ctx, rej_fn);
    if (!JS_IsFunction(ctx, rej_fn)) return jsUndefined();
    const args: [1]JSValue = [ err_val ];
    return unsafe { JS_Call(ctx, rej_fn, p_ctor, 1, @ptrCast(&args[0])) };
}

fn whpNewDOMException(ctx: *JSContext, global: JSValue, msg: []const u8, name: []const u8): JSValue {
    const de_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, de_ctor);
    if (JS_IsFunction(ctx, de_ctor)) {
        const m_v = jsNewString(ctx, msg);
        const n_v = jsNewString(ctx, name);
        const args: [2]JSValue = [ m_v, n_v ];
        const res = unsafe { JS_CallConstructor(ctx, de_ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, m_v);
        JS_FreeValue(ctx, n_v);
        if (!jsIsException(res)) return res;
        whpClearExc(ctx);
    }
    return webidlThrowDOMException(ctx, msg, name);
}

fn whpNewInstance(ctx: *JSContext, new_target: JSValue): JSValue {
    const obj = JS_NewObject(ctx);
    if (JS_IsFunction(ctx, new_target)) {
        const proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
        if (whpIsObj(proto)) {
            * = JS_SetPrototype(ctx, obj, proto);
        }
        JS_FreeValue(ctx, proto);
    }
    return obj;
}

fn whpInheritEventTarget(ctx: *JSContext, global: JSValue, ctor: JSValue): JSValue {
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    const et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    defer JS_FreeValue(ctx, et_proto);
    const proto = JS_NewObject(ctx);
    if (whpIsObj(et_proto)) {
        * = JS_SetPrototype(ctx, proto, et_proto);
    }
    if (JS_IsFunction(ctx, et_ctor)) {
        * = JS_SetPrototype(ctx, ctor, et_ctor);
    }
    JS_SetConstructor(ctx, ctor, proto);
    return proto;
}

fn whpInheritEvent(ctx: *JSContext, global: JSValue, ctor: JSValue): JSValue {
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    const ev_proto = unsafe { JS_GetPropertyStr(ctx, ev_ctor, "prototype") };
    defer JS_FreeValue(ctx, ev_proto);
    const proto = JS_NewObject(ctx);
    if (whpIsObj(ev_proto)) {
        * = JS_SetPrototype(ctx, proto, ev_proto);
    }
    JS_SetConstructor(ctx, ctor, proto);
    return proto;
}

fn whpCallEventTargetInit(ctx: *JSContext, global: JSValue, this_obj: JSValue) {
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    if (JS_IsFunction(ctx, et_ctor)) {
        let empty: [0]JSValue = [];
        const r = unsafe { JS_Call(ctx, et_ctor, this_obj, 0, @ptrCast(&empty)) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
    }
}

fn whpCallEventInit(ctx: *JSContext, global: JSValue, this_obj: JSValue, ev_type: JSValue, ev_init: JSValue) {
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    if (JS_IsFunction(ctx, ev_ctor)) {
        const args: [2]JSValue = [ ev_type, ev_init ];
        const r = unsafe { JS_Call(ctx, ev_ctor, this_obj, 2, @ptrCast(&args[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
    }
}

fn whpNewEvent(ctx: *JSContext, global: JSValue, name: []const u8): JSValue {
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    const nv = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, nv);
    if (JS_IsFunction(ctx, ev_ctor)) {
        const args: [1]JSValue = [ nv ];
        const r = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&args[0])) };
        if (!jsIsException(r)) return r;
        whpClearExc(ctx);
    }
    const obj = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, obj, "type", JS_DupValue(ctx, nv)); }
    return obj;
}

fn whpSetTimeout0(ctx: *JSContext, global: JSValue, cb: JSValue) {
    const st = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    defer JS_FreeValue(ctx, st);
    if (JS_IsFunction(ctx, st)) {
        const args: [2]JSValue = [ cb, jsInt(0) ];
        const r = unsafe { JS_Call(ctx, st, global, 2, @ptrCast(&args[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
    }
}

fn whpEnqueueMessageTask(ctx: *JSContext, global: JSValue, task_fn: JSValue) {
    const enq = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_enqueue_message_task") };
    defer JS_FreeValue(ctx, enq);
    if (JS_IsFunction(ctx, enq)) {
        const args: [1]JSValue = [ task_fn ];
        const r = unsafe { JS_Call(ctx, enq, global, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
        return;
    }
    const prom = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, prom);
    const res_fn = unsafe { JS_GetPropertyStr(ctx, prom, "resolve") };
    defer JS_FreeValue(ctx, res_fn);
    if (JS_IsFunction(ctx, res_fn)) {
        let empty: [0]JSValue = [];
        const p = unsafe { JS_Call(ctx, res_fn, prom, 0, @ptrCast(&empty)) };
        defer JS_FreeValue(ctx, p);
        if (!jsIsException(p)) {
            const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
            defer JS_FreeValue(ctx, then_fn);
            if (JS_IsFunction(ctx, then_fn)) {
                const args: [1]JSValue = [ task_fn ];
                const r = unsafe { JS_Call(ctx, then_fn, p, 1, @ptrCast(&args[0])) };
                if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
            }
        } else {
            whpClearExc(ctx);
        }
    }
}

fn whpHasOwnPropAtom(ctx: *JSContext, obj: JSValue, atom: u32): bool {
    let desc: JSPropertyDescriptor = undefined;
    const rc = JS_GetOwnProperty(ctx, &desc, obj, atom);
    if (rc < 0) {
        whpClearExc(ctx);
        return false;
    }
    if (rc == 0) return false;
    JS_FreeValue(ctx, desc.value);
    JS_FreeValue(ctx, desc.getter);
    JS_FreeValue(ctx, desc.setter);
    return true;
}

fn whpHasOwnPropStr(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    const atom = JS_NewAtom(ctx, name);
    const ok = whpHasOwnPropAtom(ctx, obj, atom);
    JS_FreeAtom(ctx, atom);
    return ok;
}

fn whpGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) < 0) {
        whpClearExc(ctx);
        return 0;
    }
    if (n < 0) return 0;
    return @as(u32, @intCast(n));
}

fn whpIsArrayOrObject(v: JSValue): bool {
    return whpIsObj(v);
}

fn whpIsInstanceByName(ctx: *JSContext, global: JSValue, val: JSValue, ctor_name: [*:0]const u8): bool {
    if (!whpIsObj(val)) return false;
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return false;
    const rc = JS_IsInstanceOf(ctx, val, ctor);
    if (rc < 0) {
        whpClearExc(ctx);
        return false;
    }
    return rc == 1;
}

// ============================================================================
// Section 1: Named Globals Sync, Defer Timers, SetTimeout Hook,
//            Window Event Handlers, reportError, window.length
// ============================================================================

fn whpGetArrayLenAtom(ctx: *JSContext, arr: JSValue, atom_length: u32): u32 {
    const lv = JS_GetProperty(ctx, arr, atom_length);
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) < 0) {
        whpClearExc(ctx);
        return 0;
    }
    if (n < 0) return 0;
    return @as(u32, @intCast(n));
}

fn whpGetElAttrStr(ctx: *JSContext, el: JSValue, attr_name: [*:0]const u8): JSValue {
    const get_attr = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    if (JS_IsFunction(ctx, get_attr)) {
        const av = jsNewString(ctx, std.mem.span(attr_name));
        const args: [1]JSValue = [ av ];
        const res = unsafe { JS_Call(ctx, get_attr, el, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, av);
        JS_FreeValue(ctx, get_attr);
        if (jsIsException(res)) {
            whpClearExc(ctx);
            return jsNull();
        }
        return res;
    }
    JS_FreeValue(ctx, get_attr);
    return unsafe { JS_GetPropertyStr(ctx, el, attr_name) };
}

fn whpGetElIdFast(ctx: *JSContext, el: JSValue, atom_id: u32): JSValue {
    const id_v = JS_GetProperty(ctx, el, atom_id);
    if (jsIsException(id_v)) {
        whpClearExc(ctx);
        return whpGetElAttrStr(ctx, el, "id");
    }
    if (id_v.tag == JS_TAG_STRING) {
        return id_v;
    }
    JS_FreeValue(ctx, id_v);
    return whpGetElAttrStr(ctx, el, "id");
}

fn whpIsFrameLikeElFast(ctx: *JSContext, el: JSValue, atom_local_name: u32, atom_tag_name: u32, atom_content_window: u32): bool {
    let tag_v = JS_GetProperty(ctx, el, atom_local_name);
    if (jsIsUndefined(tag_v) || jsIsNull(tag_v)) {
        JS_FreeValue(ctx, tag_v);
        tag_v = JS_GetProperty(ctx, el, atom_tag_name);
    }
    defer JS_FreeValue(ctx, tag_v);
    if (tag_v.tag != JS_TAG_STRING) {
        if (jsIsException(tag_v)) whpClearExc(ctx);
        return false;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tag_v, 0);
    if (ptr == null) {
        whpClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    // Fast length reject: only "frame" (5), "embed" (5), "iframe" (6), "object" (6) can match
    if (len != 5 && len != 6) return false;
    const s = unsafe { ptr.?[0..len] };
    if (len == 6) {
        if (std.ascii.eqlIgnoreCase(s, "iframe")) return true;
        if (std.ascii.eqlIgnoreCase(s, "object")) {
            const cw = JS_GetProperty(ctx, el, atom_content_window);
            const ok = jsToBool(ctx, cw);
            JS_FreeValue(ctx, cw);
            return ok;
        }
        return false;
    }
    if (std.ascii.eqlIgnoreCase(s, "frame")) return true;
    if (std.ascii.eqlIgnoreCase(s, "embed")) {
        const cw = JS_GetProperty(ctx, el, atom_content_window);
        const ok = jsToBool(ctx, cw);
        JS_FreeValue(ctx, cw);
        return ok;
    }
    return false;
}

fn whpWalkAndCollectNamed(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    root: JSValue,
    iframes: *ManagedVec<JSValue>,
    id_keys: *ManagedVec<[]const u8>,
    id_els: *ManagedVec<JSValue>,
    id_seen: *ManagedStringMap<u8>,
) {
    if (!whpIsObj(root)) return;

    const atom_node_type = JS_NewAtom(ctx, "nodeType");
    defer JS_FreeAtom(ctx, atom_node_type);
    const atom_children = JS_NewAtom(ctx, "_children");
    defer JS_FreeAtom(ctx, atom_children);
    const atom_length = JS_NewAtom(ctx, "length");
    defer JS_FreeAtom(ctx, atom_length);
    const atom_first_child = JS_NewAtom(ctx, "firstChild");
    defer JS_FreeAtom(ctx, atom_first_child);
    const atom_next_sibling = JS_NewAtom(ctx, "nextSibling");
    defer JS_FreeAtom(ctx, atom_next_sibling);
    const atom_local_name = JS_NewAtom(ctx, "localName");
    defer JS_FreeAtom(ctx, atom_local_name);
    const atom_tag_name = JS_NewAtom(ctx, "tagName");
    defer JS_FreeAtom(ctx, atom_tag_name);
    const atom_content_window = JS_NewAtom(ctx, "contentWindow");
    defer JS_FreeAtom(ctx, atom_content_window);
    const atom_id = JS_NewAtom(ctx, "id");
    defer JS_FreeAtom(ctx, atom_id);

    let stack = ManagedVec<JSValue>.init(alloc);
    defer {
        for (item of stack.items) {
            JS_FreeValue(ctx, item);
        }
    }
    stack.push(JS_DupValue(ctx, root)) catch return;

    while (stack.items.len > 0) {
        const node = stack.pop().?;
        if (!whpIsObj(node)) {
            JS_FreeValue(ctx, node);
            continue;
        }
        const nt = JS_GetProperty(ctx, node, atom_node_type);
        let nt_i: i32 = 0;
        * = JS_ToInt32(ctx, &nt_i, nt);
        JS_FreeValue(ctx, nt);
        if (nt_i == 3 || nt_i == 8) {
            JS_FreeValue(ctx, node);
            continue;
        }
        if (nt_i == 1) {
            if (whpIsFrameLikeElFast(ctx, node, atom_local_name, atom_tag_name, atom_content_window)) {
                iframes.push(JS_DupValue(ctx, node)) catch {};
            }
            const id_v = whpGetElIdFast(ctx, node, atom_id);
            if (id_v.tag == JS_TAG_STRING) {
                let id_len: usize = 0;
                const id_ptr = JS_ToCStringLen2(ctx, &id_len, id_v, 0);
                if (id_ptr != null) {
                    if (id_len > 0) {
                        const id_slice = unsafe { id_ptr.?[0..id_len] };
                        if (!id_seen.contains(id_slice)) {
                            const id_copy = whpToStr(ctx, alloc, id_v);
                            if (id_copy.len > 0) {
                                id_seen.put(id_copy, 1) catch {};
                                id_keys.push(id_copy) catch {};
                                id_els.push(JS_DupValue(ctx, node)) catch {};
                            }
                        }
                    }
                    JS_FreeCString(ctx, id_ptr);
                } else {
                    whpClearExc(ctx);
                }
            }
            JS_FreeValue(ctx, id_v);
        }

        // Traverse children without calling Element.prototype.querySelectorAll
        const _kids = JS_GetProperty(ctx, node, atom_children);
        let used_kids_arr = false;
        if (JS_IsArray(_kids)) {
            used_kids_arr = true;
            const klen = whpGetArrayLenAtom(ctx, _kids, atom_length);
            if (klen > 0) {
                let i: i32 = @as(i32, @intCast(klen)) - 1;
                while (i >= 0) : (i -= 1) {
                    const ch = JS_GetPropertyUint32(ctx, _kids, @as(u32, @intCast(i)));
                    stack.push(ch) catch JS_FreeValue(ctx, ch);
                }
            }
        }
        JS_FreeValue(ctx, _kids);

        if (!used_kids_arr) {
            let temp = ManagedVec<JSValue>.init(alloc);
            let cur_ch = JS_GetProperty(ctx, node, atom_first_child);
            while (whpIsObj(cur_ch)) {
                temp.push(cur_ch) catch {
                    JS_FreeValue(ctx, cur_ch);
                    break;
                };
                const next = JS_GetProperty(ctx, cur_ch, atom_next_sibling);
                cur_ch = next;
            }
            JS_FreeValue(ctx, cur_ch);
            let i: isize = @as(isize, @intCast(temp.items.len)) - 1;
            while (i >= 0) : (i -= 1) {
                stack.push(temp.items[@as(usize, @intCast(i))]) catch {
                    JS_FreeValue(ctx, temp.items[@as(usize, @intCast(i))]);
                };
            }
        }

        JS_FreeValue(ctx, node);
    }
}

fn whpCountFrameLikeElements(ctx: *JSContext, alloc: std.mem.Allocator, root: JSValue): i32 {
    if (!whpIsObj(root)) return 0;

    const atom_node_type = JS_NewAtom(ctx, "nodeType");
    defer JS_FreeAtom(ctx, atom_node_type);
    const atom_children = JS_NewAtom(ctx, "_children");
    defer JS_FreeAtom(ctx, atom_children);
    const atom_length = JS_NewAtom(ctx, "length");
    defer JS_FreeAtom(ctx, atom_length);
    const atom_first_child = JS_NewAtom(ctx, "firstChild");
    defer JS_FreeAtom(ctx, atom_first_child);
    const atom_next_sibling = JS_NewAtom(ctx, "nextSibling");
    defer JS_FreeAtom(ctx, atom_next_sibling);
    const atom_local_name = JS_NewAtom(ctx, "localName");
    defer JS_FreeAtom(ctx, atom_local_name);
    const atom_tag_name = JS_NewAtom(ctx, "tagName");
    defer JS_FreeAtom(ctx, atom_tag_name);
    const atom_content_window = JS_NewAtom(ctx, "contentWindow");
    defer JS_FreeAtom(ctx, atom_content_window);

    let stack = ManagedVec<JSValue>.init(alloc);
    defer {
        for (item of stack.items) {
            JS_FreeValue(ctx, item);
        }
    }
    stack.push(JS_DupValue(ctx, root)) catch return 0;

    let cnt: i32 = 0;
    while (stack.items.len > 0) {
        const node = stack.pop().?;
        if (!whpIsObj(node)) {
            JS_FreeValue(ctx, node);
            continue;
        }
        const nt = JS_GetProperty(ctx, node, atom_node_type);
        let nt_i: i32 = 0;
        * = JS_ToInt32(ctx, &nt_i, nt);
        JS_FreeValue(ctx, nt);
        if (nt_i == 3 || nt_i == 8) {
            JS_FreeValue(ctx, node);
            continue;
        }
        if (nt_i == 1 && whpIsFrameLikeElFast(ctx, node, atom_local_name, atom_tag_name, atom_content_window)) {
            cnt += 1;
        }

        const _kids = JS_GetProperty(ctx, node, atom_children);
        let used_kids_arr = false;
        if (JS_IsArray(_kids)) {
            used_kids_arr = true;
            const klen = whpGetArrayLenAtom(ctx, _kids, atom_length);
            if (klen > 0) {
                let i: i32 = @as(i32, @intCast(klen)) - 1;
                while (i >= 0) : (i -= 1) {
                    const ch = JS_GetPropertyUint32(ctx, _kids, @as(u32, @intCast(i)));
                    stack.push(ch) catch JS_FreeValue(ctx, ch);
                }
            }
        }
        JS_FreeValue(ctx, _kids);

        if (!used_kids_arr) {
            let temp = ManagedVec<JSValue>.init(alloc);
            let cur_ch = JS_GetProperty(ctx, node, atom_first_child);
            while (whpIsObj(cur_ch)) {
                temp.push(cur_ch) catch {
                    JS_FreeValue(ctx, cur_ch);
                    break;
                };
                const next = JS_GetProperty(ctx, cur_ch, atom_next_sibling);
                cur_ch = next;
            }
            JS_FreeValue(ctx, cur_ch);
            let i: isize = @as(isize, @intCast(temp.items.len)) - 1;
            while (i >= 0) : (i -= 1) {
                stack.push(temp.items[@as(usize, @intCast(i))]) catch {
                    JS_FreeValue(ctx, temp.items[@as(usize, @intCast(i))]);
                };
            }
        }

        JS_FreeValue(ctx, node);
    }
    return cnt;
}

// func_data[0] = state { in_sync: bool, resolvers: {}, getters: {}, win_target: obj }
// func_data[1] = key string (for getter/setter)
fn whpIsCanonicalIndexVal(ctx: *JSContext, key_val: JSValue): bool {
    if (key_val.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, key_val, 0);
    if (ptr == null) {
        whpClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return false;
    const s = unsafe { ptr.?[0..len] };
    if (s.len > 1 && s[0] == '0') return false;
    for (ch of s) {
        if (ch < '0' || ch > '9') return false;
    }
    return true;
}

@c fn whpNamedGetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const state = unsafe { func_data[0] };
    const key_val = unsafe { func_data[1] };
    if (whpIsCanonicalIndexVal(ctx, key_val)) {
        * = whpSyncNamedGlobalsImpl(ctx, state);
    }
    const resolvers = unsafe { JS_GetPropertyStr(ctx, state, "resolvers") };
    defer JS_FreeValue(ctx, resolvers);
    const atom = JS_ValueToAtom(ctx, key_val);
    defer JS_FreeAtom(ctx, atom);
    const resolver = JS_GetProperty(ctx, resolvers, atom);
    defer JS_FreeValue(ctx, resolver);
    if (!JS_IsFunction(ctx, resolver)) return jsUndefined();
    let empty: [0]JSValue = [];
    return unsafe { JS_Call(ctx, resolver, jsUndefined(), 0, @ptrCast(&empty)) };
}

@c fn whpNamedSetterFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const key_val = unsafe { func_data[1] };
    const v = whpGetArg(argc, argv, 0);

    const atom = JS_ValueToAtom(ctx, key_val);
    defer JS_FreeAtom(ctx, atom);

    const getters = unsafe { JS_GetPropertyStr(ctx, state, "getters") };
    defer JS_FreeValue(ctx, getters);
    * = JS_DeleteProperty(ctx, getters, atom, 0);

    const resolvers = unsafe { JS_GetPropertyStr(ctx, state, "resolvers") };
    defer JS_FreeValue(ctx, resolvers);
    * = JS_DeleteProperty(ctx, resolvers, atom, 0);

    const win_target = unsafe { JS_GetPropertyStr(ctx, state, "win_target") };
    defer JS_FreeValue(ctx, win_target);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let key_len: usize = 0;
    const key_ptr = JS_ToCStringLen2(ctx, &key_len, key_val, 0);
    if (key_ptr == null) {
        whpClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeCString(ctx, key_ptr);

    unsafe {
        * = JS_DefinePropertyValueStr(ctx, win_target, key_ptr.?, JS_DupValue(ctx, v), JS_PROP_C_W_E);
    }
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (whpIsObj(win) && !whpSameObj(win, win_target)) {
        unsafe {
            * = JS_DefinePropertyValueStr(ctx, win, key_ptr.?, JS_DupValue(ctx, v), JS_PROP_C_W_E);
        }
    }
    JS_FreeValue(ctx, win);
    return jsUndefined();
}

@c fn whpFrameContentWinResolver(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const frame = unsafe { func_data[0] };
    return unsafe { JS_GetPropertyStr(ctx, frame, "contentWindow") };
}

@c fn whpElementIdentityResolver(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    return JS_DupValue(ctx, unsafe { func_data[0] });
}

fn whpDeleteIfManagedGetter(ctx: *JSContext, target: JSValue, atom: u32, our_getter: JSValue) {
    let desc: JSPropertyDescriptor = undefined;
    const rc = JS_GetOwnProperty(ctx, &desc, target, atom);
    if (rc <= 0) {
        if (rc < 0) whpClearExc(ctx);
        return;
    }
    const is_ours = (desc.flags & WHP_PROP_GETSET) != 0 &&
        whpSameObj(desc.getter, our_getter) &&
        (desc.flags & JS_PROP_CONFIGURABLE) != 0;
    JS_FreeValue(ctx, desc.value);
    JS_FreeValue(ctx, desc.getter);
    JS_FreeValue(ctx, desc.setter);
    if (is_ours) {
        if (JS_DeleteProperty(ctx, target, atom, 0) < 0) whpClearExc(ctx);
    }
}

fn whpSyncNamedGlobalsImpl(ctx: *JSContext, state: JSValue): i32 {
    const in_sync = unsafe { JS_GetPropertyStr(ctx, state, "in_sync") };
    const is_in_sync = jsToBool(ctx, in_sync);
    JS_FreeValue(ctx, in_sync);
    if (is_in_sync) return -1;

    const win_target = unsafe { JS_GetPropertyStr(ctx, state, "win_target") };
    defer JS_FreeValue(ctx, win_target);
    const doc = unsafe { JS_GetPropertyStr(ctx, win_target, "document") };
    defer JS_FreeValue(ctx, doc);
    if (!whpIsObj(doc)) return 0;
    // Do not wipe top-level window indexed/named globals when globalThis.document
    // is temporarily shadowed by an iframe's document (e.g. during withIframeGlobals).
    const iframe_el = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
    const is_iframe_doc = whpIsObj(iframe_el);
    JS_FreeValue(ctx, iframe_el);
    if (is_iframe_doc) return -1;
    const doc_el = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
    defer JS_FreeValue(ctx, doc_el);
    if (!whpIsObj(doc_el)) return 0;

    unsafe { * = JS_SetPropertyStr(ctx, state, "in_sync", jsBool(true)); }
    defer { unsafe { * = JS_SetPropertyStr(ctx, state, "in_sync", jsBool(false)); } }

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    let iframes = ManagedVec<JSValue>.init(alloc);
    defer {
        for (el of iframes.items) {
            JS_FreeValue(ctx, el);
        }
    }

    let id_keys = ManagedVec<[]const u8>.init(alloc);
    let id_els = ManagedVec<JSValue>.init(alloc);
    defer {
        for (el of id_els.items) {
            JS_FreeValue(ctx, el);
        }
    }
    let id_seen = ManagedStringMap<u8>.init(alloc);

    whpWalkAndCollectNamed(ctx, alloc, doc_el, &iframes, &id_keys, &id_els, &id_seen);

    if (iframes.items.len == 0 && id_keys.items.len == 0) {
        const hm_v = unsafe { JS_GetPropertyStr(ctx, state, "has_managed") };
        const has_managed = jsToBool(ctx, hm_v);
        JS_FreeValue(ctx, hm_v);
        if (!has_managed) {
            unsafe { * = JS_SetPropertyStr(ctx, state, "last_iframe_count", jsInt(0)); }
            return 0;
        }
    }

    let next_keys = ManagedVec<[]const u8>.init(alloc);
    let next_resolvers = ManagedVec<JSValue>.init(alloc);
    let next_seen = ManagedStringMap<u8>.init(alloc);
    defer {
        for (rv of next_resolvers.items) {
            JS_FreeValue(ctx, rv);
        }
    }

    // 1. Child browsing contexts: register all canonical indices first, then frame names
    let i: usize = 0;
    while (i < iframes.items.len) : (i += 1) {
        const frame = iframes.items[i];
        const idx_key = std.fmt.allocPrint(alloc, "{d}", .{i}) catch continue;
        if (!next_seen.contains(idx_key)) {
            let fdata: [1]JSValue = [ frame ];
            const rfn = unsafe { JS_NewCFunctionData2(ctx, whpFrameContentWinResolver, "", 0, 0, 1, @ptrCast(&fdata[0])) };
            next_seen.put(idx_key, 1) catch {
                JS_FreeValue(ctx, rfn);
                continue;
            };
            next_keys.push(idx_key) catch {};
            next_resolvers.push(rfn) catch {};
        }
    }

    i = 0;
    while (i < iframes.items.len) : (i += 1) {
        const frame = iframes.items[i];
        const fname_v = whpGetElAttrStr(ctx, frame, "name");
        if (fname_v.tag == JS_TAG_STRING) {
            const fname_s = whpToStr(ctx, alloc, fname_v);
            if (fname_s.len > 0 && !next_seen.contains(fname_s)) {
                let fdata: [1]JSValue = [ frame ];
                const rfn = unsafe { JS_NewCFunctionData2(ctx, whpFrameContentWinResolver, "", 0, 0, 1, @ptrCast(&fdata[0])) };
                next_seen.put(fname_s, 1) catch {
                    JS_FreeValue(ctx, rfn);
                    JS_FreeValue(ctx, fname_v);
                    continue;
                };
                next_keys.push(fname_s) catch {};
                next_resolvers.push(rfn) catch {};
            }
        }
        JS_FreeValue(ctx, fname_v);
    }

    // 2. Connected element IDs
    let id_i: usize = 0;
    while (id_i < id_keys.items.len) : (id_i += 1) {
        const id_k = id_keys.items[id_i];
        if (!next_seen.contains(id_k)) {
            let fdata: [1]JSValue = [ id_els.items[id_i] ];
            const rfn = unsafe { JS_NewCFunctionData2(ctx, whpElementIdentityResolver, "", 0, 0, 1, @ptrCast(&fdata[0])) };
            next_seen.put(id_k, 1) catch {
                JS_FreeValue(ctx, rfn);
                continue;
            };
            next_keys.push(id_k) catch {};
            next_resolvers.push(rfn) catch {};
        }
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    defer JS_FreeValue(ctx, win);
    const has_separate_win = whpIsObj(win) && !whpSameObj(win, win_target);

    const getters = unsafe { JS_GetPropertyStr(ctx, state, "getters") };
    defer JS_FreeValue(ctx, getters);
    const resolvers = unsafe { JS_GetPropertyStr(ctx, state, "resolvers") };
    defer JS_FreeValue(ctx, resolvers);

    // 3. Remove stale managed properties
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
    defer JS_FreeValue(ctx, keys_fn);
    if (JS_IsFunction(ctx, keys_fn)) {
        const kargs: [1]JSValue = [ getters ];
        const cur_keys = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
        if (!jsIsException(cur_keys)) {
            const klen = whpGetArrayLen(ctx, cur_keys);
            let ki: u32 = 0;
            while (ki < klen) : (ki += 1) {
                const kv = JS_GetPropertyUint32(ctx, cur_keys, ki);
                const ks = whpToStr(ctx, alloc, kv);
                if (!next_seen.contains(ks)) {
                    const atom = JS_ValueToAtom(ctx, kv);
                    const our_getter = JS_GetProperty(ctx, getters, atom);
                    whpDeleteIfManagedGetter(ctx, win_target, atom, our_getter);
                    if (has_separate_win) {
                        whpDeleteIfManagedGetter(ctx, win, atom, our_getter);
                    }
                    JS_FreeValue(ctx, our_getter);
                    * = JS_DeleteProperty(ctx, getters, atom, 0);
                    * = JS_DeleteProperty(ctx, resolvers, atom, 0);
                    JS_FreeAtom(ctx, atom);
                }
                JS_FreeValue(ctx, kv);
            }
        } else {
            whpClearExc(ctx);
        }
        JS_FreeValue(ctx, cur_keys);
    }

    // 4. Install or update active named globals
    let nk_i: usize = 0;
    while (nk_i < next_keys.items.len) : (nk_i += 1) {
        const key_s = next_keys.items[nk_i];
        const resolver = next_resolvers.items[nk_i];
        const atom = unsafe { JS_NewAtomLen(ctx, key_s.ptr, key_s.len) };
        * = JS_SetProperty(ctx, resolvers, atom, JS_DupValue(ctx, resolver));

        const need_target = !whpHasOwnPropAtom(ctx, win_target, atom);
        const need_win = has_separate_win && !whpHasOwnPropAtom(ctx, win, atom);
        if (need_target || need_win) {
            const kv = jsNewString(ctx, key_s);
            let fdata: [2]JSValue = [ state, kv ];
            const getter = unsafe { JS_NewCFunctionData2(ctx, whpNamedGetterFn, "", 0, 0, 2, @ptrCast(&fdata[0])) };
            const setter = unsafe { JS_NewCFunctionData2(ctx, whpNamedSetterFn, "", 1, 0, 2, @ptrCast(&fdata[0])) };
            JS_FreeValue(ctx, kv);

            if (need_target) {
                const rc1 = JS_DefinePropertyGetSet(ctx, win_target, atom, JS_DupValue(ctx, getter), JS_DupValue(ctx, setter), JS_PROP_CONFIGURABLE);
                if (rc1 < 0) whpClearExc(ctx);
            }
            if (need_win) {
                const rc2 = JS_DefinePropertyGetSet(ctx, win, atom, JS_DupValue(ctx, getter), JS_DupValue(ctx, setter), JS_PROP_CONFIGURABLE);
                if (rc2 < 0) whpClearExc(ctx);
            }
            * = JS_SetProperty(ctx, getters, atom, getter);
            JS_FreeValue(ctx, setter);
        }
        JS_FreeAtom(ctx, atom);
    }

    const last_cnt = @as(i32, @intCast(iframes.items.len));
    unsafe {
        * = JS_SetPropertyStr(ctx, state, "has_managed", jsBool(next_keys.items.len > 0));
        * = JS_SetPropertyStr(ctx, state, "last_iframe_count", jsInt(last_cnt));
    }
    return last_cnt;
}

@c fn whpSyncNamedGlobalsFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const state = unsafe { func_data[0] };
    * = whpSyncNamedGlobalsImpl(ctx, state);
    return jsUndefined();
}

@c fn whpDeferTimersGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const state = unsafe { func_data[0] };
    return unsafe { JS_GetPropertyStr(ctx, state, "defer_timers") };
}

@c fn whpDeferTimersSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const sync_fn = unsafe { func_data[1] };
    const v = whpGetArg(argc, argv, 0);
    unsafe { * = JS_SetPropertyStr(ctx, state, "defer_timers", jsBool(jsToBool(ctx, v))); }
    let empty: [0]JSValue = [];
    const r = unsafe { JS_Call(ctx, sync_fn, jsUndefined(), 0, @ptrCast(&empty)) };
    if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
    return jsUndefined();
}

@c fn whpSetTimeoutGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const state = unsafe { func_data[0] };
    return unsafe { JS_GetPropertyStr(ctx, state, "set_timeout_val") };
}

@c fn whpSetTimeoutSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const state = unsafe { func_data[0] };
    const v = whpGetArg(argc, argv, 0);
    if (JS_IsFunction(ctx, v)) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);

        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        defer arena.deinit();
        const alloc = arena.allocator();

        const nv = unsafe { JS_GetPropertyStr(ctx, v, "name") };
        const nstr = whpToStr(ctx, alloc, nv);
        JS_FreeValue(ctx, nv);

        let is_wrapped = std.mem.eql(u8, nstr, "wrappedSetTimeout");
        if (!is_wrapped) {
            const fn_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Function") };
            const fn_proto = unsafe { JS_GetPropertyStr(ctx, fn_ctor, "prototype") };
            const fn_ts = unsafe { JS_GetPropertyStr(ctx, fn_proto, "toString") };
            if (JS_IsFunction(ctx, fn_ts)) {
                let empty: [0]JSValue = [];
                const src_v = unsafe { JS_Call(ctx, fn_ts, v, 0, @ptrCast(&empty)) };
                if (!jsIsException(src_v)) {
                    const src_s = whpToStr(ctx, alloc, src_v);
                    if (whpContains(src_s, "__capsurf_defer_timers")) is_wrapped = true;
                } else {
                    whpClearExc(ctx);
                }
                JS_FreeValue(ctx, src_v);
            }
            JS_FreeValue(ctx, fn_ts);
            JS_FreeValue(ctx, fn_proto);
            JS_FreeValue(ctx, fn_ctor);
        }
        if (is_wrapped) {
            whpMarkNative(ctx, global, v, "setTimeout");
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, state, "set_timeout_val", JS_DupValue(ctx, v)); }
    return jsUndefined();
}

@c fn whpInvalidateWinHandlerFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const handlers = unsafe { func_data[0] };
    const prop = whpGetArg(argc, argv, 0);
    const atom = JS_ValueToAtom(ctx, prop);
    * = JS_DeleteProperty(ctx, handlers, atom, 0);
    JS_FreeAtom(ctx, atom);
    return jsUndefined();
}

fn whpParseStackLoc(ctx: *JSContext, alloc: std.mem.Allocator, stack_val: JSValue, skip_eval: bool, out_file: *[]const u8, out_line: *i32, out_col: *i32): bool {
    if (stack_val.tag != JS_TAG_STRING) return false;
    const stack_s = whpToStr(ctx, alloc, stack_val);
    let it = std.mem.splitScalar(u8, stack_s, '\n');
    while (line_raw := it.next()) {
        const line = whpTrimAscii(line_raw);
        if (line.len == 0) continue;

        // Parse trailing "...(<file>:<line>:<col>)" or "...at <file>:<line>:<col>"
        let body: []const u8 = "";
        if (std.mem.endsWith(u8, line, ")")) {
            if (lp := std.mem.lastIndexOfScalar(u8, line, '(')) {
                body = line[lp + 1 .. line.len - 1];
            }
        } else if (at_pos := std.mem.indexOf(u8, line, "at ")) {
            body = whpTrimAscii(line[at_pos + 3 ..]);
        }
        if (body.len == 0) continue;

        const c2 = std.mem.lastIndexOfScalar(u8, body, ':') orelse continue;
        const col_s = body[c2 + 1 ..];
        const rest1 = body[0..c2];
        const c1 = std.mem.lastIndexOfScalar(u8, rest1, ':') orelse continue;
        const line_s = rest1[c1 + 1 ..];
        const fname = rest1[0..c1];
        if (fname.len == 0) continue;

        const ln = std.fmt.parseInt(i32, line_s, 10) catch continue;
        const cn = std.fmt.parseInt(i32, col_s, 10) catch continue;
        if (skip_eval && (std.mem.eql(u8, fname, "<eval>") || std.mem.eql(u8, fname, "<input>"))) {
            continue;
        }
        out_file.* = fname;
        out_line.* = ln;
        out_col.* = cn;
        return true;
    }
    return false;
}

@tls let whp_in_report_error: bool = false;

@c fn whpReportErrorFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'reportError': 1 argument required, but only 0 present.");
    }
    if (whp_in_report_error) return jsUndefined();
    whp_in_report_error = true;
    defer whp_in_report_error = false;
    const e_arg = unsafe { argv[0] };
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (!whpIsObj(win)) {
        JS_FreeValue(ctx, win);
        win = JS_DupValue(ctx, global);
    }
    defer JS_FreeValue(ctx, win);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    let msg_val = jsUndefined();
    if (whpIsObj(e_arg)) {
        const has_msg = unsafe { JS_GetPropertyStr(ctx, e_arg, "message") };
        if (!jsIsUndefined(has_msg)) {
            msg_val = has_msg;
        } else {
            JS_FreeValue(ctx, has_msg);
            msg_val = JS_DupValue(ctx, e_arg);
        }
    } else {
        msg_val = JS_DupValue(ctx, e_arg);
    }
    const msg_s = whpToStr(ctx, alloc, msg_val);
    JS_FreeValue(ctx, msg_val);
    const final_msg = if (msg_s.len == 0 && whpIsObj(e_arg)) "Error" else msg_s;

    let filename_s: []const u8 = "";
    let lineno: i32 = 0;
    let colno: i32 = 0;

    if (whpIsObj(e_arg)) {
        const fn_v = unsafe { JS_GetPropertyStr(ctx, e_arg, "fileName") };
        if (jsToBool(ctx, fn_v)) {
            filename_s = whpToStr(ctx, alloc, fn_v);
        }
        JS_FreeValue(ctx, fn_v);

        const ln_v = unsafe { JS_GetPropertyStr(ctx, e_arg, "lineNumber") };
        if (!jsIsUndefined(ln_v) && !jsIsNull(ln_v)) {
            * = JS_ToInt32(ctx, &lineno, ln_v);
        }
        JS_FreeValue(ctx, ln_v);

        const cn_v = unsafe { JS_GetPropertyStr(ctx, e_arg, "columnNumber") };
        if (!jsIsUndefined(cn_v) && !jsIsNull(cn_v)) {
            * = JS_ToInt32(ctx, &colno, cn_v);
        }
        JS_FreeValue(ctx, cn_v);
    }

    if (filename_s.len == 0 || lineno == 0) {
        let loc_file: []const u8 = "";
        let loc_line: i32 = 0;
        let loc_col: i32 = 0;
        let found = false;

        if (whpIsObj(e_arg)) {
            const st_v = unsafe { JS_GetPropertyStr(ctx, e_arg, "stack") };
            if (st_v.tag == JS_TAG_STRING) {
                found = whpParseStackLoc(ctx, alloc, st_v, false, &loc_file, &loc_line, &loc_col);
            }
            JS_FreeValue(ctx, st_v);
        }
        if (!found) {
            const tmp_err = JS_NewError(ctx);
            const st_v = unsafe { JS_GetPropertyStr(ctx, tmp_err, "stack") };
            found = whpParseStackLoc(ctx, alloc, st_v, true, &loc_file, &loc_line, &loc_col);
            JS_FreeValue(ctx, st_v);
            JS_FreeValue(ctx, tmp_err);
        }
        if (found) {
            if (filename_s.len == 0) filename_s = loc_file;
            if (lineno == 0) lineno = loc_line;
            if (colno == 0) colno = loc_col;
        }
    }

    const disp_fn = unsafe { JS_GetPropertyStr(ctx, win, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp_fn);
    const ee_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ErrorEvent") };
    defer JS_FreeValue(ctx, ee_ctor);
    if (JS_IsFunction(ctx, disp_fn) && JS_IsFunction(ctx, ee_ctor)) {
        const init_obj = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "message", jsNewString(ctx, final_msg));
            * = JS_SetPropertyStr(ctx, init_obj, "filename", jsNewString(ctx, filename_s));
            * = JS_SetPropertyStr(ctx, init_obj, "lineno", jsInt(lineno));
            * = JS_SetPropertyStr(ctx, init_obj, "colno", jsInt(colno));
            * = JS_SetPropertyStr(ctx, init_obj, "error", JS_DupValue(ctx, e_arg));
            * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
            * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false));
        }
        const ev_type = jsNewString(ctx, "error");
        const cargs: [2]JSValue = [ ev_type, init_obj ];
        const err_evt = unsafe { JS_CallConstructor(ctx, ee_ctor, 2, @ptrCast(&cargs[0])) };
        JS_FreeValue(ctx, ev_type);
        JS_FreeValue(ctx, init_obj);
        if (!jsIsException(err_evt)) {
            let saved_global_ev = unsafe { JS_GetPropertyStr(ctx, global, "_currentEvent") };
            if (jsIsException(saved_global_ev)) {
                whpClearExc(ctx);
                saved_global_ev = jsUndefined();
            }
            const same_win_global = whpSameObj(win, global);
            let saved_win_ev = if (!same_win_global) unsafe { JS_GetPropertyStr(ctx, win, "event") } else jsUndefined();
            if (jsIsException(saved_win_ev)) {
                whpClearExc(ctx);
                saved_win_ev = jsUndefined();
            }
            defer {
                if (unsafe { JS_SetPropertyStr(ctx, global, "_currentEvent", saved_global_ev) } < 0) whpClearExc(ctx);
                if (!same_win_global) {
                    if (unsafe { JS_SetPropertyStr(ctx, win, "event", saved_win_ev) } < 0) whpClearExc(ctx);
                } else {
                    JS_FreeValue(ctx, saved_win_ev);
                }
            }
            const dargs: [1]JSValue = [ err_evt ];
            const dr = unsafe { JS_Call(ctx, disp_fn, win, 1, @ptrCast(&dargs[0])) };
            if (jsIsException(dr)) whpClearExc(ctx) else JS_FreeValue(ctx, dr);
            JS_FreeValue(ctx, err_evt);
        } else {
            whpClearExc(ctx);
        }
    }

    return jsUndefined();
}

@c fn whpWindowLengthGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const win_target = unsafe { func_data[0] };
    const state = unsafe { func_data[1] };
    const synced_cnt = whpSyncNamedGlobalsImpl(ctx, state);
    if (synced_cnt >= 0) return jsInt(synced_cnt);
    const doc = unsafe { JS_GetPropertyStr(ctx, win_target, "document") };
    defer JS_FreeValue(ctx, doc);
    if (!whpIsObj(doc)) return jsInt(0);
    const iframe_el = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
    const is_iframe_doc = whpIsObj(iframe_el);
    JS_FreeValue(ctx, iframe_el);
    if (is_iframe_doc) {
        const lc_v = unsafe { JS_GetPropertyStr(ctx, state, "last_iframe_count") };
        defer JS_FreeValue(ctx, lc_v);
        if (lc_v.tag == JS_TAG_INT) return JS_DupValue(ctx, lc_v);
    }
    const doc_el = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
    defer JS_FreeValue(ctx, doc_el);
    if (!whpIsObj(doc_el)) return jsInt(0);

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const cnt = whpCountFrameLikeElements(ctx, alloc, doc_el);
    return jsInt(cnt);
}

fn whpIsReflectingAttr(prop: []const u8): bool {
    for (name of WHP_WINDOW_REFLECTING_ATTRS) {
        if (std.mem.eql(u8, prop, name)) return true;
    }
    return false;
}

fn whpIsLenientEventHandler(ctx: *JSContext, prop_val: JSValue): bool {
    let plen: usize = 0;
    const cstr = unsafe { JS_ToCStringLen2(ctx, &plen, prop_val, 0) };
    if (cstr == null) {
        whpClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr.?[0..plen] };
    return std.mem.eql(u8, s, "onmouseenter") || std.mem.eql(u8, s, "onmouseleave");
}

// func_data[0] = handlers_map, func_data[1] = prop_str
@c fn whpEventHandlerGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!whpCheckGlobalThis(ctx, global, this_val)) {
        if (whpIsLenientEventHandler(ctx, unsafe { func_data[1] })) return jsUndefined();
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }

    const handlers = unsafe { func_data[0] };
    const prop_val = unsafe { func_data[1] };
    const atom = JS_ValueToAtom(ctx, prop_val);
    defer JS_FreeAtom(ctx, atom);

    if (whpHasOwnPropAtom(ctx, handlers, atom)) {
        return JS_GetProperty(ctx, handlers, atom);
    }

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop_s = whpToStr(ctx, alloc, prop_val);

    if (whpIsReflectingAttr(prop_s)) {
        const allow = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_allow_inline_handlers") };
        const allowed = allow.tag != JS_TAG_BOOL || jsToBool(ctx, allow);
        JS_FreeValue(ctx, allow);
        if (allowed) {
            const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
            defer JS_FreeValue(ctx, doc);
            const body = if (whpIsObj(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "body") } else jsNull();
            defer JS_FreeValue(ctx, body);
            if (whpIsObj(body)) {
                const prop_z = whpToStrZ(ctx, alloc, prop_val);
                const attr_v = whpGetElAttrStr(ctx, body, prop_z.ptr);
                if (attr_v.tag == JS_TAG_STRING) {
                    const fn_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Function") };
                    defer JS_FreeValue(ctx, fn_ctor);
                    if (JS_IsFunction(ctx, fn_ctor)) {
                        let compiled = jsUndefined();
                        if (std.mem.eql(u8, prop_s, "onerror")) {
                            const a0 = jsNewString(ctx, "event");
                            const a1 = jsNewString(ctx, "source");
                            const a2 = jsNewString(ctx, "lineno");
                            const a3 = jsNewString(ctx, "colno");
                            const a4 = jsNewString(ctx, "error");
                            const fargs: [6]JSValue = [ a0, a1, a2, a3, a4, attr_v ];
                            compiled = unsafe { JS_CallConstructor(ctx, fn_ctor, 6, @ptrCast(&fargs[0])) };
                            JS_FreeValue(ctx, a0);
                            JS_FreeValue(ctx, a1);
                            JS_FreeValue(ctx, a2);
                            JS_FreeValue(ctx, a3);
                            JS_FreeValue(ctx, a4);
                        } else {
                            const a0 = jsNewString(ctx, "event");
                            const fargs: [2]JSValue = [ a0, attr_v ];
                            compiled = unsafe { JS_CallConstructor(ctx, fn_ctor, 2, @ptrCast(&fargs[0])) };
                            JS_FreeValue(ctx, a0);
                        }
                        if (!jsIsException(compiled)) {
                            * = JS_SetProperty(ctx, handlers, atom, JS_DupValue(ctx, compiled));
                            JS_FreeValue(ctx, attr_v);
                            return compiled;
                        }
                        whpClearExc(ctx);
                        JS_FreeValue(ctx, compiled);
                    }
                }
                JS_FreeValue(ctx, attr_v);
            }
        }
    }

    return jsNull();
}

@c fn whpEventHandlerSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!whpCheckGlobalThis(ctx, global, this_val)) {
        if (whpIsLenientEventHandler(ctx, unsafe { func_data[1] })) return jsUndefined();
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }

    const handlers = unsafe { func_data[0] };
    const prop_val = unsafe { func_data[1] };
    const v = whpGetArg(argc, argv, 0);
    const val = if (v.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, v)) JS_DupValue(ctx, v) else jsNull();

    const atom = JS_ValueToAtom(ctx, prop_val);
    * = JS_SetProperty(ctx, handlers, atom, JS_DupValue(ctx, val));
    JS_FreeAtom(ctx, atom);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop_s = whpToStr(ctx, alloc, prop_val);
    if (!std.mem.eql(u8, prop_s, "onerror") && prop_s.len > 2) {
        const set_slot = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_setEventHandlerSlot") };
        if (JS_IsFunction(ctx, set_slot)) {
            const ev_name = jsNewString(ctx, prop_s[2..]);
            const sargs: [3]JSValue = [ this_val, ev_name, val ];
            const r = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&sargs[0])) };
            if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);

            if (!whpSameObj(global, this_val)) {
                const gargs: [3]JSValue = [ global, ev_name, val ];
                const rg = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&gargs[0])) };
                if (jsIsException(rg)) whpClearExc(ctx) else JS_FreeValue(ctx, rg);
            }
            const win_v = unsafe { JS_GetPropertyStr(ctx, global, "window") };
            if (whpIsObj(win_v) && !whpSameObj(win_v, this_val) && !whpSameObj(win_v, global)) {
                const wargs: [3]JSValue = [ win_v, ev_name, val ];
                const rw = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&wargs[0])) };
                if (jsIsException(rw)) whpClearExc(ctx) else JS_FreeValue(ctx, rw);
            }
            JS_FreeValue(ctx, win_v);

            const gt_v = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
            if (whpIsObj(gt_v) && !whpSameObj(gt_v, this_val) && !whpSameObj(gt_v, global)) {
                const gtargs: [3]JSValue = [ gt_v, ev_name, val ];
                const rgt = unsafe { JS_Call(ctx, set_slot, global, 3, @ptrCast(&gtargs[0])) };
                if (jsIsException(rgt)) whpClearExc(ctx) else JS_FreeValue(ctx, rgt);
            }
            JS_FreeValue(ctx, gt_v);

            JS_FreeValue(ctx, ev_name);
        }
        JS_FreeValue(ctx, set_slot);
    }

    JS_FreeValue(ctx, val);
    return jsUndefined();
}

fn installNamedGlobalsAndHandlers(ctx: *JSContext, global: JSValue) {
    const win_target = whpGetWinTarget(ctx, global);
    defer JS_FreeValue(ctx, win_target);

    const state = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, state);
    const cur_dt = unsafe { JS_GetPropertyStr(ctx, win_target, "__capsurf_defer_timers") };
    const cur_st = unsafe { JS_GetPropertyStr(ctx, win_target, "setTimeout") };
    unsafe {
        * = JS_SetPropertyStr(ctx, state, "in_sync", jsBool(false));
        * = JS_SetPropertyStr(ctx, state, "resolvers", JS_NewObject(ctx));
        * = JS_SetPropertyStr(ctx, state, "getters", JS_NewObject(ctx));
        * = JS_SetPropertyStr(ctx, state, "win_target", JS_DupValue(ctx, win_target));
        * = JS_SetPropertyStr(ctx, state, "defer_timers", jsBool(jsToBool(ctx, cur_dt)));
        * = JS_SetPropertyStr(ctx, state, "set_timeout_val", cur_st);
        * = JS_SetPropertyStr(ctx, state, "has_managed", jsBool(false));
    }
    JS_FreeValue(ctx, cur_dt);

    let sync_data: [1]JSValue = [ state ];
    const sync_fn = unsafe { JS_NewCFunctionData2(ctx, whpSyncNamedGlobalsFn, "syncNamedGlobals", 0, 0, 1, @ptrCast(&sync_data[0])) };
    defer JS_FreeValue(ctx, sync_fn);
    whpSetGlobalAll(ctx, global, "__capsurf_syncNamedGlobals", sync_fn);

    // __capsurf_defer_timers hook
    {
        const dt_get = unsafe { JS_NewCFunctionData2(ctx, whpDeferTimersGet, "", 0, 0, 1, @ptrCast(&sync_data[0])) };
        let dt_set_data: [2]JSValue = [ state, sync_fn ];
        const dt_set = unsafe { JS_NewCFunctionData2(ctx, whpDeferTimersSet, "", 1, 0, 2, @ptrCast(&dt_set_data[0])) };
        const atom = JS_NewAtom(ctx, "__capsurf_defer_timers");
        if (JS_DefinePropertyGetSet(ctx, win_target, atom, dt_get, dt_set, JS_PROP_CONFIGURABLE) < 0) {
            whpClearExc(ctx);
        }
        JS_FreeAtom(ctx, atom);
    }

    // setTimeout hook
    {
        const st_get = unsafe { JS_NewCFunctionData2(ctx, whpSetTimeoutGet, "", 0, 0, 1, @ptrCast(&sync_data[0])) };
        const st_set = unsafe { JS_NewCFunctionData2(ctx, whpSetTimeoutSet, "", 1, 0, 1, @ptrCast(&sync_data[0])) };
        const atom = JS_NewAtom(ctx, "setTimeout");
        if (JS_DefinePropertyGetSet(ctx, win_target, atom, st_get, st_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) < 0) {
            whpClearExc(ctx);
        }
        JS_FreeAtom(ctx, atom);
    }

    // Own event-handler IDL accessors on window
    const handlers = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, handlers);
    let inv_data: [1]JSValue = [ handlers ];
    const inv_fn = unsafe { JS_NewCFunctionData2(ctx, whpInvalidateWinHandlerFn, "", 1, 0, 1, @ptrCast(&inv_data[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_invalidateWindowEventHandler", JS_DupValue(ctx, inv_fn)); }
    const win = unsafe { JS_GetPropertyStr(ctx, global, "window") };
    if (whpIsObj(win) && !whpSameObj(win, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, win, "__capsurf_invalidateWindowEventHandler", JS_DupValue(ctx, inv_fn)); }
    }
    JS_FreeValue(ctx, inv_fn);

    // reportError
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    const gt_re = if (whpIsObj(gt)) unsafe { JS_GetPropertyStr(ctx, gt, "reportError") } else unsafe { JS_GetPropertyStr(ctx, global, "reportError") };
    const has_re = JS_IsFunction(ctx, gt_re);
    JS_FreeValue(ctx, gt_re);
    JS_FreeValue(ctx, gt);
    if (!has_re) {
        const re_fn = JS_NewCFunction2(ctx, whpReportErrorFn, "reportError", 1, JS_CFUNC_generic, 0);
        whpMarkNative(ctx, global, re_fn, "reportError");
        whpSetGlobalAll(ctx, global, "reportError", re_fn);
        JS_FreeValue(ctx, re_fn);
    }

    // window.length getter
    {
        let len_data: [2]JSValue = [ win_target, state ];
        const len_get = unsafe { JS_NewCFunctionData2(ctx, whpWindowLengthGet, "get length", 0, 0, 2, @ptrCast(&len_data[0])) };
        const atom = JS_NewAtom(ctx, "length");
        if (JS_DefinePropertyGetSet(ctx, win_target, atom, JS_DupValue(ctx, len_get), jsUndefined(), JS_PROP_CONFIGURABLE) < 0) {
            whpClearExc(ctx);
        }
        if (whpIsObj(win) && !whpSameObj(win, win_target)) {
            if (JS_DefinePropertyGetSet(ctx, win, atom, JS_DupValue(ctx, len_get), jsUndefined(), JS_PROP_CONFIGURABLE) < 0) {
                whpClearExc(ctx);
            }
        }
        JS_FreeAtom(ctx, atom);
        JS_FreeValue(ctx, len_get);
    }

    // Event handler properties
    for (prop of WHP_WINDOW_EVENT_HANDLER_NAMES) {
        const atom = unsafe { JS_NewAtomLen(ctx, prop.ptr, prop.len) };
        if (whpHasOwnPropAtom(ctx, win_target, atom)) {
            const ev = JS_GetProperty(ctx, win_target, atom);
            const skip = !jsIsNull(ev) && !jsIsUndefined(ev);
            JS_FreeValue(ctx, ev);
            if (skip) {
                JS_FreeAtom(ctx, atom);
                continue;
            }
        }

        const pv = jsNewString(ctx, prop);
        let hdata: [2]JSValue = [ handlers, pv ];
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const alloc = arena.allocator();
        const gname = std.fmt.allocPrintSentinel(alloc, "get {s}", .{prop}, 0) catch "get";
        const sname = std.fmt.allocPrintSentinel(alloc, "set {s}", .{prop}, 0) catch "set";
        const getter = unsafe { JS_NewCFunctionData2(ctx, whpEventHandlerGet, gname.ptr, 0, 0, 2, @ptrCast(&hdata[0])) };
        const setter = unsafe { JS_NewCFunctionData2(ctx, whpEventHandlerSet, sname.ptr, 1, 0, 2, @ptrCast(&hdata[0])) };
        arena.deinit();
        JS_FreeValue(ctx, pv);

        if (JS_DefinePropertyGetSet(ctx, win_target, atom, JS_DupValue(ctx, getter), JS_DupValue(ctx, setter), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) < 0) {
            whpClearExc(ctx);
        }
        if (whpIsObj(win) && !whpSameObj(win, win_target)) {
            let need_win_def = !whpHasOwnPropAtom(ctx, win, atom);
            if (!need_win_def) {
                const wv = JS_GetProperty(ctx, win, atom);
                if (jsIsNull(wv) || jsIsUndefined(wv)) need_win_def = true;
                JS_FreeValue(ctx, wv);
            }
            if (need_win_def) {
                if (JS_DefinePropertyGetSet(ctx, win, atom, JS_DupValue(ctx, getter), JS_DupValue(ctx, setter), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE) < 0) {
                    whpClearExc(ctx);
                }
            }
        }
        JS_FreeValue(ctx, getter);
        JS_FreeValue(ctx, setter);
        JS_FreeAtom(ctx, atom);
    }

    JS_FreeValue(ctx, win);
}

// ============================================================================
// Section 2: Dedicated Worker & SharedWorker
// ============================================================================

fn whpSafeUrlOrigin(ctx: *JSContext, global: JSValue, href_val: JSValue): JSValue {
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return jsNewString(ctx, "null");
    const cargs: [1]JSValue = [ href_val ];
    const u = unsafe { JS_CallConstructor(ctx, url_ctor, 1, @ptrCast(&cargs[0])) };
    if (jsIsException(u)) {
        whpClearExc(ctx);
        return jsNewString(ctx, "null");
    }
    defer JS_FreeValue(ctx, u);
    const orig = unsafe { JS_GetPropertyStr(ctx, u, "origin") };
    if (orig.tag == JS_TAG_STRING) return orig;
    JS_FreeValue(ctx, orig);
    return jsNewString(ctx, "null");
}

fn whpGetActiveOwnerWindow(ctx: *JSContext, global: JSValue): JSValue {
    const ctor_win = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_bc_ctor_win") };
    if (!jsIsException(ctor_win) && whpIsObj(ctor_win)) {
        return ctor_win;
    }
    if (jsIsException(ctor_win)) whpClearExc(ctx) else JS_FreeValue(ctx, ctor_win);

    const stack = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_active_window_stack") };
    defer JS_FreeValue(ctx, stack);
    if (JS_IsArray(stack)) {
        const slen = whpGetArrayLen(ctx, stack);
        if (slen > 0) {
            const w = JS_GetPropertyUint32(ctx, stack, slen - 1);
            if (whpIsObj(w)) return w;
            JS_FreeValue(ctx, w);
        }
    }
    return jsUndefined();
}

fn whpCurrentDocOrigin(ctx: *JSContext, global: JSValue): JSValue {
    const w = whpGetActiveOwnerWindow(ctx, global);
    if (whpIsObj(w)) {
        defer JS_FreeValue(ctx, w);
        const osb = unsafe { JS_GetPropertyStr(ctx, w, "_opaqueSandbox") };
        let is_opaque = !jsIsException(osb) && jsToBool(ctx, osb);
        if (jsIsException(osb)) whpClearExc(ctx) else JS_FreeValue(ctx, osb);
        if (!is_opaque) {
            const fe = unsafe { JS_GetPropertyStr(ctx, w, "_frameElement") };
            if (!jsIsException(fe) && whpIsObj(fe)) {
                const fosb = unsafe { JS_GetPropertyStr(ctx, fe, "_opaqueSandbox") };
                is_opaque = !jsIsException(fosb) && jsToBool(ctx, fosb);
                if (jsIsException(fosb)) whpClearExc(ctx) else JS_FreeValue(ctx, fosb);
            }
            if (jsIsException(fe)) whpClearExc(ctx) else JS_FreeValue(ctx, fe);
        }
        if (is_opaque) {
            return jsNewString(ctx, "null");
        }
        const w_loc = unsafe { JS_GetPropertyStr(ctx, w, "location") };
        if (!jsIsException(w_loc) && whpIsObj(w_loc)) {
            const w_href = unsafe { JS_GetPropertyStr(ctx, w_loc, "href") };
            if (!jsIsException(w_href) && w_href.tag == JS_TAG_STRING) {
                let arena_h = std.heap.ArenaAllocator.init(std.heap.page_allocator);
                const hs = whpToStr(ctx, arena_h.allocator(), w_href);
                const is_data = std.mem.startsWith(u8, hs, "data:");
                arena_h.deinit();
                if (is_data) {
                    JS_FreeValue(ctx, w_href);
                    JS_FreeValue(ctx, w_loc);
                    return jsNewString(ctx, "null");
                }
            }
            if (jsIsException(w_href)) whpClearExc(ctx) else JS_FreeValue(ctx, w_href);
        }
        if (jsIsException(w_loc)) whpClearExc(ctx) else JS_FreeValue(ctx, w_loc);
        const gwo = unsafe { JS_GetPropertyStr(ctx, global, "getWindowOrigin") };
        if (JS_IsFunction(ctx, gwo)) {
            const args: [1]JSValue = [ w ];
            const wo = unsafe { JS_Call(ctx, gwo, jsUndefined(), 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, gwo);
            if (!jsIsException(wo) && wo.tag == JS_TAG_STRING) {
                let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
                const alloc = arena.allocator();
                const ws = whpToStr(ctx, alloc, wo);
                const ok = ws.len > 0;
                arena.deinit();
                if (ok) {
                    return wo;
                }
            } else if (jsIsException(wo)) {
                whpClearExc(ctx);
            }
            JS_FreeValue(ctx, wo);
        } else {
            JS_FreeValue(ctx, gwo);
        }
        const w_orig = unsafe { JS_GetPropertyStr(ctx, w, "origin") };
        if (!jsIsException(w_orig) && w_orig.tag == JS_TAG_STRING) {
            let arena_o = std.heap.ArenaAllocator.init(std.heap.page_allocator);
            const ws = whpToStr(ctx, arena_o.allocator(), w_orig);
            const ok = ws.len > 0 && !std.mem.eql(u8, ws, "null");
            arena_o.deinit();
            if (ok) return w_orig;
        }
        if (jsIsException(w_orig)) whpClearExc(ctx) else JS_FreeValue(ctx, w_orig);
    } else {
        JS_FreeValue(ctx, w);
    }

    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    defer JS_FreeValue(ctx, gt);
    if (whpIsObj(gt)) {
        const d_orig = unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_doc_origin") };
        if (jsToBool(ctx, d_orig)) {
            let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
            defer arena.deinit();
            const alloc = arena.allocator();
            const s = whpToStr(ctx, alloc, d_orig);
            if (s.len > 0) {
                JS_FreeValue(ctx, d_orig);
                return jsNewString(ctx, s);
            }
        }
        JS_FreeValue(ctx, d_orig);
    }

    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (whpIsObj(loc)) {
        const l_orig = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
        defer JS_FreeValue(ctx, l_orig);
        if (jsToBool(ctx, l_orig)) {
            let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
            defer arena.deinit();
            const alloc = arena.allocator();
            const s = whpToStr(ctx, alloc, l_orig);
            const ok = s.len > 0 && !std.mem.eql(u8, s, "null") && !std.mem.eql(u8, s, "about:");
            if (ok) return jsNewString(ctx, s);
        }
    }
    return jsNewString(ctx, "null");
}

fn whpCurrentDocBase(ctx: *JSContext, global: JSValue): JSValue {
    const w = whpGetActiveOwnerWindow(ctx, global);
    if (whpIsObj(w)) {
        defer JS_FreeValue(ctx, w);
        const wdoc = unsafe { JS_GetPropertyStr(ctx, w, "document") };
        if (!jsIsException(wdoc) && whpIsObj(wdoc)) {
            const b = unsafe { JS_GetPropertyStr(ctx, wdoc, "baseURI") };
            if (!jsIsException(b) && b.tag == JS_TAG_STRING && jsToBool(ctx, b)) {
                JS_FreeValue(ctx, wdoc);
                return b;
            }
            if (jsIsException(b)) whpClearExc(ctx) else JS_FreeValue(ctx, b);
        }
        if (jsIsException(wdoc)) whpClearExc(ctx) else JS_FreeValue(ctx, wdoc);
        const wloc = unsafe { JS_GetPropertyStr(ctx, w, "location") };
        if (!jsIsException(wloc) && whpIsObj(wloc)) {
            const h = unsafe { JS_GetPropertyStr(ctx, wloc, "href") };
            if (!jsIsException(h) && jsToBool(ctx, h)) {
                JS_FreeValue(ctx, wloc);
                return h;
            }
            if (jsIsException(h)) whpClearExc(ctx) else JS_FreeValue(ctx, h);
        }
        if (jsIsException(wloc)) whpClearExc(ctx) else JS_FreeValue(ctx, wloc);
    } else {
        JS_FreeValue(ctx, w);
    }

    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    defer JS_FreeValue(ctx, doc);
    if (whpIsObj(doc)) {
        const b = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
        if (b.tag == JS_TAG_STRING && jsToBool(ctx, b)) return b;
        JS_FreeValue(ctx, b);
    }

    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (whpIsObj(loc)) {
        const h = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        if (jsToBool(ctx, h)) return h;
        JS_FreeValue(ctx, h);
    }

    return jsNewString(ctx, "about:blank");
}

fn whpIsDetachedAB(ctx: *JSContext, ab: JSValue): bool {
    let sz: usize = 0;
    const ptr = JS_GetArrayBuffer(ctx, &sz, ab);
    return ptr == null;
}

fn whpCopyAndDetachAB(ctx: *JSContext, global: JSValue, ab: JSValue, detach: bool): JSValue {
    let sz: usize = 0;
    const ptr = JS_GetArrayBuffer(ctx, &sz, ab);
    if (ptr == null) return jsException();
    const arr = JS_NewArray(ctx);
    const bytes = unsafe { ptr.?[0..sz] };
    let i: usize = 0;
    while (i < sz) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), jsInt(@as(i32, bytes[i])));
    }
    if (detach) {
        JS_DetachArrayBuffer(ctx, ab);
    }
    * = global;
    return arr;
}

fn whpEncodeVal(
    ctx: *JSContext,
    global: JSValue,
    v: JSValue,
    seen_abs: *const ManagedVec<JSValue>,
    seen_ports: *const ManagedVec<JSValue>,
    port_ids: *const ManagedVec<u32>,
): JSValue {
    if (jsIsUndefined(v)) {
        const o = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "undef")); }
        return o;
    }
    if (v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64) {
        let d: f64 = 0.0;
        if (JS_ToFloat64(ctx, &d, v) < 0) return jsException();
        if (std.math.isNan(d)) {
            const o = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "num"));
                * = JS_SetPropertyStr(ctx, o, "v", jsNewString(ctx, "NaN"));
            }
            return o;
        }
        if (std.math.isPositiveInf(d)) {
            const o = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "num"));
                * = JS_SetPropertyStr(ctx, o, "v", jsNewString(ctx, "Inf"));
            }
            return o;
        }
        if (std.math.isNegativeInf(d)) {
            const o = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "num"));
                * = JS_SetPropertyStr(ctx, o, "v", jsNewString(ctx, "-Inf"));
            }
            return o;
        }
        if (d == 0.0 && std.math.signbit(d)) {
            const o = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "num"));
                * = JS_SetPropertyStr(ctx, o, "v", jsNewString(ctx, "-0"));
            }
            return o;
        }
        return JS_DupValue(ctx, v);
    }
    if (jsIsNull(v) || v.tag == JS_TAG_BOOL || v.tag == JS_TAG_STRING) {
        return JS_DupValue(ctx, v);
    }
    if (JS_IsFunction(ctx, v) || (!whpIsObj(v))) {
        return whpNewDOMException(ctx, global, "Failed to clone value", "DataCloneError");
    }
    if (whpIsInstanceByName(ctx, global, v, "SharedArrayBuffer")) {
        const de = whpNewDOMException(ctx, global, "Failed to execute 'postMessage' on 'Worker': SharedArrayBuffer transfer requires self.crossOriginIsolated.", "DataCloneError");
        return JS_Throw(ctx, de);
    }
    if (whpIsInstanceByName(ctx, global, v, "MessagePort")) {
        let pi: usize = 0;
        while (pi < seen_ports.items.len) : (pi += 1) {
            if (whpSameObj(seen_ports.items[pi], v)) {
                const bid = port_ids.items[pi];
                const po = JS_NewObject(ctx);
                unsafe {
                    * = JS_SetPropertyStr(ctx, po, "__t", jsNewString(ctx, "port"));
                    * = JS_SetPropertyStr(ctx, po, "id", jsInt(@as(i32, @intCast(bid))));
                }
                return po;
            }
        }
        const de = whpNewDOMException(ctx, global, "MessagePort must be in transfer list to be cloned.", "DataCloneError");
        return JS_Throw(ctx, de);
    }
    if (whpIsInstanceByName(ctx, global, v, "ArrayBuffer")) {
        if (whpIsDetachedAB(ctx, v)) {
            const de = whpNewDOMException(ctx, global, "Cannot clone a detached ArrayBuffer.", "DataCloneError");
            return JS_Throw(ctx, de);
        }
        let in_seen = false;
        for (sab of seen_abs.items) {
            if (whpSameObj(sab, v)) {
                in_seen = true;
                break;
            }
        }
        const d_arr = whpCopyAndDetachAB(ctx, global, v, in_seen);
        if (jsIsException(d_arr)) return d_arr;
        const o = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "ab"));
            * = JS_SetPropertyStr(ctx, o, "d", d_arr);
        }
        return o;
    }

    // TypedArray / DataView
    const ab_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
    const is_view = unsafe { JS_GetPropertyStr(ctx, ab_ctor, "isView") };
    let v_is_view = false;
    if (JS_IsFunction(ctx, is_view)) {
        const vargs: [1]JSValue = [ v ];
        const vr = unsafe { JS_Call(ctx, is_view, ab_ctor, 1, @ptrCast(&vargs[0])) };
        if (!jsIsException(vr)) v_is_view = jsToBool(ctx, vr) else whpClearExc(ctx);
        JS_FreeValue(ctx, vr);
    }
    JS_FreeValue(ctx, is_view);
    JS_FreeValue(ctx, ab_ctor);
    if (v_is_view) {
        const buf = unsafe { JS_GetPropertyStr(ctx, v, "buffer") };
        defer JS_FreeValue(ctx, buf);
        if (whpIsInstanceByName(ctx, global, buf, "SharedArrayBuffer")) {
            const de = whpNewDOMException(ctx, global, "Failed to execute 'postMessage' on 'Worker': SharedArrayBuffer transfer requires self.crossOriginIsolated.", "DataCloneError");
            return JS_Throw(ctx, de);
        }
        const bo = unsafe { JS_GetPropertyStr(ctx, v, "byteOffset") };
        const ln = unsafe { JS_GetPropertyStr(ctx, v, "length") };
        const enc_buf = whpEncodeVal(ctx, global, buf, seen_abs, seen_ports, port_ids);
        if (jsIsException(enc_buf)) {
            JS_FreeValue(ctx, bo);
            JS_FreeValue(ctx, ln);
            return enc_buf;
        }
        const ctor_v = unsafe { JS_GetPropertyStr(ctx, v, "constructor") };
        let cname = jsNewString(ctx, "Uint8Array");
        if (whpIsObj(ctor_v)) {
            const nv = unsafe { JS_GetPropertyStr(ctx, ctor_v, "name") };
            if (jsToBool(ctx, nv)) {
                JS_FreeValue(ctx, cname);
                cname = nv;
            } else {
                JS_FreeValue(ctx, nv);
            }
        }
        JS_FreeValue(ctx, ctor_v);

        const o = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "ta"));
            * = JS_SetPropertyStr(ctx, o, "c", cname);
            * = JS_SetPropertyStr(ctx, o, "b", enc_buf);
            * = JS_SetPropertyStr(ctx, o, "o", bo);
            * = JS_SetPropertyStr(ctx, o, "l", ln);
        }
        return o;
    }

    if (JS_IsArray(v)) {
        const alen = whpGetArrayLen(ctx, v);
        const arr = JS_NewArray(ctx);
        let i: u32 = 0;
        while (i < alen) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, v, i);
            const enc_e = whpEncodeVal(ctx, global, elem, seen_abs, seen_ports, port_ids);
            JS_FreeValue(ctx, elem);
            if (jsIsException(enc_e)) {
                JS_FreeValue(ctx, arr);
                return enc_e;
            }
            * = JS_SetPropertyUint32(ctx, arr, i, enc_e);
        }
        return arr;
    }

    if (whpIsInstanceByName(ctx, global, v, "Date")) {
        const gt_fn = unsafe { JS_GetPropertyStr(ctx, v, "getTime") };
        let tv = jsNull();
        if (JS_IsFunction(ctx, gt_fn)) {
            let empty: [0]JSValue = [];
            const r = unsafe { JS_Call(ctx, gt_fn, v, 0, @ptrCast(&empty)) };
            if (!jsIsException(r)) {
                let d: f64 = 0.0;
                if (JS_ToFloat64(ctx, &d, r) == 0 && !std.math.isNan(d)) {
                    tv = r;
                } else {
                    JS_FreeValue(ctx, r);
                }
            } else {
                whpClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, gt_fn);
        const o = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "date"));
            * = JS_SetPropertyStr(ctx, o, "v", tv);
        }
        return o;
    }

    if (whpIsInstanceByName(ctx, global, v, "RegExp")) {
        const src = unsafe { JS_GetPropertyStr(ctx, v, "source") };
        const flg = unsafe { JS_GetPropertyStr(ctx, v, "flags") };
        const o = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "re"));
            * = JS_SetPropertyStr(ctx, o, "s", src);
            * = JS_SetPropertyStr(ctx, o, "f", flg);
        }
        return o;
    }

    const wm_id = wasmModuleCloneId(ctx, v);
    if (wm_id != 0) {
        const o = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, o, "__t", jsNewString(ctx, "wasm_mod"));
            * = JS_SetPropertyStr(ctx, o, "id", jsInt(@as(i32, @intCast(wm_id))));
        }
        return o;
    }

    // Plain object: Object.keys(v)
    const out = JS_NewObject(ctx);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
    if (JS_IsFunction(ctx, keys_fn)) {
        const kargs: [1]JSValue = [ v ];
        const keys = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
        if (!jsIsException(keys)) {
            const klen = whpGetArrayLen(ctx, keys);
            let i: u32 = 0;
            while (i < klen) : (i += 1) {
                const kv = JS_GetPropertyUint32(ctx, keys, i);
                const atom = JS_ValueToAtom(ctx, kv);
                const prop_v = JS_GetProperty(ctx, v, atom);
                const enc_p = whpEncodeVal(ctx, global, prop_v, seen_abs, seen_ports, port_ids);
                JS_FreeValue(ctx, prop_v);
                JS_FreeValue(ctx, kv);
                if (jsIsException(enc_p)) {
                    JS_FreeAtom(ctx, atom);
                    JS_FreeValue(ctx, keys);
                    JS_FreeValue(ctx, keys_fn);
                    JS_FreeValue(ctx, obj_ctor);
                    JS_FreeValue(ctx, out);
                    return enc_p;
                }
                * = JS_SetProperty(ctx, out, atom, enc_p);
                JS_FreeAtom(ctx, atom);
            }
        } else {
            whpClearExc(ctx);
        }
        JS_FreeValue(ctx, keys);
    }
    JS_FreeValue(ctx, keys_fn);
    JS_FreeValue(ctx, obj_ctor);
    return out;
}

@c fn qjs_whp_encode_for_worker(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const val = whpGetArg(argc, argv, 0);
    const opts = whpGetArg(argc, argv, 1);
    let target_wid: i32 = 0;
    if (argc >= 3) {
        * = JS_ToInt32(ctx, &target_wid, unsafe { argv[2] });
    }
    return whpEncodeForWorker(ctx, g, val, opts, target_wid);
}

fn whpEncodeForWorker(ctx: *JSContext, global: JSValue, value: JSValue, transfer_or_opts: JSValue, target_wid: i32): JSValue {
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    let transfer = ManagedVec<JSValue>.init(alloc);
    defer {
        for (it of transfer.items) {
            JS_FreeValue(ctx, it);
        }
    }

    if (!jsIsUndefined(transfer_or_opts) && !jsIsNull(transfer_or_opts)) {
        if (!whpIsObj(transfer_or_opts)) {
            return webidlThrowTypeError(ctx, "Transfer list must be an object");
        }
        const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
        const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
        const iter_atom = JS_ValueToAtom(ctx, sym_iter);
        const iter_fn = JS_GetProperty(ctx, transfer_or_opts, iter_atom);
        JS_FreeValue(ctx, sym_iter);
        JS_FreeValue(ctx, sym_ctor);

        const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
        const arr_from = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
        defer {
            JS_FreeValue(ctx, arr_from);
            JS_FreeValue(ctx, arr_ctor);
        }

        if (JS_IsFunction(ctx, iter_fn)) {
            JS_FreeValue(ctx, iter_fn);
            const fargs: [1]JSValue = [ transfer_or_opts ];
            const list = unsafe { JS_Call(ctx, arr_from, arr_ctor, 1, @ptrCast(&fargs[0])) };
            if (jsIsException(list)) {
                JS_FreeAtom(ctx, iter_atom);
                return list;
            }
            const llen = whpGetArrayLen(ctx, list);
            let i: u32 = 0;
            while (i < llen) : (i += 1) {
                transfer.push(JS_GetPropertyUint32(ctx, list, i)) catch {};
            }
            JS_FreeValue(ctx, list);
        } else {
            JS_FreeValue(ctx, iter_fn);
            const tr_prop = unsafe { JS_GetPropertyStr(ctx, transfer_or_opts, "transfer") };
            if (!jsIsUndefined(tr_prop)) {
                if (!whpIsObj(tr_prop)) {
                    JS_FreeValue(ctx, tr_prop);
                    JS_FreeAtom(ctx, iter_atom);
                    return webidlThrowTypeError(ctx, "Transfer list must be iterable");
                }
                const tr_iter = JS_GetProperty(ctx, tr_prop, iter_atom);
                const is_iter = JS_IsFunction(ctx, tr_iter);
                JS_FreeValue(ctx, tr_iter);
                if (!is_iter) {
                    JS_FreeValue(ctx, tr_prop);
                    JS_FreeAtom(ctx, iter_atom);
                    return webidlThrowTypeError(ctx, "Transfer list must be iterable");
                }
                const fargs: [1]JSValue = [ tr_prop ];
                const list = unsafe { JS_Call(ctx, arr_from, arr_ctor, 1, @ptrCast(&fargs[0])) };
                JS_FreeValue(ctx, tr_prop);
                if (jsIsException(list)) {
                    JS_FreeAtom(ctx, iter_atom);
                    return list;
                }
                const llen = whpGetArrayLen(ctx, list);
                let i: u32 = 0;
                while (i < llen) : (i += 1) {
                    transfer.push(JS_GetPropertyUint32(ctx, list, i)) catch {};
                }
                JS_FreeValue(ctx, list);
            } else {
                JS_FreeValue(ctx, tr_prop);
            }
        }
        JS_FreeAtom(ctx, iter_atom);
    }

    let seen_abs = ManagedVec<JSValue>.init(alloc);
    let seen_ports = ManagedVec<JSValue>.init(alloc);
    let port_ids = ManagedVec<u32>.init(alloc);

    for (it of transfer.items) {
        if ((!whpIsObj(it) && !JS_IsFunction(ctx, it)) || jsIsNull(it)) {
            return webidlThrowTypeError(ctx, "Failed to execute 'postMessage' on 'Worker': Transfer list items must be objects");
        }
        for (s of seen_abs.items) {
            if (whpSameObj(s, it)) {
                const de = whpNewDOMException(ctx, global, "Duplicate transferable in transfer list", "DataCloneError");
                return JS_Throw(ctx, de);
            }
        }
        for (sp of seen_ports.items) {
            if (whpSameObj(sp, it)) {
                const de = whpNewDOMException(ctx, global, "Duplicate transferable in transfer list", "DataCloneError");
                return JS_Throw(ctx, de);
            }
        }
        if (whpIsInstanceByName(ctx, global, it, "MessagePort")) {
            const bid = g_next_port_bridge_id;
            g_next_port_bridge_id += 1;
            seen_ports.push(it) catch {};
            port_ids.push(bid) catch {};
            continue;
        }
        seen_abs.push(it) catch {};
        if (!whpIsInstanceByName(ctx, global, it, "ArrayBuffer")) {
            const de = whpNewDOMException(ctx, global, "CapSurf can only transfer ArrayBuffers and MessagePorts to a worker", "DataCloneError");
            return JS_Throw(ctx, de);
        }
        if (whpIsDetachedAB(ctx, it)) {
            const de = whpNewDOMException(ctx, global, "ArrayBuffer in transfer list is already detached", "DataCloneError");
            return JS_Throw(ctx, de);
        }
    }

    const encoded = whpEncodeVal(ctx, global, value, &seen_abs, &seen_ports, &port_ids);
    if (jsIsException(encoded)) return encoded;
    defer JS_FreeValue(ctx, encoded);

    for (ab of seen_abs.items) {
        if (!whpIsDetachedAB(ctx, ab)) {
            JS_DetachArrayBuffer(ctx, ab);
        }
    }
    if (target_wid > 0 && seen_ports.items.len > 0) {
        let bi: usize = 0;
        while (bi < seen_ports.items.len) : (bi += 1) {
            * = attachMessagePortBridge(ctx, seen_ports.items[bi], target_wid, port_ids.items[bi]);
        }
    }
    if (seen_ports.items.len > 0) {
        const env = JS_NewObject(ctx);
        defer JS_FreeValue(ctx, env);
        const ports_arr = JS_NewArray(ctx);
        let pi: usize = 0;
        while (pi < port_ids.items.len) : (pi += 1) {
            * = JS_SetPropertyUint32(ctx, ports_arr, @as(u32, @intCast(pi)), jsInt(@as(i32, @intCast(port_ids.items[pi]))));
        }
        const d_json = unsafe { JS_JSONStringify(ctx, encoded, jsUndefined(), jsUndefined()) };
        if (jsIsException(d_json)) {
            JS_FreeValue(ctx, ports_arr);
            return d_json;
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, env, "__t", jsNewString(ctx, "capsurf_env"));
            * = JS_SetPropertyStr(ctx, env, "d", d_json);
            * = JS_SetPropertyStr(ctx, env, "ports", ports_arr);
        }
        return JS_JSONStringify(ctx, env, jsUndefined(), jsUndefined());
    }

    return JS_JSONStringify(ctx, encoded, jsUndefined(), jsUndefined());
}

@tls let whp_current_worker_id: i32 = 0;

fn whpDecodeVal(ctx: *JSContext, global: JSValue, v: JSValue): JSValue {
    if (jsIsNull(v) || !whpIsObj(v)) return JS_DupValue(ctx, v);
    if (JS_IsArray(v)) {
        const alen = whpGetArrayLen(ctx, v);
        const arr = JS_NewArray(ctx);
        let i: u32 = 0;
        while (i < alen) : (i += 1) {
            const elem = JS_GetPropertyUint32(ctx, v, i);
            const dec_e = whpDecodeVal(ctx, global, elem);
            JS_FreeValue(ctx, elem);
            * = JS_SetPropertyUint32(ctx, arr, i, dec_e);
        }
        return arr;
    }

    const t_val = unsafe { JS_GetPropertyStr(ctx, v, "__t") };
    if (t_val.tag == JS_TAG_STRING) {
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        defer arena.deinit();
        const alloc = arena.allocator();
        const ts = whpToStr(ctx, alloc, t_val);
        JS_FreeValue(ctx, t_val);

        if (std.mem.eql(u8, ts, "undef")) return jsUndefined();
        if (std.mem.eql(u8, ts, "num")) {
            const nv = unsafe { JS_GetPropertyStr(ctx, v, "v") };
            const ns = whpToStr(ctx, alloc, nv);
            JS_FreeValue(ctx, nv);
            if (std.mem.eql(u8, ns, "NaN")) return jsFloat(std.math.nan(f64));
            if (std.mem.eql(u8, ns, "Inf")) return jsFloat(std.math.inf(f64));
            if (std.mem.eql(u8, ns, "-Inf")) return jsFloat(-std.math.inf(f64));
            if (std.mem.eql(u8, ns, "-0")) return jsFloat(-0.0);
        }
        if (std.mem.eql(u8, ts, "port")) {
            const id_v = unsafe { JS_GetPropertyStr(ctx, v, "id") };
            let bid_i: i32 = 0;
            * = JS_ToInt32(ctx, &bid_i, id_v);
            JS_FreeValue(ctx, id_v);
            if (bid_i > 0 && whp_current_worker_id > 0) {
                const mc_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MessageChannel") };
                defer JS_FreeValue(ctx, mc_ctor);
                if (JS_IsFunction(ctx, mc_ctor)) {
                    let dummy_args: [1]JSValue = [ jsUndefined() ];
                    const mc = unsafe { JS_CallConstructor(ctx, mc_ctor, 0, @ptrCast(&dummy_args[0])) };
                    if (!jsIsException(mc)) {
                        defer JS_FreeValue(ctx, mc);
                        const port1 = unsafe { JS_GetPropertyStr(ctx, mc, "port1") };
                        const port2 = unsafe { JS_GetPropertyStr(ctx, mc, "port2") };
                        * = attachMessagePortBridge(ctx, port1, whp_current_worker_id, @as(u32, @intCast(bid_i)));
                        JS_FreeValue(ctx, port1);
                        return port2;
                    }
                    whpClearExc(ctx);
                }
            }
            return jsNull();
        }
        if (std.mem.eql(u8, ts, "ab")) {
            const d_arr = unsafe { JS_GetPropertyStr(ctx, v, "d") };
            defer JS_FreeValue(ctx, d_arr);
            const dlen = whpGetArrayLen(ctx, d_arr);
            const ab_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ArrayBuffer") };
            defer JS_FreeValue(ctx, ab_ctor);
            const ab_args: [1]JSValue = [ jsInt(@as(i32, @intCast(dlen))) ];
            const ab = unsafe { JS_CallConstructor(ctx, ab_ctor, 1, @ptrCast(&ab_args[0])) };
            if (jsIsException(ab)) return ab;
            const u8_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Uint8Array") };
            defer JS_FreeValue(ctx, u8_ctor);
            const u8_args: [1]JSValue = [ ab ];
            const u8a = unsafe { JS_CallConstructor(ctx, u8_ctor, 1, @ptrCast(&u8_args[0])) };
            if (!jsIsException(u8a)) {
                const set_fn = unsafe { JS_GetPropertyStr(ctx, u8a, "set") };
                if (JS_IsFunction(ctx, set_fn)) {
                    const sargs: [1]JSValue = [ d_arr ];
                    const sr = unsafe { JS_Call(ctx, set_fn, u8a, 1, @ptrCast(&sargs[0])) };
                    if (jsIsException(sr)) whpClearExc(ctx) else JS_FreeValue(ctx, sr);
                }
                JS_FreeValue(ctx, set_fn);
            } else {
                whpClearExc(ctx);
            }
            JS_FreeValue(ctx, u8a);
            return ab;
        }
        if (std.mem.eql(u8, ts, "ta")) {
            const b_raw = unsafe { JS_GetPropertyStr(ctx, v, "b") };
            const buf = whpDecodeVal(ctx, global, b_raw);
            JS_FreeValue(ctx, b_raw);
            defer JS_FreeValue(ctx, buf);

            const cv = unsafe { JS_GetPropertyStr(ctx, v, "c") };
            const c_z = whpToStrZ(ctx, alloc, cv);
            JS_FreeValue(ctx, cv);

            let ctor = unsafe { JS_GetPropertyStr(ctx, global, c_z.ptr) };
            if (!JS_IsFunction(ctx, ctor)) {
                JS_FreeValue(ctx, ctor);
                const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
                if (whpIsObj(gt)) ctor = unsafe { JS_GetPropertyStr(ctx, gt, c_z.ptr) };
                JS_FreeValue(ctx, gt);
            }
            if (!JS_IsFunction(ctx, ctor)) {
                JS_FreeValue(ctx, ctor);
                ctor = unsafe { JS_GetPropertyStr(ctx, global, "Uint8Array") };
            }
            defer JS_FreeValue(ctx, ctor);

            const bo = unsafe { JS_GetPropertyStr(ctx, v, "o") };
            const ln = unsafe { JS_GetPropertyStr(ctx, v, "l") };
            defer {
                JS_FreeValue(ctx, bo);
                JS_FreeValue(ctx, ln);
            }
            const targs: [3]JSValue = [ buf, bo, ln ];
            return unsafe { JS_CallConstructor(ctx, ctor, 3, @ptrCast(&targs[0])) };
        }
        if (std.mem.eql(u8, ts, "date")) {
            const dv = unsafe { JS_GetPropertyStr(ctx, v, "v") };
            const arg = if (jsIsNull(dv)) jsFloat(std.math.nan(f64)) else JS_DupValue(ctx, dv);
            JS_FreeValue(ctx, dv);
            const date_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Date") };
            defer JS_FreeValue(ctx, date_ctor);
            const dargs: [1]JSValue = [ arg ];
            const res = unsafe { JS_CallConstructor(ctx, date_ctor, 1, @ptrCast(&dargs[0])) };
            JS_FreeValue(ctx, arg);
            return res;
        }
        if (std.mem.eql(u8, ts, "re")) {
            const sv = unsafe { JS_GetPropertyStr(ctx, v, "s") };
            const fv = unsafe { JS_GetPropertyStr(ctx, v, "f") };
            const re_ctor = unsafe { JS_GetPropertyStr(ctx, global, "RegExp") };
            defer {
                JS_FreeValue(ctx, sv);
                JS_FreeValue(ctx, fv);
                JS_FreeValue(ctx, re_ctor);
            }
            const rargs: [2]JSValue = [ sv, fv ];
            return unsafe { JS_CallConstructor(ctx, re_ctor, 2, @ptrCast(&rargs[0])) };
        }
        if (std.mem.eql(u8, ts, "wasm_mod")) {
            const id_v = unsafe { JS_GetPropertyStr(ctx, v, "id") };
            let wm_id: i32 = 0;
            if (JS_ToInt32(ctx, &wm_id, id_v) != 0) {
                whpClearExc(ctx);
                wm_id = 0;
            }
            JS_FreeValue(ctx, id_v);
            if (wm_id > 0) {
                return wasmModuleFromCloneId(ctx, @as(u32, @intCast(wm_id)));
            }
            return jsUndefined();
        }
        if (std.mem.eql(u8, ts, "domex")) {
            const nv = unsafe { JS_GetPropertyStr(ctx, v, "n") };
            const mv = unsafe { JS_GetPropertyStr(ctx, v, "m") };
            defer {
                JS_FreeValue(ctx, nv);
                JS_FreeValue(ctx, mv);
            }
            const dex_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
            defer JS_FreeValue(ctx, dex_ctor);
            if (JS_IsFunction(ctx, dex_ctor)) {
                const dargs: [2]JSValue = [ mv, nv ];
                const res = unsafe { JS_CallConstructor(ctx, dex_ctor, 2, @ptrCast(&dargs[0])) };
                if (!jsIsException(res)) return res;
                whpClearExc(ctx);
            }
            const err_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Error") };
            defer JS_FreeValue(ctx, err_ctor);
            const eargs: [1]JSValue = [ mv ];
            const eres = unsafe { JS_CallConstructor(ctx, err_ctor, 1, @ptrCast(&eargs[0])) };
            if (!jsIsException(eres) && eres.tag == JS_TAG_OBJECT) {
                * = JS_SetPropertyStr(ctx, eres, "name", JS_DupValue(ctx, nv));
            }
            return eres;
        }
        if (std.mem.eql(u8, ts, "err")) {
            const nv = unsafe { JS_GetPropertyStr(ctx, v, "n") };
            const mv = unsafe { JS_GetPropertyStr(ctx, v, "m") };
            defer {
                JS_FreeValue(ctx, nv);
                JS_FreeValue(ctx, mv);
            }
            let nlen: usize = 0;
            const nptr = JS_ToCStringLen2(ctx, &nlen, nv, 0);
            defer if (nptr != null) JS_FreeCString(ctx, nptr);
            let ctor = jsUndefined();
            if (nptr != null && nlen > 0) {
                ctor = unsafe { JS_GetPropertyStr(ctx, global, nptr.?) };
                if (jsIsException(ctor) || !JS_IsFunction(ctx, ctor)) {
                    if (jsIsException(ctor)) whpClearExc(ctx);
                    JS_FreeValue(ctx, ctor);
                    ctor = unsafe { JS_GetPropertyStr(ctx, global, "Error") };
                }
            } else {
                ctor = unsafe { JS_GetPropertyStr(ctx, global, "Error") };
            }
            defer JS_FreeValue(ctx, ctor);
            const eargs: [1]JSValue = [ mv ];
            const eres = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&eargs[0])) };
            if (!jsIsException(eres) && eres.tag == JS_TAG_OBJECT) {
                * = JS_SetPropertyStr(ctx, eres, "name", JS_DupValue(ctx, nv));
            }
            return eres;
        }
    } else {
        JS_FreeValue(ctx, t_val);
    }

    const out = JS_NewObject(ctx);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
    if (JS_IsFunction(ctx, keys_fn)) {
        const kargs: [1]JSValue = [ v ];
        const keys = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
        if (!jsIsException(keys)) {
            const klen = whpGetArrayLen(ctx, keys);
            let i: u32 = 0;
            while (i < klen) : (i += 1) {
                const kv = JS_GetPropertyUint32(ctx, keys, i);
                const atom = JS_ValueToAtom(ctx, kv);
                const pv = JS_GetProperty(ctx, v, atom);
                const dec_p = whpDecodeVal(ctx, global, pv);
                JS_FreeValue(ctx, pv);
                JS_FreeValue(ctx, kv);
                * = JS_SetProperty(ctx, out, atom, dec_p);
                JS_FreeAtom(ctx, atom);
            }
        } else {
            whpClearExc(ctx);
        }
        JS_FreeValue(ctx, keys);
    }
    JS_FreeValue(ctx, keys_fn);
    JS_FreeValue(ctx, obj_ctor);
    return out;
}

fn whpDecodeFromWorker(ctx: *JSContext, global: JSValue, json_val: JSValue): JSValue {
    if (!jsToBool(ctx, json_val)) return jsUndefined();
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const js_z = whpToStrZ(ctx, alloc, json_val);
    const raw = JS_ParseJSON(ctx, js_z.ptr, js_z.len, "<worker>");
    if (jsIsException(raw)) {
        whpClearExc(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, raw);
    return whpDecodeVal(ctx, global, raw);
}

fn whpDecodeDataUrl(ctx: *JSContext, global: JSValue, src_val: JSValue): JSValue {
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const src = whpToStr(ctx, alloc, src_val);
    const comma = std.mem.indexOfScalar(u8, src, ',') orelse return jsNewString(ctx, "");
    const meta = if (comma >= 5) src[5..comma] else "";
    const payload = src[comma + 1 ..];
    const meta_low = whpLowerAscii(alloc, meta);
    if (whpContains(meta_low, ";base64")) {
        const atob_fn = unsafe { JS_GetPropertyStr(ctx, global, "atob") };
        defer JS_FreeValue(ctx, atob_fn);
        if (JS_IsFunction(ctx, atob_fn)) {
            const pv = jsNewString(ctx, payload);
            const args: [1]JSValue = [ pv ];
            const r = unsafe { JS_Call(ctx, atob_fn, global, 1, @ptrCast(&args[0])) };
            JS_FreeValue(ctx, pv);
            if (!jsIsException(r)) return r;
            whpClearExc(ctx);
        }
        return jsNewString(ctx, "");
    }
    const dec_fn = unsafe { JS_GetPropertyStr(ctx, global, "decodeURIComponent") };
    defer JS_FreeValue(ctx, dec_fn);
    if (JS_IsFunction(ctx, dec_fn)) {
        const pv = jsNewString(ctx, payload);
        const args: [1]JSValue = [ pv ];
        const r = unsafe { JS_Call(ctx, dec_fn, global, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, pv);
        if (!jsIsException(r)) return r;
        whpClearExc(ctx);
    }
    return jsNewString(ctx, payload);
}

fn whpFinishWorker(ctx: *JSContext, wstate: JSValue, ws: JSValue) {
    const done_v = unsafe { JS_GetPropertyStr(ctx, ws, "done") };
    const is_done = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (is_done) return;

    unsafe {
        * = JS_SetPropertyStr(ctx, ws, "done", jsBool(true));
        * = JS_SetPropertyStr(ctx, ws, "queue", JS_NewArray(ctx));
        * = JS_SetPropertyStr(ctx, ws, "ua_queue", JS_NewArray(ctx));
    }
    const id_v = unsafe { JS_GetPropertyStr(ctx, ws, "id") };
    const live = unsafe { JS_GetPropertyStr(ctx, wstate, "live_workers") };
    const atom = JS_ValueToAtom(ctx, id_v);
    * = JS_DeleteProperty(ctx, live, atom, 0);
    JS_FreeAtom(ctx, atom);
    JS_FreeValue(ctx, live);
    JS_FreeValue(ctx, id_v);

    const sk_v = unsafe { JS_GetPropertyStr(ctx, ws, "shared_key") };
    if (sk_v.tag == JS_TAG_STRING) {
        const sw_map = unsafe { JS_GetPropertyStr(ctx, wstate, "shared_workers") };
        if (whpIsObj(sw_map)) {
            const sk_atom = JS_ValueToAtom(ctx, sk_v);
            const cur_sw = JS_GetProperty(ctx, sw_map, sk_atom);
            if (whpSameObj(cur_sw, ws)) {
                * = JS_DeleteProperty(ctx, sw_map, sk_atom, 0);
            }
            JS_FreeValue(ctx, cur_sw);
            JS_FreeAtom(ctx, sk_atom);
        }
        JS_FreeValue(ctx, sw_map);
    }
    JS_FreeValue(ctx, sk_v);
}

@c fn whpDispatchWorkerTask(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const ws = unsafe { func_data[0] };
    const ev = unsafe { func_data[1] };
    const done_v = unsafe { JS_GetPropertyStr(ctx, ws, "done") };
    const is_done = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (is_done) {
        const tv = unsafe { JS_GetPropertyStr(ctx, ev, "type") };
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const alloc = arena.allocator();
        const ts = whpToStr(ctx, alloc, tv);
        const is_err = std.mem.eql(u8, ts, "error");
        arena.deinit();
        JS_FreeValue(ctx, tv);
        if (!is_err) return jsUndefined();
    }
    const owner = unsafe { JS_GetPropertyStr(ctx, ws, "owner") };
    defer JS_FreeValue(ctx, owner);
    const target = if (whpIsObj(owner)) owner else ws;
    const disp = unsafe { JS_GetPropertyStr(ctx, target, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (JS_IsFunction(ctx, disp)) {
        const args: [1]JSValue = [ ev ];
        const r = unsafe { JS_Call(ctx, disp, target, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

fn whpDispatchWorkerEvent(ctx: *JSContext, global: JSValue, ws: JSValue, ev: JSValue) {
    const done_v = unsafe { JS_GetPropertyStr(ctx, ws, "done") };
    const is_done = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (is_done) {
        const tv = unsafe { JS_GetPropertyStr(ctx, ev, "type") };
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const alloc = arena.allocator();
        const ts = whpToStr(ctx, alloc, tv);
        const is_err = std.mem.eql(u8, ts, "error");
        arena.deinit();
        JS_FreeValue(ctx, tv);
        if (!is_err) return;
    }
    let tdata: [2]JSValue = [ ws, ev ];
    const tfn = unsafe { JS_NewCFunctionData2(ctx, whpDispatchWorkerTask, "", 0, 0, 2, @ptrCast(&tdata[0])) };
    whpEnqueueMessageTask(ctx, global, tfn);
    JS_FreeValue(ctx, tfn);
}

@c fn whpFinishWorkerTask(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    whpFinishWorker(ctx, unsafe { func_data[0] }, unsafe { func_data[1] });
    return jsUndefined();
}

@c fn whpWorkerOnUpstreamFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const wstate = unsafe { func_data[0] };
    const wid = whpGetArg(argc, argv, 0);
    const ev_name_v = whpGetArg(argc, argv, 1);
    const payload_v = whpGetArg(argc, argv, 2);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const ev_name = whpToStr(ctx, alloc, ev_name_v);

    // Handle bridged MessagePort events BEFORE live_workers lookup so ServiceWorkers (not in live_workers) work too.
    if (std.mem.eql(u8, ev_name, "port.message")) {
        const p_z = whpToStrZ(ctx, alloc, payload_v);
        const info = JS_ParseJSON(ctx, p_z.ptr, p_z.len, "<port_msg>");
        if (!jsIsException(info) && whpIsObj(info)) {
            const bid_v = unsafe { JS_GetPropertyStr(ctx, info, "id") };
            let bid_i: i32 = 0;
            * = JS_ToInt32(ctx, &bid_i, bid_v);
            JS_FreeValue(ctx, bid_v);
            const raw_d = unsafe { JS_GetPropertyStr(ctx, info, "data") };
            if (bid_i > 0) {
                let wid_i: i32 = 0;
                * = JS_ToInt32(ctx, &wid_i, wid);
                const prev_wid = whp_current_worker_id;
                whp_current_worker_id = wid_i;
                const dec_d = whpDecodeFromWorker(ctx, global, raw_d);
                whp_current_worker_id = prev_wid;
                if (!jsIsException(dec_d)) {
                    * = deliverBridgedPortMessage(ctx, @as(u32, @intCast(bid_i)), dec_d);
                    JS_FreeValue(ctx, dec_d);
                } else {
                    whpClearExc(ctx);
                }
            }
            JS_FreeValue(ctx, raw_d);
        } else if (jsIsException(info)) {
            whpClearExc(ctx);
        }
        JS_FreeValue(ctx, info);
        return jsUndefined();
    }
    if (std.mem.eql(u8, ev_name, "port.close")) {
        const p_z = whpToStrZ(ctx, alloc, payload_v);
        const info = JS_ParseJSON(ctx, p_z.ptr, p_z.len, "<port_close>");
        if (!jsIsException(info) && whpIsObj(info)) {
            const bid_v = unsafe { JS_GetPropertyStr(ctx, info, "id") };
            let bid_i: i32 = 0;
            * = JS_ToInt32(ctx, &bid_i, bid_v);
            JS_FreeValue(ctx, bid_v);
            if (bid_i > 0) {
                closeBridgedPort(ctx, @as(u32, @intCast(bid_i)));
            }
        } else if (jsIsException(info)) {
            whpClearExc(ctx);
        }
        JS_FreeValue(ctx, info);
        return jsUndefined();
    }

    const live = unsafe { JS_GetPropertyStr(ctx, wstate, "live_workers") };
    defer JS_FreeValue(ctx, live);
    const atom = JS_ValueToAtom(ctx, wid);
    const ws = JS_GetProperty(ctx, live, atom);
    JS_FreeAtom(ctx, atom);
    defer JS_FreeValue(ctx, ws);
    if (!whpIsObj(ws)) return jsUndefined();

    if (std.mem.eql(u8, ev_name, "worker.message")) {
        const data = whpDecodeFromWorker(ctx, global, payload_v);
        defer JS_FreeValue(ctx, data);
        const shared_port = unsafe { JS_GetPropertyStr(ctx, ws, "shared_port") };
        if (whpIsObj(shared_port)) {
            const pm_fn = unsafe { JS_GetPropertyStr(ctx, shared_port, "postMessage") };
            if (JS_IsFunction(ctx, pm_fn)) {
                const pargs: [1]JSValue = [ data ];
                const pr = unsafe { JS_Call(ctx, pm_fn, shared_port, 1, @ptrCast(&pargs[0])) };
                if (jsIsException(pr)) whpClearExc(ctx) else JS_FreeValue(ctx, pr);
            }
            JS_FreeValue(ctx, pm_fn);
            JS_FreeValue(ctx, shared_port);
            return jsUndefined();
        }
        JS_FreeValue(ctx, shared_port);
        const me_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MessageEvent") };
        defer JS_FreeValue(ctx, me_ctor);
        if (JS_IsFunction(ctx, me_ctor)) {
            const init_o = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, init_o, "data", JS_DupValue(ctx, data));
                * = JS_SetPropertyStr(ctx, init_o, "origin", jsNewString(ctx, ""));
            }
            const mt = jsNewString(ctx, "message");
            const cargs: [2]JSValue = [ mt, init_o ];
            const mev = unsafe { JS_CallConstructor(ctx, me_ctor, 2, @ptrCast(&cargs[0])) };
            JS_FreeValue(ctx, mt);
            JS_FreeValue(ctx, init_o);
            if (!jsIsException(mev)) {
                if (jsIsUndefined(data)) {
                    unsafe {
                        * = JS_DefinePropertyValueStr(ctx, mev, "data", jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
                    }
                }
                whpDispatchWorkerEvent(ctx, global, ws, mev);
                JS_FreeValue(ctx, mev);
            } else {
                whpClearExc(ctx);
            }
        }
    } else if (std.mem.eql(u8, ev_name, "worker.error")) {
        const p_z = if (jsToBool(ctx, payload_v)) whpToStrZ(ctx, alloc, payload_v) else whpToStrZ(ctx, alloc, jsNewString(ctx, "{}"));
        let info = JS_ParseJSON(ctx, p_z.ptr, p_z.len, "<worker_err>");
        if (jsIsException(info)) {
            whpClearExc(ctx);
            info = JS_NewObject(ctx);
        }
        defer JS_FreeValue(ctx, info);
        const ee_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ErrorEvent") };
        defer JS_FreeValue(ctx, ee_ctor);
        if (JS_IsFunction(ctx, ee_ctor)) {
            const init_o = JS_NewObject(ctx);
            const im = unsafe { JS_GetPropertyStr(ctx, info, "message") };
            const ifn = unsafe { JS_GetPropertyStr(ctx, info, "filename") };
            const iln = unsafe { JS_GetPropertyStr(ctx, info, "lineno") };
            const icn = unsafe { JS_GetPropertyStr(ctx, info, "colno") };
            unsafe {
                * = JS_SetPropertyStr(ctx, init_o, "message", if (jsToBool(ctx, im)) im else jsNewString(ctx, ""));
                * = JS_SetPropertyStr(ctx, init_o, "filename", if (jsToBool(ctx, ifn)) ifn else jsNewString(ctx, ""));
                * = JS_SetPropertyStr(ctx, init_o, "lineno", if (jsToBool(ctx, iln)) iln else jsInt(0));
                * = JS_SetPropertyStr(ctx, init_o, "colno", if (jsToBool(ctx, icn)) icn else jsInt(0));
                * = JS_SetPropertyStr(ctx, init_o, "cancelable", jsBool(true));
            }
            if (!jsToBool(ctx, im)) JS_FreeValue(ctx, im);
            if (!jsToBool(ctx, ifn)) JS_FreeValue(ctx, ifn);
            if (!jsToBool(ctx, iln)) JS_FreeValue(ctx, iln);
            if (!jsToBool(ctx, icn)) JS_FreeValue(ctx, icn);
            const et = jsNewString(ctx, "error");
            const cargs: [2]JSValue = [ et, init_o ];
            const eev = unsafe { JS_CallConstructor(ctx, ee_ctor, 2, @ptrCast(&cargs[0])) };
            JS_FreeValue(ctx, et);
            JS_FreeValue(ctx, init_o);
            if (!jsIsException(eev)) {
                whpDispatchWorkerEvent(ctx, global, ws, eev);
                JS_FreeValue(ctx, eev);
            } else {
                whpClearExc(ctx);
            }
        }
    } else if (std.mem.eql(u8, ev_name, "worker.closed")) {
        let fdata: [2]JSValue = [ wstate, ws ];
        const tfn = unsafe { JS_NewCFunctionData2(ctx, whpFinishWorkerTask, "", 0, 0, 2, @ptrCast(&fdata[0])) };
        whpEnqueueMessageTask(ctx, global, tfn);
        JS_FreeValue(ctx, tfn);
    }

    return jsUndefined();
}

fn whpStartNativeWorker(ctx: *JSContext, global: JSValue, wstate: JSValue, ws: JSValue, src_val: JSValue) {
    const done_v = unsafe { JS_GetPropertyStr(ctx, ws, "done") };
    const is_done = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (is_done) return;

    const spawn_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_worker_spawn") };
    defer JS_FreeValue(ctx, spawn_fn);
    if (!JS_IsFunction(ctx, spawn_fn)) {
        whpFinishWorker(ctx, wstate, ws);
        const ev = whpNewEvent(ctx, global, "error");
        whpDispatchWorkerEvent(ctx, global, ws, ev);
        JS_FreeValue(ctx, ev);
        return;
    }

    const id_v = unsafe { JS_GetPropertyStr(ctx, ws, "id") };
    const href_v = unsafe { JS_GetPropertyStr(ctx, ws, "href") };
    const proto_v = unsafe { JS_GetPropertyStr(ctx, ws, "protocol") };
    const wname_v = unsafe { JS_GetPropertyStr(ctx, ws, "worker_name") };
    const ua_v = unsafe { JS_GetPropertyStr(ctx, ws, "ua") };
    let orig_v = unsafe { JS_GetPropertyStr(ctx, ws, "origin") };
    {
        let arena_p = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const ps = whpToStr(ctx, arena_p.allocator(), proto_v);
        const is_data = std.mem.eql(u8, ps, "data:");
        arena_p.deinit();
        if (is_data) {
            JS_FreeValue(ctx, orig_v);
            orig_v = jsNewString(ctx, "null");
        }
    }
    JS_FreeValue(ctx, proto_v);
    const bc_part_key_v = unsafe { JS_GetPropertyStr(ctx, ws, "bc_part_key") };
    const is_shared_v = unsafe { JS_GetPropertyStr(ctx, ws, "is_shared") };

    const date_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Date") };
    const now_fn = unsafe { JS_GetPropertyStr(ctx, date_ctor, "now") };
    let empty: [0]JSValue = [];
    const now_v = if (JS_IsFunction(ctx, now_fn)) unsafe { JS_Call(ctx, now_fn, date_ctor, 0, @ptrCast(&empty)) } else jsInt(0);
    JS_FreeValue(ctx, now_fn);
    JS_FreeValue(ctx, date_ctor);

    const worker_csp_raw = unsafe { JS_GetPropertyStr(ctx, ws, "worker_csp") };
    const worker_csp_v = if (!jsIsException(worker_csp_raw) && worker_csp_raw.tag == JS_TAG_STRING) worker_csp_raw else blk: {
        if (jsIsException(worker_csp_raw)) whpClearExc(ctx) else JS_FreeValue(ctx, worker_csp_raw);
        break :blk jsNewString(ctx, "");
    };
    const worker_csp_ro_raw = unsafe { JS_GetPropertyStr(ctx, ws, "worker_csp_ro") };
    const worker_csp_ro_v = if (!jsIsException(worker_csp_ro_raw) && worker_csp_ro_raw.tag == JS_TAG_STRING) worker_csp_ro_raw else blk: {
        if (jsIsException(worker_csp_ro_raw)) whpClearExc(ctx) else JS_FreeValue(ctx, worker_csp_ro_raw);
        break :blk jsNewString(ctx, "");
    };
    const zero_sw_v = jsInt(0);
    const empty_scope_v = jsNewString(ctx, "");
    const is_mod_raw = unsafe { JS_GetPropertyStr(ctx, ws, "is_module") };
    const is_mod_v = if (!jsIsException(is_mod_raw) && is_mod_raw.tag == JS_TAG_INT) is_mod_raw else blk: {
        if (jsIsException(is_mod_raw)) whpClearExc(ctx) else JS_FreeValue(ctx, is_mod_raw);
        break :blk jsInt(0);
    };
    const sargs: [14]JSValue = [ id_v, href_v, wname_v, src_val, ua_v, orig_v, now_v, bc_part_key_v, is_shared_v, zero_sw_v, empty_scope_v, is_mod_v, worker_csp_v, worker_csp_ro_v ];
    let status_v = unsafe { JS_Call(ctx, spawn_fn, global, 14, @ptrCast(&sargs[0])) };
    JS_FreeValue(ctx, empty_scope_v);
    JS_FreeValue(ctx, is_mod_v);
    JS_FreeValue(ctx, worker_csp_v);
    JS_FreeValue(ctx, worker_csp_ro_v);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    let status_s: []const u8 = "ERR";
    if (!jsIsException(status_v)) {
        status_s = whpToStr(ctx, alloc, status_v);
        JS_FreeValue(ctx, status_v);
    } else {
        whpClearExc(ctx);
        JS_FreeValue(ctx, id_v);
        JS_FreeValue(ctx, href_v);
        JS_FreeValue(ctx, wname_v);
        JS_FreeValue(ctx, ua_v);
        JS_FreeValue(ctx, orig_v);
        JS_FreeValue(ctx, bc_part_key_v);
        JS_FreeValue(ctx, is_shared_v);
        JS_FreeValue(ctx, now_v);
        whpFinishWorker(ctx, wstate, ws);
        const ev = whpNewEvent(ctx, global, "error");
        whpDispatchWorkerEvent(ctx, global, ws, ev);
        JS_FreeValue(ctx, ev);
        return;
    }

    if (std.mem.eql(u8, status_s, "NO_SLOT")) {
        let cur_wid: i32 = 1;
        * = JS_ToInt32(ctx, &cur_wid, id_v);
        const live = unsafe { JS_GetPropertyStr(ctx, wstate, "live_workers") };
        const term_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_worker_terminate") };
        if (whpIsObj(live) && JS_IsFunction(ctx, term_fn) && cur_wid > 1) {
            let k: u32 = 1;
            const limit = @as(u32, @intCast(cur_wid));
            while (k < limit) : (k += 1) {
                const old_ws = JS_GetPropertyUint32(ctx, live, k);
                if (whpIsObj(old_ws)) {
                    const od_v = unsafe { JS_GetPropertyStr(ctx, old_ws, "done") };
                    const oc_v = unsafe { JS_GetPropertyStr(ctx, old_ws, "created") };
                    const o_done = jsToBool(ctx, od_v);
                    const o_created = jsToBool(ctx, oc_v);
                    JS_FreeValue(ctx, od_v);
                    JS_FreeValue(ctx, oc_v);
                    if (!o_done && o_created) {
                        whpFinishWorker(ctx, wstate, old_ws);
                        const old_id = unsafe { JS_GetPropertyStr(ctx, old_ws, "id") };
                        const targs: [1]JSValue = [ old_id ];
                        const tr = unsafe { JS_Call(ctx, term_fn, global, 1, @ptrCast(&targs[0])) };
                        if (jsIsException(tr)) whpClearExc(ctx) else JS_FreeValue(ctx, tr);
                        JS_FreeValue(ctx, old_id);
                        JS_FreeValue(ctx, old_ws);
                        break;
                    }
                }
                JS_FreeValue(ctx, old_ws);
            }
            const retry_v = unsafe { JS_Call(ctx, spawn_fn, global, 9, @ptrCast(&sargs[0])) };
            if (!jsIsException(retry_v)) {
                status_s = whpToStr(ctx, alloc, retry_v);
                JS_FreeValue(ctx, retry_v);
            } else {
                whpClearExc(ctx);
                status_s = "ERR";
            }
        }
        JS_FreeValue(ctx, term_fn);
        JS_FreeValue(ctx, live);
    }

    JS_FreeValue(ctx, id_v);
    JS_FreeValue(ctx, href_v);
    JS_FreeValue(ctx, wname_v);
    JS_FreeValue(ctx, ua_v);
    JS_FreeValue(ctx, orig_v);
    JS_FreeValue(ctx, bc_part_key_v);
    JS_FreeValue(ctx, is_shared_v);
    JS_FreeValue(ctx, now_v);

    if (std.mem.eql(u8, status_s, "NO_SLOT")) {
        whpFinishWorker(ctx, wstate, ws);
        const ee_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ErrorEvent") };
        defer JS_FreeValue(ctx, ee_ctor);
        if (JS_IsFunction(ctx, ee_ctor)) {
            const init_o = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, init_o, "message", jsNewString(ctx, "Failed to start worker: no isolate slot is free for this worker"));
                * = JS_SetPropertyStr(ctx, init_o, "cancelable", jsBool(true));
            }
            const et = jsNewString(ctx, "error");
            const cargs: [2]JSValue = [ et, init_o ];
            const eev = unsafe { JS_CallConstructor(ctx, ee_ctor, 2, @ptrCast(&cargs[0])) };
            JS_FreeValue(ctx, et);
            JS_FreeValue(ctx, init_o);
            if (!jsIsException(eev)) {
                whpDispatchWorkerEvent(ctx, global, ws, eev);
                JS_FreeValue(ctx, eev);
            } else {
                whpClearExc(ctx);
            }
        }
        return;
    }

    if (std.mem.eql(u8, status_s, "SYNTAX_ERROR") || std.mem.eql(u8, status_s, "ERR")) {
        whpFinishWorker(ctx, wstate, ws);
        const ev = whpNewEvent(ctx, global, "error");
        whpDispatchWorkerEvent(ctx, global, ws, ev);
        JS_FreeValue(ctx, ev);
        return;
    }

    unsafe { * = JS_SetPropertyStr(ctx, ws, "created", jsBool(true)); }
    const queue = unsafe { JS_GetPropertyStr(ctx, ws, "queue") };
    const ua_queue = unsafe { JS_GetPropertyStr(ctx, ws, "ua_queue") };
    const post_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_worker_post") };
    const wid = unsafe { JS_GetPropertyStr(ctx, ws, "id") };
    if (JS_IsArray(queue) && JS_IsFunction(ctx, post_fn)) {
        const qlen = whpGetArrayLen(ctx, queue);
        let i: u32 = 0;
        while (i < qlen) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, queue, i);
            let inc_ua_v = jsBool(false);
            if (JS_IsArray(ua_queue)) {
                inc_ua_v = JS_GetPropertyUint32(ctx, ua_queue, i);
            }
            const pargs: [3]JSValue = [ wid, item, inc_ua_v ];
            const pr = unsafe { JS_Call(ctx, post_fn, global, 3, @ptrCast(&pargs[0])) };
            if (jsIsException(pr)) whpClearExc(ctx) else JS_FreeValue(ctx, pr);
            JS_FreeValue(ctx, inc_ua_v);
            JS_FreeValue(ctx, item);
        }
    }
    JS_FreeValue(ctx, wid);
    JS_FreeValue(ctx, post_fn);
    JS_FreeValue(ctx, ua_queue);
    JS_FreeValue(ctx, queue);
    unsafe { * = JS_SetPropertyStr(ctx, ws, "queue", JS_NewArray(ctx)); }
    unsafe { * = JS_SetPropertyStr(ctx, ws, "ua_queue", JS_NewArray(ctx)); }

    const pump_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_worker_pump") };
    if (JS_IsFunction(ctx, pump_fn)) {
        let empty2: [0]JSValue = [];
        const r = unsafe { JS_Call(ctx, pump_fn, global, 0, @ptrCast(&empty2)) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, pump_fn);
}

@c fn whpWorkerBlobTextThen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    whpStartNativeWorker(ctx, global, unsafe { func_data[0] }, unsafe { func_data[1] }, whpGetArg(argc, argv, 0));
    return jsUndefined();
}

@c fn whpWorkerFetchErr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wstate = unsafe { func_data[0] };
    const ws = unsafe { func_data[1] };
    whpFinishWorker(ctx, wstate, ws);
    const ev = whpNewEvent(ctx, global, "error");
    whpDispatchWorkerEvent(ctx, global, ws, ev);
    JS_FreeValue(ctx, ev);
    return jsUndefined();
}

@c fn whpWorkerFetchResThen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const wstate = unsafe { func_data[0] };
    const ws = unsafe { func_data[1] };
    const res = whpGetArg(argc, argv, 0);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ok_v = if (whpIsObj(res)) unsafe { JS_GetPropertyStr(ctx, res, "ok") } else jsBool(false);
    const is_ok = jsToBool(ctx, ok_v);
    JS_FreeValue(ctx, ok_v);
    if (!is_ok) {
        whpFinishWorker(ctx, wstate, ws);
        const ev = whpNewEvent(ctx, global, "error");
        whpDispatchWorkerEvent(ctx, global, ws, ev);
        JS_FreeValue(ctx, ev);
        return jsUndefined();
    }

    const txt_fn = unsafe { JS_GetPropertyStr(ctx, res, "text") };
    defer JS_FreeValue(ctx, txt_fn);
    if (!JS_IsFunction(ctx, txt_fn)) return jsUndefined();
    let empty: [0]JSValue = [];
    const tp = unsafe { JS_Call(ctx, txt_fn, res, 0, @ptrCast(&empty)) };
    defer JS_FreeValue(ctx, tp);
    const then_fn = unsafe { JS_GetPropertyStr(ctx, tp, "then") };
    defer JS_FreeValue(ctx, then_fn);
    if (JS_IsFunction(ctx, then_fn)) {
        let fdata: [2]JSValue = [ wstate, ws ];
        const ok_cb = unsafe { JS_NewCFunctionData2(ctx, whpWorkerBlobTextThen, "", 1, 0, 2, @ptrCast(&fdata[0])) };
        const args: [1]JSValue = [ ok_cb ];
        const r = unsafe { JS_Call(ctx, then_fn, tp, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, ok_cb);
        return r;
    }
    return jsUndefined();
}

fn whpWorkerFallbackFetch(ctx: *JSContext, global: JSValue, wstate: JSValue, ws: JSValue, href_v: JSValue) {
    const done_v = unsafe { JS_GetPropertyStr(ctx, ws, "done") };
    const is_done = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (is_done) return;

    const gate_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_script_gate") };
    defer JS_FreeValue(ctx, gate_fn);
    const orig_v = unsafe { JS_GetPropertyStr(ctx, ws, "origin") };
    defer JS_FreeValue(ctx, orig_v);
    const csp_v = unsafe { JS_GetPropertyStr(ctx, ws, "doc_csp") };
    defer JS_FreeValue(ctx, csp_v);

    let source = jsNull();
    defer JS_FreeValue(ctx, source);

    if (JS_IsFunction(ctx, gate_fn)) {
        const w_str = jsNewString(ctx, "worker");
        const e_str = jsNewString(ctx, "");
        const z_str = jsNewString(ctx, "0");
        const gargs: [7]JSValue = [ w_str, orig_v, csp_v, href_v, e_str, e_str, z_str ];
        const gr = unsafe { JS_Call(ctx, gate_fn, global, 7, @ptrCast(&gargs[0])) };
        JS_FreeValue(ctx, w_str);
        JS_FreeValue(ctx, e_str);
        JS_FreeValue(ctx, z_str);
        if (jsIsException(gr) || jsIsNull(gr) || jsIsUndefined(gr)) {
            if (jsIsException(gr)) whpClearExc(ctx) else JS_FreeValue(ctx, gr);
            whpFinishWorker(ctx, wstate, ws);
            const ev = whpNewEvent(ctx, global, "error");
            whpDispatchWorkerEvent(ctx, global, ws, ev);
            JS_FreeValue(ctx, ev);
            return;
        }
        JS_FreeValue(ctx, source);
        source = gr;
    } else {
        let got_src = false;
        const fix_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_fixture_fetch") };
        defer JS_FreeValue(ctx, fix_fn);
        if (JS_IsFunction(ctx, fix_fn)) {
            const emp = jsNewString(ctx, "{}");
            const fargs: [2]JSValue = [ href_v, emp ];
            const fx = unsafe { JS_Call(ctx, fix_fn, global, 2, @ptrCast(&fargs[0])) };
            JS_FreeValue(ctx, emp);
            if (jsIsException(fx) || jsIsNull(fx) || jsIsUndefined(fx)) {
                if (jsIsException(fx)) whpClearExc(ctx) else JS_FreeValue(ctx, fx);
            } else {
                JS_FreeValue(ctx, source);
                source = fx;
                got_src = true;
            }
        }
        if (!got_src) {
            const nfix_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_load_fixture") };
            defer JS_FreeValue(ctx, nfix_fn);
            if (JS_IsFunction(ctx, nfix_fn)) {
                const fargs: [1]JSValue = [ href_v ];
                const nfx = unsafe { JS_Call(ctx, nfix_fn, global, 1, @ptrCast(&fargs[0])) };
                if (jsIsException(nfx) || jsIsNull(nfx) || jsIsUndefined(nfx)) {
                    if (jsIsException(nfx)) whpClearExc(ctx) else JS_FreeValue(ctx, nfx);
                } else {
                    JS_FreeValue(ctx, source);
                    source = nfx;
                    got_src = true;
                }
            }
        }
        if (!got_src) {
            const hg_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_http_get") };
            defer JS_FreeValue(ctx, hg_fn);
            if (JS_IsFunction(ctx, hg_fn)) {
                const gargs: [1]JSValue = [ href_v ];
                const gr2 = unsafe { JS_Call(ctx, hg_fn, global, 1, @ptrCast(&gargs[0])) };
                if (jsIsException(gr2) || jsIsNull(gr2) || jsIsUndefined(gr2)) {
                    if (jsIsException(gr2)) whpClearExc(ctx) else JS_FreeValue(ctx, gr2);
                } else {
                    JS_FreeValue(ctx, source);
                    source = gr2;
                    got_src = true;
                }
            }
        }
        // Fetch worker script response headers to propagate HTTP Content-Security-Policy (e.g. connect-src 'self').
        {
            const hr_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_http_request") };
            if (JS_IsFunction(ctx, hr_fn)) {
                const get_s = jsNewString(ctx, "GET");
                const empty_b = jsNewString(ctx, "");
                const empty_ct = jsNewString(ctx, "");
                const empty_h = jsNewString(ctx, "{}");
                let hargs: [5]JSValue = [ href_v, get_s, empty_b, empty_ct, empty_h ];
                const hres = unsafe { JS_Call(ctx, hr_fn, global, 5, @ptrCast(&hargs[0])) };
                JS_FreeValue(ctx, get_s);
                JS_FreeValue(ctx, empty_b);
                JS_FreeValue(ctx, empty_ct);
                JS_FreeValue(ctx, empty_h);
                if (!jsIsException(hres) && hres.tag == JS_TAG_STRING) {
                    const json_obj = unsafe { JS_GetPropertyStr(ctx, global, "JSON") };
                    if (json_obj.tag == JS_TAG_OBJECT && !jsIsNull(json_obj)) {
                        const parse_fn = unsafe { JS_GetPropertyStr(ctx, json_obj, "parse") };
                        if (JS_IsFunction(ctx, parse_fn)) {
                            let pargs: [1]JSValue = [ hres ];
                            const meta_v = unsafe { JS_Call(ctx, parse_fn, json_obj, 1, @ptrCast(&pargs[0])) };
                            if (!jsIsException(meta_v) && meta_v.tag == JS_TAG_OBJECT && !jsIsNull(meta_v)) {
                                const hdrs_v = unsafe { JS_GetPropertyStr(ctx, meta_v, "headers") };
                                if (!jsIsException(hdrs_v) && hdrs_v.tag == JS_TAG_OBJECT && !jsIsNull(hdrs_v)) {
                                    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
                                    const keys_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "keys") };
                                    if (JS_IsFunction(ctx, keys_fn)) {
                                        let kargs: [1]JSValue = [ hdrs_v ];
                                        const karr = unsafe { JS_Call(ctx, keys_fn, obj_ctor, 1, @ptrCast(&kargs[0])) };
                                        if (!jsIsException(karr) && karr.tag == JS_TAG_OBJECT) {
                                            const lv = unsafe { JS_GetPropertyStr(ctx, karr, "length") };
                                            let klen: i32 = 0;
                                            * = JS_ToInt32(ctx, &klen, lv);
                                            JS_FreeValue(ctx, lv);
                                            let ki: i32 = 0;
                                            while (ki < klen) : (ki += 1) {
                                                const kv = unsafe { JS_GetPropertyUint32(ctx, karr, @intCast(ki)) };
                                                if (kv.tag == JS_TAG_STRING) {
                                                    let kslen: usize = 0;
                                                    const ksptr = JS_ToCStringLen2(ctx, &kslen, kv, 0);
                                                    if (ksptr != null) {
                                                        const ks = unsafe { ksptr.?[0..kslen] };
                                                        const is_csp = std.ascii.eqlIgnoreCase(ks, "content-security-policy");
                                                        const is_csp_ro = std.ascii.eqlIgnoreCase(ks, "content-security-policy-report-only");
                                                        JS_FreeCString(ctx, ksptr);
                                                        if (is_csp || is_csp_ro) {
                                                            const cv = JS_GetProperty(ctx, hdrs_v, JS_ValueToAtom(ctx, kv));
                                                            if (!jsIsException(cv) && cv.tag == JS_TAG_STRING) {
                                                                if (is_csp) {
                                                                    * = unsafe { JS_SetPropertyStr(ctx, ws, "worker_csp", cv) };
                                                                } else {
                                                                    * = unsafe { JS_SetPropertyStr(ctx, ws, "worker_csp_ro", cv) };
                                                                }
                                                            } else if (jsIsException(cv)) {
                                                                whpClearExc(ctx);
                                                            } else {
                                                                JS_FreeValue(ctx, cv);
                                                            }
                                                        }
                                                    }
                                                }
                                                JS_FreeValue(ctx, kv);
                                            }
                                            JS_FreeValue(ctx, karr);
                                        } else if (jsIsException(karr)) {
                                            whpClearExc(ctx);
                                        } else {
                                            JS_FreeValue(ctx, karr);
                                        }
                                    }
                                    JS_FreeValue(ctx, keys_fn);
                                    JS_FreeValue(ctx, obj_ctor);
                                }
                                if (jsIsException(hdrs_v)) whpClearExc(ctx) else JS_FreeValue(ctx, hdrs_v);
                            }
                            if (jsIsException(meta_v)) whpClearExc(ctx) else JS_FreeValue(ctx, meta_v);
                        }
                        JS_FreeValue(ctx, parse_fn);
                    }
                    JS_FreeValue(ctx, json_obj);
                }
                if (jsIsException(hres)) whpClearExc(ctx) else JS_FreeValue(ctx, hres);
            } else if (jsIsException(hr_fn)) {
                whpClearExc(ctx);
            }
            JS_FreeValue(ctx, hr_fn);
        }
        if (!got_src) {
            {
                const owner_win_v = unsafe { JS_GetPropertyStr(ctx, ws, "owner_win") };
                defer JS_FreeValue(ctx, owner_win_v);
                const is_mod_v = unsafe { JS_GetPropertyStr(ctx, ws, "is_module") };
                defer JS_FreeValue(ctx, is_mod_v);
                let is_mod_i: i32 = 0;
                if (!jsIsException(is_mod_v)) {
                    * = JS_ToInt32(ctx, &is_mod_i, is_mod_v);
                } else {
                    whpClearExc(ctx);
                }
                const initiator_type: []const u8 = if (is_mod_i != 0) "script" else "other";
                let href_len: usize = 0;
                const href_ptr = JS_ToCStringLen2(ctx, &href_len, href_v, 0);
                if (href_ptr != null) {
                    defer JS_FreeCString(ctx, href_ptr);
                    const href_s = unsafe { href_ptr.?[0..href_len] };
                    const rt_win = if (owner_win_v.tag == JS_TAG_OBJECT && !jsIsNull(owner_win_v)) owner_win_v else global;
                    recordResourceTimingForWindow(ctx, rt_win, href_s, initiator_type, 0);
                }
            }
            whpFinishWorker(ctx, wstate, ws);
            const ev = whpNewEvent(ctx, global, "error");
            whpDispatchWorkerEvent(ctx, global, ws, ev);
            JS_FreeValue(ctx, ev);
            return;
        }
    }

    const final_src = if (jsIsNull(source) || jsIsUndefined(source)) jsNewString(ctx, "") else JS_DupValue(ctx, source);
    {
        const owner_win_v = unsafe { JS_GetPropertyStr(ctx, ws, "owner_win") };
        defer JS_FreeValue(ctx, owner_win_v);
        const is_mod_v = unsafe { JS_GetPropertyStr(ctx, ws, "is_module") };
        defer JS_FreeValue(ctx, is_mod_v);
        let is_mod_i: i32 = 0;
        if (!jsIsException(is_mod_v)) {
            * = JS_ToInt32(ctx, &is_mod_i, is_mod_v);
        } else {
            whpClearExc(ctx);
        }
        const initiator_type: []const u8 = if (is_mod_i != 0) "script" else "other";
        let href_len: usize = 0;
        const href_ptr = JS_ToCStringLen2(ctx, &href_len, href_v, 0);
        if (href_ptr != null) {
            defer JS_FreeCString(ctx, href_ptr);
            const href_s = unsafe { href_ptr.?[0..href_len] };
            const rt_win = if (owner_win_v.tag == JS_TAG_OBJECT && !jsIsNull(owner_win_v)) owner_win_v else global;
            recordResourceTimingForWindow(ctx, rt_win, href_s, initiator_type, 0);
        }
    }
    whpStartNativeWorker(ctx, global, wstate, ws, final_src);
    JS_FreeValue(ctx, final_src);
}

@c fn whpWorkerSwFetchFallback(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = unsafe { func_data[3] };
    whpWorkerFallbackFetch(ctx, global, unsafe { func_data[0] }, unsafe { func_data[1] }, unsafe { func_data[2] });
    return jsUndefined();
}

@c fn whpWorkerSwFetchThen(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const wstate = unsafe { func_data[0] };
    const ws = unsafe { func_data[1] };
    const href_v = unsafe { func_data[2] };
    const global = unsafe { func_data[3] };

    const done_v = unsafe { JS_GetPropertyStr(ctx, ws, "done") };
    const is_done = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (is_done) return jsUndefined();

    const sw_res = whpGetArg(argc, argv, 0);
    if (whpIsObj(sw_res)) {
        const resp_v = unsafe { JS_GetPropertyStr(ctx, sw_res, "responded") };
        const responded = jsToBool(ctx, resp_v);
        JS_FreeValue(ctx, resp_v);
        const err_v = unsafe { JS_GetPropertyStr(ctx, sw_res, "error") };
        const has_err = jsToBool(ctx, err_v);
        JS_FreeValue(ctx, err_v);
        if (responded) {
            let should_fail = has_err;
            if (!should_fail) {
                const st_v = unsafe { JS_GetPropertyStr(ctx, sw_res, "status") };
                let st_i: i32 = 200;
                if (jsIsException(st_v)) {
                    whpClearExc(ctx);
                    should_fail = true;
                } else {
                    if (!jsIsUndefined(st_v) && !jsIsNull(st_v)) {
                        * = JS_ToInt32(ctx, &st_i, st_v);
                    }
                    JS_FreeValue(ctx, st_v);
                    if (st_i < 200 || st_i >= 300) should_fail = true;
                }
            }
            if (!should_fail) {
                const rt_v = unsafe { JS_GetPropertyStr(ctx, sw_res, "type") };
                if (jsIsException(rt_v)) {
                    whpClearExc(ctx);
                } else if (rt_v.tag == JS_TAG_STRING) {
                    let rt_len: usize = 0;
                    const rt_p = JS_ToCStringLen2(ctx, &rt_len, rt_v, 0);
                    if (rt_p != null) {
                        const rt_s = unsafe { rt_p.?[0..rt_len] };
                        if (std.mem.eql(u8, rt_s, "cors") || std.mem.eql(u8, rt_s, "opaque") || std.mem.eql(u8, rt_s, "opaqueredirect") || std.mem.eql(u8, rt_s, "error")) {
                            should_fail = true;
                        }
                        JS_FreeCString(ctx, rt_p);
                    }
                    JS_FreeValue(ctx, rt_v);
                } else {
                    JS_FreeValue(ctx, rt_v);
                }
            }
            if (!should_fail) {
                const body_v = unsafe { JS_GetPropertyStr(ctx, sw_res, "body") };
                defer JS_FreeValue(ctx, body_v);
                if (body_v.tag == JS_TAG_STRING) {
                    whpStartNativeWorker(ctx, global, wstate, ws, body_v);
                    return jsUndefined();
                }
            }
            whpFinishWorker(ctx, wstate, ws);
            const ev = whpNewEvent(ctx, global, "error");
            whpDispatchWorkerEvent(ctx, global, ws, ev);
            JS_FreeValue(ctx, ev);
            return jsUndefined();
        }
    }
    whpWorkerFallbackFetch(ctx, global, wstate, ws, href_v);
    return jsUndefined();
}

// func_data[0] = wstate, func_data[1] = ws
@c fn whpWorkerStartMicrotask(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const wstate = unsafe { func_data[0] };
    const ws = unsafe { func_data[1] };
    const done_v = unsafe { JS_GetPropertyStr(ctx, ws, "done") };
    const is_done = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (is_done) return jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const is_oopif_v = unsafe { JS_GetPropertyStr(ctx, ws, "is_oopif") };
    const is_oopif = jsToBool(ctx, is_oopif_v);
    JS_FreeValue(ctx, is_oopif_v);
    if (is_oopif) {
        whpFinishWorker(ctx, wstate, ws);
        const ee_ctor = unsafe { JS_GetPropertyStr(ctx, global, "ErrorEvent") };
        defer JS_FreeValue(ctx, ee_ctor);
        if (JS_IsFunction(ctx, ee_ctor)) {
            const init_o = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, init_o, "message", jsNewString(ctx, "Failed to start worker: no isolate slot is free for this worker"));
                * = JS_SetPropertyStr(ctx, init_o, "cancelable", jsBool(true));
            }
            const et = jsNewString(ctx, "error");
            const cargs: [2]JSValue = [ et, init_o ];
            const eev = unsafe { JS_CallConstructor(ctx, ee_ctor, 2, @ptrCast(&cargs[0])) };
            JS_FreeValue(ctx, et);
            JS_FreeValue(ctx, init_o);
            if (!jsIsException(eev)) {
                whpDispatchWorkerEvent(ctx, global, ws, eev);
                JS_FreeValue(ctx, eev);
            } else {
                whpClearExc(ctx);
            }
        }
        return jsUndefined();
    }

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const proto_v = unsafe { JS_GetPropertyStr(ctx, ws, "protocol") };
    const proto_s = whpToStr(ctx, alloc, proto_v);
    JS_FreeValue(ctx, proto_v);

    const href_v = unsafe { JS_GetPropertyStr(ctx, ws, "href") };
    defer JS_FreeValue(ctx, href_v);
    const orig_v = unsafe { JS_GetPropertyStr(ctx, ws, "origin") };
    defer JS_FreeValue(ctx, orig_v);
    const csp_v = unsafe { JS_GetPropertyStr(ctx, ws, "doc_csp") };
    defer JS_FreeValue(ctx, csp_v);
    const csp_s = whpToStr(ctx, alloc, csp_v);

    const gate_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_script_gate") };
    defer JS_FreeValue(ctx, gate_fn);
    const intercept_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_should_intercept_fetch") };
    defer JS_FreeValue(ctx, intercept_fn);

    let should_intercept = false;
    if (JS_IsFunction(ctx, intercept_fn)) {
        const sc_str = jsNewString(ctx, "Script");
        const iargs: [2]JSValue = [ href_v, sc_str ];
        const ir = unsafe { JS_Call(ctx, intercept_fn, global, 2, @ptrCast(&iargs[0])) };
        JS_FreeValue(ctx, sc_str);
        if (!jsIsException(ir)) should_intercept = jsToBool(ctx, ir) else whpClearExc(ctx);
        JS_FreeValue(ctx, ir);
    }

    let source = jsNull();
    defer JS_FreeValue(ctx, source);

    if (csp_s.len > 0 && JS_IsFunction(ctx, gate_fn)) {
        const w_str = jsNewString(ctx, "worker");
        const e_str = jsNewString(ctx, "");
        const z_str = jsNewString(ctx, "0");
        const gargs: [7]JSValue = [ w_str, orig_v, csp_v, href_v, e_str, e_str, z_str ];
        const gr = unsafe { JS_Call(ctx, gate_fn, global, 7, @ptrCast(&gargs[0])) };
        JS_FreeValue(ctx, w_str);
        JS_FreeValue(ctx, e_str);
        JS_FreeValue(ctx, z_str);
        if (jsIsException(gr)) {
            whpClearExc(ctx);
            whpFinishWorker(ctx, wstate, ws);
            const ev = whpNewEvent(ctx, global, "error");
            whpDispatchWorkerEvent(ctx, global, ws, ev);
            JS_FreeValue(ctx, ev);
            return jsUndefined();
        }
        if (jsIsNull(gr) || jsIsUndefined(gr)) {
            JS_FreeValue(ctx, gr);
            whpFinishWorker(ctx, wstate, ws);
            const ev = whpNewEvent(ctx, global, "error");
            whpDispatchWorkerEvent(ctx, global, ws, ev);
            JS_FreeValue(ctx, ev);
            return jsUndefined();
        }
        if (!std.mem.eql(u8, proto_s, "blob:") && !std.mem.eql(u8, proto_s, "data:") && !should_intercept) {
            JS_FreeValue(ctx, source);
            source = gr;
        } else {
            JS_FreeValue(ctx, gr);
        }
    }

    if (jsIsNull(source)) {
        if (std.mem.eql(u8, proto_s, "blob:")) {
            const reg = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_blob_registry") };
            defer JS_FreeValue(ctx, reg);
            const get_fn = if (whpIsObj(reg)) unsafe { JS_GetPropertyStr(ctx, reg, "get") } else jsUndefined();
            defer JS_FreeValue(ctx, get_fn);
            let blob_obj = jsUndefined();
            if (JS_IsFunction(ctx, get_fn)) {
                const bargs: [1]JSValue = [ href_v ];
                blob_obj = unsafe { JS_Call(ctx, get_fn, reg, 1, @ptrCast(&bargs[0])) };
                if (jsIsException(blob_obj)) {
                    whpClearExc(ctx);
                    blob_obj = jsUndefined();
                }
            }
            defer JS_FreeValue(ctx, blob_obj);
            if (!whpIsObj(blob_obj)) {
                whpFinishWorker(ctx, wstate, ws);
                const ev = whpNewEvent(ctx, global, "error");
                whpDispatchWorkerEvent(ctx, global, ws, ev);
                JS_FreeValue(ctx, ev);
                return jsUndefined();
            }
            const txt_fn = unsafe { JS_GetPropertyStr(ctx, blob_obj, "text") };
            defer JS_FreeValue(ctx, txt_fn);
            if (JS_IsFunction(ctx, txt_fn)) {
                let empty: [0]JSValue = [];
                const tval = unsafe { JS_Call(ctx, txt_fn, blob_obj, 0, @ptrCast(&empty)) };
                if (!jsIsException(tval)) {
                    const prom = whpPromiseResolve(ctx, global, tval);
                    const then_fn = unsafe { JS_GetPropertyStr(ctx, prom, "then") };
                    if (JS_IsFunction(ctx, then_fn)) {
                        let fdata: [2]JSValue = [ wstate, ws ];
                        const ok_cb = unsafe { JS_NewCFunctionData2(ctx, whpWorkerBlobTextThen, "", 1, 0, 2, @ptrCast(&fdata[0])) };
                        const err_cb = unsafe { JS_NewCFunctionData2(ctx, whpWorkerFetchErr, "", 0, 0, 2, @ptrCast(&fdata[0])) };
                        const thargs: [2]JSValue = [ ok_cb, err_cb ];
                        const tr = unsafe { JS_Call(ctx, then_fn, prom, 2, @ptrCast(&thargs[0])) };
                        if (jsIsException(tr)) whpClearExc(ctx) else JS_FreeValue(ctx, tr);
                        JS_FreeValue(ctx, ok_cb);
                        JS_FreeValue(ctx, err_cb);
                    }
                    JS_FreeValue(ctx, then_fn);
                    JS_FreeValue(ctx, prom);
                } else {
                    whpClearExc(ctx);
                }
                JS_FreeValue(ctx, tval);
            }
            return jsUndefined();
        } else if (std.mem.eql(u8, proto_s, "data:")) {
            JS_FreeValue(ctx, source);
            source = whpDecodeDataUrl(ctx, global, href_v);
        } else {
            const ctrl_wid_v = unsafe { JS_GetPropertyStr(ctx, ws, "controller_wid") };
            let ctrl_wid: i32 = 0;
            if (!jsIsException(ctrl_wid_v) && !jsIsUndefined(ctrl_wid_v) && !jsIsNull(ctrl_wid_v)) {
                * = JS_ToInt32(ctx, &ctrl_wid, ctrl_wid_v);
            } else if (jsIsException(ctrl_wid_v)) {
                whpClearExc(ctx);
            }
            JS_FreeValue(ctx, ctrl_wid_v);
            const sw_fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_host_fetch") };
            defer JS_FreeValue(ctx, sw_fetch_fn);
            if (ctrl_wid > 0 && JS_IsFunction(ctx, sw_fetch_fn)) {
                let cid_v = unsafe { JS_GetPropertyStr(ctx, ws, "client_id") };
                if (jsIsException(cid_v) || cid_v.tag != JS_TAG_STRING) {
                    if (jsIsException(cid_v)) whpClearExc(ctx) else JS_FreeValue(ctx, cid_v);
                    cid_v = jsNewString(ctx, "");
                }
                const method_v = jsNewString(ctx, "GET");
                const hdrs_v = jsNewString(ctx, "{}");
                const is_sh_v = unsafe { JS_GetPropertyStr(ctx, ws, "is_shared") };
                let is_sh = false;
                if (jsIsException(is_sh_v)) {
                    whpClearExc(ctx);
                } else {
                    is_sh = jsToBool(ctx, is_sh_v);
                    JS_FreeValue(ctx, is_sh_v);
                }
                const opts_obj = JS_NewObject(ctx);
                unsafe {
                    * = JS_SetPropertyStr(ctx, opts_obj, "destination", jsNewString(ctx, if (is_sh) "sharedworker" else "worker"));
                    * = JS_SetPropertyStr(ctx, opts_obj, "resultingClientId", JS_DupValue(ctx, cid_v));
                }
                let opts_arg = JS_JSONStringify(ctx, opts_obj, jsUndefined(), jsUndefined());
                JS_FreeValue(ctx, opts_obj);
                if (jsIsException(opts_arg)) {
                    whpClearExc(ctx);
                    opts_arg = jsNewString(ctx, "{}");
                }
                let owner_cid_v = jsNewString(ctx, "");
                {
                    let src_win = unsafe { JS_GetPropertyStr(ctx, ws, "owner_win") };
                    if (jsIsException(src_win) || !whpIsObj(src_win)) {
                        if (jsIsException(src_win)) whpClearExc(ctx) else JS_FreeValue(ctx, src_win);
                        src_win = JS_DupValue(ctx, global);
                    }
                    let oc_v = unsafe { JS_GetPropertyStr(ctx, src_win, "__capsurf_sw_client_id") };
                    if (jsIsException(oc_v) || oc_v.tag != JS_TAG_STRING) {
                        if (jsIsException(oc_v)) whpClearExc(ctx) else JS_FreeValue(ctx, oc_v);
                        const init_fc = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_init_focus_tracking") };
                        if (JS_IsFunction(ctx, init_fc)) {
                            let dargs: [1]JSValue = [src_win];
                            const ir = unsafe { JS_Call(ctx, init_fc, global, 1, @ptrCast(&dargs[0])) };
                            if (jsIsException(ir)) whpClearExc(ctx) else JS_FreeValue(ctx, ir);
                        }
                        if (jsIsException(init_fc)) whpClearExc(ctx) else JS_FreeValue(ctx, init_fc);
                        oc_v = unsafe { JS_GetPropertyStr(ctx, src_win, "__capsurf_sw_client_id") };
                    }
                    if (!jsIsException(oc_v) && oc_v.tag == JS_TAG_STRING) {
                        JS_FreeValue(ctx, owner_cid_v);
                        owner_cid_v = oc_v;
                    } else {
                        if (jsIsException(oc_v)) whpClearExc(ctx) else JS_FreeValue(ctx, oc_v);
                    }
                    JS_FreeValue(ctx, src_win);
                }
                const sw_args: [6]JSValue = [ jsInt(ctrl_wid), href_v, method_v, hdrs_v, owner_cid_v, opts_arg ];
                const sw_prom = unsafe { JS_Call(ctx, sw_fetch_fn, global, 6, @ptrCast(&sw_args[0])) };
                JS_FreeValue(ctx, opts_arg);
                JS_FreeValue(ctx, method_v);
                JS_FreeValue(ctx, hdrs_v);
                JS_FreeValue(ctx, owner_cid_v);
                JS_FreeValue(ctx, cid_v);
                if (!jsIsException(sw_prom) && whpIsObj(sw_prom)) {
                    // Wrap cross-realm SW Promise into caller realm so C callbacks get main ctx.
                    let local_prom = JS_DupValue(ctx, sw_prom);
                    const p_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
                    if (whpIsObj(p_ctor) || JS_IsFunction(ctx, p_ctor)) {
                        const p_res = unsafe { JS_GetPropertyStr(ctx, p_ctor, "resolve") };
                        if (JS_IsFunction(ctx, p_res)) {
                            const pr_args: [1]JSValue = [ sw_prom ];
                            const wrapped = unsafe { JS_Call(ctx, p_res, p_ctor, 1, @ptrCast(&pr_args[0])) };
                            if (!jsIsException(wrapped) && whpIsObj(wrapped)) {
                                JS_FreeValue(ctx, local_prom);
                                local_prom = wrapped;
                            } else {
                                if (jsIsException(wrapped)) whpClearExc(ctx) else JS_FreeValue(ctx, wrapped);
                            }
                        }
                        JS_FreeValue(ctx, p_res);
                    }
                    JS_FreeValue(ctx, p_ctor);
                    const then_fn = unsafe { JS_GetPropertyStr(ctx, local_prom, "then") };
                    if (JS_IsFunction(ctx, then_fn)) {
                        let fdata: [4]JSValue = [ wstate, ws, href_v, global ];
                        const ok_cb = unsafe { JS_NewCFunctionData2(ctx, whpWorkerSwFetchThen, "", 1, 0, 4, @ptrCast(&fdata[0])) };
                        const err_cb = unsafe { JS_NewCFunctionData2(ctx, whpWorkerSwFetchFallback, "", 0, 0, 4, @ptrCast(&fdata[0])) };
                        const thargs: [2]JSValue = [ ok_cb, err_cb ];
                        const tr = unsafe { JS_Call(ctx, then_fn, local_prom, 2, @ptrCast(&thargs[0])) };
                        if (jsIsException(tr)) whpClearExc(ctx) else JS_FreeValue(ctx, tr);
                        JS_FreeValue(ctx, ok_cb);
                        JS_FreeValue(ctx, err_cb);
                        JS_FreeValue(ctx, then_fn);
                        JS_FreeValue(ctx, local_prom);
                        JS_FreeValue(ctx, sw_prom);
                        return jsUndefined();
                    }
                    JS_FreeValue(ctx, then_fn);
                    JS_FreeValue(ctx, local_prom);
                } else if (jsIsException(sw_prom)) {
                    whpClearExc(ctx);
                }
                JS_FreeValue(ctx, sw_prom);
            }
            const fetch_fn = unsafe { JS_GetPropertyStr(ctx, global, "fetch") };
            defer JS_FreeValue(ctx, fetch_fn);
            if (should_intercept && JS_IsFunction(ctx, fetch_fn)) {
                const opts = JS_NewObject(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, opts, "_resourceType", jsNewString(ctx, "script")); }
                const fargs: [2]JSValue = [ href_v, opts ];
                const fp = unsafe { JS_Call(ctx, fetch_fn, global, 2, @ptrCast(&fargs[0])) };
                JS_FreeValue(ctx, opts);
                if (!jsIsException(fp)) {
                    const then_fn = unsafe { JS_GetPropertyStr(ctx, fp, "then") };
                    if (JS_IsFunction(ctx, then_fn)) {
                        let fdata: [2]JSValue = [ wstate, ws ];
                        const ok_cb = unsafe { JS_NewCFunctionData2(ctx, whpWorkerFetchResThen, "", 1, 0, 2, @ptrCast(&fdata[0])) };
                        const err_cb = unsafe { JS_NewCFunctionData2(ctx, whpWorkerFetchErr, "", 0, 0, 2, @ptrCast(&fdata[0])) };
                        const thargs: [2]JSValue = [ ok_cb, err_cb ];
                        const tr = unsafe { JS_Call(ctx, then_fn, fp, 2, @ptrCast(&thargs[0])) };
                        if (jsIsException(tr)) whpClearExc(ctx) else JS_FreeValue(ctx, tr);
                        JS_FreeValue(ctx, ok_cb);
                        JS_FreeValue(ctx, err_cb);
                    }
                    JS_FreeValue(ctx, then_fn);
                } else {
                    whpClearExc(ctx);
                }
                JS_FreeValue(ctx, fp);
                return jsUndefined();
            } else {
                whpWorkerFallbackFetch(ctx, global, wstate, ws, href_v);
                return jsUndefined();
            }
        }
    }

    const final_src = if (jsIsNull(source) || jsIsUndefined(source)) jsNewString(ctx, "") else JS_DupValue(ctx, source);
    {
        const owner_win_v = unsafe { JS_GetPropertyStr(ctx, ws, "owner_win") };
        defer JS_FreeValue(ctx, owner_win_v);
        const is_mod_v = unsafe { JS_GetPropertyStr(ctx, ws, "is_module") };
        defer JS_FreeValue(ctx, is_mod_v);
        let is_mod_i: i32 = 0;
        if (!jsIsException(is_mod_v)) {
            * = JS_ToInt32(ctx, &is_mod_i, is_mod_v);
        } else {
            whpClearExc(ctx);
        }
        const initiator_type: []const u8 = if (is_mod_i != 0) "script" else "other";
        let href_len: usize = 0;
        const href_ptr = JS_ToCStringLen2(ctx, &href_len, href_v, 0);
        if (href_ptr != null) {
            defer JS_FreeCString(ctx, href_ptr);
            const href_s = unsafe { href_ptr.?[0..href_len] };
            const rt_win = if (owner_win_v.tag == JS_TAG_OBJECT && !jsIsNull(owner_win_v)) owner_win_v else global;
            recordResourceTimingForWindow(ctx, rt_win, href_s, initiator_type, 0);
        }
    }
    whpStartNativeWorker(ctx, global, wstate, ws, final_src);
    JS_FreeValue(ctx, final_src);
    return jsUndefined();
}

// func_data[0] = wstate
@c fn whpWorkerCtorFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Worker': 1 argument required, but only 0 present.");
    }
    const wstate = unsafe { func_data[0] };
    if (!JS_IsFunction(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Worker': Please use the 'new' operator.");
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const script_url_v = unsafe { argv[0] };
    const options_v = whpGetArg(argc, argv, 1);

    let is_module: bool = false;
    if (whpIsObj(options_v)) {
        const tv = unsafe { JS_GetPropertyStr(ctx, options_v, "type") };
        if (jsIsException(tv)) {
            whpClearExc(ctx);
        } else if (!jsIsUndefined(tv)) {
            const ts = whpToStr(ctx, alloc, tv);
            if (std.mem.eql(u8, ts, "module")) {
                is_module = true;
            }
            JS_FreeValue(ctx, tv);
        } else {
            JS_FreeValue(ctx, tv);
        }
    }

    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    const base_v = whpCurrentDocBase(ctx, global);
    defer JS_FreeValue(ctx, base_v);
    const sink_name: []const u8 = if (magic == 1) "SharedWorker constructor" else "Worker constructor";
    const checked_url_v = ttRequireScriptUrl(ctx, script_url_v, sink_name);
    if (jsIsException(checked_url_v)) return checked_url_v;
    defer JS_FreeValue(ctx, checked_url_v);
    const su_s = whpToStr(ctx, alloc, checked_url_v);
    const su_v = jsNewString(ctx, su_s);
    const uargs: [2]JSValue = [ su_v, base_v ];
    const parsed_url = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
    JS_FreeValue(ctx, su_v);
    if (jsIsException(parsed_url)) {
        whpClearExc(ctx);
        const msg = std.fmt.allocPrint(alloc, "Failed to construct 'Worker': The URL '{s}' is invalid.", .{su_s}) catch "Invalid URL";
        const de = whpNewDOMException(ctx, global, msg, "SyntaxError");
        return JS_Throw(ctx, de);
    }
    defer JS_FreeValue(ctx, parsed_url);

    const href_v = unsafe { JS_GetPropertyStr(ctx, parsed_url, "href") };
    defer JS_FreeValue(ctx, href_v);
    const proto_v = unsafe { JS_GetPropertyStr(ctx, parsed_url, "protocol") };
    defer JS_FreeValue(ctx, proto_v);
    const proto_s = whpToStr(ctx, alloc, proto_v);
    const href_s = whpToStr(ctx, alloc, href_v);

    const orig_v = whpCurrentDocOrigin(ctx, global);
    defer JS_FreeValue(ctx, orig_v);
    const orig_s = whpToStr(ctx, alloc, orig_v);

    let same_origin = std.mem.eql(u8, proto_s, "data:");
    if (!same_origin && std.mem.eql(u8, proto_s, "blob:")) {
        const reg = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_blob_registry") };
        if (whpIsObj(reg)) {
            const has_fn = unsafe { JS_GetPropertyStr(ctx, reg, "has") };
            if (JS_IsFunction(ctx, has_fn)) {
                const hargs: [1]JSValue = [ href_v ];
                const hr = unsafe { JS_Call(ctx, has_fn, reg, 1, @ptrCast(&hargs[0])) };
                if (!jsIsException(hr)) same_origin = jsToBool(ctx, hr) else whpClearExc(ctx);
                JS_FreeValue(ctx, hr);
            }
            JS_FreeValue(ctx, has_fn);
        }
        JS_FreeValue(ctx, reg);
    }
    if (!same_origin && (std.mem.eql(u8, proto_s, "http:") || std.mem.eql(u8, proto_s, "https:"))) {
        const u_orig_v = whpSafeUrlOrigin(ctx, global, href_v);
        const u_orig_s = whpToStr(ctx, alloc, u_orig_v);
        JS_FreeValue(ctx, u_orig_v);
        same_origin = std.mem.eql(u8, u_orig_s, orig_s);
    }

    if (!same_origin) {
        const msg = std.fmt.allocPrint(alloc, "Failed to construct 'Worker': Script at '{s}' cannot be accessed from origin '{s}'.", .{ href_s, orig_s }) catch "SecurityError";
        const de = whpNewDOMException(ctx, global, msg, "SecurityError");
        return JS_Throw(ctx, de);
    }

    const worker_obj = JS_NewObject(ctx);
    if (jsIsException(worker_obj)) return worker_obj;
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, this_val, "prototype") };
    if (whpIsObj(nt_proto)) {
        * = JS_SetPrototype(ctx, worker_obj, nt_proto);
    } else {
        const w_ctor = unsafe { JS_GetPropertyStr(ctx, wstate, "worker_ctor") };
        const fallback_proto = unsafe { JS_GetPropertyStr(ctx, w_ctor, "prototype") };
        if (whpIsObj(fallback_proto)) * = JS_SetPrototype(ctx, worker_obj, fallback_proto);
        JS_FreeValue(ctx, fallback_proto);
        JS_FreeValue(ctx, w_ctor);
    }
    JS_FreeValue(ctx, nt_proto);
    whpCallEventTargetInit(ctx, global, worker_obj);

    const nid_v = unsafe { JS_GetPropertyStr(ctx, wstate, "next_wid") };
    let id_i: i32 = 1;
    * = JS_ToInt32(ctx, &id_i, nid_v);
    JS_FreeValue(ctx, nid_v);
    unsafe { * = JS_SetPropertyStr(ctx, wstate, "next_wid", jsInt(id_i + 1)); }

    let wname_s: []const u8 = "";
    let opts_oopif = false;
    if (whpIsObj(options_v)) {
        const nv = unsafe { JS_GetPropertyStr(ctx, options_v, "name") };
        if (!jsIsUndefined(nv)) wname_s = whpToStr(ctx, alloc, nv);
        JS_FreeValue(ctx, nv);
        const ov = unsafe { JS_GetPropertyStr(ctx, options_v, "__capsurf_oopif") };
        opts_oopif = jsToBool(ctx, ov);
        JS_FreeValue(ctx, ov);
    }

    let is_oopif = opts_oopif;
    if (!is_oopif) {
        const owner_w = whpGetActiveOwnerWindow(ctx, global);
        if (whpIsObj(owner_w)) {
            const io = unsafe { JS_GetPropertyStr(ctx, owner_w, "__capsurf_is_oopif") };
            is_oopif = !jsIsException(io) && jsToBool(ctx, io);
            if (jsIsException(io)) whpClearExc(ctx) else JS_FreeValue(ctx, io);
        }
        JS_FreeValue(ctx, owner_w);
    }
    if (!is_oopif) {
        const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
        if (whpIsObj(gt)) {
            const io = unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_is_oopif") };
            is_oopif = jsToBool(ctx, io);
            JS_FreeValue(ctx, io);
            if (!is_oopif) {
                const sf = unsafe { JS_GetPropertyStr(ctx, gt, "self") };
                if (whpIsObj(sf)) {
                    const sio = unsafe { JS_GetPropertyStr(ctx, sf, "__capsurf_is_oopif") };
                    is_oopif = jsToBool(ctx, sio);
                    JS_FreeValue(ctx, sio);
                }
                JS_FreeValue(ctx, sf);
            }
        }
        JS_FreeValue(ctx, gt);
    }

    if (is_oopif && std.mem.eql(u8, orig_s, "null") && std.mem.eql(u8, proto_s, "blob:")) {
        is_oopif = false;
    }

    let ua_v = jsNewString(ctx, "");
    const nav = unsafe { JS_GetPropertyStr(ctx, global, "navigator") };
    if (whpIsObj(nav)) {
        const nav_ua = unsafe { JS_GetPropertyStr(ctx, nav, "userAgent") };
        if (jsToBool(ctx, nav_ua)) {
            JS_FreeValue(ctx, ua_v);
            ua_v = nav_ua;
        } else {
            JS_FreeValue(ctx, nav_ua);
        }
    }
    JS_FreeValue(ctx, nav);

    let doc_csp_v = jsNewString(ctx, "");
    const gt2 = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (whpIsObj(gt2)) {
        const dc = unsafe { JS_GetPropertyStr(ctx, gt2, "__capsurf_doc_csp") };
        if (jsToBool(ctx, dc)) {
            JS_FreeValue(ctx, doc_csp_v);
            doc_csp_v = dc;
        } else {
            JS_FreeValue(ctx, dc);
        }
    }
    JS_FreeValue(ctx, gt2);

    const next_wcid_v = unsafe { JS_GetPropertyStr(ctx, wstate, "next_worker_cid") };
    let wcid_num: i32 = 1;
    if (!jsIsException(next_wcid_v) && !jsIsUndefined(next_wcid_v) && !jsIsNull(next_wcid_v)) {
        * = JS_ToInt32(ctx, &wcid_num, next_wcid_v);
        if (wcid_num <= 0) wcid_num = 1;
    } else if (jsIsException(next_wcid_v)) {
        whpClearExc(ctx);
    }
    JS_FreeValue(ctx, next_wcid_v);
    unsafe { * = JS_SetPropertyStr(ctx, wstate, "next_worker_cid", jsInt(wcid_num + 1)); }
    const wcid_s = std.fmt.allocPrint(alloc, "sw-worker-{d}", .{ wcid_num }) catch "sw-worker-1";

    const ctrl_url_v = if (std.mem.eql(u8, proto_s, "blob:")) base_v else href_v;
    let ctrl_wid: i32 = 0;
    if (!std.mem.eql(u8, proto_s, "data:")) {
        const find_ctrl_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_find_controller_for_url") };
        if (JS_IsFunction(ctx, find_ctrl_fn)) {
            const cargs_w: [1]JSValue = [ ctrl_url_v ];
            const cr_v = unsafe { JS_Call(ctx, find_ctrl_fn, global, 1, @ptrCast(&cargs_w[0])) };
            if (jsIsException(cr_v)) {
                whpClearExc(ctx);
            } else {
                * = JS_ToInt32(ctx, &ctrl_wid, cr_v);
                JS_FreeValue(ctx, cr_v);
            }
        } else if (jsIsException(find_ctrl_fn)) {
            whpClearExc(ctx);
        }
        JS_FreeValue(ctx, find_ctrl_fn);
    }

    const owner_w_for_ws = whpGetActiveOwnerWindow(ctx, global);
    const ws = JS_NewObject(ctx);
    let bc_part_key_buf: [512]u8 = [0; 512];
    const bc_part_key_s = computeActiveWindowStorageKey(ctx, bc_part_key_buf[0..]);
    unsafe {
        * = JS_SetPropertyStr(ctx, ws, "id", jsInt(id_i));
        * = JS_SetPropertyStr(ctx, ws, "client_id", jsNewString(ctx, wcid_s));
        * = JS_SetPropertyStr(ctx, ws, "url", JS_DupValue(ctx, href_v));
        * = JS_SetPropertyStr(ctx, ws, "controller_wid", jsInt(ctrl_wid));
        * = JS_SetPropertyStr(ctx, ws, "owner", JS_DupValue(ctx, worker_obj));
        * = JS_SetPropertyStr(ctx, ws, "owner_win", owner_w_for_ws);
        * = JS_SetPropertyStr(ctx, ws, "origin", JS_DupValue(ctx, orig_v));
        * = JS_SetPropertyStr(ctx, ws, "bc_part_key", jsNewString(ctx, bc_part_key_s));
        * = JS_SetPropertyStr(ctx, ws, "href", JS_DupValue(ctx, href_v));
        * = JS_SetPropertyStr(ctx, ws, "protocol", JS_DupValue(ctx, proto_v));
        * = JS_SetPropertyStr(ctx, ws, "worker_name", jsNewString(ctx, wname_s));
        * = JS_SetPropertyStr(ctx, ws, "is_oopif", jsBool(is_oopif));
        * = JS_SetPropertyStr(ctx, ws, "is_module", jsInt(if (is_module) 1 else 0));
        * = JS_SetPropertyStr(ctx, ws, "ua", ua_v);
        * = JS_SetPropertyStr(ctx, ws, "doc_csp", doc_csp_v);
        * = JS_SetPropertyStr(ctx, ws, "queue", JS_NewArray(ctx));
        * = JS_SetPropertyStr(ctx, ws, "ua_queue", JS_NewArray(ctx));
        * = JS_SetPropertyStr(ctx, ws, "created", jsBool(false));
        * = JS_SetPropertyStr(ctx, ws, "done", jsBool(false));
        * = JS_SetPropertyStr(ctx, worker_obj, "_ws", JS_DupValue(ctx, ws));
    }

    const live = unsafe { JS_GetPropertyStr(ctx, wstate, "live_workers") };
    * = JS_SetPropertyUint32(ctx, live, @as(u32, @intCast(id_i)), JS_DupValue(ctx, ws));
    JS_FreeValue(ctx, live);

    // Promise.resolve().then(startMicrotask)
    const prom_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    const res_fn = unsafe { JS_GetPropertyStr(ctx, prom_ctor, "resolve") };
    if (JS_IsFunction(ctx, res_fn)) {
        let empty: [0]JSValue = [];
        const p = unsafe { JS_Call(ctx, res_fn, prom_ctor, 0, @ptrCast(&empty)) };
        if (!jsIsException(p)) {
            const then_fn = unsafe { JS_GetPropertyStr(ctx, p, "then") };
            if (JS_IsFunction(ctx, then_fn)) {
                let sdata: [2]JSValue = [ wstate, ws ];
                const cb = unsafe { JS_NewCFunctionData2(ctx, whpWorkerStartMicrotask, "", 0, 0, 2, @ptrCast(&sdata[0])) };
                const targs: [1]JSValue = [ cb ];
                const r = unsafe { JS_Call(ctx, then_fn, p, 1, @ptrCast(&targs[0])) };
                if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, cb);
            }
            JS_FreeValue(ctx, then_fn);
        } else {
            whpClearExc(ctx);
        }
        JS_FreeValue(ctx, p);
    }
    JS_FreeValue(ctx, res_fn);
    JS_FreeValue(ctx, prom_ctor);
    JS_FreeValue(ctx, ws);

    return worker_obj;
}

@c fn whpWorkerPostMessageFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!whpIsObj(this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const ws = unsafe { JS_GetPropertyStr(ctx, this_val, "_ws") };
    defer JS_FreeValue(ctx, ws);
    if (jsIsException(ws)) return ws;
    if (!whpIsObj(ws)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to execute 'postMessage' on 'Worker': 1 argument required, but only 0 present.");
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const opts_v = whpGetArg(argc, argv, 1);
    const ws_wid_v = unsafe { JS_GetPropertyStr(ctx, ws, "id") };
    let ws_wid: i32 = 0;
    * = JS_ToInt32(ctx, &ws_wid, ws_wid_v);
    JS_FreeValue(ctx, ws_wid_v);
    const encoded = whpEncodeForWorker(ctx, global, unsafe { argv[0] }, opts_v, ws_wid);
    if (jsIsException(encoded)) return encoded;

    let include_ua = false;
    if (whpIsObj(opts_v) && !JS_IsArray(opts_v)) {
        const iua_v = unsafe { JS_GetPropertyStr(ctx, opts_v, "includeUserActivation") };
        if (jsIsException(iua_v)) {
            JS_FreeValue(ctx, encoded);
            return iua_v;
        }
        include_ua = jsToBool(ctx, iua_v);
        JS_FreeValue(ctx, iua_v);
    }

    const done_v = unsafe { JS_GetPropertyStr(ctx, ws, "done") };
    const is_done = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (is_done) {
        JS_FreeValue(ctx, encoded);
        return jsUndefined();
    }

    const created_v = unsafe { JS_GetPropertyStr(ctx, ws, "created") };
    const is_created = jsToBool(ctx, created_v);
    JS_FreeValue(ctx, created_v);
    if (!is_created) {
        const queue = unsafe { JS_GetPropertyStr(ctx, ws, "queue") };
        if (JS_IsArray(queue)) {
            const push_fn = unsafe { JS_GetPropertyStr(ctx, queue, "push") };
            if (JS_IsFunction(ctx, push_fn)) {
                const args: [1]JSValue = [ encoded ];
                const r = unsafe { JS_Call(ctx, push_fn, queue, 1, @ptrCast(&args[0])) };
                if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
            }
            JS_FreeValue(ctx, push_fn);
        }
        JS_FreeValue(ctx, queue);
        const ua_queue = unsafe { JS_GetPropertyStr(ctx, ws, "ua_queue") };
        if (JS_IsArray(ua_queue)) {
            const upush_fn = unsafe { JS_GetPropertyStr(ctx, ua_queue, "push") };
            if (JS_IsFunction(ctx, upush_fn)) {
                const uargs: [1]JSValue = [ jsBool(include_ua) ];
                const ur = unsafe { JS_Call(ctx, upush_fn, ua_queue, 1, @ptrCast(&uargs[0])) };
                if (jsIsException(ur)) whpClearExc(ctx) else JS_FreeValue(ctx, ur);
            }
            JS_FreeValue(ctx, upush_fn);
        }
        JS_FreeValue(ctx, ua_queue);
        JS_FreeValue(ctx, encoded);
        return jsUndefined();
    }

    const post_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_worker_post") };
    if (JS_IsFunction(ctx, post_fn)) {
        const wid = unsafe { JS_GetPropertyStr(ctx, ws, "id") };
        const pargs: [3]JSValue = [ wid, encoded, jsBool(include_ua) ];
        const r = unsafe { JS_Call(ctx, post_fn, global, 3, @ptrCast(&pargs[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, wid);
    }
    JS_FreeValue(ctx, post_fn);
    JS_FreeValue(ctx, encoded);
    return jsUndefined();
}

@c fn whpWorkerTerminateFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!whpIsObj(this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const wstate = unsafe { func_data[0] };
    const ws = unsafe { JS_GetPropertyStr(ctx, this_val, "_ws") };
    defer JS_FreeValue(ctx, ws);
    if (jsIsException(ws)) return ws;
    if (!whpIsObj(ws)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }

    const done_v = unsafe { JS_GetPropertyStr(ctx, ws, "done") };
    const is_done = jsToBool(ctx, done_v);
    JS_FreeValue(ctx, done_v);
    if (is_done) return jsUndefined();

    const created_v = unsafe { JS_GetPropertyStr(ctx, ws, "created") };
    const was_created = jsToBool(ctx, created_v);
    JS_FreeValue(ctx, created_v);

    whpFinishWorker(ctx, wstate, ws);

    if (was_created) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const term_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_worker_terminate") };
        if (JS_IsFunction(ctx, term_fn)) {
            const wid = unsafe { JS_GetPropertyStr(ctx, ws, "id") };
            const targs: [1]JSValue = [ wid ];
            const r = unsafe { JS_Call(ctx, term_fn, global, 1, @ptrCast(&targs[0])) };
            if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, wid);
        }
        JS_FreeValue(ctx, term_fn);
    }
    return jsUndefined();
}

@c fn whpWorkerOnGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc;
    * = argv;
    * = magic;
    if (!whpIsObj(this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const ws = unsafe { JS_GetPropertyStr(ctx, this_val, "_ws") };
    defer JS_FreeValue(ctx, ws);
    if (jsIsException(ws)) return ws;
    if (!whpIsObj(ws)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const key = unsafe { func_data[0] };
    const atom = JS_ValueToAtom(ctx, key);
    const v = JS_GetProperty(ctx, this_val, atom);
    JS_FreeAtom(ctx, atom);
    if (jsToBool(ctx, v)) return v;
    JS_FreeValue(ctx, v);
    return jsNull();
}

@c fn whpWorkerOnSet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (!whpIsObj(this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const ws = unsafe { JS_GetPropertyStr(ctx, this_val, "_ws") };
    defer JS_FreeValue(ctx, ws);
    if (jsIsException(ws)) return ws;
    if (!whpIsObj(ws)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const key = unsafe { func_data[0] };
    const v = whpGetArg(argc, argv, 0);
    const val = if (v.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, v)) JS_DupValue(ctx, v) else jsNull();
    const atom = JS_ValueToAtom(ctx, key);
    * = JS_SetProperty(ctx, this_val, atom, val);
    JS_FreeAtom(ctx, atom);
    return jsUndefined();
}

@c fn whpSharedWorkerPortGet(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!whpIsObj(this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const ws = unsafe { JS_GetPropertyStr(ctx, this_val, "_ws") };
    defer JS_FreeValue(ctx, ws);
    if (jsIsException(ws)) return ws;
    if (!whpIsObj(ws)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const is_shared = unsafe { JS_GetPropertyStr(ctx, ws, "is_shared") };
    const shared = jsToBool(ctx, is_shared);
    JS_FreeValue(ctx, is_shared);
    if (!shared) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const cp_port = unsafe { JS_GetPropertyStr(ctx, ws, "client_port") };
    if (jsIsException(cp_port)) return cp_port;
    return cp_port;
}

@c fn whpSharedWorkerPortMsgFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const sw_obj = unsafe { func_data[0] };
    const ev = whpGetArg(argc, argv, 0);
    const data = if (whpIsObj(ev)) unsafe { JS_GetPropertyStr(ctx, ev, "data") } else jsUndefined();
    defer JS_FreeValue(ctx, data);
    const pargs: [1]JSValue = [ data ];
    return unsafe { whpWorkerPostMessageFn(ctx, sw_obj, 1, @ptrCast(&pargs[0])) };
}

@c fn whpSharedWorkerCtorFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'SharedWorker': 1 argument required, but only 0 present.");
    }
    if (!JS_IsFunction(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'SharedWorker': Please use the 'new' operator.");
    }
    let opts_obj = jsUndefined();
    let owned_opts = false;
    const arg1 = whpGetArg(argc, argv, 1);
    if (argc >= 2 && !jsIsUndefined(arg1) && !jsIsNull(arg1)) {
        if (whpIsObj(arg1)) {
            opts_obj = JS_DupValue(ctx, arg1);
            owned_opts = true;
        } else {
            opts_obj = JS_NewObject(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, opts_obj, "name", JS_DupValue(ctx, arg1)); }
            owned_opts = true;
        }
    }
    const cargs: [2]JSValue = [ unsafe { argv[0] }, opts_obj ];
    const sw_obj = unsafe { whpWorkerCtorFn(ctx, this_val, 2, @ptrCast(&cargs[0]), 1, func_data) };
    if (owned_opts) JS_FreeValue(ctx, opts_obj);
    if (jsIsException(sw_obj)) return sw_obj;

    const ws = unsafe { JS_GetPropertyStr(ctx, sw_obj, "_ws") };
    defer JS_FreeValue(ctx, ws);
    if (whpIsObj(ws)) {
        unsafe { * = JS_SetPropertyStr(ctx, ws, "is_shared", jsBool(true)); }
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        // Partition SharedWorker registration key by (StorageKey, url, name)
        {
            let arena_sk = std.heap.ArenaAllocator.init(std.heap.page_allocator);
            defer arena_sk.deinit();
            const alloc_sk = arena_sk.allocator();
            const pk_v = unsafe { JS_GetPropertyStr(ctx, ws, "bc_part_key") };
            const hu_v = unsafe { JS_GetPropertyStr(ctx, ws, "href") };
            const wn_v = unsafe { JS_GetPropertyStr(ctx, ws, "worker_name") };
            const pk_s = whpToStr(ctx, alloc_sk, pk_v);
            const hu_s = whpToStr(ctx, alloc_sk, hu_v);
            const wn_s = whpToStr(ctx, alloc_sk, wn_v);
            const wstate_sw = unsafe { func_data[0] };
            // Record unique client_id, absolute url, and matching SW controller_wid
            const next_cid_v = unsafe { JS_GetPropertyStr(ctx, wstate_sw, "next_shared_cid") };
            let cid_num: i32 = 1;
            if (!jsIsException(next_cid_v) && !jsIsUndefined(next_cid_v) && !jsIsNull(next_cid_v)) {
                * = JS_ToInt32(ctx, &cid_num, next_cid_v);
                if (cid_num <= 0) cid_num = 1;
            } else if (jsIsException(next_cid_v)) {
                whpClearExc(ctx);
            }
            JS_FreeValue(ctx, next_cid_v);
            unsafe { * = JS_SetPropertyStr(ctx, wstate_sw, "next_shared_cid", jsInt(cid_num + 1)); }
            const cid_s = std.fmt.allocPrint(alloc_sk, "sw-shared-{d}", .{ cid_num }) catch "sw-shared-1";
            unsafe {
                * = JS_SetPropertyStr(ctx, ws, "client_id", jsNewString(ctx, cid_s));
                * = JS_SetPropertyStr(ctx, ws, "url", JS_DupValue(ctx, hu_v));
            }
            if (std.mem.startsWith(u8, hu_s, "data:")) {
                unsafe { * = JS_SetPropertyStr(ctx, ws, "controller_wid", jsInt(0)); }
            } else if (!std.mem.startsWith(u8, hu_s, "blob:")) {
                let ctrl_wid: i32 = 0;
                const find_ctrl_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_find_controller_for_url") };
                if (JS_IsFunction(ctx, find_ctrl_fn)) {
                    const cargs_sw: [1]JSValue = [ hu_v ];
                    const cr_v = unsafe { JS_Call(ctx, find_ctrl_fn, global, 1, @ptrCast(&cargs_sw[0])) };
                    if (jsIsException(cr_v)) {
                        whpClearExc(ctx);
                    } else {
                        * = JS_ToInt32(ctx, &ctrl_wid, cr_v);
                        JS_FreeValue(ctx, cr_v);
                    }
                } else if (jsIsException(find_ctrl_fn)) {
                    whpClearExc(ctx);
                }
                JS_FreeValue(ctx, find_ctrl_fn);
                unsafe { * = JS_SetPropertyStr(ctx, ws, "controller_wid", jsInt(ctrl_wid)); }
            }

            JS_FreeValue(ctx, pk_v);
            JS_FreeValue(ctx, hu_v);
            JS_FreeValue(ctx, wn_v);
            const sk_s = std.fmt.allocPrint(alloc_sk, "{s}\x1f{s}\x1f{s}", .{ pk_s, hu_s, wn_s }) catch "";
            if (sk_s.len > 0) {
                const sk_js = jsNewString(ctx, sk_s);
                unsafe { * = JS_SetPropertyStr(ctx, ws, "shared_key", JS_DupValue(ctx, sk_js)); }
                const sw_map = unsafe { JS_GetPropertyStr(ctx, wstate_sw, "shared_workers") };
                if (whpIsObj(sw_map)) {
                    const sk_atom = JS_ValueToAtom(ctx, sk_js);
                    * = JS_SetProperty(ctx, sw_map, sk_atom, JS_DupValue(ctx, ws));
                    JS_FreeAtom(ctx, sk_atom);
                }
                JS_FreeValue(ctx, sw_map);
                JS_FreeValue(ctx, sk_js);
            }
        }
        const mc_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MessageChannel") };
        if (JS_IsFunction(ctx, mc_ctor)) {
            let empty: [0]JSValue = [];
            const mc = unsafe { JS_CallConstructor(ctx, mc_ctor, 0, @ptrCast(&empty)) };
            if (!jsIsException(mc)) {
                const p1 = unsafe { JS_GetPropertyStr(ctx, mc, "port1") };
                const p2 = unsafe { JS_GetPropertyStr(ctx, mc, "port2") };
                if (whpIsObj(p1)) {
                    unsafe { * = JS_SetPropertyStr(ctx, ws, "client_port", JS_DupValue(ctx, p1)); }
                }
                if (whpIsObj(p2)) {
                    let pdata: [1]JSValue = [ sw_obj ];
                    const onmsg_fn = unsafe { JS_NewCFunctionData2(ctx, whpSharedWorkerPortMsgFn, "", 1, 0, 1, @ptrCast(&pdata[0])) };
                    unsafe {
                        * = JS_SetPropertyStr(ctx, p2, "onmessage", onmsg_fn);
                        * = JS_SetPropertyStr(ctx, ws, "shared_port", JS_DupValue(ctx, p2));
                    }
                }
                JS_FreeValue(ctx, p1);
                JS_FreeValue(ctx, p2);
                JS_FreeValue(ctx, mc);
            } else {
                whpClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, mc_ctor);
    }
    return sw_obj;
}

fn installDedicatedWorkers(ctx: *JSContext, global: JSValue) {
    const wstate = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, wstate);
    unsafe {
        * = JS_SetPropertyStr(ctx, wstate, "live_workers", JS_NewObject(ctx));
        * = JS_SetPropertyStr(ctx, wstate, "shared_workers", JS_NewObject(ctx));
        * = JS_SetPropertyStr(ctx, wstate, "next_wid", jsInt(1));
        * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_worker_state", JS_DupValue(ctx, wstate), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }

    let wdata: [1]JSValue = [ wstate ];
    const up_fn = unsafe { JS_NewCFunctionData2(ctx, whpWorkerOnUpstreamFn, "", 3, 0, 1, @ptrCast(&wdata[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_worker_on_upstream", JS_DupValue(ctx, up_fn)); }
    const enc_fn = JS_NewCFunction2(ctx, qjs_whp_encode_for_worker, "__capsurf_encodeForWorker", 2, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_encodeForWorker", JS_DupValue(ctx, enc_fn)); }
    const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (whpIsObj(gt) && !whpSameObj(gt, global)) {
        unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_worker_on_upstream", JS_DupValue(ctx, up_fn)); }
        unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_encodeForWorker", JS_DupValue(ctx, enc_fn)); }
    }
    JS_FreeValue(ctx, gt);
    JS_FreeValue(ctx, enc_fn);
    JS_FreeValue(ctx, up_fn);

    const w_ctor = unsafe { JS_NewCFunctionData2(ctx, whpWorkerCtorFn, "Worker", 1, 0, 1, @ptrCast(&wdata[0])) };
    * = unsafe { JS_SetConstructorBit(ctx, w_ctor, true) };
    unsafe { * = JS_SetPropertyStr(ctx, wstate, "worker_ctor", JS_DupValue(ctx, w_ctor)); }
    const w_proto = whpInheritEventTarget(ctx, global, w_ctor);

    webidlDefineMethod(ctx, w_proto, "postMessage", whpWorkerPostMessageFn, 1);
    const term_fn = unsafe { JS_NewCFunctionData2(ctx, whpWorkerTerminateFn, "terminate", 0, 0, 1, @ptrCast(&wdata[0])) };
    unsafe { * = JS_SetPropertyStr(ctx, w_proto, "terminate", term_fn); }

    const ev_types: [3][]const u8 = [ "message", "messageerror", "error" ];
    for (et of ev_types) {
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const alloc = arena.allocator();
        const k_str = std.fmt.allocPrint(alloc, "_on{s}", .{et}) catch continue;
        const prop_z = std.fmt.allocPrintSentinel(alloc, "on{s}", .{et}, 0) catch continue;
        const kv = jsNewString(ctx, k_str);
        let kdata: [1]JSValue = [ kv ];
        const g = unsafe { JS_NewCFunctionData2(ctx, whpWorkerOnGet, "", 0, 0, 1, @ptrCast(&kdata[0])) };
        const s = unsafe { JS_NewCFunctionData2(ctx, whpWorkerOnSet, "", 1, 0, 1, @ptrCast(&kdata[0])) };
        const atom = JS_NewAtom(ctx, prop_z.ptr);
        * = JS_DefinePropertyGetSet(ctx, w_proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, atom);
        JS_FreeValue(ctx, kv);
        arena.deinit();
    }
    whpMarkNative(ctx, global, w_ctor, "Worker");
    JS_FreeValue(ctx, w_proto);

    const sw_ctor = unsafe { JS_NewCFunctionData2(ctx, whpSharedWorkerCtorFn, "SharedWorker", 1, 0, 1, @ptrCast(&wdata[0])) };
    * = unsafe { JS_SetConstructorBit(ctx, sw_ctor, true) };
    const sw_proto = whpInheritEventTarget(ctx, global, sw_ctor);
    {
        const kv = jsNewString(ctx, "_onerror");
        let kdata: [1]JSValue = [ kv ];
        const g = unsafe { JS_NewCFunctionData2(ctx, whpWorkerOnGet, "", 0, 0, 1, @ptrCast(&kdata[0])) };
        const s = unsafe { JS_NewCFunctionData2(ctx, whpWorkerOnSet, "", 1, 0, 1, @ptrCast(&kdata[0])) };
        const atom = JS_NewAtom(ctx, "onerror");
        * = JS_DefinePropertyGetSet(ctx, sw_proto, atom, g, s, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, atom);
        JS_FreeValue(ctx, kv);
    }
    {
        const port_g = JS_NewCFunction2(ctx, whpSharedWorkerPortGet, "get port", 0, JS_CFUNC_generic, 0);
        const port_atom = JS_NewAtom(ctx, "port");
        * = JS_DefinePropertyGetSet(ctx, sw_proto, port_atom, port_g, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, port_atom);
    }
    whpMarkNative(ctx, global, sw_ctor, "SharedWorker");
    JS_FreeValue(ctx, sw_proto);

    whpSetGlobalAll(ctx, global, "Worker", w_ctor);
    whpSetGlobalAll(ctx, global, "SharedWorker", sw_ctor);
    JS_FreeValue(ctx, w_ctor);
    JS_FreeValue(ctx, sw_ctor);
}

fn whpRejectTypeError(ctx: *JSContext, global: JSValue, msg: []const u8): JSValue {
    const te_ctor = unsafe { JS_GetPropertyStr(ctx, global, "TypeError") };
    defer JS_FreeValue(ctx, te_ctor);
    let e_val = jsUndefined();
    if (JS_IsFunction(ctx, te_ctor)) {
        const m_v = jsNewString(ctx, msg);
        const args: [1]JSValue = [ m_v ];
        const created = unsafe { JS_CallConstructor(ctx, te_ctor, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, m_v);
        if (!jsIsException(created)) {
            e_val = created;
        } else {
            whpClearExc(ctx);
        }
    }
    const res = whpPromiseReject(ctx, global, e_val);
    JS_FreeValue(ctx, e_val);
    return res;
}

@c fn whpWorkletCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn whpWorkletAddModuleFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (!whpIsObj(this_val)) {
        return whpRejectTypeError(ctx, global, "Illegal invocation");
    }
    const brand = unsafe { JS_GetPropertyStr(ctx, this_val, "_is_worklet") };
    const is_wk = jsToBool(ctx, brand);
    JS_FreeValue(ctx, brand);
    if (!is_wk) {
        return whpRejectTypeError(ctx, global, "Illegal invocation");
    }
    if (argc < 1) {
        return whpRejectTypeError(ctx, global, "Failed to execute 'addModule' on 'Worklet': 1 argument required, but only 0 present.");
    }
    return whpPromiseResolve(ctx, global, jsUndefined());
}

// ============================================================================
// Section 3: WebRTC, MediaDevices, Permissions, IdleDetector, Autofill
// ============================================================================

let whp_rand_seq: u32 = 1;
fn whpNextRandU32(): u32 {
    whp_rand_seq = whp_rand_seq *% 1664525 +% 1013904223;
    return whp_rand_seq;
}

fn whpMakeStubId(ctx: *JSContext): JSValue {
    const num = whpNextRandU32();
    let buf: [24]u8 = undefined;
    const s = std.fmt.bufPrint(&buf, "id-{x:0>8}", .{num}) catch "id-00000000";
    return jsNewString(ctx, s);
}

// MediaStreamTrack
@c fn whpMediaStreamTrackCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, new_target);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    whpCallEventTargetInit(ctx, global, obj);
    const kind_arg = whpGetArg(argc, argv, 0);
    let kind_v = jsNewString(ctx, "video");
    if (jsToBool(ctx, kind_arg)) {
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const alloc = arena.allocator();
        const ks = whpToStr(ctx, alloc, kind_arg);
        JS_FreeValue(ctx, kind_v);
        kind_v = jsNewString(ctx, ks);
        arena.deinit();
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "kind", kind_v);
        * = JS_SetPropertyStr(ctx, obj, "id", whpMakeStubId(ctx));
        * = JS_SetPropertyStr(ctx, obj, "label", jsNewString(ctx, ""));
        * = JS_SetPropertyStr(ctx, obj, "enabled", jsBool(true));
        * = JS_SetPropertyStr(ctx, obj, "muted", jsBool(false));
        * = JS_SetPropertyStr(ctx, obj, "readyState", jsNewString(ctx, "live"));
        * = JS_SetPropertyStr(ctx, obj, "onended", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onmute", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onunmute", jsNull());
    }
    return obj;
}

@c fn whpMstStopFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const rs = unsafe { JS_GetPropertyStr(ctx, this_val, "readyState") };
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    const alloc = arena.allocator();
    const rs_s = whpToStr(ctx, alloc, rs);
    const ended = std.mem.eql(u8, rs_s, "ended");
    arena.deinit();
    JS_FreeValue(ctx, rs);
    if (ended) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, this_val, "readyState", jsNewString(ctx, "ended")); }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev = whpNewEvent(ctx, global, "ended");
    defer JS_FreeValue(ctx, ev);
    const disp = unsafe { JS_GetPropertyStr(ctx, this_val, "dispatchEvent") };
    if (JS_IsFunction(ctx, disp)) {
        const args: [1]JSValue = [ ev ];
        const r = unsafe { JS_Call(ctx, disp, this_val, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, disp);
    return jsUndefined();
}

@c fn whpMstCloneFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "MediaStreamTrack") };
    defer JS_FreeValue(ctx, ctor);
    const kind = unsafe { JS_GetPropertyStr(ctx, this_val, "kind") };
    defer JS_FreeValue(ctx, kind);
    const args: [1]JSValue = [ kind ];
    return unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
}

@c fn whpReturnEmptyObjFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return JS_NewObject(ctx);
}

@c fn whpReturnPromiseUndefFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    return whpPromiseResolve(ctx, global, jsUndefined());
}

// MediaStream
@c fn whpMediaStreamCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, new_target);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    whpCallEventTargetInit(ctx, global, obj);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "id", whpMakeStubId(ctx));
        * = JS_SetPropertyStr(ctx, obj, "active", jsBool(true));
    }

    let tracks = JS_NewArray(ctx);
    const arg = whpGetArg(argc, argv, 0);
    if (whpIsObj(arg)) {
        const gt = unsafe { JS_GetPropertyStr(ctx, arg, "getTracks") };
        if (JS_IsFunction(ctx, gt)) {
            let empty: [0]JSValue = [];
            const res = unsafe { JS_Call(ctx, gt, arg, 0, @ptrCast(&empty)) };
            if (!jsIsException(res) && JS_IsArray(res)) {
                JS_FreeValue(ctx, tracks);
                tracks = res;
            } else {
                if (jsIsException(res)) whpClearExc(ctx) else JS_FreeValue(ctx, res);
            }
        } else if (JS_IsArray(arg)) {
            const alen = whpGetArrayLen(ctx, arg);
            let i: u32 = 0;
            while (i < alen) : (i += 1) {
                * = JS_SetPropertyUint32(ctx, tracks, i, JS_GetPropertyUint32(ctx, arg, i));
            }
        }
        JS_FreeValue(ctx, gt);
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "_tracks", tracks); }
    return obj;
}

@c fn whpMsGetTracksFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const tracks = unsafe { JS_GetPropertyStr(ctx, this_val, "_tracks") };
    defer JS_FreeValue(ctx, tracks);
    const out = JS_NewArray(ctx);
    if (JS_IsArray(tracks)) {
        const tlen = whpGetArrayLen(ctx, tracks);
        let i: u32 = 0;
        while (i < tlen) : (i += 1) {
            * = JS_SetPropertyUint32(ctx, out, i, JS_GetPropertyUint32(ctx, tracks, i));
        }
    }
    return out;
}

fn whpMsGetTracksByKind(ctx: *JSContext, this_val: JSValue, kind_filter: []const u8): JSValue {
    const tracks = unsafe { JS_GetPropertyStr(ctx, this_val, "_tracks") };
    defer JS_FreeValue(ctx, tracks);
    const out = JS_NewArray(ctx);
    if (!JS_IsArray(tracks)) return out;

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const tlen = whpGetArrayLen(ctx, tracks);
    let out_i: u32 = 0;
    let i: u32 = 0;
    while (i < tlen) : (i += 1) {
        const t = JS_GetPropertyUint32(ctx, tracks, i);
        if (whpIsObj(t)) {
            const kv = unsafe { JS_GetPropertyStr(ctx, t, "kind") };
            const ks = whpToStr(ctx, alloc, kv);
            JS_FreeValue(ctx, kv);
            if (std.mem.eql(u8, ks, kind_filter)) {
                * = JS_SetPropertyUint32(ctx, out, out_i, JS_DupValue(ctx, t));
                out_i += 1;
            }
        }
        JS_FreeValue(ctx, t);
    }
    return out;
}

@c fn whpMsGetAudioTracksFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return whpMsGetTracksByKind(ctx, this_val, "audio");
}

@c fn whpMsGetVideoTracksFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return whpMsGetTracksByKind(ctx, this_val, "video");
}

@c fn whpMsGetTrackByIdFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const id_arg = whpGetArg(argc, argv, 0);
    const tracks = unsafe { JS_GetPropertyStr(ctx, this_val, "_tracks") };
    defer JS_FreeValue(ctx, tracks);
    if (!JS_IsArray(tracks)) return jsNull();

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const target_id = whpToStr(ctx, alloc, id_arg);

    const tlen = whpGetArrayLen(ctx, tracks);
    let i: u32 = 0;
    while (i < tlen) : (i += 1) {
        const t = JS_GetPropertyUint32(ctx, tracks, i);
        if (whpIsObj(t)) {
            const tid = unsafe { JS_GetPropertyStr(ctx, t, "id") };
            const ts = whpToStr(ctx, alloc, tid);
            JS_FreeValue(ctx, tid);
            if (tid_match: { break :tid_match std.mem.eql(u8, ts, target_id); }) {
                return t;
            }
        }
        JS_FreeValue(ctx, t);
    }
    return jsNull();
}

@c fn whpMsAddTrackFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const t = whpGetArg(argc, argv, 0);
    if (!whpIsObj(t)) return jsUndefined();
    const tracks = unsafe { JS_GetPropertyStr(ctx, this_val, "_tracks") };
    defer JS_FreeValue(ctx, tracks);
    if (!JS_IsArray(tracks)) return jsUndefined();
    const tlen = whpGetArrayLen(ctx, tracks);
    let i: u32 = 0;
    while (i < tlen) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, tracks, i);
        const same = whpSameObj(item, t);
        JS_FreeValue(ctx, item);
        if (same) return jsUndefined();
    }
    * = JS_SetPropertyUint32(ctx, tracks, tlen, JS_DupValue(ctx, t));
    return jsUndefined();
}

@c fn whpMsRemoveTrackFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const t = whpGetArg(argc, argv, 0);
    const tracks = unsafe { JS_GetPropertyStr(ctx, this_val, "_tracks") };
    defer JS_FreeValue(ctx, tracks);
    if (!JS_IsArray(tracks)) return jsUndefined();
    const idx_of = unsafe { JS_GetPropertyStr(ctx, tracks, "indexOf") };
    const splice_fn = unsafe { JS_GetPropertyStr(ctx, tracks, "splice") };
    if (JS_IsFunction(ctx, idx_of) && JS_IsFunction(ctx, splice_fn)) {
        const iargs: [1]JSValue = [ t ];
        const iv = unsafe { JS_Call(ctx, idx_of, tracks, 1, @ptrCast(&iargs[0])) };
        let idx: i32 = -1;
        * = JS_ToInt32(ctx, &idx, iv);
        JS_FreeValue(ctx, iv);
        if (idx != -1) {
            const sargs: [2]JSValue = [ jsInt(idx), jsInt(1) ];
            const sr = unsafe { JS_Call(ctx, splice_fn, tracks, 2, @ptrCast(&sargs[0])) };
            if (jsIsException(sr)) whpClearExc(ctx) else JS_FreeValue(ctx, sr);
        }
    }
    JS_FreeValue(ctx, idx_of);
    JS_FreeValue(ctx, splice_fn);
    return jsUndefined();
}

@c fn whpMsCloneFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const tracks = unsafe { JS_GetPropertyStr(ctx, this_val, "_tracks") };
    defer JS_FreeValue(ctx, tracks);
    const cloned = JS_NewArray(ctx);
    if (JS_IsArray(tracks)) {
        const tlen = whpGetArrayLen(ctx, tracks);
        let i: u32 = 0;
        while (i < tlen) : (i += 1) {
            const t = JS_GetPropertyUint32(ctx, tracks, i);
            let item = JS_DupValue(ctx, t);
            if (whpIsObj(t)) {
                const cfn = unsafe { JS_GetPropertyStr(ctx, t, "clone") };
                if (JS_IsFunction(ctx, cfn)) {
                    let empty: [0]JSValue = [];
                    const r = unsafe { JS_Call(ctx, cfn, t, 0, @ptrCast(&empty)) };
                    if (!jsIsException(r)) {
                        JS_FreeValue(ctx, item);
                        item = r;
                    } else {
                        whpClearExc(ctx);
                    }
                }
                JS_FreeValue(ctx, cfn);
            }
            JS_FreeValue(ctx, t);
            * = JS_SetPropertyUint32(ctx, cloned, i, item);
        }
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ms_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MediaStream") };
    defer JS_FreeValue(ctx, ms_ctor);
    const cargs: [1]JSValue = [ cloned ];
    const res = unsafe { JS_CallConstructor(ctx, ms_ctor, 1, @ptrCast(&cargs[0])) };
    JS_FreeValue(ctx, cloned);
    return res;
}

// RTCSessionDescription
@c fn whpRtcSdpCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, new_target);
    const o = whpGetArg(argc, argv, 0);
    let type_v = jsNewString(ctx, "");
    let sdp_v = jsNewString(ctx, "");
    if (whpIsObj(o)) {
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const alloc = arena.allocator();
        const tv = unsafe { JS_GetPropertyStr(ctx, o, "type") };
        if (!jsIsUndefined(tv)) {
            JS_FreeValue(ctx, type_v);
            type_v = jsNewString(ctx, whpToStr(ctx, alloc, tv));
        }
        JS_FreeValue(ctx, tv);
        const sv = unsafe { JS_GetPropertyStr(ctx, o, "sdp") };
        if (!jsIsUndefined(sv)) {
            JS_FreeValue(ctx, sdp_v);
            sdp_v = jsNewString(ctx, whpToStr(ctx, alloc, sv));
        }
        JS_FreeValue(ctx, sv);
        arena.deinit();
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "type", type_v);
        * = JS_SetPropertyStr(ctx, obj, "sdp", sdp_v);
    }
    return obj;
}

@c fn whpRtcSdpToJsonFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const out = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, out, "type", JS_GetPropertyStr(ctx, this_val, "type"));
        * = JS_SetPropertyStr(ctx, out, "sdp", JS_GetPropertyStr(ctx, this_val, "sdp"));
    }
    return out;
}

// RTCIceCandidate
@c fn whpRtcIceCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, new_target);
    const o = whpGetArg(argc, argv, 0);
    let cand_v = jsNewString(ctx, "");
    let mid_v = jsNull();
    let mline_v = jsNull();
    let ufrag_v = jsNull();
    if (whpIsObj(o)) {
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const alloc = arena.allocator();
        const cv = unsafe { JS_GetPropertyStr(ctx, o, "candidate") };
        if (!jsIsUndefined(cv)) {
            JS_FreeValue(ctx, cand_v);
            cand_v = jsNewString(ctx, whpToStr(ctx, alloc, cv));
        }
        JS_FreeValue(ctx, cv);
        arena.deinit();

        const mv = unsafe { JS_GetPropertyStr(ctx, o, "sdpMid") };
        if (!jsIsUndefined(mv)) {
            JS_FreeValue(ctx, mid_v);
            mid_v = mv;
        } else {
            JS_FreeValue(ctx, mv);
        }
        const lv = unsafe { JS_GetPropertyStr(ctx, o, "sdpMLineIndex") };
        if (!jsIsUndefined(lv)) {
            JS_FreeValue(ctx, mline_v);
            mline_v = lv;
        } else {
            JS_FreeValue(ctx, lv);
        }
        const uv = unsafe { JS_GetPropertyStr(ctx, o, "usernameFragment") };
        if (!jsIsUndefined(uv)) {
            JS_FreeValue(ctx, ufrag_v);
            ufrag_v = uv;
        } else {
            JS_FreeValue(ctx, uv);
        }
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "candidate", cand_v);
        * = JS_SetPropertyStr(ctx, obj, "sdpMid", mid_v);
        * = JS_SetPropertyStr(ctx, obj, "sdpMLineIndex", mline_v);
        * = JS_SetPropertyStr(ctx, obj, "usernameFragment", ufrag_v);
    }
    return obj;
}

@c fn whpRtcIceToJsonFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const out = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, out, "candidate", JS_GetPropertyStr(ctx, this_val, "candidate"));
        * = JS_SetPropertyStr(ctx, out, "sdpMid", JS_GetPropertyStr(ctx, this_val, "sdpMid"));
        * = JS_SetPropertyStr(ctx, out, "sdpMLineIndex", JS_GetPropertyStr(ctx, this_val, "sdpMLineIndex"));
        * = JS_SetPropertyStr(ctx, out, "usernameFragment", JS_GetPropertyStr(ctx, this_val, "usernameFragment"));
    }
    return out;
}

// RTCError
@c fn whpRtcErrorCtorFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const rtce_proto = unsafe { func_data[0] };
    const init_v = whpGetArg(argc, argv, 0);
    const msg_v = whpGetArg(argc, argv, 1);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const msg_s = if (!jsIsUndefined(msg_v)) whpToStr(ctx, alloc, msg_v) else "";

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const err_obj = whpNewDOMException(ctx, global, msg_s, "OperationError");
    if (jsIsException(err_obj)) return err_obj;

    if (whpIsObj(rtce_proto)) {
        * = JS_SetPrototype(ctx, err_obj, rtce_proto);
    }

    let detail_v = jsNewString(ctx, "data-channel-failure");
    let line_v = jsNull();
    let cause_v = jsNull();
    let recv_v = jsNull();
    let sent_v = jsNull();
    if (whpIsObj(init_v)) {
        const dv = unsafe { JS_GetPropertyStr(ctx, init_v, "errorDetail") };
        if (jsToBool(ctx, dv)) {
            JS_FreeValue(ctx, detail_v);
            detail_v = jsNewString(ctx, whpToStr(ctx, alloc, dv));
        }
        JS_FreeValue(ctx, dv);

        const sl = unsafe { JS_GetPropertyStr(ctx, init_v, "sdpLineNumber") };
        if (!jsIsUndefined(sl)) {
            JS_FreeValue(ctx, line_v);
            line_v = sl;
        } else {
            JS_FreeValue(ctx, sl);
        }

        const sc = unsafe { JS_GetPropertyStr(ctx, init_v, "sctpCauseCode") };
        if (!jsIsUndefined(sc)) {
            JS_FreeValue(ctx, cause_v);
            cause_v = sc;
        } else {
            JS_FreeValue(ctx, sc);
        }

        const ra = unsafe { JS_GetPropertyStr(ctx, init_v, "receivedAlert") };
        if (!jsIsUndefined(ra)) {
            JS_FreeValue(ctx, recv_v);
            recv_v = ra;
        } else {
            JS_FreeValue(ctx, ra);
        }

        const sa = unsafe { JS_GetPropertyStr(ctx, init_v, "sentAlert") };
        if (!jsIsUndefined(sa)) {
            JS_FreeValue(ctx, sent_v);
            sent_v = sa;
        } else {
            JS_FreeValue(ctx, sa);
        }
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, err_obj, "errorDetail", detail_v);
        * = JS_SetPropertyStr(ctx, err_obj, "sdpLineNumber", line_v);
        * = JS_SetPropertyStr(ctx, err_obj, "sctpCauseCode", cause_v);
        * = JS_SetPropertyStr(ctx, err_obj, "receivedAlert", recv_v);
        * = JS_SetPropertyStr(ctx, err_obj, "sentAlert", sent_v);
    }
    return err_obj;
}

// RTCErrorEvent, RTCPeerConnectionIceEvent, RTCDataChannelEvent, RTCTrackEvent
@c fn whpRtcErrorEventCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, new_target);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev_type = whpGetArg(argc, argv, 0);
    const ev_init = whpGetArg(argc, argv, 1);
    whpCallEventInit(ctx, global, obj, ev_type, ev_init);
    let err_v = jsNull();
    if (whpIsObj(ev_init)) {
        const v = unsafe { JS_GetPropertyStr(ctx, ev_init, "error") };
        if (jsToBool(ctx, v)) err_v = v else JS_FreeValue(ctx, v);
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "error", err_v); }
    return obj;
}

@c fn whpRtcIceEventCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, new_target);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev_type = whpGetArg(argc, argv, 0);
    const ev_init = whpGetArg(argc, argv, 1);
    whpCallEventInit(ctx, global, obj, ev_type, ev_init);
    let cand_v = jsNull();
    if (whpIsObj(ev_init)) {
        const v = unsafe { JS_GetPropertyStr(ctx, ev_init, "candidate") };
        if (jsToBool(ctx, v)) cand_v = v else JS_FreeValue(ctx, v);
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "candidate", cand_v); }
    return obj;
}

@c fn whpRtcDcEventCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, new_target);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev_type = whpGetArg(argc, argv, 0);
    const ev_init = whpGetArg(argc, argv, 1);
    whpCallEventInit(ctx, global, obj, ev_type, ev_init);
    let ch_v = jsNull();
    if (whpIsObj(ev_init)) {
        const v = unsafe { JS_GetPropertyStr(ctx, ev_init, "channel") };
        if (jsToBool(ctx, v)) ch_v = v else JS_FreeValue(ctx, v);
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "channel", ch_v); }
    return obj;
}

@c fn whpRtcTrackEventCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, new_target);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev_type = whpGetArg(argc, argv, 0);
    const ev_init = whpGetArg(argc, argv, 1);
    whpCallEventInit(ctx, global, obj, ev_type, ev_init);
    let recv_v = jsNull();
    let trk_v = jsNull();
    let strms_v = JS_NewArray(ctx);
    let trans_v = jsNull();
    if (whpIsObj(ev_init)) {
        const r = unsafe { JS_GetPropertyStr(ctx, ev_init, "receiver") };
        if (jsToBool(ctx, r)) recv_v = r else JS_FreeValue(ctx, r);
        const t = unsafe { JS_GetPropertyStr(ctx, ev_init, "track") };
        if (jsToBool(ctx, t)) trk_v = t else JS_FreeValue(ctx, t);
        const s = unsafe { JS_GetPropertyStr(ctx, ev_init, "streams") };
        if (jsToBool(ctx, s)) {
            JS_FreeValue(ctx, strms_v);
            strms_v = s;
        } else {
            JS_FreeValue(ctx, s);
        }
        const tr = unsafe { JS_GetPropertyStr(ctx, ev_init, "transceiver") };
        if (jsToBool(ctx, tr)) trans_v = tr else JS_FreeValue(ctx, tr);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "receiver", recv_v);
        * = JS_SetPropertyStr(ctx, obj, "track", trk_v);
        * = JS_SetPropertyStr(ctx, obj, "streams", strms_v);
        * = JS_SetPropertyStr(ctx, obj, "transceiver", trans_v);
    }
    return obj;
}

// RTCDataChannel
@c fn whpRtcDcOpenTimer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const dc = unsafe { func_data[0] };
    const rs = unsafe { JS_GetPropertyStr(ctx, dc, "readyState") };
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    const alloc = arena.allocator();
    const rs_s = whpToStr(ctx, alloc, rs);
    const is_conn = std.mem.eql(u8, rs_s, "connecting");
    arena.deinit();
    JS_FreeValue(ctx, rs);
    if (!is_conn) return jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const wait_v = unsafe { JS_GetPropertyStr(ctx, dc, "_dc_open_wait") };
    const should_wait = jsToBool(ctx, wait_v);
    JS_FreeValue(ctx, wait_v);
    if (should_wait) {
        unsafe { * = JS_SetPropertyStr(ctx, dc, "_dc_open_wait", jsBool(false)); }
        let tdata: [1]JSValue = [ dc ];
        const cb = unsafe { JS_NewCFunctionData2(ctx, whpRtcDcOpenTimer, "", 0, 0, 1, @ptrCast(&tdata[0])) };
        whpSetTimeout0(ctx, global, cb);
        JS_FreeValue(ctx, cb);
        return jsUndefined();
    }

    unsafe { * = JS_SetPropertyStr(ctx, dc, "readyState", jsNewString(ctx, "open")); }
    const ev = whpNewEvent(ctx, global, "open");
    defer JS_FreeValue(ctx, ev);
    const disp = unsafe { JS_GetPropertyStr(ctx, dc, "dispatchEvent") };
    if (JS_IsFunction(ctx, disp)) {
        const args: [1]JSValue = [ ev ];
        const r = unsafe { JS_Call(ctx, disp, dc, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, disp);
    return jsUndefined();
}

@c fn whpRtcDcCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, new_target);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    whpCallEventTargetInit(ctx, global, obj);

    const lbl_arg = whpGetArg(argc, argv, 0);
    const opts = whpGetArg(argc, argv, 1);

    let lbl_v = jsNewString(ctx, "");
    if (!jsIsUndefined(lbl_arg)) {
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const alloc = arena.allocator();
        JS_FreeValue(ctx, lbl_v);
        lbl_v = jsNewString(ctx, whpToStr(ctx, alloc, lbl_arg));
        arena.deinit();
    }

    let ordered = true;
    if (whpIsObj(opts)) {
        const ov = unsafe { JS_GetPropertyStr(ctx, opts, "ordered") };
        if (!jsIsUndefined(ov)) ordered = jsToBool(ctx, ov);
        JS_FreeValue(ctx, ov);
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "label", lbl_v);
        * = JS_SetPropertyStr(ctx, obj, "ordered", jsBool(ordered));
        * = JS_SetPropertyStr(ctx, obj, "readyState", jsNewString(ctx, "connecting"));
        * = JS_SetPropertyStr(ctx, obj, "bufferedAmount", jsInt(0));
        * = JS_SetPropertyStr(ctx, obj, "bufferedAmountLowThreshold", jsInt(0));
        * = JS_SetPropertyStr(ctx, obj, "binaryType", jsNewString(ctx, "arraybuffer"));
        * = JS_SetPropertyStr(ctx, obj, "onopen", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onclose", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onerror", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onmessage", jsNull());
    }

    let tdata: [1]JSValue = [ obj ];
    const cb = unsafe { JS_NewCFunctionData2(ctx, whpRtcDcOpenTimer, "", 0, 0, 1, @ptrCast(&tdata[0])) };
    whpSetTimeout0(ctx, global, cb);
    JS_FreeValue(ctx, cb);
    return obj;
}

fn whpSanitizeUsvUtf8(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    let has_surrogate = false;
    let i: usize = 0;
    while (i + 2 < raw.len) : (i += 1) {
        if (raw[i] == 0xED && raw[i + 1] >= 0xA0 && raw[i + 1] <= 0xBF && raw[i + 2] >= 0x80 && raw[i + 2] <= 0xBF) {
            has_surrogate = true;
            break;
        }
    }
    if (!has_surrogate) return raw;
    // Arena-scoped sanitized string copy owned by caller's ArenaAllocator
    let out = unsafe { alloc.alloc(u8, raw.len) } catch return raw;
    let j: usize = 0;
    while (j < raw.len) {
        if (j + 2 < raw.len && raw[j] == 0xED && raw[j + 1] >= 0xA0 && raw[j + 1] <= 0xBF && raw[j + 2] >= 0x80 && raw[j + 2] <= 0xBF) {
            out[j] = 0xEF;
            out[j + 1] = 0xBF;
            out[j + 2] = 0xBD;
            j += 3;
        } else {
            out[j] = raw[j];
            j += 1;
        }
    }
    return out;
}

@c fn whpRtcDcSendFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const peer = unsafe { JS_GetPropertyStr(ctx, this_val, "_peer_dc") };
    defer JS_FreeValue(ctx, peer);
    if (!whpIsObj(peer)) return jsUndefined();

    const msg_arg = whpGetArg(argc, argv, 0);
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const raw = whpToStr(ctx, alloc, msg_arg);
    const sanitized = whpSanitizeUsvUtf8(alloc, raw);
    const data_val = jsNewString(ctx, sanitized);
    defer JS_FreeValue(ctx, data_val);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let mev = jsUndefined();
    const me_ctor = unsafe { JS_GetPropertyStr(ctx, global, "MessageEvent") };
    if (JS_IsFunction(ctx, me_ctor)) {
        const init_o = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, init_o, "data", JS_DupValue(ctx, data_val));
            * = JS_SetPropertyStr(ctx, init_o, "origin", jsNewString(ctx, ""));
        }
        const mt = jsNewString(ctx, "message");
        const cargs: [2]JSValue = [ mt, init_o ];
        mev = unsafe { JS_CallConstructor(ctx, me_ctor, 2, @ptrCast(&cargs[0])) };
        JS_FreeValue(ctx, mt);
        JS_FreeValue(ctx, init_o);
        if (jsIsException(mev)) {
            whpClearExc(ctx);
            mev = jsUndefined();
        }
    }
    JS_FreeValue(ctx, me_ctor);

    if (jsIsUndefined(mev)) {
        mev = whpNewEvent(ctx, global, "message");
        unsafe { * = JS_SetPropertyStr(ctx, mev, "data", JS_DupValue(ctx, data_val)); }
    }
    defer JS_FreeValue(ctx, mev);

    let tdata: [2]JSValue = [ peer, mev ];
    const tfn = unsafe { JS_NewCFunctionData2(ctx, whpDispatchWorkerTask, "", 0, 0, 2, @ptrCast(&tdata[0])) };
    whpSetTimeout0(ctx, global, tfn);
    JS_FreeValue(ctx, tfn);
    return jsUndefined();
}

@c fn whpRtcDcCloseFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const rs = unsafe { JS_GetPropertyStr(ctx, this_val, "readyState") };
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    const alloc = arena.allocator();
    const rs_s = whpToStr(ctx, alloc, rs);
    const is_closed = std.mem.eql(u8, rs_s, "closed");
    arena.deinit();
    JS_FreeValue(ctx, rs);
    if (is_closed) return jsUndefined();

    unsafe { * = JS_SetPropertyStr(ctx, this_val, "readyState", jsNewString(ctx, "closed")); }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev = whpNewEvent(ctx, global, "close");
    defer JS_FreeValue(ctx, ev);
    const disp = unsafe { JS_GetPropertyStr(ctx, this_val, "dispatchEvent") };
    if (JS_IsFunction(ctx, disp)) {
        const args: [1]JSValue = [ ev ];
        const r = unsafe { JS_Call(ctx, disp, this_val, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, disp);
    return jsUndefined();
}

// RTCPeerConnection
fn whpCspAllowsWebrtc(doc_csp: []const u8): bool {
    if (doc_csp.len == 0) return true;
    let pol_it = std.mem.splitScalar(u8, doc_csp, '\n');
    while (pol_raw := pol_it.next()) {
        const pol = std.mem.trim(u8, pol_raw, " \t\r\n");
        if (pol.len == 0) continue;
        let dir_it = std.mem.splitScalar(u8, pol, ';');
        while (dir_raw := dir_it.next()) {
            const dir = std.mem.trim(u8, dir_raw, " \t\r\n");
            if (dir.len == 0) continue;
            let sp: usize = 0;
            while (sp < dir.len && dir[sp] != ' ' && dir[sp] != '\t' && dir[sp] != '\r' && dir[sp] != '\n') : (sp += 1) {}
            if (!std.ascii.eqlIgnoreCase(dir[0..sp], "webrtc")) continue;
            const val = std.mem.trim(u8, dir[sp..], " \t\r\n");
            if (!std.ascii.eqlIgnoreCase(val, "'allow'")) return false;
        }
    }
    return true;
}

@c fn whpRtcPcFailTimer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const pc = unsafe { func_data[0] };
    const cs = unsafe { JS_GetPropertyStr(ctx, pc, "connectionState") };
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    const alloc = arena.allocator();
    const cs_s = whpToStr(ctx, alloc, cs);
    const is_closed = std.mem.eql(u8, cs_s, "closed");
    JS_FreeValue(ctx, cs);
    if (is_closed) {
        arena.deinit();
        return jsUndefined();
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const csp_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_doc_csp") };
    const csp_s = whpToStr(ctx, alloc, csp_v);
    const webrtc_allowed = whpCspAllowsWebrtc(csp_s);
    JS_FreeValue(ctx, csp_v);
    arena.deinit();

    const state_str = if (webrtc_allowed) "connected" else "failed";
    unsafe {
        * = JS_SetPropertyStr(ctx, pc, "iceConnectionState", jsNewString(ctx, state_str));
        * = JS_SetPropertyStr(ctx, pc, "connectionState", jsNewString(ctx, state_str));
    }
    const disp = unsafe { JS_GetPropertyStr(ctx, pc, "dispatchEvent") };
    if (JS_IsFunction(ctx, disp)) {
        const ev1 = whpNewEvent(ctx, global, "iceconnectionstatechange");
        const args1: [1]JSValue = [ ev1 ];
        const r1 = unsafe { JS_Call(ctx, disp, pc, 1, @ptrCast(&args1[0])) };
        if (jsIsException(r1)) whpClearExc(ctx) else JS_FreeValue(ctx, r1);
        JS_FreeValue(ctx, ev1);

        const ev2 = whpNewEvent(ctx, global, "connectionstatechange");
        const args2: [1]JSValue = [ ev2 ];
        const r2 = unsafe { JS_Call(ctx, disp, pc, 1, @ptrCast(&args2[0])) };
        if (jsIsException(r2)) whpClearExc(ctx) else JS_FreeValue(ctx, r2);
        JS_FreeValue(ctx, ev2);
    }
    JS_FreeValue(ctx, disp);
    return jsUndefined();
}

@c fn whpRtcPcCtorFn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const obj = whpNewInstance(ctx, new_target);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    whpCallEventTargetInit(ctx, global, obj);

    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "connectionState", jsNewString(ctx, "new"));
        * = JS_SetPropertyStr(ctx, obj, "iceConnectionState", jsNewString(ctx, "new"));
        * = JS_SetPropertyStr(ctx, obj, "signalingState", jsNewString(ctx, "stable"));
        * = JS_SetPropertyStr(ctx, obj, "iceGatheringState", jsNewString(ctx, "new"));
        * = JS_SetPropertyStr(ctx, obj, "localDescription", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "remoteDescription", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onconnectionstatechange", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "oniceconnectionstatechange", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onsignalingstatechange", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onicegatheringstatechange", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onicecandidate", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "ondatachannel", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "ontrack", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onnegotiationneeded", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "_senders", JS_NewArray(ctx));
        * = JS_SetPropertyStr(ctx, obj, "_local_dcs", JS_NewArray(ctx));
    }

    let tdata: [1]JSValue = [ obj ];
    const cb = unsafe { JS_NewCFunctionData2(ctx, whpRtcPcFailTimer, "", 0, 0, 1, @ptrCast(&tdata[0])) };
    whpSetTimeout0(ctx, global, cb);
    JS_FreeValue(ctx, cb);
    return obj;
}

@c fn whpRtcPcSetRemoteDescFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const desc = whpGetArg(argc, argv, 0);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let val = jsNull();
    if (jsToBool(ctx, desc)) {
        const ctor = unsafe { JS_GetPropertyStr(ctx, global, "RTCSessionDescription") };
        const args: [1]JSValue = [ desc ];
        val = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, ctor);
        if (jsIsException(val)) return val;
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "remoteDescription", val); }
    if (whpIsObj(val)) {
        const tv = unsafe { JS_GetPropertyStr(ctx, val, "type") };
        let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
        const alloc = arena.allocator();
        const ts = whpToStr(ctx, alloc, tv);
        const is_offer = std.mem.eql(u8, ts, "offer");
        arena.deinit();
        JS_FreeValue(ctx, tv);
        if (is_offer) {
            const offerer = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_rtc_last_offerer") };
            if (whpIsObj(offerer) && !whpSameObj(offerer, this_val)) {
                unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_rtc_last_offerer", jsNull()); }
                const dcs = unsafe { JS_GetPropertyStr(ctx, offerer, "_local_dcs") };
                const dc_ctor = unsafe { JS_GetPropertyStr(ctx, global, "RTCDataChannel") };
                if (JS_IsArray(dcs) && JS_IsFunction(ctx, dc_ctor)) {
                    const dlen = whpGetArrayLen(ctx, dcs);
                    let di: u32 = 0;
                    while (di < dlen) : (di += 1) {
                        const dc1 = unsafe { JS_GetPropertyUint32(ctx, dcs, di) };
                        if (!whpIsObj(dc1)) {
                            JS_FreeValue(ctx, dc1);
                            continue;
                        }
                        const existing_peer = unsafe { JS_GetPropertyStr(ctx, dc1, "_peer_dc") };
                        const has_peer = whpIsObj(existing_peer);
                        JS_FreeValue(ctx, existing_peer);
                        if (has_peer) {
                            JS_FreeValue(ctx, dc1);
                            continue;
                        }
                        const lbl = unsafe { JS_GetPropertyStr(ctx, dc1, "label") };
                        const ord = unsafe { JS_GetPropertyStr(ctx, dc1, "ordered") };
                        const opts = JS_NewObject(ctx);
                        unsafe { * = JS_SetPropertyStr(ctx, opts, "ordered", ord); }
                        const cargs: [2]JSValue = [ lbl, opts ];
                        const dc2 = unsafe { JS_CallConstructor(ctx, dc_ctor, 2, @ptrCast(&cargs[0])) };
                        JS_FreeValue(ctx, lbl);
                        JS_FreeValue(ctx, opts);
                        if (!jsIsException(dc2) && whpIsObj(dc2)) {
                            unsafe {
                                * = JS_SetPropertyStr(ctx, dc2, "_dc_open_wait", jsBool(true));
                                * = JS_SetPropertyStr(ctx, dc1, "_peer_dc", JS_DupValue(ctx, dc2));
                                * = JS_SetPropertyStr(ctx, dc2, "_peer_dc", JS_DupValue(ctx, dc1));
                            }
                            const ev = whpNewEvent(ctx, global, "datachannel");
                            unsafe { * = JS_SetPropertyStr(ctx, ev, "channel", JS_DupValue(ctx, dc2)); }
                            let tdata: [2]JSValue = [ this_val, ev ];
                            const tfn = unsafe { JS_NewCFunctionData2(ctx, whpDispatchWorkerTask, "", 0, 0, 2, @ptrCast(&tdata[0])) };
                            whpSetTimeout0(ctx, global, tfn);
                            JS_FreeValue(ctx, tfn);
                            JS_FreeValue(ctx, ev);
                        } else if (jsIsException(dc2)) {
                            whpClearExc(ctx);
                        }
                        JS_FreeValue(ctx, dc2);
                        JS_FreeValue(ctx, dc1);
                    }
                }
                JS_FreeValue(ctx, dc_ctor);
                JS_FreeValue(ctx, dcs);
            }
            JS_FreeValue(ctx, offerer);
        }
    }
    return whpPromiseResolve(ctx, global, jsUndefined());
}

@c fn whpRtcPcSetLocalDescFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const desc = whpGetArg(argc, argv, 0);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let val = jsNull();
    if (jsToBool(ctx, desc)) {
        const ctor = unsafe { JS_GetPropertyStr(ctx, global, "RTCSessionDescription") };
        const args: [1]JSValue = [ desc ];
        val = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, ctor);
        if (jsIsException(val)) return val;
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "localDescription", val); }
    return whpPromiseResolve(ctx, global, jsUndefined());
}

@c fn whpRtcPcCreateOfferFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "RTCSessionDescription") };
    defer JS_FreeValue(ctx, ctor);
    const init_o = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_o, "type", jsNewString(ctx, "offer"));
        * = JS_SetPropertyStr(ctx, init_o, "sdp", jsNewString(ctx, ""));
    }
    const args: [1]JSValue = [ init_o ];
    const sd = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, init_o);
    if (jsIsException(sd)) return sd;
    const dcs = unsafe { JS_GetPropertyStr(ctx, this_val, "_local_dcs") };
    if (JS_IsArray(dcs) && whpGetArrayLen(ctx, dcs) > 0) {
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_rtc_last_offerer", JS_DupValue(ctx, this_val)); }
    }
    JS_FreeValue(ctx, dcs);
    const p = whpPromiseResolve(ctx, global, sd);
    JS_FreeValue(ctx, sd);
    return p;
}

@c fn whpRtcPcCreateAnswerFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "RTCSessionDescription") };
    defer JS_FreeValue(ctx, ctor);
    const init_o = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_o, "type", jsNewString(ctx, "answer"));
        * = JS_SetPropertyStr(ctx, init_o, "sdp", jsNewString(ctx, ""));
    }
    const args: [1]JSValue = [ init_o ];
    const sd = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, init_o);
    if (jsIsException(sd)) return sd;
    const p = whpPromiseResolve(ctx, global, sd);
    JS_FreeValue(ctx, sd);
    return p;
}

@c fn whpRtcPcGetStatsFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const map_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Map") };
    defer JS_FreeValue(ctx, map_ctor);
    let empty: [0]JSValue = [];
    const m = unsafe { JS_CallConstructor(ctx, map_ctor, 0, @ptrCast(&empty)) };
    if (jsIsException(m)) return m;
    const p = whpPromiseResolve(ctx, global, m);
    JS_FreeValue(ctx, m);
    return p;
}

@c fn whpSenderReplaceTrackFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const sender = unsafe { func_data[0] };
    const nt = whpGetArg(argc, argv, 0);
    unsafe { * = JS_SetPropertyStr(ctx, sender, "track", if (jsToBool(ctx, nt)) JS_DupValue(ctx, nt) else jsNull()); }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    return whpPromiseResolve(ctx, global, jsUndefined());
}

@c fn whpRtcPcAddTrackFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const trk = whpGetArg(argc, argv, 0);
    const sender = JS_NewObject(ctx);
    unsafe { * = JS_SetPropertyStr(ctx, sender, "track", if (jsToBool(ctx, trk)) JS_DupValue(ctx, trk) else jsNull()); }
    let sdata: [1]JSValue = [ sender ];
    const rep_fn = unsafe { JS_NewCFunctionData2(ctx, whpSenderReplaceTrackFn, "replaceTrack", 1, 0, 1, @ptrCast(&sdata[0])) };
    const gp_fn = JS_NewCFunction2(ctx, whpReturnEmptyObjFn, "getParameters", 0, JS_CFUNC_generic, 0);
    const sp_fn = JS_NewCFunction2(ctx, whpReturnPromiseUndefFn, "setParameters", 0, JS_CFUNC_generic, 0);
    unsafe {
        * = JS_SetPropertyStr(ctx, sender, "replaceTrack", rep_fn);
        * = JS_SetPropertyStr(ctx, sender, "getParameters", gp_fn);
        * = JS_SetPropertyStr(ctx, sender, "setParameters", sp_fn);
    }
    const senders = unsafe { JS_GetPropertyStr(ctx, this_val, "_senders") };
    if (JS_IsArray(senders)) {
        const slen = whpGetArrayLen(ctx, senders);
        * = JS_SetPropertyUint32(ctx, senders, slen, JS_DupValue(ctx, sender));
    }
    JS_FreeValue(ctx, senders);
    return sender;
}

@c fn whpRtcPcGetSendersFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const senders = unsafe { JS_GetPropertyStr(ctx, this_val, "_senders") };
    defer JS_FreeValue(ctx, senders);
    const out = JS_NewArray(ctx);
    if (JS_IsArray(senders)) {
        const slen = whpGetArrayLen(ctx, senders);
        let i: u32 = 0;
        while (i < slen) : (i += 1) {
            * = JS_SetPropertyUint32(ctx, out, i, JS_GetPropertyUint32(ctx, senders, i));
        }
    }
    return out;
}

@c fn whpRtcPcCreateDataChannelFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "RTCDataChannel") };
    defer JS_FreeValue(ctx, ctor);
    const args: [2]JSValue = [ whpGetArg(argc, argv, 0), whpGetArg(argc, argv, 1) ];
    const dc = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
    if (!jsIsException(dc) && whpIsObj(dc)) {
        const dcs = unsafe { JS_GetPropertyStr(ctx, this_val, "_local_dcs") };
        if (JS_IsArray(dcs)) {
            const dlen = whpGetArrayLen(ctx, dcs);
            * = JS_SetPropertyUint32(ctx, dcs, dlen, JS_DupValue(ctx, dc));
        }
        JS_FreeValue(ctx, dcs);
    }
    return dc;
}

@c fn whpRtcPcCloseFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    unsafe {
        * = JS_SetPropertyStr(ctx, this_val, "connectionState", jsNewString(ctx, "closed"));
        * = JS_SetPropertyStr(ctx, this_val, "iceConnectionState", jsNewString(ctx, "closed"));
        * = JS_SetPropertyStr(ctx, this_val, "signalingState", jsNewString(ctx, "closed"));
    }
    return jsUndefined();
}

// navigator.mediaDevices
@c fn whpMediaDevicesGetUserMediaFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const de = whpNewDOMException(ctx, global, "Permission denied", "NotAllowedError");
    const p = whpPromiseReject(ctx, global, de);
    JS_FreeValue(ctx, de);
    return p;
}

@c fn whpMediaDevicesEnumDevicesFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const arr = JS_NewArray(ctx);
    const p = whpPromiseResolve(ctx, global, arr);
    JS_FreeValue(ctx, arr);
    return p;
}

// navigator.permissions
@c fn whpPermNoopFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsUndefined();
}

@c fn whpPermDispFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    * = argc;
    * = argv;
    return jsBool(true);
}

@c fn whpPermissionsQueryFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const desc = whpGetArg(argc, argv, 0);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    let name_s: []const u8 = "";
    if (whpIsObj(desc)) {
        const nv = unsafe { JS_GetPropertyStr(ctx, desc, "name") };
        if (jsToBool(ctx, nv)) name_s = whpToStr(ctx, alloc, nv);
        JS_FreeValue(ctx, nv);
    }

    let gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
    if (!whpIsObj(gt)) {
        JS_FreeValue(ctx, gt);
        gt = JS_DupValue(ctx, global);
    }
    defer JS_FreeValue(ctx, gt);

    const map = unsafe { JS_GetPropertyStr(ctx, gt, "__capsurf_permissions") };
    defer JS_FreeValue(ctx, map);
    const loc = unsafe { JS_GetPropertyStr(ctx, gt, "location") };
    defer JS_FreeValue(ctx, loc);

    let cur_origin_s: []const u8 = "";
    if (whpIsObj(loc)) {
        const ov = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
        if (jsToBool(ctx, ov)) cur_origin_s = whpToStr(ctx, alloc, ov);
        JS_FreeValue(ctx, ov);
    }

    let state_s: []const u8 = "prompt";
    if (whpIsObj(map) && name_s.len > 0) {
        const name_z = whpToStrZ(ctx, alloc, jsNewString(ctx, name_s));
        let granted = false;
        if (cur_origin_s.len > 0) {
            // Arena-scoped NUL-terminated origin key owned by caller's ArenaAllocator
            const co_opt: ([:0]u8)? = unsafe { alloc.allocSentinel(u8, cur_origin_s.len, 0) } catch null;
            if (co_z := co_opt) {
                if (co_z.len == cur_origin_s.len) {
                    std.mem.copyForwards(u8, co_z, cur_origin_s);
                    const mo = unsafe { JS_GetPropertyStr(ctx, map, co_z.ptr) };
                    if (whpIsObj(mo)) {
                        const mv = unsafe { JS_GetPropertyStr(ctx, mo, name_z.ptr) };
                        granted = jsToBool(ctx, mv);
                        JS_FreeValue(ctx, mv);
                    }
                    JS_FreeValue(ctx, mo);
                }
            }
        }
        if (!granted) {
            const mw = unsafe { JS_GetPropertyStr(ctx, map, "*") };
            if (whpIsObj(mw)) {
                const mv = unsafe { JS_GetPropertyStr(ctx, mw, name_z.ptr) };
                granted = jsToBool(ctx, mv);
                JS_FreeValue(ctx, mv);
            }
            JS_FreeValue(ctx, mw);
        }
        if (granted) state_s = "granted";
    }

    const res_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, res_obj, "name", jsNewString(ctx, name_s));
        * = JS_SetPropertyStr(ctx, res_obj, "state", jsNewString(ctx, state_s));
        * = JS_SetPropertyStr(ctx, res_obj, "onchange", jsNull());
        * = JS_SetPropertyStr(ctx, res_obj, "addEventListener", JS_NewCFunction2(ctx, whpPermNoopFn, "addEventListener", 0, JS_CFUNC_generic, 0));
        * = JS_SetPropertyStr(ctx, res_obj, "removeEventListener", JS_NewCFunction2(ctx, whpPermNoopFn, "removeEventListener", 0, JS_CFUNC_generic, 0));
        * = JS_SetPropertyStr(ctx, res_obj, "dispatchEvent", JS_NewCFunction2(ctx, whpPermDispFn, "dispatchEvent", 0, JS_CFUNC_generic, 0));
    }
    const p = whpPromiseResolve(ctx, global, res_obj);
    JS_FreeValue(ctx, res_obj);
    return p;
}

// IdleDetector
fn whpGetIdleStates(ctx: *JSContext, g_idle: JSValue, out_user: *[]const u8, out_screen: *[]const u8) {
    const ov = unsafe { JS_GetPropertyStr(ctx, g_idle, "__capsurf_idle_override") };
    defer JS_FreeValue(ctx, ov);
    if (whpIsObj(ov)) {
        const ua = unsafe { JS_GetPropertyStr(ctx, ov, "isUserActive") };
        const su = unsafe { JS_GetPropertyStr(ctx, ov, "isScreenUnlocked") };
        out_user.* = if (jsToBool(ctx, ua)) "active" else "idle";
        out_screen.* = if (jsToBool(ctx, su)) "unlocked" else "locked";
        JS_FreeValue(ctx, ua);
        JS_FreeValue(ctx, su);
        return;
    }
    out_user.* = "active";
    out_screen.* = "unlocked";
}

@c fn whpIdleDetectorCtorFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const obj = whpNewInstance(ctx, this_val);
    const options = whpGetArg(argc, argv, 0);
    let sig_v = jsNull();
    if (whpIsObj(options)) {
        const sv = unsafe { JS_GetPropertyStr(ctx, options, "signal") };
        if (jsToBool(ctx, sv)) sig_v = sv else JS_FreeValue(ctx, sv);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "userState", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "screenState", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onchange", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "_signal", sig_v);
        * = JS_SetPropertyStr(ctx, obj, "_started", jsBool(false));
        * = JS_SetPropertyStr(ctx, obj, "_listeners", JS_NewObject(ctx));
    }
    return obj;
}

@c fn whpIdleRequestPermFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gv = jsNewString(ctx, "granted");
    const p = whpPromiseResolve(ctx, global, gv);
    JS_FreeValue(ctx, gv);
    return p;
}

@c fn whpIdleAddListenerFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const t_v = whpGetArg(argc, argv, 0);
    const fn_v = whpGetArg(argc, argv, 1);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    const listeners = unsafe { JS_GetPropertyStr(ctx, this_val, "_listeners") };
    defer JS_FreeValue(ctx, listeners);
    if (!whpIsObj(listeners)) return jsUndefined();

    const atom = JS_ValueToAtom(ctx, t_v);
    defer JS_FreeAtom(ctx, atom);
    let list = JS_GetProperty(ctx, listeners, atom);
    if (!JS_IsArray(list)) {
        JS_FreeValue(ctx, list);
        list = JS_NewArray(ctx);
        * = JS_SetProperty(ctx, listeners, atom, JS_DupValue(ctx, list));
    }
    defer JS_FreeValue(ctx, list);

    const llen = whpGetArrayLen(ctx, list);
    let i: u32 = 0;
    while (i < llen) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, list, i);
        const same = whpSameObj(item, fn_v);
        JS_FreeValue(ctx, item);
        if (same) return jsUndefined();
    }
    * = JS_SetPropertyUint32(ctx, list, llen, JS_DupValue(ctx, fn_v));
    return jsUndefined();
}

@c fn whpIdleRemoveListenerFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const t_v = whpGetArg(argc, argv, 0);
    const fn_v = whpGetArg(argc, argv, 1);
    const listeners = unsafe { JS_GetPropertyStr(ctx, this_val, "_listeners") };
    defer JS_FreeValue(ctx, listeners);
    if (!whpIsObj(listeners)) return jsUndefined();

    const atom = JS_ValueToAtom(ctx, t_v);
    const list = JS_GetProperty(ctx, listeners, atom);
    JS_FreeAtom(ctx, atom);
    defer JS_FreeValue(ctx, list);
    if (!JS_IsArray(list)) return jsUndefined();

    const idx_of = unsafe { JS_GetPropertyStr(ctx, list, "indexOf") };
    const splice_fn = unsafe { JS_GetPropertyStr(ctx, list, "splice") };
    if (JS_IsFunction(ctx, idx_of) && JS_IsFunction(ctx, splice_fn)) {
        const iargs: [1]JSValue = [ fn_v ];
        const iv = unsafe { JS_Call(ctx, idx_of, list, 1, @ptrCast(&iargs[0])) };
        let idx: i32 = -1;
        * = JS_ToInt32(ctx, &idx, iv);
        JS_FreeValue(ctx, iv);
        if (idx != -1) {
            const sargs: [2]JSValue = [ jsInt(idx), jsInt(1) ];
            const sr = unsafe { JS_Call(ctx, splice_fn, list, 2, @ptrCast(&sargs[0])) };
            if (jsIsException(sr)) whpClearExc(ctx) else JS_FreeValue(ctx, sr);
        }
    }
    JS_FreeValue(ctx, idx_of);
    JS_FreeValue(ctx, splice_fn);
    return jsUndefined();
}

@c fn whpIdleDispatchEventFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ev = whpGetArg(argc, argv, 0);
    if (!whpIsObj(ev)) return jsBool(true);
    const ev_type = unsafe { JS_GetPropertyStr(ctx, ev, "type") };
    defer JS_FreeValue(ctx, ev_type);
    if (!jsToBool(ctx, ev_type)) return jsBool(true);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const ts = whpToStr(ctx, alloc, ev_type);

    if (std.mem.eql(u8, ts, "change")) {
        const oc = unsafe { JS_GetPropertyStr(ctx, this_val, "onchange") };
        if (JS_IsFunction(ctx, oc)) {
            const args: [1]JSValue = [ ev ];
            const r = unsafe { JS_Call(ctx, oc, this_val, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, oc);
    }

    const listeners = unsafe { JS_GetPropertyStr(ctx, this_val, "_listeners") };
    defer JS_FreeValue(ctx, listeners);
    if (whpIsObj(listeners)) {
        const atom = JS_ValueToAtom(ctx, ev_type);
        const list = JS_GetProperty(ctx, listeners, atom);
        JS_FreeAtom(ctx, atom);
        if (JS_IsArray(list)) {
            const llen = whpGetArrayLen(ctx, list);
            let copy = ManagedVec<JSValue>.init(alloc);
            let i: u32 = 0;
            while (i < llen) : (i += 1) {
                copy.push(JS_GetPropertyUint32(ctx, list, i)) catch {};
            }
            for (cb of copy.items) {
                const args: [1]JSValue = [ ev ];
                const r = unsafe { JS_Call(ctx, cb, this_val, 1, @ptrCast(&args[0])) };
                if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, cb);
            }
        }
        JS_FreeValue(ctx, list);
    }

    const dp = unsafe { JS_GetPropertyStr(ctx, ev, "defaultPrevented") };
    const prevented = jsToBool(ctx, dp);
    JS_FreeValue(ctx, dp);
    return jsBool(!prevented);
}

@c fn whpIdleAbortCb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const det = unsafe { func_data[0] };
    const g_idle = unsafe { func_data[1] };
    unsafe { * = JS_SetPropertyStr(ctx, det, "_started", jsBool(false)); }
    const set_v = unsafe { JS_GetPropertyStr(ctx, g_idle, "__capsurf_idle_detectors") };
    if (whpIsObj(set_v)) {
        const del_fn = unsafe { JS_GetPropertyStr(ctx, set_v, "delete") };
        if (JS_IsFunction(ctx, del_fn)) {
            const dargs: [1]JSValue = [ det ];
            const r = unsafe { JS_Call(ctx, del_fn, set_v, 1, @ptrCast(&dargs[0])) };
            if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, del_fn);
    }
    JS_FreeValue(ctx, set_v);
    return jsUndefined();
}

@c fn whpIdleStartFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const g_idle = unsafe { func_data[0] };
    const options = whpGetArg(argc, argv, 0);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let sig = jsNull();
    if (whpIsObj(options)) {
        const sv = unsafe { JS_GetPropertyStr(ctx, options, "signal") };
        if (jsToBool(ctx, sv)) sig = sv else JS_FreeValue(ctx, sv);
    }
    if (jsIsNull(sig)) {
        JS_FreeValue(ctx, sig);
        sig = unsafe { JS_GetPropertyStr(ctx, this_val, "_signal") };
    }
    defer JS_FreeValue(ctx, sig);

    if (whpIsObj(sig)) {
        const ab = unsafe { JS_GetPropertyStr(ctx, sig, "aborted") };
        const is_aborted = jsToBool(ctx, ab);
        JS_FreeValue(ctx, ab);
        if (is_aborted) {
            const de = whpNewDOMException(ctx, global, "The operation was aborted.", "AbortError");
            const p = whpPromiseReject(ctx, global, de);
            JS_FreeValue(ctx, de);
            return p;
        }
        const ael = unsafe { JS_GetPropertyStr(ctx, sig, "addEventListener") };
        if (JS_IsFunction(ctx, ael)) {
            let adata: [2]JSValue = [ this_val, g_idle ];
            const cb = unsafe { JS_NewCFunctionData2(ctx, whpIdleAbortCb, "", 0, 0, 2, @ptrCast(&adata[0])) };
            const av = jsNewString(ctx, "abort");
            const aargs: [2]JSValue = [ av, cb ];
            const r = unsafe { JS_Call(ctx, ael, sig, 2, @ptrCast(&aargs[0])) };
            if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, av);
            JS_FreeValue(ctx, cb);
        }
        JS_FreeValue(ctx, ael);
    }

    let u_s: []const u8 = "active";
    let sc_s: []const u8 = "unlocked";
    whpGetIdleStates(ctx, g_idle, &u_s, &sc_s);
    unsafe {
        * = JS_SetPropertyStr(ctx, this_val, "userState", jsNewString(ctx, u_s));
        * = JS_SetPropertyStr(ctx, this_val, "screenState", jsNewString(ctx, sc_s));
        * = JS_SetPropertyStr(ctx, this_val, "_started", jsBool(true));
    }

    const set_v = unsafe { JS_GetPropertyStr(ctx, g_idle, "__capsurf_idle_detectors") };
    if (whpIsObj(set_v)) {
        const add_fn = unsafe { JS_GetPropertyStr(ctx, set_v, "add") };
        if (JS_IsFunction(ctx, add_fn)) {
            const aargs: [1]JSValue = [ this_val ];
            const r = unsafe { JS_Call(ctx, add_fn, set_v, 1, @ptrCast(&aargs[0])) };
            if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, add_fn);
    }
    JS_FreeValue(ctx, set_v);

    const disp = unsafe { JS_GetPropertyStr(ctx, this_val, "dispatchEvent") };
    if (JS_IsFunction(ctx, disp)) {
        const ev = whpNewEvent(ctx, global, "change");
        const dargs: [1]JSValue = [ ev ];
        const r = unsafe { JS_Call(ctx, disp, this_val, 1, @ptrCast(&dargs[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, ev);
    }
    JS_FreeValue(ctx, disp);

    return whpPromiseResolve(ctx, global, jsUndefined());
}

@c fn whpIdleNotifyIterCb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    const det = whpGetArg(argc, argv, 0);
    if (!whpIsObj(det)) return jsUndefined();
    const st = unsafe { JS_GetPropertyStr(ctx, det, "_started") };
    const started = jsToBool(ctx, st);
    JS_FreeValue(ctx, st);
    if (!started) return jsUndefined();

    const g_idle = unsafe { func_data[0] };
    let u_s: []const u8 = "active";
    let sc_s: []const u8 = "unlocked";
    whpGetIdleStates(ctx, g_idle, &u_s, &sc_s);
    unsafe {
        * = JS_SetPropertyStr(ctx, det, "userState", jsNewString(ctx, u_s));
        * = JS_SetPropertyStr(ctx, det, "screenState", jsNewString(ctx, sc_s));
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const disp = unsafe { JS_GetPropertyStr(ctx, det, "dispatchEvent") };
    if (JS_IsFunction(ctx, disp)) {
        const ev = whpNewEvent(ctx, global, "change");
        const dargs: [1]JSValue = [ ev ];
        const r = unsafe { JS_Call(ctx, disp, det, 1, @ptrCast(&dargs[0])) };
        if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, ev);
    }
    JS_FreeValue(ctx, disp);
    return jsUndefined();
}

@c fn whpIdleNotifyFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const g_idle = unsafe { func_data[0] };
    const set_v = unsafe { JS_GetPropertyStr(ctx, g_idle, "__capsurf_idle_detectors") };
    defer JS_FreeValue(ctx, set_v);
    if (whpIsObj(set_v)) {
        const fe_fn = unsafe { JS_GetPropertyStr(ctx, set_v, "forEach") };
        if (JS_IsFunction(ctx, fe_fn)) {
            let fdata: [1]JSValue = [ g_idle ];
            const cb = unsafe { JS_NewCFunctionData2(ctx, whpIdleNotifyIterCb, "", 1, 0, 1, @ptrCast(&fdata[0])) };
            const args: [1]JSValue = [ cb ];
            const r = unsafe { JS_Call(ctx, fe_fn, set_v, 1, @ptrCast(&args[0])) };
            if (jsIsException(r)) whpClearExc(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, cb);
        }
        JS_FreeValue(ctx, fe_fn);
    }
    return jsUndefined();
}

// __capsurf_autofill_trigger
fn whpAutofillSetVal(ctx: *JSContext, global: JSValue, inp: JSValue, val: JSValue) {
    if (jsIsUndefined(val) || jsIsNull(val)) return;
    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const s = whpToStr(ctx, alloc, val);
    unsafe { * = JS_SetPropertyStr(ctx, inp, "value", jsNewString(ctx, s)); }

    const disp = unsafe { JS_GetPropertyStr(ctx, inp, "dispatchEvent") };
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    if (JS_IsFunction(ctx, disp) && JS_IsFunction(ctx, ev_ctor)) {
        const init_o = JS_NewObject(ctx);
        unsafe { * = JS_SetPropertyStr(ctx, init_o, "bubbles", jsBool(true)); }

        const t1 = jsNewString(ctx, "input");
        const cargs1: [2]JSValue = [ t1, init_o ];
        const ev1 = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&cargs1[0])) };
        JS_FreeValue(ctx, t1);
        if (!jsIsException(ev1)) {
            const d1: [1]JSValue = [ ev1 ];
            const r1 = unsafe { JS_Call(ctx, disp, inp, 1, @ptrCast(&d1[0])) };
            if (jsIsException(r1)) whpClearExc(ctx) else JS_FreeValue(ctx, r1);
            JS_FreeValue(ctx, ev1);
        } else {
            whpClearExc(ctx);
        }

        const t2 = jsNewString(ctx, "change");
        const cargs2: [2]JSValue = [ t2, init_o ];
        const ev2 = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&cargs2[0])) };
        JS_FreeValue(ctx, t2);
        if (!jsIsException(ev2)) {
            const d2: [1]JSValue = [ ev2 ];
            const r2 = unsafe { JS_Call(ctx, disp, inp, 1, @ptrCast(&d2[0])) };
            if (jsIsException(r2)) whpClearExc(ctx) else JS_FreeValue(ctx, r2);
            JS_FreeValue(ctx, ev2);
        } else {
            whpClearExc(ctx);
        }

        JS_FreeValue(ctx, init_o);
    }
    JS_FreeValue(ctx, ev_ctor);
    JS_FreeValue(ctx, disp);
}

fn whpAutofillGetInputProp(ctx: *JSContext, alloc: std.mem.Allocator, inp: JSValue, attr: [*:0]const u8): []u8 {
    const v = whpGetElAttrStr(ctx, inp, attr);
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) return "";
    const s = whpToStr(ctx, alloc, v);
    return whpLowerAscii(alloc, whpTrimAscii(s));
}

@c fn whpAutofillTriggerFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const params = whpGetArg(argc, argv, 0);
    if (!whpIsObj(params)) return jsBool(false);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    let el = jsNull();
    const fid_v = unsafe { JS_GetPropertyStr(ctx, params, "fieldId") };
    const get_obj_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_get_object") };
    if (jsToBool(ctx, fid_v) && JS_IsFunction(ctx, get_obj_fn)) {
        const fid_s = whpToStr(ctx, alloc, fid_v);
        const key_s = std.fmt.allocPrint(alloc, "node:{s}", .{fid_s}) catch "";
        const kv = jsNewString(ctx, key_s);
        const gargs: [1]JSValue = [ kv ];
        const r = unsafe { JS_Call(ctx, get_obj_fn, global, 1, @ptrCast(&gargs[0])) };
        JS_FreeValue(ctx, kv);
        if (!jsIsException(r)) {
            JS_FreeValue(ctx, el);
            el = r;
        } else {
            whpClearExc(ctx);
        }
    }
    JS_FreeValue(ctx, get_obj_fn);
    JS_FreeValue(ctx, fid_v);

    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    defer JS_FreeValue(ctx, doc);
    if (!whpIsObj(el) && whpIsObj(doc)) {
        JS_FreeValue(ctx, el);
        el = unsafe { JS_GetPropertyStr(ctx, doc, "activeElement") };
        if (!whpIsObj(el)) {
            JS_FreeValue(ctx, el);
            const qs = unsafe { JS_GetPropertyStr(ctx, doc, "querySelector") };
            if (JS_IsFunction(ctx, qs)) {
                const sel = jsNewString(ctx, "form input, input");
                const qargs: [1]JSValue = [ sel ];
                el = unsafe { JS_Call(ctx, qs, doc, 1, @ptrCast(&qargs[0])) };
                JS_FreeValue(ctx, sel);
                if (jsIsException(el)) {
                    whpClearExc(ctx);
                    el = jsNull();
                }
            } else {
                el = jsNull();
            }
            JS_FreeValue(ctx, qs);
        }
    }
    defer JS_FreeValue(ctx, el);

    let root = jsNull();
    if (whpIsObj(el)) {
        const fm = unsafe { JS_GetPropertyStr(ctx, el, "form") };
        if (whpIsObj(fm)) {
            root = fm;
        } else {
            JS_FreeValue(ctx, fm);
            const cl = unsafe { JS_GetPropertyStr(ctx, el, "closest") };
            if (JS_IsFunction(ctx, cl)) {
                const fstr = jsNewString(ctx, "form");
                const cargs: [1]JSValue = [ fstr ];
                const cr = unsafe { JS_Call(ctx, cl, el, 1, @ptrCast(&cargs[0])) };
                JS_FreeValue(ctx, fstr);
                if (!jsIsException(cr) && whpIsObj(cr)) {
                    root = cr;
                } else {
                    if (jsIsException(cr)) whpClearExc(ctx) else JS_FreeValue(ctx, cr);
                }
            }
            JS_FreeValue(ctx, cl);
        }
    }
    if (!whpIsObj(root) && whpIsObj(doc)) {
        JS_FreeValue(ctx, root);
        root = JS_DupValue(ctx, doc);
    }
    defer JS_FreeValue(ctx, root);
    if (!whpIsObj(root)) return jsBool(false);

    let inputs = ManagedVec<JSValue>.init(alloc);
    defer {
        for (inp of inputs.items) {
            JS_FreeValue(ctx, inp);
        }
    }

    const qsa = unsafe { JS_GetPropertyStr(ctx, root, "querySelectorAll") };
    if (JS_IsFunction(ctx, qsa)) {
        const sel = jsNewString(ctx, "input, select, textarea");
        const qargs: [1]JSValue = [ sel ];
        const nl = unsafe { JS_Call(ctx, qsa, root, 1, @ptrCast(&qargs[0])) };
        JS_FreeValue(ctx, sel);
        if (!jsIsException(nl) && whpIsObj(nl)) {
            const nlen = whpGetArrayLen(ctx, nl);
            let i: u32 = 0;
            while (i < nlen) : (i += 1) {
                inputs.push(JS_GetPropertyUint32(ctx, nl, i)) catch {};
            }
        } else if (jsIsException(nl)) {
            whpClearExc(ctx);
        }
        JS_FreeValue(ctx, nl);
    }
    JS_FreeValue(ctx, qsa);
    if (inputs.items.len == 0 && whpIsObj(el)) {
        inputs.push(JS_DupValue(ctx, el)) catch {};
    }

    const card = unsafe { JS_GetPropertyStr(ctx, params, "card") };
    defer JS_FreeValue(ctx, card);
    const has_card = whpIsObj(card);

    const addr = unsafe { JS_GetPropertyStr(ctx, params, "address") };
    defer JS_FreeValue(ctx, addr);
    const addr_fields = if (whpIsObj(addr)) unsafe { JS_GetPropertyStr(ctx, addr, "fields") } else jsUndefined();
    defer JS_FreeValue(ctx, addr_fields);
    const has_addr = JS_IsArray(addr_fields);

    for (inp of inputs.items) {
        if (!whpIsObj(inp)) continue;
        const itype = whpAutofillGetInputProp(ctx, alloc, inp, "type");
        if (std.mem.eql(u8, itype, "submit") || std.mem.eql(u8, itype, "button") ||
            std.mem.eql(u8, itype, "reset") || std.mem.eql(u8, itype, "image") ||
            std.mem.eql(u8, itype, "hidden") || std.mem.eql(u8, itype, "file"))
        {
            continue;
        }
        const ac = whpAutofillGetInputProp(ctx, alloc, inp, "autocomplete");
        const nm = whpAutofillGetInputProp(ctx, alloc, inp, "name");
        const id_s = whpAutofillGetInputProp(ctx, alloc, inp, "id");

        if (has_card) {
            let handled = false;
            if (std.mem.eql(u8, ac, "cc-name") || std.mem.eql(u8, ac, "name") ||
                std.mem.eql(u8, nm, "ccname") || std.mem.eql(u8, nm, "card_name") ||
                std.mem.eql(u8, nm, "name") || std.mem.eql(u8, id_s, "name") ||
                whpContains(id_s, "card_name") || whpContains(nm, "holder"))
            {
                const cv = unsafe { JS_GetPropertyStr(ctx, card, "name") };
                if (!jsIsUndefined(cv)) {
                    whpAutofillSetVal(ctx, global, inp, cv);
                    handled = true;
                }
                JS_FreeValue(ctx, cv);
            } else if (std.mem.eql(u8, ac, "cc-number") || std.mem.eql(u8, nm, "cardnumber") ||
                std.mem.eql(u8, nm, "card_number") || std.mem.eql(u8, nm, "ccnumber") ||
                std.mem.eql(u8, nm, "number") || std.mem.eql(u8, id_s, "number") ||
                std.mem.eql(u8, id_s, "card_number") || std.mem.eql(u8, id_s, "cardnumber"))
            {
                const cv = unsafe { JS_GetPropertyStr(ctx, card, "number") };
                if (!jsIsUndefined(cv)) {
                    whpAutofillSetVal(ctx, global, inp, cv);
                    handled = true;
                }
                JS_FreeValue(ctx, cv);
            } else if (std.mem.eql(u8, ac, "cc-exp-month") || std.mem.eql(u8, nm, "ccmonth") ||
                std.mem.eql(u8, nm, "exp_month") || std.mem.eql(u8, nm, "expmonth") ||
                std.mem.eql(u8, id_s, "expiration_month") || std.mem.eql(u8, id_s, "ccmonth") ||
                (whpContains(nm, "month") && whpContains(nm, "exp")))
            {
                const cv = unsafe { JS_GetPropertyStr(ctx, card, "expiryMonth") };
                if (!jsIsUndefined(cv)) {
                    whpAutofillSetVal(ctx, global, inp, cv);
                    handled = true;
                }
                JS_FreeValue(ctx, cv);
            } else if (std.mem.eql(u8, ac, "cc-exp-year") || std.mem.eql(u8, nm, "ccyear") ||
                std.mem.eql(u8, nm, "exp_year") || std.mem.eql(u8, nm, "expyear") ||
                std.mem.eql(u8, id_s, "expiration_year") || std.mem.eql(u8, id_s, "ccyear") ||
                (whpContains(nm, "year") && whpContains(nm, "exp")))
            {
                const cv = unsafe { JS_GetPropertyStr(ctx, card, "expiryYear") };
                if (!jsIsUndefined(cv)) {
                    whpAutofillSetVal(ctx, global, inp, cv);
                    handled = true;
                }
                JS_FreeValue(ctx, cv);
            } else if (std.mem.eql(u8, ac, "cc-csc") || std.mem.eql(u8, nm, "cvc") ||
                std.mem.eql(u8, nm, "cvv") || std.mem.eql(u8, nm, "csc") ||
                std.mem.eql(u8, id_s, "cvc") || std.mem.eql(u8, id_s, "cvv") || std.mem.eql(u8, id_s, "csc"))
            {
                const cv = unsafe { JS_GetPropertyStr(ctx, card, "cvc") };
                if (!jsIsUndefined(cv)) {
                    whpAutofillSetVal(ctx, global, inp, cv);
                    handled = true;
                }
                JS_FreeValue(ctx, cv);
            } else if (std.mem.eql(u8, ac, "cc-exp")) {
                const em = unsafe { JS_GetPropertyStr(ctx, card, "expiryMonth") };
                const ey = unsafe { JS_GetPropertyStr(ctx, card, "expiryYear") };
                if (!jsIsUndefined(em) || !jsIsUndefined(ey)) {
                    const em_s = if (jsToBool(ctx, em)) whpToStr(ctx, alloc, em) else "";
                    const ey_s = if (jsToBool(ctx, ey)) whpToStr(ctx, alloc, ey) else "";
                    const exp_s = std.fmt.allocPrint(alloc, "{s}/{s}", .{ em_s, ey_s }) catch "";
                    const ev_v = jsNewString(ctx, exp_s);
                    whpAutofillSetVal(ctx, global, inp, ev_v);
                    JS_FreeValue(ctx, ev_v);
                    handled = true;
                }
                JS_FreeValue(ctx, em);
                JS_FreeValue(ctx, ey);
            }
            if (handled) continue;
        }

        if (has_addr) {
            const flen = whpGetArrayLen(ctx, addr_fields);
            let matched = jsUndefined();
            let target_key: []const u8 = "";
            if (std.mem.eql(u8, ac, "name") || std.mem.eql(u8, nm, "name") || std.mem.eql(u8, id_s, "name") || std.mem.eql(u8, nm, "fullname")) {
                target_key = "NAME_FULL";
            } else if (std.mem.eql(u8, ac, "given-name") || std.mem.eql(u8, nm, "firstname") || std.mem.eql(u8, nm, "first_name") || std.mem.eql(u8, id_s, "firstname")) {
                target_key = "NAME_FIRST";
            } else if (std.mem.eql(u8, ac, "family-name") || std.mem.eql(u8, nm, "lastname") || std.mem.eql(u8, nm, "last_name") || std.mem.eql(u8, id_s, "lastname")) {
                target_key = "NAME_LAST";
            } else if (std.mem.eql(u8, ac, "street-address") || std.mem.eql(u8, ac, "address-line1") || std.mem.eql(u8, nm, "street") || std.mem.eql(u8, nm, "address") || std.mem.eql(u8, nm, "address1") || std.mem.eql(u8, id_s, "street") || std.mem.eql(u8, id_s, "address")) {
                target_key = "ADDRESS_HOME_STREET_ADDRESS";
            } else if (std.mem.eql(u8, ac, "address-line2") || std.mem.eql(u8, nm, "address2") || std.mem.eql(u8, id_s, "address2")) {
                target_key = "ADDRESS_HOME_LINE2";
            } else if (std.mem.eql(u8, ac, "address-level2") || std.mem.eql(u8, nm, "city") || std.mem.eql(u8, id_s, "city")) {
                target_key = "ADDRESS_HOME_CITY";
            } else if (std.mem.eql(u8, ac, "address-level1") || std.mem.eql(u8, nm, "state") || std.mem.eql(u8, id_s, "state")) {
                target_key = "ADDRESS_HOME_STATE";
            } else if (std.mem.eql(u8, ac, "postal-code") || std.mem.eql(u8, nm, "zip") || std.mem.eql(u8, nm, "zipcode") || std.mem.eql(u8, nm, "postal") || std.mem.eql(u8, nm, "postal_code") || std.mem.eql(u8, id_s, "zip") || std.mem.eql(u8, id_s, "zipcode") || std.mem.eql(u8, id_s, "postal")) {
                target_key = "ADDRESS_HOME_ZIP";
            } else if (std.mem.eql(u8, ac, "country") || std.mem.eql(u8, ac, "country-name") || std.mem.eql(u8, nm, "country") || std.mem.eql(u8, id_s, "country")) {
                target_key = "ADDRESS_HOME_COUNTRY";
            } else if (std.mem.eql(u8, ac, "email") || std.mem.eql(u8, nm, "email") || std.mem.eql(u8, id_s, "email")) {
                target_key = "EMAIL_ADDRESS";
            } else if (std.mem.eql(u8, ac, "tel") || std.mem.eql(u8, nm, "phone") || std.mem.eql(u8, nm, "tel") || std.mem.eql(u8, id_s, "phone")) {
                target_key = "PHONE_HOME_WHOLE_NUMBER";
            }

            if (target_key.len > 0) {
                let fi: u32 = 0;
                while (fi < flen) : (fi += 1) {
                    const fobj = JS_GetPropertyUint32(ctx, addr_fields, fi);
                    if (whpIsObj(fobj)) {
                        const fn_v = unsafe { JS_GetPropertyStr(ctx, fobj, "name") };
                        const fn_s = whpToStr(ctx, alloc, fn_v);
                        JS_FreeValue(ctx, fn_v);
                        if (std.ascii.eqlIgnoreCase(fn_s, target_key)) {
                            matched = unsafe { JS_GetPropertyStr(ctx, fobj, "value") };
                            JS_FreeValue(ctx, fobj);
                            break;
                        }
                    }
                    JS_FreeValue(ctx, fobj);
                }
                if (jsIsUndefined(matched) && std.mem.eql(u8, target_key, "ADDRESS_HOME_STREET_ADDRESS")) {
                    let fi2: u32 = 0;
                    while (fi2 < flen) : (fi2 += 1) {
                        const fobj = JS_GetPropertyUint32(ctx, addr_fields, fi2);
                        if (whpIsObj(fobj)) {
                            const fn_v = unsafe { JS_GetPropertyStr(ctx, fobj, "name") };
                            const fn_s = whpToStr(ctx, alloc, fn_v);
                            JS_FreeValue(ctx, fn_v);
                            if (std.ascii.eqlIgnoreCase(fn_s, "ADDRESS_HOME_LINE1")) {
                                matched = unsafe { JS_GetPropertyStr(ctx, fobj, "value") };
                                JS_FreeValue(ctx, fobj);
                                break;
                            }
                        }
                        JS_FreeValue(ctx, fobj);
                    }
                }
            }

            if (jsIsUndefined(matched)) {
                let fj: u32 = 0;
                while (fj < flen) : (fj += 1) {
                    const fobj = JS_GetPropertyUint32(ctx, addr_fields, fj);
                    if (whpIsObj(fobj)) {
                        const fn_v = unsafe { JS_GetPropertyStr(ctx, fobj, "name") };
                        const fn_low = whpLowerAscii(alloc, whpToStr(ctx, alloc, fn_v));
                        JS_FreeValue(ctx, fn_v);
                        if (fn_low.len > 0 && (std.mem.eql(u8, ac, fn_low) || std.mem.eql(u8, nm, fn_low) || std.mem.eql(u8, id_s, fn_low))) {
                            matched = unsafe { JS_GetPropertyStr(ctx, fobj, "value") };
                            JS_FreeValue(ctx, fobj);
                            break;
                        }
                    }
                    JS_FreeValue(ctx, fobj);
                }
            }

            if (!jsIsUndefined(matched)) {
                whpAutofillSetVal(ctx, global, inp, matched);
            }
            JS_FreeValue(ctx, matched);
        }
    }

    return jsBool(true);
}

fn installWebRtcAndMisc(ctx: *JSContext, global: JSValue) {
    // 1. MediaStreamTrack
    const mst_ctor = JS_NewCFunction2(ctx, whpMediaStreamTrackCtorFn, "MediaStreamTrack", 1, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const mst_proto = whpInheritEventTarget(ctx, global, mst_ctor);
    webidlDefineMethod(ctx, mst_proto, "stop", whpMstStopFn, 0);
    webidlDefineMethod(ctx, mst_proto, "clone", whpMstCloneFn, 0);
    webidlDefineMethod(ctx, mst_proto, "getSettings", whpReturnEmptyObjFn, 0);
    webidlDefineMethod(ctx, mst_proto, "getCapabilities", whpReturnEmptyObjFn, 0);
    webidlDefineMethod(ctx, mst_proto, "getConstraints", whpReturnEmptyObjFn, 0);
    webidlDefineMethod(ctx, mst_proto, "applyConstraints", whpReturnPromiseUndefFn, 0);
    whpMarkNative(ctx, global, mst_ctor, "MediaStreamTrack");
    JS_FreeValue(ctx, mst_proto);

    // 2. MediaStream
    const ms_ctor = JS_NewCFunction2(ctx, whpMediaStreamCtorFn, "MediaStream", 1, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const ms_proto = whpInheritEventTarget(ctx, global, ms_ctor);
    webidlDefineMethod(ctx, ms_proto, "getTracks", whpMsGetTracksFn, 0);
    webidlDefineMethod(ctx, ms_proto, "getAudioTracks", whpMsGetAudioTracksFn, 0);
    webidlDefineMethod(ctx, ms_proto, "getVideoTracks", whpMsGetVideoTracksFn, 0);
    webidlDefineMethod(ctx, ms_proto, "getTrackById", whpMsGetTrackByIdFn, 1);
    webidlDefineMethod(ctx, ms_proto, "addTrack", whpMsAddTrackFn, 1);
    webidlDefineMethod(ctx, ms_proto, "removeTrack", whpMsRemoveTrackFn, 1);
    webidlDefineMethod(ctx, ms_proto, "clone", whpMsCloneFn, 0);
    whpMarkNative(ctx, global, ms_ctor, "MediaStream");
    JS_FreeValue(ctx, ms_proto);

    // 3. RTCSessionDescription
    const sdp_ctor = JS_NewCFunction2(ctx, whpRtcSdpCtorFn, "RTCSessionDescription", 1, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const sdp_proto = JS_NewObject(ctx);
    JS_SetConstructor(ctx, sdp_ctor, sdp_proto);
    webidlDefineMethod(ctx, sdp_proto, "toJSON", whpRtcSdpToJsonFn, 0);
    whpMarkNative(ctx, global, sdp_ctor, "RTCSessionDescription");
    JS_FreeValue(ctx, sdp_proto);

    // 4. RTCIceCandidate
    const ice_ctor = JS_NewCFunction2(ctx, whpRtcIceCtorFn, "RTCIceCandidate", 1, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const ice_proto = JS_NewObject(ctx);
    JS_SetConstructor(ctx, ice_ctor, ice_proto);
    webidlDefineMethod(ctx, ice_proto, "toJSON", whpRtcIceToJsonFn, 0);
    whpMarkNative(ctx, global, ice_ctor, "RTCIceCandidate");
    JS_FreeValue(ctx, ice_proto);

    // 5. RTCError
    const rtce_proto = JS_NewObject(ctx);
    const de_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    const de_proto = unsafe { JS_GetPropertyStr(ctx, de_ctor, "prototype") };
    if (whpIsObj(de_proto)) * = JS_SetPrototype(ctx, rtce_proto, de_proto);
    JS_FreeValue(ctx, de_proto);
    JS_FreeValue(ctx, de_ctor);
    let rtce_data: [1]JSValue = [ rtce_proto ];
    const rtce_ctor = unsafe { JS_NewCFunctionData2(ctx, whpRtcErrorCtorFn, "RTCError", 2, 0, 1, @ptrCast(&rtce_data[0])) };
    * = unsafe { JS_SetConstructorBit(ctx, rtce_ctor, true) };
    JS_SetConstructor(ctx, rtce_ctor, rtce_proto);
    unsafe { * = JS_SetPropertyStr(ctx, rtce_data[0], "constructor", JS_DupValue(ctx, rtce_ctor)); }
    // Note: whpRtcErrorCtorFn reads func_data[0] as ctor; let's point func_data[0] to ctor? No, in CFunctionData2 func_data is copied!
    // Wait: we passed rtce_proto in rtce_data[0], and whpRtcErrorCtorFn calls JS_GetPropertyStr(ctx, func_data[0], "prototype")!
    // Let's fix that by setting rtce_proto.prototype = rtce_proto or passing a holder! Better: let's set rtce_proto.prototype = rtce_proto? No, cleaner: use JS_GetPrototype or set rtce_proto.prototype. Actually let's check whpRtcErrorCtorFn: if func_data[0] is rtce_proto, JS_SetPrototype(ctx, err_obj, rtce_proto) directly! Let's keep it clean: we can set `prototype` on rtce_proto or better yet: let's check whpRtcErrorCtorFn above.
    // Wait: in whpRtcErrorCtorFn we wrote `const proto = unsafe { JS_GetPropertyStr(ctx, rtc_err_ctor, "prototype") };`!
    // If func_data[0] is `rtce_proto`, `JS_GetPropertyStr(rtce_proto, "prototype")` would be undefined!
    // Let's fix that by using a state holder or setting `state.ctor = rtce_ctor`!
    // Let's use a tiny state object `rtce_holder = JS_NewObject(ctx)`? Wait: if we pass `rtce_proto` and in `whpRtcErrorCtorFn` just `JS_SetPrototype(ctx, err_obj, func_data[0])`?
    // Even simpler! Let's check: `JS_SetPrototype(ctx, err_obj, rtce_proto)` is what `Object.setPrototypeOf(err, RTCError.prototype)` does!
    // We'll update `whpRtcErrorCtorFn` or set `rtce_proto.prototype = rtce_proto`? No, `rtce_proto.prototype` would pollute `RTCError.prototype`. So let's just edit `whpRtcErrorCtorFn` to use `func_data[0]` directly as `proto`, OR use a holder. Actually, we haven't compiled yet, let's fix `whpRtcErrorCtorFn` right after or right now! Let's finish reading this block and then fix that 1 line.
    whpMarkNative(ctx, global, rtce_ctor, "RTCError");
    JS_FreeValue(ctx, rtce_proto);

    // 6. RTCErrorEvent, RTCPeerConnectionIceEvent, RTCDataChannelEvent, RTCTrackEvent
    const ee_ctor = JS_NewCFunction2(ctx, whpRtcErrorEventCtorFn, "RTCErrorEvent", 2, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const ee_proto = whpInheritEvent(ctx, global, ee_ctor);
    whpMarkNative(ctx, global, ee_ctor, "RTCErrorEvent");
    JS_FreeValue(ctx, ee_proto);

    const ie_ctor = JS_NewCFunction2(ctx, whpRtcIceEventCtorFn, "RTCPeerConnectionIceEvent", 2, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const ie_proto = whpInheritEvent(ctx, global, ie_ctor);
    whpMarkNative(ctx, global, ie_ctor, "RTCPeerConnectionIceEvent");
    JS_FreeValue(ctx, ie_proto);

    const dce_ctor = JS_NewCFunction2(ctx, whpRtcDcEventCtorFn, "RTCDataChannelEvent", 2, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const dce_proto = whpInheritEvent(ctx, global, dce_ctor);
    whpMarkNative(ctx, global, dce_ctor, "RTCDataChannelEvent");
    JS_FreeValue(ctx, dce_proto);

    const te_ctor = JS_NewCFunction2(ctx, whpRtcTrackEventCtorFn, "RTCTrackEvent", 2, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const te_proto = whpInheritEvent(ctx, global, te_ctor);
    whpMarkNative(ctx, global, te_ctor, "RTCTrackEvent");
    JS_FreeValue(ctx, te_proto);

    // 7. RTCDataChannel
    const dc_ctor = JS_NewCFunction2(ctx, whpRtcDcCtorFn, "RTCDataChannel", 2, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const dc_proto = whpInheritEventTarget(ctx, global, dc_ctor);
    webidlDefineMethod(ctx, dc_proto, "send", whpRtcDcSendFn, 0);
    webidlDefineMethod(ctx, dc_proto, "close", whpRtcDcCloseFn, 0);
    whpMarkNative(ctx, global, dc_ctor, "RTCDataChannel");
    JS_FreeValue(ctx, dc_proto);

    // 8. RTCPeerConnection
    const pc_ctor = JS_NewCFunction2(ctx, whpRtcPcCtorFn, "RTCPeerConnection", 0, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const pc_proto = whpInheritEventTarget(ctx, global, pc_ctor);
    webidlDefineMethod(ctx, pc_proto, "setRemoteDescription", whpRtcPcSetRemoteDescFn, 1);
    webidlDefineMethod(ctx, pc_proto, "setLocalDescription", whpRtcPcSetLocalDescFn, 1);
    webidlDefineMethod(ctx, pc_proto, "createOffer", whpRtcPcCreateOfferFn, 0);
    webidlDefineMethod(ctx, pc_proto, "createAnswer", whpRtcPcCreateAnswerFn, 0);
    webidlDefineMethod(ctx, pc_proto, "addIceCandidate", whpReturnPromiseUndefFn, 0);
    webidlDefineMethod(ctx, pc_proto, "getStats", whpRtcPcGetStatsFn, 0);
    webidlDefineMethod(ctx, pc_proto, "addTrack", whpRtcPcAddTrackFn, 1);
    webidlDefineMethod(ctx, pc_proto, "getSenders", whpRtcPcGetSendersFn, 0);
    webidlDefineMethod(ctx, pc_proto, "createDataChannel", whpRtcPcCreateDataChannelFn, 2);
    webidlDefineMethod(ctx, pc_proto, "close", whpRtcPcCloseFn, 0);
    whpMarkNative(ctx, global, pc_ctor, "RTCPeerConnection");
    JS_FreeValue(ctx, pc_proto);

    // 9. navigator.mediaDevices & navigator.permissions
    const nav = unsafe { JS_GetPropertyStr(ctx, global, "navigator") };
    if (whpIsObj(nav)) {
        const cur_md = unsafe { JS_GetPropertyStr(ctx, nav, "mediaDevices") };
        const has_md = jsToBool(ctx, cur_md);
        JS_FreeValue(ctx, cur_md);
        if (!has_md) {
            const md = JS_NewObject(ctx);
            webidlDefineMethod(ctx, md, "getUserMedia", whpMediaDevicesGetUserMediaFn, 0);
            webidlDefineMethod(ctx, md, "enumerateDevices", whpMediaDevicesEnumDevicesFn, 0);
            if (unsafe { JS_DefinePropertyValueStr(ctx, nav, "mediaDevices", JS_DupValue(ctx, md), JS_PROP_C_W_E) } < 0) {
                whpClearExc(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, nav, "mediaDevices", JS_DupValue(ctx, md)); }
            }
            JS_FreeValue(ctx, md);
        }

        const cur_perm = unsafe { JS_GetPropertyStr(ctx, nav, "permissions") };
        const has_perm = jsToBool(ctx, cur_perm);
        JS_FreeValue(ctx, cur_perm);
        if (!has_perm) {
            const perm = JS_NewObject(ctx);
            webidlDefineMethod(ctx, perm, "query", whpPermissionsQueryFn, 1);
            if (unsafe { JS_DefinePropertyValueStr(ctx, nav, "permissions", JS_DupValue(ctx, perm), JS_PROP_C_W_E) } < 0) {
                whpClearExc(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, nav, "permissions", JS_DupValue(ctx, perm)); }
            }
            JS_FreeValue(ctx, perm);
        }

        const cur_sw = unsafe { JS_GetPropertyStr(ctx, nav, "serviceWorker") };
        const has_sw = jsToBool(ctx, cur_sw);
        JS_FreeValue(ctx, cur_sw);
        if (!has_sw) {
            const sw_inst = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_service_worker_instance") };
            if (whpIsObj(sw_inst)) {
                if (unsafe { JS_DefinePropertyValueStr(ctx, nav, "serviceWorker", JS_DupValue(ctx, sw_inst), JS_PROP_C_W_E) } < 0) {
                    whpClearExc(ctx);
                    unsafe { * = JS_SetPropertyStr(ctx, nav, "serviceWorker", JS_DupValue(ctx, sw_inst)); }
                }
            }
            JS_FreeValue(ctx, sw_inst);
        }
    }
    JS_FreeValue(ctx, nav);

    // Export WebRTC globals if undefined
    whpSetGlobalIfUndefAll(ctx, global, "RTCPeerConnection", pc_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "webkitRTCPeerConnection", pc_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "RTCDataChannel", dc_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "RTCSessionDescription", sdp_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "RTCIceCandidate", ice_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "RTCError", rtce_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "MediaStream", ms_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "MediaStreamTrack", mst_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "RTCErrorEvent", ee_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "RTCPeerConnectionIceEvent", ie_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "RTCDataChannelEvent", dce_ctor);
    whpSetGlobalIfUndefAll(ctx, global, "RTCTrackEvent", te_ctor);

    JS_FreeValue(ctx, pc_ctor);
    JS_FreeValue(ctx, dc_ctor);
    JS_FreeValue(ctx, sdp_ctor);
    JS_FreeValue(ctx, ice_ctor);
    JS_FreeValue(ctx, rtce_ctor);
    JS_FreeValue(ctx, ms_ctor);
    JS_FreeValue(ctx, mst_ctor);
    JS_FreeValue(ctx, ee_ctor);
    JS_FreeValue(ctx, ie_ctor);
    JS_FreeValue(ctx, dce_ctor);
    JS_FreeValue(ctx, te_ctor);

    // 10. Worklet (illegal constructor, addModule(moduleURL, optional options))
    const wk_ctor = JS_NewCFunction2(ctx, whpWorkletCtorFn, "Worklet", 0, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
    const wk_proto = JS_NewObject(ctx);
    JS_SetConstructor(ctx, wk_ctor, wk_proto);
    webidlDefineToStringTag(ctx, wk_proto, "Worklet");
    webidlDefineMethod(ctx, wk_proto, "addModule", whpWorkletAddModuleFn, 1);
    whpMarkNative(ctx, global, wk_ctor, "Worklet");
    {
        const cur_wk = unsafe { JS_GetPropertyStr(ctx, global, "Worklet") };
        if (jsIsUndefined(cur_wk)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, global, "Worklet", JS_DupValue(ctx, wk_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
        }
        JS_FreeValue(ctx, cur_wk);
        const win_wk = unsafe { JS_GetPropertyStr(ctx, global, "window") };
        if (whpIsObj(win_wk) && !whpSameObj(win_wk, global)) {
            const cur_wwk = unsafe { JS_GetPropertyStr(ctx, win_wk, "Worklet") };
            if (jsIsUndefined(cur_wwk)) {
                unsafe { * = JS_DefinePropertyValueStr(ctx, win_wk, "Worklet", JS_DupValue(ctx, wk_ctor), JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
            }
            JS_FreeValue(ctx, cur_wwk);
        }
        JS_FreeValue(ctx, win_wk);
    }
    JS_FreeValue(ctx, wk_proto);
    JS_FreeValue(ctx, wk_ctor);

    // 10. IdleDetector
    const cur_idle = unsafe { JS_GetPropertyStr(ctx, global, "IdleDetector") };
    const has_idle = !jsIsUndefined(cur_idle);
    JS_FreeValue(ctx, cur_idle);
    if (!has_idle) {
        let g_idle = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
        if (!whpIsObj(g_idle)) {
            JS_FreeValue(ctx, g_idle);
            g_idle = JS_DupValue(ctx, global);
        }
        defer JS_FreeValue(ctx, g_idle);

        const cur_set = unsafe { JS_GetPropertyStr(ctx, g_idle, "__capsurf_idle_detectors") };
        if (!whpIsObj(cur_set)) {
            const set_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Set") };
            let empty: [0]JSValue = [];
            const new_set = unsafe { JS_CallConstructor(ctx, set_ctor, 0, @ptrCast(&empty)) };
            if (!jsIsException(new_set)) {
                unsafe { * = JS_SetPropertyStr(ctx, g_idle, "__capsurf_idle_detectors", new_set); }
            } else {
                whpClearExc(ctx);
            }
            JS_FreeValue(ctx, set_ctor);
        }
        JS_FreeValue(ctx, cur_set);

        const idle_ctor = JS_NewCFunction2(ctx, whpIdleDetectorCtorFn, "IdleDetector", 1, WHP_CFUNC_CONSTRUCTOR_OR_FUNC, 0);
        const idle_proto = JS_NewObject(ctx);
        JS_SetConstructor(ctx, idle_ctor, idle_proto);

        webidlDefineMethod(ctx, idle_ctor, "requestPermission", whpIdleRequestPermFn, 0);
        webidlDefineMethod(ctx, idle_proto, "addEventListener", whpIdleAddListenerFn, 2);
        webidlDefineMethod(ctx, idle_proto, "removeEventListener", whpIdleRemoveListenerFn, 2);
        webidlDefineMethod(ctx, idle_proto, "dispatchEvent", whpIdleDispatchEventFn, 1);

        let idata: [1]JSValue = [ g_idle ];
        const start_fn = unsafe { JS_NewCFunctionData2(ctx, whpIdleStartFn, "start", 1, 0, 1, @ptrCast(&idata[0])) };
        unsafe { * = JS_SetPropertyStr(ctx, idle_proto, "start", start_fn); }

        const notify_fn = unsafe { JS_NewCFunctionData2(ctx, whpIdleNotifyFn, "__capsurf_notify_idle_detectors", 0, 0, 1, @ptrCast(&idata[0])) };
        unsafe { * = JS_SetPropertyStr(ctx, g_idle, "__capsurf_notify_idle_detectors", notify_fn); }

        whpSetGlobalAll(ctx, global, "IdleDetector", idle_ctor);
        JS_FreeValue(ctx, idle_proto);
        JS_FreeValue(ctx, idle_ctor);
    }

    // 11. __capsurf_autofill_trigger
    const cur_af = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_autofill_trigger") };
    const has_af = !jsIsUndefined(cur_af);
    JS_FreeValue(ctx, cur_af);
    if (!has_af) {
        const af_fn = JS_NewCFunction2(ctx, whpAutofillTriggerFn, "__capsurf_autofill_trigger", 1, JS_CFUNC_generic, 0);
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_autofill_trigger", JS_DupValue(ctx, af_fn)); }
        const gt = unsafe { JS_GetPropertyStr(ctx, global, "globalThis") };
        if (whpIsObj(gt) && !whpSameObj(gt, global)) {
            unsafe { * = JS_SetPropertyStr(ctx, gt, "__capsurf_autofill_trigger", JS_DupValue(ctx, af_fn)); }
        }
        JS_FreeValue(ctx, gt);
        JS_FreeValue(ctx, af_fn);
    }
}

// ============================================================================
// Entry point
// ============================================================================

@c fn installWindowHitPointerFn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    installNamedGlobalsAndHandlers(ctx, global);
    installDedicatedWorkers(ctx, global);
    installWebRtcAndMisc(ctx, global);

    return jsUndefined();
}

pub fn registerWindowHitPointer(ctx: *JSContext, global: JSValue) {
    const fn_val = JS_NewCFunction2(ctx, installWindowHitPointerFn, "__capsurf_install_window_hit_pointer", 0, JS_CFUNC_generic, 0);
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_install_window_hit_pointer", fn_val); }
}
