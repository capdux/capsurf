import { ManagedVec } from "cap:col";
// src/js/impl/events_core_impl.cp
// Native CP implementation for Event, CustomEvent, EventTarget, and DOM Event Dispatch Engine

import { getHostMilliTimestamp } from "../../eval/host_clock.cp";
import { isTouchEventObject, retargetTouchEventLists } from "./ui_events_impl.cp";
import {
    JSRuntime,
    JSContext,
    JS_GetRuntime,
    JS_ExecutePendingJob,
    JSGCObjectHeader,
    JSClassDef,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_SetConstructorBit,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_MarkValue,
    JS_Call,
    JS_CallConstructor,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_NewError,
    JS_GetException,
    JS_Throw,
    JS_ToInt32,
    JS_ToFloat64,
    JS_PROP_ENUMERABLE,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    jsNull,
    jsUndefined,
    jsTrue,
    jsFalse,
    jsBool,
    jsInt,
    jsFloat,
    jsException,
    jsToBool,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";

@c {
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_HasProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): i32;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
}

pub let g_event_class_id: u32 = 0;
pub let g_customevent_class_id: u32 = 0;
pub let g_eventtarget_class_id: u32 = 0;

let g_events_core_state_class_id: u32 = 0;
let g_event_state_class_id: u32 = 0;
let g_custom_event_state_class_id: u32 = 0;
let g_listener_map_class_id: u32 = 0;
let g_handler_slots_class_id: u32 = 0;
let g_hydrated_set_class_id: u32 = 0;

const PHASE_NONE: i32 = 0;
const PHASE_CAPTURING: i32 = 1;
const PHASE_AT_TARGET: i32 = 2;
const PHASE_BUBBLING: i32 = 3;

// ---------------------------------------------------------------------------
// Data Structures
// ---------------------------------------------------------------------------

struct EventsCoreState {
    event_state_wm: JSValue,
    custom_event_wm: JSValue,
    node_listeners_wm: JSValue,
    hydrated_handlers_wm: JSValue,
    event_handler_slots_wm: JSValue,
    callback_realm_wm: JSValue,
    canonical_ids_wm: JSValue,
    events_in_flight_ws: JSValue,
    wm_get: JSValue,
    wm_set: JSValue,
    wm_has: JSValue,
    ws_has: JSValue,
    ws_add: JSValue,
    ws_delete: JSValue,
    current_event: JSValue,
    is_trusted_getter: JSValue,
    next_listener_id: u64,
    error_reporting_depth: i32,
    in_report_error: bool,
}

struct EventState {
    event_type: []u8,
    bubbles: bool,
    cancelable: bool,
    composed: bool,
    time_stamp: f64,
    target: JSValue,
    current_target: JSValue,
    related_target: JSValue,
    has_retargeted_related: bool,
    event_phase: i32,
    stop_propagation: bool,
    stop_immediate_propagation: bool,
    canceled: bool,
    is_dispatching: bool,
    dispatched: bool,
    initialized: bool,
    is_trusted: bool,
    in_passive_listener: bool,
    path: JSValue,
    closed_roots_snapshot: JSValue,
}

struct CustomEventState {
    detail: JSValue,
}

struct ListenerEntry {
    callback: JSValue,
    capture: bool,
    once: bool,
    passive: bool,
    removed: bool,
    signal: JSValue,
    on_abort: JSValue,
    incumbent_win: JSValue,
    id: u64,
}

struct ListenerBucket {
    event_type: []u8,
    entries: ManagedVec<ListenerEntry>,
}

struct ListenerMapData {
    buckets: ManagedVec<ListenerBucket>,
}

struct HandlerSlotEntry {
    event_type: []u8,
    fn_val: JSValue,
    wrapper: JSValue,
}

struct HandlerSlotsData {
    slots: ManagedVec<HandlerSlotEntry>,
}

struct HydratedSetData {
    props: ManagedVec<[]u8>,
}

struct ActivationInfo {
    node: JSValue,
    kind: i32, // 0=none, 1=checkbox, 2=radio, 3=button, 4=file, 5=anchor, 6=summary, 7=label, 8=select
    control: JSValue,
}

struct PreClickState {
    active: bool,
    el: JSValue,
    kind: i32,
    pre_checked: bool,
    pre_indeterminate: bool,
    prev_checked_radio: JSValue,
}

// ---------------------------------------------------------------------------
// Basic Utility Helpers
// ---------------------------------------------------------------------------

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return unsafe { JS_NewStringLen(ctx, "", 0) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn freeSlice(alloc: std.mem.Allocator, s: []u8) {
    unsafe { if (s.len > 0) alloc.free(s); }
}

fn dupeLowerSlice(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    if (s.len == 0) return "";
    let out = unsafe { alloc.alloc(u8, s.len) } catch return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        out[i] = if (ch >= 'A' && ch <= 'Z') ch + 32 else ch;
    }
    return out;
}

fn dupeSlice(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    if (s.len == 0) return "";
    const out = unsafe { alloc.alloc(u8, s.len) } catch return null;
    @memcpy(out, s);
    return out;
}

fn jsValToLowerString(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    return dupeLowerSlice(alloc, unsafe { ptr.?[0..len] });
}

fn jsValToString(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    return dupeSlice(alloc, unsafe { ptr.?[0..len] });
}

fn jsSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn isObjectOrFunction(ctx: *JSContext, v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, v);
}

fn isCallableOrObject(ctx: *JSContext, v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, v);
}

fn getPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    return unsafe { JS_GetPropertyStr(ctx, obj, name) };
}

fn hasOwnPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = getPropStr(ctx, global, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const proto = getPropStr(ctx, obj_ctor, "prototype");
    defer JS_FreeValue(ctx, proto);
    const hop = getPropStr(ctx, proto, "hasOwnProperty");
    defer JS_FreeValue(ctx, hop);
    if (!JS_IsFunction(ctx, hop)) return false;
    const name_val = unsafe { JS_NewStringLen(ctx, name, std.mem.len(name)) };
    defer JS_FreeValue(ctx, name_val);
    let args: [1]JSValue = [name_val];
    const res = unsafe { JS_Call(ctx, hop, obj, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return false;
    }
    const b = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return b;
}

fn getArrayLength(ctx: *JSContext, arr: JSValue): u32 {
    if (arr.tag != JS_TAG_OBJECT) return 0;
    const lv = getPropStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) < 0) {
        clearPendingException(ctx);
        return 0;
    }
    return if (n > 0) @as(u32, @intCast(n)) else 0;
}

fn arrayIndexOf(ctx: *JSContext, arr: JSValue, target: JSValue): i32 {
    const len = getArrayLength(ctx, arr);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, arr, i);
        const eq = jsSameObj(item, target);
        JS_FreeValue(ctx, item);
        if (eq) return @as(i32, @intCast(i));
    }
    return -1;
}

fn currentTimestampMs(ctx: *JSContext): f64 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const perf = getPropStr(ctx, global, "performance");
    defer JS_FreeValue(ctx, perf);
    if (perf.tag == JS_TAG_OBJECT) {
        const now_fn = getPropStr(ctx, perf, "now");
        defer JS_FreeValue(ctx, now_fn);
        if (JS_IsFunction(ctx, now_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const res = unsafe { JS_Call(ctx, now_fn, perf, 0, @ptrCast(&dummy[0])) };
            if (!jsIsException(res)) {
                let f: f64 = 0.0;
                const rc = JS_ToFloat64(ctx, &f, res);
                JS_FreeValue(ctx, res);
                if (rc == 0) return f;
            } else {
                clearPendingException(ctx);
            }
        }
    }
    return @as(f64, @floatFromInt(getHostMilliTimestamp()));
}

// ---------------------------------------------------------------------------
// Finalizers & GC Mark Callbacks
// ---------------------------------------------------------------------------

@c fn qjs_events_core_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_events_core_state_class_id)) {
        const s = unsafe { @as(*EventsCoreState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.event_state_wm);
        JS_FreeValueRT(rt, s.custom_event_wm);
        JS_FreeValueRT(rt, s.node_listeners_wm);
        JS_FreeValueRT(rt, s.hydrated_handlers_wm);
        JS_FreeValueRT(rt, s.event_handler_slots_wm);
        JS_FreeValueRT(rt, s.callback_realm_wm);
        JS_FreeValueRT(rt, s.canonical_ids_wm);
        JS_FreeValueRT(rt, s.events_in_flight_ws);
        JS_FreeValueRT(rt, s.wm_get);
        JS_FreeValueRT(rt, s.wm_set);
        JS_FreeValueRT(rt, s.wm_has);
        JS_FreeValueRT(rt, s.ws_has);
        JS_FreeValueRT(rt, s.ws_add);
        JS_FreeValueRT(rt, s.ws_delete);
        JS_FreeValueRT(rt, s.current_event);
        JS_FreeValueRT(rt, s.is_trusted_getter);
        // QuickJS GC finalizer releases opaque Event/Listener state.
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

@c fn qjs_events_core_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_events_core_state_class_id)) {
        const s = unsafe { @as(*EventsCoreState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.event_state_wm, mark_func);
        JS_MarkValue(rt, s.custom_event_wm, mark_func);
        JS_MarkValue(rt, s.node_listeners_wm, mark_func);
        JS_MarkValue(rt, s.hydrated_handlers_wm, mark_func);
        JS_MarkValue(rt, s.event_handler_slots_wm, mark_func);
        JS_MarkValue(rt, s.callback_realm_wm, mark_func);
        JS_MarkValue(rt, s.canonical_ids_wm, mark_func);
        JS_MarkValue(rt, s.events_in_flight_ws, mark_func);
        JS_MarkValue(rt, s.wm_get, mark_func);
        JS_MarkValue(rt, s.wm_set, mark_func);
        JS_MarkValue(rt, s.wm_has, mark_func);
        JS_MarkValue(rt, s.ws_has, mark_func);
        JS_MarkValue(rt, s.ws_add, mark_func);
        JS_MarkValue(rt, s.ws_delete, mark_func);
        JS_MarkValue(rt, s.current_event, mark_func);
        JS_MarkValue(rt, s.is_trusted_getter, mark_func);
    }
}

fn freeEventStateFields(rt: *JSRuntime, s: *EventState) {
    const alloc = std.heap.c_allocator;
    freeSlice(alloc, s.event_type);
    JS_FreeValueRT(rt, s.target);
    JS_FreeValueRT(rt, s.current_target);
    JS_FreeValueRT(rt, s.related_target);
    JS_FreeValueRT(rt, s.path);
    JS_FreeValueRT(rt, s.closed_roots_snapshot);
    // QuickJS GC finalizer releases opaque Event/Listener state.
    unsafe { alloc.destroy(s); }
}

fn markEventStateFields(rt: *JSRuntime, s: *EventState, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    JS_MarkValue(rt, s.target, mark_func);
    JS_MarkValue(rt, s.current_target, mark_func);
    JS_MarkValue(rt, s.related_target, mark_func);
    JS_MarkValue(rt, s.path, mark_func);
    JS_MarkValue(rt, s.closed_roots_snapshot, mark_func);
}

@c fn qjs_event_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_event_class_id)) {
        freeEventStateFields(rt, unsafe { @as(*EventState, @ptrCast(ptr)) });
    }
}

@c fn qjs_event_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_event_class_id)) {
        markEventStateFields(rt, unsafe { @as(*EventState, @ptrCast(ptr)) }, mark_func);
    }
}

@c fn qjs_event_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_event_state_class_id)) {
        freeEventStateFields(rt, unsafe { @as(*EventState, @ptrCast(ptr)) });
    }
}

@c fn qjs_event_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_event_state_class_id)) {
        markEventStateFields(rt, unsafe { @as(*EventState, @ptrCast(ptr)) }, mark_func);
    }
}

@c fn qjs_customevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_customevent_class_id)) {
        const s = unsafe { @as(*CustomEventState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.detail);
        // QuickJS GC finalizer releases opaque Event/Listener state.
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

@c fn qjs_customevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_customevent_class_id)) {
        const s = unsafe { @as(*CustomEventState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.detail, mark_func);
    }
}

@c fn qjs_custom_event_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_custom_event_state_class_id)) {
        const s = unsafe { @as(*CustomEventState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.detail);
        // QuickJS GC finalizer releases opaque Event/Listener state.
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

@c fn qjs_custom_event_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_custom_event_state_class_id)) {
        const s = unsafe { @as(*CustomEventState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.detail, mark_func);
    }
}

@c fn qjs_listener_map_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_listener_map_class_id)) {
        const m = unsafe { @as(*ListenerMapData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let bi: usize = 0;
        while (bi < m.buckets.items.len) : (bi += 1) {
            const b = &m.buckets.items[bi];
            let ei: usize = 0;
            while (ei < b.entries.items.len) : (ei += 1) {
                const entry = b.entries.items[ei];
                JS_FreeValueRT(rt, entry.callback);
                JS_FreeValueRT(rt, entry.signal);
                JS_FreeValueRT(rt, entry.on_abort);
                JS_FreeValueRT(rt, entry.incumbent_win);
            }
            b.entries.deinit();
            freeSlice(alloc, b.event_type);
        }
        m.buckets.deinit();
        // QuickJS GC finalizer releases opaque Event/Listener state.
        unsafe { alloc.destroy(m); }
    }
}

@c fn qjs_listener_map_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_listener_map_class_id)) {
        const m = unsafe { @as(*ListenerMapData, @ptrCast(ptr)) };
        let bi: usize = 0;
        while (bi < m.buckets.items.len) : (bi += 1) {
            const b = m.buckets.items[bi];
            let ei: usize = 0;
            while (ei < b.entries.items.len) : (ei += 1) {
                const entry = b.entries.items[ei];
                JS_MarkValue(rt, entry.callback, mark_func);
                JS_MarkValue(rt, entry.signal, mark_func);
                JS_MarkValue(rt, entry.on_abort, mark_func);
                JS_MarkValue(rt, entry.incumbent_win, mark_func);
            }
        }
    }
}

@c fn qjs_handler_slots_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_handler_slots_class_id)) {
        const d = unsafe { @as(*HandlerSlotsData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < d.slots.items.len) : (i += 1) {
            const slot = d.slots.items[i];
            freeSlice(alloc, slot.event_type);
            JS_FreeValueRT(rt, slot.fn_val);
            JS_FreeValueRT(rt, slot.wrapper);
        }
        d.slots.deinit();
        // QuickJS GC finalizer releases opaque Event/Listener state.
        unsafe { alloc.destroy(d); }
    }
}

@c fn qjs_handler_slots_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_handler_slots_class_id)) {
        const d = unsafe { @as(*HandlerSlotsData, @ptrCast(ptr)) };
        let i: usize = 0;
        while (i < d.slots.items.len) : (i += 1) {
            const slot = d.slots.items[i];
            JS_MarkValue(rt, slot.fn_val, mark_func);
            JS_MarkValue(rt, slot.wrapper, mark_func);
        }
    }
}

@c fn qjs_hydrated_set_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_hydrated_set_class_id)) {
        const d = unsafe { @as(*HydratedSetData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        let i: usize = 0;
        while (i < d.props.items.len) : (i += 1) {
            freeSlice(alloc, d.props.items[i]);
        }
        d.props.deinit();
        // QuickJS GC finalizer releases opaque Event/Listener state.
        unsafe { alloc.destroy(d); }
    }
}

// ---------------------------------------------------------------------------
// Core State & WeakMap/WeakSet Accessors
// ---------------------------------------------------------------------------

fn getCoreState(ctx: *JSContext): (*EventsCoreState)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const holder = getPropStr(ctx, global, "__capsurf_events_core_state");
    defer JS_FreeValue(ctx, holder);
    if (holder.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(holder, g_events_core_state_class_id)) {
        return unsafe { @as(*EventsCoreState, @ptrCast(ptr)) };
    }
    return null;
}

fn wmGet(ctx: *JSContext, core: *EventsCoreState, wm: JSValue, key: JSValue): JSValue {
    if (wm.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, core.wm_get)) return jsUndefined();
    let args: [1]JSValue = [key];
    const res = unsafe { JS_Call(ctx, core.wm_get, wm, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return res;
}

fn wmSet(ctx: *JSContext, core: *EventsCoreState, wm: JSValue, key: JSValue, val: JSValue) {
    if (wm.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, core.wm_set)) return;
    let args: [2]JSValue = [key, val];
    const res = unsafe { JS_Call(ctx, core.wm_set, wm, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn wmHas(ctx: *JSContext, core: *EventsCoreState, wm: JSValue, key: JSValue): bool {
    if (wm.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, core.wm_has)) return false;
    let args: [1]JSValue = [key];
    const res = unsafe { JS_Call(ctx, core.wm_has, wm, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return false;
    }
    const b = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return b;
}

fn wsHas(ctx: *JSContext, core: *EventsCoreState, ws: JSValue, key: JSValue): bool {
    if (ws.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, core.ws_has)) return false;
    let args: [1]JSValue = [key];
    const res = unsafe { JS_Call(ctx, core.ws_has, ws, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return false;
    }
    const b = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return b;
}

fn wsAdd(ctx: *JSContext, core: *EventsCoreState, ws: JSValue, key: JSValue) {
    if (ws.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, core.ws_add)) return;
    let args: [1]JSValue = [key];
    const res = unsafe { JS_Call(ctx, core.ws_add, ws, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn wsDelete(ctx: *JSContext, core: *EventsCoreState, ws: JSValue, key: JSValue) {
    if (ws.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, core.ws_delete)) return;
    let args: [1]JSValue = [key];
    const res = unsafe { JS_Call(ctx, core.ws_delete, ws, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn getEventState(ctx: *JSContext, val: JSValue): (*EventState)? {
    if (val.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(val, g_event_class_id)) {
        return unsafe { @as(*EventState, @ptrCast(ptr)) };
    }
    if (core := getCoreState(ctx)) {
        const holder = wmGet(ctx, core, core.event_state_wm, val);
        defer JS_FreeValue(ctx, holder);
        if (holder.tag == JS_TAG_OBJECT) {
            if (ptr := JS_GetOpaque(holder, g_event_state_class_id)) {
                return unsafe { @as(*EventState, @ptrCast(ptr)) };
            }
        }
    }
    return null;
}

fn getCustomEventState(ctx: *JSContext, val: JSValue): (*CustomEventState)? {
    if (val.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(val, g_customevent_class_id)) {
        return unsafe { @as(*CustomEventState, @ptrCast(ptr)) };
    }
    if (core := getCoreState(ctx)) {
        const holder = wmGet(ctx, core, core.custom_event_wm, val);
        defer JS_FreeValue(ctx, holder);
        if (holder.tag == JS_TAG_OBJECT) {
            if (ptr := JS_GetOpaque(holder, g_custom_event_state_class_id)) {
                return unsafe { @as(*CustomEventState, @ptrCast(ptr)) };
            }
        }
    }
    return null;
}

// ---------------------------------------------------------------------------
// Event Implementation
// ---------------------------------------------------------------------------

@c fn qjs_event_get_is_trusted(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) {
        return jsBool(s.is_trusted);
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_get_is_trusted_internal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) {
        return jsBool(s.is_trusted);
    }
    return jsFalse();
}

fn defineIsTrustedOwnProp(ctx: *JSContext, obj: JSValue) {
    const atom = JS_NewAtom(ctx, "isTrusted");
    defer JS_FreeAtom(ctx, atom);
    let getter = jsUndefined();
    if (core := getCoreState(ctx)) {
        if (JS_IsFunction(ctx, core.is_trusted_getter)) {
            getter = JS_DupValue(ctx, core.is_trusted_getter);
        }
    }
    if (!JS_IsFunction(ctx, getter)) {
        JS_FreeValue(ctx, getter);
        getter = unsafe { JS_NewCFunction2(ctx, qjs_event_get_is_trusted, "get isTrusted", 0, JS_CFUNC_generic, 0) };
    }
    * = JS_DefinePropertyGetSet(ctx, obj, atom, getter, jsUndefined(), JS_PROP_ENUMERABLE);
}

fn initEventStateForObj(
    ctx: *JSContext,
    target_obj: JSValue,
    type_str: []u8,
    bubbles: bool,
    cancelable: bool,
    composed: bool,
    direct_opaque: bool,
): bool {
    const alloc = std.heap.c_allocator;
    let s = unsafe { alloc.create(EventState) } catch return false;
    s.* = EventState{
        event_type: type_str,
        bubbles: bubbles,
        cancelable: cancelable,
        composed: composed,
        time_stamp: currentTimestampMs(ctx),
        target: jsNull(),
        current_target: jsNull(),
        related_target: jsNull(),
        has_retargeted_related: false,
        event_phase: PHASE_NONE,
        stop_propagation: false,
        stop_immediate_propagation: false,
        canceled: false,
        is_dispatching: false,
        dispatched: false,
        initialized: true,
        is_trusted: false,
        in_passive_listener: false,
        path: jsNull(),
        closed_roots_snapshot: jsNull(),
    };

    if (direct_opaque) {
        * = unsafe { JS_SetOpaque(target_obj, @ptrCast(s)) };
    } else {
        if (core := getCoreState(ctx)) {
            const holder = JS_NewObjectClass(ctx, g_event_state_class_id);
            if (jsIsException(holder) || jsIsUndefined(holder)) {
                freeEventStateFields(JS_GetRuntime(ctx), s);
                return false;
            }
            * = unsafe { JS_SetOpaque(holder, @ptrCast(s)) };
            wmSet(ctx, core, core.event_state_wm, target_obj, holder);
            JS_FreeValue(ctx, holder);
        } else {
            freeEventStateFields(JS_GetRuntime(ctx), s);
            return false;
        }
    }
    defineIsTrustedOwnProp(ctx, target_obj);
    return true;
}

@c fn qjs_event_ctor(ctx: *JSContext, this_or_nt: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Event': 1 argument required, but only 0 present.");
    }
    const alloc = std.heap.c_allocator;
    const type_arg = unsafe { argv[0] };
    const type_opt = jsValToString(ctx, type_arg, alloc);
    if (type_opt == null) return jsException();
    const type_str = type_opt.?;

    let bubbles = false;
    let cancelable = false;
    let composed = false;
    if (argc >= 2) {
        const opts = unsafe { argv[1] };
        if (opts.tag == JS_TAG_OBJECT) {
            const b_val = getPropStr(ctx, opts, "bubbles");
            if (jsIsException(b_val)) { freeSlice(alloc, type_str); return jsException(); }
            bubbles = jsToBool(ctx, b_val);
            JS_FreeValue(ctx, b_val);

            const c_val = getPropStr(ctx, opts, "cancelable");
            if (jsIsException(c_val)) { freeSlice(alloc, type_str); return jsException(); }
            cancelable = jsToBool(ctx, c_val);
            JS_FreeValue(ctx, c_val);

            const comp_val = getPropStr(ctx, opts, "composed");
            if (jsIsException(comp_val)) { freeSlice(alloc, type_str); return jsException(); }
            composed = jsToBool(ctx, comp_val);
            JS_FreeValue(ctx, comp_val);
        }
    }

    if (JS_IsFunction(ctx, this_or_nt)) {
        const obj = JS_NewObjectClass(ctx, g_event_class_id);
        if (jsIsException(obj)) {
            freeSlice(alloc, type_str);
            return jsException();
        }
        const nt_proto = getPropStr(ctx, this_or_nt, "prototype");
        if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
            * = JS_SetPrototype(ctx, obj, nt_proto);
        }
        JS_FreeValue(ctx, nt_proto);
        if (!initEventStateForObj(ctx, obj, type_str, bubbles, cancelable, composed, true)) {
            freeSlice(alloc, type_str);
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        return obj;
    }

    if (this_or_nt.tag == JS_TAG_OBJECT) {
        if (!initEventStateForObj(ctx, this_or_nt, type_str, bubbles, cancelable, composed, false)) {
            freeSlice(alloc, type_str);
            return jsException();
        }
        return jsUndefined();
    }

    freeSlice(alloc, type_str);
    return webidlThrowTypeError(ctx, "Failed to construct 'Event': Please use the 'new' operator.");
}

@c fn qjs_event_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return newJsStr(ctx, s.event_type);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_get_bubbles(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.bubbles);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_get_cancelable(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.cancelable);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_get_composed(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.composed);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_get_timestamp(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsFloat(s.time_stamp);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_get_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return JS_DupValue(ctx, s.target);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_set_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (s := getEventState(ctx, this_val)) {
        JS_FreeValue(ctx, s.target);
        s.target = JS_DupValue(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_event_get_current_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return JS_DupValue(ctx, s.current_target);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_set_current_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (s := getEventState(ctx, this_val)) {
        JS_FreeValue(ctx, s.current_target);
        s.current_target = JS_DupValue(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_event_get_event_phase(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsInt(s.event_phase);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_set_event_phase(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsInt(0);
    if (s := getEventState(ctx, this_val)) {
        let n: i32 = 0;
        if (JS_ToInt32(ctx, &n, val) < 0) clearPendingException(ctx) else s.event_phase = n;
    }
    return jsUndefined();
}

@c fn qjs_event_get_default_prevented(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.canceled);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_get_return_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(!s.canceled);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_set_return_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (getEventState(ctx, this_val) == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsTrue();
    if (jsSameObj(val, jsFalse())) {
        const pd = getPropStr(ctx, this_val, "preventDefault");
        defer JS_FreeValue(ctx, pd);
        if (JS_IsFunction(ctx, pd)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const res = unsafe { JS_Call(ctx, pd, this_val, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
        }
    }
    return jsUndefined();
}

@c fn qjs_event_get_cancel_bubble(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.stop_propagation);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_set_cancel_bubble(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsFalse();
    if (s := getEventState(ctx, this_val)) {
        if (jsToBool(ctx, val)) s.stop_propagation = true;
        return jsUndefined();
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_get_stopped(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.stop_propagation);
    return jsFalse();
}

@c fn qjs_event_set_stopped(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsFalse();
    if (s := getEventState(ctx, this_val)) s.stop_propagation = jsToBool(ctx, val);
    return jsUndefined();
}

@c fn qjs_event_get_imm_stopped(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.stop_immediate_propagation);
    return jsFalse();
}

@c fn qjs_event_set_imm_stopped(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsFalse();
    if (s := getEventState(ctx, this_val)) s.stop_immediate_propagation = jsToBool(ctx, val);
    return jsUndefined();
}

@c fn qjs_event_get_canceled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.canceled);
    return jsFalse();
}

@c fn qjs_event_set_canceled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsFalse();
    if (s := getEventState(ctx, this_val)) s.canceled = jsToBool(ctx, val);
    return jsUndefined();
}

@c fn qjs_event_get_is_dispatching(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.is_dispatching);
    return jsFalse();
}

@c fn qjs_event_set_is_dispatching(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsFalse();
    if (s := getEventState(ctx, this_val)) {
        const b = jsToBool(ctx, val);
        s.is_dispatching = b;
        if (b) s.dispatched = true;
    }
    return jsUndefined();
}

@c fn qjs_event_set_is_trusted(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsFalse();
    if (s := getEventState(ctx, this_val)) s.is_trusted = jsToBool(ctx, val);
    return jsUndefined();
}

@c fn qjs_event_get_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return JS_DupValue(ctx, s.path);
    return jsNull();
}

@c fn qjs_event_set_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsNull();
    if (s := getEventState(ctx, this_val)) {
        JS_FreeValue(ctx, s.path);
        s.path = JS_DupValue(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_event_get_dispatched(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.dispatched);
    return jsFalse();
}

@c fn qjs_event_set_dispatched(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsFalse();
    if (s := getEventState(ctx, this_val)) s.dispatched = jsToBool(ctx, val);
    return jsUndefined();
}

@c fn qjs_event_get_initialized(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) return jsBool(s.initialized);
    return jsFalse();
}

@c fn qjs_event_set_initialized(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc >= 1) unsafe { argv[0] } else jsFalse();
    if (s := getEventState(ctx, this_val)) s.initialized = jsToBool(ctx, val);
    return jsUndefined();
}

@c fn qjs_event_stop_propagation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) {
        s.stop_propagation = true;
        return jsUndefined();
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_stop_immediate_propagation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) {
        s.stop_propagation = true;
        s.stop_immediate_propagation = true;
        return jsUndefined();
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_prevent_default(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) {
        if (s.cancelable && !s.in_passive_listener) s.canceled = true;
        return jsUndefined();
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_event_init_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (s := getEventState(ctx, this_val)) {
        if (argc < 1) return webidlThrowTypeError(ctx, "Event.initEvent: type argument is required");
        if (s.is_dispatching) return jsUndefined();
        const alloc = std.heap.c_allocator;
        const type_opt = jsValToString(ctx, unsafe { argv[0] }, alloc);
        if (type_opt == null) return jsException();
        freeSlice(alloc, s.event_type);
        s.event_type = type_opt.?;
        s.bubbles = if (argc >= 2) jsToBool(ctx, unsafe { argv[1] }) else false;
        s.cancelable = if (argc >= 3) jsToBool(ctx, unsafe { argv[2] }) else false;
        s.canceled = false;
        s.stop_propagation = false;
        s.stop_immediate_propagation = false;
        s.is_trusted = false;
        s.has_retargeted_related = false;
        JS_FreeValue(ctx, s.target);
        s.target = jsNull();
        s.initialized = true;
        return jsUndefined();
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

// ---------------------------------------------------------------------------
// CustomEvent Implementation
// ---------------------------------------------------------------------------

fn initCustomEventStateForObj(ctx: *JSContext, obj: JSValue, detail_val: JSValue, direct_opaque: bool): bool {
    const alloc = std.heap.c_allocator;
    let s = unsafe { alloc.create(CustomEventState) } catch return false;
    s.* = CustomEventState{ detail: JS_DupValue(ctx, detail_val) };
    if (direct_opaque) {
        * = unsafe { JS_SetOpaque(obj, @ptrCast(s)) };
    } else {
        if (core := getCoreState(ctx)) {
            const holder = JS_NewObjectClass(ctx, g_custom_event_state_class_id);
            if (jsIsException(holder) || jsIsUndefined(holder)) {
                JS_FreeValue(ctx, s.detail);
                // QuickJS GC finalizer releases opaque Event/Listener state.
                unsafe { alloc.destroy(s); }
                return false;
            }
            * = unsafe { JS_SetOpaque(holder, @ptrCast(s)) };
            wmSet(ctx, core, core.custom_event_wm, obj, holder);
            JS_FreeValue(ctx, holder);
        } else {
            JS_FreeValue(ctx, s.detail);
            // QuickJS GC finalizer releases opaque Event/Listener state.
            unsafe { alloc.destroy(s); }
            return false;
        }
    }
    return true;
}

@c fn qjs_customevent_ctor(ctx: *JSContext, this_or_nt: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let target_obj = jsUndefined();
    let is_new = false;
    if (JS_IsFunction(ctx, this_or_nt)) {
        is_new = true;
        target_obj = JS_NewObjectClass(ctx, g_customevent_class_id);
        if (jsIsException(target_obj)) return jsException();
        const nt_proto = getPropStr(ctx, this_or_nt, "prototype");
        if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
            * = JS_SetPrototype(ctx, target_obj, nt_proto);
        }
        JS_FreeValue(ctx, nt_proto);
    } else if (this_or_nt.tag == JS_TAG_OBJECT) {
        target_obj = JS_DupValue(ctx, this_or_nt);
    } else {
        return webidlThrowTypeError(ctx, "Failed to construct 'CustomEvent': Please use the 'new' operator.");
    }

    // Call base Event(type, options) on target_obj
    const base_res = qjs_event_ctor(ctx, target_obj, argc, argv);
    if (jsIsException(base_res)) {
        JS_FreeValue(ctx, target_obj);
        return jsException();
    }
    JS_FreeValue(ctx, base_res);

    let detail_val = jsNull();
    if (argc >= 2) {
        const opts = unsafe { argv[1] };
        if (opts.tag == JS_TAG_OBJECT) {
            const dv = getPropStr(ctx, opts, "detail");
            if (jsIsException(dv)) {
                JS_FreeValue(ctx, target_obj);
                return jsException();
            }
            if (!jsIsUndefined(dv)) detail_val = dv else JS_FreeValue(ctx, dv);
        }
    }
    const ok = initCustomEventStateForObj(ctx, target_obj, detail_val, is_new);
    if (!jsIsNull(detail_val)) JS_FreeValue(ctx, detail_val);
    if (!ok) {
        JS_FreeValue(ctx, target_obj);
        return jsException();
    }
    if (is_new) return target_obj;
    JS_FreeValue(ctx, target_obj);
    return jsUndefined();
}

@c fn qjs_customevent_get_detail(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getCustomEventState(ctx, this_val)) return JS_DupValue(ctx, s.detail);
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_customevent_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const es_opt = getEventState(ctx, this_val);
    if (es_opt == null || getCustomEventState(ctx, this_val) == null) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) return webidlThrowTypeError(ctx, "CustomEvent.initCustomEvent: type argument is required");
    if (es_opt.?.dispatched) return jsUndefined();

    const n_init = if (argc > 3) 3 else argc;
    const init_res = qjs_event_init_event(ctx, this_val, n_init, argv);
    if (jsIsException(init_res)) return jsException();
    JS_FreeValue(ctx, init_res);

    if (s := getCustomEventState(ctx, this_val)) {
        JS_FreeValue(ctx, s.detail);
        if (argc >= 4 && !jsIsUndefined(unsafe { argv[3] })) {
            s.detail = JS_DupValue(ctx, unsafe { argv[3] });
        } else {
            s.detail = jsNull();
        }
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Shadow DOM, Retargeting, and ComposedPath
// ---------------------------------------------------------------------------

fn getNodeRoot(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag != JS_TAG_OBJECT) return jsNull();
    const grn = getPropStr(ctx, node, "getRootNode");
    if (JS_IsFunction(ctx, grn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_Call(ctx, grn, node, 0, @ptrCast(&dummy[0])) };
        JS_FreeValue(ctx, grn);
        if (!jsIsException(res)) return res;
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, grn);
    }
    let cur = JS_DupValue(ctx, node);
    let steps: i32 = 0;
    while (cur.tag == JS_TAG_OBJECT && steps < 4096) : (steps += 1) {
        const pn = getPropStr(ctx, cur, "parentNode");
        if (jsIsException(pn)) {
            clearPendingException(ctx);
            break;
        }
        if (pn.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, pn);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = pn;
    }
    return cur;
}

fn isShadowRootNode(ctx: *JSContext, node: JSValue): bool {
    if (node.tag != JS_TAG_OBJECT) return false;
    const nt = getPropStr(ctx, node, "nodeType");
    defer JS_FreeValue(ctx, nt);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, nt) < 0) {
        clearPendingException(ctx);
        return false;
    }
    if (n != 11) return false;
    const host = getPropStr(ctx, node, "host");
    defer JS_FreeValue(ctx, host);
    return jsToBool(ctx, host);
}

fn isShadowIncludingInclusiveAncestor(ctx: *JSContext, ancestor: JSValue, node: JSValue): bool {
    if (ancestor.tag != JS_TAG_OBJECT || node.tag != JS_TAG_OBJECT) return false;
    if (jsSameObj(ancestor, node)) return true;
    let cur = JS_DupValue(ctx, node);
    let steps: i32 = 0;
    while (cur.tag == JS_TAG_OBJECT && steps < 4096) : (steps += 1) {
        if (jsSameObj(cur, ancestor)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const pn = getPropStr(ctx, cur, "parentNode");
        if (!jsIsException(pn) && pn.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, cur);
            cur = pn;
            continue;
        }
        if (jsIsException(pn)) clearPendingException(ctx) else JS_FreeValue(ctx, pn);

        const host = getPropStr(ctx, cur, "host");
        if (!jsIsException(host) && host.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, cur);
            cur = host;
            continue;
        }
        if (jsIsException(host)) clearPendingException(ctx) else JS_FreeValue(ctx, host);
        break;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn retargetEventTarget(ctx: *JSContext, target: JSValue, current_target: JSValue): JSValue {
    let a = JS_DupValue(ctx, target);
    let steps: i32 = 0;
    while (a.tag == JS_TAG_OBJECT && steps < 256) : (steps += 1) {
        const root = getNodeRoot(ctx, a);
        if (isShadowRootNode(ctx, root) && !isShadowIncludingInclusiveAncestor(ctx, root, current_target)) {
            const host = getPropStr(ctx, root, "host");
            JS_FreeValue(ctx, root);
            JS_FreeValue(ctx, a);
            a = host;
        } else {
            JS_FreeValue(ctx, root);
            break;
        }
    }
    return a;
}

fn getClosedShadowRootsForNode(ctx: *JSContext, node: JSValue): JSValue {
    const arr = JS_NewArray(ctx);
    let idx: u32 = 0;
    let cur = JS_DupValue(ctx, node);
    let steps: i32 = 0;
    while (cur.tag == JS_TAG_OBJECT && steps < 256) : (steps += 1) {
        const r = getNodeRoot(ctx, cur);
        if (isShadowRootNode(ctx, r)) {
            const mode_val = getPropStr(ctx, r, "mode");
            let len: usize = 0;
            const mptr = JS_ToCStringLen2(ctx, &len, mode_val, 0);
            if (mptr != null) {
                if (std.mem.eql(u8, unsafe { mptr.?[0..len] }, "closed")) {
                    * = JS_SetPropertyUint32(ctx, arr, idx, JS_DupValue(ctx, r));
                    idx += 1;
                }
                JS_FreeCString(ctx, mptr);
            } else {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, mode_val);
            const host = getPropStr(ctx, r, "host");
            JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, cur);
            cur = host;
        } else {
            JS_FreeValue(ctx, r);
            break;
        }
    }
    JS_FreeValue(ctx, cur);
    return arr;
}

fn arrayContainsObj(ctx: *JSContext, arr: JSValue, obj: JSValue): bool {
    return arrayIndexOf(ctx, arr, obj) >= 0;
}

fn filterComposedPathNative(ctx: *JSContext, full_path: JSValue, current_target: JSValue, closed_roots_snapshot: JSValue): JSValue {
    const result = JS_NewArray(ctx);
    if (!JS_IsArray(full_path)) return result;
    const len = getArrayLength(ctx, full_path);
    if (len == 0 || !jsToBool(ctx, current_target)) return result;

    const ct_idx = arrayIndexOf(ctx, full_path, current_target);
    let ct_closed = jsNull();
    if (ct_idx >= 0 && JS_IsArray(closed_roots_snapshot)) {
        ct_closed = JS_GetPropertyUint32(ctx, closed_roots_snapshot, @as(u32, @intCast(ct_idx)));
    }
    defer JS_FreeValue(ctx, ct_closed);

    let out_idx: u32 = 0;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const node = JS_GetPropertyUint32(ctx, full_path, i);
        let hidden = false;

        let node_closed = jsNull();
        if (JS_IsArray(closed_roots_snapshot)) {
            node_closed = JS_GetPropertyUint32(ctx, closed_roots_snapshot, i);
        }
        if (JS_IsArray(node_closed)) {
            const nc_len = getArrayLength(ctx, node_closed);
            let ri: u32 = 0;
            while (ri < nc_len) : (ri += 1) {
                const r = JS_GetPropertyUint32(ctx, node_closed, ri);
                const allowed = if (JS_IsArray(ct_closed))
                    arrayContainsObj(ctx, ct_closed, r)
                else
                    isShadowIncludingInclusiveAncestor(ctx, r, current_target);
                JS_FreeValue(ctx, r);
                if (!allowed) {
                    hidden = true;
                    break;
                }
            }
        } else {
            let cur = JS_DupValue(ctx, node);
            let steps: i32 = 0;
            while (cur.tag == JS_TAG_OBJECT && steps < 256) : (steps += 1) {
                const r = getNodeRoot(ctx, cur);
                if (isShadowRootNode(ctx, r)) {
                    const mode_val = getPropStr(ctx, r, "mode");
                    let mlen: usize = 0;
                    const mptr = JS_ToCStringLen2(ctx, &mlen, mode_val, 0);
                    let is_closed = false;
                    if (mptr != null) {
                        is_closed = std.mem.eql(u8, unsafe { mptr.?[0..mlen] }, "closed");
                        JS_FreeCString(ctx, mptr);
                    } else {
                        clearPendingException(ctx);
                    }
                    JS_FreeValue(ctx, mode_val);
                    if (is_closed && !isShadowIncludingInclusiveAncestor(ctx, r, current_target)) {
                        JS_FreeValue(ctx, r);
                        hidden = true;
                        break;
                    }
                    const host = getPropStr(ctx, r, "host");
                    JS_FreeValue(ctx, r);
                    JS_FreeValue(ctx, cur);
                    cur = host;
                } else {
                    JS_FreeValue(ctx, r);
                    break;
                }
            }
            JS_FreeValue(ctx, cur);
        }
        JS_FreeValue(ctx, node_closed);

        if (!hidden) {
            * = JS_SetPropertyUint32(ctx, result, out_idx, node);
            out_idx += 1;
        } else {
            JS_FreeValue(ctx, node);
        }
    }
    return result;
}

@c fn qjs_event_composed_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (s := getEventState(ctx, this_val)) {
        if (JS_IsArray(s.path) && getArrayLength(ctx, s.path) > 0) {
            return filterComposedPathNative(ctx, s.path, s.current_target, s.closed_roots_snapshot);
        }
        return JS_NewArray(ctx);
    }
    return webidlThrowTypeError(ctx, "Illegal invocation");
}

@c fn qjs_capsurf_filter_composed_path(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return JS_NewArray(ctx);
    const full_path = unsafe { argv[0] };
    const current_target = unsafe { argv[1] };
    const snapshot = if (argc >= 3) unsafe { argv[2] } else jsNull();
    return filterComposedPathNative(ctx, full_path, current_target, snapshot);
}

// ---------------------------------------------------------------------------
// Global Event / CallbackRealm / CanonicalId / HandlerSlot / Hydrated Helpers
// ---------------------------------------------------------------------------

fn isGlobalOrWindow(ctx: *JSContext, obj: JSValue): bool {
    if (obj.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (jsSameObj(obj, global)) return true;
    const win = getPropStr(ctx, global, "window");
    defer JS_FreeValue(ctx, win);
    if (win.tag == JS_TAG_OBJECT && jsSameObj(obj, win)) return true;
    const gt = getPropStr(ctx, global, "globalThis");
    defer JS_FreeValue(ctx, gt);
    if (gt.tag == JS_TAG_OBJECT && jsSameObj(obj, gt)) return true;
    return false;
}

fn getGlobalCurrentEvent(ctx: *JSContext, core: *EventsCoreState): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const v = getPropStr(ctx, global, "_currentEvent");
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return JS_DupValue(ctx, core.current_event);
    }
    if (!jsIsUndefined(v)) return v;
    JS_FreeValue(ctx, v);
    return JS_DupValue(ctx, core.current_event);
}

fn setGlobalCurrentEvent(ctx: *JSContext, core: *EventsCoreState, ev: JSValue) {
    JS_FreeValue(ctx, core.current_event);
    core.current_event = JS_DupValue(ctx, ev);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    if (unsafe { JS_SetPropertyStr(ctx, global, "_currentEvent", JS_DupValue(ctx, ev)) } < 0) {
        clearPendingException(ctx);
    }
}

@c fn qjs_capsurf_get_window_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const win = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!jsToBool(ctx, win) || isGlobalOrWindow(ctx, win)) {
        if (core := getCoreState(ctx)) return getGlobalCurrentEvent(ctx, core);
        return jsUndefined();
    }
    const ev = getPropStr(ctx, win, "event");
    if (jsIsException(ev)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return ev;
}

@c fn qjs_capsurf_set_window_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const win = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const ev = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    if (!jsToBool(ctx, win) || isGlobalOrWindow(ctx, win)) {
        if (core := getCoreState(ctx)) {
            setGlobalCurrentEvent(ctx, core, ev);
        }
        return jsUndefined();
    }
    if (win.tag == JS_TAG_OBJECT) {
        if (unsafe { JS_SetPropertyStr(ctx, win, "event", JS_DupValue(ctx, ev)) } < 0) {
            clearPendingException(ctx);
        }
    }
    return jsUndefined();
}

@c fn qjs_capsurf_set_callback_realm(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const obj = unsafe { argv[0] };
    const realm = unsafe { argv[1] };
    if (isCallableOrObject(ctx, obj) && jsToBool(ctx, realm)) {
        if (core := getCoreState(ctx)) {
            wmSet(ctx, core, core.callback_realm_wm, obj, realm);
        }
    }
    return jsUndefined();
}

fn isWindowDetachedNative(ctx: *JSContext, global: JSValue, win: JSValue): bool {
    if (win.tag != JS_TAG_OBJECT) return false;
    if (jsSameObj(win, global)) return false;
    const gwin = getPropStr(ctx, global, "window");
    const same_gwin = gwin.tag == JS_TAG_OBJECT && jsSameObj(win, gwin);
    JS_FreeValue(ctx, gwin);
    if (same_gwin) return false;

    const det_v = getPropStr(ctx, win, "_detached");
    const is_det = jsToBool(ctx, det_v);
    JS_FreeValue(ctx, det_v);
    if (is_det) return true;

    const cl_v = getPropStr(ctx, win, "_closed");
    const is_cl = jsToBool(ctx, cl_v);
    JS_FreeValue(ctx, cl_v);
    if (is_cl) return true;

    let fe = getPropStr(ctx, win, "_frameElement");
    if (fe.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, fe);
        fe = getPropStr(ctx, win, "frameElement");
    }
    if (fe.tag == JS_TAG_OBJECT) {
        const disc_v = getPropStr(ctx, fe, "_capsurf_disconnected");
        const is_disc = jsToBool(ctx, disc_v);
        JS_FreeValue(ctx, disc_v);
        if (is_disc) {
            JS_FreeValue(ctx, fe);
            return true;
        }
        const conn_v = getPropStr(ctx, fe, "isConnected");
        const conn_false = (!jsIsUndefined(conn_v) && !jsIsNull(conn_v) && !jsToBool(ctx, conn_v));
        JS_FreeValue(ctx, conn_v);
        JS_FreeValue(ctx, fe);
        if (conn_false) return true;
    } else {
        JS_FreeValue(ctx, fe);
    }

    const rw = getPropStr(ctx, win, "__capsurf_raw_win");
    if (rw.tag == JS_TAG_OBJECT) {
        const rdet_v = getPropStr(ctx, rw, "_detached");
        const r_det = jsToBool(ctx, rdet_v);
        JS_FreeValue(ctx, rdet_v);
        const rcl_v = getPropStr(ctx, rw, "_closed");
        const r_cl = jsToBool(ctx, rcl_v);
        JS_FreeValue(ctx, rcl_v);
        JS_FreeValue(ctx, rw);
        if (r_det || r_cl) return true;
    } else {
        JS_FreeValue(ctx, rw);
    }

    const par_v = getPropStr(ctx, win, "parent");
    const par_null = jsIsNull(par_v);
    JS_FreeValue(ctx, par_v);
    if (par_null) return true;

    const doc_v = getPropStr(ctx, win, "document");
    if (doc_v.tag == JS_TAG_OBJECT) {
        const dv_v = getPropStr(ctx, doc_v, "defaultView");
        const dv_null = jsIsNull(dv_v);
        JS_FreeValue(ctx, dv_v);
        if (dv_null) {
            JS_FreeValue(ctx, doc_v);
            return true;
        }
        const ife = getPropStr(ctx, doc_v, "_iframeElement");
        JS_FreeValue(ctx, doc_v);
        if (ife.tag == JS_TAG_OBJECT) {
            const idisc_v = getPropStr(ctx, ife, "_capsurf_disconnected");
            const i_disc = jsToBool(ctx, idisc_v);
            JS_FreeValue(ctx, idisc_v);
            const iconn_v = getPropStr(ctx, ife, "isConnected");
            const i_conn_false = (!jsIsUndefined(iconn_v) && !jsIsNull(iconn_v) && !jsToBool(ctx, iconn_v));
            JS_FreeValue(ctx, iconn_v);
            JS_FreeValue(ctx, ife);
            if (i_disc || i_conn_false) return true;
        } else {
            JS_FreeValue(ctx, ife);
        }
    } else {
        JS_FreeValue(ctx, doc_v);
    }

    return false;
}

fn getCallbackRealmNative(ctx: *JSContext, cb: JSValue): JSValue {
    if (isCallableOrObject(ctx, cb)) {
        if (core := getCoreState(ctx)) {
            const mapped = wmGet(ctx, core, core.callback_realm_wm, cb);
            if (!jsIsUndefined(mapped) && jsToBool(ctx, mapped)) return mapped;
            JS_FreeValue(ctx, mapped);
        }
        const prop = getPropStr(ctx, cb, "__capsurf_realm");
        if (!jsIsException(prop) && jsToBool(ctx, prop)) return prop;
        if (jsIsException(prop)) clearPendingException(ctx) else JS_FreeValue(ctx, prop);
    }
    const global = JS_GetGlobalObject(ctx);
    const aw_stk = getPropStr(ctx, global, "__capsurf_active_window_stack");
    if (!jsIsException(aw_stk) && aw_stk.tag == JS_TAG_OBJECT) {
        const len_v = getPropStr(ctx, aw_stk, "length");
        let stk_len: i32 = 0;
        if (!jsIsException(len_v) && !jsIsUndefined(len_v) && !jsIsNull(len_v)) {
            * = unsafe { JS_ToInt32(ctx, &stk_len, len_v) };
        }
        if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
        if (stk_len > 0) {
            const top_w = JS_GetPropertyUint32(ctx, aw_stk, @as(u32, @intCast(stk_len - 1)));
            if (!jsIsException(top_w) && top_w.tag == JS_TAG_OBJECT) {
                JS_FreeValue(ctx, aw_stk);
                JS_FreeValue(ctx, global);
                return top_w;
            }
            if (jsIsException(top_w)) clearPendingException(ctx) else JS_FreeValue(ctx, top_w);
        }
    }
    if (jsIsException(aw_stk)) clearPendingException(ctx) else JS_FreeValue(ctx, aw_stk);
    const win = getPropStr(ctx, global, "window");
    if (win.tag == JS_TAG_OBJECT) {
        JS_FreeValue(ctx, global);
        return win;
    }
    JS_FreeValue(ctx, win);
    return global;
}

@c fn qjs_capsurf_get_callback_realm(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const cb = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return getCallbackRealmNative(ctx, cb);
}

@c fn qjs_capsurf_record_canonical_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    if (core := getCoreState(ctx)) {
        if (!wmHas(ctx, core, core.canonical_ids_wm, el)) {
            const id_val = getPropStr(ctx, el, "_id");
            if (id_val.tag == JS_TAG_INT || id_val.tag == JS_TAG_FLOAT64) {
                wmSet(ctx, core, core.canonical_ids_wm, el, id_val);
                JS_FreeValue(ctx, id_val);
                return jsUndefined();
            }
            JS_FreeValue(ctx, id_val);
        }
        if (!wmHas(ctx, core, core.canonical_ids_wm, el)) {
            const nid_val = getPropStr(ctx, el, "_nid");
            if (nid_val.tag == JS_TAG_INT || nid_val.tag == JS_TAG_FLOAT64) {
                wmSet(ctx, core, core.canonical_ids_wm, el, nid_val);
            }
            JS_FreeValue(ctx, nid_val);
        }
    }
    return jsUndefined();
}

@c fn qjs_capsurf_get_canonical_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    if (core := getCoreState(ctx)) {
        return wmGet(ctx, core, core.canonical_ids_wm, unsafe { argv[0] });
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Error Reporting (reportError & reportListenerError)
// ---------------------------------------------------------------------------

fn ecTrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n')) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) : (end -= 1) {}
    return s[start..end];
}

fn ecParseStackLoc(stack_s: []const u8, skip_eval: bool, out_file: *[]const u8, out_line: *i32, out_col: *i32): bool {
    let it = std.mem.splitScalar(u8, stack_s, '\n');
    while (line_raw := it.next()) {
        const line = ecTrimAscii(line_raw);
        if (line.len == 0) continue;

        let body: []const u8 = "";
        if (std.mem.endsWith(u8, line, ")")) {
            if (lp := std.mem.lastIndexOfScalar(u8, line, '(')) {
                body = line[lp + 1 .. line.len - 1];
            }
        } else if (at_pos := std.mem.indexOf(u8, line, "at ")) {
            body = ecTrimAscii(line[at_pos + 3 ..]);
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
        if (skip_eval && fname.len > 0 && fname[0] == '<') {
            continue;
        }
        out_file.* = fname;
        out_line.* = ln;
        out_col.* = cn;
        return true;
    }
    return false;
}

fn reportErrorNative(ctx: *JSContext, err_val: JSValue) {
    const core_opt = getCoreState(ctx);
    if (core_opt == null) return;
    let core = core_opt.?;
    if (core.in_report_error) return;
    core.in_report_error = true;
    defer core.in_report_error = false;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let target = getPropStr(ctx, global, "window");
    if (target.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, target);
        target = JS_DupValue(ctx, global);
    }
    defer JS_FreeValue(ctx, target);

    const dispatch_fn = getPropStr(ctx, target, "dispatchEvent");
    defer JS_FreeValue(ctx, dispatch_fn);
    const err_ev_ctor = getPropStr(ctx, global, "ErrorEvent");
    defer JS_FreeValue(ctx, err_ev_ctor);
    if (!JS_IsFunction(ctx, dispatch_fn) || !JS_IsFunction(ctx, err_ev_ctor)) return;

    const alloc = std.heap.c_allocator;
    let msg_val = jsUndefined();
    let loc_stack_buf: ([]u8)? = null;
    defer if (ls := loc_stack_buf) freeSlice(alloc, ls);
    let loc_file: []const u8 = "";
    let loc_line: i32 = 0;
    let loc_col: i32 = 0;
    let loc_found = false;

    const err_ctor = getPropStr(ctx, global, "Error");
    defer JS_FreeValue(ctx, err_ctor);
    const is_err_instance = (err_val.tag == JS_TAG_OBJECT || JS_IsFunction(ctx, err_val)) &&
        JS_IsFunction(ctx, err_ctor) && JS_IsInstanceOf(ctx, err_val, err_ctor) > 0;
    if (err_val.tag != JS_TAG_OBJECT && !JS_IsFunction(ctx, err_val)) {
        const s_opt = jsValToString(ctx, err_val, alloc);
        const s = s_opt ?? "";
        defer if (s_opt != null) freeSlice(alloc, s_opt.?);
        const prefix = "Uncaught ";
        if (buf := unsafe { alloc.alloc(u8, prefix.len + s.len) } catch null) {
            @memcpy(buf[0..prefix.len], prefix);
            @memcpy(buf[prefix.len..], s);
            msg_val = newJsStr(ctx, buf);
            unsafe { alloc.free(buf); }
        } else {
            msg_val = newJsStr(ctx, "Uncaught ");
        }
    } else if (is_err_instance) {
        const mv = getPropStr(ctx, err_val, "message");
        if (jsIsUndefined(mv) || jsIsException(mv)) {
            if (jsIsException(mv)) clearPendingException(ctx) else JS_FreeValue(ctx, mv);
            msg_val = newJsStr(ctx, "Error");
        } else {
            const s_opt = jsValToString(ctx, mv, alloc);
            JS_FreeValue(ctx, mv);
            if (s_opt != null && s_opt.?.len > 0) {
                msg_val = newJsStr(ctx, s_opt.?);
                freeSlice(alloc, s_opt.?);
            } else {
                if (s_opt != null) freeSlice(alloc, s_opt.?);
                const nv = getPropStr(ctx, err_val, "name");
                if (jsIsException(nv)) {
                    clearPendingException(ctx);
                    msg_val = newJsStr(ctx, "Error");
                } else {
                    const n_opt = jsValToString(ctx, nv, alloc);
                    JS_FreeValue(ctx, nv);
                    if (n_opt != null && n_opt.?.len > 0) {
                        msg_val = newJsStr(ctx, n_opt.?);
                        freeSlice(alloc, n_opt.?);
                    } else {
                        if (n_opt != null) freeSlice(alloc, n_opt.?);
                        msg_val = newJsStr(ctx, "Error");
                    }
                }
            }
        }
        const st_v = getPropStr(ctx, err_val, "stack");
        if (jsIsException(st_v)) {
            clearPendingException(ctx);
        } else {
            if (st_v.tag == JS_TAG_STRING) {
                if (st_s := jsValToString(ctx, st_v, alloc)) {
                    loc_stack_buf = st_s;
                    loc_found = ecParseStackLoc(st_s, false, &loc_file, &loc_line, &loc_col);
                }
            }
            JS_FreeValue(ctx, st_v);
        }
    } else {
        msg_val = newJsStr(ctx, "Uncaught [object Object]");
    }
    defer JS_FreeValue(ctx, msg_val);

    if (!loc_found) {
        const tmp_err = JS_NewError(ctx);
        if (!jsIsException(tmp_err)) {
            const st_v = getPropStr(ctx, tmp_err, "stack");
            if (jsIsException(st_v)) {
                clearPendingException(ctx);
            } else {
                if (st_v.tag == JS_TAG_STRING) {
                    if (st_s := jsValToString(ctx, st_v, alloc)) {
                        if (prev := loc_stack_buf) freeSlice(alloc, prev);
                        loc_stack_buf = st_s;
                        loc_found = ecParseStackLoc(st_s, true, &loc_file, &loc_line, &loc_col);
                    }
                }
                JS_FreeValue(ctx, st_v);
            }
            JS_FreeValue(ctx, tmp_err);
        } else {
            clearPendingException(ctx);
        }
    }

    let is_opaque_err = false;
    if (loc_found && std.mem.indexOf(u8, loc_file, "__capsurf_opaque_script__:") != null) {
        is_opaque_err = true;
    } else if (sb := loc_stack_buf) {
        if (std.mem.indexOf(u8, sb, "__capsurf_opaque_script__:") != null) {
            is_opaque_err = true;
        }
    }
    if (is_opaque_err) {
        loc_found = false;
        loc_line = 0;
        loc_col = 0;
        loc_file = "";
    }

    const init_obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, init_obj);
    let resolved_file_val = newJsStr(ctx, if (loc_found) loc_file else "");
    if (loc_found && loc_file.len > 0 && std.mem.indexOf(u8, loc_file, "://") == null &&
        !std.mem.startsWith(u8, loc_file, "data:") && !std.mem.startsWith(u8, loc_file, "blob:") &&
        !std.mem.startsWith(u8, loc_file, "about:")) {
        const loc_v = getPropStr(ctx, global, "location");
        const href_v = if (loc_v.tag == JS_TAG_OBJECT) getPropStr(ctx, loc_v, "href") else jsUndefined();
        const url_ctor = getPropStr(ctx, global, "URL");
        if (href_v.tag == JS_TAG_STRING && JS_IsFunction(ctx, url_ctor)) {
            let input_val = jsUndefined();
            if (std.mem.startsWith(u8, loc_file, "/")) {
                input_val = newJsStr(ctx, loc_file);
            } else if (pbuf_opt := unsafe { alloc.alloc(u8, loc_file.len + 1) } catch null) {
                let pbuf = pbuf_opt;
                pbuf[0] = '/';
                @memcpy(pbuf[1..], loc_file);
                input_val = newJsStr(ctx, pbuf);
                unsafe { alloc.free(pbuf); }
            } else {
                input_val = newJsStr(ctx, loc_file);
            }
            let uargs: [2]JSValue = [input_val, href_v];
            const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
            JS_FreeValue(ctx, input_val);
            if (!jsIsException(uobj)) {
                const uh = getPropStr(ctx, uobj, "href");
                if (uh.tag == JS_TAG_STRING) {
                    JS_FreeValue(ctx, resolved_file_val);
                    resolved_file_val = uh;
                } else {
                    if (jsIsException(uh)) clearPendingException(ctx) else JS_FreeValue(ctx, uh);
                }
                JS_FreeValue(ctx, uobj);
            } else {
                clearPendingException(ctx);
            }
        }
        JS_FreeValue(ctx, url_ctor);
        JS_FreeValue(ctx, href_v);
        JS_FreeValue(ctx, loc_v);
    }
    defer JS_FreeValue(ctx, resolved_file_val);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "message", if (is_opaque_err) newJsStr(ctx, "Script error.") else JS_DupValue(ctx, msg_val));
        * = JS_SetPropertyStr(ctx, init_obj, "filename", JS_DupValue(ctx, resolved_file_val));
        * = JS_SetPropertyStr(ctx, init_obj, "lineno", jsInt(if (loc_found) loc_line else 0));
        * = JS_SetPropertyStr(ctx, init_obj, "colno", jsInt(if (loc_found) loc_col else 0));
        * = JS_SetPropertyStr(ctx, init_obj, "error", if (is_opaque_err) jsNull() else JS_DupValue(ctx, err_val));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsTrue());
    }
    const ev_type = newJsStr(ctx, "error");
    defer JS_FreeValue(ctx, ev_type);
    let ctor_args: [2]JSValue = [ev_type, init_obj];
    const evt = unsafe { JS_CallConstructor(ctx, err_ev_ctor, 2, @ptrCast(&ctor_args[0])) };
    if (jsIsException(evt)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, evt);
    if (jsIsUndefined(err_val)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, evt, "error", jsUndefined(), JS_PROP_C_W_E); }
    }
    let dargs: [1]JSValue = [evt];
    const dres = unsafe { JS_Call(ctx, dispatch_fn, target, 1, @ptrCast(&dargs[0])) };
    if (jsIsException(dres)) clearPendingException(ctx) else JS_FreeValue(ctx, dres);
}

@c fn qjs_report_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'reportError': 1 argument required, but only 0 present.");
    }
    reportErrorNative(ctx, unsafe { argv[0] });
    return jsUndefined();
}

fn reportListenerError(ctx: *JSContext, core: *EventsCoreState, e: JSValue, cb: JSValue) {
    if (core.error_reporting_depth >= 8) return;
    core.error_reporting_depth += 1;
    defer core.error_reporting_depth -= 1;

    const win = getCallbackRealmNative(ctx, cb);
    defer JS_FreeValue(ctx, win);

    const alloc = std.heap.c_allocator;
    let is_muted = false;
    if (e.tag == JS_TAG_OBJECT) {
        const mv_flag = getPropStr(ctx, e, "__capsurf_muted_error");
        if (jsToBool(ctx, mv_flag)) is_muted = true;
        JS_FreeValue(ctx, mv_flag);
        if (!is_muted) {
            const st_v = getPropStr(ctx, e, "stack");
            if (jsIsException(st_v)) {
                clearPendingException(ctx);
            } else {
                if (st_v.tag == JS_TAG_STRING) {
                    if (st_s := jsValToString(ctx, st_v, alloc)) {
                        if (std.mem.indexOf(u8, st_s, "__capsurf_opaque_script__:") != null) {
                            is_muted = true;
                        }
                        freeSlice(alloc, st_s);
                    }
                }
                JS_FreeValue(ctx, st_v);
            }
        }
    }
    let msg_str: []u8 = "";
    if (!is_muted) {
        if (e.tag == JS_TAG_OBJECT) {
            const mv = getPropStr(ctx, e, "message");
            const m_opt = jsValToString(ctx, mv, alloc);
            JS_FreeValue(ctx, mv);
            if (m_opt != null) msg_str = m_opt.?;
        } else {
            const m_opt = jsValToString(ctx, e, alloc);
            if (m_opt != null) msg_str = m_opt.?;
        }
    }
    defer freeSlice(alloc, msg_str);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let err_ev_ctor = getPropStr(ctx, win, "ErrorEvent");
    if (!JS_IsFunction(ctx, err_ev_ctor)) {
        JS_FreeValue(ctx, err_ev_ctor);
        err_ev_ctor = getPropStr(ctx, global, "ErrorEvent");
    }
    defer JS_FreeValue(ctx, err_ev_ctor);
    const win_dispatch = getPropStr(ctx, win, "dispatchEvent");
    defer JS_FreeValue(ctx, win_dispatch);

    if (JS_IsFunction(ctx, win_dispatch) && JS_IsFunction(ctx, err_ev_ctor)) {
        const init_obj = JS_NewObject(ctx);
        defer JS_FreeValue(ctx, init_obj);
        let lineno: i32 = 0;
        let colno: i32 = 0;
        let fname = newJsStr(ctx, "");
        if (!is_muted && e.tag == JS_TAG_OBJECT) {
            const fnv = getPropStr(ctx, e, "fileName");
            if (jsToBool(ctx, fnv)) {
                JS_FreeValue(ctx, fname);
                fname = fnv;
            } else {
                JS_FreeValue(ctx, fnv);
            }
            const lnv = getPropStr(ctx, e, "lineNumber");
            * = JS_ToInt32(ctx, &lineno, lnv);
            JS_FreeValue(ctx, lnv);
            const cnv = getPropStr(ctx, e, "columnNumber");
            * = JS_ToInt32(ctx, &colno, cnv);
            JS_FreeValue(ctx, cnv);
        }
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "message", newJsStr(ctx, if (is_muted) "Script error." else msg_str));
            * = JS_SetPropertyStr(ctx, init_obj, "filename", fname);
            * = JS_SetPropertyStr(ctx, init_obj, "lineno", jsInt(lineno));
            * = JS_SetPropertyStr(ctx, init_obj, "colno", jsInt(colno));
            * = JS_SetPropertyStr(ctx, init_obj, "error", if (is_muted) jsNull() else JS_DupValue(ctx, e));
            * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsTrue());
            * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsFalse());
        }
        const ev_type = newJsStr(ctx, "error");
        defer JS_FreeValue(ctx, ev_type);
        let cargs: [2]JSValue = [ev_type, init_obj];
        const evt = unsafe { JS_CallConstructor(ctx, err_ev_ctor, 2, @ptrCast(&cargs[0])) };
        if (!jsIsException(evt)) {
            let dargs: [1]JSValue = [evt];
            const dres = unsafe { JS_Call(ctx, win_dispatch, win, 1, @ptrCast(&dargs[0])) };
            if (jsIsException(dres)) clearPendingException(ctx) else JS_FreeValue(ctx, dres);
            JS_FreeValue(ctx, evt);
        } else {
            clearPendingException(ctx);
        }
    } else {
        const onerr = getPropStr(ctx, win, "onerror");
        defer JS_FreeValue(ctx, onerr);
        if (JS_IsFunction(ctx, onerr)) {
            let args: [5]JSValue = [
                newJsStr(ctx, msg_str),
                newJsStr(ctx, ""),
                jsInt(0),
                jsInt(0),
                JS_DupValue(ctx, e),
            ];
            const r = unsafe { JS_Call(ctx, onerr, win, 5, @ptrCast(&args[0])) };
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
            let ai: usize = 0;
            while (ai < 5) : (ai += 1) JS_FreeValue(ctx, args[ai]);
        }
    }
}

// ---------------------------------------------------------------------------
// EventHandler Slots & Content Attribute Hydration
// ---------------------------------------------------------------------------

fn getHandlerSlotsData(ctx: *JSContext, core: *EventsCoreState, target: JSValue, create: bool): (*HandlerSlotsData)? {
    const holder = wmGet(ctx, core, core.event_handler_slots_wm, target);
    if (holder.tag == JS_TAG_OBJECT) {
        defer JS_FreeValue(ctx, holder);
        if (ptr := JS_GetOpaque(holder, g_handler_slots_class_id)) {
            return unsafe { @as(*HandlerSlotsData, @ptrCast(ptr)) };
        }
    } else {
        JS_FreeValue(ctx, holder);
    }
    if (!create) return null;
    const alloc = std.heap.c_allocator;
    let d = unsafe { alloc.create(HandlerSlotsData) } catch return null;
    d.* = HandlerSlotsData{ slots: ManagedVec<HandlerSlotEntry>.init(alloc) };
    const new_holder = JS_NewObjectClass(ctx, g_handler_slots_class_id);
    if (jsIsException(new_holder)) {
        // QuickJS GC finalizer releases opaque Event/Listener state.
        unsafe { alloc.destroy(d); }
        return null;
    }
    * = unsafe { JS_SetOpaque(new_holder, @ptrCast(d)) };
    wmSet(ctx, core, core.event_handler_slots_wm, target, new_holder);
    JS_FreeValue(ctx, new_holder);
    return d;
}

fn getHydratedSetData(ctx: *JSContext, core: *EventsCoreState, target: JSValue, create: bool): (*HydratedSetData)? {
    if (target.tag != JS_TAG_OBJECT) return null;
    const holder = wmGet(ctx, core, core.hydrated_handlers_wm, target);
    if (holder.tag == JS_TAG_OBJECT) {
        defer JS_FreeValue(ctx, holder);
        if (ptr := JS_GetOpaque(holder, g_hydrated_set_class_id)) {
            return unsafe { @as(*HydratedSetData, @ptrCast(ptr)) };
        }
    } else {
        JS_FreeValue(ctx, holder);
    }
    if (!create) return null;
    const alloc = std.heap.c_allocator;
    let d = unsafe { alloc.create(HydratedSetData) } catch return null;
    d.* = HydratedSetData{ props: ManagedVec<[]u8>.init(alloc) };
    const new_holder = JS_NewObjectClass(ctx, g_hydrated_set_class_id);
    if (jsIsException(new_holder)) {
        // QuickJS GC finalizer releases opaque Event/Listener state.
        unsafe { alloc.destroy(d); }
        return null;
    }
    * = unsafe { JS_SetOpaque(new_holder, @ptrCast(d)) };
    wmSet(ctx, core, core.hydrated_handlers_wm, target, new_holder);
    JS_FreeValue(ctx, new_holder);
    const verify = wmGet(ctx, core, core.hydrated_handlers_wm, target);
    if (verify.tag == JS_TAG_OBJECT) {
        defer JS_FreeValue(ctx, verify);
        if (ptr := JS_GetOpaque(verify, g_hydrated_set_class_id)) {
            return unsafe { @as(*HydratedSetData, @ptrCast(ptr)) };
        }
    } else {
        JS_FreeValue(ctx, verify);
    }
    return null;
}

fn hasHydratedProp(d: *HydratedSetData, prop_name: []const u8): bool {
    let i: usize = 0;
    while (i < d.props.items.len) : (i += 1) {
        if (std.mem.eql(u8, d.props.items[i], prop_name)) return true;
    }
    return false;
}

fn markHydratedProp(d: *HydratedSetData, prop_name: []const u8) {
    if (hasHydratedProp(d, prop_name)) return;
    const alloc = std.heap.c_allocator;
    if (copy := dupeSlice(alloc, prop_name)) {
        d.props.push(copy) catch freeSlice(alloc, copy);
    }
}

fn invokeEventHandlerFn(ctx: *JSContext, target: JSValue, event_type: []const u8, fn_val: JSValue, event: JSValue) {
    if (!JS_IsFunction(ctx, fn_val)) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let is_win_onerror = false;
    if (std.mem.eql(u8, event_type, "error")) {
        const err_ev_ctor = getPropStr(ctx, global, "ErrorEvent");
        if (JS_IsFunction(ctx, err_ev_ctor) && JS_IsInstanceOf(ctx, event, err_ev_ctor) > 0) {
            if (isGlobalOrWindow(ctx, target)) {
                is_win_onerror = true;
            } else {
                const tw = getPropStr(ctx, target, "window");
                if (tw.tag == JS_TAG_OBJECT && jsSameObj(tw, target)) is_win_onerror = true;
                JS_FreeValue(ctx, tw);
            }
        }
        JS_FreeValue(ctx, err_ev_ctor);
    }

    let ret = jsUndefined();
    if (is_win_onerror) {
        let oargs: [5]JSValue = [
            getPropStr(ctx, event, "message"),
            getPropStr(ctx, event, "filename"),
            getPropStr(ctx, event, "lineno"),
            getPropStr(ctx, event, "colno"),
            getPropStr(ctx, event, "error"),
        ];
        ret = unsafe { JS_Call(ctx, fn_val, target, 5, @ptrCast(&oargs[0])) };
        let oi: usize = 0;
        while (oi < 5) : (oi += 1) JS_FreeValue(ctx, oargs[oi]);
    } else {
        let args: [1]JSValue = [event];
        ret = unsafe { JS_Call(ctx, fn_val, target, 1, @ptrCast(&args[0])) };
    }
    if (jsIsException(ret)) {
        const exc = JS_GetException(ctx);
        if (core := getCoreState(ctx)) {
            reportListenerError(ctx, core, exc, fn_val);
        } else {
            reportErrorNative(ctx, exc);
        }
        JS_FreeValue(ctx, exc);
        return;
    }
    defer JS_FreeValue(ctx, ret);
    if (is_win_onerror) {
        if (jsSameObj(ret, jsTrue())) {
            const pd = getPropStr(ctx, event, "preventDefault");
            defer JS_FreeValue(ctx, pd);
            if (JS_IsFunction(ctx, pd)) {
                let d: [1]JSValue = [jsUndefined()];
                const r = unsafe { JS_Call(ctx, pd, event, 0, @ptrCast(&d[0])) };
                if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
            }
        }
        return;
    }
    if (std.mem.eql(u8, event_type, "beforeunload")) {
        const bu_ctor = getPropStr(ctx, global, "BeforeUnloadEvent");
        defer JS_FreeValue(ctx, bu_ctor);
        if (JS_IsFunction(ctx, bu_ctor) && JS_IsInstanceOf(ctx, event, bu_ctor) > 0) {
            if (!jsIsNull(ret) && !jsIsUndefined(ret)) {
                const rv = getPropStr(ctx, event, "returnValue");
                let is_empty = false;
                if (rv.tag == JS_TAG_STRING) {
                    let len: usize = 0;
                    const p = JS_ToCStringLen2(ctx, &len, rv, 0);
                    if (p != null) {
                        is_empty = (len == 0);
                        JS_FreeCString(ctx, p);
                    }
                }
                JS_FreeValue(ctx, rv);
                if (is_empty) {
                    const alloc = std.heap.c_allocator;
                    if (s := jsValToString(ctx, ret, alloc)) {
                        const jsv = newJsStr(ctx, s);
                        if (unsafe { JS_SetPropertyStr(ctx, event, "returnValue", jsv) } < 0) {
                            clearPendingException(ctx);
                        }
                        freeSlice(alloc, s);
                    }
                }
                const pd = getPropStr(ctx, event, "preventDefault");
                defer JS_FreeValue(ctx, pd);
                if (JS_IsFunction(ctx, pd)) {
                    let d: [1]JSValue = [jsUndefined()];
                    const r = unsafe { JS_Call(ctx, pd, event, 0, @ptrCast(&d[0])) };
                    if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
                }
            }
        }
    } else if (jsSameObj(ret, jsFalse())) {
        const pd = getPropStr(ctx, event, "preventDefault");
        defer JS_FreeValue(ctx, pd);
        if (JS_IsFunction(ctx, pd)) {
            let d: [1]JSValue = [jsUndefined()];
            const r = unsafe { JS_Call(ctx, pd, event, 0, @ptrCast(&d[0])) };
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
        }
    }
}

@c fn qjs_slot_wrapper_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const event = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const target_obj = unsafe { func_data[0] };
    const type_val = unsafe { func_data[1] };

    if (event.tag == JS_TAG_OBJECT) {
        if (unsafe { JS_SetPropertyStr(ctx, event, "_handledByOnProp", jsTrue()) } < 0) {
            clearPendingException(ctx);
        }
    }

    const alloc = std.heap.c_allocator;
    const type_opt = jsValToLowerString(ctx, type_val, alloc);
    if (type_opt == null) return jsUndefined();
    const ev_type = type_opt.?;
    defer freeSlice(alloc, ev_type);

    if (core := getCoreState(ctx)) {
        if (slots := getHandlerSlotsData(ctx, core, target_obj, false)) {
            let i: usize = 0;
            while (i < slots.slots.items.len) : (i += 1) {
                if (std.mem.eql(u8, slots.slots.items[i].event_type, ev_type)) {
                    const fn_dup = JS_DupValue(ctx, slots.slots.items[i].fn_val);
                    invokeEventHandlerFn(ctx, this_val, ev_type, fn_dup, event);
                    JS_FreeValue(ctx, fn_dup);
                    break;
                }
            }
        }
    }
    return jsUndefined();
}

fn setEventHandlerSlotNative(ctx: *JSContext, target: JSValue, ev_type_lower: []const u8, fn_val: JSValue) {
    if (target.tag != JS_TAG_OBJECT) return;
    const core_opt = getCoreState(ctx);
    if (core_opt == null) return;
    const core = core_opt.?;
    const is_clear = jsIsNull(fn_val) || jsIsUndefined(fn_val);

    const slots_opt = getHandlerSlotsData(ctx, core, target, !is_clear);
    if (slots_opt == null) return;
    let slots = slots_opt.?;
    const alloc = std.heap.c_allocator;

    let found_idx: i32 = -1;
    let i: usize = 0;
    while (i < slots.slots.items.len) : (i += 1) {
        if (std.mem.eql(u8, slots.slots.items[i].event_type, ev_type_lower)) {
            found_idx = @as(i32, @intCast(i));
            break;
        }
    }

    if (!is_clear && isCallableOrObject(ctx, fn_val)) {
        if (found_idx >= 0) {
            const idx = @as(usize, @intCast(found_idx));
            JS_FreeValue(ctx, slots.slots.items[idx].fn_val);
            slots.slots.items[idx].fn_val = JS_DupValue(ctx, fn_val);
            const fn_realm = getCallbackRealmNative(ctx, fn_val);
            wmSet(ctx, core, core.callback_realm_wm, slots.slots.items[idx].wrapper, fn_realm);
            JS_FreeValue(ctx, fn_realm);
        } else {
            const type_copy = dupeSlice(alloc, ev_type_lower) ?? return;
            const type_js = newJsStr(ctx, ev_type_lower);
            let fdata: [2]JSValue = [target, type_js];
            const wrapper = unsafe { JS_NewCFunctionData2(ctx, qjs_slot_wrapper_cb, "slotWrapper", 1, 0, 2, @ptrCast(&fdata[0])) };
            JS_FreeValue(ctx, type_js);
            if (jsIsException(wrapper)) {
                freeSlice(alloc, type_copy);
                clearPendingException(ctx);
                return;
            }
            const fn_realm = getCallbackRealmNative(ctx, fn_val);
            wmSet(ctx, core, core.callback_realm_wm, wrapper, fn_realm);
            JS_FreeValue(ctx, fn_realm);
            const entry = HandlerSlotEntry{
                event_type: type_copy,
                fn_val: JS_DupValue(ctx, fn_val),
                wrapper: JS_DupValue(ctx, wrapper),
            };
            slots.slots.push(entry) catch {
                freeSlice(alloc, type_copy);
                JS_FreeValue(ctx, entry.fn_val);
                JS_FreeValue(ctx, entry.wrapper);
                JS_FreeValue(ctx, wrapper);
                return;
            };
            const add_fn = getPropStr(ctx, target, "addEventListener");
            if (JS_IsFunction(ctx, add_fn)) {
                const t_arg = newJsStr(ctx, ev_type_lower);
                let aargs: [3]JSValue = [t_arg, wrapper, jsFalse()];
                const r = unsafe { JS_Call(ctx, add_fn, target, 3, @ptrCast(&aargs[0])) };
                if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
                JS_FreeValue(ctx, t_arg);
            }
            JS_FreeValue(ctx, add_fn);
            JS_FreeValue(ctx, wrapper);
        }
    } else if (found_idx >= 0) {
        const idx = @as(usize, @intCast(found_idx));
        const existing = slots.slots.orderedRemove(idx).?;
        const rem_fn = getPropStr(ctx, target, "removeEventListener");
        if (JS_IsFunction(ctx, rem_fn)) {
            const t_arg = newJsStr(ctx, ev_type_lower);
            let rargs: [3]JSValue = [t_arg, existing.wrapper, jsFalse()];
            const r = unsafe { JS_Call(ctx, rem_fn, target, 3, @ptrCast(&rargs[0])) };
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, t_arg);
        }
        JS_FreeValue(ctx, rem_fn);
        freeSlice(alloc, existing.event_type);
        JS_FreeValue(ctx, existing.fn_val);
        JS_FreeValue(ctx, existing.wrapper);
    }
}

@c fn qjs_capsurf_set_event_handler_slot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    if (target.tag != JS_TAG_OBJECT) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const t_opt = jsValToLowerString(ctx, unsafe { argv[1] }, alloc);
    if (t_opt == null) { clearPendingException(ctx); return jsUndefined(); }
    const t_str = t_opt.?;
    defer freeSlice(alloc, t_str);
    const fn_val = if (argc >= 3) unsafe { argv[2] } else jsNull();
    setEventHandlerSlotNative(ctx, target, t_str, fn_val);
    return jsUndefined();
}

fn checkScriptAttrCspAllowed(ctx: *JSContext, body_str: []const u8, target: JSValue): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const csp_fn = getPropStr(ctx, global, "__capsurf_native_check_script_attr_csp");
    if (jsIsException(csp_fn)) {
        clearPendingException(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, csp_fn);
    if (!JS_IsFunction(ctx, csp_fn)) return true;

    const body_js = newJsStr(ctx, body_str);
    defer JS_FreeValue(ctx, body_js);
    let args: [2]JSValue = [body_js, target];
    const res = unsafe { JS_Call(ctx, csp_fn, global, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return true;
    }
    defer JS_FreeValue(ctx, res);
    return jsToBool(ctx, res);
}

fn compileContentHandlerFn(ctx: *JSContext, prop_name: []const u8, body_str: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let fn_ctor = getPropStr(ctx, global, "__capsurf_orig_Function");
    if (!JS_IsFunction(ctx, fn_ctor)) {
        JS_FreeValue(ctx, fn_ctor);
        fn_ctor = getPropStr(ctx, global, "Function");
    }
    defer JS_FreeValue(ctx, fn_ctor);
    if (!JS_IsFunction(ctx, fn_ctor)) return jsUndefined();

    const body_val = newJsStr(ctx, body_str);
    defer JS_FreeValue(ctx, body_val);

    if (std.mem.eql(u8, prop_name, "onerror")) {
        let args: [6]JSValue = [
            newJsStr(ctx, "event"),
            newJsStr(ctx, "source"),
            newJsStr(ctx, "lineno"),
            newJsStr(ctx, "colno"),
            newJsStr(ctx, "error"),
            JS_DupValue(ctx, body_val),
        ];
        const res = unsafe { JS_CallConstructor(ctx, fn_ctor, 6, @ptrCast(&args[0])) };
        let ai: usize = 0;
        while (ai < 6) : (ai += 1) JS_FreeValue(ctx, args[ai]);
        return res;
    } else {
        let args: [2]JSValue = [newJsStr(ctx, "event"), JS_DupValue(ctx, body_val)];
        const res = unsafe { JS_CallConstructor(ctx, fn_ctor, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
        return res;
    }
}

fn isTouchEventHandlerProp(prop_name: []const u8): bool {
    return std.mem.eql(u8, prop_name, "ontouchstart") ||
        std.mem.eql(u8, prop_name, "ontouchmove") ||
        std.mem.eql(u8, prop_name, "ontouchend") ||
        std.mem.eql(u8, prop_name, "ontouchcancel");
}

fn hydrateContentAttrHandler(ctx: *JSContext, core: *EventsCoreState, target: JSValue, ev_type_lower: []const u8) {
    if (target.tag != JS_TAG_OBJECT) return;
    if (slots := getHandlerSlotsData(ctx, core, target, false)) {
        let si: usize = 0;
        while (si < slots.slots.items.len) : (si += 1) {
            if (std.mem.eql(u8, slots.slots.items[si].event_type, ev_type_lower)) return;
        }
    }

    const alloc = std.heap.c_allocator;
    let prop_buf = unsafe { alloc.alloc(u8, 2 + ev_type_lower.len) } catch return;
    defer unsafe { alloc.free(prop_buf); }
    prop_buf[0] = 'o';
    prop_buf[1] = 'n';
    @memcpy(prop_buf[2..], ev_type_lower);

    const hyd_opt = getHydratedSetData(ctx, core, target, true);
    if (hyd_opt == null) return;
    if (hasHydratedProp(hyd_opt.?, prop_buf)) return;
    markHydratedProp(hyd_opt.?, prop_buf);

    if (isTouchEventHandlerProp(prop_buf)) return;
    const get_attr = getPropStr(ctx, target, "getAttribute");
    defer JS_FreeValue(ctx, get_attr);
    if (!JS_IsFunction(ctx, get_attr)) return;

    const owner_doc = getPropStr(ctx, target, "ownerDocument");
    if (owner_doc.tag == JS_TAG_OBJECT) {
        const dv = getPropStr(ctx, owner_doc, "defaultView");
        const is_null_dv = jsIsNull(dv);
        JS_FreeValue(ctx, dv);
        if (is_null_dv) {
            JS_FreeValue(ctx, owner_doc);
            return;
        }
    }
    JS_FreeValue(ctx, owner_doc);

    const prop_js = newJsStr(ctx, prop_buf);
    defer JS_FreeValue(ctx, prop_js);
    let aargs: [1]JSValue = [prop_js];
    const attr_val = unsafe { JS_Call(ctx, get_attr, target, 1, @ptrCast(&aargs[0])) };
    if (jsIsException(attr_val)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, attr_val);
    if (attr_val.tag == JS_TAG_STRING) {
        if (body_str := jsValToString(ctx, attr_val, alloc)) {
            defer freeSlice(alloc, body_str);
            if (!checkScriptAttrCspAllowed(ctx, body_str, target)) return;
            let fn_val = jsUndefined();
            let used_subframe_win = false;
            {
                const g_ev = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, g_ev);
                const od_ev = getPropStr(ctx, target, "ownerDocument");
                if (od_ev.tag == JS_TAG_OBJECT) {
                    const dv_ev = getPropStr(ctx, od_ev, "defaultView");
                    if (dv_ev.tag == JS_TAG_OBJECT && !(dv_ev.tag == g_ev.tag && dv_ev.u.uint64 == g_ev.u.uint64)) {
                        let fc = getPropStr(ctx, g_ev, "__capsurf_orig_Function");
                        if (!JS_IsFunction(ctx, fc)) {
                            JS_FreeValue(ctx, fc);
                            fc = getPropStr(ctx, g_ev, "Function");
                        }
                        if (JS_IsFunction(ctx, fc)) {
                            let arena_ev = std.heap.ArenaAllocator.init(std.heap.page_allocator);
                            defer arena_ev.deinit();
                            const wsrc = std.fmt.allocPrint(arena_ev.allocator(), "return function(event){{with(__capsurf_on_w){{var _s=globalThis.__capsurf_active_window_stack;var _p=false;if(Array.isArray(_s)){{_s.push(__capsurf_on_w);_p=true;}}try{{return (function(event){{{s}\n}}).call(this,event);}}finally{{if(_p)_s.pop();}}}}}};", .{body_str}) catch "";
                            if (wsrc.len > 0) {
                                const p0 = newJsStr(ctx, "__capsurf_on_w");
                                const p1 = newJsStr(ctx, wsrc);
                                let fargs: [2]JSValue = [p0, p1];
                                const factory_fn = unsafe { JS_CallConstructor(ctx, fc, 2, @ptrCast(&fargs[0])) };
                                JS_FreeValue(ctx, p0);
                                JS_FreeValue(ctx, p1);
                                if (!jsIsException(factory_fn) && JS_IsFunction(ctx, factory_fn)) {
                                    let cargs: [1]JSValue = [dv_ev];
                                    fn_val = unsafe { JS_Call(ctx, factory_fn, dv_ev, 1, @ptrCast(&cargs[0])) };
                                    used_subframe_win = true;
                                }
                                if (jsIsException(factory_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, factory_fn);
                            }
                        }
                        JS_FreeValue(ctx, fc);
                    }
                    JS_FreeValue(ctx, dv_ev);
                }
                JS_FreeValue(ctx, od_ev);
            }
            if (!used_subframe_win) {
                fn_val = compileContentHandlerFn(ctx, prop_buf, body_str);
            }
            if (jsIsException(fn_val)) {
                const exc = JS_GetException(ctx);
                reportErrorNative(ctx, exc);
                JS_FreeValue(ctx, exc);
            } else {
                setEventHandlerSlotNative(ctx, target, ev_type_lower, fn_val);
                JS_FreeValue(ctx, fn_val);
            }
        }
    }
}

@c fn qjs_capsurf_mark_html_event_handler_hydrated(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    if (target.tag != JS_TAG_OBJECT) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const p_opt = jsValToLowerString(ctx, unsafe { argv[1] }, alloc);
    if (p_opt == null) { clearPendingException(ctx); return jsUndefined(); }
    defer freeSlice(alloc, p_opt.?);
    if (core := getCoreState(ctx)) {
        if (hyd := getHydratedSetData(ctx, core, target, true)) {
            markHydratedProp(hyd, p_opt.?);
        }
    }
    return jsUndefined();
}

@c fn qjs_capsurf_sync_content_event_handler_attr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const p_opt = jsValToLowerString(ctx, unsafe { argv[1] }, alloc);
    if (p_opt == null) { clearPendingException(ctx); return jsUndefined(); }
    const p = p_opt.?;
    defer freeSlice(alloc, p);
    if (p.len <= 2 || p[0] != 'o' || p[1] != 'n') return jsUndefined();
    if (isTouchEventHandlerProp(p)) return jsUndefined();
    const t = p[2..];

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const clear_fn = getPropStr(ctx, global, "__capsurf_clearHtmlEventHandlerCache");
    if (JS_IsFunction(ctx, clear_fn)) {
        const p_js = newJsStr(ctx, p);
        let cargs: [2]JSValue = [el, p_js];
        const r = unsafe { JS_Call(ctx, clear_fn, global, 2, @ptrCast(&cargs[0])) };
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, p_js);
    }
    JS_FreeValue(ctx, clear_fn);

    const attr_val = if (argc >= 3) unsafe { argv[2] } else jsNull();
    if (jsIsNull(attr_val) || jsIsUndefined(attr_val)) {
        setEventHandlerSlotNative(ctx, el, t, jsNull());
        return jsUndefined();
    }
    if (body := jsValToString(ctx, attr_val, alloc)) {
        defer freeSlice(alloc, body);
        if (!checkScriptAttrCspAllowed(ctx, body, el)) {
            setEventHandlerSlotNative(ctx, el, t, jsNull());
            return jsUndefined();
        }
        const fn_val = compileContentHandlerFn(ctx, p, body);
        if (jsIsException(fn_val)) {
            setEventHandlerSlotNative(ctx, el, t, jsNull());
            const exc = JS_GetException(ctx);
            reportErrorNative(ctx, exc);
            JS_FreeValue(ctx, exc);
        } else {
            setEventHandlerSlotNative(ctx, el, t, fn_val);
            JS_FreeValue(ctx, fn_val);
        }
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// EventTarget & Listener Management
// ---------------------------------------------------------------------------

fn getListenersMap(ctx: *JSContext, core: *EventsCoreState, target: JSValue, create: bool): (*ListenerMapData)? {
    if (target.tag != JS_TAG_OBJECT) return null;
    const holder = wmGet(ctx, core, core.node_listeners_wm, target);
    if (holder.tag == JS_TAG_OBJECT) {
        defer JS_FreeValue(ctx, holder);
        if (ptr := JS_GetOpaque(holder, g_listener_map_class_id)) {
            return unsafe { @as(*ListenerMapData, @ptrCast(ptr)) };
        }
    } else {
        JS_FreeValue(ctx, holder);
    }
    if (!create) return null;
    const alloc = std.heap.c_allocator;
    let m = unsafe { alloc.create(ListenerMapData) } catch return null;
    m.* = ListenerMapData{ buckets: ManagedVec<ListenerBucket>.init(alloc) };
    const new_holder = JS_NewObjectClass(ctx, g_listener_map_class_id);
    if (jsIsException(new_holder)) {
        // QuickJS GC finalizer releases opaque Event/Listener state.
        unsafe { alloc.destroy(m); }
        return null;
    }
    * = unsafe { JS_SetOpaque(new_holder, @ptrCast(m)) };
    wmSet(ctx, core, core.node_listeners_wm, target, new_holder);
    JS_FreeValue(ctx, new_holder);
    return m;
}

fn findOrCreateBucket(m: *ListenerMapData, ev_type: []const u8, create: bool): (*ListenerBucket)? {
    let i: usize = 0;
    while (i < m.buckets.items.len) : (i += 1) {
        if (std.mem.eql(u8, m.buckets.items[i].event_type, ev_type)) {
            return &m.buckets.items[i];
        }
    }
    if (!create) return null;
    const alloc = std.heap.c_allocator;
    const type_copy = dupeSlice(alloc, ev_type) ?? return null;
    const b = ListenerBucket{
        event_type: type_copy,
        entries: ManagedVec<ListenerEntry>.init(alloc),
    };
    m.buckets.push(b) catch {
        freeSlice(alloc, type_copy);
        return null;
    };
    return &m.buckets.items[m.buckets.items.len - 1];
}

fn isValidEventTargetReceiver(ctx: *JSContext, t: JSValue): bool {
    if (t.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const et_ctor = getPropStr(ctx, global, "EventTarget");
    defer JS_FreeValue(ctx, et_ctor);
    if (JS_IsFunction(ctx, et_ctor) && JS_IsInstanceOf(ctx, t, et_ctor) > 0) return true;
    if (isGlobalOrWindow(ctx, t)) return true;

    const nt = getPropStr(ctx, t, "nodeType");
    defer JS_FreeValue(ctx, nt);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, nt) == 0) {
        if (n == 1 || n == 9 || n == 11) return true;
    } else {
        clearPendingException(ctx);
    }
    const is_et = getPropStr(ctx, t, "_isEventTarget");
    defer JS_FreeValue(ctx, is_et);
    if (jsToBool(ctx, is_et)) return true;

    const w_prop = getPropStr(ctx, t, "window");
    defer JS_FreeValue(ctx, w_prop);
    if (w_prop.tag == JS_TAG_OBJECT && jsSameObj(w_prop, t)) return true;
    return false;
}

fn isAbortSignal(ctx: *JSContext, value: JSValue): bool {
    if (value.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const as_ctor = getPropStr(ctx, global, "AbortSignal");
    defer JS_FreeValue(ctx, as_ctor);
    if (JS_IsFunction(ctx, as_ctor) && JS_IsInstanceOf(ctx, value, as_ctor) > 0) return true;

    const aborted = getPropStr(ctx, value, "aborted");
    defer JS_FreeValue(ctx, aborted);
    const is_ab_bool = aborted.tag == 1; // JS_TAG_BOOL
    if (!is_ab_bool) return false;

    const add_fn = getPropStr(ctx, value, "addEventListener");
    defer JS_FreeValue(ctx, add_fn);
    const rem_fn = getPropStr(ctx, value, "removeEventListener");
    defer JS_FreeValue(ctx, rem_fn);
    return JS_IsFunction(ctx, add_fn) && JS_IsFunction(ctx, rem_fn);
}

fn extractListenerSignal(ctx: *JSContext, options: JSValue, ok: *bool): JSValue {
    if (options.tag != JS_TAG_OBJECT) return jsUndefined();
    const atom = JS_NewAtom(ctx, "signal");
    const has = JS_HasProperty(ctx, options, atom);
    JS_FreeAtom(ctx, atom);
    if (has <= 0) {
        if (has < 0) ok.* = false;
        return jsUndefined();
    }
    const raw = getPropStr(ctx, options, "signal");
    if (jsIsException(raw)) {
        ok.* = false;
        return jsUndefined();
    }
    if (jsIsUndefined(raw)) return jsUndefined();
    if (!isAbortSignal(ctx, raw)) {
        JS_FreeValue(ctx, raw);
        * = webidlThrowTypeError(ctx, "Failed to execute 'addEventListener' on 'EventTarget': member signal is not of type AbortSignal.");
        ok.* = false;
        return jsUndefined();
    }
    return raw;
}

fn detachAbortFromEntry(ctx: *JSContext, entry: *ListenerEntry) {
    if (entry.signal.tag == JS_TAG_OBJECT && !jsIsUndefined(entry.on_abort)) {
        const rem_fn = getPropStr(ctx, entry.signal, "removeEventListener");
        if (JS_IsFunction(ctx, rem_fn)) {
            const ab_str = newJsStr(ctx, "abort");
            let args: [2]JSValue = [ab_str, entry.on_abort];
            const r = unsafe { JS_Call(ctx, rem_fn, entry.signal, 2, @ptrCast(&args[0])) };
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, ab_str);
        }
        JS_FreeValue(ctx, rem_fn);
        JS_FreeValue(ctx, entry.signal);
        JS_FreeValue(ctx, entry.on_abort);
        entry.signal = jsUndefined();
        entry.on_abort = jsUndefined();
    }
}

@c fn qjs_listener_on_abort_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const target_obj = unsafe { func_data[0] };
    const type_val = unsafe { func_data[1] };
    const cb_val = unsafe { func_data[2] };
    const cap_val = jsBool(magic != 0);

    const rem_fn = getPropStr(ctx, target_obj, "removeEventListener");
    if (JS_IsFunction(ctx, rem_fn)) {
        let args: [3]JSValue = [type_val, cb_val, cap_val];
        const r = unsafe { JS_Call(ctx, rem_fn, target_obj, 3, @ptrCast(&args[0])) };
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, rem_fn);
    return jsUndefined();
}

@c fn qjs_eventtarget_ctor(ctx: *JSContext, this_or_nt: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (JS_IsFunction(ctx, this_or_nt)) {
        const obj = JS_NewObjectClass(ctx, g_eventtarget_class_id);
        if (jsIsException(obj)) return jsException();
        const nt_proto = getPropStr(ctx, this_or_nt, "prototype");
        if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
            * = JS_SetPrototype(ctx, obj, nt_proto);
        }
        JS_FreeValue(ctx, nt_proto);
        return obj;
    }
    return webidlThrowTypeError(ctx, "Failed to construct 'EventTarget': Please use the 'new' operator.");
}

fn resolveEventTargetReceiver(ctx: *JSContext, this_val: JSValue): JSValue {
    * = ctx;
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_eventtarget_add_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const target_val = resolveEventTargetReceiver(ctx, this_val);
    defer JS_FreeValue(ctx, target_val);
    if (!isValidEventTargetReceiver(ctx, target_val)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'addEventListener' on 'EventTarget': Illegal invocation");
    }
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'addEventListener' on 'EventTarget': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'addEventListener' on 'EventTarget': 2 arguments required, but only 1 present.");
    }
    const options = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    let capture = false;
    let once = false;
    let has_passive = false;
    let passive = false;

    if (options.tag == JS_TAG_OBJECT) {
        const cv = getPropStr(ctx, options, "capture");
        if (jsIsException(cv)) return jsException();
        capture = jsToBool(ctx, cv);
        JS_FreeValue(ctx, cv);

        const ov = getPropStr(ctx, options, "once");
        if (jsIsException(ov)) return jsException();
        once = jsToBool(ctx, ov);
        JS_FreeValue(ctx, ov);

        const pv = getPropStr(ctx, options, "passive");
        if (jsIsException(pv)) return jsException();
        if (!jsIsUndefined(pv)) {
            has_passive = true;
            passive = jsToBool(ctx, pv);
        }
        JS_FreeValue(ctx, pv);
    } else {
        capture = jsToBool(ctx, options);
    }

    let sig_ok = true;
    const signal = extractListenerSignal(ctx, options, &sig_ok);
    if (!sig_ok) return jsException();
    defer JS_FreeValue(ctx, signal);

    const type_arg = unsafe { argv[0] };
    const cb_arg = unsafe { argv[1] };
    if (jsIsUndefined(type_arg) || jsIsNull(type_arg) || jsIsNull(cb_arg) || jsIsUndefined(cb_arg)) return jsUndefined();
    if (!isCallableOrObject(ctx, cb_arg)) return jsUndefined();

    if (signal.tag == JS_TAG_OBJECT) {
        const ab = getPropStr(ctx, signal, "aborted");
        const is_ab = jsToBool(ctx, ab);
        JS_FreeValue(ctx, ab);
        if (is_ab) return jsUndefined();
    }

    const core_opt = getCoreState(ctx);
    if (core_opt == null) return jsUndefined();
    const core = core_opt.?;

    const alloc = std.heap.c_allocator;
    const t_opt = jsValToLowerString(ctx, type_arg, alloc);
    if (t_opt == null) return jsException();
    const t_str = t_opt.?;
    defer freeSlice(alloc, t_str);

    hydrateContentAttrHandler(ctx, core, target_val, t_str);

    if (!has_passive) {
        const is_passive_ev = std.mem.eql(u8, t_str, "touchstart") ||
            std.mem.eql(u8, t_str, "touchmove") ||
            std.mem.eql(u8, t_str, "wheel") ||
            std.mem.eql(u8, t_str, "mousewheel");
        let is_passive_target = isGlobalOrWindow(ctx, target_val);
        if (!is_passive_target) {
            const global = JS_GetGlobalObject(ctx);
            const doc = getPropStr(ctx, global, "document");
            if (doc.tag == JS_TAG_OBJECT) {
                if (jsSameObj(target_val, doc)) {
                    is_passive_target = true;
                } else {
                    const doc_el = getPropStr(ctx, doc, "documentElement");
                    if (doc_el.tag == JS_TAG_OBJECT && jsSameObj(target_val, doc_el)) is_passive_target = true;
                    JS_FreeValue(ctx, doc_el);
                    if (!is_passive_target) {
                        const body = getPropStr(ctx, doc, "body");
                        if (body.tag == JS_TAG_OBJECT && jsSameObj(target_val, body)) is_passive_target = true;
                        JS_FreeValue(ctx, body);
                    }
                }
            }
            JS_FreeValue(ctx, doc);
            JS_FreeValue(ctx, global);
        }
        passive = is_passive_ev && is_passive_target;
    }

    const map_opt = getListenersMap(ctx, core, target_val, true);
    if (map_opt == null) return jsUndefined();
    const bucket_opt = findOrCreateBucket(map_opt.?, t_str, true);
    if (bucket_opt == null) return jsUndefined();
    let bucket = bucket_opt.?;

    let i: usize = 0;
    while (i < bucket.entries.items.len) : (i += 1) {
        const e = bucket.entries.items[i];
        if (!e.removed && jsSameObj(e.callback, cb_arg) && e.capture == capture) {
            return jsUndefined();
        }
    }

    let incumbent_win = jsUndefined();
    const global_inc = JS_GetGlobalObject(ctx);
    const stk_inc = getPropStr(ctx, global_inc, "__capsurf_active_window_stack");
    if (JS_IsArray(stk_inc)) {
        const slen_inc = getArrayLength(ctx, stk_inc);
        if (slen_inc > 0) {
            const top_inc = JS_GetPropertyUint32(ctx, stk_inc, slen_inc - 1);
            if (top_inc.tag == JS_TAG_OBJECT) {
                incumbent_win = top_inc;
            } else {
                JS_FreeValue(ctx, top_inc);
            }
        }
    }
    JS_FreeValue(ctx, stk_inc);
    JS_FreeValue(ctx, global_inc);

    let entry = ListenerEntry{
        callback: JS_DupValue(ctx, cb_arg),
        capture: capture,
        once: once,
        passive: passive,
        removed: false,
        signal: jsUndefined(),
        on_abort: jsUndefined(),
        incumbent_win: incumbent_win,
        id: core.next_listener_id,
    };
    core.next_listener_id += 1;

    if (signal.tag == JS_TAG_OBJECT) {
        const sig_add = getPropStr(ctx, signal, "addEventListener");
        if (JS_IsFunction(ctx, sig_add)) {
            let fdata: [3]JSValue = [target_val, type_arg, cb_arg];
            const magic: i32 = if (capture) 1 else 0;
            const on_abort = unsafe { JS_NewCFunctionData2(ctx, qjs_listener_on_abort_cb, "onAbort", 0, magic, 3, @ptrCast(&fdata[0])) };
            if (!jsIsException(on_abort)) {
                const ab_str = newJsStr(ctx, "abort");
                const once_obj = JS_NewObject(ctx);
                unsafe { * = JS_SetPropertyStr(ctx, once_obj, "once", jsTrue()); }
                let sargs: [3]JSValue = [ab_str, on_abort, once_obj];
                const sr = unsafe { JS_Call(ctx, sig_add, signal, 3, @ptrCast(&sargs[0])) };
                if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
                JS_FreeValue(ctx, ab_str);
                JS_FreeValue(ctx, once_obj);
                entry.signal = JS_DupValue(ctx, signal);
                entry.on_abort = on_abort;
            } else {
                clearPendingException(ctx);
            }
        }
        JS_FreeValue(ctx, sig_add);
    }

    bucket.entries.push(entry) catch {
        detachAbortFromEntry(ctx, &entry);
        JS_FreeValue(ctx, entry.callback);
        JS_FreeValue(ctx, entry.incumbent_win);
    };
    return jsUndefined();
}

@c fn qjs_eventtarget_remove_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const target_val = resolveEventTargetReceiver(ctx, this_val);
    defer JS_FreeValue(ctx, target_val);
    if (!isValidEventTargetReceiver(ctx, target_val)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'removeEventListener' on 'EventTarget': Illegal invocation");
    }
    if (argc < 2) {
        if (argc <= 0) {
            return webidlThrowTypeError(ctx, "Failed to execute 'removeEventListener' on 'EventTarget': 2 arguments required, but only 0 present.");
        }
        return webidlThrowTypeError(ctx, "Failed to execute 'removeEventListener' on 'EventTarget': 2 arguments required, but only 1 present.");
    }
    const options = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    let capture = false;
    if (options.tag == JS_TAG_OBJECT) {
        const cv = getPropStr(ctx, options, "capture");
        if (jsIsException(cv)) return jsException();
        capture = jsToBool(ctx, cv);
        JS_FreeValue(ctx, cv);
    } else {
        capture = jsToBool(ctx, options);
    }

    const type_arg = unsafe { argv[0] };
    const cb_arg = unsafe { argv[1] };
    if (!jsToBool(ctx, type_arg) || jsIsNull(cb_arg) || jsIsUndefined(cb_arg)) return jsUndefined();
    if (!isCallableOrObject(ctx, cb_arg)) return jsUndefined();

    const core_opt = getCoreState(ctx);
    if (core_opt == null) return jsUndefined();
    const core = core_opt.?;

    const alloc = std.heap.c_allocator;
    const t_opt = jsValToLowerString(ctx, type_arg, alloc);
    if (t_opt == null) return jsException();
    const t_str = t_opt.?;
    defer freeSlice(alloc, t_str);

    hydrateContentAttrHandler(ctx, core, target_val, t_str);

    const map_opt = getListenersMap(ctx, core, target_val, false);
    if (map_opt == null) return jsUndefined();
    const bucket_opt = findOrCreateBucket(map_opt.?, t_str, false);
    if (bucket_opt == null) return jsUndefined();
    let bucket = bucket_opt.?;

    let i: usize = 0;
    while (i < bucket.entries.items.len) : (i += 1) {
        const e = bucket.entries.items[i];
        if (jsSameObj(e.callback, cb_arg) && e.capture == capture) {
            detachAbortFromEntry(ctx, &bucket.entries.items[i]);
            bucket.entries.items[i].removed = true;
            const removed = bucket.entries.orderedRemove(i).?;
            JS_FreeValue(ctx, removed.callback);
            JS_FreeValue(ctx, removed.incumbent_win);
            return jsUndefined();
        }
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Activation Behavior Helpers
// ---------------------------------------------------------------------------

fn isElementDisabledForActivation(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT) return false;
    const dis = getPropStr(ctx, el, "disabled");
    const is_dis = jsSameObj(dis, jsTrue());
    JS_FreeValue(ctx, dis);
    if (is_dis) return true;
    const has_attr = getPropStr(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, has_attr);
    if (JS_IsFunction(ctx, has_attr)) {
        const d_str = newJsStr(ctx, "disabled");
        let args: [1]JSValue = [d_str];
        const res = unsafe { JS_Call(ctx, has_attr, el, 1, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, d_str);
        if (!jsIsException(res)) {
            const b = jsToBool(ctx, res);
            JS_FreeValue(ctx, res);
            return b;
        }
        clearPendingException(ctx);
    }
    return false;
}

fn getAnchorHref(ctx: *JSContext, el: JSValue): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    const get_attr = getPropStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, get_attr);
    if (!JS_IsFunction(ctx, get_attr)) return jsNull();
    const href_str = newJsStr(ctx, "href");
    let args: [1]JSValue = [href_str];
    const raw = unsafe { JS_Call(ctx, get_attr, el, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, href_str);
    if (!jsIsException(raw) && !jsIsNull(raw) && !jsIsUndefined(raw)) return raw;
    if (jsIsException(raw)) clearPendingException(ctx) else JS_FreeValue(ctx, raw);

    const ns = getPropStr(ctx, el, "namespaceURI");
    let is_svg = false;
    if (ns.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const p = JS_ToCStringLen2(ctx, &len, ns, 0);
        if (p != null) {
            is_svg = std.mem.eql(u8, unsafe { p.?[0..len] }, "http://www.w3.org/2000/svg");
            JS_FreeCString(ctx, p);
        }
    }
    JS_FreeValue(ctx, ns);
    if (is_svg) {
        const xhref = newJsStr(ctx, "xlink:href");
        let xargs: [1]JSValue = [xhref];
        const xres = unsafe { JS_Call(ctx, get_attr, el, 1, @ptrCast(&xargs[0])) };
        JS_FreeValue(ctx, xhref);
        if (!jsIsException(xres) && !jsIsNull(xres) && !jsIsUndefined(xres)) return xres;
        if (jsIsException(xres)) clearPendingException(ctx) else JS_FreeValue(ctx, xres);

        const get_attr_ns = getPropStr(ctx, el, "getAttributeNS");
        defer JS_FreeValue(ctx, get_attr_ns);
        if (JS_IsFunction(ctx, get_attr_ns)) {
            const xns = newJsStr(ctx, "http://www.w3.org/1999/xlink");
            const xlocal = newJsStr(ctx, "href");
            let ns_args: [2]JSValue = [xns, xlocal];
            const ns_res = unsafe { JS_Call(ctx, get_attr_ns, el, 2, @ptrCast(&ns_args[0])) };
            JS_FreeValue(ctx, xns);
            JS_FreeValue(ctx, xlocal);
            if (!jsIsException(ns_res)) return ns_res;
            clearPendingException(ctx);
        }
    }
    return jsNull();
}

fn getElementTagLower(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    const ln = getPropStr(ctx, el, "localName");
    if (jsToBool(ctx, ln)) {
        const res = jsValToLowerString(ctx, ln, alloc);
        JS_FreeValue(ctx, ln);
        return res;
    }
    JS_FreeValue(ctx, ln);
    const tn = getPropStr(ctx, el, "tagName");
    if (jsToBool(ctx, tn)) {
        const res = jsValToLowerString(ctx, tn, alloc);
        JS_FreeValue(ctx, tn);
        return res;
    }
    JS_FreeValue(ctx, tn);
    return null;
}

fn isFirstSummaryOfDetails(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT) return false;
    const alloc = std.heap.c_allocator;
    const tag_opt = getElementTagLower(ctx, el, alloc);
    if (tag_opt == null) return false;
    const is_sum = std.mem.eql(u8, tag_opt.?, "summary");
    freeSlice(alloc, tag_opt.?);
    if (!is_sum) return false;

    let parent = getPropStr(ctx, el, "parentElement");
    if (parent.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, parent);
        parent = getPropStr(ctx, el, "parentNode");
    }
    defer JS_FreeValue(ctx, parent);
    if (parent.tag != JS_TAG_OBJECT) return false;

    const ptag_opt = getElementTagLower(ctx, parent, alloc);
    if (ptag_opt == null) return false;
    const is_det = std.mem.eql(u8, ptag_opt.?, "details");
    freeSlice(alloc, ptag_opt.?);
    if (!is_det) return false;

    let kids = getPropStr(ctx, parent, "_children");
    if (!JS_IsArray(kids)) {
        JS_FreeValue(ctx, kids);
        kids = getPropStr(ctx, parent, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    const klen = getArrayLength(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (k.tag == JS_TAG_OBJECT) {
            const knt = getPropStr(ctx, k, "nodeType");
            let nt: i32 = 0;
            const ok_nt = JS_ToInt32(ctx, &nt, knt) == 0;
            JS_FreeValue(ctx, knt);
            if (!ok_nt) clearPendingException(ctx);
            if (ok_nt && nt == 1) {
                if (kt := getElementTagLower(ctx, k, alloc)) {
                    const eq_sum = std.mem.eql(u8, kt, "summary");
                    freeSlice(alloc, kt);
                    if (eq_sum) {
                        const eq_el = jsSameObj(k, el);
                        JS_FreeValue(ctx, k);
                        return eq_el;
                    }
                }
            }
        }
        JS_FreeValue(ctx, k);
    }
    return false;
}

fn findActivationTarget(ctx: *JSContext, path: JSValue, is_bubbles: bool, target: JSValue): ActivationInfo {
    let info = ActivationInfo{ node: jsNull(), kind: 0, control: jsNull() };
    const plen = getArrayLength(ctx, path);
    if (plen == 0) return info;
    const max_idx: u32 = if (is_bubbles) plen - 1 else 0;
    const alloc = std.heap.c_allocator;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let saw_interactive = false;
    let i: u32 = 0;
    while (i <= max_idx) : (i += 1) {
        const node = JS_GetPropertyUint32(ctx, path, i);
        if (node.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, node);
            continue;
        }
        const nt_val = getPropStr(ctx, node, "nodeType");
        let nt: i32 = 0;
        const ok_nt = JS_ToInt32(ctx, &nt, nt_val) == 0;
        JS_FreeValue(ctx, nt_val);
        if (!ok_nt) clearPendingException(ctx);
        if (!ok_nt || nt != 1) {
            JS_FreeValue(ctx, node);
            continue;
        }
        const tag_opt = getElementTagLower(ctx, node, alloc);
        if (tag_opt == null) {
            JS_FreeValue(ctx, node);
            continue;
        }
        const tag = tag_opt.?;
        defer freeSlice(alloc, tag);

        if (std.mem.eql(u8, tag, "input")) {
            let itype_str: []u8 = "";
            const get_attr = getPropStr(ctx, node, "getAttribute");
            if (JS_IsFunction(ctx, get_attr)) {
                const tname = newJsStr(ctx, "type");
                let aargs: [1]JSValue = [tname];
                const av = unsafe { JS_Call(ctx, get_attr, node, 1, @ptrCast(&aargs[0])) };
                JS_FreeValue(ctx, tname);
                if (!jsIsException(av) && jsToBool(ctx, av)) {
                    if (v := jsValToLowerString(ctx, av, alloc)) { itype_str = v; }
                } else if (jsIsException(av)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, av);
            }
            JS_FreeValue(ctx, get_attr);
            if (itype_str.len == 0) {
                const tv = getPropStr(ctx, node, "type");
                if (jsToBool(ctx, tv)) {
                    if (v := jsValToLowerString(ctx, tv, alloc)) { itype_str = v; }
                }
                JS_FreeValue(ctx, tv);
            }
            defer freeSlice(alloc, itype_str);
            const effective_type = if (itype_str.len > 0) itype_str else "text";

            if (std.mem.eql(u8, effective_type, "checkbox")) {
                info.node = node;
                info.kind = 1;
                return info;
            }
            if (std.mem.eql(u8, effective_type, "radio")) {
                info.node = node;
                info.kind = 2;
                return info;
            }
            const is_sub = getPropStr(ctx, global, "isSubmitOrResetButton");
            let sub_ok = false;
            if (JS_IsFunction(ctx, is_sub)) {
                let sargs: [1]JSValue = [node];
                const sr = unsafe { JS_Call(ctx, is_sub, global, 1, @ptrCast(&sargs[0])) };
                if (!jsIsException(sr)) sub_ok = jsToBool(ctx, sr) else clearPendingException(ctx);
                JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, is_sub);
            if (sub_ok) {
                info.node = node;
                info.kind = 3;
                return info;
            }
            if (std.mem.eql(u8, effective_type, "file") && !isElementDisabledForActivation(ctx, node)) {
                info.node = node;
                info.kind = 4;
                return info;
            }
            if (!std.mem.eql(u8, effective_type, "hidden")) saw_interactive = true;
        } else if (std.mem.eql(u8, tag, "button")) {
            const is_sub = getPropStr(ctx, global, "isSubmitOrResetButton");
            let sub_ok = false;
            if (JS_IsFunction(ctx, is_sub)) {
                let sargs: [1]JSValue = [node];
                const sr = unsafe { JS_Call(ctx, is_sub, global, 1, @ptrCast(&sargs[0])) };
                if (!jsIsException(sr)) sub_ok = jsToBool(ctx, sr) else clearPendingException(ctx);
                JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, is_sub);
            if (sub_ok) {
                info.node = node;
                info.kind = 3;
                return info;
            }
            saw_interactive = true;
        } else if (std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "area")) {
            const href = getAnchorHref(ctx, node);
            const has_href = !jsIsNull(href) && !jsIsUndefined(href) && jsToBool(ctx, href);
            JS_FreeValue(ctx, href);
            if (has_href) {
                info.node = node;
                info.kind = 5;
                return info;
            }
        } else if (std.mem.eql(u8, tag, "summary")) {
            if (isFirstSummaryOfDetails(ctx, node)) {
                info.node = node;
                info.kind = 6;
                return info;
            }
        } else if (std.mem.eql(u8, tag, "label")) {
            if (!saw_interactive) {
                const upg = getPropStr(ctx, global, "__capsurf_upgradeElement");
                if (JS_IsFunction(ctx, upg)) {
                    let uargs: [1]JSValue = [node];
                    const ur = unsafe { JS_Call(ctx, upg, global, 1, @ptrCast(&uargs[0])) };
                    if (jsIsException(ur)) clearPendingException(ctx) else JS_FreeValue(ctx, ur);
                }
                const ctrl = getPropStr(ctx, node, "control");
                if (ctrl.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, upg)) {
                    let cargs: [1]JSValue = [ctrl];
                    const cr = unsafe { JS_Call(ctx, upg, global, 1, @ptrCast(&cargs[0])) };
                    if (jsIsException(cr)) clearPendingException(ctx) else JS_FreeValue(ctx, cr);
                }
                JS_FreeValue(ctx, upg);
                if (ctrl.tag == JS_TAG_OBJECT && !jsSameObj(ctrl, target)) {
                    let ctrl_contains = false;
                    const contains_fn = getPropStr(ctx, ctrl, "contains");
                    if (JS_IsFunction(ctx, contains_fn)) {
                        let targs: [1]JSValue = [target];
                        const cr = unsafe { JS_Call(ctx, contains_fn, ctrl, 1, @ptrCast(&targs[0])) };
                        if (!jsIsException(cr)) ctrl_contains = jsToBool(ctx, cr) else clearPendingException(ctx);
                        JS_FreeValue(ctx, cr);
                    }
                    JS_FreeValue(ctx, contains_fn);
                    if (!ctrl_contains && !isElementDisabledForActivation(ctx, ctrl)) {
                        info.node = node;
                        info.kind = 7;
                        info.control = ctrl;
                        return info;
                    }
                }
                JS_FreeValue(ctx, ctrl);
                saw_interactive = true;
            } else {
                // Label's activation behavior for interactive descendants is a no-op,
                // which still claims the single activation target so ancestors don't activate.
                info.node = node;
                info.kind = 9;
                return info;
            }
        } else if (std.mem.eql(u8, tag, "select")) {
            if (!isElementDisabledForActivation(ctx, node)) {
                info.node = node;
                info.kind = 8;
                return info;
            }
            saw_interactive = true;
        } else if (std.mem.eql(u8, tag, "textarea") ||
            std.mem.eql(u8, tag, "details") ||
            std.mem.eql(u8, tag, "embed") ||
            std.mem.eql(u8, tag, "iframe")) {
            saw_interactive = true;
        }
        JS_FreeValue(ctx, node);
    }
    return info;
}

// ---------------------------------------------------------------------------
// Core Dispatch Engine (internalDispatch)
// ---------------------------------------------------------------------------

fn isWindowBodyHandlerProp(prop_name: []const u8): bool {
    return std.mem.eql(u8, prop_name, "onafterprint") ||
        std.mem.eql(u8, prop_name, "onbeforeprint") ||
        std.mem.eql(u8, prop_name, "onbeforeunload") ||
        std.mem.eql(u8, prop_name, "onblur") ||
        std.mem.eql(u8, prop_name, "onerror") ||
        std.mem.eql(u8, prop_name, "onfocus") ||
        std.mem.eql(u8, prop_name, "onhashchange") ||
        std.mem.eql(u8, prop_name, "onlanguagechange") ||
        std.mem.eql(u8, prop_name, "onload") ||
        std.mem.eql(u8, prop_name, "onmessage") ||
        std.mem.eql(u8, prop_name, "onmessageerror") ||
        std.mem.eql(u8, prop_name, "onoffline") ||
        std.mem.eql(u8, prop_name, "ononline") ||
        std.mem.eql(u8, prop_name, "onpagehide") ||
        std.mem.eql(u8, prop_name, "onpagereveal") ||
        std.mem.eql(u8, prop_name, "onpageshow") ||
        std.mem.eql(u8, prop_name, "onpageswap") ||
        std.mem.eql(u8, prop_name, "onpopstate") ||
        std.mem.eql(u8, prop_name, "onrejectionhandled") ||
        std.mem.eql(u8, prop_name, "onresize") ||
        std.mem.eql(u8, prop_name, "onscroll") ||
        std.mem.eql(u8, prop_name, "onstorage") ||
        std.mem.eql(u8, prop_name, "onunhandledrejection") ||
        std.mem.eql(u8, prop_name, "onunload");
}

fn isEventStopped(ctx: *JSContext, ev_state: (*EventState)?, event: JSValue): bool {
    if (s := ev_state) return s.stop_propagation;
    const v = getPropStr(ctx, event, "_stopped");
    const b = jsToBool(ctx, v);
    JS_FreeValue(ctx, v);
    return b;
}

fn isEventImmediateStopped(ctx: *JSContext, ev_state: (*EventState)?, event: JSValue): bool {
    if (s := ev_state) return s.stop_immediate_propagation;
    const v = getPropStr(ctx, event, "_immediateStopped");
    const b = jsToBool(ctx, v);
    JS_FreeValue(ctx, v);
    return b;
}

fn setRetargetedRelated(ctx: *JSContext, event: JSValue, ev_state: (*EventState)?, val: JSValue) {
    if (s := ev_state) {
        JS_FreeValue(ctx, s.related_target);
        s.related_target = JS_DupValue(ctx, val);
        s.has_retargeted_related = true;
    }
    * = unsafe { JS_DefinePropertyValueStr(ctx, event, "__capsurf_hasRetargetedRelated", jsTrue(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, event, "__capsurf_retargetedRelatedTarget", JS_DupValue(ctx, val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
}

fn invokePhaseEntry(
    ctx: *JSContext,
    core: *EventsCoreState,
    event: JSValue,
    ev_state: (*EventState)?,
    event_target: JSValue,
    orig_related: JSValue,
    event_type: []const u8,
    lookup_type: []const u8,
    entry: JSValue,
    phase: i32,
    entry_in_shadow: bool,
) {
    const retargeted = retargetEventTarget(ctx, event_target, entry);
    defer JS_FreeValue(ctx, retargeted);
    const retargeted_related = if (jsToBool(ctx, orig_related)) retargetEventTarget(ctx, orig_related, entry) else jsNull();
    defer JS_FreeValue(ctx, retargeted_related);
    const eff_phase = if (jsSameObj(entry, retargeted)) PHASE_AT_TARGET else phase;

    if (s := ev_state) {
        JS_FreeValue(ctx, s.target);
        s.target = JS_DupValue(ctx, retargeted);
        JS_FreeValue(ctx, s.current_target);
        s.current_target = JS_DupValue(ctx, entry);
        s.event_phase = eff_phase;
        if (jsToBool(ctx, orig_related)) {
            setRetargetedRelated(ctx, event, ev_state, retargeted_related);
        }
    } else {
        unsafe {
            * = JS_SetPropertyStr(ctx, event, "target", JS_DupValue(ctx, retargeted));
            * = JS_SetPropertyStr(ctx, event, "currentTarget", JS_DupValue(ctx, entry));
            * = JS_SetPropertyStr(ctx, event, "eventPhase", jsInt(eff_phase));
        }
    }
    if (isTouchEventObject(ctx, event)) {
        retargetTouchEventLists(ctx, event, entry, false, retargetEventTarget);
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    if (phase == PHASE_AT_TARGET && isGlobalOrWindow(ctx, entry) && std.mem.eql(u8, event_type, "load")) {
        const pending = getPropStr(ctx, global, "__capsurf_bodyOnloadPending");
        const is_pending = jsToBool(ctx, pending);
        JS_FreeValue(ctx, pending);
        if (is_pending) {
            * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_bodyOnloadPending", jsFalse()) };
            const body_onload = getPropStr(ctx, entry, "onload");
            if (JS_IsFunction(ctx, body_onload)) {
                * = unsafe { JS_SetPropertyStr(ctx, event, "_handledByOnProp", jsTrue()) };
                let bargs: [1]JSValue = [event];
                const br = unsafe { JS_Call(ctx, body_onload, entry, 1, @ptrCast(&bargs[0])) };
                if (jsIsException(br)) {
                    const exc = JS_GetException(ctx);
                    reportListenerError(ctx, core, exc, jsUndefined());
                    JS_FreeValue(ctx, exc);
                } else {
                    JS_FreeValue(ctx, br);
                }
            }
            JS_FreeValue(ctx, body_onload);
        }
    }

    const alloc = std.heap.c_allocator;
    if (map := getListenersMap(ctx, core, entry, false)) {
        if (bucket := findOrCreateBucket(map, lookup_type, false)) {
            if (bucket.entries.items.len > 0) {
                const pass_count: usize = if (phase == PHASE_AT_TARGET) 2 else 1;
                let pi: usize = 0;
                while (pi < pass_count) : (pi += 1) {
                    const want_cap = if (phase == PHASE_AT_TARGET) (pi == 0) else false;
                    const check_cap = (phase == PHASE_AT_TARGET);

                    // Snapshot entries (dup callbacks) so mutations during dispatch are safe
                    let snap = unsafe { alloc.alloc(ListenerEntry, bucket.entries.items.len) } catch break;
                    let si: usize = 0;
                    while (si < bucket.entries.items.len) : (si += 1) {
                        snap[si] = bucket.entries.items[si];
                        snap[si].callback = JS_DupValue(ctx, snap[si].callback);
                        snap[si].signal = JS_DupValue(ctx, snap[si].signal);
                        snap[si].on_abort = JS_DupValue(ctx, snap[si].on_abort);
                        snap[si].incumbent_win = JS_DupValue(ctx, snap[si].incumbent_win);
                    }
                    defer {
                        let di: usize = 0;
                        while (di < snap.len) : (di += 1) {
                            JS_FreeValue(ctx, snap[di].callback);
                            JS_FreeValue(ctx, snap[di].signal);
                            JS_FreeValue(ctx, snap[di].on_abort);
                            JS_FreeValue(ctx, snap[di].incumbent_win);
                        }
                        unsafe { alloc.free(snap); }
                    }

                    let ei: usize = 0;
                    while (ei < snap.len) : (ei += 1) {
                        if (isEventImmediateStopped(ctx, ev_state, event)) return;
                        const item = snap[ei];
                        if (item.removed) continue;
                        if (phase == PHASE_CAPTURING && !item.capture) continue;
                        if (phase == PHASE_BUBBLING && item.capture) continue;
                        if (check_cap && item.capture != want_cap) continue;

                        // Re-check live listener list in case an earlier listener removed/aborted this entry
                        let still_live = false;
                        if (live_map := getListenersMap(ctx, core, entry, false)) {
                            if (live_bucket := findOrCreateBucket(live_map, lookup_type, false)) {
                                let li: usize = 0;
                                while (li < live_bucket.entries.items.len) : (li += 1) {
                                    const le = live_bucket.entries.items[li];
                                    if (le.id == item.id && !le.removed) {
                                        still_live = true;
                                        break;
                                    }
                                }
                            }
                        }
                        if (!still_live) continue;

                        if (item.once) {
                            const rem_fn = getPropStr(ctx, entry, "removeEventListener");
                            if (JS_IsFunction(ctx, rem_fn)) {
                                const lt_js = newJsStr(ctx, lookup_type);
                                let rargs: [3]JSValue = [lt_js, item.callback, jsBool(item.capture)];
                                const rr = unsafe { JS_Call(ctx, rem_fn, entry, 3, @ptrCast(&rargs[0])) };
                                if (jsIsException(rr)) clearPendingException(ctx) else JS_FreeValue(ctx, rr);
                                JS_FreeValue(ctx, lt_js);
                            }
                            JS_FreeValue(ctx, rem_fn);
                        }

                        const prev_passive = if (s := ev_state) s.in_passive_listener else false;
                        if (s := ev_state) s.in_passive_listener = item.passive;

                        const cb_realm = getCallbackRealmNative(ctx, item.callback);
                        if (!std.mem.eql(u8, lookup_type, "unload") &&
                            !std.mem.eql(u8, lookup_type, "pagehide") &&
                            !std.mem.eql(u8, lookup_type, "beforeunload")) {
                            let skip_detached = isWindowDetachedNative(ctx, global, cb_realm);
                            if (!skip_detached && isGlobalOrWindow(ctx, cb_realm)) {
                                const stk = getPropStr(ctx, global, "__capsurf_active_window_stack");
                                if (stk.tag == JS_TAG_OBJECT) {
                                    const slen = getArrayLength(ctx, stk);
                                    if (slen > 0) {
                                        const top_w = JS_GetPropertyUint32(ctx, stk, slen - 1);
                                        if (isWindowDetachedNative(ctx, global, top_w)) skip_detached = true;
                                        JS_FreeValue(ctx, top_w);
                                    }
                                }
                                JS_FreeValue(ctx, stk);
                            }
                            if (skip_detached) {
                                if (s := ev_state) s.in_passive_listener = prev_passive;
                                JS_FreeValue(ctx, cb_realm);
                                continue;
                            }
                        }
                        const saved_realm_ev = if (isGlobalOrWindow(ctx, cb_realm)) getGlobalCurrentEvent(ctx, core) else getPropStr(ctx, cb_realm, "event");
                        if (isGlobalOrWindow(ctx, cb_realm)) {
                            setGlobalCurrentEvent(ctx, core, if (entry_in_shadow) jsUndefined() else event);
                        } else if (cb_realm.tag == JS_TAG_OBJECT) {
                            * = unsafe { JS_SetPropertyStr(ctx, cb_realm, "event", if (entry_in_shadow) jsUndefined() else JS_DupValue(ctx, event)) };
                        }

                        let inc_stk = jsUndefined();
                        let inc_pushed = false;
                        if (item.incumbent_win.tag == JS_TAG_OBJECT) {
                            inc_stk = getPropStr(ctx, global, "__capsurf_active_window_stack");
                            if (JS_IsArray(inc_stk)) {
                                const push_fn = getPropStr(ctx, inc_stk, "push");
                                if (JS_IsFunction(ctx, push_fn)) {
                                    let pargs: [1]JSValue = [item.incumbent_win];
                                    const pr = unsafe { JS_Call(ctx, push_fn, inc_stk, 1, @ptrCast(&pargs[0])) };
                                    if (jsIsException(pr)) clearPendingException(ctx) else {
                                        JS_FreeValue(ctx, pr);
                                        inc_pushed = true;
                                    }
                                }
                                JS_FreeValue(ctx, push_fn);
                            }
                        }

                        if (JS_IsFunction(ctx, item.callback)) {
                            let cargs: [1]JSValue = [event];
                            const cr = unsafe { JS_Call(ctx, item.callback, entry, 1, @ptrCast(&cargs[0])) };
                            if (jsIsException(cr)) {
                                const exc = JS_GetException(ctx);
                                reportListenerError(ctx, core, exc, item.callback);
                                JS_FreeValue(ctx, exc);
                            } else {
                                JS_FreeValue(ctx, cr);
                            }
                        } else if (item.callback.tag == JS_TAG_OBJECT) {
                            const handle_fn = getPropStr(ctx, item.callback, "handleEvent");
                            if (jsIsException(handle_fn)) {
                                const exc = JS_GetException(ctx);
                                reportListenerError(ctx, core, exc, item.callback);
                                JS_FreeValue(ctx, exc);
                            } else if (!JS_IsFunction(ctx, handle_fn)) {
                                JS_FreeValue(ctx, handle_fn);
                                let r_te = getPropStr(ctx, cb_realm, "TypeError");
                                if (!JS_IsFunction(ctx, r_te)) {
                                    JS_FreeValue(ctx, r_te);
                                    r_te = getPropStr(ctx, global, "TypeError");
                                }
                                if (JS_IsFunction(ctx, r_te)) {
                                    const msg_js = newJsStr(ctx, "Failed to execute 'handleEvent' on 'EventListener': The callback provided as parameter 2 is not a function.");
                                    let targs: [1]JSValue = [msg_js];
                                    const err_obj = unsafe { JS_CallConstructor(ctx, r_te, 1, @ptrCast(&targs[0])) };
                                    JS_FreeValue(ctx, msg_js);
                                    if (!jsIsException(err_obj)) {
                                        reportListenerError(ctx, core, err_obj, item.callback);
                                        JS_FreeValue(ctx, err_obj);
                                    } else {
                                        clearPendingException(ctx);
                                    }
                                }
                                JS_FreeValue(ctx, r_te);
                            } else {
                                let hargs: [1]JSValue = [event];
                                const hr = unsafe { JS_Call(ctx, handle_fn, item.callback, 1, @ptrCast(&hargs[0])) };
                                JS_FreeValue(ctx, handle_fn);
                                if (jsIsException(hr)) {
                                    const exc = JS_GetException(ctx);
                                    reportListenerError(ctx, core, exc, item.callback);
                                    JS_FreeValue(ctx, exc);
                                } else {
                                    JS_FreeValue(ctx, hr);
                                }
                            }
                        }

                        if (inc_pushed) {
                            const pop_fn = getPropStr(ctx, inc_stk, "pop");
                            if (JS_IsFunction(ctx, pop_fn)) {
                                let dummy: [1]JSValue = [jsUndefined()];
                                const pop_r = unsafe { JS_Call(ctx, pop_fn, inc_stk, 0, @ptrCast(&dummy[0])) };
                                if (jsIsException(pop_r)) clearPendingException(ctx) else JS_FreeValue(ctx, pop_r);
                            }
                            JS_FreeValue(ctx, pop_fn);
                        }
                        JS_FreeValue(ctx, inc_stk);

                        if (isGlobalOrWindow(ctx, cb_realm)) {
                            setGlobalCurrentEvent(ctx, core, saved_realm_ev);
                            JS_FreeValue(ctx, saved_realm_ev);
                        } else {
                            if (cb_realm.tag == JS_TAG_OBJECT) {
                                * = unsafe { JS_SetPropertyStr(ctx, cb_realm, "event", saved_realm_ev) };
                            } else {
                                JS_FreeValue(ctx, saved_realm_ev);
                            }
                        }
                        JS_FreeValue(ctx, cb_realm);
                        if (s := ev_state) s.in_passive_listener = prev_passive;
                        if (s := ev_state) {
                            if (s.is_trusted) {
                                let pctx: (*JSContext)? = null;
                                let mt_guard: u32 = 0;
                                while (mt_guard < 1024) : (mt_guard += 1) {
                                    const rc = unsafe { JS_ExecutePendingJob(JS_GetRuntime(ctx), &pctx) };
                                    if (rc <= 0) {
                                        if (rc < 0 && pctx != null) clearPendingException(pctx.?);
                                        break;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    } else if (phase == PHASE_CAPTURING || phase == PHASE_BUBBLING) {
        const inv_fl = getPropStr(ctx, entry, "__capsurf_invokeFrameListeners");
        if (JS_IsFunction(ctx, inv_fl)) {
            let fargs: [2]JSValue = [event, jsInt(phase)];
            const fr = unsafe { JS_Call(ctx, inv_fl, entry, 2, @ptrCast(&fargs[0])) };
            if (jsIsException(fr)) {
                const exc = JS_GetException(ctx);
                reportListenerError(ctx, core, exc, jsUndefined());
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, fr);
            }
        }
        JS_FreeValue(ctx, inv_fl);
    }

    // Inline event handler (e.g. element.onclick, element.onsubmit)
    let has_slot = false;
    if (slots := getHandlerSlotsData(ctx, core, entry, false)) {
        let si: usize = 0;
        while (si < slots.slots.items.len) : (si += 1) {
            if (std.mem.eql(u8, slots.slots.items[si].event_type, event_type)) {
                has_slot = true;
                break;
            }
        }
    }
    const handled_by_on_prop_val = getPropStr(ctx, event, "_handledByOnProp");
    const handled_by_on_prop = jsToBool(ctx, handled_by_on_prop_val);
    JS_FreeValue(ctx, handled_by_on_prop_val);

    if ((phase == PHASE_AT_TARGET || phase == PHASE_BUBBLING) && !handled_by_on_prop && !has_slot) {
        let prop_buf = unsafe { alloc.alloc(u8, 2 + event_type.len) } catch return;
        defer unsafe { alloc.free(prop_buf); }
        prop_buf[0] = 'o';
        prop_buf[1] = 'n';
        @memcpy(prop_buf[2..], event_type);
        let prop_c = unsafe { alloc.alloc(u8, prop_buf.len + 1) } catch return;
        defer unsafe { alloc.free(prop_c); }
        @memcpy(prop_c[0..prop_buf.len], prop_buf);
        prop_c[prop_buf.len] = 0;
        const prop_cptr: [*c]const u8 = unsafe { @ptrCast(prop_c.ptr) };

        const hyd_opt = getHydratedSetData(ctx, core, entry, true);
        const has_own = hasOwnPropStr(ctx, entry, prop_cptr);
        let skip_uncompiled_getter = false;
        if (!has_own) {
            const owner_doc_chk = getPropStr(ctx, entry, "ownerDocument");
            if (owner_doc_chk.tag == JS_TAG_OBJECT) {
                const dv_chk = getPropStr(ctx, owner_doc_chk, "defaultView");
                if (jsIsNull(dv_chk)) {
                    const ga_chk = getPropStr(ctx, entry, "getAttribute");
                    if (JS_IsFunction(ctx, ga_chk)) {
                        const p_js_chk = newJsStr(ctx, prop_buf);
                        let aargs_chk: [1]JSValue = [p_js_chk];
                        const av_chk = unsafe { JS_Call(ctx, ga_chk, entry, 1, @ptrCast(&aargs_chk[0])) };
                        JS_FreeValue(ctx, p_js_chk);
                        if (!jsIsException(av_chk) && av_chk.tag == JS_TAG_STRING) {
                            skip_uncompiled_getter = true;
                        } else if (jsIsException(av_chk)) {
                            clearPendingException(ctx);
                        }
                        JS_FreeValue(ctx, av_chk);
                    }
                    JS_FreeValue(ctx, ga_chk);
                }
                JS_FreeValue(ctx, dv_chk);
            }
            JS_FreeValue(ctx, owner_doc_chk);
        }
        if (hyd_opt != null && !hasHydratedProp(hyd_opt.?, prop_buf)) {
            markHydratedProp(hyd_opt.?, prop_buf);
            const get_attr = getPropStr(ctx, entry, "getAttribute");
            let skip_dv = false;
            const owner_doc = getPropStr(ctx, entry, "ownerDocument");
            if (owner_doc.tag == JS_TAG_OBJECT) {
                const dv = getPropStr(ctx, owner_doc, "defaultView");
                skip_dv = jsIsNull(dv);
                JS_FreeValue(ctx, dv);
            }
            JS_FreeValue(ctx, owner_doc);

            if (!has_own && JS_IsFunction(ctx, get_attr) && !skip_dv && !isTouchEventHandlerProp(prop_buf)) {
                const p_js = newJsStr(ctx, prop_buf);
                let aargs: [1]JSValue = [p_js];
                const av = unsafe { JS_Call(ctx, get_attr, entry, 1, @ptrCast(&aargs[0])) };
                JS_FreeValue(ctx, p_js);
                if (!jsIsException(av) && av.tag == JS_TAG_STRING) {
                    const cur_prop = getPropStr(ctx, entry, prop_cptr);
                    const cur_nullish = jsIsNull(cur_prop) || jsIsUndefined(cur_prop);
                    JS_FreeValue(ctx, cur_prop);
                    if (cur_nullish) {
                        if (body_str := jsValToString(ctx, av, alloc)) {
                            if (body_str.len > 0) {
                                if (checkScriptAttrCspAllowed(ctx, body_str, entry)) {
                                    const fn_val = compileContentHandlerFn(ctx, prop_buf, body_str);
                                    if (!jsIsException(fn_val)) {
                                        * = unsafe { JS_SetPropertyStr(ctx, entry, prop_cptr, fn_val) };
                                    } else {
                                        clearPendingException(ctx);
                                    }
                                }
                            }
                            freeSlice(alloc, body_str);
                        }
                    }
                } else if (jsIsException(av)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, av);
            } else if (!has_own && isGlobalOrWindow(ctx, entry) && isWindowBodyHandlerProp(prop_buf)) {
                const doc = getPropStr(ctx, global, "document");
                if (doc.tag == JS_TAG_OBJECT) {
                    const body = getPropStr(ctx, doc, "body");
                    if (body.tag == JS_TAG_OBJECT && !hasOwnPropStr(ctx, body, prop_cptr)) {
                        const bget = getPropStr(ctx, body, "getAttribute");
                        if (JS_IsFunction(ctx, bget)) {
                            const p_js = newJsStr(ctx, prop_buf);
                            let bargs: [1]JSValue = [p_js];
                            const bav = unsafe { JS_Call(ctx, bget, body, 1, @ptrCast(&bargs[0])) };
                            JS_FreeValue(ctx, p_js);
                            if (!jsIsException(bav) && bav.tag == JS_TAG_STRING) {
                                const cur_prop = getPropStr(ctx, entry, prop_cptr);
                                const cur_nullish = jsIsNull(cur_prop) || jsIsUndefined(cur_prop);
                                JS_FreeValue(ctx, cur_prop);
                                if (cur_nullish) {
                                    if (bstr := jsValToString(ctx, bav, alloc)) {
                                        if (bstr.len > 0) {
                                            if (checkScriptAttrCspAllowed(ctx, bstr, body)) {
                                                const fn_val = compileContentHandlerFn(ctx, prop_buf, bstr);
                                                if (!jsIsException(fn_val)) {
                                                    * = unsafe { JS_SetPropertyStr(ctx, entry, prop_cptr, fn_val) };
                                                } else {
                                                    clearPendingException(ctx);
                                                }
                                            }
                                        }
                                        freeSlice(alloc, bstr);
                                    }
                                }
                            } else if (jsIsException(bav)) {
                                clearPendingException(ctx);
                            }
                            JS_FreeValue(ctx, bav);
                        }
                        JS_FreeValue(ctx, bget);
                    }
                    JS_FreeValue(ctx, body);
                }
                JS_FreeValue(ctx, doc);
            }
            JS_FreeValue(ctx, get_attr);
        }

        const fn_val = if (skip_uncompiled_getter) jsNull() else getPropStr(ctx, entry, prop_cptr);
        defer JS_FreeValue(ctx, fn_val);
        if (JS_IsFunction(ctx, fn_val) && !isEventImmediateStopped(ctx, ev_state, event)) {
            const err_ev_ctor = getPropStr(ctx, global, "ErrorEvent");
            let is_win_onerror = false;
            if (std.mem.eql(u8, prop_buf, "onerror") && JS_IsFunction(ctx, err_ev_ctor) && JS_IsInstanceOf(ctx, event, err_ev_ctor) > 0) {
                if (isGlobalOrWindow(ctx, entry)) {
                    is_win_onerror = true;
                } else {
                    const ew = getPropStr(ctx, entry, "window");
                    if (ew.tag == JS_TAG_OBJECT && jsSameObj(ew, entry)) is_win_onerror = true;
                    JS_FreeValue(ctx, ew);
                }
            }
            JS_FreeValue(ctx, err_ev_ctor);

            const fn_realm = getCallbackRealmNative(ctx, fn_val);
            const saved_fn_ev = if (isGlobalOrWindow(ctx, fn_realm)) getGlobalCurrentEvent(ctx, core) else getPropStr(ctx, fn_realm, "event");
            const preserve_win_event = is_win_onerror && core.error_reporting_depth > 0 && isGlobalOrWindow(ctx, fn_realm);
            if (!preserve_win_event) {
                if (isGlobalOrWindow(ctx, fn_realm)) {
                    setGlobalCurrentEvent(ctx, core, if (entry_in_shadow) jsUndefined() else event);
                } else if (fn_realm.tag == JS_TAG_OBJECT) {
                    * = unsafe { JS_SetPropertyStr(ctx, fn_realm, "event", if (entry_in_shadow) jsUndefined() else JS_DupValue(ctx, event)) };
                }
            }

            if (is_win_onerror) {
                let oargs: [5]JSValue = [
                    getPropStr(ctx, event, "message"),
                    getPropStr(ctx, event, "filename"),
                    getPropStr(ctx, event, "lineno"),
                    getPropStr(ctx, event, "colno"),
                    getPropStr(ctx, event, "error"),
                ];
                const ret = unsafe { JS_Call(ctx, fn_val, entry, 5, @ptrCast(&oargs[0])) };
                let oi: usize = 0;
                while (oi < 5) : (oi += 1) JS_FreeValue(ctx, oargs[oi]);
                if (jsIsException(ret)) {
                    const exc = JS_GetException(ctx);
                    reportListenerError(ctx, core, exc, fn_val);
                    JS_FreeValue(ctx, exc);
                } else {
                    if (jsSameObj(ret, jsTrue())) {
                        const pd = getPropStr(ctx, event, "preventDefault");
                        if (JS_IsFunction(ctx, pd)) {
                            let d: [1]JSValue = [jsUndefined()];
                            const pr = unsafe { JS_Call(ctx, pd, event, 0, @ptrCast(&d[0])) };
                            if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
                        }
                        JS_FreeValue(ctx, pd);
                    }
                    JS_FreeValue(ctx, ret);
                }
            } else {
                let fargs: [1]JSValue = [event];
                const ret = unsafe { JS_Call(ctx, fn_val, entry, 1, @ptrCast(&fargs[0])) };
                if (jsIsException(ret)) {
                    const exc = JS_GetException(ctx);
                    reportListenerError(ctx, core, exc, fn_val);
                    JS_FreeValue(ctx, exc);
                } else {
                    if (std.mem.eql(u8, prop_buf, "onbeforeunload")) {
                        const bu_ctor = getPropStr(ctx, global, "BeforeUnloadEvent");
                        if (JS_IsFunction(ctx, bu_ctor) && JS_IsInstanceOf(ctx, event, bu_ctor) > 0 && !jsIsNull(ret) && !jsIsUndefined(ret)) {
                            const rv = getPropStr(ctx, event, "returnValue");
                            let is_empty = false;
                            if (rv.tag == JS_TAG_STRING) {
                                let len: usize = 0;
                                const p = JS_ToCStringLen2(ctx, &len, rv, 0);
                                if (p != null) { is_empty = (len == 0); JS_FreeCString(ctx, p); }
                            }
                            JS_FreeValue(ctx, rv);
                            if (is_empty) {
                                if (s := jsValToString(ctx, ret, alloc)) {
                                    * = unsafe { JS_SetPropertyStr(ctx, event, "returnValue", newJsStr(ctx, s)) };
                                    freeSlice(alloc, s);
                                }
                            }
                            const pd = getPropStr(ctx, event, "preventDefault");
                            if (JS_IsFunction(ctx, pd)) {
                                let d: [1]JSValue = [jsUndefined()];
                                const pr = unsafe { JS_Call(ctx, pd, event, 0, @ptrCast(&d[0])) };
                                if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
                            }
                            JS_FreeValue(ctx, pd);
                        }
                        JS_FreeValue(ctx, bu_ctor);
                    } else if (jsSameObj(ret, jsFalse())) {
                        const pd = getPropStr(ctx, event, "preventDefault");
                        if (JS_IsFunction(ctx, pd)) {
                            let d: [1]JSValue = [jsUndefined()];
                            const pr = unsafe { JS_Call(ctx, pd, event, 0, @ptrCast(&d[0])) };
                            if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
                        }
                        JS_FreeValue(ctx, pd);
                    }
                    JS_FreeValue(ctx, ret);
                }
            }

            if (isGlobalOrWindow(ctx, fn_realm)) {
                setGlobalCurrentEvent(ctx, core, saved_fn_ev);
                JS_FreeValue(ctx, saved_fn_ev);
            } else {
                if (fn_realm.tag == JS_TAG_OBJECT) {
                    * = unsafe { JS_SetPropertyStr(ctx, fn_realm, "event", saved_fn_ev) };
                } else {
                    JS_FreeValue(ctx, saved_fn_ev);
                }
            }
            JS_FreeValue(ctx, fn_realm);
        }
    }
}

fn isNamedBrowsingContextTarget(target_name: []const u8): bool {
    if (target_name.len == 0) return false;
    if (std.ascii.eqlIgnoreCase(target_name, "_blank")) return false;
    if (std.ascii.eqlIgnoreCase(target_name, "_self")) return false;
    if (std.ascii.eqlIgnoreCase(target_name, "_parent")) return false;
    if (std.ascii.eqlIgnoreCase(target_name, "_top")) return false;
    return true;
}

fn findNamedIframeInDoc(ctx: *JSContext, doc: JSValue, target_name: []const u8, alloc: std.mem.Allocator): JSValue {
    if (doc.tag != JS_TAG_OBJECT || target_name.len == 0) return jsNull();
    const qsa_fn = getPropStr(ctx, doc, "querySelectorAll");
    if (!JS_IsFunction(ctx, qsa_fn)) {
        JS_FreeValue(ctx, qsa_fn);
        return jsNull();
    }
    defer JS_FreeValue(ctx, qsa_fn);
    const sel_s = newJsStr(ctx, "iframe");
    let q_args: [1]JSValue = [sel_s];
    const frames = unsafe { JS_Call(ctx, qsa_fn, doc, 1, @ptrCast(&q_args[0])) };
    JS_FreeValue(ctx, sel_s);
    if (jsIsException(frames) || frames.tag != JS_TAG_OBJECT) {
        if (jsIsException(frames)) clearPendingException(ctx) else JS_FreeValue(ctx, frames);
        return jsNull();
    }
    defer JS_FreeValue(ctx, frames);
    const lv = getPropStr(ctx, frames, "length");
    let flen: i32 = 0;
    if (JS_ToInt32(ctx, &flen, lv) < 0) clearPendingException(ctx);
    JS_FreeValue(ctx, lv);
    let fi: i32 = 0;
    while (fi < flen) : (fi += 1) {
        const fr = JS_GetPropertyUint32(ctx, frames, @intCast(fi));
        if (fr.tag == JS_TAG_OBJECT) {
            let matched = false;
            const ga_fn = getPropStr(ctx, fr, "getAttribute");
            if (JS_IsFunction(ctx, ga_fn)) {
                const nm_key = newJsStr(ctx, "name");
                let ga_args: [1]JSValue = [nm_key];
                const nm_v = unsafe { JS_Call(ctx, ga_fn, fr, 1, @ptrCast(&ga_args[0])) };
                JS_FreeValue(ctx, nm_key);
                if (jsIsException(nm_v)) {
                    clearPendingException(ctx);
                } else {
                    if (nm_v.tag == JS_TAG_STRING) {
                        if (ns := jsValToString(ctx, nm_v, alloc)) {
                            matched = std.mem.eql(u8, ns, target_name);
                            freeSlice(alloc, ns);
                        }
                    }
                    JS_FreeValue(ctx, nm_v);
                }
            }
            JS_FreeValue(ctx, ga_fn);
            if (!matched) {
                const raw_cw = getPropStr(ctx, fr, "_contentWindow");
                if (raw_cw.tag == JS_TAG_OBJECT) {
                    const wn_v = getPropStr(ctx, raw_cw, "name");
                    if (jsIsException(wn_v)) {
                        clearPendingException(ctx);
                    } else {
                        if (wn_v.tag == JS_TAG_STRING) {
                            if (wns := jsValToString(ctx, wn_v, alloc)) {
                                matched = std.mem.eql(u8, wns, target_name);
                                freeSlice(alloc, wns);
                            }
                        }
                        JS_FreeValue(ctx, wn_v);
                    }
                }
                JS_FreeValue(ctx, raw_cw);
            }
            if (matched) return fr;
        }
        JS_FreeValue(ctx, fr);
    }
    return jsNull();
}

fn findNamedTargetWindow(ctx: *JSContext, global: JSValue, act_el: JSValue, win_ref: JSValue, target_name: []const u8, alloc: std.mem.Allocator): JSValue {
    let target_iframe = jsNull();
    const od = getPropStr(ctx, act_el, "ownerDocument");
    if (od.tag == JS_TAG_OBJECT) {
        target_iframe = findNamedIframeInDoc(ctx, od, target_name, alloc);
    }
    JS_FreeValue(ctx, od);

    if (target_iframe.tag != JS_TAG_OBJECT && win_ref.tag == JS_TAG_OBJECT) {
        JS_FreeValue(ctx, target_iframe);
        const wdoc = getPropStr(ctx, win_ref, "document");
        target_iframe = findNamedIframeInDoc(ctx, wdoc, target_name, alloc);
        JS_FreeValue(ctx, wdoc);
    }
    if (target_iframe.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, target_iframe);
        const gdoc = getPropStr(ctx, global, "document");
        target_iframe = findNamedIframeInDoc(ctx, gdoc, target_name, alloc);
        JS_FreeValue(ctx, gdoc);
    }

    if (target_iframe.tag == JS_TAG_OBJECT) {
        defer JS_FreeValue(ctx, target_iframe);
        let raw_win = getPropStr(ctx, target_iframe, "_contentWindow");
        if (raw_win.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, raw_win);
            raw_win = getPropStr(ctx, target_iframe, "contentWindow");
            if (jsIsException(raw_win)) {
                clearPendingException(ctx);
                raw_win = jsNull();
            }
        }
        if (raw_win.tag == JS_TAG_OBJECT) return raw_win;
        JS_FreeValue(ctx, raw_win);
    } else {
        JS_FreeValue(ctx, target_iframe);
    }

    const named_popups = getPropStr(ctx, global, "__capsurf_named_popups");
    if (named_popups.tag == JS_TAG_OBJECT) {
        const reflect_obj = getPropStr(ctx, global, "Reflect");
        const r_get = getPropStr(ctx, reflect_obj, "get");
        if (JS_IsFunction(ctx, r_get)) {
            const tn_key = newJsStr(ctx, target_name);
            let r_args: [2]JSValue = [named_popups, tn_key];
            const existing = unsafe { JS_Call(ctx, r_get, reflect_obj, 2, @ptrCast(&r_args[0])) };
            JS_FreeValue(ctx, tn_key);
            if (jsIsException(existing)) {
                clearPendingException(ctx);
            } else {
                if (existing.tag == JS_TAG_OBJECT) {
                    const cl_v = getPropStr(ctx, existing, "closed");
                    const is_closed = !jsIsException(cl_v) && jsToBool(ctx, cl_v);
                    if (jsIsException(cl_v)) clearPendingException(ctx) else JS_FreeValue(ctx, cl_v);
                    if (!is_closed) {
                        JS_FreeValue(ctx, r_get);
                        JS_FreeValue(ctx, reflect_obj);
                        JS_FreeValue(ctx, named_popups);
                        return existing;
                    }
                }
                JS_FreeValue(ctx, existing);
            }
        }
        JS_FreeValue(ctx, r_get);
        JS_FreeValue(ctx, reflect_obj);
    }
    JS_FreeValue(ctx, named_popups);
    return jsNull();
}

fn legacyEventName(event_type: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, event_type, "transitionend")) return "webkittransitionend";
    if (std.mem.eql(u8, event_type, "animationend")) return "webkitanimationend";
    if (std.mem.eql(u8, event_type, "animationstart")) return "webkitanimationstart";
    return null;
}

fn internalDispatch(ctx: *JSContext, target: JSValue, event: JSValue, trusted: bool): JSValue {
    if (event.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'dispatchEvent': parameter 1 is not of type 'Event'.");
    }
    const core_opt = getCoreState(ctx);
    if (core_opt == null) return jsFalse();
    let core = core_opt.?;

    const ev_state = getEventState(ctx, event);
    if (s := ev_state) {
        if (!s.initialized) {
            return webidlThrowDOMException(ctx, "The event provided is uninitialized.", "InvalidStateError");
        }
    }
    if (wsHas(ctx, core, core.events_in_flight_ws, event)) {
        return webidlThrowDOMException(ctx, "The event is already being dispatched.", "InvalidStateError");
    }
    wsAdd(ctx, core, core.events_in_flight_ws, event);
    if (s := ev_state) {
        s.is_dispatching = true;
        s.dispatched = true;
    }

    const prev_win_event = getGlobalCurrentEvent(ctx, core);
    let post_path = jsNull();
    let post_orig_related = jsNull();
    let post_final_related = jsUndefined();
    let post_final_target = jsUndefined();
    let post_skip_all = false;
    let post_composed = false;
    let post_target = JS_DupValue(ctx, target);
    let post_target_root = jsNull();
    let post_target_in_shadow = false;
    let post_related_root = jsNull();
    let post_related_in_shadow = false;

    defer {
        wsDelete(ctx, core, core.events_in_flight_ws, event);
        let outermost = JS_DupValue(ctx, post_target);
        if (JS_IsArray(post_path)) {
            const plen = getArrayLength(ctx, post_path);
            if (plen > 0) {
                JS_FreeValue(ctx, outermost);
                outermost = JS_GetPropertyUint32(ctx, post_path, plen - 1);
            }
        }
        const out_root = getNodeRoot(ctx, outermost);
        const clear_target = post_skip_all || (post_target_in_shadow && (jsSameObj(out_root, post_target_root) || !post_composed)) || (post_related_in_shadow && jsSameObj(out_root, post_related_root));
        if (s := ev_state) {
            s.is_dispatching = false;
            s.event_phase = PHASE_NONE;
            JS_FreeValue(ctx, s.current_target);
            s.current_target = jsNull();
            s.stop_propagation = false;
            s.stop_immediate_propagation = false;
            JS_FreeValue(ctx, s.path);
            s.path = jsNull();
            if (clear_target) {
                JS_FreeValue(ctx, s.target);
                s.target = jsNull();
            } else if (!jsIsUndefined(post_final_target)) {
                JS_FreeValue(ctx, s.target);
                s.target = JS_DupValue(ctx, post_final_target);
            } else {
                const rt_tgt = retargetEventTarget(ctx, post_target, outermost);
                JS_FreeValue(ctx, s.target);
                s.target = rt_tgt;
            }
            if (isTouchEventObject(ctx, event)) {
                retargetTouchEventLists(ctx, event, outermost, clear_target, retargetEventTarget);
            }
            if (jsToBool(ctx, post_orig_related)) {
                if (clear_target || (post_related_in_shadow && jsSameObj(out_root, post_related_root))) {
                    setRetargetedRelated(ctx, event, ev_state, jsNull());
                } else if (!jsIsUndefined(post_final_related)) {
                    setRetargetedRelated(ctx, event, ev_state, post_final_related);
                } else {
                    const rt_rel = retargetEventTarget(ctx, post_orig_related, outermost);
                    setRetargetedRelated(ctx, event, ev_state, rt_rel);
                    JS_FreeValue(ctx, rt_rel);
                }
            }
        } else {
            unsafe {
                * = JS_SetPropertyStr(ctx, event, "_isDispatching", jsFalse());
                * = JS_SetPropertyStr(ctx, event, "eventPhase", jsInt(PHASE_NONE));
                * = JS_SetPropertyStr(ctx, event, "currentTarget", jsNull());
            }
            if (clear_target) {
                if (unsafe { JS_SetPropertyStr(ctx, event, "target", jsNull()) } < 0) clearPendingException(ctx);
                if (jsToBool(ctx, post_orig_related)) {
                    setRetargetedRelated(ctx, event, ev_state, jsNull());
                }
            }
        }
        JS_FreeValue(ctx, out_root);
        JS_FreeValue(ctx, outermost);
        JS_FreeValue(ctx, post_path);
        JS_FreeValue(ctx, post_orig_related);
        JS_FreeValue(ctx, post_final_related);
        JS_FreeValue(ctx, post_final_target);
        JS_FreeValue(ctx, post_target);
        JS_FreeValue(ctx, post_target_root);
        JS_FreeValue(ctx, post_related_root);
        setGlobalCurrentEvent(ctx, core, prev_win_event);
        JS_FreeValue(ctx, prev_win_event);
    }

    if (trusted && target.tag == JS_TAG_OBJECT) {
        const canonical = wmGet(ctx, core, core.canonical_ids_wm, target);
        const tid = getPropStr(ctx, target, "_id");
        const tnid = getPropStr(ctx, target, "_nid");
        const same_id = jsSameObj(canonical, tid);
        const same_nid = !jsIsUndefined(tnid) && jsSameObj(canonical, tnid);
        const adopted_sync = !jsIsUndefined(tnid) && jsSameObj(tid, tnid);
        const mismatch = !jsIsUndefined(canonical) && !jsIsUndefined(tid) && !same_id && !same_nid && !adopted_sync;
        if (adopted_sync && !same_id) {
            wmSet(ctx, core, core.canonical_ids_wm, target, tid);
        }
        JS_FreeValue(ctx, canonical);
        JS_FreeValue(ctx, tid);
        JS_FreeValue(ctx, tnid);
        if (mismatch) return webidlThrowTypeError(ctx, "Invalid trusted event target");
    }

    const alloc = std.heap.c_allocator;
    let event_type: []u8 = "";
    if (s := ev_state) {
        event_type = dupeLowerSlice(alloc, s.event_type) ?? return jsException();
    } else {
        let rt_val = getPropStr(ctx, event, "_type");
        if (jsIsUndefined(rt_val)) {
            JS_FreeValue(ctx, rt_val);
            rt_val = getPropStr(ctx, event, "type");
        }
        if (rt_val.tag != JS_TAG_STRING) {
            JS_FreeValue(ctx, rt_val);
            return webidlThrowTypeError(ctx, "Failed to execute 'dispatchEvent': parameter 1 is not of type 'Event'.");
        }
        const et_opt = jsValToLowerString(ctx, rt_val, alloc);
        JS_FreeValue(ctx, rt_val);
        if (et_opt == null) return jsException();
        event_type = et_opt.?;
    }
    defer freeSlice(alloc, event_type);

    let is_bubbles = false;
    let is_composed = false;
    if (s := ev_state) {
        is_bubbles = s.bubbles;
        is_composed = s.composed;
    } else {
        const bv = getPropStr(ctx, event, "bubbles");
        is_bubbles = jsToBool(ctx, bv);
        JS_FreeValue(ctx, bv);
        const cv = getPropStr(ctx, event, "composed");
        is_composed = jsToBool(ctx, cv);
        JS_FreeValue(ctx, cv);
    }
    post_composed = is_composed;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    // Style load dispatch on window load
    if (std.mem.eql(u8, event_type, "load") && isGlobalOrWindow(ctx, target)) {
        const doc = getPropStr(ctx, global, "document");
        if (doc.tag == JS_TAG_OBJECT) {
            const qsa = getPropStr(ctx, doc, "querySelectorAll");
            if (JS_IsFunction(ctx, qsa)) {
                const st_str = newJsStr(ctx, "style");
                let qargs: [1]JSValue = [st_str];
                const styles = unsafe { JS_Call(ctx, qsa, doc, 1, @ptrCast(&qargs[0])) };
                JS_FreeValue(ctx, st_str);
                if (!jsIsException(styles) && styles.tag == JS_TAG_OBJECT) {
                    const slen = getArrayLength(ctx, styles);
                    let si: u32 = 0;
                    while (si < slen) : (si += 1) {
                        const st_el = JS_GetPropertyUint32(ctx, styles, si);
                        if (st_el.tag == JS_TAG_OBJECT) {
                            const sld = getPropStr(ctx, st_el, "_styleLoadDispatched");
                            const already = jsToBool(ctx, sld);
                            JS_FreeValue(ctx, sld);
                            if (!already) {
                                * = unsafe { JS_SetPropertyStr(ctx, st_el, "_styleLoadDispatched", jsTrue()) };
                                const ev_ctor = getNativeEventCtor(ctx, global, "Event");
                                if (JS_IsFunction(ctx, ev_ctor)) {
                                    const lstr = newJsStr(ctx, "load");
                                    const lopts = JS_NewObject(ctx);
                                    unsafe {
                                        * = JS_SetPropertyStr(ctx, lopts, "bubbles", jsFalse());
                                        * = JS_SetPropertyStr(ctx, lopts, "cancelable", jsFalse());
                                    }
                                    let largs: [2]JSValue = [lstr, lopts];
                                    const st_ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&largs[0])) };
                                    JS_FreeValue(ctx, lstr);
                                    JS_FreeValue(ctx, lopts);
                                    if (!jsIsException(st_ev)) {
                                        const r = internalDispatch(ctx, st_el, st_ev, true);
                                        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
                                        JS_FreeValue(ctx, st_ev);
                                    } else {
                                        clearPendingException(ctx);
                                    }
                                }
                                JS_FreeValue(ctx, ev_ctor);
                            }
                        }
                        JS_FreeValue(ctx, st_el);
                    }
                }
                if (jsIsException(styles)) clearPendingException(ctx) else JS_FreeValue(ctx, styles);
            }
            JS_FreeValue(ctx, qsa);
        }
        JS_FreeValue(ctx, doc);
    }

    if (s := ev_state) {
        s.is_trusted = trusted;
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, event, "_isTrusted", jsBool(trusted)) };
    }

    let orig_related = getPropStr(ctx, event, "__capsurf_origRelatedTarget");
    if (jsIsUndefined(orig_related)) {
        JS_FreeValue(ctx, orig_related);
        orig_related = getPropStr(ctx, event, "relatedTarget");
        if (jsIsException(orig_related)) return jsException();
        if (jsToBool(ctx, orig_related)) {
            * = unsafe { JS_DefinePropertyValueStr(ctx, event, "__capsurf_origRelatedTarget", JS_DupValue(ctx, orig_related), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
        }
    }
    post_orig_related = orig_related;

    const ov_tgt = getPropStr(ctx, event, "_overrideTarget");
    const event_target = if (jsToBool(ctx, ov_tgt)) ov_tgt else JS_DupValue(ctx, target);
    if (!jsToBool(ctx, ov_tgt)) JS_FreeValue(ctx, ov_tgt);
    defer JS_FreeValue(ctx, event_target);

    JS_FreeValue(ctx, post_target);
    post_target = JS_DupValue(ctx, event_target);
    post_target_root = getNodeRoot(ctx, post_target);
    post_target_in_shadow = isShadowRootNode(ctx, post_target_root);
    if (jsToBool(ctx, orig_related)) {
        post_related_root = getNodeRoot(ctx, orig_related);
        post_related_in_shadow = isShadowRootNode(ctx, post_related_root);
    }

    if (s := ev_state) {
        JS_FreeValue(ctx, s.target);
        s.target = JS_DupValue(ctx, event_target);
    } else {
        * = unsafe { JS_SetPropertyStr(ctx, event, "target", JS_DupValue(ctx, event_target)) };
    }
    const target_root = getNodeRoot(ctx, target);
    defer JS_FreeValue(ctx, target_root);

    // 1. Build propagation path
    const path = JS_NewArray(ctx);
    const closed_snapshot = JS_NewArray(ctx);
    let path_in_shadow = ManagedVec<bool>.init(alloc);

    const win_obj = getPropStr(ctx, global, "window");
    const win_ref = if (win_obj.tag == JS_TAG_OBJECT) win_obj else JS_DupValue(ctx, global);
    if (win_obj.tag != JS_TAG_OBJECT) JS_FreeValue(ctx, win_obj);
    defer JS_FreeValue(ctx, win_ref);

    const doc_obj = getPropStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc_obj);

    let curr = JS_DupValue(ctx, target);
    let path_idx: u32 = 0;
    let steps: i32 = 0;
    while (curr.tag == JS_TAG_OBJECT && steps < 4096) : (steps += 1) {
        if (arrayContainsObj(ctx, path, curr)) break;

        * = JS_SetPropertyUint32(ctx, path, path_idx, JS_DupValue(ctx, curr));
        let in_sh = false;
        const nt = getPropStr(ctx, curr, "nodeType");
        if (jsToBool(ctx, nt)) {
            const cr = getNodeRoot(ctx, curr);
            in_sh = isShadowRootNode(ctx, cr);
            JS_FreeValue(ctx, cr);
        }
        JS_FreeValue(ctx, nt);
        path_in_shadow.push(in_sh) catch {};
        * = JS_SetPropertyUint32(ctx, closed_snapshot, path_idx, getClosedShadowRootsForNode(ctx, curr));
        path_idx += 1;

        if (jsSameObj(curr, win_ref)) break;
        if (doc_obj.tag == JS_TAG_OBJECT && jsSameObj(curr, doc_obj)) {
            if (!arrayContainsObj(ctx, path, win_ref) && !std.mem.eql(u8, event_type, "load")) {
                * = JS_SetPropertyUint32(ctx, path, path_idx, JS_DupValue(ctx, win_ref));
                path_in_shadow.push(false) catch {};
                * = JS_SetPropertyUint32(ctx, closed_snapshot, path_idx, JS_NewArray(ctx));
                path_idx += 1;
            }
            break;
        } else {
            const c_doc_nt = getPropStr(ctx, curr, "nodeType");
            let doc_nt: i32 = 0;
            const ok_doc_nt = JS_ToInt32(ctx, &doc_nt, c_doc_nt) == 0;
            JS_FreeValue(ctx, c_doc_nt);
            if (!ok_doc_nt) clearPendingException(ctx);
            if (ok_doc_nt && doc_nt == 9) {
                const dv = getPropStr(ctx, curr, "defaultView");
                if (dv.tag == JS_TAG_OBJECT && !arrayContainsObj(ctx, path, dv) && !std.mem.eql(u8, event_type, "load")) {
                    * = JS_SetPropertyUint32(ctx, path, path_idx, dv);
                    path_in_shadow.push(false) catch {};
                    * = JS_SetPropertyUint32(ctx, closed_snapshot, path_idx, JS_NewArray(ctx));
                    path_idx += 1;
                } else {
                    JS_FreeValue(ctx, dv);
                }
                break;
            }
        }

        // Slottable child of shadow host
        const c_nt = getPropStr(ctx, curr, "nodeType");
        let cnt: i32 = 0;
        const ok_cnt = JS_ToInt32(ctx, &cnt, c_nt) == 0;
        JS_FreeValue(ctx, c_nt);
        if (!ok_cnt) clearPendingException(ctx);
        if (ok_cnt && (cnt == 1 || cnt == 3)) {
            const c_pn = getPropStr(ctx, curr, "parentNode");
            let has_sr = false;
            if (c_pn.tag == JS_TAG_OBJECT) {
                const sr = getPropStr(ctx, c_pn, "_shadowRoot");
                has_sr = jsToBool(ctx, sr);
                JS_FreeValue(ctx, sr);
            }
            JS_FreeValue(ctx, c_pn);
            if (has_sr) {
                const find_slot = getPropStr(ctx, global, "__capsurf_findAssignedSlot");
                if (JS_IsFunction(ctx, find_slot)) {
                    let fargs: [2]JSValue = [curr, jsTrue()];
                    const slot = unsafe { JS_Call(ctx, find_slot, global, 2, @ptrCast(&fargs[0])) };
                    if (!jsIsException(slot) && slot.tag == JS_TAG_OBJECT && !arrayContainsObj(ctx, path, slot)) {
                        JS_FreeValue(ctx, find_slot);
                        JS_FreeValue(ctx, curr);
                        curr = slot;
                        continue;
                    }
                    if (jsIsException(slot)) clearPendingException(ctx) else JS_FreeValue(ctx, slot);
                }
                JS_FreeValue(ctx, find_slot);
            }
        }

        if (isShadowRootNode(ctx, curr)) {
            if (is_composed || !jsSameObj(curr, target_root)) {
                const host = getPropStr(ctx, curr, "host");
                JS_FreeValue(ctx, curr);
                curr = host;
                continue;
            } else {
                break;
            }
        }

        let parent = getPropStr(ctx, curr, "parentNode");
        if (jsIsException(parent) || parent.tag != JS_TAG_OBJECT) {
            if (jsIsException(parent)) clearPendingException(ctx) else JS_FreeValue(ctx, parent);
            parent = getPropStr(ctx, curr, "parentElement");
            if (jsIsException(parent)) {
                clearPendingException(ctx);
                parent = jsNull();
            }
        }
        if (parent.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, parent);
            parent = jsNull();
            if (doc_obj.tag == JS_TAG_OBJECT && !jsSameObj(curr, doc_obj) && !isShadowRootNode(ctx, curr) && !arrayContainsObj(ctx, path, doc_obj)) {
                const ic = getPropStr(ctx, curr, "isConnected");
                const is_conn = jsToBool(ctx, ic);
                JS_FreeValue(ctx, ic);
                if (is_conn) parent = JS_DupValue(ctx, doc_obj);
            }
        }
        JS_FreeValue(ctx, curr);
        curr = parent;
    }
    JS_FreeValue(ctx, curr);

    if (jsToBool(ctx, orig_related)) {
        let skip_all = false;
        let is_canceled = false;
        if (s := ev_state) {
            is_canceled = s.canceled;
        } else {
            const cv = getPropStr(ctx, event, "_canceled");
            is_canceled = jsToBool(ctx, cv);
            JS_FreeValue(ctx, cv);
        }
        let ri: u32 = 0;
        while (ri < path_idx) : (ri += 1) {
            const pnode = JS_GetPropertyUint32(ctx, path, ri);
            const r_rel = retargetEventTarget(ctx, orig_related, pnode);
            const r_tgt = retargetEventTarget(ctx, event_target, pnode);
            const same_retarget = jsSameObj(r_rel, r_tgt);
            let has_listener = false;
            if (same_retarget && ri == 0) {
                if (m := getListenersMap(ctx, core, pnode, false)) {
                    if (sb := findOrCreateBucket(m, event_type, false)) {
                        for (le of sb.entries.items) {
                            if (!le.removed) {
                                has_listener = true;
                                break;
                            }
                        }
                    }
                }
            }
            JS_FreeValue(ctx, pnode);
            JS_FreeValue(ctx, r_rel);
            JS_FreeValue(ctx, r_tgt);
            if (same_retarget && !jsSameObj(orig_related, event_target)) {
                if (ri == 0) {
                    if (is_canceled || has_listener) {
                        skip_all = true;
                        break;
                    }
                } else {
                    path_idx = ri;
                    * = unsafe { JS_SetPropertyStr(ctx, path, "length", jsInt(@as(i32, @intCast(ri)))) };
                    break;
                }
            }
        }
        if (skip_all) {
            post_skip_all = true;
            JS_FreeValue(ctx, path);
            JS_FreeValue(ctx, closed_snapshot);
            if (s := ev_state) {
                JS_FreeValue(ctx, s.target);
                s.target = jsNull();
                setRetargetedRelated(ctx, event, ev_state, jsNull());
                return jsBool(!s.canceled);
            }
            const cv = getPropStr(ctx, event, "_canceled");
            const res = jsBool(!jsToBool(ctx, cv));
            JS_FreeValue(ctx, cv);
            return res;
        }
        if (path_idx > 0) {
            const pre_outer = JS_GetPropertyUint32(ctx, path, path_idx - 1);
            JS_FreeValue(ctx, post_final_related);
            post_final_related = retargetEventTarget(ctx, orig_related, pre_outer);
            JS_FreeValue(ctx, pre_outer);
        }
    }
    if (path_idx > 0) {
        const pre_outer_t = JS_GetPropertyUint32(ctx, path, path_idx - 1);
        JS_FreeValue(ctx, post_final_target);
        post_final_target = retargetEventTarget(ctx, post_target, pre_outer_t);
        JS_FreeValue(ctx, pre_outer_t);
    }

    JS_FreeValue(ctx, post_path);
    post_path = JS_DupValue(ctx, path);
    if (s := ev_state) {
        JS_FreeValue(ctx, s.path);
        s.path = path;
        JS_FreeValue(ctx, s.closed_roots_snapshot);
        s.closed_roots_snapshot = closed_snapshot;
    } else {
        JS_FreeValue(ctx, path);
        JS_FreeValue(ctx, closed_snapshot);
    }

    let lookup_type: []const u8 = event_type;
    if (trusted) {
        if (leg := legacyEventName(event_type)) {
            let has_std = false;
            let has_leg = false;
            let std_prop: []u8 = "";
            const sp_opt = unsafe { alloc.alloc(u8, 2 + event_type.len + 1) } catch null;
            if (sp_opt != null) {
                let sp_buf = sp_opt.?;
                sp_buf[0] = 'o';
                sp_buf[1] = 'n';
                @memcpy(sp_buf[2..2 + event_type.len], event_type);
                sp_buf[2 + event_type.len] = 0;
                std_prop = sp_buf;
            }
            defer freeSlice(alloc, std_prop);

            let li: u32 = 0;
            while (li < path_idx) : (li += 1) {
                const n = JS_GetPropertyUint32(ctx, post_path, li);
                if (m := getListenersMap(ctx, core, n, false)) {
                    if (sb := findOrCreateBucket(m, event_type, false)) {
                        if (sb.entries.items.len > 0) { has_std = true; JS_FreeValue(ctx, n); break; }
                    }
                    if (lb := findOrCreateBucket(m, leg, false)) {
                        if (lb.entries.items.len > 0) has_leg = true;
                    }
                }
                if (std_prop.len > 0 && n.tag == JS_TAG_OBJECT) {
                    const sp = getPropStr(ctx, n, unsafe { @ptrCast(std_prop.ptr) });
                    const is_f = JS_IsFunction(ctx, sp);
                    JS_FreeValue(ctx, sp);
                    if (is_f) { has_std = true; JS_FreeValue(ctx, n); break; }
                }
                JS_FreeValue(ctx, n);
            }
            if (!has_std && has_leg) lookup_type = leg;
        }
    }

    // Activation target & pre-click state
    const mc_ctor = getNativeEventCtor(ctx, global, "MouseEvent");
    defer JS_FreeValue(ctx, mc_ctor);
    const is_click_act = std.mem.eql(u8, event_type, "click") && (!JS_IsFunction(ctx, mc_ctor) || JS_IsInstanceOf(ctx, event, mc_ctor) > 0);
    let act_info = if (is_click_act) findActivationTarget(ctx, post_path, is_bubbles, target) else ActivationInfo{ node: jsNull(), kind: 0, control: jsNull() };
    defer {
        JS_FreeValue(ctx, act_info.node);
        JS_FreeValue(ctx, act_info.control);
    }
    if (is_click_act) {
        * = unsafe { JS_SetPropertyStr(ctx, event, "_activationHandled", jsTrue()) };
    }

    let pre_click = PreClickState{
        active: false,
        el: jsNull(),
        kind: 0,
        pre_checked: false,
        pre_indeterminate: false,
        prev_checked_radio: jsNull(),
    };
    defer {
        JS_FreeValue(ctx, pre_click.el);
        JS_FreeValue(ctx, pre_click.prev_checked_radio);
    }
    if (act_info.kind == 1 || act_info.kind == 2) {
        const pch = getPropStr(ctx, event, "_checkablePreClickHandled");
        const already_pre = jsToBool(ctx, pch);
        JS_FreeValue(ctx, pch);
        if (!already_pre) {
            const act_el = act_info.node;
            const set_raw = getPropStr(ctx, global, "__capsurf_setCheckedRawOn");
            const find_peer = getPropStr(ctx, global, "__capsurf_findCheckedRadioPeer");
            const chk_v = getPropStr(ctx, act_el, "checked");
            const pre_checked = jsToBool(ctx, chk_v);
            JS_FreeValue(ctx, chk_v);
            const ind_v = getPropStr(ctx, act_el, "indeterminate");
            const pre_ind = jsToBool(ctx, ind_v);
            JS_FreeValue(ctx, ind_v);
            let prev_radio = jsNull();
            if (act_info.kind == 2 && !pre_checked && JS_IsFunction(ctx, find_peer)) {
                let fargs: [1]JSValue = [act_el];
                const pr = unsafe { JS_Call(ctx, find_peer, global, 1, @ptrCast(&fargs[0])) };
                if (!jsIsException(pr) && pr.tag == JS_TAG_OBJECT) prev_radio = pr else {
                    if (jsIsException(pr)) clearPendingException(ctx) else JS_FreeValue(ctx, pr);
                }
            }
            JS_FreeValue(ctx, find_peer);
            * = unsafe { JS_SetPropertyStr(ctx, event, "_checkablePreClickHandled", jsTrue()) };
            const next_checked = if (act_info.kind == 1) !pre_checked else true;
            if (JS_IsFunction(ctx, set_raw)) {
                let sargs: [2]JSValue = [act_el, jsBool(next_checked)];
                const sr = unsafe { JS_Call(ctx, set_raw, global, 2, @ptrCast(&sargs[0])) };
                if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
            } else {
                * = unsafe { JS_SetPropertyStr(ctx, act_el, "checked", jsBool(next_checked)) };
            }
            JS_FreeValue(ctx, set_raw);
            * = unsafe { JS_SetPropertyStr(ctx, act_el, "indeterminate", jsFalse()) };
            pre_click.active = true;
            pre_click.el = JS_DupValue(ctx, act_el);
            pre_click.kind = act_info.kind;
            pre_click.pre_checked = pre_checked;
            pre_click.pre_indeterminate = pre_ind;
            pre_click.prev_checked_radio = prev_radio;
        }
    }

    // Phase 1: Capturing
    if (path_idx >= 2) {
        let ci: u32 = path_idx - 1;
        while (ci >= 1) : (ci -= 1) {
            if (isEventStopped(ctx, ev_state, event)) break;
            const entry = JS_GetPropertyUint32(ctx, post_path, ci);
            const in_sh = if (ci < path_in_shadow.items.len) path_in_shadow.items[ci] else false;
            invokePhaseEntry(ctx, core, event, ev_state, event_target, orig_related, event_type, lookup_type, entry, PHASE_CAPTURING, in_sh);
            JS_FreeValue(ctx, entry);
        }
    }

    // Phase 2: At Target
    if (!isEventStopped(ctx, ev_state, event)) {
        const in_sh0 = if (path_in_shadow.items.len > 0) path_in_shadow.items[0] else false;
        invokePhaseEntry(ctx, core, event, ev_state, event_target, orig_related, event_type, lookup_type, target, PHASE_AT_TARGET, in_sh0);
    }

    // Phase 3: Bubbling
    if (is_bubbles && !isEventStopped(ctx, ev_state, event)) {
        let bi: u32 = 1;
        while (bi < path_idx) : (bi += 1) {
            if (isEventStopped(ctx, ev_state, event)) break;
            const entry = JS_GetPropertyUint32(ctx, post_path, bi);
            const in_sh = if (bi < path_in_shadow.items.len) path_in_shadow.items[bi] else false;
            invokePhaseEntry(ctx, core, event, ev_state, event_target, orig_related, event_type, lookup_type, entry, PHASE_BUBBLING, in_sh);
            JS_FreeValue(ctx, entry);
        }
    }

    // Pre-activation reset
    {
        let pre_out = JS_DupValue(ctx, post_target);
        if (path_idx > 0) {
            JS_FreeValue(ctx, pre_out);
            pre_out = JS_GetPropertyUint32(ctx, post_path, path_idx - 1);
        }
        const pre_out_root = getNodeRoot(ctx, pre_out);
        const pre_clear = (act_info.kind != 0) || (post_target_in_shadow && (jsSameObj(pre_out_root, post_target_root) || !post_composed)) || (post_related_in_shadow && jsSameObj(pre_out_root, post_related_root));
        if (s := ev_state) {
            s.event_phase = PHASE_NONE;
            JS_FreeValue(ctx, s.current_target);
            s.current_target = jsNull();
            JS_FreeValue(ctx, s.path);
            s.path = jsNull();
            if (pre_clear) {
                JS_FreeValue(ctx, s.target);
                s.target = jsNull();
            }
            if (jsToBool(ctx, post_orig_related)) {
                if (pre_clear || (post_related_in_shadow && jsSameObj(pre_out_root, post_related_root))) {
                    setRetargetedRelated(ctx, event, ev_state, jsNull());
                }
            }
        } else if (pre_clear) {
            unsafe {
                * = JS_SetPropertyStr(ctx, event, "eventPhase", jsInt(PHASE_NONE));
                * = JS_SetPropertyStr(ctx, event, "currentTarget", jsNull());
                * = JS_SetPropertyStr(ctx, event, "target", jsNull());
            }
            if (jsToBool(ctx, post_orig_related)) {
                setRetargetedRelated(ctx, event, ev_state, jsNull());
            }
        }
        JS_FreeValue(ctx, pre_out_root);
        JS_FreeValue(ctx, pre_out);
    }

    // Activation behavior
    let was_canceled = false;
    if (s := ev_state) {
        was_canceled = s.canceled;
    } else {
        const cv = getPropStr(ctx, event, "_canceled");
        was_canceled = jsToBool(ctx, cv);
        JS_FreeValue(ctx, cv);
    }

    if (was_canceled) {
        if (pre_click.active) {
            const set_raw = getPropStr(ctx, global, "__capsurf_setCheckedRawOn");
            if (JS_IsFunction(ctx, set_raw)) {
                let sargs: [2]JSValue = [pre_click.el, jsBool(pre_click.pre_checked)];
                const sr = unsafe { JS_Call(ctx, set_raw, global, 2, @ptrCast(&sargs[0])) };
                if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
            } else {
                * = unsafe { JS_SetPropertyStr(ctx, pre_click.el, "checked", jsBool(pre_click.pre_checked)) };
            }
            * = unsafe { JS_SetPropertyStr(ctx, pre_click.el, "indeterminate", jsBool(pre_click.pre_indeterminate)) };
            if (pre_click.prev_checked_radio.tag == JS_TAG_OBJECT) {
                if (JS_IsFunction(ctx, set_raw)) {
                    let rargs: [2]JSValue = [pre_click.prev_checked_radio, jsTrue()];
                    const rr = unsafe { JS_Call(ctx, set_raw, global, 2, @ptrCast(&rargs[0])) };
                    if (jsIsException(rr)) clearPendingException(ctx) else JS_FreeValue(ctx, rr);
                } else {
                    * = unsafe { JS_SetPropertyStr(ctx, pre_click.prev_checked_radio, "checked", jsTrue()) };
                }
            }
            JS_FreeValue(ctx, set_raw);
        }
    } else if (act_info.kind != 0) {
        * = unsafe { JS_SetPropertyStr(ctx, event, "_activationHandled", jsTrue()) };
        const act_el = act_info.node;
        if (act_info.kind == 1 || act_info.kind == 2) {
            const ic = getPropStr(ctx, act_el, "isConnected");
            const is_conn = jsToBool(ctx, ic);
            JS_FreeValue(ctx, ic);
            if (pre_click.active && is_conn && (pre_click.kind == 1 || !pre_click.pre_checked)) {
                const ev_ctor = getNativeEventCtor(ctx, global, "Event");
                if (JS_IsFunction(ctx, ev_ctor)) {
                    const in_str = newJsStr(ctx, "input");
                    const in_opts = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, in_opts, "bubbles", jsTrue());
                        * = JS_SetPropertyStr(ctx, in_opts, "cancelable", jsFalse());
                        * = JS_SetPropertyStr(ctx, in_opts, "composed", jsTrue());
                    }
                    let iargs: [2]JSValue = [in_str, in_opts];
                    const in_ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&iargs[0])) };
                    JS_FreeValue(ctx, in_str);
                    JS_FreeValue(ctx, in_opts);
                    if (!jsIsException(in_ev)) {
                        const r = internalDispatch(ctx, act_el, in_ev, true);
                        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
                        JS_FreeValue(ctx, in_ev);
                    } else { clearPendingException(ctx); }

                    const ch_str = newJsStr(ctx, "change");
                    const ch_opts = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, ch_opts, "bubbles", jsTrue());
                        * = JS_SetPropertyStr(ctx, ch_opts, "cancelable", jsFalse());
                    }
                    let cargs: [2]JSValue = [ch_str, ch_opts];
                    const ch_ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&cargs[0])) };
                    JS_FreeValue(ctx, ch_str);
                    JS_FreeValue(ctx, ch_opts);
                    if (!jsIsException(ch_ev)) {
                        const r = internalDispatch(ctx, act_el, ch_ev, true);
                        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
                        JS_FreeValue(ctx, ch_ev);
                    } else { clearPendingException(ctx); }
                }
                JS_FreeValue(ctx, ev_ctor);
            }
        } else if (act_info.kind == 3) {
            if (!isElementDisabledForActivation(ctx, act_el)) {
                const hba = getPropStr(ctx, global, "handleButtonActivation");
                if (JS_IsFunction(ctx, hba)) {
                    let args: [1]JSValue = [act_el];
                    const r = unsafe { JS_Call(ctx, hba, global, 1, @ptrCast(&args[0])) };
                    if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, hba);
            }
        } else if (act_info.kind == 4) {
            if (!isElementDisabledForActivation(ctx, act_el)) {
                const nfc = getPropStr(ctx, global, "__capsurf_notifyFileChooser");
                if (JS_IsFunction(ctx, nfc)) {
                    let args: [1]JSValue = [act_el];
                    const r = unsafe { JS_Call(ctx, nfc, global, 1, @ptrCast(&args[0])) };
                    if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
                }
                JS_FreeValue(ctx, nfc);
            }
        } else if (act_info.kind == 5) {
            const ce_v = getPropStr(ctx, act_el, "isContentEditable");
            const is_ce = !jsIsException(ce_v) && jsToBool(ctx, ce_v);
            if (jsIsException(ce_v)) clearPendingException(ctx) else JS_FreeValue(ctx, ce_v);
            let raw_href = if (is_ce) jsNull() else getAnchorHref(ctx, act_el);
            if (!is_ce && (jsIsNull(raw_href) || jsIsUndefined(raw_href))) {
                JS_FreeValue(ctx, raw_href);
                raw_href = getPropStr(ctx, act_el, "href");
            }
            let href_val = jsUndefined();
            if (raw_href.tag == JS_TAG_STRING) {
                href_val = JS_DupValue(ctx, raw_href);
            } else if (raw_href.tag == JS_TAG_OBJECT) {
                const bv = getPropStr(ctx, raw_href, "baseVal");
                if (bv.tag == JS_TAG_STRING) href_val = bv else JS_FreeValue(ctx, bv);
            }
            JS_FreeValue(ctx, raw_href);
            if (href_val.tag == JS_TAG_STRING) {
                if (hstr := jsValToString(ctx, href_val, alloc)) {
                    defer freeSlice(alloc, hstr);
                    if (hstr.len > 0) {
                        const tgt_attr = getPropStr(ctx, act_el, "getAttribute");
                        let tgt_val = jsNull();
                        if (JS_IsFunction(ctx, tgt_attr)) {
                            const ts = newJsStr(ctx, "target");
                            let targs: [1]JSValue = [ts];
                            tgt_val = unsafe { JS_Call(ctx, tgt_attr, act_el, 1, @ptrCast(&targs[0])) };
                            JS_FreeValue(ctx, ts);
                            if (jsIsException(tgt_val)) { clearPendingException(ctx); tgt_val = jsNull(); }
                        } else {
                            tgt_val = getPropStr(ctx, act_el, "target");
                        }
                        let is_blank = false;
                        let target_name_opt: ([]u8)? = null;
                        if (tgt_val.tag == JS_TAG_STRING) {
                            target_name_opt = jsValToString(ctx, tgt_val, alloc);
                            if (tstr := target_name_opt) {
                                is_blank = std.ascii.eqlIgnoreCase(tstr, "_blank");
                            }
                        }
                        defer if (tstr := target_name_opt) { freeSlice(alloc, tstr); }
                        JS_FreeValue(ctx, tgt_val);

                        let dl_val = jsNull();
                        if (JS_IsFunction(ctx, tgt_attr)) {
                            const ds = newJsStr(ctx, "download");
                            let dargs: [1]JSValue = [ds];
                            const dv_attr = unsafe { JS_Call(ctx, tgt_attr, act_el, 1, @ptrCast(&dargs[0])) };
                            JS_FreeValue(ctx, ds);
                            if (jsIsException(dv_attr)) {
                                clearPendingException(ctx);
                            } else if (dv_attr.tag == JS_TAG_STRING) {
                                dl_val = dv_attr;
                            } else {
                                JS_FreeValue(ctx, dv_attr);
                            }
                        }
                        defer JS_FreeValue(ctx, dl_val);

                        let navigated_named = false;
                        if (tstr := target_name_opt) {
                            if (isNamedBrowsingContextTarget(tstr)) {
                                const target_win = findNamedTargetWindow(ctx, global, act_el, win_ref, tstr, alloc);
                                if (target_win.tag == JS_TAG_OBJECT) {
                                    let tloc = getPropStr(ctx, target_win, "location");
                                    if (jsIsException(tloc)) {
                                        clearPendingException(ctx);
                                        tloc = jsUndefined();
                                    }
                                    if (tloc.tag == JS_TAG_OBJECT) {
                                        // Resolve relative href against the source document's baseURI before navigating target window.
                                        let nav_href_val = JS_DupValue(ctx, href_val);
                                        const url_ctor = getPropStr(ctx, global, "URL");
                                        if (JS_IsFunction(ctx, url_ctor)) {
                                            let base_val = jsUndefined();
                                            const od_b = getPropStr(ctx, act_el, "ownerDocument");
                                            if (od_b.tag == JS_TAG_OBJECT) {
                                                base_val = getPropStr(ctx, od_b, "baseURI");
                                                if (jsIsException(base_val)) { clearPendingException(ctx); base_val = jsUndefined(); }
                                            }
                                            JS_FreeValue(ctx, od_b);
                                            if (base_val.tag != JS_TAG_STRING) {
                                                JS_FreeValue(ctx, base_val);
                                                const gd_b = getPropStr(ctx, global, "document");
                                                if (gd_b.tag == JS_TAG_OBJECT) {
                                                    base_val = getPropStr(ctx, gd_b, "baseURI");
                                                    if (jsIsException(base_val)) { clearPendingException(ctx); base_val = jsUndefined(); }
                                                }
                                                JS_FreeValue(ctx, gd_b);
                                            }
                                            if (base_val.tag != JS_TAG_STRING) {
                                                JS_FreeValue(ctx, base_val);
                                                const gl_b = getPropStr(ctx, global, "location");
                                                if (gl_b.tag == JS_TAG_OBJECT) {
                                                    base_val = getPropStr(ctx, gl_b, "href");
                                                    if (jsIsException(base_val)) { clearPendingException(ctx); base_val = jsUndefined(); }
                                                }
                                                JS_FreeValue(ctx, gl_b);
                                            }
                                            if (base_val.tag == JS_TAG_STRING) {
                                                let uargs: [2]JSValue = [href_val, base_val];
                                                const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
                                                if (jsIsException(uobj)) {
                                                    clearPendingException(ctx);
                                                } else if (uobj.tag == JS_TAG_OBJECT) {
                                                    const uhref = getPropStr(ctx, uobj, "href");
                                                    if (jsIsException(uhref)) {
                                                        clearPendingException(ctx);
                                                    } else if (uhref.tag == JS_TAG_STRING) {
                                                        JS_FreeValue(ctx, nav_href_val);
                                                        nav_href_val = uhref;
                                                    } else {
                                                        JS_FreeValue(ctx, uhref);
                                                    }
                                                }
                                                if (!jsIsException(uobj)) JS_FreeValue(ctx, uobj);
                                            }
                                            JS_FreeValue(ctx, base_val);
                                        }
                                        JS_FreeValue(ctx, url_ctor);

                                        unsafe {
                                            * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_nav_source_element", JS_DupValue(ctx, act_el), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                            * = JS_DefinePropertyValueStr(ctx, target_win, "__capsurf_nav_source_element", JS_DupValue(ctx, act_el), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                            if (dl_val.tag == JS_TAG_STRING) {
                                                * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_nav_download_request", JS_DupValue(ctx, dl_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                                * = JS_DefinePropertyValueStr(ctx, target_win, "__capsurf_nav_download_request", JS_DupValue(ctx, dl_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                            }
                                        }
                                        const assign_fn = getPropStr(ctx, tloc, "assign");
                                        if (JS_IsFunction(ctx, assign_fn)) {
                                            let a_args: [1]JSValue = [nav_href_val];
                                            const ar = unsafe { JS_Call(ctx, assign_fn, tloc, 1, @ptrCast(&a_args[0])) };
                                            if (jsIsException(ar)) clearPendingException(ctx) else JS_FreeValue(ctx, ar);
                                        } else {
                                            const sr = unsafe { JS_SetPropertyStr(ctx, tloc, "href", JS_DupValue(ctx, nav_href_val)) };
                                            if (sr < 0) clearPendingException(ctx);
                                        }
                                        unsafe {
                                            * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_nav_source_element", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                            * = JS_DefinePropertyValueStr(ctx, target_win, "__capsurf_nav_source_element", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                            if (dl_val.tag == JS_TAG_STRING) {
                                                * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_nav_download_request", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                                * = JS_DefinePropertyValueStr(ctx, target_win, "__capsurf_nav_download_request", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                            }
                                        }
                                        JS_FreeValue(ctx, nav_href_val);
                                        JS_FreeValue(ctx, assign_fn);
                                        navigated_named = true;
                                    }
                                    JS_FreeValue(ctx, tloc);
                                    JS_FreeValue(ctx, target_win);
                                } else {
                                    JS_FreeValue(ctx, target_win);
                                }
                            }
                        }

                        if (!navigated_named) {
                            let open_this = jsUndefined();
                            let open_fn = jsUndefined();
                            if (is_blank) {
                                open_this = JS_DupValue(ctx, global);
                                const od = getPropStr(ctx, act_el, "ownerDocument");
                                if (od.tag == JS_TAG_OBJECT) {
                                    const dv = getPropStr(ctx, od, "defaultView");
                                    if (dv.tag == JS_TAG_OBJECT) {
                                        JS_FreeValue(ctx, open_this);
                                        open_this = dv;
                                    } else {
                                        JS_FreeValue(ctx, dv);
                                    }
                                }
                                JS_FreeValue(ctx, od);
                                if (open_this.tag == JS_TAG_OBJECT) {
                                    open_fn = getPropStr(ctx, open_this, "open");
                                }
                                if (!JS_IsFunction(ctx, open_fn)) {
                                    JS_FreeValue(ctx, open_fn);
                                    open_fn = getPropStr(ctx, global, "open");
                                }
                            }
                            if (is_blank && JS_IsFunction(ctx, open_fn)) {
                                const blank_js = newJsStr(ctx, "_blank");
                                const feat_js = newJsStr(ctx, "");
                                let oargs: [3]JSValue = [href_val, blank_js, feat_js];
                                const r = unsafe { JS_Call(ctx, open_fn, open_this, 3, @ptrCast(&oargs[0])) };
                                if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
                                JS_FreeValue(ctx, blank_js);
                                JS_FreeValue(ctx, feat_js);
                                JS_FreeValue(ctx, open_this);
                            } else {
                                JS_FreeValue(ctx, open_this);
                                let act_win = JS_DupValue(ctx, global);
                                {
                                    const od_loc = getPropStr(ctx, act_el, "ownerDocument");
                                    if (od_loc.tag == JS_TAG_OBJECT) {
                                        const dv_loc = getPropStr(ctx, od_loc, "defaultView");
                                        if (dv_loc.tag == JS_TAG_OBJECT) {
                                            JS_FreeValue(ctx, act_win);
                                            act_win = dv_loc;
                                        } else {
                                            JS_FreeValue(ctx, dv_loc);
                                        }
                                    }
                                    JS_FreeValue(ctx, od_loc);
                                }
                                let loc = getPropStr(ctx, act_win, "location");
                                if (loc.tag != JS_TAG_OBJECT) {
                                    JS_FreeValue(ctx, loc);
                                    JS_FreeValue(ctx, act_win);
                                    act_win = JS_DupValue(ctx, global);
                                    loc = getPropStr(ctx, global, "location");
                                }
                                if (loc.tag != JS_TAG_OBJECT && win_ref.tag == JS_TAG_OBJECT) {
                                    JS_FreeValue(ctx, loc);
                                    JS_FreeValue(ctx, act_win);
                                    act_win = JS_DupValue(ctx, win_ref);
                                    loc = getPropStr(ctx, win_ref, "location");
                                }
                                if (loc.tag == JS_TAG_OBJECT) {
                                    unsafe {
                                        * = JS_DefinePropertyValueStr(ctx, act_win, "__capsurf_nav_source_element", JS_DupValue(ctx, act_el), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                        if (dl_val.tag == JS_TAG_STRING) {
                                            * = JS_DefinePropertyValueStr(ctx, act_win, "__capsurf_nav_download_request", JS_DupValue(ctx, dl_val), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                        }
                                    }
                                    // Always navigate via location.href so fragment <a> clicks go through hlHandleLocationNavigate
                                    // (cancelable NavigateEvent, navigationType="push", preventDefault() stops hash mutation).
                                    * = unsafe { JS_SetPropertyStr(ctx, loc, "href", JS_DupValue(ctx, href_val)) };
                                    unsafe {
                                        * = JS_DefinePropertyValueStr(ctx, act_win, "__capsurf_nav_source_element", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                        if (dl_val.tag == JS_TAG_STRING) {
                                            * = JS_DefinePropertyValueStr(ctx, act_win, "__capsurf_nav_download_request", jsNull(), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
                                        }
                                    }
                                }
                                JS_FreeValue(ctx, act_win);
                                JS_FreeValue(ctx, loc);
                            }
                            JS_FreeValue(ctx, open_fn);
                        }
                        JS_FreeValue(ctx, tgt_attr);
                    }
                }
            }
            JS_FreeValue(ctx, href_val);
        } else if (act_info.kind == 6) {
            let parent = getPropStr(ctx, act_el, "parentElement");
            if (parent.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, parent);
                parent = getPropStr(ctx, act_el, "parentNode");
            }
            if (parent.tag == JS_TAG_OBJECT) {
                const ov = getPropStr(ctx, parent, "open");
                const cur_open = jsToBool(ctx, ov);
                JS_FreeValue(ctx, ov);
                * = unsafe { JS_SetPropertyStr(ctx, parent, "open", jsBool(!cur_open)) };
                const p_disp = getPropStr(ctx, parent, "dispatchEvent");
                const ev_ctor = getNativeEventCtor(ctx, global, "Event");
                if (JS_IsFunction(ctx, p_disp) && JS_IsFunction(ctx, ev_ctor)) {
                    const t_str = newJsStr(ctx, "toggle");
                    const t_opts = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, t_opts, "bubbles", jsFalse());
                        * = JS_SetPropertyStr(ctx, t_opts, "cancelable", jsFalse());
                    }
                    let targs: [2]JSValue = [t_str, t_opts];
                    const tev = unsafe { JS_CallConstructor(ctx, ev_ctor, 2, @ptrCast(&targs[0])) };
                    JS_FreeValue(ctx, t_str);
                    JS_FreeValue(ctx, t_opts);
                    if (!jsIsException(tev)) {
                        let dargs: [1]JSValue = [tev];
                        const dr = unsafe { JS_Call(ctx, p_disp, parent, 1, @ptrCast(&dargs[0])) };
                        if (jsIsException(dr)) clearPendingException(ctx) else JS_FreeValue(ctx, dr);
                        JS_FreeValue(ctx, tev);
                    } else { clearPendingException(ctx); }
                }
                JS_FreeValue(ctx, p_disp);
                JS_FreeValue(ctx, ev_ctor);
            }
            JS_FreeValue(ctx, parent);
        } else if (act_info.kind == 7) {
            const ctrl = act_info.control;
            const c_disp = getPropStr(ctx, ctrl, "dispatchEvent");
            if (ctrl.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, c_disp)) {
                const pe_ctor = getNativeEventCtor(ctx, global, "PointerEvent");
                const is_pe = JS_IsFunction(ctx, pe_ctor) && JS_IsInstanceOf(ctx, event, pe_ctor) > 0;
                let fwd_ctor = if (is_pe) JS_DupValue(ctx, pe_ctor) else if (JS_IsFunction(ctx, mc_ctor)) JS_DupValue(ctx, mc_ctor) else getNativeEventCtor(ctx, global, "Event");
                JS_FreeValue(ctx, pe_ctor);
                if (JS_IsFunction(ctx, fwd_ctor)) {
                    const finit = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, finit, "bubbles", jsTrue());
                        * = JS_SetPropertyStr(ctx, finit, "cancelable", jsTrue());
                        * = JS_SetPropertyStr(ctx, finit, "composed", jsTrue());
                        * = JS_SetPropertyStr(ctx, finit, "view", getPropStr(ctx, event, "view"));
                        * = JS_SetPropertyStr(ctx, finit, "detail", getPropStr(ctx, event, "detail"));
                        * = JS_SetPropertyStr(ctx, finit, "screenX", getPropStr(ctx, event, "screenX"));
                        * = JS_SetPropertyStr(ctx, finit, "screenY", getPropStr(ctx, event, "screenY"));
                        * = JS_SetPropertyStr(ctx, finit, "clientX", getPropStr(ctx, event, "clientX"));
                        * = JS_SetPropertyStr(ctx, finit, "clientY", getPropStr(ctx, event, "clientY"));
                        * = JS_SetPropertyStr(ctx, finit, "ctrlKey", getPropStr(ctx, event, "ctrlKey"));
                        * = JS_SetPropertyStr(ctx, finit, "altKey", getPropStr(ctx, event, "altKey"));
                        * = JS_SetPropertyStr(ctx, finit, "shiftKey", getPropStr(ctx, event, "shiftKey"));
                        * = JS_SetPropertyStr(ctx, finit, "metaKey", getPropStr(ctx, event, "metaKey"));
                        * = JS_SetPropertyStr(ctx, finit, "button", getPropStr(ctx, event, "button"));
                        * = JS_SetPropertyStr(ctx, finit, "buttons", getPropStr(ctx, event, "buttons"));
                    }
                    if (is_pe) {
                        unsafe {
                            * = JS_SetPropertyStr(ctx, finit, "pointerId", getPropStr(ctx, event, "pointerId"));
                            * = JS_SetPropertyStr(ctx, finit, "pointerType", getPropStr(ctx, event, "pointerType"));
                            * = JS_SetPropertyStr(ctx, finit, "isPrimary", getPropStr(ctx, event, "isPrimary"));
                        }
                    }
                    const clk_str = newJsStr(ctx, "click");
                    let fargs: [2]JSValue = [clk_str, finit];
                    const fwd_ev = unsafe { JS_CallConstructor(ctx, fwd_ctor, 2, @ptrCast(&fargs[0])) };
                    JS_FreeValue(ctx, clk_str);
                    JS_FreeValue(ctx, finit);
                    if (!jsIsException(fwd_ev)) {
                        const is_tr = getPropStr(ctx, event, "isTrusted");
                        const r = internalDispatch(ctx, ctrl, fwd_ev, jsToBool(ctx, is_tr));
                        JS_FreeValue(ctx, is_tr);
                        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
                        JS_FreeValue(ctx, fwd_ev);
                    } else { clearPendingException(ctx); }
                }
                JS_FreeValue(ctx, fwd_ctor);
            }
            JS_FreeValue(ctx, c_disp);
        } else if (act_info.kind == 8) {
            const sh = getPropStr(ctx, event, "_ksSelectHandled");
            const already_sh = jsToBool(ctx, sh);
            JS_FreeValue(ctx, sh);
            if (!already_sh) {
                const tsd = getPropStr(ctx, global, "__capsurf_toggleSelectDropdown");
                if (JS_IsFunction(ctx, tsd)) {
                    * = unsafe { JS_SetPropertyStr(ctx, event, "_ksSelectHandled", jsTrue()) };
                    let sargs: [1]JSValue = [act_el];
                    const sr = unsafe { JS_Call(ctx, tsd, global, 1, @ptrCast(&sargs[0])) };
                    if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
                }
                JS_FreeValue(ctx, tsd);
            }
        }
    }

    return jsBool(!was_canceled);
}

@c fn qjs_eventtarget_dispatch_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const target_val = resolveEventTargetReceiver(ctx, this_val);
    defer JS_FreeValue(ctx, target_val);
    if (!isValidEventTargetReceiver(ctx, target_val)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'dispatchEvent' on 'EventTarget': Illegal invocation");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'dispatchEvent' on 'EventTarget': 1 argument required, but only 0 present.");
    }
    const event = unsafe { argv[0] };
    if (event.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'dispatchEvent': parameter 1 is not of type 'Event'.");
    }
    if (core := getCoreState(ctx)) {
        if (wsHas(ctx, core, core.events_in_flight_ws, event)) {
            return webidlThrowDOMException(ctx, "The event is already being dispatched.", "InvalidStateError");
        }
    }
    let trusted = false;
    const global = JS_GetGlobalObject(ctx);
    const doc = getPropStr(ctx, global, "document");
    JS_FreeValue(ctx, global);
    if (doc.tag == JS_TAG_OBJECT && jsSameObj(target_val, doc)) {
        const pend = getPropStr(ctx, target_val, "_hostInteractivePendingDCL");
        const is_pend = jsToBool(ctx, pend);
        JS_FreeValue(ctx, pend);
        if (is_pend) {
            const alloc = std.heap.c_allocator;
            let ev_type: []u8 = "";
            if (s := getEventState(ctx, event)) {
                if (v := dupeLowerSlice(alloc, s.event_type)) { ev_type = v; }
            } else {
                let tv = getPropStr(ctx, event, "_type");
                if (jsIsUndefined(tv)) {
                    JS_FreeValue(ctx, tv);
                    tv = getPropStr(ctx, event, "type");
                }
                if (v := jsValToLowerString(ctx, tv, alloc)) { ev_type = v; }
                JS_FreeValue(ctx, tv);
            }
            if (std.mem.eql(u8, ev_type, "domcontentloaded")) {
                * = unsafe { JS_SetPropertyStr(ctx, target_val, "_hostInteractivePendingDCL", jsFalse()) };
                trusted = true;
            }
            freeSlice(alloc, ev_type);
        }
    }
    JS_FreeValue(ctx, doc);
    return internalDispatch(ctx, target_val, event, trusted);
}

fn getNativeEventCtor(ctx: *JSContext, global: JSValue, name: [*:0]const u8): JSValue {
    const ne = getPropStr(ctx, global, "__capsurf_nativeEvents");
    if (ne.tag == JS_TAG_OBJECT) {
        const c = getPropStr(ctx, ne, name);
        if (JS_IsFunction(ctx, c)) {
            JS_FreeValue(ctx, ne);
            return c;
        }
        JS_FreeValue(ctx, c);
    }
    JS_FreeValue(ctx, ne);
    return getPropStr(ctx, global, name);
}

@c fn qjs_capsurf_dispatch_trusted_event(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFalse();
    const target = unsafe { argv[0] };
    let event = unsafe { argv[1] };
    if (!jsToBool(ctx, target) || !jsToBool(ctx, event)) return jsFalse();
    let owned_fallback = false;
    if (getEventState(ctx, event) == null) {
        const pt = getPropStr(ctx, event, "_type");
        const tt = getPropStr(ctx, event, "type");
        const has_str_type = (pt.tag == JS_TAG_STRING || tt.tag == JS_TAG_STRING);
        JS_FreeValue(ctx, pt);
        JS_FreeValue(ctx, tt);
        if (!has_str_type) {
            const global = JS_GetGlobalObject(ctx);
            let ctor = getNativeEventCtor(ctx, global, "MouseEvent");
            if (!JS_IsFunction(ctx, ctor)) {
                JS_FreeValue(ctx, ctor);
                ctor = getNativeEventCtor(ctx, global, "Event");
            }
            JS_FreeValue(ctx, global);
            if (JS_IsFunction(ctx, ctor)) {
                const cstr = newJsStr(ctx, "click");
                const opts = JS_NewObject(ctx);
                unsafe {
                    * = JS_SetPropertyStr(ctx, opts, "bubbles", jsTrue());
                    * = JS_SetPropertyStr(ctx, opts, "cancelable", jsTrue());
                    * = JS_SetPropertyStr(ctx, opts, "composed", jsTrue());
                }
                let args: [2]JSValue = [cstr, opts];
                const fb = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
                JS_FreeValue(ctx, cstr);
                JS_FreeValue(ctx, opts);
                if (!jsIsException(fb)) {
                    event = fb;
                    owned_fallback = true;
                } else {
                    clearPendingException(ctx);
                }
            }
            JS_FreeValue(ctx, ctor);
        }
    }
    if (!isGlobalOrWindow(ctx, target) && hasOwnPropStr(ctx, target, "dispatchEvent")) {
        const nt_v = getPropStr(ctx, target, "nodeType");
        let nt: i32 = 0;
        if (nt_v.tag == JS_TAG_INT) * = JS_ToInt32(ctx, &nt, nt_v);
        JS_FreeValue(ctx, nt_v);
        if (nt == 0) {
            const de_fn = getPropStr(ctx, target, "dispatchEvent");
            defer JS_FreeValue(ctx, de_fn);
            if (JS_IsFunction(ctx, de_fn)) {
                if (s := getEventState(ctx, event)) s.is_trusted = true;
                let dargs: [1]JSValue = [event];
                const dres = unsafe { JS_Call(ctx, de_fn, target, 1, @ptrCast(&dargs[0])) };
                if (owned_fallback) JS_FreeValue(ctx, event);
                return dres;
            }
        }
    }
    const res = internalDispatch(ctx, target, event, true);
    if (owned_fallback) JS_FreeValue(ctx, event);
    return res;
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

fn registerInternalClass(rt: *JSRuntime, cid: *u32, name: [*c]const u8, fin: (@c fn(rt: *JSRuntime, val: JSValue))?, mark: (@c fn(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?))?) {
    if (cid.* == 0) * = JS_NewClassID(rt, cid);
    let def = JSClassDef{
        class_name: name,
        finalizer: fin,
        gc_mark: mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, cid.*, &def);
}

fn defGlobalAndGt(ctx: *JSContext, global_obj: JSValue, gt: JSValue, name: [*c]const u8, val: JSValue) {
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name, JS_DupValue(ctx, val), JS_PROP_C_W_E); }
    if (gt.tag == JS_TAG_OBJECT && !jsSameObj(gt, global_obj)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, gt, name, JS_DupValue(ctx, val), JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, val);
}

fn defineNonEnumGetterSetter(
    ctx: *JSContext,
    obj: JSValue,
    name: []const u8,
    getter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    setter: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue)?,
) {
    let name_buf: [128]u8 = [0; 128];
    const nlen = @min(name.len, name_buf.len - 1);
    @memcpy(name_buf[0..nlen], name[0..nlen]);
    name_buf[nlen] = 0;

    const atom = unsafe { JS_NewAtom(ctx, @ptrCast(&name_buf)) };
    defer JS_FreeAtom(ctx, atom);

    const g_fn = unsafe { JS_NewCFunction2(ctx, getter, @ptrCast(&name_buf), 0, JS_CFUNC_generic, 0) };
    let s_fn = jsUndefined();
    if (s := setter) {
        s_fn = unsafe { JS_NewCFunction2(ctx, s, @ptrCast(&name_buf), 1, JS_CFUNC_generic, 0) };
    }
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g_fn, s_fn, JS_PROP_CONFIGURABLE);
}

@c fn qjs_event_state_compat_get_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const ev = unsafe { func_data[0] };
    if (s := getEventState(ctx, ev)) return jsBool(s.initialized);
    return jsTrue();
}

@c fn qjs_event_state_compat_set_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = magic;
    const ev = unsafe { func_data[0] };
    const val = if (argc >= 1) unsafe { argv[0] } else jsFalse();
    if (s := getEventState(ctx, ev)) {
        s.initialized = jsToBool(ctx, val);
    }
    return jsUndefined();
}

@c fn qjs_event_state_compat_map_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const ev = unsafe { argv[0] };
    if (getEventState(ctx, ev) == null) return jsUndefined();
    const proxy = JS_NewObject(ctx);
    let fdata: [1]JSValue = [ev];
    const g_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_event_state_compat_get_init, "get initialized", 0, 0, 1, @ptrCast(&fdata[0])) };
    const s_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_event_state_compat_set_init, "set initialized", 1, 0, 1, @ptrCast(&fdata[0])) };
    const atom = JS_NewAtom(ctx, "initialized");
    * = JS_DefinePropertyGetSet(ctx, proxy, atom, g_fn, s_fn, JS_PROP_CONFIGURABLE);
    JS_FreeAtom(ctx, atom);
    return proxy;
}

pub fn registerEventsCoreClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Register internal helper classes
    registerInternalClass(rt, &g_events_core_state_class_id, "__CapsurfEventsCoreState", qjs_events_core_state_finalizer, qjs_events_core_state_gc_mark);
    registerInternalClass(rt, &g_event_state_class_id, "__CapsurfEventState", qjs_event_state_finalizer, qjs_event_state_gc_mark);
    registerInternalClass(rt, &g_custom_event_state_class_id, "__CapsurfCustomEventState", qjs_custom_event_state_finalizer, qjs_custom_event_state_gc_mark);
    registerInternalClass(rt, &g_listener_map_class_id, "__CapsurfListenerMap", qjs_listener_map_finalizer, qjs_listener_map_gc_mark);
    registerInternalClass(rt, &g_handler_slots_class_id, "__CapsurfHandlerSlots", qjs_handler_slots_finalizer, qjs_handler_slots_gc_mark);
    registerInternalClass(rt, &g_hydrated_set_class_id, "__CapsurfHydratedSet", qjs_hydrated_set_finalizer, null);

    // 2. Initialize per-context EventsCoreState holder
    const wm_ctor = getPropStr(ctx, global_obj, "WeakMap");
    const ws_ctor = getPropStr(ctx, global_obj, "WeakSet");
    let dummy: [1]JSValue = [jsUndefined()];
    const alloc = std.heap.c_allocator;
    if (core := unsafe { alloc.create(EventsCoreState) } catch null) {
        const wm_proto = getPropStr(ctx, wm_ctor, "prototype");
        const ws_proto = getPropStr(ctx, ws_ctor, "prototype");
        core.* = EventsCoreState{
            event_state_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            custom_event_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            node_listeners_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            hydrated_handlers_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            event_handler_slots_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            callback_realm_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            canonical_ids_wm: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            events_in_flight_ws: if (JS_IsFunction(ctx, ws_ctor)) unsafe { JS_CallConstructor(ctx, ws_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            wm_get: getPropStr(ctx, wm_proto, "get"),
            wm_set: getPropStr(ctx, wm_proto, "set"),
            wm_has: getPropStr(ctx, wm_proto, "has"),
            ws_has: getPropStr(ctx, ws_proto, "has"),
            ws_add: getPropStr(ctx, ws_proto, "add"),
            ws_delete: getPropStr(ctx, ws_proto, "delete"),
            current_event: jsUndefined(),
            is_trusted_getter: unsafe { JS_NewCFunction2(ctx, qjs_event_get_is_trusted, "get isTrusted", 0, JS_CFUNC_generic, 0) },
            next_listener_id: 1,
            error_reporting_depth: 0,
            in_report_error: false,
        };
        JS_FreeValue(ctx, wm_proto);
        JS_FreeValue(ctx, ws_proto);
        const holder = JS_NewObjectClass(ctx, g_events_core_state_class_id);
        * = unsafe { JS_SetOpaque(holder, @ptrCast(core)) };
        * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_events_core_state", holder, JS_PROP_CONFIGURABLE) };
    }
    JS_FreeValue(ctx, wm_ctor);
    JS_FreeValue(ctx, ws_ctor);

    // 3. Register Event
    registerInternalClass(rt, &g_event_class_id, "Event", qjs_event_finalizer, qjs_event_gc_mark);
    webidlRegisterDescriptor(g_event_class_id, 0, "Event");

    const event_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, event_proto, "Event");
    webidlDefineGetterSetter(ctx, event_proto, "type", qjs_event_get_type, null);
    webidlDefineGetterSetter(ctx, event_proto, "bubbles", qjs_event_get_bubbles, null);
    webidlDefineGetterSetter(ctx, event_proto, "cancelable", qjs_event_get_cancelable, null);
    webidlDefineGetterSetter(ctx, event_proto, "composed", qjs_event_get_composed, null);
    webidlDefineGetterSetter(ctx, event_proto, "timeStamp", qjs_event_get_timestamp, null);
    webidlDefineGetterSetter(ctx, event_proto, "target", qjs_event_get_target, null);
    webidlDefineGetterSetter(ctx, event_proto, "srcElement", qjs_event_get_target, null);
    webidlDefineGetterSetter(ctx, event_proto, "currentTarget", qjs_event_get_current_target, null);
    webidlDefineGetterSetter(ctx, event_proto, "eventPhase", qjs_event_get_event_phase, null);
    webidlDefineGetterSetter(ctx, event_proto, "defaultPrevented", qjs_event_get_default_prevented, null);
    webidlDefineGetterSetter(ctx, event_proto, "returnValue", qjs_event_get_return_value, qjs_event_set_return_value);
    webidlDefineGetterSetter(ctx, event_proto, "cancelBubble", qjs_event_get_cancel_bubble, qjs_event_set_cancel_bubble);
    defineNonEnumGetterSetter(ctx, event_proto, "_stopped", qjs_event_get_stopped, qjs_event_set_stopped);
    defineNonEnumGetterSetter(ctx, event_proto, "_immediateStopped", qjs_event_get_imm_stopped, qjs_event_set_imm_stopped);
    defineNonEnumGetterSetter(ctx, event_proto, "_canceled", qjs_event_get_canceled, qjs_event_set_canceled);
    defineNonEnumGetterSetter(ctx, event_proto, "_isDispatching", qjs_event_get_is_dispatching, qjs_event_set_is_dispatching);
    defineNonEnumGetterSetter(ctx, event_proto, "_isTrusted", qjs_event_get_is_trusted_internal, qjs_event_set_is_trusted);
    defineNonEnumGetterSetter(ctx, event_proto, "_type", qjs_event_get_type, null);
    defineNonEnumGetterSetter(ctx, event_proto, "_path", qjs_event_get_path, qjs_event_set_path);
    defineNonEnumGetterSetter(ctx, event_proto, "_dispatched", qjs_event_get_dispatched, qjs_event_set_dispatched);
    defineNonEnumGetterSetter(ctx, event_proto, "_initialized", qjs_event_get_initialized, qjs_event_set_initialized);
    webidlDefineMethod(ctx, event_proto, "stopPropagation", qjs_event_stop_propagation, 0);
    webidlDefineMethod(ctx, event_proto, "stopImmediatePropagation", qjs_event_stop_immediate_propagation, 0);
    webidlDefineMethod(ctx, event_proto, "preventDefault", qjs_event_prevent_default, 0);
    webidlDefineMethod(ctx, event_proto, "composedPath", qjs_event_composed_path, 0);
    webidlDefineMethod(ctx, event_proto, "initEvent", qjs_event_init_event, 1);
    JS_SetClassProto(ctx, g_event_class_id, JS_DupValue(ctx, event_proto));

    const event_ctor = unsafe { JS_NewCFunction2(ctx, qjs_event_ctor, "Event", 1, JS_CFUNC_generic, 0) };
    * = JS_SetConstructorBit(ctx, event_ctor, true);
    * = JS_SetConstructor(ctx, event_ctor, event_proto);
    webidlDefineConstant(ctx, event_ctor, event_proto, "NONE", PHASE_NONE);
    webidlDefineConstant(ctx, event_ctor, event_proto, "CAPTURING_PHASE", PHASE_CAPTURING);
    webidlDefineConstant(ctx, event_ctor, event_proto, "AT_TARGET", PHASE_AT_TARGET);
    webidlDefineConstant(ctx, event_ctor, event_proto, "BUBBLING_PHASE", PHASE_BUBBLING);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Event", JS_DupValue(ctx, event_ctor), JS_PROP_C_W_E); }

    // 4. Register CustomEvent
    registerInternalClass(rt, &g_customevent_class_id, "CustomEvent", qjs_customevent_finalizer, qjs_customevent_gc_mark);
    webidlRegisterDescriptor(g_customevent_class_id, g_event_class_id, "CustomEvent");

    const ce_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, ce_proto, event_proto);
    webidlDefineToStringTag(ctx, ce_proto, "CustomEvent");
    webidlDefineGetterSetter(ctx, ce_proto, "detail", qjs_customevent_get_detail, null);
    webidlDefineMethod(ctx, ce_proto, "initCustomEvent", qjs_customevent_init, 1);
    JS_SetClassProto(ctx, g_customevent_class_id, JS_DupValue(ctx, ce_proto));

    const ce_ctor = unsafe { JS_NewCFunction2(ctx, qjs_customevent_ctor, "CustomEvent", 1, JS_CFUNC_generic, 0) };
    * = JS_SetConstructorBit(ctx, ce_ctor, true);
    * = JS_SetConstructor(ctx, ce_ctor, ce_proto);
    * = JS_SetPrototype(ctx, ce_ctor, event_ctor);
    JS_FreeValue(ctx, event_ctor);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "CustomEvent", ce_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ce_proto);
    JS_FreeValue(ctx, event_proto);

    // 5. Register EventTarget
    registerInternalClass(rt, &g_eventtarget_class_id, "EventTarget", null, null);
    webidlRegisterDescriptor(g_eventtarget_class_id, 0, "EventTarget");

    const et_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, et_proto, "EventTarget");
    webidlDefineMethod(ctx, et_proto, "addEventListener", qjs_eventtarget_add_listener, 2);
    webidlDefineMethod(ctx, et_proto, "removeEventListener", qjs_eventtarget_remove_listener, 2);
    webidlDefineMethod(ctx, et_proto, "dispatchEvent", qjs_eventtarget_dispatch_event, 1);
    JS_SetClassProto(ctx, g_eventtarget_class_id, JS_DupValue(ctx, et_proto));

    const et_ctor = unsafe { JS_NewCFunction2(ctx, qjs_eventtarget_ctor, "EventTarget", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructorBit(ctx, et_ctor, true);
    * = JS_SetConstructor(ctx, et_ctor, et_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "EventTarget", et_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, et_proto);

    // 6. Register dispatch.js global helpers
    const gt = getPropStr(ctx, global_obj, "globalThis");
    defGlobalAndGt(ctx, global_obj, gt, "__capsurf_getWindowEvent", unsafe { JS_NewCFunction2(ctx, qjs_capsurf_get_window_event, "__capsurf_getWindowEvent", 1, JS_CFUNC_generic, 0) });
    defGlobalAndGt(ctx, global_obj, gt, "__capsurf_setWindowEvent", unsafe { JS_NewCFunction2(ctx, qjs_capsurf_set_window_event, "__capsurf_setWindowEvent", 2, JS_CFUNC_generic, 0) });
    defGlobalAndGt(ctx, global_obj, gt, "__capsurf_getCallbackRealm", unsafe { JS_NewCFunction2(ctx, qjs_capsurf_get_callback_realm, "__capsurf_getCallbackRealm", 1, JS_CFUNC_generic, 0) });
    defGlobalAndGt(ctx, global_obj, gt, "__capsurf_setCallbackRealm", unsafe { JS_NewCFunction2(ctx, qjs_capsurf_set_callback_realm, "__capsurf_setCallbackRealm", 2, JS_CFUNC_generic, 0) });
    defGlobalAndGt(ctx, global_obj, gt, "__capsurf_dispatchTrustedEvent", unsafe { JS_NewCFunction2(ctx, qjs_capsurf_dispatch_trusted_event, "__capsurf_dispatchTrustedEvent", 2, JS_CFUNC_generic, 0) });
    defGlobalAndGt(ctx, global_obj, gt, "reportError", unsafe { JS_NewCFunction2(ctx, qjs_report_error, "reportError", 1, JS_CFUNC_generic, 0) });

    unsafe {
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_setEventHandlerSlot", JS_NewCFunction2(ctx, qjs_capsurf_set_event_handler_slot, "__capsurf_setEventHandlerSlot", 3, JS_CFUNC_generic, 0), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_markHtmlEventHandlerHydrated", JS_NewCFunction2(ctx, qjs_capsurf_mark_html_event_handler_hydrated, "__capsurf_markHtmlEventHandlerHydrated", 2, JS_CFUNC_generic, 0), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_syncContentEventHandlerAttr", JS_NewCFunction2(ctx, qjs_capsurf_sync_content_event_handler_attr, "__capsurf_syncContentEventHandlerAttr", 3, JS_CFUNC_generic, 0), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_recordCanonicalId", JS_NewCFunction2(ctx, qjs_capsurf_record_canonical_id, "__capsurf_recordCanonicalId", 1, JS_CFUNC_generic, 0), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_getCanonicalId", JS_NewCFunction2(ctx, qjs_capsurf_get_canonical_id, "__capsurf_getCanonicalId", 1, JS_CFUNC_generic, 0), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_filterComposedPath", JS_NewCFunction2(ctx, qjs_capsurf_filter_composed_path, "__capsurf_filterComposedPath", 3, JS_CFUNC_generic, 0), JS_PROP_C_W_E);
    }

    // Legacy _eventState compat shim for document.createEvent() uninitialized flag
    const ev_state_compat = JS_NewObject(ctx);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, ev_state_compat, "get", JS_NewCFunction2(ctx, qjs_event_state_compat_map_get, "get", 1, JS_CFUNC_generic, 0), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
        * = JS_DefinePropertyValueStr(ctx, global_obj, "_eventState", ev_state_compat, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE);
    }

    const win = getPropStr(ctx, global_obj, "window");
    if (win.tag == JS_TAG_OBJECT) {
        const re_fn = getPropStr(ctx, global_obj, "reportError");
        unsafe { * = JS_DefinePropertyValueStr(ctx, win, "reportError", re_fn, JS_PROP_C_W_E); }
    }
    JS_FreeValue(ctx, win);
    JS_FreeValue(ctx, gt);
}
