// src/js/impl/performance_impl.cp
// Native CP implementation for Performance, PerformanceEntry, PerformanceMark,
// PerformanceMeasure, PerformanceResourceTiming, PerformanceNavigationTiming,
// PerformanceTiming, PerformanceNavigation, PerformanceObserverEntryList,
// PerformanceObserver using cap:perf monotonic clock & QuickJS GC marking.

import { osMonotonicNs } from "cap:perf";
import { ManagedVec } from "cap:col";
import { extractFromCombinedHeader, isJavascript, isJson, isXml, isHtml, isCss, isFont, isImage, isAudioOrVideo, isWebAssembly, isTextMime } from "cap:mime";
import { getHostMilliTimestamp } from "../../eval/host_clock.cp";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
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
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_IsArray,
    JS_IsFunction,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetException,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowError,
    webidlThrowDOMException,
    webidlRequireArgc,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";

@c {
    "quickjs.h",
    fn JS_EnqueueJob(
        ctx: *JSContext,
        job_func: (@c fn(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue),
        argc: i32,
        argv: [*]const JSValue!,
    ): i32;
}

// ---------------------------------------------------------------------------
// Class IDs & Origin Monotonic Baseline
// ---------------------------------------------------------------------------

pub let g_perf_entry_class_id: u32 = 0;
pub let g_perf_mark_class_id: u32 = 0;
pub let g_perf_measure_class_id: u32 = 0;
pub let g_vis_state_entry_class_id: u32 = 0;
pub let g_perf_resource_class_id: u32 = 0;
pub let g_perf_nav_timing_class_id: u32 = 0;
pub let g_perf_timing_class_id: u32 = 0;
pub let g_perf_nav_class_id: u32 = 0;
pub let g_perf_class_id: u32 = 0;
pub let g_perf_obs_entry_list_class_id: u32 = 0;
pub let g_perf_obs_class_id: u32 = 0;

let g_origin_mono_ns: u64 = 0;
let g_origin_epoch_ms: f64 = 0.0;

// Observer type bitmask flags
const OBS_TYPE_MARK: u8 = 1;
const OBS_TYPE_MEASURE: u8 = 2;
const OBS_TYPE_NAVIGATION: u8 = 4;
const OBS_TYPE_PAINT: u8 = 8;
const OBS_TYPE_RESOURCE: u8 = 16;

// ---------------------------------------------------------------------------
// Backing Data Structs
// ---------------------------------------------------------------------------

struct PerfEntryData {
    name: []u8,
    entry_type: []u8,
    start_time: f64,
    duration: f64,
    detail: JSValue,
    // ResourceTiming fields
    initiator_type: []u8,
    initiator_url: []u8,
    next_hop_protocol: []u8,
    content_type: []u8,
    worker_start: f64,
    redirect_start: f64,
    redirect_end: f64,
    fetch_start: f64,
    domain_lookup_start: f64,
    domain_lookup_end: f64,
    connect_start: f64,
    connect_end: f64,
    secure_connection_start: f64,
    request_start: f64,
    response_start: f64,
    response_end: f64,
    transfer_size: f64,
    encoded_body_size: f64,
    decoded_body_size: f64,
    // NavigationTiming fields
    nav_type: []u8,
    redirect_count: f64,
    unload_event_start: f64,
    unload_event_end: f64,
    dom_interactive: f64,
    dom_content_loaded_event_start: f64,
    dom_content_loaded_event_end: f64,
    dom_complete: f64,
    load_event_start: f64,
    load_event_end: f64,
    has_custom_name: bool,
    render_blocking: bool,
}

struct PerfTimingData {
    navigation_start: f64,
    unload_event_start: f64,
    unload_event_end: f64,
    redirect_start: f64,
    redirect_end: f64,
    fetch_start: f64,
    domain_lookup_start: f64,
    domain_lookup_end: f64,
    connect_start: f64,
    connect_end: f64,
    secure_connection_start: f64,
    request_start: f64,
    response_start: f64,
    response_end: f64,
    dom_loading: f64,
    dom_interactive: f64,
    dom_content_loaded_event_start: f64,
    dom_content_loaded_event_end: f64,
    dom_complete: f64,
    load_event_start: f64,
    load_event_end: f64,
}

struct PerfNavData {
    nav_type: i32,
    redirect_count: i32,
}

struct PerfData {
    time_origin: f64,
    origin_mono_ns: u64,
    entries: []JSValue,
    entries_cap: usize,
    secondary_entries: []JSValue,
    secondary_cap: usize,
    buffer_full_task_queued: bool,
    on_buffer_full: JSValue,
    observers: []JSValue,
    observers_cap: usize,
    timing: JSValue,
    navigation: JSValue,
    resource_timing_buffer_size: f64,
    cached_supported_types: JSValue,
    dropped_resource_count: u64,
}

struct PerfObsEntryListData {
    entries: []JSValue,
}

struct PerfObsData {
    callback: JSValue,
    records: []JSValue,
    records_cap: usize,
    type_mask: u8,
    scheduled: bool,
    observe_mode: u8, // 0 = unset, 1 = entryTypes, 2 = type
    active: bool,
    needs_dropped_count: bool,
}

// ---------------------------------------------------------------------------
// Allocator, Arg & String Helpers
// ---------------------------------------------------------------------------

fn getArg(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < 0 || idx >= argc) return jsUndefined();
    return unsafe { argv[@as(usize, @intCast(idx))] };
}

fn emptyU8Slice(): []u8 {
    let empty: [0]u8 = [];
    return empty[0..0];
}

fn emptyJsSlice(): []JSValue {
    let empty: [0]JSValue = [];
    return empty[0..0];
}

fn dupeBytesC(s: []const u8): []u8 {
    if (s.len == 0) return emptyU8Slice();
    // Heap slice owned by QuickJS GC opaque performance entry structs.
    unsafe {
        return std.heap.c_allocator.dupe(u8, s) catch { return emptyU8Slice(); };
    }
}

fn freeBytesC(s: []u8) {
    if (s.len > 0) {
        unsafe {
            std.heap.c_allocator.free(s);
        }
    }
}

fn jsValToCAllocString(ctx: *JSContext, val: JSValue): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return emptyU8Slice();
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return emptyU8Slice();
    const slice = unsafe { ptr.?[0..len] };
    unsafe {
        return std.heap.c_allocator.dupe(u8, slice) catch { return emptyU8Slice(); };
    }
}

fn pushJsValList(old: []JSValue, cap: *usize, item: JSValue): []JSValue {
    const old_len = old.len;
    const old_cap = cap.*;
    if (old_len < old_cap) {
        let new_slice = unsafe { old.ptr[0 .. old_len + 1] };
        new_slice[old_len] = item;
        return new_slice;
    }
    const new_cap: usize = if (old_cap == 0) 8 else old_cap * 2;
    // Growable JSValue array owned by QuickJS GC opaque state and freed in GC finalizer.
    let buf: []JSValue = undefined;
    unsafe {
        buf = std.heap.c_allocator.alloc(JSValue, new_cap) catch return old;
    }
    if (old_len > 0) {
        @memcpy(buf[0..old_len], old);
    }
    if (old_cap > 0) {
        unsafe {
            const old_full = old.ptr[0..old_cap];
            std.heap.c_allocator.free(old_full);
        }
    }
    buf[old_len] = item;
    cap.* = new_cap;
    return buf[0 .. old_len + 1];
}

fn freeJsValListRT(rt: *JSRuntime, list: []JSValue, cap: usize) {
    for (it of list) {
        JS_FreeValueRT(rt, it);
    }
    if (cap > 0) {
        unsafe {
            const full = list.ptr[0..cap];
            std.heap.c_allocator.free(full);
        }
    }
}

fn isCtxCrossOriginIsolated(ctx: *JSContext): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const flag = JS_GetPropertyStr(ctx, global, "_crossOriginIsolated");
    defer JS_FreeValue(ctx, flag);
    return jsToBool(ctx, flag);
}

pub fn perfMonotonicNs(): u64 {
    return osMonotonicNs();
}

fn monotonicNsToMs(target_ns: u64, origin_ns: u64, isolated: bool): f64 {
    const diff_ns: u64 = if (target_ns >= origin_ns) target_ns - origin_ns else 0;
    const res_ns: u64 = if (isolated) 5000 else 125000;
    const coarsened_ns = (diff_ns / res_ns) * res_ns;
    return @as(f64, @floatFromInt(coarsened_ns)) / 1000000.0;
}

fn monotonicNowMs(origin_ns: u64, isolated: bool): f64 {
    const now_ns = osMonotonicNs();
    const diff_ns: u64 = if (now_ns >= origin_ns) now_ns - origin_ns else 0;
    // HR-Time spec: coarsen resolution to at least 100 microseconds in non-isolated contexts,
    // and 5 microseconds in cross-origin isolated contexts.
    // Using 125000 ns (1/8 ms = 125 us, exact in IEEE 754 f64) guarantees diff > 0.1 ms strictly.
    const res_ns: u64 = if (isolated) 5000 else 125000;
    const coarsened_ns = (diff_ns / res_ns) * res_ns;
    return @as(f64, @floatFromInt(coarsened_ns)) / 1000000.0;
}

fn toNumberOrDefault(ctx: *JSContext, val: JSValue, def_val: f64): f64 {
    if (jsIsUndefined(val)) return def_val;
    let out: f64 = def_val;
    if (JS_ToFloat64(ctx, &out, val) < 0) return 0.0;
    return out;
}

fn entryTypeToMask(s: []const u8): u8 {
    if (std.mem.eql(u8, s, "mark")) return OBS_TYPE_MARK;
    if (std.mem.eql(u8, s, "measure")) return OBS_TYPE_MEASURE;
    if (std.mem.eql(u8, s, "navigation")) return OBS_TYPE_NAVIGATION;
    if (std.mem.eql(u8, s, "paint")) return OBS_TYPE_PAINT;
    if (std.mem.eql(u8, s, "resource")) return OBS_TYPE_RESOURCE;
    return 0;
}

fn getGlobalPerfData(ctx: *JSContext): (*PerfData)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const perf_val = unsafe { JS_GetPropertyStr(ctx, global, "performance") };
    defer JS_FreeValue(ctx, perf_val);
    if (perf_val.tag != JS_TAG_OBJECT) return null;
    if (ptr := JS_GetOpaque(perf_val, g_perf_class_id)) {
        return unsafe { @as(*PerfData, @ptrCast(ptr)) };
    }
    return null;
}

// ---------------------------------------------------------------------------
// PerfEntryData Helpers, Finalizer & GC Mark
// ---------------------------------------------------------------------------

fn allocPerfEntryData(): (*PerfEntryData)? {
    // Opaque state transferred to QuickJS GC finalizer.
    let data: *PerfEntryData = undefined;
    unsafe {
        data = std.heap.c_allocator.create(PerfEntryData) catch return null;
    }
    data.* = PerfEntryData{
        name: emptyU8Slice(),
        entry_type: emptyU8Slice(),
        start_time: 0.0,
        duration: 0.0,
        detail: jsUndefined(),
        initiator_type: emptyU8Slice(),
        initiator_url: emptyU8Slice(),
        next_hop_protocol: emptyU8Slice(),
        content_type: emptyU8Slice(),
        worker_start: 0.0,
        redirect_start: 0.0,
        redirect_end: 0.0,
        fetch_start: 0.0,
        domain_lookup_start: 0.0,
        domain_lookup_end: 0.0,
        connect_start: 0.0,
        connect_end: 0.0,
        secure_connection_start: 0.0,
        request_start: 0.0,
        response_start: 0.0,
        response_end: 0.0,
        transfer_size: 0.0,
        encoded_body_size: 0.0,
        decoded_body_size: 0.0,
        nav_type: emptyU8Slice(),
        redirect_count: 0.0,
        unload_event_start: 0.0,
        unload_event_end: 0.0,
        dom_interactive: 0.0,
        dom_content_loaded_event_start: 0.0,
        dom_content_loaded_event_end: 0.0,
        dom_complete: 0.0,
        load_event_start: 0.0,
        load_event_end: 0.0,
        has_custom_name: false,
        render_blocking: false,
    };
    return data;
}

fn getEntryOpaqueAny(val: JSValue): *!? {
    if (p := JS_GetOpaque(val, g_perf_entry_class_id)) return p;
    if (p := JS_GetOpaque(val, g_perf_mark_class_id)) return p;
    if (p := JS_GetOpaque(val, g_perf_measure_class_id)) return p;
    if (p := JS_GetOpaque(val, g_vis_state_entry_class_id)) return p;
    if (p := JS_GetOpaque(val, g_perf_resource_class_id)) return p;
    if (p := JS_GetOpaque(val, g_perf_nav_timing_class_id)) return p;
    return null;
}

@c fn qjs_perf_entry_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := getEntryOpaqueAny(val)) {
        const data = unsafe { @as(*PerfEntryData, @ptrCast(ptr)) };
        freeBytesC(data.name);
        freeBytesC(data.entry_type);
        freeBytesC(data.initiator_type);
        freeBytesC(data.initiator_url);
        freeBytesC(data.next_hop_protocol);
        freeBytesC(data.content_type);
        freeBytesC(data.nav_type);
        if (!jsIsUndefined(data.detail)) {
            JS_FreeValueRT(rt, data.detail);
        }
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_perf_entry_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := getEntryOpaqueAny(val)) {
        const data = unsafe { @as(*PerfEntryData, @ptrCast(ptr)) };
        if (!jsIsUndefined(data.detail)) {
            JS_MarkValue(rt, data.detail, mark_func);
        }
    }
}

fn getEntryPtr(ctx: *JSContext, val: JSValue): (*PerfEntryData)? {
    if (ptr := webidlCheckBrand(ctx, val, g_perf_entry_class_id)) {
        return unsafe { @as(*PerfEntryData, @ptrCast(ptr)) };
    }
    return null;
}

fn getResourcePtr(ctx: *JSContext, val: JSValue): (*PerfEntryData)? {
    if (ptr := webidlCheckBrand(ctx, val, g_perf_resource_class_id)) {
        return unsafe { @as(*PerfEntryData, @ptrCast(ptr)) };
    }
    return null;
}

fn getNavTimingPtr(ctx: *JSContext, val: JSValue): (*PerfEntryData)? {
    if (ptr := webidlCheckBrand(ctx, val, g_perf_nav_timing_class_id)) {
        return unsafe { @as(*PerfEntryData, @ptrCast(ptr)) };
    }
    return null;
}

// ---------------------------------------------------------------------------
// PerformanceEntry Getters & Methods
// ---------------------------------------------------------------------------

@c fn qjs_perf_entry_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (data := getEntryPtr(ctx, this_val)) {
        return jsNewString(ctx, data.name);
    }
    return jsException();
}

@c fn qjs_perf_entry_get_entry_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (data := getEntryPtr(ctx, this_val)) {
        return jsNewString(ctx, data.entry_type);
    }
    return jsException();
}

@c fn qjs_perf_entry_get_start_time(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (data := getEntryPtr(ctx, this_val)) {
        return jsFloat(data.start_time);
    }
    return jsException();
}

@c fn qjs_perf_entry_get_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (getEntryPtr(ctx, this_val) != null) {
        return jsInt(0);
    }
    return jsException();
}

@c fn qjs_perf_entry_get_navigation_id(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (getEntryPtr(ctx, this_val) != null) {
        return jsInt(0);
    }
    return jsException();
}

@c fn qjs_perf_entry_get_duration(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (data := getEntryPtr(ctx, this_val)) {
        return jsFloat(data.duration);
    }
    return jsException();
}

@c fn qjs_perf_entry_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (data := getEntryPtr(ctx, this_val)) {
        const obj = JS_NewObject(ctx);
        if (jsIsException(obj)) return obj;
        unsafe {
            * = JS_SetPropertyStr(ctx, obj, "name", jsNewString(ctx, data.name));
            * = JS_SetPropertyStr(ctx, obj, "entryType", jsNewString(ctx, data.entry_type));
            * = JS_SetPropertyStr(ctx, obj, "startTime", jsFloat(data.start_time));
            * = JS_SetPropertyStr(ctx, obj, "duration", jsFloat(data.duration));
        }
        return obj;
    }
    return jsException();
}

@c fn qjs_perf_entry_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

// ---------------------------------------------------------------------------
// PerformanceMark
// ---------------------------------------------------------------------------

fn isReservedTimingName(name: []const u8): bool {
    if (std.mem.eql(u8, name, "navigationStart")) return true;
    if (std.mem.eql(u8, name, "unloadEventStart")) return true;
    if (std.mem.eql(u8, name, "unloadEventEnd")) return true;
    if (std.mem.eql(u8, name, "redirectStart")) return true;
    if (std.mem.eql(u8, name, "redirectEnd")) return true;
    if (std.mem.eql(u8, name, "fetchStart")) return true;
    if (std.mem.eql(u8, name, "domainLookupStart")) return true;
    if (std.mem.eql(u8, name, "domainLookupEnd")) return true;
    if (std.mem.eql(u8, name, "connectStart")) return true;
    if (std.mem.eql(u8, name, "connectEnd")) return true;
    if (std.mem.eql(u8, name, "secureConnectionStart")) return true;
    if (std.mem.eql(u8, name, "requestStart")) return true;
    if (std.mem.eql(u8, name, "responseStart")) return true;
    if (std.mem.eql(u8, name, "responseEnd")) return true;
    if (std.mem.eql(u8, name, "domLoading")) return true;
    if (std.mem.eql(u8, name, "domInteractive")) return true;
    if (std.mem.eql(u8, name, "domContentLoadedEventStart")) return true;
    if (std.mem.eql(u8, name, "domContentLoadedEventEnd")) return true;
    if (std.mem.eql(u8, name, "domComplete")) return true;
    if (std.mem.eql(u8, name, "loadEventStart")) return true;
    if (std.mem.eql(u8, name, "loadEventEnd")) return true;
    return false;
}

fn cloneDetailValue(ctx: *JSContext, val: JSValue): JSValue {
    if (jsIsUndefined(val) || jsIsNull(val)) return jsNull();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sc_fn = unsafe { JS_GetPropertyStr(ctx, global, "structuredClone") };
    defer JS_FreeValue(ctx, sc_fn);
    if (!JS_IsFunction(ctx, sc_fn)) {
        return JS_DupValue(ctx, val);
    }
    let args: [1]JSValue = [val];
    return unsafe { JS_Call(ctx, sc_fn, jsUndefined(), 1, @ptrCast(&args)) };
}

fn makePerformanceMark(ctx: *JSContext, name: []const u8, start_time: f64, detail: JSValue): JSValue {
    const data = allocPerfEntryData() ?? return webidlThrowTypeError(ctx, "Out of memory");
    const obj = JS_NewObjectClass(ctx, g_perf_mark_class_id);
    if (jsIsException(obj)) {
        unsafe { std.heap.c_allocator.destroy(data); }
        return obj;
    }
    data.name = dupeBytesC(name);
    data.entry_type = dupeBytesC("mark");
    data.start_time = start_time;
    data.duration = 0.0;
    data.detail = JS_DupValue(ctx, detail);
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_perf_mark_get_detail(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (ptr := webidlCheckBrand(ctx, this_val, g_perf_mark_class_id)) {
        const data = unsafe { @as(*PerfEntryData, @ptrCast(ptr)) };
        if (jsIsUndefined(data.detail)) return jsNull();
        return JS_DupValue(ctx, data.detail);
    }
    return jsException();
}

@c fn qjs_perf_mark_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'PerformanceMark': 1 argument required, but only 0 present.");
    }
    const a0 = getArg(argc, argv, 0);
    const a1 = getArg(argc, argv, 1);

    let has_start = false;
    let start_time: f64 = 0.0;
    let detail = jsNull();

    if (argc >= 2 && !jsIsUndefined(a1) && !jsIsNull(a1)) {
        if (a1.tag != JS_TAG_OBJECT) {
            return webidlThrowTypeError(ctx, "Failed to construct 'PerformanceMark': The provided value is not of type 'PerformanceMarkOptions'.");
        }
        const st_val = unsafe { JS_GetPropertyStr(ctx, a1, "startTime") };
        if (jsIsException(st_val)) return jsException();
        if (!jsIsUndefined(st_val)) {
            has_start = true;
            let st: f64 = 0.0;
            if (JS_ToFloat64(ctx, &st, st_val) < 0) {
                JS_FreeValue(ctx, st_val);
                return jsException();
            }
            if (st < 0.0) {
                JS_FreeValue(ctx, st_val);
                return webidlThrowTypeError(ctx, "Failed to construct 'PerformanceMark': 'startTime' cannot be negative.");
            }
            start_time = st;
        }
        JS_FreeValue(ctx, st_val);

        const det_val = unsafe { JS_GetPropertyStr(ctx, a1, "detail") };
        if (jsIsException(det_val)) return jsException();
        if (!jsIsUndefined(det_val)) {
            const cloned = cloneDetailValue(ctx, det_val);
            JS_FreeValue(ctx, det_val);
            if (jsIsException(cloned)) return jsException();
            detail = cloned;
        } else {
            JS_FreeValue(ctx, det_val);
        }
    }

    const name_s = jsValToCAllocString(ctx, a0);
    defer freeBytesC(name_s);

    if (!has_start) {
        const isolated = isCtxCrossOriginIsolated(ctx);
        if (pdata := getGlobalPerfData(ctx)) {
            start_time = monotonicNowMs(pdata.origin_mono_ns, isolated);
        } else {
            start_time = monotonicNowMs(g_origin_mono_ns, isolated);
        }
    }

    const mark = makePerformanceMark(ctx, name_s, start_time, detail);
    JS_FreeValue(ctx, detail);
    return mark;
}

// ---------------------------------------------------------------------------
// PerformanceMeasure
// ---------------------------------------------------------------------------

fn makePerformanceMeasure(ctx: *JSContext, name: []const u8, start_time: f64, duration: f64, detail: JSValue): JSValue {
    const data = allocPerfEntryData() ?? return webidlThrowTypeError(ctx, "Out of memory");
    const obj = JS_NewObjectClass(ctx, g_perf_measure_class_id);
    if (jsIsException(obj)) {
        unsafe { std.heap.c_allocator.destroy(data); }
        return obj;
    }
    data.name = dupeBytesC(name);
    data.entry_type = dupeBytesC("measure");
    data.start_time = start_time;
    data.duration = duration;
    data.detail = JS_DupValue(ctx, detail);
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_perf_measure_get_detail(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (ptr := webidlCheckBrand(ctx, this_val, g_perf_measure_class_id)) {
        const data = unsafe { @as(*PerfEntryData, @ptrCast(ptr)) };
        if (jsIsUndefined(data.detail)) return jsNull();
        return JS_DupValue(ctx, data.detail);
    }
    return jsException();
}

@c fn qjs_perf_measure_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

// ---------------------------------------------------------------------------
// PerformanceResourceTiming
// ---------------------------------------------------------------------------

fn initResourceDataFromOpts(ctx: *JSContext, data: *PerfEntryData, name_val: JSValue, opts_val: JSValue) {
    if (!jsIsUndefined(name_val)) {
        data.name = jsValToCAllocString(ctx, name_val);
    }
    data.entry_type = dupeBytesC("resource");

    if (opts_val.tag == JS_TAG_OBJECT) {
        const st_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "startTime") };
        const st = toNumberOrDefault(ctx, st_val, 0.0);
        JS_FreeValue(ctx, st_val);

        const dur_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "duration") };
        const dur = toNumberOrDefault(ctx, dur_val, 0.0);
        JS_FreeValue(ctx, dur_val);

        const init_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "initiatorType") };
        if (!jsIsUndefined(init_val) && !jsIsNull(init_val) && !jsIsException(init_val)) {
            data.initiator_type = jsValToCAllocString(ctx, init_val);
        }
        JS_FreeValue(ctx, init_val);

        data.start_time = st;
        data.duration = dur;
        data.fetch_start = st;
        data.response_end = st;
    }
}

@c fn qjs_perf_res_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const data = allocPerfEntryData() ?? return webidlThrowTypeError(ctx, "Out of memory");
    const obj = JS_NewObjectClass(ctx, g_perf_resource_class_id);
    if (jsIsException(obj)) {
        unsafe { std.heap.c_allocator.destroy(data); }
        return obj;
    }
    const name_val = getArg(argc, argv, 0);
    const opts_val = getArg(argc, argv, 1);
    initResourceDataFromOpts(ctx, data, name_val, opts_val);
    * = JS_SetOpaque(obj, data);
    return obj;
}

fn countPrimaryResourceEntries(ctx: *JSContext, pdata: *PerfData): f64 {
    let res_count: f64 = 0.0;
    for (entry_item of pdata.entries) {
        const et_prop = unsafe { JS_GetPropertyStr(ctx, entry_item, "entryType") };
        const et_s = jsValToCAllocString(ctx, et_prop);
        JS_FreeValue(ctx, et_prop);
        if (std.mem.eql(u8, et_s, "resource")) res_count += 1.0;
        freeBytesC(et_s);
    }
    return res_count;
}

fn canAddResourceTimingEntry(ctx: *JSContext, pdata: *PerfData): bool {
    if (pdata.resource_timing_buffer_size < 0.0) return true;
    return countPrimaryResourceEntries(ctx, pdata) < pdata.resource_timing_buffer_size;
}

fn copySecondaryResourceBuffer(ctx: *JSContext, pdata: *PerfData) {
    let moved: usize = 0;
    let res_count = countPrimaryResourceEntries(ctx, pdata);
    while (moved < pdata.secondary_entries.len) {
        if (pdata.resource_timing_buffer_size >= 0.0 && res_count >= pdata.resource_timing_buffer_size) {
            break;
        }
        const entry = pdata.secondary_entries[moved];
        pdata.entries = pushJsValList(pdata.entries, &pdata.entries_cap, entry);
        res_count += 1.0;
        moved += 1;
    }
    if (moved > 0) {
        const remain = pdata.secondary_entries.len - moved;
        let i: usize = 0;
        while (i < remain) : (i += 1) {
            pdata.secondary_entries[i] = pdata.secondary_entries[moved + i];
        }
        pdata.secondary_entries = unsafe { pdata.secondary_entries.ptr[0..remain] };
    }
}

fn dispatchBufferFullEvent(ctx: *JSContext, perf_val: JSValue, pdata: *PerfData) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    let ev = jsUndefined();
    if (!jsIsUndefined(ev_ctor) && !jsIsException(ev_ctor)) {
        const type_str = jsNewString(ctx, "resourcetimingbufferfull");
        let c_args: [1]JSValue = [type_str];
        ev = unsafe { JS_CallConstructor(ctx, ev_ctor, 1, @ptrCast(&c_args)) };
        JS_FreeValue(ctx, type_str);
        if (jsIsException(ev)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
            ev = jsUndefined();
        }
    } else if (jsIsException(ev_ctor)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    }
    if (jsIsUndefined(ev)) {
        ev = JS_NewObject(ctx);
        if (!jsIsException(ev)) {
            unsafe {
                * = JS_SetPropertyStr(ctx, ev, "type", jsNewString(ctx, "resourcetimingbufferfull"));
            }
        }
    }
    defer JS_FreeValue(ctx, ev);

    const disp_fn = unsafe { JS_GetPropertyStr(ctx, perf_val, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, disp_fn)) {
        let d_args: [1]JSValue = [ev];
        const dr = unsafe { JS_Call(ctx, disp_fn, perf_val, 1, @ptrCast(&d_args)) };
        if (jsIsException(dr)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            JS_FreeValue(ctx, dr);
        }
    } else {
        if (jsIsException(disp_fn)) JS_FreeValue(ctx, JS_GetException(ctx));
        if (JS_IsFunction(ctx, pdata.on_buffer_full)) {
            let h_args: [1]JSValue = [ev];
            const hr = unsafe { JS_Call(ctx, pdata.on_buffer_full, perf_val, 1, @ptrCast(&h_args)) };
            if (jsIsException(hr)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                JS_FreeValue(ctx, hr);
            }
        }
    }
}

@c fn qjs_perf_buffer_full_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const perf_val = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(perf_val, g_perf_class_id) ?? return jsUndefined();
    const pdata = unsafe { @as(*PerfData, @ptrCast(ptr)) };

    while (pdata.secondary_entries.len > 0) {
        const before = pdata.secondary_entries.len;
        if (!canAddResourceTimingEntry(ctx, pdata)) {
            dispatchBufferFullEvent(ctx, perf_val, pdata);
        }
        copySecondaryResourceBuffer(ctx, pdata);
        const after = pdata.secondary_entries.len;
        if (before <= after) {
            pdata.dropped_resource_count += @as(u64, @intCast(after));
            let i: usize = 0;
            while (i < after) : (i += 1) {
                JS_FreeValue(ctx, pdata.secondary_entries[i]);
            }
            pdata.secondary_entries = unsafe { pdata.secondary_entries.ptr[0..0] };
            break;
        }
    }
    pdata.buffer_full_task_queued = false;
    return jsUndefined();
}

fn getDocLocationHrefC(ctx: *JSContext): []u8 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag == JS_TAG_OBJECT) {
        const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        defer JS_FreeValue(ctx, href);
        if (href.tag == JS_TAG_STRING) {
            return jsValToCAllocString(ctx, href);
        }
    }
    return emptyU8Slice();
}

fn getInitiatorUrlC(ctx: *JSContext): []u8 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const override = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_current_initiator_url") };
    defer JS_FreeValue(ctx, override);
    if (override.tag == JS_TAG_STRING) {
        const s = jsValToCAllocString(ctx, override);
        if (s.len > 0) return s;
        freeBytesC(s);
    }
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    defer JS_FreeValue(ctx, doc);
    if (doc.tag == JS_TAG_OBJECT) {
        const cur = unsafe { JS_GetPropertyStr(ctx, doc, "_currentScript") };
        defer JS_FreeValue(ctx, cur);
        if (cur.tag == JS_TAG_OBJECT) {
            const src = unsafe { JS_GetPropertyStr(ctx, cur, "src") };
            defer JS_FreeValue(ctx, src);
            if (src.tag == JS_TAG_STRING) {
                const s = jsValToCAllocString(ctx, src);
                if (s.len > 0) return s;
                freeBytesC(s);
            }
        }
    }
    return getDocLocationHrefC(ctx);
}

fn isSameOriginUrl(ctx: *JSContext, url: []const u8): bool {
    const has_http = std.mem.startsWith(u8, url, "http://");
    const has_https = std.mem.startsWith(u8, url, "https://");
    if (!has_http && !has_https) return true;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
    defer JS_FreeValue(ctx, loc);
    if (loc.tag != JS_TAG_OBJECT) return true;
    const orig_val = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
    defer JS_FreeValue(ctx, orig_val);
    if (orig_val.tag != JS_TAG_STRING) return true;
    const origin = jsValToCAllocString(ctx, orig_val);
    defer freeBytesC(origin);
    if (origin.len == 0 || std.mem.eql(u8, origin, "null")) return true;
    if (url.len < origin.len) return false;
    if (!std.ascii.eqlIgnoreCase(url[0..origin.len], origin)) return false;
    if (url.len == origin.len) return true;
    const ch = url[origin.len];
    return ch == '/' || ch == '?' || ch == '#';
}

pub fn setNavigationTimingSizes(ctx: *JSContext, body_size: usize) {
    const pdata = getGlobalPerfData(ctx) ?? return;
    if (pdata.entries.len == 0) return;
    if (d := getNavTimingPtr(ctx, pdata.entries[0])) {
        const size_f = @as(f64, @floatFromInt(body_size));
        d.encoded_body_size = size_f;
        d.decoded_body_size = size_f;
        d.transfer_size = if (body_size > 0) size_f + 300.0 else 0.0;
    }
}

pub fn setNavigationTimingSizesForWindow(ctx: *JSContext, win: JSValue, encoded: usize, decoded: usize) {
    let pdata_opt: (*PerfData)? = null;
    if (win.tag == JS_TAG_OBJECT && !jsIsNull(win)) {
        const perf_val = unsafe { JS_GetPropertyStr(ctx, win, "performance") };
        if (jsIsException(perf_val)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (perf_val.tag == JS_TAG_OBJECT && !jsIsNull(perf_val)) {
                pdata_opt = getPerfPtr(ctx, perf_val);
            }
            JS_FreeValue(ctx, perf_val);
        }
    }
    const pdata = pdata_opt ?? return;
    if (pdata.entries.len == 0) return;
    if (d := getNavTimingPtr(ctx, pdata.entries[0])) {
        const enc_f = @as(f64, @floatFromInt(encoded));
        const dec_f = @as(f64, @floatFromInt(decoded));
        d.encoded_body_size = enc_f;
        d.decoded_body_size = dec_f;
        d.transfer_size = if (encoded > 0) enc_f + 300.0 else 0.0;
    }
}

pub fn recordResourceTiming(ctx: *JSContext, name: []const u8, initiator_type: []const u8) {
    recordResourceTimingWithBlocking(ctx, name, initiator_type, false);
}

pub fn recordResourceTimingTao(ctx: *JSContext, name: []const u8, initiator_type: []const u8, tao_allowed: bool) {
    if (name.len == 0) return;
    const pdata = getGlobalPerfData(ctx) ?? return;
    recordResourceTimingIntoPerf(ctx, pdata, name, initiator_type, false, 0, 0, tao_allowed, "");
}

pub fn recordResourceTimingTaoWithStart(
    ctx: *JSContext,
    name: []const u8,
    initiator_type: []const u8,
    tao_allowed: bool,
    start_mono_ns: u64,
) {
    if (name.len == 0) return;
    const pdata = getGlobalPerfData(ctx) ?? return;
    recordResourceTimingIntoPerf(ctx, pdata, name, initiator_type, false, start_mono_ns, 0, tao_allowed, "");
}

pub fn recordResourceTimingTaoWithMinDuration(
    ctx: *JSContext,
    name: []const u8,
    initiator_type: []const u8,
    tao_allowed: bool,
    min_dur_ms: f64,
) {
    if (name.len == 0) return;
    const pdata = getGlobalPerfData(ctx) ?? return;
    const prev_len = pdata.entries.len;
    recordResourceTimingIntoPerf(ctx, pdata, name, initiator_type, false, 0, 0, tao_allowed, "");
    if (min_dur_ms > 0.0 && pdata.entries.len > prev_len) {
        if (data := getResourcePtr(ctx, pdata.entries[pdata.entries.len - 1])) {
            if (data.duration < min_dur_ms) {
                data.duration = min_dur_ms;
                data.response_end = data.start_time + min_dur_ms;
            }
        }
    }
}

pub fn recordResourceTimingForWindow(
    ctx: *JSContext,
    owner_win: JSValue,
    name: []const u8,
    initiator_type: []const u8,
    start_mono_ns: u64,
) {
    recordResourceTimingForWindowTao(ctx, owner_win, name, initiator_type, start_mono_ns, false);
}

@tls let g_next_rt_is_revalidated: bool = false;
@tls let g_next_rt_had_redirect: bool = false;

pub fn recordResourceTimingForWindowTaoStatus(
    ctx: *JSContext,
    owner_win: JSValue,
    name: []const u8,
    initiator_type: []const u8,
    start_mono_ns: u64,
    tao_allowed: bool,
    status: u32,
) {
    const prev = g_next_rt_is_revalidated;
    g_next_rt_is_revalidated = (status == 304);
    recordResourceTimingForWindowFull(ctx, owner_win, name, initiator_type, start_mono_ns, tao_allowed, 0, "");
    g_next_rt_is_revalidated = prev;
}

pub fn recordResourceTimingForWindowTaoStatusRedirect(
    ctx: *JSContext,
    owner_win: JSValue,
    name: []const u8,
    initiator_type: []const u8,
    start_mono_ns: u64,
    tao_allowed: bool,
    status: u32,
    had_redirect: bool,
) {
    const prev_r = g_next_rt_had_redirect;
    g_next_rt_had_redirect = had_redirect;
    recordResourceTimingForWindowTaoStatus(ctx, owner_win, name, initiator_type, start_mono_ns, tao_allowed, status);
    g_next_rt_had_redirect = prev_r;
}

pub fn recordResourceTimingForWindowTao(
    ctx: *JSContext,
    owner_win: JSValue,
    name: []const u8,
    initiator_type: []const u8,
    start_mono_ns: u64,
    tao_allowed: bool,
) {
    recordResourceTimingForWindowFull(ctx, owner_win, name, initiator_type, start_mono_ns, tao_allowed, 0, "");
}

pub fn recordResourceTimingForWindowFull(
    ctx: *JSContext,
    owner_win: JSValue,
    name: []const u8,
    initiator_type: []const u8,
    start_mono_ns: u64,
    tao_allowed: bool,
    body_size: usize,
    next_hop_protocol: []const u8,
) {
    if (name.len == 0) return;
    let pdata_opt: (*PerfData)? = null;
    if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
        const perf_val = unsafe { JS_GetPropertyStr(ctx, owner_win, "performance") };
        if (jsIsException(perf_val)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (perf_val.tag == JS_TAG_OBJECT && !jsIsNull(perf_val)) {
                pdata_opt = getPerfPtr(ctx, perf_val);
            }
            JS_FreeValue(ctx, perf_val);
        }
    }
    const pdata = pdata_opt ?? getGlobalPerfData(ctx) ?? return;
    recordResourceTimingIntoPerfWithOwner(ctx, pdata, owner_win, name, initiator_type, false, start_mono_ns, body_size, tao_allowed, next_hop_protocol, "");
}

pub fn recordResourceTimingForWindowWithContentType(
    ctx: *JSContext,
    owner_win: JSValue,
    name: []const u8,
    initiator_type: []const u8,
    start_mono_ns: u64,
    tao_allowed: bool,
    body_size: usize,
    next_hop_protocol: []const u8,
    content_type: []const u8,
) {
    recordResourceTimingForWindowWithContentTypeAndSwCrossOrigin(ctx, owner_win, name, initiator_type, start_mono_ns, tao_allowed, body_size, next_hop_protocol, content_type, false);
}

pub fn recordResourceTimingForWindowWithContentTypeAndSwCrossOrigin(
    ctx: *JSContext,
    owner_win: JSValue,
    name: []const u8,
    initiator_type: []const u8,
    start_mono_ns: u64,
    tao_allowed: bool,
    body_size: usize,
    next_hop_protocol: []const u8,
    content_type: []const u8,
    sw_cross_origin: bool,
) {
    if (name.len == 0) return;
    let pdata_opt: (*PerfData)? = null;
    if (owner_win.tag == JS_TAG_OBJECT && !jsIsNull(owner_win)) {
        const perf_val = unsafe { JS_GetPropertyStr(ctx, owner_win, "performance") };
        if (jsIsException(perf_val)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (perf_val.tag == JS_TAG_OBJECT && !jsIsNull(perf_val)) {
                pdata_opt = getPerfPtr(ctx, perf_val);
            }
            JS_FreeValue(ctx, perf_val);
        }
    }
    const pdata = pdata_opt ?? getGlobalPerfData(ctx) ?? return;
    recordResourceTimingIntoPerfWithOwnerAndSwCrossOrigin(ctx, pdata, owner_win, name, initiator_type, false, start_mono_ns, body_size, tao_allowed, next_hop_protocol, content_type, sw_cross_origin);
}

fn minimizeResourceContentType(raw_ct: []const u8, out_buf: []u8): []const u8 {
    if (raw_ct.len == 0) return "";
    let mime_opt = extractFromCombinedHeader(std.heap.c_allocator, raw_ct);
    if (mime_opt == null) return "";
    defer mime_opt.?.deinit();
    const ess = mime_opt.?.essence_buf.items;
    if (ess.len == 0) return "";
    if (isJavascript(ess)) return "text/javascript";
    if (isJson(ess)) return "application/json";
    if (std.mem.eql(u8, ess, "image/svg+xml")) return "image/svg+xml";
    if (isXml(ess)) return "application/xml";
    if (std.mem.eql(u8, ess, "image/jpe")) return "";
    if (isHtml(ess) || isCss(ess) || isFont(ess) || isImage(ess) || isAudioOrVideo(ess) || isWebAssembly(ess) || isTextMime(ess)) {
        const n = @min(ess.len, out_buf.len);
        @memcpy(out_buf[0..n], ess[0..n]);
        return out_buf[0..n];
    }
    return "";
}

pub fn recordResourceTimingWithBlocking(ctx: *JSContext, name: []const u8, initiator_type: []const u8, render_blocking: bool) {
    if (name.len == 0) return;
    const pdata = getGlobalPerfData(ctx) ?? return;
    recordResourceTimingIntoPerf(ctx, pdata, name, initiator_type, render_blocking, 0, 0, false, "");
}

fn perfHexVal(b: u8): u8? {
    if (b >= '0' && b <= '9') return b - '0';
    if (b >= 'a' && b <= 'f') return b - 'a' + 10;
    if (b >= 'A' && b <= 'F') return b - 'A' + 10;
    return null;
}

fn perfTrimAscii(s: []const u8): []const u8 {
    let a: usize = 0;
    let b: usize = s.len;
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) : (a += 1) {}
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) : (b -= 1) {}
    return s[a..b];
}

fn perfIsTaoHeaderAllowed(doc_origin: []const u8, tao_hdr: []const u8): bool {
    if (tao_hdr.len == 0) return false;
    let start: usize = 0;
    while (start <= tao_hdr.len) {
        let end = start;
        while (end < tao_hdr.len && tao_hdr[end] != ',') : (end += 1) {}
        const token = perfTrimAscii(tao_hdr[start..end]);
        if (std.mem.eql(u8, token, "*")) return true;
        if (doc_origin.len > 0 && !std.mem.eql(u8, doc_origin, "null") && std.ascii.eqlIgnoreCase(token, doc_origin)) {
            return true;
        }
        if (end >= tao_hdr.len) break;
        start = end + 1;
    }
    return false;
}

fn perfUrlPipeAllowsTimingOrigin(ctx: *JSContext, url: []const u8): bool {
    const qpos = std.mem.indexOfScalar(u8, url, '?') ?? return false;
    let query = url[qpos + 1 ..];
    if (hpos := std.mem.indexOfScalar(u8, query, '#')) {
        query = query[0..hpos];
    }
    if (std.mem.indexOf(u8, query, "pipe=") == null) return false;

    let doc_origin_loaded = false;
    let doc_origin: []u8 = emptyU8Slice();
    defer if (doc_origin_loaded) freeBytesC(doc_origin);

    let pstart: usize = 0;
    while (pstart < query.len) {
        let pend = pstart;
        while (pend < query.len && query[pend] != '&') : (pend += 1) {}
        const part = query[pstart..pend];
        pstart = pend + 1;
        if (!std.mem.startsWith(u8, part, "pipe=")) continue;
        const raw = part[5..];
        let dec_buf: [1024]u8 = [0; 1024];
        let dec_len: usize = 0;
        let ri: usize = 0;
        while (ri < raw.len && dec_len < dec_buf.len) {
            if (raw[ri] == '%' && ri + 2 < raw.len) {
                if (hi := perfHexVal(raw[ri + 1])) {
                    if (lo := perfHexVal(raw[ri + 2])) {
                        dec_buf[dec_len] = (hi << 4) | lo;
                        dec_len += 1;
                        ri += 3;
                        continue;
                    }
                }
            }
            dec_buf[dec_len] = raw[ri];
            dec_len += 1;
            ri += 1;
        }
        const pipe_val = dec_buf[0..dec_len];
        let sstart: usize = 0;
        while (sstart <= pipe_val.len) {
            let send = sstart;
            while (send < pipe_val.len && pipe_val[send] != '|') : (send += 1) {}
            const seg = perfTrimAscii(pipe_val[sstart..send]);
            if (seg.len > 8 && std.ascii.eqlIgnoreCase(seg[0..7], "header(") && seg[seg.len - 1] == ')') {
                const inner = seg[7 .. seg.len - 1];
                if (cpos := std.mem.indexOfScalar(u8, inner, ',')) {
                    const hname = perfTrimAscii(inner[0..cpos]);
                    if (std.ascii.eqlIgnoreCase(hname, "timing-allow-origin")) {
                        const hval = perfTrimAscii(inner[cpos + 1 ..]);
                        if (!doc_origin_loaded) {
                            doc_origin_loaded = true;
                            const global = JS_GetGlobalObject(ctx);
                            const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
                            if (loc.tag == JS_TAG_OBJECT) {
                                const orig_val = unsafe { JS_GetPropertyStr(ctx, loc, "origin") };
                                if (orig_val.tag == JS_TAG_STRING) {
                                    doc_origin = jsValToCAllocString(ctx, orig_val);
                                }
                                JS_FreeValue(ctx, orig_val);
                            }
                            JS_FreeValue(ctx, loc);
                            JS_FreeValue(ctx, global);
                        }
                        if (perfIsTaoHeaderAllowed(doc_origin, hval)) return true;
                    }
                }
            }
            if (send >= pipe_val.len) break;
            sstart = send + 1;
        }
    }
    return false;
}

pub fn recordResourceTimingWithSizes(
    ctx: *JSContext,
    name: []const u8,
    initiator_type: []const u8,
    render_blocking: bool,
    body_size: usize,
) {
    if (name.len == 0) return;
    let pdata_opt: (*PerfData)? = null;
    const g = JS_GetGlobalObject(ctx);
    const stk = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_active_window_stack") };
    if (jsIsException(stk)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else if (stk.tag == JS_TAG_OBJECT && !jsIsNull(stk)) {
        const len_v = unsafe { JS_GetPropertyStr(ctx, stk, "length") };
        let stk_len_f: f64 = 0.0;
        if (!jsIsException(len_v) && !jsIsUndefined(len_v) && !jsIsNull(len_v)) {
            * = JS_ToFloat64(ctx, &stk_len_f, len_v);
        } else if (jsIsException(len_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        }
        const stk_len: i32 = @intFromFloat(stk_len_f);
        JS_FreeValue(ctx, len_v);
        if (stk_len > 0) {
            const top_w = JS_GetPropertyUint32(ctx, stk, @as(u32, @intCast(stk_len - 1)));
            if (jsIsException(top_w)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else if (top_w.tag == JS_TAG_OBJECT && !jsIsNull(top_w)) {
                const pw = unsafe { JS_GetPropertyStr(ctx, top_w, "performance") };
                if (jsIsException(pw)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    if (pw.tag == JS_TAG_OBJECT && !jsIsNull(pw)) {
                        pdata_opt = getPerfPtr(ctx, pw);
                    }
                    JS_FreeValue(ctx, pw);
                }
            }
            JS_FreeValue(ctx, top_w);
        }
        JS_FreeValue(ctx, stk);
    } else {
        JS_FreeValue(ctx, stk);
    }
    JS_FreeValue(ctx, g);
    const pdata = pdata_opt ?? getGlobalPerfData(ctx) ?? return;
    const tao_allowed = perfUrlPipeAllowsTimingOrigin(ctx, name);
    recordResourceTimingIntoPerf(ctx, pdata, name, initiator_type, render_blocking, 0, body_size, tao_allowed, "");
}

fn getPerfResourceProtoFromWin(ctx: *JSContext, win: JSValue): JSValue {
    if (win.tag != JS_TAG_OBJECT || jsIsNull(win)) return jsUndefined();
    const ctor = unsafe { JS_GetPropertyStr(ctx, win, "PerformanceResourceTiming") };
    if (jsIsException(ctor)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, ctor);
    if (ctor.tag != JS_TAG_OBJECT || jsIsNull(ctor)) return jsUndefined();
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    if (jsIsException(proto)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    if (proto.tag == JS_TAG_OBJECT && !jsIsNull(proto)) return proto;
    JS_FreeValue(ctx, proto);
    return jsUndefined();
}

fn ensurePerfResourceProto(ctx: *JSContext, obj: JSValue, owner_win: JSValue) {
    const et = unsafe { JS_GetPropertyStr(ctx, obj, "entryType") };
    if (jsIsException(et)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else if (!jsIsUndefined(et)) {
        JS_FreeValue(ctx, et);
        return;
    } else {
        JS_FreeValue(ctx, et);
    }
    let proto = getPerfResourceProtoFromWin(ctx, owner_win);
    if (proto.tag != JS_TAG_OBJECT || jsIsNull(proto)) {
        JS_FreeValue(ctx, proto);
        const global = JS_GetGlobalObject(ctx);
        proto = getPerfResourceProtoFromWin(ctx, global);
        JS_FreeValue(ctx, global);
    }
    if (proto.tag == JS_TAG_OBJECT && !jsIsNull(proto)) {
        const rc = JS_SetPrototype(ctx, obj, proto);
        if (rc < 0) JS_FreeValue(ctx, JS_GetException(ctx));
    }
    JS_FreeValue(ctx, proto);
}

fn recordResourceTimingIntoPerf(
    ctx: *JSContext,
    pdata: *PerfData,
    name: []const u8,
    initiator_type: []const u8,
    render_blocking: bool,
    start_mono_ns: u64,
    body_size: usize,
    tao_allowed: bool,
    next_hop_protocol: []const u8,
) {
    recordResourceTimingIntoPerfWithOwner(
        ctx,
        pdata,
        jsUndefined(),
        name,
        initiator_type,
        render_blocking,
        start_mono_ns,
        body_size,
        tao_allowed,
        next_hop_protocol,
        "",
    );
}

fn recordResourceTimingIntoPerfWithOwner(
    ctx: *JSContext,
    pdata: *PerfData,
    owner_win: JSValue,
    name: []const u8,
    initiator_type: []const u8,
    render_blocking: bool,
    start_mono_ns: u64,
    body_size: usize,
    tao_allowed: bool,
    next_hop_protocol: []const u8,
    content_type: []const u8,
) {
    recordResourceTimingIntoPerfWithOwnerAndSwCrossOrigin(ctx, pdata, owner_win, name, initiator_type, render_blocking, start_mono_ns, body_size, tao_allowed, next_hop_protocol, content_type, false);
}

fn recordResourceTimingIntoPerfWithOwnerAndSwCrossOrigin(
    ctx: *JSContext,
    pdata: *PerfData,
    owner_win: JSValue,
    name: []const u8,
    initiator_type: []const u8,
    render_blocking: bool,
    start_mono_ns: u64,
    body_size: usize,
    tao_allowed: bool,
    next_hop_protocol: []const u8,
    content_type: []const u8,
    sw_cross_origin: bool,
) {
    const data = allocPerfEntryData() ?? return;
    const obj = JS_NewObjectClass(ctx, g_perf_resource_class_id);
    if (jsIsException(obj)) {
        freeBytesC(data.name);
        freeBytesC(data.entry_type);
        freeBytesC(data.initiator_type);
        freeBytesC(data.initiator_url);
        freeBytesC(data.content_type);
        unsafe { std.heap.c_allocator.destroy(data); }
        return;
    }
    const isolated = isCtxCrossOriginIsolated(ctx);
    const now_ms = monotonicNowMs(pdata.origin_mono_ns, isolated);
    let start_ms = now_ms;
    if (start_mono_ns > 0) {
        const cand = monotonicNsToMs(start_mono_ns, pdata.origin_mono_ns, isolated);
        start_ms = if (cand <= now_ms) cand else now_ms;
    }
    const dur_ms = if (now_ms >= start_ms) now_ms - start_ms else 0.0;
    const same_origin = isSameOriginUrl(ctx, name);
    data.name = dupeBytesC(name);
    data.entry_type = dupeBytesC("resource");
    data.initiator_type = dupeBytesC(initiator_type);
    data.initiator_url = getInitiatorUrlC(ctx);
    data.render_blocking = render_blocking;
    data.start_time = start_ms;
    data.duration = dur_ms;
    data.fetch_start = start_ms;
    if (sw_cross_origin && !tao_allowed) {
        data.domain_lookup_start = start_ms;
        data.domain_lookup_end = start_ms;
        data.connect_start = start_ms;
        data.connect_end = start_ms;
        data.secure_connection_start = start_ms;
        data.response_start = start_ms;
        data.transfer_size = 300.0;
        data.redirect_start = 0.0;
        data.redirect_end = 0.0;
        data.encoded_body_size = 0.0;
        data.decoded_body_size = 0.0;
    } else if (same_origin || tao_allowed) {
        if (next_hop_protocol.len > 0) {
            data.next_hop_protocol = dupeBytesC(next_hop_protocol);
        }
        if (content_type.len > 0) {
            let min_buf: [256]u8 = undefined;
            const min_ct = minimizeResourceContentType(content_type, &min_buf);
            if (min_ct.len > 0) {
                data.content_type = dupeBytesC(min_ct);
            }
        }
        data.domain_lookup_start = start_ms;
        data.domain_lookup_end = start_ms;
        data.connect_start = start_ms;
        data.connect_end = start_ms;
        if (std.ascii.startsWithIgnoreCase(name, "https://") || std.mem.indexOf(u8, name, "redirect=https://") != null) {
            data.secure_connection_start = start_ms;
        }
        if (g_next_rt_had_redirect) {
            data.redirect_start = start_ms;
            data.redirect_end = start_ms;
        }
        data.request_start = start_ms;
        data.response_start = now_ms;
        let is_mem_cache_hit = false;
        let ei: usize = 0;
        if (!g_next_rt_is_revalidated) {
            while (ei < pdata.entries.len) : (ei += 1) {
                if (prev := getResourcePtr(ctx, pdata.entries[ei])) {
                    if (std.mem.eql(u8, prev.entry_type, "resource") &&
                        std.mem.eql(u8, prev.initiator_type, initiator_type) &&
                        std.mem.eql(u8, prev.name, name)) {
                        is_mem_cache_hit = true;
                        break;
                    }
                }
            }
        }
        if (std.mem.eql(u8, initiator_type, "script")) {
            let kbuf: [2049]u8 = undefined;
            if (name.len < kbuf.len) {
                @memcpy(kbuf[0..name.len], name);
                kbuf[name.len] = 0;
                const g_mc = JS_GetGlobalObject(ctx);
                defer JS_FreeValue(ctx, g_mc);
                let mc_map = unsafe { JS_GetPropertyStr(ctx, g_mc, "_capsurf_script_mem_cache") };
                if (mc_map.tag != JS_TAG_OBJECT) {
                    JS_FreeValue(ctx, mc_map);
                    mc_map = JS_NewObject(ctx);
                    * = unsafe { JS_SetPropertyStr(ctx, g_mc, "_capsurf_script_mem_cache", JS_DupValue(ctx, mc_map)) };
                }
                if (mc_map.tag == JS_TAG_OBJECT) {
                    const prev_mc = unsafe { JS_GetPropertyStr(ctx, mc_map, kbuf[0..name.len :0].ptr) };
                    if (jsToBool(ctx, prev_mc)) {
                        is_mem_cache_hit = true;
                    } else {
                        * = unsafe { JS_SetPropertyStr(ctx, mc_map, kbuf[0..name.len :0].ptr, jsBool(true)) };
                    }
                    JS_FreeValue(ctx, prev_mc);
                }
                JS_FreeValue(ctx, mc_map);
            }
        }
        if (body_size > 0) {
            const size_f = @as(f64, @floatFromInt(body_size));
            data.encoded_body_size = size_f;
            data.decoded_body_size = size_f;
            data.transfer_size = if (is_mem_cache_hit) 0.0 else size_f + 300.0;
        } else {
            data.transfer_size = if (is_mem_cache_hit) 0.0 else 300.0;
        }
    }
    data.response_end = now_ms;
    * = JS_SetOpaque(obj, data);
    ensurePerfResourceProto(ctx, obj, owner_win);
    notifyPerfObservers(ctx, pdata, OBS_TYPE_RESOURCE, obj);
    const is_full = !canAddResourceTimingEntry(ctx, pdata);
    if (is_full || pdata.buffer_full_task_queued || pdata.secondary_entries.len > 0) {
        pdata.secondary_entries = pushJsValList(pdata.secondary_entries, &pdata.secondary_cap, obj);
        if (!pdata.buffer_full_task_queued) {
            pdata.buffer_full_task_queued = true;
            const global = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global);
            const perf_val = unsafe { JS_GetPropertyStr(ctx, global, "performance") };
            defer JS_FreeValue(ctx, perf_val);
            const set_timeout = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
            defer JS_FreeValue(ctx, set_timeout);
            if (JS_IsFunction(ctx, set_timeout) && perf_val.tag == JS_TAG_OBJECT) {
                let fdata: [1]JSValue = [perf_val];
                const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_perf_buffer_full_cb, "perfBufferFull", 0, 0, 1, @ptrCast(&fdata[0])) };
                let args: [2]JSValue = [cb, jsInt(0)];
                const tr = unsafe { JS_Call(ctx, set_timeout, global, 2, @ptrCast(&args)) };
                JS_FreeValue(ctx, cb);
                if (jsIsException(tr)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    JS_FreeValue(ctx, tr);
                }
            } else {
                if (jsIsException(set_timeout)) JS_FreeValue(ctx, JS_GetException(ctx));
                pdata.buffer_full_task_queued = false;
                if (pdata.secondary_entries.len > 0) {
                    const rem = pdata.secondary_entries.len;
                    pdata.dropped_resource_count += @as(u64, @intCast(rem));
                    let si: usize = 0;
                    while (si < rem) : (si += 1) {
                        JS_FreeValue(ctx, pdata.secondary_entries[si]);
                    }
                    pdata.secondary_entries = unsafe { pdata.secondary_entries.ptr[0..0] };
                }
            }
        }
    } else {
        pdata.entries = pushJsValList(pdata.entries, &pdata.entries_cap, obj);
    }
}

@c fn qjs_perf_res_get_initiator_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsNewString(ctx, d.initiator_type);
    return jsException();
}
@c fn qjs_perf_res_get_next_hop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsNewString(ctx, d.next_hop_protocol);
    return jsException();
}
fn syncNavTimingWorkerStart(ctx: *JSContext, this_val: JSValue, d: *PerfEntryData) {
    if (d.worker_start > 0.0) return;
    if (getNavTimingPtr(ctx, this_val) == null) return;
    let has_ctrl = false;
    const win = readOwnerOrGlobalWindow(ctx, this_val);
    if (win.tag == JS_TAG_OBJECT && !jsIsNull(win)) {
        const nav = unsafe { JS_GetPropertyStr(ctx, win, "navigator") };
        if (jsIsException(nav)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (nav.tag == JS_TAG_OBJECT && !jsIsNull(nav)) {
                const sw = unsafe { JS_GetPropertyStr(ctx, nav, "serviceWorker") };
                if (jsIsException(sw)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    if (sw.tag == JS_TAG_OBJECT && !jsIsNull(sw)) {
                        const ctrl = unsafe { JS_GetPropertyStr(ctx, sw, "controller") };
                        if (jsIsException(ctrl)) {
                            JS_FreeValue(ctx, JS_GetException(ctx));
                        } else {
                            if (ctrl.tag == JS_TAG_OBJECT && !jsIsNull(ctrl)) {
                                has_ctrl = true;
                            }
                            JS_FreeValue(ctx, ctrl);
                        }
                    }
                    JS_FreeValue(ctx, sw);
                }
            }
            JS_FreeValue(ctx, nav);
        }
    }
    let sw_ws_abs: f64 = 0.0;
    let sw_fs_abs: f64 = 0.0;
    let win_time_origin: f64 = 0.0;
    if (win.tag == JS_TAG_OBJECT && !jsIsNull(win)) {
        const ws_v = unsafe { JS_GetPropertyStr(ctx, win, "__capsurf_sw_nav_worker_start") };
        if (jsIsException(ws_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            * = JS_ToFloat64(ctx, &sw_ws_abs, ws_v);
            JS_FreeValue(ctx, ws_v);
        }
        const fs_v = unsafe { JS_GetPropertyStr(ctx, win, "__capsurf_sw_nav_fetch_start") };
        if (jsIsException(fs_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            * = JS_ToFloat64(ctx, &sw_fs_abs, fs_v);
            JS_FreeValue(ctx, fs_v);
        }
        const perf_v = unsafe { JS_GetPropertyStr(ctx, win, "performance") };
        if (jsIsException(perf_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (perf_v.tag == JS_TAG_OBJECT && !jsIsNull(perf_v)) {
            const to_v = unsafe { JS_GetPropertyStr(ctx, perf_v, "timeOrigin") };
            if (jsIsException(to_v)) {
                JS_FreeValue(ctx, JS_GetException(ctx));
            } else {
                * = JS_ToFloat64(ctx, &win_time_origin, to_v);
                JS_FreeValue(ctx, to_v);
            }
            JS_FreeValue(ctx, perf_v);
        } else {
            JS_FreeValue(ctx, perf_v);
        }
    }
    JS_FreeValue(ctx, win);

    if (!has_ctrl && d.name.len > 0) {
        const global = JS_GetGlobalObject(ctx);
        const find_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_sw_find_controller_for_url") };
        if (jsIsException(find_fn)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            if (JS_IsFunction(ctx, find_fn)) {
                let fargs: [1]JSValue = [jsNewString(ctx, d.name)];
                const res = unsafe { JS_Call(ctx, find_fn, global, 1, @ptrCast(&fargs[0])) };
                JS_FreeValue(ctx, fargs[0]);
                if (jsIsException(res)) {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                } else {
                    let wid_f: f64 = 0.0;
                    if (JS_ToFloat64(ctx, &wid_f, res) == 0 && wid_f > 0.0) {
                        has_ctrl = true;
                    }
                    JS_FreeValue(ctx, res);
                }
            }
            JS_FreeValue(ctx, find_fn);
        }
        JS_FreeValue(ctx, global);
    }

    if (has_ctrl && d.worker_start <= 0.0) {
        if (sw_ws_abs > 0.0 && win_time_origin > 0.0) {
            d.worker_start = if (sw_ws_abs > win_time_origin) (sw_ws_abs - win_time_origin) else 0.0;
            if (sw_fs_abs > 0.0) {
                const fs_rel = if (sw_fs_abs > win_time_origin) (sw_fs_abs - win_time_origin) else 0.0;
                d.fetch_start = if (fs_rel >= d.worker_start) fs_rel else d.worker_start;
            }
            return;
        }
        let ws: f64 = 0.5;
        if (d.fetch_start > d.start_time) {
            if (d.fetch_start < ws) {
                ws = d.start_time + (d.fetch_start - d.start_time) * 0.5;
            }
        } else {
            ws = d.start_time + 0.5;
            if (d.request_start > d.start_time && ws > d.request_start) {
                ws = d.start_time + (d.request_start - d.start_time) * 0.5;
            }
            d.fetch_start = ws;
        }
        d.worker_start = ws;
    }
}

@c fn qjs_perf_res_get_worker_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) {
        syncNavTimingWorkerStart(ctx, this_val, d);
        return jsFloat(d.worker_start);
    }
    return jsException();
}
@c fn qjs_perf_res_get_redirect_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.redirect_start);
    return jsException();
}
@c fn qjs_perf_res_get_redirect_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.redirect_end);
    return jsException();
}
@c fn qjs_perf_res_get_fetch_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) {
        syncNavTimingWorkerStart(ctx, this_val, d);
        return jsFloat(d.fetch_start);
    }
    return jsException();
}
@c fn qjs_perf_res_get_dns_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.domain_lookup_start);
    return jsException();
}
@c fn qjs_perf_res_get_dns_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.domain_lookup_end);
    return jsException();
}
@c fn qjs_perf_res_get_connect_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.connect_start);
    return jsException();
}
@c fn qjs_perf_res_get_connect_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.connect_end);
    return jsException();
}
@c fn qjs_perf_res_get_ssl_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.secure_connection_start);
    return jsException();
}
@c fn qjs_perf_res_get_req_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.request_start);
    return jsException();
}
@c fn qjs_perf_res_get_res_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.response_start);
    return jsException();
}
@c fn qjs_perf_res_get_res_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.response_end);
    return jsException();
}
@c fn qjs_perf_res_get_transfer_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.transfer_size);
    return jsException();
}
@c fn qjs_perf_res_get_encoded_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.encoded_body_size);
    return jsException();
}
@c fn qjs_perf_res_get_decoded_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.decoded_body_size);
    return jsException();
}
@c fn qjs_perf_res_get_initiator_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsNewString(ctx, d.initiator_url);
    return jsException();
}
@c fn qjs_perf_res_get_render_blocking_status(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) {
        return jsNewString(ctx, if (d.render_blocking) "blocking" else "non-blocking");
    }
    return jsException();
}
@c fn qjs_perf_res_get_first_interim_response_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (getResourcePtr(ctx, this_val) != null) return jsFloat(0.0);
    return jsException();
}
@c fn qjs_perf_res_get_final_response_headers_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsFloat(d.response_start);
    return jsException();
}
@c fn qjs_perf_res_get_response_status(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (getResourcePtr(ctx, this_val) != null) return jsInt(0);
    return jsException();
}
@c fn qjs_perf_res_get_content_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) return jsNewString(ctx, d.content_type);
    return jsException();
}
@c fn qjs_perf_res_get_server_timing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (getResourcePtr(ctx, this_val) != null) return JS_NewArray(ctx);
    return jsException();
}

@c fn qjs_perf_res_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getResourcePtr(ctx, this_val)) {
        const obj = JS_NewObject(ctx);
        if (jsIsException(obj)) return obj;
        unsafe {
            * = JS_SetPropertyStr(ctx, obj, "name", jsNewString(ctx, d.name));
            * = JS_SetPropertyStr(ctx, obj, "entryType", jsNewString(ctx, d.entry_type));
            * = JS_SetPropertyStr(ctx, obj, "startTime", jsFloat(d.start_time));
            * = JS_SetPropertyStr(ctx, obj, "duration", jsFloat(d.duration));
            * = JS_SetPropertyStr(ctx, obj, "initiatorType", jsNewString(ctx, d.initiator_type));
            * = JS_SetPropertyStr(ctx, obj, "nextHopProtocol", jsNewString(ctx, d.next_hop_protocol));
            * = JS_SetPropertyStr(ctx, obj, "renderBlockingStatus", jsNewString(ctx, if (d.render_blocking) "blocking" else "non-blocking"));
            * = JS_SetPropertyStr(ctx, obj, "workerStart", jsFloat(d.worker_start));
            * = JS_SetPropertyStr(ctx, obj, "redirectStart", jsFloat(d.redirect_start));
            * = JS_SetPropertyStr(ctx, obj, "redirectEnd", jsFloat(d.redirect_end));
            * = JS_SetPropertyStr(ctx, obj, "fetchStart", jsFloat(d.fetch_start));
            * = JS_SetPropertyStr(ctx, obj, "domainLookupStart", jsFloat(d.domain_lookup_start));
            * = JS_SetPropertyStr(ctx, obj, "domainLookupEnd", jsFloat(d.domain_lookup_end));
            * = JS_SetPropertyStr(ctx, obj, "connectStart", jsFloat(d.connect_start));
            * = JS_SetPropertyStr(ctx, obj, "secureConnectionStart", jsFloat(d.secure_connection_start));
            * = JS_SetPropertyStr(ctx, obj, "connectEnd", jsFloat(d.connect_end));
            * = JS_SetPropertyStr(ctx, obj, "requestStart", jsFloat(d.request_start));
            * = JS_SetPropertyStr(ctx, obj, "responseStart", jsFloat(d.response_start));
            * = JS_SetPropertyStr(ctx, obj, "firstInterimResponseStart", jsFloat(0.0));
            * = JS_SetPropertyStr(ctx, obj, "finalResponseHeadersStart", jsFloat(d.response_start));
            * = JS_SetPropertyStr(ctx, obj, "responseEnd", jsFloat(d.response_end));
            * = JS_SetPropertyStr(ctx, obj, "transferSize", jsFloat(d.transfer_size));
            * = JS_SetPropertyStr(ctx, obj, "encodedBodySize", jsFloat(d.encoded_body_size));
            * = JS_SetPropertyStr(ctx, obj, "decodedBodySize", jsFloat(d.decoded_body_size));
            * = JS_SetPropertyStr(ctx, obj, "responseStatus", jsInt(0));
            * = JS_SetPropertyStr(ctx, obj, "contentType", jsNewString(ctx, d.content_type));
            * = JS_SetPropertyStr(ctx, obj, "initiatorUrl", jsNewString(ctx, d.initiator_url));
            * = JS_SetPropertyStr(ctx, obj, "serverTiming", JS_NewArray(ctx));
        }
        return obj;
    }
    return jsException();
}

// ---------------------------------------------------------------------------
// PerformanceNavigationTiming
// ---------------------------------------------------------------------------

fn readOwnerOrGlobalWindow(ctx: *JSContext, this_val: JSValue): JSValue {
    if (this_val.tag == JS_TAG_OBJECT) {
        const owner = unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_ownerWindow") };
        if (jsIsException(owner)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else if (owner.tag == JS_TAG_OBJECT) {
            return owner;
        } else {
            JS_FreeValue(ctx, owner);
        }
    }
    return JS_GetGlobalObject(ctx);
}

fn attachOwnerWindowProp(ctx: *JSContext, target: JSValue, owner_win: JSValue) {
    if (target.tag != JS_TAG_OBJECT || owner_win.tag != JS_TAG_OBJECT) return;
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, target, "__capsurf_ownerWindow", JS_DupValue(ctx, owner_win), 0);
    }
}

fn resolveNavTimingNameVal(ctx: *JSContext, this_val: JSValue, data: *PerfEntryData): JSValue {
    if (!data.has_custom_name) {
        const win = readOwnerOrGlobalWindow(ctx, this_val);
        defer JS_FreeValue(ctx, win);
        const loc = unsafe { JS_GetPropertyStr(ctx, win, "location") };
        defer JS_FreeValue(ctx, loc);
        if (loc.tag == JS_TAG_OBJECT) {
            const href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
            if (href.tag == JS_TAG_STRING) {
                let len: usize = 0;
                const p = JS_ToCStringLen2(ctx, &len, href, 0);
                if (p != null) {
                    JS_FreeCString(ctx, p);
                    if (len > 0) return href;
                }
            }
            JS_FreeValue(ctx, href);
        }
    }
    if (data.name.len > 0) return jsNewString(ctx, data.name);
    return jsNewString(ctx, "about:blank");
}

fn makeNavigationTimingInstance(ctx: *JSContext, name: []const u8, nav_type: []const u8): JSValue {
    const data = allocPerfEntryData() ?? return webidlThrowTypeError(ctx, "Out of memory");
    const obj = JS_NewObjectClass(ctx, g_perf_nav_timing_class_id);
    if (jsIsException(obj)) {
        unsafe { std.heap.c_allocator.destroy(data); }
        return obj;
    }
    data.name = dupeBytesC(name);
    data.entry_type = dupeBytesC("navigation");
    data.initiator_type = dupeBytesC("navigation");
    data.next_hop_protocol = dupeBytesC("http/1.1");
    data.nav_type = dupeBytesC(nav_type);
    data.start_time = 0.0;
    data.fetch_start = 0.0;
    data.domain_lookup_start = 0.0;
    data.domain_lookup_end = 0.0;
    data.connect_start = 0.0;
    data.connect_end = 0.0;
    data.request_start = 1.0;
    data.response_start = 2.0;
    data.response_end = 3.0;
    data.dom_interactive = 4.0;
    data.dom_content_loaded_event_start = 4.0;
    data.dom_content_loaded_event_end = 5.0;
    data.dom_complete = 6.0;
    data.load_event_start = 6.0;
    data.load_event_end = 7.0;
    data.duration = 7.0;
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_perf_nav_timing_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const data = allocPerfEntryData() ?? return webidlThrowTypeError(ctx, "Out of memory");
    const obj = JS_NewObjectClass(ctx, g_perf_nav_timing_class_id);
    if (jsIsException(obj)) {
        unsafe { std.heap.c_allocator.destroy(data); }
        return obj;
    }
    const name_val = getArg(argc, argv, 0);
    const opts_val = getArg(argc, argv, 1);
    initResourceDataFromOpts(ctx, data, name_val, opts_val);
    freeBytesC(data.entry_type);
    data.entry_type = dupeBytesC("navigation");
    if (data.initiator_type.len == 0) {
        data.initiator_type = dupeBytesC("navigation");
    }
    if (opts_val.tag == JS_TAG_OBJECT) {
        const type_val = unsafe { JS_GetPropertyStr(ctx, opts_val, "type") };
        if (!jsIsUndefined(type_val) && !jsIsNull(type_val) && !jsIsException(type_val)) {
            data.nav_type = jsValToCAllocString(ctx, type_val);
        } else {
            data.nav_type = dupeBytesC("navigate");
        }
        JS_FreeValue(ctx, type_val);
    } else {
        data.nav_type = dupeBytesC("navigate");
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_perf_nav_timing_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return resolveNavTimingNameVal(ctx, this_val, d);
    return jsException();
}

@c fn qjs_perf_nav_timing_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc == 0) return jsUndefined();
    if (d := getNavTimingPtr(ctx, this_val)) {
        freeBytesC(d.name);
        d.name = jsValToCAllocString(ctx, getArg(argc, argv, 0));
        d.has_custom_name = true;
        return jsUndefined();
    }
    return jsException();
}

@c fn qjs_perf_nav_timing_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsNewString(ctx, d.nav_type);
    return jsException();
}
@c fn qjs_perf_nav_timing_get_redirect_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsFloat(d.redirect_count);
    return jsException();
}
@c fn qjs_perf_nav_timing_get_unload_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsFloat(d.unload_event_start);
    return jsException();
}
@c fn qjs_perf_nav_timing_get_unload_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsFloat(d.unload_event_end);
    return jsException();
}
@c fn qjs_perf_nav_timing_get_dom_interactive(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsFloat(d.dom_interactive);
    return jsException();
}
@c fn qjs_perf_nav_timing_get_dcl_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsFloat(d.dom_content_loaded_event_start);
    return jsException();
}
@c fn qjs_perf_nav_timing_get_dcl_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsFloat(d.dom_content_loaded_event_end);
    return jsException();
}
@c fn qjs_perf_nav_timing_get_dom_complete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsFloat(d.dom_complete);
    return jsException();
}
@c fn qjs_perf_nav_timing_get_load_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsFloat(d.load_event_start);
    return jsException();
}
@c fn qjs_perf_nav_timing_get_load_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) return jsFloat(d.load_event_end);
    return jsException();
}

@c fn qjs_perf_nav_timing_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (d := getNavTimingPtr(ctx, this_val)) {
        const obj = JS_NewObject(ctx);
        if (jsIsException(obj)) return obj;
        unsafe {
            * = JS_SetPropertyStr(ctx, obj, "name", resolveNavTimingNameVal(ctx, this_val, d));
            * = JS_SetPropertyStr(ctx, obj, "entryType", jsNewString(ctx, d.entry_type));
            * = JS_SetPropertyStr(ctx, obj, "startTime", jsFloat(d.start_time));
            * = JS_SetPropertyStr(ctx, obj, "duration", jsFloat(d.duration));
            * = JS_SetPropertyStr(ctx, obj, "initiatorType", jsNewString(ctx, d.initiator_type));
            * = JS_SetPropertyStr(ctx, obj, "type", jsNewString(ctx, d.nav_type));
            * = JS_SetPropertyStr(ctx, obj, "redirectCount", jsFloat(d.redirect_count));
            * = JS_SetPropertyStr(ctx, obj, "unloadEventStart", jsFloat(d.unload_event_start));
            * = JS_SetPropertyStr(ctx, obj, "unloadEventEnd", jsFloat(d.unload_event_end));
            * = JS_SetPropertyStr(ctx, obj, "domInteractive", jsFloat(d.dom_interactive));
            * = JS_SetPropertyStr(ctx, obj, "domContentLoadedEventStart", jsFloat(d.dom_content_loaded_event_start));
            * = JS_SetPropertyStr(ctx, obj, "domContentLoadedEventEnd", jsFloat(d.dom_content_loaded_event_end));
            * = JS_SetPropertyStr(ctx, obj, "domComplete", jsFloat(d.dom_complete));
            * = JS_SetPropertyStr(ctx, obj, "loadEventStart", jsFloat(d.load_event_start));
            * = JS_SetPropertyStr(ctx, obj, "loadEventEnd", jsFloat(d.load_event_end));
        }
        return obj;
    }
    return jsException();
}

// ---------------------------------------------------------------------------
// PerformanceTiming
// ---------------------------------------------------------------------------

@c fn qjs_perf_timing_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_perf_timing_class_id)) {
        unsafe { std.heap.c_allocator.destroy(@as(*PerfTimingData, @ptrCast(ptr))); }
    }
}

fn getTimingPtr(ctx: *JSContext, val: JSValue): (*PerfTimingData)? {
    if (ptr := webidlCheckBrand(ctx, val, g_perf_timing_class_id)) {
        return unsafe { @as(*PerfTimingData, @ptrCast(ptr)) };
    }
    return null;
}

fn makePerfTimingInstance(ctx: *JSContext, base: f64): JSValue {
    const obj = JS_NewObjectClass(ctx, g_perf_timing_class_id);
    if (jsIsException(obj)) return obj;
    let data: *PerfTimingData = undefined;
    unsafe {
        data = std.heap.c_allocator.create(PerfTimingData) catch {
            JS_FreeValue(ctx, obj);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
    }
    data.* = PerfTimingData{
        navigation_start: base,
        unload_event_start: 0.0,
        unload_event_end: 0.0,
        redirect_start: 0.0,
        redirect_end: 0.0,
        fetch_start: base,
        domain_lookup_start: base,
        domain_lookup_end: base,
        connect_start: base,
        connect_end: base,
        secure_connection_start: 0.0,
        request_start: base + 1.0,
        response_start: base + 2.0,
        response_end: base + 3.0,
        dom_loading: base + 3.0,
        dom_interactive: base + 4.0,
        dom_content_loaded_event_start: base + 4.0,
        dom_content_loaded_event_end: base + 5.0,
        dom_complete: base + 6.0,
        load_event_start: base + 6.0,
        load_event_end: base + 7.0,
    };
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_perf_timing_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    let base: f64 = @as(f64, @floatFromInt(getHostMilliTimestamp()));
    const a0 = getArg(argc, argv, 0);
    if (argc >= 1 && (a0.tag == JS_TAG_INT || a0.tag == JS_TAG_FLOAT64)) {
        let out: f64 = base;
        if (JS_ToFloat64(ctx, &out, a0) >= 0) {
            base = out;
        }
    }
    return makePerfTimingInstance(ctx, base);
}

@c fn qjs_pt_nav_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.navigation_start);
    return jsException();
}
@c fn qjs_pt_unload_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.unload_event_start);
    return jsException();
}
@c fn qjs_pt_unload_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.unload_event_end);
    return jsException();
}
@c fn qjs_pt_redirect_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.redirect_start);
    return jsException();
}
@c fn qjs_pt_redirect_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.redirect_end);
    return jsException();
}
@c fn qjs_pt_fetch_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.fetch_start);
    return jsException();
}
@c fn qjs_pt_dns_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.domain_lookup_start);
    return jsException();
}
@c fn qjs_pt_dns_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.domain_lookup_end);
    return jsException();
}
@c fn qjs_pt_connect_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.connect_start);
    return jsException();
}
@c fn qjs_pt_connect_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.connect_end);
    return jsException();
}
@c fn qjs_pt_ssl_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.secure_connection_start);
    return jsException();
}
@c fn qjs_pt_req_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.request_start);
    return jsException();
}
@c fn qjs_pt_res_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.response_start);
    return jsException();
}
@c fn qjs_pt_res_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.response_end);
    return jsException();
}
@c fn qjs_pt_dom_loading(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(d.dom_loading);
    return jsException();
}
fn isPerfDocLoading(ctx: *JSContext, this_val: JSValue): bool {
    const win = readOwnerOrGlobalWindow(ctx, this_val);
    defer JS_FreeValue(ctx, win);
    const doc = unsafe { JS_GetPropertyStr(ctx, win, "document") };
    if (jsIsException(doc)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return false;
    const rs = unsafe { JS_GetPropertyStr(ctx, doc, "readyState") };
    if (jsIsException(rs)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, rs);
    if (rs.tag != JS_TAG_STRING) return false;
    const s = jsValToCAllocString(ctx, rs);
    defer freeBytesC(s);
    return std.mem.eql(u8, s, "loading");
}

@c fn qjs_pt_dom_interactive(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(if (isPerfDocLoading(ctx, this_val)) 0.0 else d.dom_interactive);
    return jsException();
}
@c fn qjs_pt_dcl_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(if (isPerfDocLoading(ctx, this_val)) 0.0 else d.dom_content_loaded_event_start);
    return jsException();
}
@c fn qjs_pt_dcl_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(if (isPerfDocLoading(ctx, this_val)) 0.0 else d.dom_content_loaded_event_end);
    return jsException();
}
@c fn qjs_pt_dom_complete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(if (isPerfDocLoading(ctx, this_val)) 0.0 else d.dom_complete);
    return jsException();
}
@c fn qjs_pt_load_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(if (isPerfDocLoading(ctx, this_val)) 0.0 else d.load_event_start);
    return jsException();
}
@c fn qjs_pt_load_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getTimingPtr(ctx, this_val)) return jsFloat(if (isPerfDocLoading(ctx, this_val)) 0.0 else d.load_event_end);
    return jsException();
}

@c fn qjs_perf_timing_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (d := getTimingPtr(ctx, this_val)) {
        const obj = JS_NewObject(ctx);
        if (jsIsException(obj)) return obj;
        const loading = isPerfDocLoading(ctx, this_val);
        unsafe {
            * = JS_SetPropertyStr(ctx, obj, "navigationStart", jsFloat(d.navigation_start));
            * = JS_SetPropertyStr(ctx, obj, "unloadEventStart", jsFloat(d.unload_event_start));
            * = JS_SetPropertyStr(ctx, obj, "unloadEventEnd", jsFloat(d.unload_event_end));
            * = JS_SetPropertyStr(ctx, obj, "redirectStart", jsFloat(d.redirect_start));
            * = JS_SetPropertyStr(ctx, obj, "redirectEnd", jsFloat(d.redirect_end));
            * = JS_SetPropertyStr(ctx, obj, "fetchStart", jsFloat(d.fetch_start));
            * = JS_SetPropertyStr(ctx, obj, "domainLookupStart", jsFloat(d.domain_lookup_start));
            * = JS_SetPropertyStr(ctx, obj, "domainLookupEnd", jsFloat(d.domain_lookup_end));
            * = JS_SetPropertyStr(ctx, obj, "connectStart", jsFloat(d.connect_start));
            * = JS_SetPropertyStr(ctx, obj, "connectEnd", jsFloat(d.connect_end));
            * = JS_SetPropertyStr(ctx, obj, "secureConnectionStart", jsFloat(d.secure_connection_start));
            * = JS_SetPropertyStr(ctx, obj, "requestStart", jsFloat(d.request_start));
            * = JS_SetPropertyStr(ctx, obj, "responseStart", jsFloat(d.response_start));
            * = JS_SetPropertyStr(ctx, obj, "responseEnd", jsFloat(d.response_end));
            * = JS_SetPropertyStr(ctx, obj, "domLoading", jsFloat(d.dom_loading));
            * = JS_SetPropertyStr(ctx, obj, "domInteractive", jsFloat(if (loading) 0.0 else d.dom_interactive));
            * = JS_SetPropertyStr(ctx, obj, "domContentLoadedEventStart", jsFloat(if (loading) 0.0 else d.dom_content_loaded_event_start));
            * = JS_SetPropertyStr(ctx, obj, "domContentLoadedEventEnd", jsFloat(if (loading) 0.0 else d.dom_content_loaded_event_end));
            * = JS_SetPropertyStr(ctx, obj, "domComplete", jsFloat(if (loading) 0.0 else d.dom_complete));
            * = JS_SetPropertyStr(ctx, obj, "loadEventStart", jsFloat(if (loading) 0.0 else d.load_event_start));
            * = JS_SetPropertyStr(ctx, obj, "loadEventEnd", jsFloat(if (loading) 0.0 else d.load_event_end));
        }
        return obj;
    }
    return jsException();
}

// ---------------------------------------------------------------------------
// PerformanceNavigation
// ---------------------------------------------------------------------------

@c fn qjs_perf_nav_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_perf_nav_class_id)) {
        unsafe { std.heap.c_allocator.destroy(@as(*PerfNavData, @ptrCast(ptr))); }
    }
}

fn getNavPtr(ctx: *JSContext, val: JSValue): (*PerfNavData)? {
    if (ptr := webidlCheckBrand(ctx, val, g_perf_nav_class_id)) {
        return unsafe { @as(*PerfNavData, @ptrCast(ptr)) };
    }
    return null;
}

fn makePerfNavInstance(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_perf_nav_class_id);
    if (jsIsException(obj)) return obj;
    let data: *PerfNavData = undefined;
    unsafe {
        data = std.heap.c_allocator.create(PerfNavData) catch {
            JS_FreeValue(ctx, obj);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
    }
    data.* = PerfNavData{
        nav_type: 0,
        redirect_count: 0,
    };
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_perf_nav_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return makePerfNavInstance(ctx);
}

@c fn qjs_perf_nav_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavPtr(ctx, this_val)) return jsInt(d.nav_type);
    return jsException();
}

@c fn qjs_perf_nav_get_redirect_count(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getNavPtr(ctx, this_val)) return jsInt(d.redirect_count);
    return jsException();
}

@c fn qjs_perf_nav_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (d := getNavPtr(ctx, this_val)) {
        const obj = JS_NewObject(ctx);
        if (jsIsException(obj)) return obj;
        unsafe {
            * = JS_SetPropertyStr(ctx, obj, "type", jsInt(d.nav_type));
            * = JS_SetPropertyStr(ctx, obj, "redirectCount", jsInt(d.redirect_count));
        }
        return obj;
    }
    return jsException();
}

// ---------------------------------------------------------------------------
// PerformanceObserverEntryList
// ---------------------------------------------------------------------------

@c fn qjs_perf_obs_list_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_perf_obs_entry_list_class_id)) {
        const data = unsafe { @as(*PerfObsEntryListData, @ptrCast(ptr)) };
        for (it of data.entries) {
            JS_FreeValueRT(rt, it);
        }
        unsafe {
            if (data.entries.len > 0) {
                std.heap.c_allocator.free(data.entries);
            }
            std.heap.c_allocator.destroy(data);
        }
    }
}

@c fn qjs_perf_obs_list_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_perf_obs_entry_list_class_id)) {
        const data = unsafe { @as(*PerfObsEntryListData, @ptrCast(ptr)) };
        for (it of data.entries) {
            JS_MarkValue(rt, it, mark_func);
        }
    }
}

fn getObsListPtr(ctx: *JSContext, val: JSValue): (*PerfObsEntryListData)? {
    if (ptr := webidlCheckBrand(ctx, val, g_perf_obs_entry_list_class_id)) {
        return unsafe { @as(*PerfObsEntryListData, @ptrCast(ptr)) };
    }
    return null;
}

fn makeObsEntryListFromSlice(ctx: *JSContext, items: []JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, g_perf_obs_entry_list_class_id);
    if (jsIsException(obj)) return obj;
    // Opaque state transferred to QuickJS GC finalizer.
    let data: *PerfObsEntryListData = undefined;
    unsafe {
        data = std.heap.c_allocator.create(PerfObsEntryListData) catch {
            JS_FreeValue(ctx, obj);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
    }
    if (items.len == 0) {
        data.* = PerfObsEntryListData{ entries: emptyJsSlice() };
    } else {
        let buf: []JSValue = undefined;
        unsafe {
            buf = std.heap.c_allocator.alloc(JSValue, items.len) catch {
                std.heap.c_allocator.destroy(data);
                JS_FreeValue(ctx, obj);
                return webidlThrowTypeError(ctx, "Out of memory");
            };
        }
        let i: usize = 0;
        while (i < items.len) : (i += 1) {
            buf[i] = JS_DupValue(ctx, items[i]);
        }
        data.* = PerfObsEntryListData{ entries: buf };
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_perf_obs_list_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

struct SortedPerfEntry {
    start_time: f64,
    item: JSValue,
}

fn filterEntriesToJsArray(ctx: *JSContext, items: []JSValue, name_filter: ([]const u8)?, type_filter: ([]const u8)?): JSValue {
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    if (items.len == 0) return arr;

    let sorted_vec = ManagedVec<SortedPerfEntry>.init(std.heap.c_allocator);
    sorted_vec.reserve(items.len) catch {
        let out_idx_fb: u32 = 0;
        for (item of items) {
            let matched = true;
            if (nf := name_filter) {
                const nval = unsafe { JS_GetPropertyStr(ctx, item, "name") };
                const nstr = jsValToCAllocString(ctx, nval);
                JS_FreeValue(ctx, nval);
                if (!std.mem.eql(u8, nstr, nf)) matched = false;
                freeBytesC(nstr);
            }
            if (matched) {
                if (tf := type_filter) {
                    const tval = unsafe { JS_GetPropertyStr(ctx, item, "entryType") };
                    const tstr = jsValToCAllocString(ctx, tval);
                    JS_FreeValue(ctx, tval);
                    if (!std.mem.eql(u8, tstr, tf)) matched = false;
                    freeBytesC(tstr);
                }
            }
            if (matched) {
                * = JS_SetPropertyUint32(ctx, arr, out_idx_fb, JS_DupValue(ctx, item));
                out_idx_fb += 1;
            }
        }
        return arr;
    };

    for (item of items) {
        let matched = true;
        if (nf := name_filter) {
            const nval = unsafe { JS_GetPropertyStr(ctx, item, "name") };
            const nstr = jsValToCAllocString(ctx, nval);
            JS_FreeValue(ctx, nval);
            if (!std.mem.eql(u8, nstr, nf)) matched = false;
            freeBytesC(nstr);
        }
        if (matched) {
            if (tf := type_filter) {
                const tval = unsafe { JS_GetPropertyStr(ctx, item, "entryType") };
                const tstr = jsValToCAllocString(ctx, tval);
                JS_FreeValue(ctx, tval);
                if (!std.mem.eql(u8, tstr, tf)) matched = false;
                freeBytesC(tstr);
            }
        }
        if (matched) {
            const st_val = unsafe { JS_GetPropertyStr(ctx, item, "startTime") };
            const st = toNumberOrDefault(ctx, st_val, 0.0);
            JS_FreeValue(ctx, st_val);
            sorted_vec.appendAssumeCapacity(SortedPerfEntry{ start_time: st, item: item });
        }
    }

    let sorted = sorted_vec.asMutSlice();
    const count = sorted.len;

    // Stable insertion sort by startTime ascending
    let i: usize = 1;
    while (i < count) : (i += 1) {
        const key = sorted[i];
        let j: usize = i;
        while (j > 0 && sorted[j - 1].start_time > key.start_time) : (j -= 1) {
            sorted[j] = sorted[j - 1];
        }
        sorted[j] = key;
    }

    let k: usize = 0;
    while (k < count) : (k += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(k)), JS_DupValue(ctx, sorted[k].item));
    }
    return arr;
}

@c fn qjs_perf_obs_list_get_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getObsListPtr(ctx, this_val)) {
        return filterEntriesToJsArray(ctx, d.entries, null, null);
    }
    return jsException();
}

@c fn qjs_perf_obs_list_get_by_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (d := getObsListPtr(ctx, this_val)) {
        if (!webidlRequireArgc(ctx, argc, 1, "PerformanceObserverEntryList", "getEntriesByType")) return jsException();
        const type_val = getArg(argc, argv, 0);
        const tstr = jsValToCAllocString(ctx, type_val);
        defer freeBytesC(tstr);
        return filterEntriesToJsArray(ctx, d.entries, null, tstr);
    }
    return jsException();
}

@c fn qjs_perf_obs_list_get_by_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (d := getObsListPtr(ctx, this_val)) {
        if (!webidlRequireArgc(ctx, argc, 1, "PerformanceObserverEntryList", "getEntriesByName")) return jsException();
        const name_val = getArg(argc, argv, 0);
        const nstr = jsValToCAllocString(ctx, name_val);
        defer freeBytesC(nstr);
        const a1 = getArg(argc, argv, 1);
        if (argc >= 2 && !jsIsUndefined(a1)) {
            const tstr = jsValToCAllocString(ctx, a1);
            defer freeBytesC(tstr);
            return filterEntriesToJsArray(ctx, d.entries, nstr, tstr);
        }
        return filterEntriesToJsArray(ctx, d.entries, nstr, null);
    }
    return jsException();
}

// ---------------------------------------------------------------------------
// PerformanceObserver
// ---------------------------------------------------------------------------

@c fn qjs_perf_obs_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_perf_obs_class_id)) {
        const data = unsafe { @as(*PerfObsData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.callback);
        freeJsValListRT(rt, data.records, data.records_cap);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_perf_obs_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_perf_obs_class_id)) {
        const data = unsafe { @as(*PerfObsData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.callback, mark_func);
        for (rec of data.records) {
            JS_MarkValue(rt, rec, mark_func);
        }
    }
}

fn getObsPtr(ctx: *JSContext, val: JSValue): (*PerfObsData)? {
    if (ptr := webidlCheckBrand(ctx, val, g_perf_obs_class_id)) {
        return unsafe { @as(*PerfObsData, @ptrCast(ptr)) };
    }
    return null;
}

@c fn qjs_perf_obs_flush_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsInt(0);
    const obs_val = getArg(argc, argv, 0);
    if (ptr := JS_GetOpaque(obs_val, g_perf_obs_class_id)) {
        const data = unsafe { @as(*PerfObsData, @ptrCast(ptr)) };
        data.scheduled = false;
        if (data.active && (data.records.len > 0 || data.needs_dropped_count)) {
            const list_obj = makeObsEntryListFromSlice(ctx, data.records);
            let i: usize = 0;
            while (i < data.records.len) : (i += 1) {
                JS_FreeValue(ctx, data.records[i]);
            }
            data.records = unsafe { data.records.ptr[0..0] };

            const opts_obj = JS_NewObject(ctx);
            if (data.needs_dropped_count) {
                data.needs_dropped_count = false;
                let dropped: u64 = 0;
                if ((data.type_mask & OBS_TYPE_RESOURCE) != 0) {
                    if (pdata := getGlobalPerfData(ctx)) {
                        dropped += pdata.dropped_resource_count + @as(u64, @intCast(pdata.secondary_entries.len));
                    }
                }
                unsafe {
                    * = JS_SetPropertyStr(ctx, opts_obj, "droppedEntriesCount", jsFloat(@as(f64, @floatFromInt(dropped))));
                }
            }

            let cb_args: [3]JSValue = [list_obj, obs_val, opts_obj];
            const res = unsafe { JS_Call(ctx, data.callback, obs_val, 3, @ptrCast(&cb_args)) };
            if (jsIsException(res)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                JS_FreeValue(ctx, res);
            }
            JS_FreeValue(ctx, opts_obj);
            JS_FreeValue(ctx, list_obj);
        }
    }
    return jsInt(0);
}

fn scheduleObserverDelivery(ctx: *JSContext, obs_val: JSValue, obs_data: *PerfObsData) {
    if (obs_data.records.len > 0 && !obs_data.scheduled) {
        obs_data.scheduled = true;
        let job_args: [1]JSValue = [obs_val];
        * = unsafe { JS_EnqueueJob(ctx, qjs_perf_obs_flush_job, 1, @ptrCast(&job_args)) };
    }
}

fn notifyPerfObservers(ctx: *JSContext, perf_data: *PerfData, mask: u8, entry_val: JSValue) {
    if (mask == 0) return;
    for (obs_val of perf_data.observers) {
        if (ptr := JS_GetOpaque(obs_val, g_perf_obs_class_id)) {
            const obs_data = unsafe { @as(*PerfObsData, @ptrCast(ptr)) };
            if (obs_data.active && (obs_data.type_mask & mask) != 0) {
                obs_data.records = pushJsValList(obs_data.records, &obs_data.records_cap, JS_DupValue(ctx, entry_val));
                scheduleObserverDelivery(ctx, obs_val, obs_data);
            }
        }
    }
}

@c fn qjs_perf_obs_get_supported_types(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    if (pdata := getGlobalPerfData(ctx)) {
        if (!jsIsUndefined(pdata.cached_supported_types)) {
            return JS_DupValue(ctx, pdata.cached_supported_types);
        }
        const arr = JS_NewArray(ctx);
        if (jsIsException(arr)) return arr;
        * = JS_SetPropertyUint32(ctx, arr, 0, jsNewString(ctx, "mark"));
        * = JS_SetPropertyUint32(ctx, arr, 1, jsNewString(ctx, "measure"));
        * = JS_SetPropertyUint32(ctx, arr, 2, jsNewString(ctx, "navigation"));
        * = JS_SetPropertyUint32(ctx, arr, 3, jsNewString(ctx, "paint"));
        * = JS_SetPropertyUint32(ctx, arr, 4, jsNewString(ctx, "resource"));
        pdata.cached_supported_types = JS_DupValue(ctx, arr);
        return arr;
    }
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    * = JS_SetPropertyUint32(ctx, arr, 0, jsNewString(ctx, "mark"));
    * = JS_SetPropertyUint32(ctx, arr, 1, jsNewString(ctx, "measure"));
    * = JS_SetPropertyUint32(ctx, arr, 2, jsNewString(ctx, "navigation"));
    * = JS_SetPropertyUint32(ctx, arr, 3, jsNewString(ctx, "paint"));
    * = JS_SetPropertyUint32(ctx, arr, 4, jsNewString(ctx, "resource"));
    return arr;
}

@c fn qjs_perf_obs_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    const a0 = getArg(argc, argv, 0);
    if (argc == 0 || !JS_IsFunction(ctx, a0)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'PerformanceObserver': parameter 1 is not of type 'Function'.");
    }
    const obj = JS_NewObjectClass(ctx, g_perf_obs_class_id);
    if (jsIsException(obj)) return obj;
    let data: *PerfObsData = undefined;
    unsafe {
        data = std.heap.c_allocator.create(PerfObsData) catch {
            JS_FreeValue(ctx, obj);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
    }
    data.* = PerfObsData{
        callback: JS_DupValue(ctx, a0),
        records: emptyJsSlice(),
        records_cap: 0,
        type_mask: 0,
        scheduled: false,
        observe_mode: 0,
        active: false,
        needs_dropped_count: false,
    };
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_perf_obs_observe(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getObsPtr(ctx, this_val) ?? return jsException();
    const opts = getArg(argc, argv, 0);
    if (argc == 0 || opts.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'PerformanceObserver': 1 argument required.");
    }
    const et_val = unsafe { JS_GetPropertyStr(ctx, opts, "entryTypes") };
    defer JS_FreeValue(ctx, et_val);
    const t_val = unsafe { JS_GetPropertyStr(ctx, opts, "type") };
    defer JS_FreeValue(ctx, t_val);

    const has_entry_types = !jsIsUndefined(et_val);
    const has_type = !jsIsUndefined(t_val);

    if (!has_entry_types && !has_type) {
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'PerformanceObserver': An observe() call must include either 'entryTypes' or 'type'.");
    }
    if (has_entry_types && has_type) {
        return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'PerformanceObserver': Cannot specify both 'entryTypes' and 'type'.");
    }

    const mode: u8 = if (has_entry_types) 1 else 2;
    if (data.observe_mode != 0 && data.observe_mode != mode) {
        return webidlThrowDOMException(ctx, "Failed to execute 'observe' on 'PerformanceObserver': An observer cannot switch between 'entryTypes' and 'type'.", "InvalidModificationError");
    }
    data.observe_mode = mode;
    data.needs_dropped_count = true;

    if (has_entry_types) {
        if (!JS_IsArray(et_val)) {
            return webidlThrowTypeError(ctx, "Failed to execute 'observe' on 'PerformanceObserver': Failed to read the 'entryTypes' property from 'PerformanceObserverInit': The provided value cannot be converted to a sequence.");
        }
        data.type_mask = 0;
        const len_val = unsafe { JS_GetPropertyStr(ctx, et_val, "length") };
        const len_f = toNumberOrDefault(ctx, len_val, 0.0);
        JS_FreeValue(ctx, len_val);
        const count: usize = if (len_f > 0.0) @as(usize, @intFromFloat(len_f)) else 0;
        let i: usize = 0;
        while (i < count) : (i += 1) {
            const item = JS_GetPropertyUint32(ctx, et_val, @as(u32, @intCast(i)));
            const s = jsValToCAllocString(ctx, item);
            JS_FreeValue(ctx, item);
            data.type_mask |= entryTypeToMask(s);
            freeBytesC(s);
        }
        if ((data.type_mask & OBS_TYPE_NAVIGATION) != 0) {
            if (pdata := getGlobalPerfData(ctx)) {
                for (entry_item of pdata.entries) {
                    const et_prop = unsafe { JS_GetPropertyStr(ctx, entry_item, "entryType") };
                    const et_s = jsValToCAllocString(ctx, et_prop);
                    JS_FreeValue(ctx, et_prop);
                    if (std.mem.eql(u8, et_s, "navigation")) {
                        data.records = pushJsValList(data.records, &data.records_cap, JS_DupValue(ctx, entry_item));
                    }
                    freeBytesC(et_s);
                }
            }
        }
    } else {
        const s = jsValToCAllocString(ctx, t_val);
        const mask = entryTypeToMask(s);
        data.type_mask |= mask;

        const buf_val = unsafe { JS_GetPropertyStr(ctx, opts, "buffered") };
        const is_buffered = jsToBool(ctx, buf_val);
        JS_FreeValue(ctx, buf_val);

        let buffered_has_dropped = false;
        if (is_buffered && mask != 0) {
            if (pdata := getGlobalPerfData(ctx)) {
                for (entry_item of pdata.entries) {
                    const et_prop = unsafe { JS_GetPropertyStr(ctx, entry_item, "entryType") };
                    const et_s = jsValToCAllocString(ctx, et_prop);
                    JS_FreeValue(ctx, et_prop);
                    if (std.mem.eql(u8, et_s, s)) {
                        data.records = pushJsValList(data.records, &data.records_cap, JS_DupValue(ctx, entry_item));
                    }
                    freeBytesC(et_s);
                }
                if ((mask & OBS_TYPE_RESOURCE) != 0 && (pdata.dropped_resource_count > 0 || pdata.secondary_entries.len > 0)) {
                    buffered_has_dropped = true;
                }
            }
        }
        freeBytesC(s);
        if (buffered_has_dropped && !data.scheduled) {
            data.scheduled = true;
            let job_args: [1]JSValue = [this_val];
            * = unsafe { JS_EnqueueJob(ctx, qjs_perf_obs_flush_job, 1, @ptrCast(&job_args)) };
        }
    }

    if (!data.active) {
        data.active = true;
        if (pdata := getGlobalPerfData(ctx)) {
            pdata.observers = pushJsValList(pdata.observers, &pdata.observers_cap, JS_DupValue(ctx, this_val));
        }
    }
    scheduleObserverDelivery(ctx, this_val, data);
    return jsUndefined();
}

@c fn qjs_perf_obs_disconnect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getObsPtr(ctx, this_val) ?? return jsException();
    data.active = false;
    data.type_mask = 0;
    let i: usize = 0;
    while (i < data.records.len) : (i += 1) {
        JS_FreeValue(ctx, data.records[i]);
    }
    data.records = unsafe { data.records.ptr[0..0] };

    if (pdata := getGlobalPerfData(ctx)) {
        let j: usize = 0;
        let write_idx: usize = 0;
        while (j < pdata.observers.len) : (j += 1) {
            const cur = pdata.observers[j];
            const cur_ptr = JS_GetOpaque(cur, g_perf_obs_class_id);
            let is_same = false;
            if (cptr := cur_ptr) {
                is_same = unsafe { @intFromPtr(cptr) == @intFromPtr(data) };
            }
            if (is_same) {
                JS_FreeValue(ctx, cur);
            } else {
                pdata.observers[write_idx] = cur;
                write_idx += 1;
            }
        }
        pdata.observers = unsafe { pdata.observers.ptr[0..write_idx] };
    }
    return jsUndefined();
}

@c fn qjs_perf_obs_take_records(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getObsPtr(ctx, this_val) ?? return jsException();
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return arr;
    let i: usize = 0;
    while (i < data.records.len) : (i += 1) {
        * = JS_SetPropertyUint32(ctx, arr, @as(u32, @intCast(i)), data.records[i]);
    }
    data.records = unsafe { data.records.ptr[0..0] };
    return arr;
}

// ---------------------------------------------------------------------------
// Performance
// ---------------------------------------------------------------------------

@c fn qjs_perf_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_perf_class_id)) {
        const data = unsafe { @as(*PerfData, @ptrCast(ptr)) };
        freeJsValListRT(rt, data.entries, data.entries_cap);
        freeJsValListRT(rt, data.secondary_entries, data.secondary_cap);
        freeJsValListRT(rt, data.observers, data.observers_cap);
        JS_FreeValueRT(rt, data.on_buffer_full);
        JS_FreeValueRT(rt, data.timing);
        JS_FreeValueRT(rt, data.navigation);
        JS_FreeValueRT(rt, data.cached_supported_types);
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_perf_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_perf_class_id)) {
        const data = unsafe { @as(*PerfData, @ptrCast(ptr)) };
        for (it of data.entries) {
            JS_MarkValue(rt, it, mark_func);
        }
        for (sit of data.secondary_entries) {
            JS_MarkValue(rt, sit, mark_func);
        }
        for (obs of data.observers) {
            JS_MarkValue(rt, obs, mark_func);
        }
        JS_MarkValue(rt, data.on_buffer_full, mark_func);
        JS_MarkValue(rt, data.timing, mark_func);
        JS_MarkValue(rt, data.navigation, mark_func);
        JS_MarkValue(rt, data.cached_supported_types, mark_func);
    }
}

fn getPerfPtr(ctx: *JSContext, val: JSValue): (*PerfData)? {
    if (ptr := JS_GetOpaque(val, g_perf_class_id)) {
        return unsafe { @as(*PerfData, @ptrCast(ptr)) };
    }
    if (val.tag == JS_TAG_OBJECT) {
        const spn_v = unsafe { JS_GetPropertyStr(ctx, val, "__capsurf_startPerfNow") };
        if (jsIsException(spn_v)) {
            JS_FreeValue(ctx, JS_GetException(ctx));
        } else {
            const is_num = (spn_v.tag == JS_TAG_INT || spn_v.tag == JS_TAG_FLOAT64);
            let spn: f64 = 0.0;
            const has_spn = is_num && (JS_ToFloat64(ctx, &spn, spn_v) >= 0) && !std.math.isNan(spn);
            JS_FreeValue(ctx, spn_v);
            if (has_spn) {
                const del_v = unsafe { JS_GetPropertyStr(ctx, val, "__capsurf_perf_delegate") };
                if (!jsIsException(del_v)) {
                    if (dptr := JS_GetOpaque(del_v, g_perf_class_id)) {
                        JS_FreeValue(ctx, del_v);
                        return unsafe { @as(*PerfData, @ptrCast(dptr)) };
                    }
                    JS_FreeValue(ctx, del_v);
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }

                let epoch_ms: f64 = @as(f64, @floatFromInt(getHostMilliTimestamp()));
                const to_v = unsafe { JS_GetPropertyStr(ctx, val, "timeOrigin") };
                if (!jsIsException(to_v)) {
                    let tv: f64 = 0.0;
                    if ((to_v.tag == JS_TAG_INT || to_v.tag == JS_TAG_FLOAT64) && JS_ToFloat64(ctx, &tv, to_v) >= 0 && !std.math.isNan(tv) && tv > 0.0) {
                        epoch_ms = tv;
                    }
                    JS_FreeValue(ctx, to_v);
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }

                const offset_ns: u64 = if (spn > 0.0) @as(u64, @intFromFloat(spn * 1000000.0)) else 0;
                const frame_mono = if (g_origin_mono_ns > 0) g_origin_mono_ns + offset_ns else osMonotonicNs();
                const del = makePerformanceInstance(ctx, frame_mono, epoch_ms);
                if (!jsIsException(del)) {
                    const dptr = JS_GetOpaque(del, g_perf_class_id);
                    const owner_win = unsafe { JS_GetPropertyStr(ctx, val, "__capsurf_ownerWindow") };
                    if (jsIsException(owner_win)) {
                        JS_FreeValue(ctx, JS_GetException(ctx));
                    } else {
                        if (owner_win.tag == JS_TAG_OBJECT && dptr != null) {
                            const pdata = unsafe { @as(*PerfData, @ptrCast(dptr.?)) };
                            attachOwnerWindowProp(ctx, del, owner_win);
                            attachOwnerWindowProp(ctx, pdata.timing, owner_win);
                            attachOwnerWindowProp(ctx, pdata.navigation, owner_win);
                            let init_href: ([]u8)? = null;
                            const loc = unsafe { JS_GetPropertyStr(ctx, owner_win, "location") };
                            if (loc.tag == JS_TAG_OBJECT) {
                                const href_v = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
                                if (href_v.tag == JS_TAG_STRING) {
                                    const s = jsValToCAllocString(ctx, href_v);
                                    if (s.len > 0) {
                                        init_href = s;
                                    } else {
                                        freeBytesC(s);
                                    }
                                }
                                JS_FreeValue(ctx, href_v);
                            }
                            JS_FreeValue(ctx, loc);
                            for (ent of pdata.entries) {
                                attachOwnerWindowProp(ctx, ent, owner_win);
                                if (init_s := init_href) {
                                    if (nd := getNavTimingPtr(ctx, ent)) {
                                        if (!nd.has_custom_name) {
                                            freeBytesC(nd.name);
                                            nd.name = dupeBytesC(init_s);
                                        }
                                    }
                                }
                            }
                            if (init_s := init_href) freeBytesC(init_s);
                        }
                        JS_FreeValue(ctx, owner_win);
                    }
                    unsafe { * = JS_DefinePropertyValueStr(ctx, val, "__capsurf_perf_delegate", del, 0); }
                    if (dptr != null) return unsafe { @as(*PerfData, @ptrCast(dptr.?)) };
                } else {
                    JS_FreeValue(ctx, JS_GetException(ctx));
                }
            }
        }
    }
    if (ptr := webidlCheckBrand(ctx, val, g_perf_class_id)) {
        return unsafe { @as(*PerfData, @ptrCast(ptr)) };
    }
    return null;
}

fn makePerformanceInstance(ctx: *JSContext, origin_mono: u64, origin_epoch: f64): JSValue {
    const obj = JS_NewObjectClass(ctx, g_perf_class_id);
    if (jsIsException(obj)) return obj;
    let data: *PerfData = undefined;
    unsafe {
        data = std.heap.c_allocator.create(PerfData) catch {
            JS_FreeValue(ctx, obj);
            return webidlThrowTypeError(ctx, "Out of memory");
        };
    }
    data.* = PerfData{
        time_origin: origin_epoch,
        origin_mono_ns: origin_mono,
        entries: emptyJsSlice(),
        entries_cap: 0,
        secondary_entries: emptyJsSlice(),
        secondary_cap: 0,
        buffer_full_task_queued: false,
        on_buffer_full: jsNull(),
        observers: emptyJsSlice(),
        observers_cap: 0,
        timing: makePerfTimingInstance(ctx, origin_epoch),
        navigation: makePerfNavInstance(ctx),
        resource_timing_buffer_size: 250.0,
        cached_supported_types: jsUndefined(),
        dropped_resource_count: 0,
    };
    const nav_entry = makeNavigationTimingInstance(ctx, "about:blank", "navigate");
    if (!jsIsException(nav_entry)) {
        data.entries = pushJsValList(data.entries, &data.entries_cap, nav_entry);
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_perf_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_perf_get_time_origin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getPerfPtr(ctx, this_val)) return jsFloat(d.time_origin);
    return jsException();
}

@c fn qjs_perf_set_time_origin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowError(ctx, "TypeError", "Illegal invocation");
    const val = getArg(argc, argv, 0);
    const rc = unsafe { JS_DefinePropertyValueStr(ctx, this_val, "timeOrigin", JS_DupValue(ctx, val), JS_PROP_C_W_E) };
    if (rc < 0) return jsException();
    return jsUndefined();
}

@c fn qjs_perf_get_timing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getPerfPtr(ctx, this_val)) return JS_DupValue(ctx, d.timing);
    return jsException();
}

@c fn qjs_perf_get_navigation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getPerfPtr(ctx, this_val)) return JS_DupValue(ctx, d.navigation);
    return jsException();
}

@c fn qjs_perf_now(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (d := getPerfPtr(ctx, this_val)) {
        return jsFloat(monotonicNowMs(d.origin_mono_ns, isCtxCrossOriginIsolated(ctx)));
    }
    return jsException();
}

@c fn qjs_perf_mark(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Performance", "mark")) return jsException();

    const a0 = getArg(argc, argv, 0);
    const a1 = getArg(argc, argv, 1);
    const name_s = jsValToCAllocString(ctx, a0);
    defer freeBytesC(name_s);

    if (isReservedTimingName(name_s)) {
        let msg_buf: [256]u8 = [0; 256];
        const msg = std.fmt.bufPrint(&msg_buf, "Failed to execute 'mark' on 'Performance': '{s}' is part of the PerformanceTiming interface, and cannot be used as a mark name.", .{ name_s }) catch "Reserved mark name.";
        return webidlThrowDOMException(ctx, msg, "SyntaxError");
    }

    let start_time = monotonicNowMs(data.origin_mono_ns, isCtxCrossOriginIsolated(ctx));
    let detail = jsNull();
    let free_detail = false;

    if (argc >= 2 && !jsIsUndefined(a1) && !jsIsNull(a1)) {
        if (a1.tag != JS_TAG_OBJECT) {
            return webidlThrowTypeError(ctx, "Failed to execute 'mark' on 'Performance': The provided value is not of type 'PerformanceMarkOptions'.");
        }
        const st_val = unsafe { JS_GetPropertyStr(ctx, a1, "startTime") };
        if (jsIsException(st_val)) return jsException();
        if (!jsIsUndefined(st_val)) {
            let st: f64 = 0.0;
            if (JS_ToFloat64(ctx, &st, st_val) < 0) {
                JS_FreeValue(ctx, st_val);
                return jsException();
            }
            if (st < 0.0) {
                JS_FreeValue(ctx, st_val);
                return webidlThrowTypeError(ctx, "Failed to execute 'mark' on 'Performance': 'startTime' cannot be negative.");
            }
            start_time = st;
        }
        JS_FreeValue(ctx, st_val);

        const det_val = unsafe { JS_GetPropertyStr(ctx, a1, "detail") };
        if (jsIsException(det_val)) return jsException();
        if (!jsIsUndefined(det_val)) {
            const cloned = cloneDetailValue(ctx, det_val);
            JS_FreeValue(ctx, det_val);
            if (jsIsException(cloned)) return jsException();
            detail = cloned;
            free_detail = true;
        } else {
            JS_FreeValue(ctx, det_val);
        }
    }

    const mark = makePerformanceMark(ctx, name_s, start_time, detail);
    if (free_detail) JS_FreeValue(ctx, detail);
    if (jsIsException(mark)) return mark;

    data.entries = pushJsValList(data.entries, &data.entries_cap, JS_DupValue(ctx, mark));
    notifyPerfObservers(ctx, data, OBS_TYPE_MARK, mark);
    return mark;
}

fn resolveMarkOrTiming(ctx: *JSContext, data: *PerfData, mark_name: []const u8): f64? {
    let idx: usize = data.entries.len;
    while (idx > 0) {
        idx -= 1;
        const item = data.entries[idx];
        const et_val = unsafe { JS_GetPropertyStr(ctx, item, "entryType") };
        const et_s = jsValToCAllocString(ctx, et_val);
        JS_FreeValue(ctx, et_val);
        const is_mark = std.mem.eql(u8, et_s, "mark");
        freeBytesC(et_s);
        if (is_mark) {
            const n_val = unsafe { JS_GetPropertyStr(ctx, item, "name") };
            const n_s = jsValToCAllocString(ctx, n_val);
            JS_FreeValue(ctx, n_val);
            const matched = std.mem.eql(u8, n_s, mark_name);
            freeBytesC(n_s);
            if (matched) {
                const st_val = unsafe { JS_GetPropertyStr(ctx, item, "startTime") };
                const st = toNumberOrDefault(ctx, st_val, 0.0);
                JS_FreeValue(ctx, st_val);
                return st;
            }
        }
    }

    if (data.timing.tag == JS_TAG_OBJECT) {
        let key_buf: [128]u8 = [0; 128];
        if (mark_name.len < key_buf.len) {
            @memcpy(key_buf[0..mark_name.len], mark_name);
            key_buf[mark_name.len] = 0;
            const val = unsafe { JS_GetPropertyStr(ctx, data.timing, @ptrCast(&key_buf)) };
            defer JS_FreeValue(ctx, val);
            if (val.tag == JS_TAG_INT || val.tag == JS_TAG_FLOAT64) {
                const v = toNumberOrDefault(ctx, val, 0.0);
                if (std.mem.eql(u8, mark_name, "navigationStart")) return 0.0;
                if (v == 0.0) {
                    let msg_buf: [256]u8 = [0; 256];
                    const msg = std.fmt.bufPrint(&msg_buf, "Failed to execute 'measure' on 'Performance': The mark '{s}' is invalid because its value is 0.", .{ mark_name }) catch "Invalid mark.";
                    * = webidlThrowDOMException(ctx, msg, "InvalidAccessError");
                    return null;
                }
                const nav_val = unsafe { JS_GetPropertyStr(ctx, data.timing, "navigationStart") };
                const nav_start = toNumberOrDefault(ctx, nav_val, 0.0);
                JS_FreeValue(ctx, nav_val);
                const diff = v - nav_start;
                return if (diff > 0.0) diff else 0.0;
            }
        }
    }

    let msg_buf: [256]u8 = [0; 256];
    const msg = std.fmt.bufPrint(&msg_buf, "Failed to execute 'measure' on 'Performance': The mark '{s}' does not exist.", .{ mark_name }) catch "The mark does not exist.";
    * = webidlThrowDOMException(ctx, msg, "SyntaxError");
    return null;
}

fn resolveOptionsTimeArg(ctx: *JSContext, data: *PerfData, val: JSValue): f64? {
    if (val.tag == JS_TAG_STRING) {
        const s = jsValToCAllocString(ctx, val);
        defer freeBytesC(s);
        return resolveMarkOrTiming(ctx, data, s);
    }
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, val) < 0) return null;
    if (out < 0.0) {
        * = webidlThrowTypeError(ctx, "Failed to execute 'measure' on 'Performance': Timestamp cannot be negative.");
        return null;
    }
    return out;
}

fn resolveMarkStringArg(ctx: *JSContext, data: *PerfData, val: JSValue): f64? {
    const s = jsValToCAllocString(ctx, val);
    defer freeBytesC(s);
    return resolveMarkOrTiming(ctx, data, s);
}

@c fn qjs_perf_measure(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Performance", "measure")) return jsException();

    const a0 = getArg(argc, argv, 0);
    const a1 = getArg(argc, argv, 1);
    const a2 = getArg(argc, argv, 2);
    const name_s = jsValToCAllocString(ctx, a0);
    defer freeBytesC(name_s);

    let start_time: f64 = 0.0;
    let duration: f64 = 0.0;
    let detail = jsNull();
    let free_detail = false;

    if (argc >= 2 && a1.tag == JS_TAG_OBJECT) {
        const det_val = unsafe { JS_GetPropertyStr(ctx, a1, "detail") };
        if (jsIsException(det_val)) return jsException();
        const start_val = unsafe { JS_GetPropertyStr(ctx, a1, "start") };
        if (jsIsException(start_val)) {
            JS_FreeValue(ctx, det_val);
            return jsException();
        }
        const end_val = unsafe { JS_GetPropertyStr(ctx, a1, "end") };
        if (jsIsException(end_val)) {
            JS_FreeValue(ctx, det_val);
            JS_FreeValue(ctx, start_val);
            return jsException();
        }
        const dur_val = unsafe { JS_GetPropertyStr(ctx, a1, "duration") };
        if (jsIsException(dur_val)) {
            JS_FreeValue(ctx, det_val);
            JS_FreeValue(ctx, start_val);
            JS_FreeValue(ctx, end_val);
            return jsException();
        }
        defer JS_FreeValue(ctx, start_val);
        defer JS_FreeValue(ctx, end_val);
        defer JS_FreeValue(ctx, dur_val);

        const has_start = !jsIsUndefined(start_val);
        const has_end = !jsIsUndefined(end_val);
        const has_dur = !jsIsUndefined(dur_val);
        const has_detail = !jsIsUndefined(det_val);
        const is_options_dict = has_start || has_end || has_dur || has_detail;

        if (!is_options_dict) {
            JS_FreeValue(ctx, det_val);
            let end_time: f64 = 0.0;
            if (argc >= 3 && !jsIsUndefined(a2)) {
                end_time = resolveMarkStringArg(ctx, data, a2) ?? return jsException();
            } else {
                end_time = monotonicNowMs(data.origin_mono_ns, isCtxCrossOriginIsolated(ctx));
            }
            start_time = 0.0;
            duration = end_time - start_time;
        } else {
            if (argc >= 3 && !jsIsUndefined(a2)) {
                JS_FreeValue(ctx, det_val);
                return webidlThrowTypeError(ctx, "Failed to execute 'measure' on 'Performance': If a non-empty PerformanceMeasureOptions object was passed, |endMark| must not be passed.");
            }
            if (!has_start && !has_end && !has_dur) {
                JS_FreeValue(ctx, det_val);
                return webidlThrowTypeError(ctx, "Failed to execute 'measure' on 'Performance': If a non-empty PerformanceMeasureOptions object was passed, at least one of its 'start', 'end', or 'duration' members must be specified.");
            }
            if (has_start && has_end && has_dur) {
                JS_FreeValue(ctx, det_val);
                return webidlThrowTypeError(ctx, "Failed to execute 'measure' on 'Performance': If a non-empty PerformanceMeasureOptions object was passed, it must not have all of its 'start', 'end', and 'duration' members specified.");
            }

            if (has_detail) {
                const cloned = cloneDetailValue(ctx, det_val);
                JS_FreeValue(ctx, det_val);
                if (jsIsException(cloned)) return jsException();
                detail = cloned;
                free_detail = true;
            } else {
                JS_FreeValue(ctx, det_val);
            }

            let s: f64 = 0.0;
            if (has_start) {
                if (sv := resolveOptionsTimeArg(ctx, data, start_val)) {
                    s = sv;
                } else {
                    if (free_detail) JS_FreeValue(ctx, detail);
                    return jsException();
                }
            }
            let e: f64 = 0.0;
            if (has_end) {
                if (ev := resolveOptionsTimeArg(ctx, data, end_val)) {
                    e = ev;
                } else {
                    if (free_detail) JS_FreeValue(ctx, detail);
                    return jsException();
                }
            }

            if (has_start && has_end) {
                start_time = s;
                duration = e - s;
            } else if (has_start && has_dur) {
                start_time = s;
                duration = toNumberOrDefault(ctx, dur_val, 0.0);
            } else if (has_end && has_dur) {
                duration = toNumberOrDefault(ctx, dur_val, 0.0);
                start_time = e - duration;
            } else if (has_start) {
                start_time = s;
                duration = monotonicNowMs(data.origin_mono_ns, isCtxCrossOriginIsolated(ctx)) - s;
            } else if (has_end) {
                start_time = 0.0;
                duration = e;
            } else {
                start_time = 0.0;
                duration = toNumberOrDefault(ctx, dur_val, 0.0);
            }
        }
    } else {
        if (argc >= 2 && !jsIsUndefined(a1) && !jsIsNull(a1)) {
            start_time = resolveMarkStringArg(ctx, data, a1) ?? return jsException();
        }
        let end_time: f64 = 0.0;
        if (argc >= 3 && !jsIsUndefined(a2)) {
            end_time = resolveMarkStringArg(ctx, data, a2) ?? return jsException();
        } else {
            end_time = monotonicNowMs(data.origin_mono_ns, isCtxCrossOriginIsolated(ctx));
        }
        duration = end_time - start_time;
    }

    const measure = makePerformanceMeasure(ctx, name_s, start_time, duration, detail);
    if (free_detail) JS_FreeValue(ctx, detail);
    if (jsIsException(measure)) return measure;

    data.entries = pushJsValList(data.entries, &data.entries_cap, JS_DupValue(ctx, measure));
    notifyPerfObservers(ctx, data, OBS_TYPE_MEASURE, measure);
    return measure;
}

@c fn qjs_perf_get_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    return filterEntriesToJsArray(ctx, data.entries, null, null);
}

@c fn qjs_perf_get_entries_by_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Performance", "getEntriesByName")) return jsException();
    const name_val = getArg(argc, argv, 0);
    const nstr = jsValToCAllocString(ctx, name_val);
    defer freeBytesC(nstr);
    const a1 = getArg(argc, argv, 1);
    if (argc >= 2 && !jsIsUndefined(a1)) {
        const tstr = jsValToCAllocString(ctx, a1);
        defer freeBytesC(tstr);
        return filterEntriesToJsArray(ctx, data.entries, nstr, tstr);
    }
    return filterEntriesToJsArray(ctx, data.entries, nstr, null);
}

@c fn qjs_perf_get_entries_by_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Performance", "getEntriesByType")) return jsException();
    const type_val = getArg(argc, argv, 0);
    const tstr = jsValToCAllocString(ctx, type_val);
    defer freeBytesC(tstr);
    return filterEntriesToJsArray(ctx, data.entries, null, tstr);
}

fn clearEntriesByTypeAndName(ctx: *JSContext, data: *PerfData, target_type: []const u8, target_name: ([]const u8)?) {
    let i: usize = 0;
    let write_idx: usize = 0;
    while (i < data.entries.len) : (i += 1) {
        const item = data.entries[i];
        const et_val = unsafe { JS_GetPropertyStr(ctx, item, "entryType") };
        const et_s = jsValToCAllocString(ctx, et_val);
        JS_FreeValue(ctx, et_val);
        const type_match = std.mem.eql(u8, et_s, target_type);
        freeBytesC(et_s);

        let should_remove = type_match;
        if (should_remove) {
            if (tn := target_name) {
                const n_val = unsafe { JS_GetPropertyStr(ctx, item, "name") };
                const n_s = jsValToCAllocString(ctx, n_val);
                JS_FreeValue(ctx, n_val);
                should_remove = std.mem.eql(u8, n_s, tn);
                freeBytesC(n_s);
            }
        }
        if (should_remove) {
            JS_FreeValue(ctx, item);
        } else {
            data.entries[write_idx] = item;
            write_idx += 1;
        }
    }
    data.entries = unsafe { data.entries.ptr[0..write_idx] };
}

@c fn qjs_perf_clear_marks(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    const a0 = getArg(argc, argv, 0);
    if (argc >= 1 && !jsIsUndefined(a0)) {
        const nstr = jsValToCAllocString(ctx, a0);
        defer freeBytesC(nstr);
        clearEntriesByTypeAndName(ctx, data, "mark", nstr);
    } else {
        clearEntriesByTypeAndName(ctx, data, "mark", null);
    }
    return jsUndefined();
}

@c fn qjs_perf_clear_measures(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    const a0 = getArg(argc, argv, 0);
    if (argc >= 1 && !jsIsUndefined(a0)) {
        const nstr = jsValToCAllocString(ctx, a0);
        defer freeBytesC(nstr);
        clearEntriesByTypeAndName(ctx, data, "measure", nstr);
    } else {
        clearEntriesByTypeAndName(ctx, data, "measure", null);
    }
    return jsUndefined();
}

@c fn qjs_perf_clear_resource_timings(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    clearEntriesByTypeAndName(ctx, data, "resource", null);
    return jsUndefined();
}

@c fn qjs_perf_set_resource_buf_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    if (!webidlRequireArgc(ctx, argc, 1, "Performance", "setResourceTimingBufferSize")) return jsException();
    data.resource_timing_buffer_size = toNumberOrDefault(ctx, getArg(argc, argv, 0), 250.0);
    return jsUndefined();
}

@c fn qjs_perf_get_on_buffer_full(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    return JS_DupValue(ctx, data.on_buffer_full);
}

@c fn qjs_perf_set_on_buffer_full(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    const val = getArg(argc, argv, 0);
    JS_FreeValue(ctx, data.on_buffer_full);
    if (JS_IsFunction(ctx, val)) {
        data.on_buffer_full = JS_DupValue(ctx, val);
    } else {
        data.on_buffer_full = jsNull();
    }
    return jsUndefined();
}

@c fn qjs_perf_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const data = getPerfPtr(ctx, this_val) ?? return jsException();
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "timeOrigin", jsFloat(data.time_origin));
    }
    const t_tojson = unsafe { JS_GetPropertyStr(ctx, data.timing, "toJSON") };
    if (JS_IsFunction(ctx, t_tojson)) {
        const tres = unsafe { JS_Call(ctx, t_tojson, data.timing, 0, @ptrCast(&t_tojson)) };
        unsafe { * = JS_SetPropertyStr(ctx, obj, "timing", tres); }
    }
    JS_FreeValue(ctx, t_tojson);

    const n_tojson = unsafe { JS_GetPropertyStr(ctx, data.navigation, "toJSON") };
    if (JS_IsFunction(ctx, n_tojson)) {
        const nres = unsafe { JS_Call(ctx, n_tojson, data.navigation, 0, @ptrCast(&n_tojson)) };
        unsafe { * = JS_SetPropertyStr(ctx, obj, "navigation", nres); }
    }
    JS_FreeValue(ctx, n_tojson);
    return obj;
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

@c fn qjs_global_get_performance(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = argc; * = argv; * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const same_global = (this_val.tag == global.tag) && unsafe { this_val.u.uint64 == global.u.uint64 };
    if (!jsIsUndefined(this_val) && !jsIsNull(this_val) && !same_global) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    return unsafe { JS_DupValue(ctx, func_data[0]) };
}

@c fn qjs_global_set_performance(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const val = if (argc > 0) unsafe { argv[0] } else jsUndefined();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const same_global = (this_val.tag == global.tag) && unsafe { this_val.u.uint64 == global.u.uint64 };
    if (!jsIsUndefined(this_val) && !jsIsNull(this_val) && !same_global) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "performance", JS_DupValue(ctx, val), JS_PROP_C_W_E); }
    return jsUndefined();
}

@c fn qjs_global_get_cross_origin_isolated(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!jsIsUndefined(this_val) && !jsIsNull(this_val)) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        let ok = (this_val.tag == global.tag) && unsafe { this_val.u.uint64 == global.u.uint64 };
        if (!ok) {
            const gt = JS_GetPropertyStr(ctx, global, "globalThis");
            defer JS_FreeValue(ctx, gt);
            if (!jsIsUndefined(gt) && !jsIsNull(gt) && !jsIsException(gt)) {
                ok = (this_val.tag == gt.tag) && unsafe { this_val.u.uint64 == gt.u.uint64 };
            }
        }
        if (!ok) {
            const win = JS_GetPropertyStr(ctx, global, "window");
            defer JS_FreeValue(ctx, win);
            if (!jsIsUndefined(win) && !jsIsNull(win) && !jsIsException(win)) {
                ok = (this_val.tag == win.tag) && unsafe { this_val.u.uint64 == win.u.uint64 };
            }
        }
        if (!ok) {
            return webidlThrowTypeError(ctx, "Illegal invocation");
        }
    }
    return jsBool(isCtxCrossOriginIsolated(ctx));
}

fn perfMarkNavTypeImpl(ctx: *JSContext, perf_val: JSValue, nav_type_code: i32, nav_type_str: []const u8): JSValue {
    if (perf_val.tag != JS_TAG_OBJECT) return jsUndefined();
    const data = getPerfPtr(ctx, perf_val) ?? return jsUndefined();
    let new_base: f64 = @as(f64, @floatFromInt(getHostMilliTimestamp()));
    if (td := getTimingPtr(ctx, data.timing)) {
        if (new_base <= td.navigation_start) {
            new_base = td.navigation_start + 1.0;
        }
        td.navigation_start = new_base;
        td.unload_event_start = 0.0;
        td.unload_event_end = 0.0;
        td.redirect_start = 0.0;
        td.redirect_end = 0.0;
        td.fetch_start = new_base;
        td.domain_lookup_start = new_base;
        td.domain_lookup_end = new_base;
        td.connect_start = new_base;
        td.connect_end = new_base;
        td.secure_connection_start = 0.0;
        td.request_start = new_base + 1.0;
        td.response_start = new_base + 2.0;
        td.response_end = new_base + 3.0;
        td.dom_loading = new_base + 3.0;
        td.dom_interactive = new_base + 4.0;
        td.dom_content_loaded_event_start = new_base + 4.0;
        td.dom_content_loaded_event_end = new_base + 5.0;
        td.dom_complete = new_base + 6.0;
        td.load_event_start = new_base + 6.0;
        td.load_event_end = new_base + 7.0;
    }
    data.time_origin = new_base;
    data.origin_mono_ns = osMonotonicNs();
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, perf_val, "timeOrigin", jsFloat(new_base), JS_PROP_C_W_E);
    }
    if (nd := getNavPtr(ctx, data.navigation)) {
        nd.nav_type = nav_type_code;
    }
    for (ent of data.entries) {
        if (nt := getNavTimingPtr(ctx, ent)) {
            freeBytesC(nt.nav_type);
            nt.nav_type = dupeBytesC(nav_type_str);
        }
    }
    return jsUndefined();
}

@c fn qjs_perf_mark_reload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const perf_val = getArg(argc, argv, 0);
    if (argc >= 2) {
        const type_val = getArg(argc, argv, 1);
        if (type_val.tag == JS_TAG_STRING) {
            const ts = jsValToCAllocString(ctx, type_val);
            defer freeBytesC(ts);
            if (std.mem.eql(u8, ts, "back_forward")) {
                return perfMarkNavTypeImpl(ctx, perf_val, 2, "back_forward");
            } else if (std.mem.eql(u8, ts, "navigate")) {
                return perfMarkNavTypeImpl(ctx, perf_val, 0, "navigate");
            }
        }
    }
    return perfMarkNavTypeImpl(ctx, perf_val, 1, "reload");
}

@c fn qjs_perf_mark_nav_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const perf_val = getArg(argc, argv, 0);
    let type_code_f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &type_code_f, getArg(argc, argv, 1));
    const type_code: i32 = @as(i32, @intFromFloat(type_code_f));
    if (argc >= 3) {
        const sv = getArg(argc, argv, 2);
        if (sv.tag == JS_TAG_STRING) {
            const ts = jsValToCAllocString(ctx, sv);
            defer freeBytesC(ts);
            if (ts.len > 0) {
                return perfMarkNavTypeImpl(ctx, perf_val, type_code, ts);
            }
        }
    }
    if (type_code == 1) return perfMarkNavTypeImpl(ctx, perf_val, 1, "reload");
    if (type_code == 2) return perfMarkNavTypeImpl(ctx, perf_val, 2, "back_forward");
    return perfMarkNavTypeImpl(ctx, perf_val, type_code, "navigate");
}

@c fn qjs_perf_record_unload(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const perf_val = getArg(argc, argv, 0);
    if (perf_val.tag != JS_TAG_OBJECT) return jsUndefined();
    const data = getPerfPtr(ctx, perf_val) ?? return jsUndefined();
    let start_ms: f64 = 0.0;
    let end_ms: f64 = 0.0;
    if (JS_ToFloat64(ctx, &start_ms, getArg(argc, argv, 1)) < 0) return jsUndefined();
    if (JS_ToFloat64(ctx, &end_ms, getArg(argc, argv, 2)) < 0) return jsUndefined();
    if (start_ms < 0.0) start_ms = 0.0;
    if (end_ms < start_ms) end_ms = start_ms;
    if (td := getTimingPtr(ctx, data.timing)) {
        let s = start_ms;
        let e = end_ms;
        if (s < td.navigation_start) s = td.navigation_start;
        if (e < s) e = s;
        td.unload_event_start = s;
        td.unload_event_end = e;
        if (td.fetch_start < e) {
            const delta = e - td.fetch_start;
            td.fetch_start = e;
            if (td.domain_lookup_start < td.fetch_start) td.domain_lookup_start += delta;
            if (td.domain_lookup_end < td.domain_lookup_start) td.domain_lookup_end = td.domain_lookup_start;
            if (td.connect_start < td.domain_lookup_end) td.connect_start = td.domain_lookup_end;
            if (td.connect_end < td.connect_start) td.connect_end = td.connect_start;
            if (td.request_start < td.connect_end) td.request_start = td.connect_end;
            if (td.response_start < td.request_start) td.response_start = td.request_start;
            if (td.response_end < td.response_start) td.response_end = td.response_start;
            if (td.dom_loading < td.response_end) td.dom_loading = td.response_end;
            if (td.dom_interactive < td.dom_loading) td.dom_interactive = td.dom_loading;
            if (td.dom_content_loaded_event_start < td.dom_interactive) td.dom_content_loaded_event_start = td.dom_interactive;
            if (td.dom_content_loaded_event_end < td.dom_content_loaded_event_start) td.dom_content_loaded_event_end = td.dom_content_loaded_event_start;
            if (td.dom_complete < td.dom_content_loaded_event_end) td.dom_complete = td.dom_content_loaded_event_end;
            if (td.load_event_start < td.dom_complete) td.load_event_start = td.dom_complete;
            if (td.load_event_end < td.load_event_start) td.load_event_end = td.load_event_start;
        }
    }
    const rel_s = if (start_ms >= data.time_origin) start_ms - data.time_origin else 0.0;
    const rel_e = if (end_ms >= data.time_origin) end_ms - data.time_origin else rel_s;
    for (ent of data.entries) {
        if (nt := getNavTimingPtr(ctx, ent)) {
            nt.unload_event_start = rel_s;
            nt.unload_event_end = rel_e;
        }
    }
    return jsUndefined();
}

@c fn qjs_perf_record_rt(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const url_val = getArg(argc, argv, 1);
    let url_len: usize = 0;
    const url_ptr = JS_ToCStringLen2(ctx, &url_len, url_val, 0);
    if (url_ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, url_ptr);
    if (url_len == 0) return jsUndefined();
    const url_s = unsafe { url_ptr.?[0..url_len] };

    let body_size: usize = 0;
    if (argc >= 4) {
        const sz_val = getArg(argc, argv, 3);
        let sz_f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &sz_f, sz_val) >= 0 && std.math.isFinite(sz_f) && sz_f > 0.0) {
            body_size = @as(usize, @intFromFloat(sz_f));
        }
    }

    if (argc >= 3) {
        const init_val = getArg(argc, argv, 2);
        if (!jsIsUndefined(init_val) && !jsIsNull(init_val)) {
            let init_len: usize = 0;
            const init_ptr = JS_ToCStringLen2(ctx, &init_len, init_val, 0);
            if (init_ptr != null) {
                defer JS_FreeCString(ctx, init_ptr);
                const init_s = if (init_len > 0) unsafe { init_ptr.?[0..init_len] } else "script";
                recordResourceTimingForWindowFull(ctx, unsafe { argv[0] }, url_s, init_s, 0, false, body_size, "");
                return jsUndefined();
            }
        }
    }

    recordResourceTimingForWindowFull(ctx, unsafe { argv[0] }, url_s, "script", 0, false, body_size, "");
    return jsUndefined();
}

@c fn qjs_perf_set_nav_sizes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    let enc_size: usize = 0;
    let enc_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &enc_f, getArg(argc, argv, 1)) >= 0 && std.math.isFinite(enc_f) && enc_f > 0.0) {
        enc_size = @as(usize, @intFromFloat(enc_f));
    }
    let dec_size: usize = 0;
    let dec_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &dec_f, getArg(argc, argv, 2)) >= 0 && std.math.isFinite(dec_f) && dec_f > 0.0) {
        dec_size = @as(usize, @intFromFloat(dec_f));
    }
    setNavigationTimingSizesForWindow(ctx, unsafe { argv[0] }, enc_size, dec_size);
    return jsUndefined();
}

pub fn registerPerformanceClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    const ctx_origin_mono_ns = osMonotonicNs();
    const ctx_origin_epoch_ms = @as(f64, @floatFromInt(getHostMilliTimestamp()));
    if (g_origin_mono_ns == 0) {
        g_origin_mono_ns = ctx_origin_mono_ns;
        g_origin_epoch_ms = ctx_origin_epoch_ms;
    }

    if (g_perf_entry_class_id == 0) * = JS_NewClassID(rt, &g_perf_entry_class_id);
    if (g_perf_mark_class_id == 0) * = JS_NewClassID(rt, &g_perf_mark_class_id);
    if (g_perf_measure_class_id == 0) * = JS_NewClassID(rt, &g_perf_measure_class_id);
    if (g_vis_state_entry_class_id == 0) * = JS_NewClassID(rt, &g_vis_state_entry_class_id);
    if (g_perf_resource_class_id == 0) * = JS_NewClassID(rt, &g_perf_resource_class_id);
    if (g_perf_nav_timing_class_id == 0) * = JS_NewClassID(rt, &g_perf_nav_timing_class_id);
    if (g_perf_timing_class_id == 0) * = JS_NewClassID(rt, &g_perf_timing_class_id);
    if (g_perf_nav_class_id == 0) * = JS_NewClassID(rt, &g_perf_nav_class_id);
    if (g_perf_class_id == 0) * = JS_NewClassID(rt, &g_perf_class_id);
    if (g_perf_obs_entry_list_class_id == 0) * = JS_NewClassID(rt, &g_perf_obs_entry_list_class_id);
    if (g_perf_obs_class_id == 0) * = JS_NewClassID(rt, &g_perf_obs_class_id);

    // 1. PerformanceEntry
    let entry_def = JSClassDef{ class_name: "PerformanceEntry", finalizer: qjs_perf_entry_finalizer, gc_mark: qjs_perf_entry_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_entry_class_id, &entry_def);
    webidlRegisterDescriptor(g_perf_entry_class_id, 0, "PerformanceEntry");
    const entry_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, entry_proto, "id", qjs_perf_entry_get_id, null);
    webidlDefineGetterSetter(ctx, entry_proto, "name", qjs_perf_entry_get_name, null);
    webidlDefineGetterSetter(ctx, entry_proto, "entryType", qjs_perf_entry_get_entry_type, null);
    webidlDefineGetterSetter(ctx, entry_proto, "startTime", qjs_perf_entry_get_start_time, null);
    webidlDefineGetterSetter(ctx, entry_proto, "duration", qjs_perf_entry_get_duration, null);
    webidlDefineGetterSetter(ctx, entry_proto, "navigationId", qjs_perf_entry_get_navigation_id, null);
    webidlDefineMethod(ctx, entry_proto, "toJSON", qjs_perf_entry_to_json, 0);
    webidlDefineToStringTag(ctx, entry_proto, "PerformanceEntry");
    JS_SetClassProto(ctx, g_perf_entry_class_id, JS_DupValue(ctx, entry_proto));
    const entry_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_entry_ctor, "PerformanceEntry", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, entry_ctor, entry_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PerformanceEntry", entry_ctor, JS_PROP_C_W_E); }

    // 2. PerformanceMark (extends PerformanceEntry)
    let mark_def = JSClassDef{ class_name: "PerformanceMark", finalizer: qjs_perf_entry_finalizer, gc_mark: qjs_perf_entry_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_mark_class_id, &mark_def);
    webidlRegisterDescriptor(g_perf_mark_class_id, g_perf_entry_class_id, "PerformanceMark");
    const mark_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, mark_proto, entry_proto);
    webidlDefineGetterSetter(ctx, mark_proto, "detail", qjs_perf_mark_get_detail, null);
    webidlDefineToStringTag(ctx, mark_proto, "PerformanceMark");
    JS_SetClassProto(ctx, g_perf_mark_class_id, JS_DupValue(ctx, mark_proto));
    const mark_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_mark_ctor, "PerformanceMark", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mark_ctor, mark_proto);
    * = JS_SetPrototype(ctx, mark_ctor, entry_ctor);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PerformanceMark", mark_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mark_proto);

    // 3. PerformanceMeasure (extends PerformanceEntry)
    let measure_def = JSClassDef{ class_name: "PerformanceMeasure", finalizer: qjs_perf_entry_finalizer, gc_mark: qjs_perf_entry_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_measure_class_id, &measure_def);
    webidlRegisterDescriptor(g_perf_measure_class_id, g_perf_entry_class_id, "PerformanceMeasure");
    const measure_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, measure_proto, entry_proto);
    webidlDefineGetterSetter(ctx, measure_proto, "detail", qjs_perf_measure_get_detail, null);
    webidlDefineToStringTag(ctx, measure_proto, "PerformanceMeasure");
    JS_SetClassProto(ctx, g_perf_measure_class_id, JS_DupValue(ctx, measure_proto));
    const measure_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_measure_ctor, "PerformanceMeasure", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, measure_ctor, measure_proto);
    * = JS_SetPrototype(ctx, measure_ctor, entry_ctor);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PerformanceMeasure", measure_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, measure_proto);

    // 3b. VisibilityStateEntry (extends PerformanceEntry)
    let vis_def = JSClassDef{ class_name: "VisibilityStateEntry", finalizer: qjs_perf_entry_finalizer, gc_mark: qjs_perf_entry_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_vis_state_entry_class_id, &vis_def);
    webidlRegisterDescriptor(g_vis_state_entry_class_id, g_perf_entry_class_id, "VisibilityStateEntry");
    const vis_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, vis_proto, entry_proto);
    webidlDefineGetterSetter(ctx, vis_proto, "name", qjs_perf_entry_get_name, null);
    webidlDefineGetterSetter(ctx, vis_proto, "entryType", qjs_perf_entry_get_entry_type, null);
    webidlDefineGetterSetter(ctx, vis_proto, "startTime", qjs_perf_entry_get_start_time, null);
    webidlDefineGetterSetter(ctx, vis_proto, "duration", qjs_perf_entry_get_duration, null);
    webidlDefineToStringTag(ctx, vis_proto, "VisibilityStateEntry");
    JS_SetClassProto(ctx, g_vis_state_entry_class_id, JS_DupValue(ctx, vis_proto));
    const vis_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_entry_ctor, "VisibilityStateEntry", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, vis_ctor, vis_proto);
    * = JS_SetPrototype(ctx, vis_ctor, entry_ctor);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "VisibilityStateEntry", vis_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, vis_proto);

    // 4. PerformanceResourceTiming (extends PerformanceEntry)
    let res_def = JSClassDef{ class_name: "PerformanceResourceTiming", finalizer: qjs_perf_entry_finalizer, gc_mark: qjs_perf_entry_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_resource_class_id, &res_def);
    webidlRegisterDescriptor(g_perf_resource_class_id, g_perf_entry_class_id, "PerformanceResourceTiming");
    const res_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, res_proto, entry_proto);
    webidlDefineGetterSetter(ctx, res_proto, "initiatorType", qjs_perf_res_get_initiator_type, null);
    webidlDefineGetterSetter(ctx, res_proto, "nextHopProtocol", qjs_perf_res_get_next_hop, null);
    webidlDefineGetterSetter(ctx, res_proto, "workerStart", qjs_perf_res_get_worker_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "redirectStart", qjs_perf_res_get_redirect_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "redirectEnd", qjs_perf_res_get_redirect_end, null);
    webidlDefineGetterSetter(ctx, res_proto, "fetchStart", qjs_perf_res_get_fetch_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "domainLookupStart", qjs_perf_res_get_dns_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "domainLookupEnd", qjs_perf_res_get_dns_end, null);
    webidlDefineGetterSetter(ctx, res_proto, "connectStart", qjs_perf_res_get_connect_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "connectEnd", qjs_perf_res_get_connect_end, null);
    webidlDefineGetterSetter(ctx, res_proto, "secureConnectionStart", qjs_perf_res_get_ssl_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "requestStart", qjs_perf_res_get_req_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "responseStart", qjs_perf_res_get_res_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "responseEnd", qjs_perf_res_get_res_end, null);
    webidlDefineGetterSetter(ctx, res_proto, "transferSize", qjs_perf_res_get_transfer_size, null);
    webidlDefineGetterSetter(ctx, res_proto, "encodedBodySize", qjs_perf_res_get_encoded_size, null);
    webidlDefineGetterSetter(ctx, res_proto, "decodedBodySize", qjs_perf_res_get_decoded_size, null);
    webidlDefineGetterSetter(ctx, res_proto, "initiatorUrl", qjs_perf_res_get_initiator_url, null);
    webidlDefineGetterSetter(ctx, res_proto, "renderBlockingStatus", qjs_perf_res_get_render_blocking_status, null);
    webidlDefineGetterSetter(ctx, res_proto, "firstInterimResponseStart", qjs_perf_res_get_first_interim_response_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "finalResponseHeadersStart", qjs_perf_res_get_final_response_headers_start, null);
    webidlDefineGetterSetter(ctx, res_proto, "responseStatus", qjs_perf_res_get_response_status, null);
    webidlDefineGetterSetter(ctx, res_proto, "contentType", qjs_perf_res_get_content_type, null);
    webidlDefineGetterSetter(ctx, res_proto, "serverTiming", qjs_perf_res_get_server_timing, null);
    webidlDefineMethod(ctx, res_proto, "toJSON", qjs_perf_res_to_json, 0);
    webidlDefineToStringTag(ctx, res_proto, "PerformanceResourceTiming");
    JS_SetClassProto(ctx, g_perf_resource_class_id, JS_DupValue(ctx, res_proto));
    const res_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_res_ctor, "PerformanceResourceTiming", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, res_ctor, res_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PerformanceResourceTiming", res_ctor, JS_PROP_C_W_E); }

    // 5. PerformanceNavigationTiming (extends PerformanceResourceTiming)
    let navt_def = JSClassDef{ class_name: "PerformanceNavigationTiming", finalizer: qjs_perf_entry_finalizer, gc_mark: qjs_perf_entry_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_nav_timing_class_id, &navt_def);
    webidlRegisterDescriptor(g_perf_nav_timing_class_id, g_perf_resource_class_id, "PerformanceNavigationTiming");
    const navt_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, navt_proto, res_proto);
    webidlDefineGetterSetter(ctx, navt_proto, "name", qjs_perf_nav_timing_get_name, qjs_perf_nav_timing_set_name);
    webidlDefineGetterSetter(ctx, navt_proto, "type", qjs_perf_nav_timing_get_type, null);
    webidlDefineGetterSetter(ctx, navt_proto, "redirectCount", qjs_perf_nav_timing_get_redirect_count, null);
    webidlDefineGetterSetter(ctx, navt_proto, "unloadEventStart", qjs_perf_nav_timing_get_unload_start, null);
    webidlDefineGetterSetter(ctx, navt_proto, "unloadEventEnd", qjs_perf_nav_timing_get_unload_end, null);
    webidlDefineGetterSetter(ctx, navt_proto, "domInteractive", qjs_perf_nav_timing_get_dom_interactive, null);
    webidlDefineGetterSetter(ctx, navt_proto, "domContentLoadedEventStart", qjs_perf_nav_timing_get_dcl_start, null);
    webidlDefineGetterSetter(ctx, navt_proto, "domContentLoadedEventEnd", qjs_perf_nav_timing_get_dcl_end, null);
    webidlDefineGetterSetter(ctx, navt_proto, "domComplete", qjs_perf_nav_timing_get_dom_complete, null);
    webidlDefineGetterSetter(ctx, navt_proto, "loadEventStart", qjs_perf_nav_timing_get_load_start, null);
    webidlDefineGetterSetter(ctx, navt_proto, "loadEventEnd", qjs_perf_nav_timing_get_load_end, null);
    webidlDefineMethod(ctx, navt_proto, "toJSON", qjs_perf_nav_timing_to_json, 0);
    webidlDefineToStringTag(ctx, navt_proto, "PerformanceNavigationTiming");
    JS_SetClassProto(ctx, g_perf_nav_timing_class_id, JS_DupValue(ctx, navt_proto));
    const navt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_nav_timing_ctor, "PerformanceNavigationTiming", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, navt_ctor, navt_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PerformanceNavigationTiming", navt_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, navt_proto);
    JS_FreeValue(ctx, res_proto);
    JS_FreeValue(ctx, entry_proto);

    // 6. PerformanceTiming
    let pt_def = JSClassDef{ class_name: "PerformanceTiming", finalizer: qjs_perf_timing_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_timing_class_id, &pt_def);
    webidlRegisterDescriptor(g_perf_timing_class_id, 0, "PerformanceTiming");
    const pt_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, pt_proto, "navigationStart", qjs_pt_nav_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "unloadEventStart", qjs_pt_unload_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "unloadEventEnd", qjs_pt_unload_end, null);
    webidlDefineGetterSetter(ctx, pt_proto, "redirectStart", qjs_pt_redirect_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "redirectEnd", qjs_pt_redirect_end, null);
    webidlDefineGetterSetter(ctx, pt_proto, "fetchStart", qjs_pt_fetch_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "domainLookupStart", qjs_pt_dns_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "domainLookupEnd", qjs_pt_dns_end, null);
    webidlDefineGetterSetter(ctx, pt_proto, "connectStart", qjs_pt_connect_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "connectEnd", qjs_pt_connect_end, null);
    webidlDefineGetterSetter(ctx, pt_proto, "secureConnectionStart", qjs_pt_ssl_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "requestStart", qjs_pt_req_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "responseStart", qjs_pt_res_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "responseEnd", qjs_pt_res_end, null);
    webidlDefineGetterSetter(ctx, pt_proto, "domLoading", qjs_pt_dom_loading, null);
    webidlDefineGetterSetter(ctx, pt_proto, "domInteractive", qjs_pt_dom_interactive, null);
    webidlDefineGetterSetter(ctx, pt_proto, "domContentLoadedEventStart", qjs_pt_dcl_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "domContentLoadedEventEnd", qjs_pt_dcl_end, null);
    webidlDefineGetterSetter(ctx, pt_proto, "domComplete", qjs_pt_dom_complete, null);
    webidlDefineGetterSetter(ctx, pt_proto, "loadEventStart", qjs_pt_load_start, null);
    webidlDefineGetterSetter(ctx, pt_proto, "loadEventEnd", qjs_pt_load_end, null);
    webidlDefineMethod(ctx, pt_proto, "toJSON", qjs_perf_timing_to_json, 0);
    webidlDefineToStringTag(ctx, pt_proto, "PerformanceTiming");
    JS_SetClassProto(ctx, g_perf_timing_class_id, JS_DupValue(ctx, pt_proto));
    const pt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_timing_ctor, "PerformanceTiming", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, pt_ctor, pt_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PerformanceTiming", pt_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, pt_proto);

    // 7. PerformanceNavigation
    let pn_def = JSClassDef{ class_name: "PerformanceNavigation", finalizer: qjs_perf_nav_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_nav_class_id, &pn_def);
    webidlRegisterDescriptor(g_perf_nav_class_id, 0, "PerformanceNavigation");
    const pn_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, pn_proto, "type", qjs_perf_nav_get_type, null);
    webidlDefineGetterSetter(ctx, pn_proto, "redirectCount", qjs_perf_nav_get_redirect_count, null);
    webidlDefineMethod(ctx, pn_proto, "toJSON", qjs_perf_nav_to_json, 0);
    webidlDefineToStringTag(ctx, pn_proto, "PerformanceNavigation");
    JS_SetClassProto(ctx, g_perf_nav_class_id, JS_DupValue(ctx, pn_proto));
    const pn_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_nav_ctor, "PerformanceNavigation", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, pn_ctor, pn_proto);
    webidlDefineConstant(ctx, pn_ctor, pn_proto, "TYPE_NAVIGATE", 0);
    webidlDefineConstant(ctx, pn_ctor, pn_proto, "TYPE_RELOAD", 1);
    webidlDefineConstant(ctx, pn_ctor, pn_proto, "TYPE_BACK_FORWARD", 2);
    webidlDefineConstant(ctx, pn_ctor, pn_proto, "TYPE_RESERVED", 255);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PerformanceNavigation", pn_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, pn_proto);

    // 8. Performance (inherits EventTarget.prototype)
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    let et_proto = jsUndefined();
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, et_proto);

    let perf_def = JSClassDef{ class_name: "Performance", finalizer: qjs_perf_finalizer, gc_mark: qjs_perf_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_class_id, &perf_def);
    webidlRegisterDescriptor(g_perf_class_id, 0, "Performance");
    const perf_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, perf_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, perf_proto, "timeOrigin", qjs_perf_get_time_origin, null);
    webidlDefineGetterSetter(ctx, perf_proto, "timing", qjs_perf_get_timing, null);
    webidlDefineGetterSetter(ctx, perf_proto, "navigation", qjs_perf_get_navigation, null);
    webidlDefineMethod(ctx, perf_proto, "now", qjs_perf_now, 0);
    webidlDefineMethod(ctx, perf_proto, "mark", qjs_perf_mark, 1);
    webidlDefineMethod(ctx, perf_proto, "measure", qjs_perf_measure, 1);
    webidlDefineMethod(ctx, perf_proto, "getEntries", qjs_perf_get_entries, 0);
    webidlDefineMethod(ctx, perf_proto, "getEntriesByName", qjs_perf_get_entries_by_name, 1);
    webidlDefineMethod(ctx, perf_proto, "getEntriesByType", qjs_perf_get_entries_by_type, 1);
    webidlDefineMethod(ctx, perf_proto, "clearMarks", qjs_perf_clear_marks, 0);
    webidlDefineMethod(ctx, perf_proto, "clearMeasures", qjs_perf_clear_measures, 0);
    webidlDefineMethod(ctx, perf_proto, "clearResourceTimings", qjs_perf_clear_resource_timings, 0);
    webidlDefineMethod(ctx, perf_proto, "setResourceTimingBufferSize", qjs_perf_set_resource_buf_size, 1);
    webidlDefineGetterSetter(ctx, perf_proto, "onresourcetimingbufferfull", qjs_perf_get_on_buffer_full, qjs_perf_set_on_buffer_full);
    webidlDefineMethod(ctx, perf_proto, "toJSON", qjs_perf_to_json, 0);
    webidlDefineToStringTag(ctx, perf_proto, "Performance");
    JS_SetClassProto(ctx, g_perf_class_id, JS_DupValue(ctx, perf_proto));
    const perf_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_ctor, "Performance", 0, JS_CFUNC_constructor, 0) };
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor) && et_ctor.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, perf_ctor, et_ctor);
    }
    * = JS_SetConstructor(ctx, perf_ctor, perf_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Performance", perf_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, perf_proto);

    // 9. PerformanceObserverEntryList
    let list_def = JSClassDef{ class_name: "PerformanceObserverEntryList", finalizer: qjs_perf_obs_list_finalizer, gc_mark: qjs_perf_obs_list_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_obs_entry_list_class_id, &list_def);
    webidlRegisterDescriptor(g_perf_obs_entry_list_class_id, 0, "PerformanceObserverEntryList");
    const list_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, list_proto, "getEntries", qjs_perf_obs_list_get_entries, 0);
    webidlDefineMethod(ctx, list_proto, "getEntriesByType", qjs_perf_obs_list_get_by_type, 1);
    webidlDefineMethod(ctx, list_proto, "getEntriesByName", qjs_perf_obs_list_get_by_name, 1);
    webidlDefineToStringTag(ctx, list_proto, "PerformanceObserverEntryList");
    JS_SetClassProto(ctx, g_perf_obs_entry_list_class_id, JS_DupValue(ctx, list_proto));
    const list_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_obs_list_ctor, "PerformanceObserverEntryList", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, list_ctor, list_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PerformanceObserverEntryList", list_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, list_proto);

    // 10. PerformanceObserver
    let obs_def = JSClassDef{ class_name: "PerformanceObserver", finalizer: qjs_perf_obs_finalizer, gc_mark: qjs_perf_obs_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_perf_obs_class_id, &obs_def);
    webidlRegisterDescriptor(g_perf_obs_class_id, 0, "PerformanceObserver");
    const obs_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, obs_proto, "observe", qjs_perf_obs_observe, 0);
    webidlDefineMethod(ctx, obs_proto, "disconnect", qjs_perf_obs_disconnect, 0);
    webidlDefineMethod(ctx, obs_proto, "takeRecords", qjs_perf_obs_take_records, 0);
    webidlDefineToStringTag(ctx, obs_proto, "PerformanceObserver");
    JS_SetClassProto(ctx, g_perf_obs_class_id, JS_DupValue(ctx, obs_proto));
    const obs_ctor = unsafe { JS_NewCFunction2(ctx, qjs_perf_obs_ctor, "PerformanceObserver", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, obs_ctor, obs_proto);
    webidlDefineGetterSetter(ctx, obs_ctor, "supportedEntryTypes", qjs_perf_obs_get_supported_types, null);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PerformanceObserver", obs_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, obs_proto);

    // 11. Global performance accessor (per-context timeOrigin & monotonic origin)
    const perf_instance = makePerformanceInstance(ctx, ctx_origin_mono_ns, ctx_origin_epoch_ms);
    let perf_data_arr: [1]JSValue = [perf_instance];
    const perf_getter = unsafe { JS_NewCFunctionData2(ctx, qjs_global_get_performance, "get performance", 0, 0, 1, @ptrCast(&perf_data_arr[0])) };
    const perf_setter = unsafe { JS_NewCFunction2(ctx, qjs_global_set_performance, "set performance", 1, 0, 0) };
    const perf_atom = unsafe { JS_NewAtom(ctx, "performance") };
    unsafe { * = JS_DefinePropertyGetSet(ctx, global_obj, perf_atom, perf_getter, perf_setter, JS_PROP_C_W_E); }
    unsafe { JS_FreeAtom(ctx, perf_atom); }
    JS_FreeValue(ctx, perf_instance);

    // 12. Internal reload/nav_type/unload hooks for iframe/window navigation
    const mark_reload_fn = unsafe { JS_NewCFunction2(ctx, qjs_perf_mark_reload, "__capsurf_perf_mark_reload", 2, 0, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_perf_mark_reload", mark_reload_fn, JS_PROP_C_W_E); }
    const mark_nav_type_fn = unsafe { JS_NewCFunction2(ctx, qjs_perf_mark_nav_type, "__capsurf_perf_mark_nav_type", 3, 0, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_perf_mark_nav_type", mark_nav_type_fn, JS_PROP_C_W_E); }
    const record_unload_fn = unsafe { JS_NewCFunction2(ctx, qjs_perf_record_unload, "__capsurf_perf_record_unload", 3, 0, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_perf_record_unload", record_unload_fn, JS_PROP_C_W_E); }
    const record_rt_fn = unsafe { JS_NewCFunction2(ctx, qjs_perf_record_rt, "__capsurf_record_rt", 4, 0, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_record_rt", record_rt_fn, JS_PROP_C_W_E); }
    const set_nav_sizes_fn = unsafe { JS_NewCFunction2(ctx, qjs_perf_set_nav_sizes, "__capsurf_set_nav_sizes", 3, 0, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_set_nav_sizes", set_nav_sizes_fn, JS_PROP_C_W_E); }

    // 13. Default crossOriginIsolated getter (false for non-isolated contexts) if unset
    const existing_coi = unsafe { JS_GetPropertyStr(ctx, global_obj, "crossOriginIsolated") };
    if (jsIsUndefined(existing_coi)) {
        webidlDefineGetterSetter(ctx, global_obj, "crossOriginIsolated", qjs_global_get_cross_origin_isolated, null);
    }
    JS_FreeValue(ctx, existing_coi);
}
