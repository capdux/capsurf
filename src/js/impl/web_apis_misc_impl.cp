// src/js/impl/web_apis_misc_impl.cp
// Native CP implementation for TimeRanges, MediaError, ServiceWorkerContainer,
// ServiceWorkerRegistration, VisualViewport (+ global.visualViewport),
// VTTRegion, NavigateEvent, Navigation (+ global.navigation), CookieChangeEvent.

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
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
    JS_SetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_ToFloat64,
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

let g_timeranges_class_id: u32 = 0;
let g_mediaerror_class_id: u32 = 0;
let g_sw_container_class_id: u32 = 0;
let g_sw_reg_class_id: u32 = 0;
let g_visual_viewport_class_id: u32 = 0;
let g_vtt_region_class_id: u32 = 0;
let g_navigate_event_class_id: u32 = 0;
let g_navigation_class_id: u32 = 0;
let g_cookie_change_event_class_id: u32 = 0;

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
        JS_FreeValue(ctx, r);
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
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    return JS_NewObjectClass(ctx, g_timeranges_class_id);
}

@c fn qjs_timeranges_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsInt(0);
}

@c fn qjs_timeranges_range_err(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return webidlThrowDOMException(ctx, "Index out of range", "IndexSizeError");
}

// ============================================================================
// 2. MediaError
// ============================================================================

@c fn qjs_mediaerror_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    return JS_NewObjectClass(ctx, g_mediaerror_class_id);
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

@c fn qjs_vv_get_page_left(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsFloat(wmReadGlobalF64(ctx, "scrollX", 0.0));
}

@c fn qjs_vv_get_page_top(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsFloat(wmReadGlobalF64(ctx, "scrollY", 0.0));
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
        std.heap.c_allocator.destroy(data);
    }
}

@c fn qjs_vtt_region_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const obj = JS_NewObjectClass(ctx, g_vtt_region_class_id);
    if (jsIsException(obj)) return obj;
    let data = std.heap.c_allocator.create(VTTRegionData) catch {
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

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);

    let cancelable = false;
    if (init_val.tag == JS_TAG_OBJECT) {
        const cv = unsafe { JS_GetPropertyStr(ctx, init_val, "cancelable") };
        cancelable = jsToBool(ctx, cv);
        JS_FreeValue(ctx, cv);
    }
    const ev_init = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, ev_init, "bubbles", jsBool(false));
        * = JS_SetPropertyStr(ctx, ev_init, "cancelable", jsBool(cancelable));
        * = JS_SetPropertyStr(ctx, ev_init, "composed", jsBool(false));
    }
    defer JS_FreeValue(ctx, ev_init);

    let obj = JS_NewObjectClass(ctx, g_navigate_event_class_id);
    if (jsIsException(obj)) return obj;
    if (JS_IsFunction(ctx, ev_ctor)) {
        let ev_args: [2]JSValue = [type_val, ev_init];
        const r = JS_Call(ctx, ev_ctor, obj, 2, unsafe { @ptrCast(&ev_args[0]) });
        JS_FreeValue(ctx, r);
    }

    let nav_type = jsNewString(ctx, "push");
    let dest = jsUndefined();
    let can_intercept = false;
    let user_initiated = false;
    let hash_change = false;
    let sig = jsUndefined();
    let form_data = jsNull();
    let dl_req = jsNull();
    let info = jsUndefined();

    if (init_val.tag == JS_TAG_OBJECT) {
        const nt = unsafe { JS_GetPropertyStr(ctx, init_val, "navigationType") };
        if (jsToBool(ctx, nt)) {
            JS_FreeValue(ctx, nav_type);
            nav_type = nt;
        } else JS_FreeValue(ctx, nt);
        dest = unsafe { JS_GetPropertyStr(ctx, init_val, "destination") };
        const ci = unsafe { JS_GetPropertyStr(ctx, init_val, "canIntercept") };
        can_intercept = jsToBool(ctx, ci);
        JS_FreeValue(ctx, ci);
        const ui = unsafe { JS_GetPropertyStr(ctx, init_val, "userInitiated") };
        user_initiated = jsToBool(ctx, ui);
        JS_FreeValue(ctx, ui);
        const hc = unsafe { JS_GetPropertyStr(ctx, init_val, "hashChange") };
        hash_change = jsToBool(ctx, hc);
        JS_FreeValue(ctx, hc);
        sig = unsafe { JS_GetPropertyStr(ctx, init_val, "signal") };
        const fd = unsafe { JS_GetPropertyStr(ctx, init_val, "formData") };
        if (!jsIsUndefined(fd)) { JS_FreeValue(ctx, form_data); form_data = fd; } else JS_FreeValue(ctx, fd);
        const dr = unsafe { JS_GetPropertyStr(ctx, init_val, "downloadRequest") };
        if (!jsIsUndefined(dr)) { JS_FreeValue(ctx, dl_req); dl_req = dr; } else JS_FreeValue(ctx, dr);
        info = unsafe { JS_GetPropertyStr(ctx, init_val, "info") };
    }

    if (!jsToBool(ctx, dest)) {
        JS_FreeValue(ctx, dest);
        dest = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, dest, "url", jsNewString(ctx, ""));
            * = JS_SetPropertyStr(ctx, dest, "key", jsNewString(ctx, ""));
            * = JS_SetPropertyStr(ctx, dest, "id", jsNewString(ctx, ""));
            * = JS_SetPropertyStr(ctx, dest, "index", jsInt(-1));
            * = JS_SetPropertyStr(ctx, dest, "sameDocument", jsBool(false));
        }
        webidlDefineMethod(ctx, dest, "getState", qjs_nav_dest_get_state, 0);
    }
    if (!jsToBool(ctx, sig)) {
        JS_FreeValue(ctx, sig);
        sig = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, sig, "aborted", jsBool(false));
            * = JS_SetPropertyStr(ctx, sig, "reason", jsUndefined());
        }
        webidlDefineMethod(ctx, sig, "addEventListener", qjs_nav_noop, 2);
        webidlDefineMethod(ctx, sig, "removeEventListener", qjs_nav_noop, 2);
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "navigationType", nav_type);
        * = JS_SetPropertyStr(ctx, obj, "destination", dest);
        * = JS_SetPropertyStr(ctx, obj, "canIntercept", jsBool(can_intercept));
        * = JS_SetPropertyStr(ctx, obj, "userInitiated", jsBool(user_initiated));
        * = JS_SetPropertyStr(ctx, obj, "hashChange", jsBool(hash_change));
        * = JS_SetPropertyStr(ctx, obj, "signal", sig);
        * = JS_SetPropertyStr(ctx, obj, "formData", form_data);
        * = JS_SetPropertyStr(ctx, obj, "downloadRequest", dl_req);
        * = JS_SetPropertyStr(ctx, obj, "info", info);
        * = JS_SetPropertyStr(ctx, obj, "_intercepted", jsBool(false));
        * = JS_SetPropertyStr(ctx, obj, "_interceptHandlers", JS_NewArray(ctx));
    }
    return obj;
}

@c fn qjs_navigate_event_intercept(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ci = unsafe { JS_GetPropertyStr(ctx, this_val, "canIntercept") };
    const can_i = jsToBool(ctx, ci);
    JS_FreeValue(ctx, ci);
    if (!can_i) {
        return webidlThrowTypeError(ctx, "Failed to execute 'intercept' on 'NavigateEvent': Cannot intercept cross-origin navigation.");
    }
    const dp = unsafe { JS_GetPropertyStr(ctx, this_val, "defaultPrevented") };
    const def_p = jsToBool(ctx, dp);
    JS_FreeValue(ctx, dp);
    if (def_p) return jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_intercepted", jsBool(true)); }
    const opts = wmGetArg(argc, argv, 0);
    if (opts.tag == JS_TAG_OBJECT) {
        const h = unsafe { JS_GetPropertyStr(ctx, opts, "handler") };
        if (JS_IsFunction(ctx, h)) {
            const arr = unsafe { JS_GetPropertyStr(ctx, this_val, "_interceptHandlers") };
            const push_fn = unsafe { JS_GetPropertyStr(ctx, arr, "push") };
            if (JS_IsFunction(ctx, push_fn)) {
                let pargs: [1]JSValue = [h];
                const pr = JS_Call(ctx, push_fn, arr, 1, unsafe { @ptrCast(&pargs[0]) });
                JS_FreeValue(ctx, pr);
            }
            JS_FreeValue(ctx, push_fn);
            JS_FreeValue(ctx, arr);
        }
        JS_FreeValue(ctx, h);
    }
    return jsUndefined();
}

@c fn qjs_navigation_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Illegal constructor");
    const obj = JS_NewObjectClass(ctx, g_navigation_class_id);
    if (jsIsException(obj)) return obj;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    wmCallEventTargetInit(ctx, g, obj);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "onnavigate", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onnavigatesuccess", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "onnavigateerror", jsNull());
        * = JS_SetPropertyStr(ctx, obj, "oncurrententrychange", jsNull());
    }
    return obj;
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

pub fn registerWebApisMiscClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    const et_proto = wmDupEventTargetProto(ctx, global_obj);
    defer JS_FreeValue(ctx, et_proto);
    const ev_proto = wmDupEventProto(ctx, global_obj);
    defer JS_FreeValue(ctx, ev_proto);

    // 1. TimeRanges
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

    // 3. ServiceWorkerContainer & ServiceWorkerRegistration
    if (g_sw_container_class_id == 0) * = JS_NewClassID(rt, &g_sw_container_class_id);
    let swc_def = JSClassDef{ class_name: "ServiceWorkerContainer", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_sw_container_class_id, &swc_def);
    webidlRegisterDescriptor(g_sw_container_class_id, 0, "ServiceWorkerContainer");
    const swc_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, swc_proto, et_proto);
    webidlDefineToStringTag(ctx, swc_proto, "ServiceWorkerContainer");
    JS_SetClassProto(ctx, g_sw_container_class_id, JS_DupValue(ctx, swc_proto));
    const swc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_sw_container_ctor, "ServiceWorkerContainer", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, swc_ctor, swc_proto);
    wmInstallGlobalAlias(ctx, global_obj, "ServiceWorkerContainer", swc_ctor);
    JS_FreeValue(ctx, swc_ctor);
    JS_FreeValue(ctx, swc_proto);

    if (g_sw_reg_class_id == 0) * = JS_NewClassID(rt, &g_sw_reg_class_id);
    let swr_def = JSClassDef{ class_name: "ServiceWorkerRegistration", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_sw_reg_class_id, &swr_def);
    webidlRegisterDescriptor(g_sw_reg_class_id, 0, "ServiceWorkerRegistration");
    const swr_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, swr_proto, et_proto);
    webidlDefineToStringTag(ctx, swr_proto, "ServiceWorkerRegistration");
    JS_SetClassProto(ctx, g_sw_reg_class_id, JS_DupValue(ctx, swr_proto));
    const swr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_sw_reg_ctor, "ServiceWorkerRegistration", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, swr_ctor, swr_proto);
    wmInstallGlobalAlias(ctx, global_obj, "ServiceWorkerRegistration", swr_ctor);
    JS_FreeValue(ctx, swr_ctor);
    JS_FreeValue(ctx, swr_proto);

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
    webidlDefineMethod(ctx, ne_proto, "intercept", qjs_navigate_event_intercept, 1);
    webidlDefineMethod(ctx, ne_proto, "scroll", qjs_nav_noop, 0);
    webidlDefineToStringTag(ctx, ne_proto, "NavigateEvent");
    JS_SetClassProto(ctx, g_navigate_event_class_id, JS_DupValue(ctx, ne_proto));
    const ne_ctor = unsafe { JS_NewCFunction2(ctx, qjs_navigate_event_ctor, "NavigateEvent", 2, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ne_ctor, ne_proto);
    wmInstallGlobalAlias(ctx, global_obj, "NavigateEvent", ne_ctor);
    JS_FreeValue(ctx, ne_ctor);
    JS_FreeValue(ctx, ne_proto);

    if (g_navigation_class_id == 0) * = JS_NewClassID(rt, &g_navigation_class_id);
    let nav_def = JSClassDef{ class_name: "Navigation", finalizer: null, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_navigation_class_id, &nav_def);
    webidlRegisterDescriptor(g_navigation_class_id, 0, "Navigation");
    const nav_proto = JS_NewObject(ctx);
    if (et_proto.tag == JS_TAG_OBJECT) * = JS_SetPrototype(ctx, nav_proto, et_proto);
    webidlDefineToStringTag(ctx, nav_proto, "Navigation");
    JS_SetClassProto(ctx, g_navigation_class_id, JS_DupValue(ctx, nav_proto));
    const nav_ctor = unsafe { JS_NewCFunction2(ctx, qjs_navigation_ctor, "Navigation", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nav_ctor, nav_proto);
    wmInstallGlobalAlias(ctx, global_obj, "Navigation", nav_ctor);
    let dummy: [1]JSValue = [jsUndefined()];
    const nav_inst = JS_CallConstructor(ctx, nav_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
    if (!jsIsException(nav_inst)) {
        wmInstallGlobalAlias(ctx, global_obj, "navigation", nav_inst);
    }
    JS_FreeValue(ctx, nav_inst);
    JS_FreeValue(ctx, nav_ctor);
    JS_FreeValue(ctx, nav_proto);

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
}
