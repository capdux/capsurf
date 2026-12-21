// src/js/impl/geometry_impl.cp
// Native CP implementation for DOMPointReadOnly, DOMPoint, DOMRectReadOnly, DOMRect, DOMRectList (Phase 1326B)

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
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_IsArray,
    JS_ToFloat64,
    JS_ToInt64,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_PROP_C_W_E,
    JS_PROP_ENUMERABLE,
    JS_PROP_CONFIGURABLE,
    jsInt,
    jsFloat,
    jsBool,
    jsToBool,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlThrowTypeError,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

pub let g_dompointro_class_id: u32 = 0;
pub let g_dompoint_class_id: u32 = 0;
pub let g_domrectro_class_id: u32 = 0;
pub let g_domrect_class_id: u32 = 0;
pub let g_domrectlist_class_id: u32 = 0;

struct DomPointData {
    x: f64;
    y: f64;
    z: f64;
    w: f64;
}

struct DomRectData {
    x: f64;
    y: f64;
    width: f64;
    height: f64;
}

struct DomRectListData {
    items: []JSValue;
}

// QuickJS opaque state objects are owned by the JS GC and freed in finalizers.
@c fn qjs_point_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_dompointro_class_id)) {
        unsafe { std.heap.c_allocator.destroy(@as(*DomPointData, @ptrCast(ptr))); }
        return;
    }
    if (ptr := JS_GetOpaque(val, g_dompoint_class_id)) {
        unsafe { std.heap.c_allocator.destroy(@as(*DomPointData, @ptrCast(ptr))); }
    }
}

@c fn qjs_rect_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_domrectro_class_id)) {
        unsafe { std.heap.c_allocator.destroy(@as(*DomRectData, @ptrCast(ptr))); }
        return;
    }
    if (ptr := JS_GetOpaque(val, g_domrect_class_id)) {
        unsafe { std.heap.c_allocator.destroy(@as(*DomRectData, @ptrCast(ptr))); }
    }
}

@c fn qjs_rectlist_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_domrectlist_class_id)) {
        const data = unsafe { @as(*DomRectListData, @ptrCast(ptr)) };
        for (it of data.items) {
            JS_FreeValueRT(rt, it);
        }
        unsafe {
            if (data.items.len > 0) std.heap.c_allocator.free(data.items);
            std.heap.c_allocator.destroy(data);
        }
    }
}

@c fn qjs_rectlist_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_domrectlist_class_id)) {
        const data = unsafe { @as(*DomRectListData, @ptrCast(ptr)) };
        for (it of data.items) {
            JS_MarkValue(rt, it, mark_func);
        }
    }
}

fn getPointPtr(ctx: *JSContext, val: JSValue, require_mutable: bool): (*DomPointData)? {
    if (!require_mutable) {
        if (ptr := JS_GetOpaque(val, g_dompointro_class_id)) {
            return unsafe { @as(*DomPointData, @ptrCast(ptr)) };
        }
    }
    if (ptr := JS_GetOpaque(val, g_dompoint_class_id)) {
        return unsafe { @as(*DomPointData, @ptrCast(ptr)) };
    }
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

fn getRectPtr(ctx: *JSContext, val: JSValue, require_mutable: bool): (*DomRectData)? {
    if (!require_mutable) {
        if (ptr := JS_GetOpaque(val, g_domrectro_class_id)) {
            return unsafe { @as(*DomRectData, @ptrCast(ptr)) };
        }
    }
    if (ptr := JS_GetOpaque(val, g_domrect_class_id)) {
        return unsafe { @as(*DomRectData, @ptrCast(ptr)) };
    }
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

fn toNumDefault(ctx: *JSContext, val: JSValue, def_val: f64): f64 {
    if (jsIsUndefined(val)) return def_val;
    let out: f64 = 0.0;
    * = JS_ToFloat64(ctx, &out, val);
    return out;
}

fn makePointInstance(ctx: *JSContext, cid: u32, x: f64, y: f64, z: f64, w: f64): JSValue {
    const alloc = std.heap.c_allocator;
    // Opaque object freed by qjs_point_finalizer.
    let data = unsafe { alloc.create(DomPointData) } catch return jsException();
    data.* = DomPointData { x: x, y: y, z: z, w: w };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

fn makeRectInstance(ctx: *JSContext, cid: u32, x: f64, y: f64, width: f64, height: f64): JSValue {
    const alloc = std.heap.c_allocator;
    // Opaque object freed by qjs_rect_finalizer.
    let data = unsafe { alloc.create(DomRectData) } catch return jsException();
    data.* = DomRectData { x: x, y: y, width: width, height: height };
    const obj = JS_NewObjectClass(ctx, cid);
    if (jsIsException(obj)) {
        unsafe { alloc.destroy(data); }
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    return obj;
}

@c fn qjs_dompointro_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Failed to construct 'DOMPointReadOnly': Please use the 'new' operator.");
    const x = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const y = if (argc >= 2) toNumDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const z = if (argc >= 3) toNumDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const w = if (argc >= 4) toNumDefault(ctx, unsafe { argv[3] }, 1.0) else 1.0;
    return makePointInstance(ctx, g_dompointro_class_id, x, y, z, w);
}

@c fn qjs_dompoint_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Failed to construct 'DOMPoint': Please use the 'new' operator.");
    const x = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const y = if (argc >= 2) toNumDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const z = if (argc >= 3) toNumDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const w = if (argc >= 4) toNumDefault(ctx, unsafe { argv[3] }, 1.0) else 1.0;
    return makePointInstance(ctx, g_dompoint_class_id, x, y, z, w);
}

fn fromPointImpl(ctx: *JSContext, cid: u32, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1 || unsafe { argv[0] }.tag != JS_TAG_OBJECT) {
        return makePointInstance(ctx, cid, 0.0, 0.0, 0.0, 1.0);
    }
    const o = unsafe { argv[0] };
    const xv = unsafe { JS_GetPropertyStr(ctx, o, "x") };
    const yv = unsafe { JS_GetPropertyStr(ctx, o, "y") };
    const zv = unsafe { JS_GetPropertyStr(ctx, o, "z") };
    const wv = unsafe { JS_GetPropertyStr(ctx, o, "w") };
    defer JS_FreeValue(ctx, xv);
    defer JS_FreeValue(ctx, yv);
    defer JS_FreeValue(ctx, zv);
    defer JS_FreeValue(ctx, wv);
    return makePointInstance(ctx, cid, toNumDefault(ctx, xv, 0.0), toNumDefault(ctx, yv, 0.0), toNumDefault(ctx, zv, 0.0), toNumDefault(ctx, wv, 1.0));
}

@c fn qjs_dompointro_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return fromPointImpl(ctx, g_dompointro_class_id, argc, argv);
}

@c fn qjs_dompoint_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return fromPointImpl(ctx, g_dompoint_class_id, argc, argv);
}

@c fn qjs_point_get_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const p = getPointPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(p.x);
}
@c fn qjs_point_get_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const p = getPointPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(p.y);
}
@c fn qjs_point_get_z(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const p = getPointPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(p.z);
}
@c fn qjs_point_get_w(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const p = getPointPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(p.w);
}
@c fn qjs_point_set_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let p = getPointPtr(ctx, this_val, true) orelse return jsException();
    p.x = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    return jsUndefined();
}
@c fn qjs_point_set_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let p = getPointPtr(ctx, this_val, true) orelse return jsException();
    p.y = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    return jsUndefined();
}
@c fn qjs_point_set_z(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let p = getPointPtr(ctx, this_val, true) orelse return jsException();
    p.z = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    return jsUndefined();
}
@c fn qjs_point_set_w(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let p = getPointPtr(ctx, this_val, true) orelse return jsException();
    p.w = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 1.0) else 1.0;
    return jsUndefined();
}

@c fn qjs_point_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const p = getPointPtr(ctx, this_val, false) orelse return jsException();
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(p.x));
        * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(p.y));
        * = JS_SetPropertyStr(ctx, obj, "z", jsFloat(p.z));
        * = JS_SetPropertyStr(ctx, obj, "w", jsFloat(p.w));
    }
    return obj;
}

@c fn qjs_point_matrix_transform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const p = getPointPtr(ctx, this_val, false) orelse return jsException();
    const arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    const dm_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMMatrixReadOnly") };
    JS_FreeValue(ctx, g);
    defer JS_FreeValue(ctx, dm_ctor);
    let m_val = jsUndefined();
    let owns_m = false;
    if (!jsIsUndefined(dm_ctor) && arg.tag == JS_TAG_OBJECT) {
        const from_fn = unsafe { JS_GetPropertyStr(ctx, dm_ctor, "fromMatrix") };
        let args: [1]JSValue = [arg];
        m_val = JS_Call(ctx, from_fn, dm_ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, from_fn);
        owns_m = true;
    } else if (!jsIsUndefined(dm_ctor)) {
        const from_fn = unsafe { JS_GetPropertyStr(ctx, dm_ctor, "fromMatrix") };
        let empty_obj = JS_NewObject(ctx);
        let args: [1]JSValue = [empty_obj];
        m_val = JS_Call(ctx, from_fn, dm_ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, empty_obj);
        JS_FreeValue(ctx, from_fn);
        owns_m = true;
    }
    defer if (owns_m) JS_FreeValue(ctx, m_val);
    if (jsIsException(m_val)) return m_val;

    const is2d_v = unsafe { JS_GetPropertyStr(ctx, m_val, "is2D") };
    const is2d = jsToBool(ctx, is2d_v);
    JS_FreeValue(ctx, is2d_v);
    if (is2d && p.z == 0.0 && p.w == 1.0) {
        const av = unsafe { JS_GetPropertyStr(ctx, m_val, "a") };
        const bv = unsafe { JS_GetPropertyStr(ctx, m_val, "b") };
        const cv = unsafe { JS_GetPropertyStr(ctx, m_val, "c") };
        const dv = unsafe { JS_GetPropertyStr(ctx, m_val, "d") };
        const ev = unsafe { JS_GetPropertyStr(ctx, m_val, "e") };
        const fv = unsafe { JS_GetPropertyStr(ctx, m_val, "f") };
        const a = toNumDefault(ctx, av, 1.0); const b = toNumDefault(ctx, bv, 0.0);
        const c = toNumDefault(ctx, cv, 0.0); const d = toNumDefault(ctx, dv, 1.0);
        const e = toNumDefault(ctx, ev, 0.0); const f = toNumDefault(ctx, fv, 0.0);
        JS_FreeValue(ctx, av); JS_FreeValue(ctx, bv); JS_FreeValue(ctx, cv);
        JS_FreeValue(ctx, dv); JS_FreeValue(ctx, ev); JS_FreeValue(ctx, fv);
        return makePointInstance(ctx, g_dompoint_class_id, a * p.x + c * p.y + e, b * p.x + d * p.y + f, 0.0, 1.0);
    }
    let m: [16]f64 = [0; 16];
    const keys: [16][]const u8 = [
        "m11", "m12", "m13", "m14",
        "m21", "m22", "m23", "m24",
        "m31", "m32", "m33", "m34",
        "m41", "m42", "m43", "m44",
    ];
    let i: usize = 0;
    while (i < 16) : (i += 1) {
        const kv = unsafe { JS_GetPropertyStr(ctx, m_val, @ptrCast(keys[i].ptr)) };
        m[i] = toNumDefault(ctx, kv, if (i == 0 || i == 5 || i == 10 || i == 15) 1.0 else 0.0);
        JS_FreeValue(ctx, kv);
    }
    return makePointInstance(
        ctx,
        g_dompoint_class_id,
        m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12] * p.w,
        m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13] * p.w,
        m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14] * p.w,
        m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15] * p.w,
    );
}

// DOMRectReadOnly & DOMRect
@c fn qjs_domrectro_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Failed to construct 'DOMRectReadOnly': Please use the 'new' operator.");
    const x = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const y = if (argc >= 2) toNumDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const w = if (argc >= 3) toNumDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const h = if (argc >= 4) toNumDefault(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    return makeRectInstance(ctx, g_domrectro_class_id, x, y, w, h);
}

@c fn qjs_domrect_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) return webidlThrowTypeError(ctx, "Failed to construct 'DOMRect': Please use the 'new' operator.");
    const x = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    const y = if (argc >= 2) toNumDefault(ctx, unsafe { argv[1] }, 0.0) else 0.0;
    const w = if (argc >= 3) toNumDefault(ctx, unsafe { argv[2] }, 0.0) else 0.0;
    const h = if (argc >= 4) toNumDefault(ctx, unsafe { argv[3] }, 0.0) else 0.0;
    return makeRectInstance(ctx, g_domrect_class_id, x, y, w, h);
}

fn fromRectImpl(ctx: *JSContext, cid: u32, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1 || unsafe { argv[0] }.tag != JS_TAG_OBJECT) {
        return makeRectInstance(ctx, cid, 0.0, 0.0, 0.0, 0.0);
    }
    const o = unsafe { argv[0] };
    const xv = unsafe { JS_GetPropertyStr(ctx, o, "x") };
    const yv = unsafe { JS_GetPropertyStr(ctx, o, "y") };
    const wv = unsafe { JS_GetPropertyStr(ctx, o, "width") };
    const hv = unsafe { JS_GetPropertyStr(ctx, o, "height") };
    defer JS_FreeValue(ctx, xv);
    defer JS_FreeValue(ctx, yv);
    defer JS_FreeValue(ctx, wv);
    defer JS_FreeValue(ctx, hv);
    return makeRectInstance(ctx, cid, toNumDefault(ctx, xv, 0.0), toNumDefault(ctx, yv, 0.0), toNumDefault(ctx, wv, 0.0), toNumDefault(ctx, hv, 0.0));
}

@c fn qjs_domrectro_from_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return fromRectImpl(ctx, g_domrectro_class_id, argc, argv);
}

@c fn qjs_domrect_from_rect(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    return fromRectImpl(ctx, g_domrect_class_id, argc, argv);
}

@c fn qjs_rect_get_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const r = getRectPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(r.x);
}
@c fn qjs_rect_get_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const r = getRectPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(r.y);
}
@c fn qjs_rect_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const r = getRectPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(r.width);
}
@c fn qjs_rect_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const r = getRectPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(r.height);
}
@c fn qjs_rect_set_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let r = getRectPtr(ctx, this_val, true) orelse return jsException();
    r.x = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    return jsUndefined();
}
@c fn qjs_rect_set_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let r = getRectPtr(ctx, this_val, true) orelse return jsException();
    r.y = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    return jsUndefined();
}
@c fn qjs_rect_set_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let r = getRectPtr(ctx, this_val, true) orelse return jsException();
    r.width = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    return jsUndefined();
}
@c fn qjs_rect_set_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let r = getRectPtr(ctx, this_val, true) orelse return jsException();
    r.height = if (argc >= 1) toNumDefault(ctx, unsafe { argv[0] }, 0.0) else 0.0;
    return jsUndefined();
}
@c fn qjs_rect_get_top(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const r = getRectPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(@min(r.y, r.y + r.height));
}
@c fn qjs_rect_get_right(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const r = getRectPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(@max(r.x, r.x + r.width));
}
@c fn qjs_rect_get_bottom(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const r = getRectPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(@max(r.y, r.y + r.height));
}
@c fn qjs_rect_get_left(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const r = getRectPtr(ctx, this_val, false) orelse return jsException();
    return jsFloat(@min(r.x, r.x + r.width));
}
@c fn qjs_rect_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const r = getRectPtr(ctx, this_val, false) orelse return jsException();
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(r.x));
        * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(r.y));
        * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(r.width));
        * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(r.height));
        * = JS_SetPropertyStr(ctx, obj, "top", jsFloat(@min(r.y, r.y + r.height)));
        * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(@max(r.x, r.x + r.width)));
        * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(@max(r.y, r.y + r.height)));
        * = JS_SetPropertyStr(ctx, obj, "left", jsFloat(@min(r.x, r.x + r.width)));
    }
    return obj;
}

// DOMRectList
@c fn qjs_domrectlist_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_domrectlist_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = JS_GetOpaque(this_val, g_domrectlist_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const data = unsafe { @as(*DomRectListData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, @intCast(data.items.len)));
}

@c fn qjs_domrectlist_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = JS_GetOpaque(this_val, g_domrectlist_class_id);
    if (ptr == null) return webidlThrowTypeError(ctx, "Illegal invocation");
    const data = unsafe { @as(*DomRectListData, @ptrCast(ptr.?)) };
    let idx: i64 = 0;
    if (argc >= 1) * = JS_ToInt64(ctx, &idx, unsafe { argv[0] });
    if (idx < 0 || @as(usize, @intCast(idx)) >= data.items.len) return jsNull();
    return JS_DupValue(ctx, data.items[@as(usize, @intCast(idx))]);
}

@c fn qjs_create_domrect_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    let items: []JSValue = [];
    if (argc >= 1 && JS_IsArray(unsafe { argv[0] })) {
        const arr = unsafe { argv[0] };
        const lv = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
        let n: i64 = 0;
        * = JS_ToInt64(ctx, &n, lv);
        JS_FreeValue(ctx, lv);
        if (n > 0) {
            const un = @as(usize, @intCast(n));
            // Opaque backing slice freed by qjs_rectlist_finalizer.
            items = unsafe { alloc.alloc(JSValue, un) } catch return jsException();
            let i: usize = 0;
            while (i < un) : (i += 1) {
                items[i] = JS_GetPropertyUint32(ctx, arr, @as(u32, @intCast(i)));
            }
        }
    }
    // Opaque object freed by qjs_rectlist_finalizer.
    let data = unsafe { alloc.create(DomRectListData) } catch {
        for (it of items) JS_FreeValue(ctx, it);
        unsafe { if (items.len > 0) alloc.free(items); }
        return jsException();
    };
    data.* = DomRectListData { items: items };
    const obj = JS_NewObjectClass(ctx, g_domrectlist_class_id);
    if (jsIsException(obj)) {
        for (it of items) JS_FreeValue(ctx, it);
        unsafe {
            if (items.len > 0) alloc.free(items);
            alloc.destroy(data);
        }
        return obj;
    }
    * = JS_SetOpaque(obj, data);
    let idx: usize = 0;
    while (idx < items.len) : (idx += 1) {
        let num_buf: [16]u8 = undefined;
        const k = std.fmt.bufPrint(num_buf[0..], "{d}\x00", .{ idx }) catch continue;
        unsafe { * = JS_DefinePropertyValueStr(ctx, obj, @ptrCast(k.ptr), JS_DupValue(ctx, items[idx]), JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE); }
    }
    return obj;
}

pub fn registerGeometryClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_dompointro_class_id == 0) * = JS_NewClassID(rt, &g_dompointro_class_id);
    if (g_dompoint_class_id == 0) * = JS_NewClassID(rt, &g_dompoint_class_id);
    if (g_domrectro_class_id == 0) * = JS_NewClassID(rt, &g_domrectro_class_id);
    if (g_domrect_class_id == 0) * = JS_NewClassID(rt, &g_domrect_class_id);
    if (g_domrectlist_class_id == 0) * = JS_NewClassID(rt, &g_domrectlist_class_id);

    let dpro_def = JSClassDef { class_name: "DOMPointReadOnly", finalizer: qjs_point_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_dompointro_class_id, &dpro_def);
    webidlRegisterDescriptor(g_dompointro_class_id, 0, "DOMPointReadOnly");

    let dp_def = JSClassDef { class_name: "DOMPoint", finalizer: qjs_point_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_dompoint_class_id, &dp_def);
    webidlRegisterDescriptor(g_dompoint_class_id, g_dompointro_class_id, "DOMPoint");

    let drro_def = JSClassDef { class_name: "DOMRectReadOnly", finalizer: qjs_rect_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_domrectro_class_id, &drro_def);
    webidlRegisterDescriptor(g_domrectro_class_id, 0, "DOMRectReadOnly");

    let dr_def = JSClassDef { class_name: "DOMRect", finalizer: qjs_rect_finalizer, gc_mark: null, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_domrect_class_id, &dr_def);
    webidlRegisterDescriptor(g_domrect_class_id, g_domrectro_class_id, "DOMRect");

    let drl_def = JSClassDef { class_name: "DOMRectList", finalizer: qjs_rectlist_finalizer, gc_mark: qjs_rectlist_gc_mark, call_fn: null, exotic: null };
    * = JS_NewClass(rt, g_domrectlist_class_id, &drl_def);
    webidlRegisterDescriptor(g_domrectlist_class_id, 0, "DOMRectList");

    // DOMPointReadOnly
    const dpro_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, dpro_proto, "x", qjs_point_get_x, null);
    webidlDefineGetterSetter(ctx, dpro_proto, "y", qjs_point_get_y, null);
    webidlDefineGetterSetter(ctx, dpro_proto, "z", qjs_point_get_z, null);
    webidlDefineGetterSetter(ctx, dpro_proto, "w", qjs_point_get_w, null);
    webidlDefineMethod(ctx, dpro_proto, "matrixTransform", qjs_point_matrix_transform, 0);
    webidlDefineMethod(ctx, dpro_proto, "toJSON", qjs_point_to_json, 0);
    webidlDefineToStringTag(ctx, dpro_proto, "DOMPointReadOnly");
    JS_SetClassProto(ctx, g_dompointro_class_id, JS_DupValue(ctx, dpro_proto));
    const dpro_ctor = unsafe { JS_NewCFunction2(ctx, qjs_dompointro_ctor, "DOMPointReadOnly", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dpro_ctor, dpro_proto);
    webidlDefineMethod(ctx, dpro_ctor, "fromPoint", qjs_dompointro_from_point, 0);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMPointReadOnly", dpro_ctor, JS_PROP_C_W_E); }

    // DOMPoint
    const dp_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, dp_proto, dpro_proto);
    webidlDefineGetterSetter(ctx, dp_proto, "x", qjs_point_get_x, qjs_point_set_x);
    webidlDefineGetterSetter(ctx, dp_proto, "y", qjs_point_get_y, qjs_point_set_y);
    webidlDefineGetterSetter(ctx, dp_proto, "z", qjs_point_get_z, qjs_point_set_z);
    webidlDefineGetterSetter(ctx, dp_proto, "w", qjs_point_get_w, qjs_point_set_w);
    webidlDefineToStringTag(ctx, dp_proto, "DOMPoint");
    JS_SetClassProto(ctx, g_dompoint_class_id, JS_DupValue(ctx, dp_proto));
    const dp_ctor = unsafe { JS_NewCFunction2(ctx, qjs_dompoint_ctor, "DOMPoint", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dp_ctor, dp_proto);
    webidlDefineMethod(ctx, dp_ctor, "fromPoint", qjs_dompoint_from_point, 0);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMPoint", dp_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, dp_proto);
    JS_FreeValue(ctx, dpro_proto);

    // DOMRectReadOnly
    const drro_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, drro_proto, "x", qjs_rect_get_x, null);
    webidlDefineGetterSetter(ctx, drro_proto, "y", qjs_rect_get_y, null);
    webidlDefineGetterSetter(ctx, drro_proto, "width", qjs_rect_get_width, null);
    webidlDefineGetterSetter(ctx, drro_proto, "height", qjs_rect_get_height, null);
    webidlDefineGetterSetter(ctx, drro_proto, "top", qjs_rect_get_top, null);
    webidlDefineGetterSetter(ctx, drro_proto, "right", qjs_rect_get_right, null);
    webidlDefineGetterSetter(ctx, drro_proto, "bottom", qjs_rect_get_bottom, null);
    webidlDefineGetterSetter(ctx, drro_proto, "left", qjs_rect_get_left, null);
    webidlDefineMethod(ctx, drro_proto, "toJSON", qjs_rect_to_json, 0);
    webidlDefineToStringTag(ctx, drro_proto, "DOMRectReadOnly");
    JS_SetClassProto(ctx, g_domrectro_class_id, JS_DupValue(ctx, drro_proto));
    const drro_ctor = unsafe { JS_NewCFunction2(ctx, qjs_domrectro_ctor, "DOMRectReadOnly", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, drro_ctor, drro_proto);
    webidlDefineMethod(ctx, drro_ctor, "fromRect", qjs_domrectro_from_rect, 0);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMRectReadOnly", drro_ctor, JS_PROP_C_W_E); }

    // DOMRect
    const dr_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, dr_proto, drro_proto);
    webidlDefineGetterSetter(ctx, dr_proto, "x", qjs_rect_get_x, qjs_rect_set_x);
    webidlDefineGetterSetter(ctx, dr_proto, "y", qjs_rect_get_y, qjs_rect_set_y);
    webidlDefineGetterSetter(ctx, dr_proto, "width", qjs_rect_get_width, qjs_rect_set_width);
    webidlDefineGetterSetter(ctx, dr_proto, "height", qjs_rect_get_height, qjs_rect_set_height);
    webidlDefineToStringTag(ctx, dr_proto, "DOMRect");
    JS_SetClassProto(ctx, g_domrect_class_id, JS_DupValue(ctx, dr_proto));
    const dr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_domrect_ctor, "DOMRect", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, dr_ctor, dr_proto);
    webidlDefineMethod(ctx, dr_ctor, "fromRect", qjs_domrect_from_rect, 0);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMRect", dr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, dr_proto);
    JS_FreeValue(ctx, drro_proto);

    // DOMRectList
    const drl_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, drl_proto, "length", qjs_domrectlist_get_length, null);
    webidlDefineMethod(ctx, drl_proto, "item", qjs_domrectlist_item, 1);
    webidlDefineToStringTag(ctx, drl_proto, "DOMRectList");
    const g = JS_GetGlobalObject(ctx);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    const arr_proto = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "prototype") };
    if (!jsIsUndefined(arr_proto)) {
        const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
        const sym_iter = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
        const sym_atom = JS_ValueToAtom(ctx, sym_iter);
        const arr_iter = unsafe { JS_GetProperty(ctx, arr_proto, sym_atom) };
        * = unsafe { JS_DefinePropertyValue(ctx, drl_proto, sym_atom, arr_iter, JS_PROP_C_W_E) };
        JS_FreeAtom(ctx, sym_atom);
        JS_FreeValue(ctx, sym_iter);
        JS_FreeValue(ctx, sym_ctor);
    }
    JS_FreeValue(ctx, arr_proto);
    JS_FreeValue(ctx, arr_ctor);
    JS_FreeValue(ctx, g);
    JS_SetClassProto(ctx, g_domrectlist_class_id, JS_DupValue(ctx, drl_proto));
    const drl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_domrectlist_ctor, "DOMRectList", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, drl_ctor, drl_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMRectList", drl_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, drl_proto);

    webidlDefineMethod(ctx, global_obj, "__capsurf_createDOMRectList", qjs_create_domrect_list, 1);
}
