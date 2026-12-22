// src/js/impl/ui_events_impl.cp
// Native CP implementation for UIEvent and all UI/Mouse/Keyboard/Touch event subclasses

import {
    JSRuntime,
    JSContext,
    JSGCObjectHeader,
    JSClassDef,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_constructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_MarkValue,
    JS_Call,
    JS_GetException,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    JS_ToInt32,
    JS_ToFloat64,
    JS_NewAtom,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_GetProperty,
    JS_DefinePropertyValue,
    JS_Eval,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    jsNull,
    jsUndefined,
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
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlToDouble,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlDefineConstant,
} from "../webidl_runtime.cp";

pub let g_uievent_class_id: u32 = 0;
pub let g_mouseevent_class_id: u32 = 0;
pub let g_keyboardevent_class_id: u32 = 0;
pub let g_focusevent_class_id: u32 = 0;
pub let g_inputevent_class_id: u32 = 0;
pub let g_compositionevent_class_id: u32 = 0;
pub let g_textevent_class_id: u32 = 0;
pub let g_wheelevent_class_id: u32 = 0;
pub let g_pointerevent_class_id: u32 = 0;
pub let g_dragevent_class_id: u32 = 0;
pub let g_touch_class_id: u32 = 0;
pub let g_touchlist_class_id: u32 = 0;
pub let g_touchevent_class_id: u32 = 0;

// ---------------------------------------------------------------------------
// Shared Helpers
// ---------------------------------------------------------------------------

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return unsafe { JS_NewStringLen(ctx, "", 0) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn freeSlice(alloc: std.mem.Allocator, s: []u8) {
    // QJS opaque GC-finalizer owned slice
    if (s.len > 0) unsafe { alloc.free(s); }
}

fn freeOptSlice(alloc: std.mem.Allocator, opt: ([]u8)?) {
    // QJS opaque GC-finalizer owned optional slice
    if (s := opt) {
        if (s.len > 0) unsafe { alloc.free(s); }
    }
}

fn dupeJsValueToString(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator, ok: *bool): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        ok.* = false;
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return "";
    // QJS opaque GC-finalizer owned string copy
    const copy = unsafe { alloc.alloc(u8, len) } catch {
        ok.* = false;
        return "";
    };
    @memcpy(copy, unsafe { ptr.?[0..len] });
    return copy;
}

fn readPropStringOrEmpty(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, alloc: std.mem.Allocator, ok: *bool): []u8 {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return "";
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return "";
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val)) return "";
    return dupeJsValueToString(ctx, val, alloc, ok);
}

fn readPropTypeofStringOrEmpty(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, alloc: std.mem.Allocator, ok: *bool): []u8 {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return "";
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return "";
    }
    defer JS_FreeValue(ctx, val);
    if (val.tag != JS_TAG_STRING) return "";
    return dupeJsValueToString(ctx, val, alloc, ok);
}

fn readPropNullableString(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, alloc: std.mem.Allocator, ok: *bool): ([]u8)? {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return null;
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return null;
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val)) return null;
    return dupeJsValueToString(ctx, val, alloc, ok);
}

fn readPropOrNull(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, ok: *bool): JSValue {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return jsNull();
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return jsNull();
    }
    if (jsIsUndefined(val) || jsIsNull(val)) {
        JS_FreeValue(ctx, val);
        return jsNull();
    }
    return val;
}

fn readPropBool(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, ok: *bool): bool {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return false;
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return false;
    }
    defer JS_FreeValue(ctx, val);
    return jsToBool(ctx, val);
}

fn readPropNumberOr(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, default_val: f64, has_out: *bool, ok: *bool): f64 {
    has_out.* = false;
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return default_val;
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return default_val;
    }
    defer JS_FreeValue(ctx, val);
    if (val.tag != 0 && val.tag != 8) return default_val;
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) {
        ok.* = false;
        return default_val;
    }
    has_out.* = true;
    return d;
}

fn jsValToNumberOr(ctx: *JSContext, val: JSValue, default_val: f64): f64 {
    if (val.tag != 0 && val.tag != 8) return default_val;
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) return default_val;
    return d;
}

fn createSubclassInstance(ctx: *JSContext, class_id: u32, new_target: JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) return jsException();
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    return obj;
}

fn callBaseEventCtor(ctx: *JSContext, this_obj: JSValue, argc: i32, argv: [*]const JSValue!): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const event_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, event_ctor);
    if (jsIsUndefined(event_ctor) || jsIsException(event_ctor)) return true;
    const res = JS_Call(ctx, event_ctor, this_obj, argc, argv);
    if (jsIsException(res)) return false;
    JS_FreeValue(ctx, res);
    return true;
}

fn callThisInitEvent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): bool {
    const init_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "initEvent") };
    defer JS_FreeValue(ctx, init_fn);
    if (!JS_IsFunction(ctx, init_fn)) return true;
    const n = if (argc > 3) 3 else argc;
    const res = JS_Call(ctx, init_fn, this_val, n, argv);
    if (jsIsException(res)) return false;
    JS_FreeValue(ctx, res);
    return true;
}

fn jsArrayFrom(ctx: *JSContext, iterable: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
    defer JS_FreeValue(ctx, arr_ctor);
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    defer JS_FreeValue(ctx, from_fn);
    if (!JS_IsFunction(ctx, from_fn)) return JS_NewArray(ctx);
    let args: [1]JSValue = [iterable];
    return JS_Call(ctx, from_fn, arr_ctor, 1, &args);
}

fn jsSliceArray(ctx: *JSContext, arr: JSValue): JSValue {
    if (jsIsUndefined(arr) || jsIsNull(arr)) return JS_NewArray(ctx);
    const slice_fn = unsafe { JS_GetPropertyStr(ctx, arr, "slice") };
    defer JS_FreeValue(ctx, slice_fn);
    if (!JS_IsFunction(ctx, slice_fn)) return JS_NewArray(ctx);
    let empty_args: [0]JSValue = [];
    return JS_Call(ctx, slice_fn, arr, 0, &empty_args);
}

fn getArrayLength(ctx: *JSContext, arr: JSValue): u32 {
    const len_val = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, len_val);
    let len_i: i32 = 0;
    if (JS_ToInt32(ctx, &len_i, len_val) < 0 || len_i < 0) return 0;
    return @as(u32, @intCast(len_i));
}

fn hasSymbolIterator(ctx: *JSContext, val: JSValue): bool {
    if (jsIsNull(val) || jsIsUndefined(val)) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, iter_sym);
    const atom = JS_ValueToAtom(ctx, iter_sym);
    defer JS_FreeAtom(ctx, atom);
    const iter_fn = JS_GetProperty(ctx, val, atom);
    defer JS_FreeValue(ctx, iter_fn);
    return JS_IsFunction(ctx, iter_fn);
}

fn isInstanceOfGlobal(ctx: *JSContext, val: JSValue, ctor_name: [*c]const u8): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return true;
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    // Walk prototype chain or call Function/instanceof via JS
    const helper = unsafe { JS_Eval(ctx, "(function(v, C){ return v instanceof C; })", 36, "<ui_inst>", 0) };
    defer JS_FreeValue(ctx, helper);
    if (!JS_IsFunction(ctx, helper)) return true;
    let args: [2]JSValue = [val, ctor];
    const res = JS_Call(ctx, helper, jsUndefined(), 2, &args);
    defer JS_FreeValue(ctx, res);
    return jsToBool(ctx, res);
}

fn registerUiEventClass(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    base_proto: JSValue,
    parent_id: u32,
    class_id: *u32,
    name_c: [*c]const u8,
    name_s: []const u8,
    finalizer: (@c fn(rt: *JSRuntime, val: JSValue))?,
    gc_mark: (@c fn(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?))?,
    ctor_fn: (@c fn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    ctor_len: i32,
): JSValue {
    if (class_id.* == 0) {
        * = JS_NewClassID(rt, class_id);
    }
    let class_def = JSClassDef {
        class_name: name_c,
        finalizer: finalizer,
        gc_mark: gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, class_id.*, &class_def);
    webidlRegisterDescriptor(class_id.*, parent_id, name_s);

    const proto = JS_NewObject(ctx);
    if (!jsIsUndefined(base_proto) && !jsIsException(base_proto)) {
        * = JS_SetPrototype(ctx, proto, base_proto);
    }
    webidlDefineToStringTag(ctx, proto, name_s);
    JS_SetClassProto(ctx, class_id.*, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, ctor_fn, name_c, ctor_len, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    if (!jsIsUndefined(base_proto) && !jsIsException(base_proto)) {
        const base_ctor = unsafe { JS_GetPropertyStr(ctx, base_proto, "constructor") };
        if (!jsIsUndefined(base_ctor) && !jsIsNull(base_ctor) && !jsIsException(base_ctor)) {
            * = JS_SetPrototype(ctx, ctor, base_ctor);
        }
        JS_FreeValue(ctx, base_ctor);
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name_c, ctor, JS_PROP_C_W_E); }
    return proto;
}

// ---------------------------------------------------------------------------
// 1. UIEvent
// ---------------------------------------------------------------------------

struct UIEventData {
    view: JSValue,
    pseudo_target: JSValue,
    detail: f64,
    which: f64,
}

fn initUIEventData(ctx: *JSContext, ui: *UIEventData, opts: JSValue, ok: *bool): bool {
    ui.view = jsNull();
    ui.pseudo_target = jsNull();
    ui.detail = 0.0;
    ui.which = 0.0;

    if (opts.tag == JS_TAG_OBJECT) {
        const view_val = unsafe { JS_GetPropertyStr(ctx, opts, "view") };
        if (jsIsException(view_val)) {
            ok.* = false;
            return false;
        }
        if (!jsIsUndefined(view_val) && !jsIsNull(view_val)) {
            if (view_val.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, view_val);
                * = webidlThrowTypeError(ctx, "UIEvent: view must be a Window or null");
                ok.* = false;
                return false;
            }
            ui.view = view_val;
        } else {
            JS_FreeValue(ctx, view_val);
        }

        let has_detail = false;
        ui.detail = readPropNumberOr(ctx, opts, "detail", 0.0, &has_detail, ok);
        let has_which = false;
        ui.which = readPropNumberOr(ctx, opts, "which", 0.0, &has_which, ok);
    }
    return ok.*;
}

@c fn qjs_uievent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_uievent_class_id)) {
        const data = unsafe { @as(*UIEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.view);
        JS_FreeValueRT(rt, data.pseudo_target);
        unsafe { std.heap.c_allocator.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_uievent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_uievent_class_id)) {
        const data = unsafe { @as(*UIEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.view, mark_func);
        JS_MarkValue(rt, data.pseudo_target, mark_func);
    }
}

@c fn qjs_uievent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'UIEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_uievent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(UIEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initUIEventData(ctx, data, opts, &ok)) {
        JS_FreeValue(ctx, data.view);
        JS_FreeValue(ctx, data.pseudo_target);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_uievent_get_view(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_uievent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*UIEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.view);
}

@c fn qjs_uievent_get_detail(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_uievent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*UIEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.detail);
}

@c fn qjs_uievent_get_which(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_uievent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*UIEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.which);
}

@c fn qjs_uievent_get_pseudotarget(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_uievent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*UIEventData, @ptrCast(ptr.?)) };
    if (!jsIsNull(d.pseudo_target) && !jsIsUndefined(d.pseudo_target)) {
        return JS_DupValue(ctx, d.pseudo_target);
    }
    const prop = unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurfPseudoTarget") };
    if (jsIsException(prop)) return jsNull();
    if (jsIsUndefined(prop) || jsIsNull(prop)) {
        JS_FreeValue(ctx, prop);
        return jsNull();
    }
    return prop;
}

fn isEventDispatching(ctx: *JSContext, this_val: JSValue): bool {
    const ep = unsafe { JS_GetPropertyStr(ctx, this_val, "eventPhase") };
    if (jsIsException(ep)) return false;
    defer JS_FreeValue(ctx, ep);
    let phase: i32 = 0;
    * = JS_ToInt32(ctx, &phase, ep);
    return phase != 0;
}

@c fn qjs_uievent_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_uievent_class_id);
    if (ptr == null) return jsException();
    if (isEventDispatching(ctx, this_val)) return jsUndefined();
    if (!callThisInitEvent(ctx, this_val, argc, argv)) return jsException();

    const d = unsafe { @as(*UIEventData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, d.view);
    if (argc >= 4) {
        const v3 = unsafe { argv[3] };
        d.view = if (jsIsUndefined(v3) || jsIsNull(v3)) jsNull() else JS_DupValue(ctx, v3);
    } else {
        d.view = jsNull();
    }
    if (argc >= 5) {
        d.detail = jsValToNumberOr(ctx, unsafe { argv[4] }, 0.0);
    } else {
        d.detail = 0.0;
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 2. MouseEvent
// ---------------------------------------------------------------------------

struct MouseEventData {
    ui: UIEventData,
    screen_x: f64,
    screen_y: f64,
    client_x: f64,
    client_y: f64,
    page_x: f64,
    page_y: f64,
    offset_x: f64,
    offset_y: f64,
    has_explicit_offset_x: bool,
    has_explicit_offset_y: bool,
    movement_x: f64,
    movement_y: f64,
    button: f64,
    buttons: f64,
    ctrl_key: bool,
    shift_key: bool,
    alt_key: bool,
    meta_key: bool,
    modifier_alt_graph: bool,
    modifier_caps_lock: bool,
    related_target: JSValue,
}

fn initMouseEventData(ctx: *JSContext, m: *MouseEventData, opts: JSValue, ok: *bool): bool {
    if (!initUIEventData(ctx, &m.ui, opts, ok)) {
        m.related_target = jsNull();
        return false;
    }

    let has_val = false;
    const client_x = readPropNumberOr(ctx, opts, "clientX", 0.0, &has_val, ok);
    const client_y = readPropNumberOr(ctx, opts, "clientY", 0.0, &has_val, ok);
    m.screen_x = readPropNumberOr(ctx, opts, "screenX", 0.0, &has_val, ok);
    m.screen_y = readPropNumberOr(ctx, opts, "screenY", 0.0, &has_val, ok);
    m.client_x = client_x;
    m.client_y = client_y;
    m.page_x = readPropNumberOr(ctx, opts, "pageX", client_x, &has_val, ok);
    m.page_y = readPropNumberOr(ctx, opts, "pageY", client_y, &has_val, ok);
    m.offset_x = readPropNumberOr(ctx, opts, "offsetX", client_x, &m.has_explicit_offset_x, ok);
    m.offset_y = readPropNumberOr(ctx, opts, "offsetY", client_y, &m.has_explicit_offset_y, ok);
    m.movement_x = readPropNumberOr(ctx, opts, "movementX", 0.0, &has_val, ok);
    m.movement_y = readPropNumberOr(ctx, opts, "movementY", 0.0, &has_val, ok);

    let has_button = false;
    m.button = readPropNumberOr(ctx, opts, "button", 0.0, &has_button, ok);
    let has_buttons = false;
    const default_buttons: f64 = if (has_button && m.button == 0.0) 1.0 else 0.0;
    m.buttons = readPropNumberOr(ctx, opts, "buttons", default_buttons, &has_buttons, ok);

    m.ctrl_key = readPropBool(ctx, opts, "ctrlKey", ok);
    m.shift_key = readPropBool(ctx, opts, "shiftKey", ok);
    m.alt_key = readPropBool(ctx, opts, "altKey", ok);
    m.meta_key = readPropBool(ctx, opts, "metaKey", ok);
    m.modifier_alt_graph = readPropBool(ctx, opts, "modifierAltGraph", ok);
    m.modifier_caps_lock = readPropBool(ctx, opts, "modifierCapsLock", ok);
    m.related_target = readPropOrNull(ctx, opts, "relatedTarget", ok);

    if (opts.tag == JS_TAG_OBJECT) {
        const w_val = unsafe { JS_GetPropertyStr(ctx, opts, "which") };
        if (jsIsException(w_val)) {
            ok.* = false;
        } else {
            if (jsIsUndefined(w_val)) {
                m.ui.which = m.button + 1.0;
            }
            JS_FreeValue(ctx, w_val);
        }
    } else {
        m.ui.which = m.button + 1.0;
    }

    return ok.*;
}

@c fn qjs_mouseevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_mouseevent_class_id)) {
        const data = unsafe { @as(*MouseEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.ui.view);
        JS_FreeValueRT(rt, data.ui.pseudo_target);
        JS_FreeValueRT(rt, data.related_target);
        unsafe { std.heap.c_allocator.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_mouseevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_mouseevent_class_id)) {
        const data = unsafe { @as(*MouseEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.ui.view, mark_func);
        JS_MarkValue(rt, data.ui.pseudo_target, mark_func);
        JS_MarkValue(rt, data.related_target, mark_func);
    }
}

@c fn qjs_mouseevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'MouseEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_mouseevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(MouseEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initMouseEventData(ctx, data, opts, &ok)) {
        JS_FreeValue(ctx, data.ui.view);
        JS_FreeValue(ctx, data.related_target);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

fn mouseMaybeFloor(this_val: JSValue, val: f64): JSValue {
    const is_ptr = JS_GetOpaque(this_val, g_pointerevent_class_id) != null;
    return jsFloat(if (is_ptr) val else @floor(val));
}

@c fn qjs_mouseevent_get_screenx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return mouseMaybeFloor(this_val, d.screen_x);
}

@c fn qjs_mouseevent_get_screeny(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return mouseMaybeFloor(this_val, d.screen_y);
}

@c fn qjs_mouseevent_get_clientx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return mouseMaybeFloor(this_val, d.client_x);
}

@c fn qjs_mouseevent_get_clienty(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return mouseMaybeFloor(this_val, d.client_y);
}

@c fn qjs_mouseevent_get_pagex(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return mouseMaybeFloor(this_val, d.page_x);
}

@c fn qjs_mouseevent_get_pagey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return mouseMaybeFloor(this_val, d.page_y);
}

fn isInlineDisplayElement(ctx: *JSContext, global: JSValue, gcs: JSValue, el: JSValue): bool {
    if (!JS_IsFunction(ctx, gcs)) return false;
    let args: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return false;
    const disp_val = unsafe { JS_GetPropertyStr(ctx, cs, "display") };
    if (jsIsException(disp_val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, disp_val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, disp_val, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return std.mem.eql(u8, s, "inline") || std.mem.eql(u8, s, "contents");
}

fn resolveOffsetBoxTarget(ctx: *JSContext, target: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return JS_DupValue(ctx, target);

    let cur = JS_DupValue(ctx, target);
    let steps: i32 = 0;
    while (steps < 64) : (steps += 1) {
        if (!isInlineDisplayElement(ctx, global, gcs, cur)) break;

        let next = jsNull();
        const slot = unsafe { JS_GetPropertyStr(ctx, cur, "assignedSlot") };
        if (jsIsException(slot)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        } else if (slot.tag == JS_TAG_OBJECT) {
            next = slot;
        } else {
            JS_FreeValue(ctx, slot);
        }

        if (next.tag != JS_TAG_OBJECT) {
            const pn = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
            if (jsIsException(pn)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else if (pn.tag == JS_TAG_OBJECT) {
                next = pn;
            } else {
                JS_FreeValue(ctx, pn);
            }
        }

        if (next.tag != JS_TAG_OBJECT) break;

        let nt: i32 = 0;
        const nt_v = unsafe { JS_GetPropertyStr(ctx, next, "nodeType") };
        const ok_nt = JS_ToInt32(ctx, &nt, nt_v) == 0;
        JS_FreeValue(ctx, nt_v);
        if (ok_nt && nt == 11) {
            const host = unsafe { JS_GetPropertyStr(ctx, next, "host") };
            JS_FreeValue(ctx, next);
            if (jsIsException(host)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                break;
            }
            if (host.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, host);
                break;
            }
            next = host;
            const h_nt_v = unsafe { JS_GetPropertyStr(ctx, next, "nodeType") };
            let h_nt: i32 = 0;
            const ok_h = JS_ToInt32(ctx, &h_nt, h_nt_v) == 0;
            JS_FreeValue(ctx, h_nt_v);
            if (!ok_h || h_nt != 1) {
                JS_FreeValue(ctx, next);
                break;
            }
        } else if (!ok_nt || nt != 1) {
            JS_FreeValue(ctx, next);
            break;
        }

        JS_FreeValue(ctx, cur);
        cur = next;
    }
    return cur;
}

fn tryFallbackLayoutBoxEdge(ctx: *JSContext, el: JSValue, is_x: bool): (f64)? {
    const nid_v = unsafe { JS_GetPropertyStr(ctx, el, "_nid") };
    if (jsIsException(nid_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return null;
    }
    defer JS_FreeValue(ctx, nid_v);
    let nid: i32 = 0;
    if (JS_ToInt32(ctx, &nid, nid_v) < 0 || nid <= 0) return null;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gbl = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_get_layout_box") };
    if (jsIsException(gbl)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return null;
    }
    defer JS_FreeValue(ctx, gbl);
    if (!JS_IsFunction(ctx, gbl)) return null;

    let args: [1]JSValue = [jsInt(nid)];
    const box = unsafe { JS_Call(ctx, gbl, global, 1, @ptrCast(&args[0])) };
    if (jsIsException(box)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return null;
    }
    defer JS_FreeValue(ctx, box);
    if (box.tag != JS_TAG_OBJECT) return null;

    const nb_v = unsafe { JS_GetPropertyStr(ctx, box, "noBox") };
    if (jsIsException(nb_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        const is_no_box = jsToBool(ctx, nb_v);
        JS_FreeValue(ctx, nb_v);
        if (is_no_box) return null;
    }

    const bw_v = unsafe { JS_GetPropertyStr(ctx, box, "width") };
    defer JS_FreeValue(ctx, bw_v);
    const bh_v = unsafe { JS_GetPropertyStr(ctx, box, "height") };
    defer JS_FreeValue(ctx, bh_v);
    let bw: f64 = 0.0;
    let bh: f64 = 0.0;
    if (JS_ToFloat64(ctx, &bw, bw_v) < 0 || std.math.isNan(bw)) bw = 0.0;
    if (JS_ToFloat64(ctx, &bh, bh_v) < 0 || std.math.isNan(bh)) bh = 0.0;
    if (bw <= 0.0 && bh <= 0.0) return null;

    const coord_v = unsafe { JS_GetPropertyStr(ctx, box, if (is_x) "x" else "y") };
    defer JS_FreeValue(ctx, coord_v);
    let coord: f64 = 0.0;
    if (JS_ToFloat64(ctx, &coord, coord_v) < 0 || std.math.isNan(coord)) return null;

    const sc_v = unsafe { JS_GetPropertyStr(ctx, global, if (is_x) "scrollX" else "scrollY") };
    if (jsIsException(sc_v)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        defer JS_FreeValue(ctx, sc_v);
        let sc: f64 = 0.0;
        if (JS_ToFloat64(ctx, &sc, sc_v) == 0 && !std.math.isNan(sc)) {
            coord -= sc;
        }
    }
    return coord;
}

fn computeDynamicOffset(ctx: *JSContext, this_val: JSValue, client_coord: f64, is_x: bool): (f64)? {
    const target = unsafe { JS_GetPropertyStr(ctx, this_val, "target") };
    if (jsIsException(target)) return null;
    defer JS_FreeValue(ctx, target);
    if (target.tag != JS_TAG_OBJECT) return null;

    const nt_val = unsafe { JS_GetPropertyStr(ctx, target, "nodeType") };
    defer JS_FreeValue(ctx, nt_val);
    let nt: i32 = 0;
    if (JS_ToInt32(ctx, &nt, nt_val) < 0 || nt != 1) return null;

    const offset_target = resolveOffsetBoxTarget(ctx, target);
    defer JS_FreeValue(ctx, offset_target);

    const gbcr = unsafe { JS_GetPropertyStr(ctx, offset_target, "getBoundingClientRect") };
    defer JS_FreeValue(ctx, gbcr);
    if (!JS_IsFunction(ctx, gbcr)) return null;

    let empty_args: [0]JSValue = [];
    const rect = JS_Call(ctx, gbcr, offset_target, 0, &empty_args);
    if (jsIsException(rect)) return null;
    defer JS_FreeValue(ctx, rect);

    let rect_edge: f64 = 0.0;
    if (rect.tag == JS_TAG_OBJECT) {
        const left_v = unsafe { JS_GetPropertyStr(ctx, rect, "left") };
        defer JS_FreeValue(ctx, left_v);
        const top_v = unsafe { JS_GetPropertyStr(ctx, rect, "top") };
        defer JS_FreeValue(ctx, top_v);
        const w_v = unsafe { JS_GetPropertyStr(ctx, rect, "width") };
        defer JS_FreeValue(ctx, w_v);
        const h_v = unsafe { JS_GetPropertyStr(ctx, rect, "height") };
        defer JS_FreeValue(ctx, h_v);
        let rl: f64 = 0.0;
        let rt: f64 = 0.0;
        let rw: f64 = 0.0;
        let rh: f64 = 0.0;
        if (JS_ToFloat64(ctx, &rl, left_v) < 0 || std.math.isNan(rl)) rl = 0.0;
        if (JS_ToFloat64(ctx, &rt, top_v) < 0 || std.math.isNan(rt)) rt = 0.0;
        if (JS_ToFloat64(ctx, &rw, w_v) < 0 || std.math.isNan(rw)) rw = 0.0;
        if (JS_ToFloat64(ctx, &rh, h_v) < 0 || std.math.isNan(rh)) rh = 0.0;
        rect_edge = if (is_x) rl else rt;
        if (rl == 0.0 && rt == 0.0 && rw == 0.0 && rh == 0.0) {
            if (fb_edge := tryFallbackLayoutBoxEdge(ctx, offset_target, is_x)) {
                rect_edge = fb_edge;
            }
        }
    }

    const cl_val = unsafe { JS_GetPropertyStr(ctx, offset_target, if (is_x) "clientLeft" else "clientTop") };
    defer JS_FreeValue(ctx, cl_val);
    let cl: f64 = 0.0;
    if (JS_ToFloat64(ctx, &cl, cl_val) < 0 || std.math.isNan(cl)) cl = 0.0;

    return client_coord - (rect_edge + cl);
}

fn isLayerEstablishingElement(ctx: *JSContext, global: JSValue, gcs: JSValue, el: JSValue): bool {
    const st_obj = unsafe { JS_GetPropertyStr(ctx, el, "style") };
    if (jsIsException(st_obj)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        defer JS_FreeValue(ctx, st_obj);
        if (st_obj.tag == JS_TAG_OBJECT) {
            const st_tr = unsafe { JS_GetPropertyStr(ctx, st_obj, "transform") };
            if (jsIsException(st_tr)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
            } else {
                defer JS_FreeValue(ctx, st_tr);
                if (st_tr.tag == JS_TAG_STRING) {
                    let slen: usize = 0;
                    const sptr = JS_ToCStringLen2(ctx, &slen, st_tr, 0);
                    if (sptr != null) {
                        defer JS_FreeCString(ctx, sptr);
                        const ss = unsafe { sptr.?[0..slen] };
                        if (ss.len > 0 && !std.mem.eql(u8, ss, "none")) return true;
                    }
                }
            }
        }
    }

    if (!JS_IsFunction(ctx, gcs)) return false;
    let args: [1]JSValue = [el];
    const cs = unsafe { JS_Call(ctx, gcs, global, 1, @ptrCast(&args[0])) };
    if (jsIsException(cs)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return false;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return false;

    const pos_val = unsafe { JS_GetPropertyStr(ctx, cs, "position") };
    if (jsIsException(pos_val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        defer JS_FreeValue(ctx, pos_val);
        if (pos_val.tag == JS_TAG_STRING) {
            let plen: usize = 0;
            const pptr = JS_ToCStringLen2(ctx, &plen, pos_val, 0);
            if (pptr != null) {
                defer JS_FreeCString(ctx, pptr);
                const ps = unsafe { pptr.?[0..plen] };
                if (ps.len > 0 && !std.mem.eql(u8, ps, "static")) return true;
            }
        }
    }

    const tr_val = unsafe { JS_GetPropertyStr(ctx, cs, "transform") };
    if (jsIsException(tr_val)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
    } else {
        defer JS_FreeValue(ctx, tr_val);
        if (tr_val.tag == JS_TAG_STRING) {
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tr_val, 0);
            if (tptr != null) {
                defer JS_FreeCString(ctx, tptr);
                const ts = unsafe { tptr.?[0..tlen] };
                if (ts.len > 0 && !std.mem.eql(u8, ts, "none")) return true;
            }
        }
    }
    return false;
}

fn computeDynamicLayer(ctx: *JSContext, this_val: JSValue, client_coord: f64, is_x: bool): (f64)? {
    const target = unsafe { JS_GetPropertyStr(ctx, this_val, "target") };
    if (jsIsException(target)) {
        const exc = JS_GetException(ctx);
        JS_FreeValue(ctx, exc);
        return null;
    }
    defer JS_FreeValue(ctx, target);
    if (target.tag != JS_TAG_OBJECT) return null;

    const nt_val = unsafe { JS_GetPropertyStr(ctx, target, "nodeType") };
    defer JS_FreeValue(ctx, nt_val);
    let nt: i32 = 0;
    if (JS_ToInt32(ctx, &nt, nt_val) < 0 || nt != 1) return null;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return null;

    let cur = JS_DupValue(ctx, target);
    defer JS_FreeValue(ctx, cur);
    let steps: i32 = 0;
    while (cur.tag == JS_TAG_OBJECT && steps < 128) : (steps += 1) {
        if (isLayerEstablishingElement(ctx, global, gcs, cur)) {
            const gbcr = unsafe { JS_GetPropertyStr(ctx, cur, "getBoundingClientRect") };
            defer JS_FreeValue(ctx, gbcr);
            if (!JS_IsFunction(ctx, gbcr)) return null;
            let empty_args: [0]JSValue = [];
            const rect = JS_Call(ctx, gbcr, cur, 0, &empty_args);
            if (jsIsException(rect)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                return null;
            }
            defer JS_FreeValue(ctx, rect);
            if (rect.tag != JS_TAG_OBJECT) return null;
            const edge_val = unsafe { JS_GetPropertyStr(ctx, rect, if (is_x) "left" else "top") };
            defer JS_FreeValue(ctx, edge_val);
            let rect_edge: f64 = 0.0;
            if (JS_ToFloat64(ctx, &rect_edge, edge_val) < 0 || std.math.isNan(rect_edge)) return null;
            return client_coord - rect_edge;
        }
        let next = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        if (jsIsException(next)) {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
            next = jsNull();
        }
        if (next.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, next);
            const pn = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
            if (jsIsException(pn)) {
                const exc = JS_GetException(ctx);
                JS_FreeValue(ctx, exc);
                next = jsNull();
            } else if (pn.tag == JS_TAG_OBJECT) {
                let pnt: i32 = 0;
                const pnt_v = unsafe { JS_GetPropertyStr(ctx, pn, "nodeType") };
                const ok_pnt = JS_ToInt32(ctx, &pnt, pnt_v) == 0;
                JS_FreeValue(ctx, pnt_v);
                if (ok_pnt && pnt == 11) {
                    const host = unsafe { JS_GetPropertyStr(ctx, pn, "host") };
                    JS_FreeValue(ctx, pn);
                    if (jsIsException(host)) {
                        const exc = JS_GetException(ctx);
                        JS_FreeValue(ctx, exc);
                        next = jsNull();
                    } else {
                        next = host;
                    }
                } else {
                    JS_FreeValue(ctx, pn);
                    next = jsNull();
                }
            } else {
                JS_FreeValue(ctx, pn);
                next = jsNull();
            }
        }
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    return null;
}

@c fn qjs_mouseevent_get_layerx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    if (lv := computeDynamicLayer(ctx, this_val, d.client_x, true)) {
        return mouseMaybeFloor(this_val, lv);
    }
    return mouseMaybeFloor(this_val, d.page_x);
}

@c fn qjs_mouseevent_get_layery(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    if (lv := computeDynamicLayer(ctx, this_val, d.client_y, false)) {
        return mouseMaybeFloor(this_val, lv);
    }
    return mouseMaybeFloor(this_val, d.page_y);
}

@c fn qjs_mouseevent_get_offsetx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    if (!d.has_explicit_offset_x) {
        if (off_val := computeDynamicOffset(ctx, this_val, d.client_x, true)) {
            return jsFloat(off_val);
        }
    }
    return jsFloat(d.offset_x);
}

@c fn qjs_mouseevent_get_offsety(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    if (!d.has_explicit_offset_y) {
        if (off_val := computeDynamicOffset(ctx, this_val, d.client_y, false)) {
            return jsFloat(off_val);
        }
    }
    return jsFloat(d.offset_y);
}

@c fn qjs_mouseevent_get_movementx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.movement_x);
}

@c fn qjs_mouseevent_get_movementy(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.movement_y);
}

@c fn qjs_mouseevent_get_button(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.button);
}

@c fn qjs_mouseevent_get_buttons(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.buttons);
}

@c fn qjs_mouseevent_get_ctrlkey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return jsBool(d.ctrl_key);
}

@c fn qjs_mouseevent_get_shiftkey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return jsBool(d.shift_key);
}

@c fn qjs_mouseevent_get_altkey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return jsBool(d.alt_key);
}

@c fn qjs_mouseevent_get_metakey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return jsBool(d.meta_key);
}

@c fn qjs_mouseevent_get_relatedtarget(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const has_rt = unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_hasRetargetedRelated") };
    if (jsToBool(ctx, has_rt)) {
        JS_FreeValue(ctx, has_rt);
        return unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_retargetedRelatedTarget") };
    }
    JS_FreeValue(ctx, has_rt);
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.related_target);
}

fn checkModifierName(ctx: *JSContext, name_val: JSValue, alt: bool, ctrl: bool, shift: bool, meta: bool, alt_graph: bool, caps_lock: bool): bool {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, name_val, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (std.mem.eql(u8, s, "Alt")) return alt;
    if (std.mem.eql(u8, s, "Control")) return ctrl;
    if (std.mem.eql(u8, s, "Shift")) return shift;
    if (std.mem.eql(u8, s, "Meta")) return meta;
    if (std.mem.eql(u8, s, "AltGraph")) return alt_graph;
    if (std.mem.eql(u8, s, "CapsLock")) return caps_lock;
    if (std.mem.eql(u8, s, "Accel")) return ctrl || meta;
    return false;
}

@c fn qjs_mouseevent_get_modifier_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsBool(false);
    return jsBool(checkModifierName(ctx, unsafe { argv[0] }, d.alt_key, d.ctrl_key, d.shift_key, d.meta_key, d.modifier_alt_graph, d.modifier_caps_lock));
}

@c fn qjs_mouseevent_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_mouseevent_class_id);
    if (ptr == null) return jsException();
    if (isEventDispatching(ctx, this_val)) return jsUndefined();
    const init_ui = unsafe { JS_GetPropertyStr(ctx, this_val, "initUIEvent") };
    defer JS_FreeValue(ctx, init_ui);
    if (JS_IsFunction(ctx, init_ui)) {
        const n = if (argc > 5) 5 else argc;
        const res = JS_Call(ctx, init_ui, this_val, n, argv);
        if (jsIsException(res)) return jsException();
        JS_FreeValue(ctx, res);
    }

    const d = unsafe { @as(*MouseEventData, @ptrCast(ptr.?)) };
    d.screen_x = if (argc >= 6) jsValToNumberOr(ctx, unsafe { argv[5] }, 0.0) else 0.0;
    d.screen_y = if (argc >= 7) jsValToNumberOr(ctx, unsafe { argv[6] }, 0.0) else 0.0;
    d.client_x = if (argc >= 8) jsValToNumberOr(ctx, unsafe { argv[7] }, 0.0) else 0.0;
    d.client_y = if (argc >= 9) jsValToNumberOr(ctx, unsafe { argv[8] }, 0.0) else 0.0;
    d.page_x = d.client_x;
    d.page_y = d.client_y;
    d.ctrl_key = if (argc >= 10) jsToBool(ctx, unsafe { argv[9] }) else false;
    d.alt_key = if (argc >= 11) jsToBool(ctx, unsafe { argv[10] }) else false;
    d.shift_key = if (argc >= 12) jsToBool(ctx, unsafe { argv[11] }) else false;
    d.meta_key = if (argc >= 13) jsToBool(ctx, unsafe { argv[12] }) else false;
    d.button = if (argc >= 14) jsValToNumberOr(ctx, unsafe { argv[13] }, 0.0) else 0.0;
    JS_FreeValue(ctx, d.related_target);
    if (argc >= 15) {
        const v14 = unsafe { argv[14] };
        d.related_target = if (jsIsUndefined(v14) || jsIsNull(v14)) jsNull() else JS_DupValue(ctx, v14);
    } else {
        d.related_target = jsNull();
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 3. KeyboardEvent
// ---------------------------------------------------------------------------

struct KeyboardEventData {
    ui: UIEventData,
    key: []u8,
    code: []u8,
    location: f64,
    repeat: bool,
    is_composing: bool,
    key_code: f64,
    char_code: f64,
    which: f64,
    ctrl_key: bool,
    shift_key: bool,
    alt_key: bool,
    meta_key: bool,
    modifier_alt_graph: bool,
    modifier_caps_lock: bool,
}

fn deriveKeyLocation(code: []const u8): f64 {
    if (std.mem.endsWith(u8, code, "Left")) return 1.0;
    if (std.mem.endsWith(u8, code, "Right")) return 2.0;
    if (std.mem.startsWith(u8, code, "Numpad")) return 3.0;
    return 0.0;
}

@c fn qjs_keyboardevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_keyboardevent_class_id)) {
        const data = unsafe { @as(*KeyboardEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, data.ui.view);
        freeSlice(alloc, data.key);
        freeSlice(alloc, data.code);
        unsafe { alloc.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_keyboardevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_keyboardevent_class_id)) {
        const data = unsafe { @as(*KeyboardEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.ui.view, mark_func);
    }
}

@c fn qjs_keyboardevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'KeyboardEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_keyboardevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(KeyboardEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initUIEventData(ctx, &data.ui, opts, &ok)) {
        JS_FreeValue(ctx, data.ui.view);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    data.key = readPropTypeofStringOrEmpty(ctx, opts, "key", alloc, &ok);
    data.code = readPropTypeofStringOrEmpty(ctx, opts, "code", alloc, &ok);

    let default_kc: f64 = 0.0;
    if (data.key.len == 1) {
        const c = data.key[0];
        const uc = if (c >= 'a' && c <= 'z') c - 32 else c;
        default_kc = @as(f64, @floatFromInt(uc));
    }
    let has_val = false;
    data.key_code = readPropNumberOr(ctx, opts, "keyCode", default_kc, &has_val, &ok);
    data.char_code = readPropNumberOr(ctx, opts, "charCode", 0.0, &has_val, &ok);
    data.which = readPropNumberOr(ctx, opts, "which", data.key_code, &has_val, &ok);
    data.location = readPropNumberOr(ctx, opts, "location", deriveKeyLocation(data.code), &has_val, &ok);
    data.repeat = readPropBool(ctx, opts, "repeat", &ok);
    data.is_composing = readPropBool(ctx, opts, "isComposing", &ok);
    data.ctrl_key = readPropBool(ctx, opts, "ctrlKey", &ok);
    data.shift_key = readPropBool(ctx, opts, "shiftKey", &ok);
    data.alt_key = readPropBool(ctx, opts, "altKey", &ok);
    data.meta_key = readPropBool(ctx, opts, "metaKey", &ok);
    data.modifier_alt_graph = readPropBool(ctx, opts, "modifierAltGraph", &ok);
    data.modifier_caps_lock = readPropBool(ctx, opts, "modifierCapsLock", &ok);
    data.ui.which = data.which;

    if (!ok) {
        JS_FreeValue(ctx, data.ui.view);
        freeSlice(alloc, data.key);
        freeSlice(alloc, data.code);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_keyboardevent_get_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.key);
}

@c fn qjs_keyboardevent_get_code(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.code);
}

@c fn qjs_keyboardevent_get_location(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.location);
}

@c fn qjs_keyboardevent_get_repeat(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsBool(d.repeat);
}

@c fn qjs_keyboardevent_get_iscomposing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsBool(d.is_composing);
}

@c fn qjs_keyboardevent_get_keycode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.key_code);
}

@c fn qjs_keyboardevent_get_charcode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.char_code);
}

@c fn qjs_keyboardevent_get_which(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.which);
}

@c fn qjs_keyboardevent_get_ctrlkey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsBool(d.ctrl_key);
}

@c fn qjs_keyboardevent_get_shiftkey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsBool(d.shift_key);
}

@c fn qjs_keyboardevent_get_altkey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsBool(d.alt_key);
}

@c fn qjs_keyboardevent_get_metakey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    return jsBool(d.meta_key);
}

@c fn qjs_keyboardevent_get_modifier_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsBool(false);
    return jsBool(checkModifierName(ctx, unsafe { argv[0] }, d.alt_key, d.ctrl_key, d.shift_key, d.meta_key, d.modifier_alt_graph, d.modifier_caps_lock));
}

@c fn qjs_keyboardevent_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_keyboardevent_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'initKeyboardEvent' on 'KeyboardEvent': 1 argument required, but only 0 present.");
    if (isEventDispatching(ctx, this_val)) return jsUndefined();
    const init_ui = unsafe { JS_GetPropertyStr(ctx, this_val, "initUIEvent") };
    defer JS_FreeValue(ctx, init_ui);
    if (JS_IsFunction(ctx, init_ui)) {
        let ui_args: [5]JSValue = [
            if (argc >= 1) unsafe { argv[0] } else jsUndefined(),
            if (argc >= 2) unsafe { argv[1] } else jsUndefined(),
            if (argc >= 3) unsafe { argv[2] } else jsUndefined(),
            if (argc >= 4) unsafe { argv[3] } else jsUndefined(),
            jsInt(0),
        ];
        const res = JS_Call(ctx, init_ui, this_val, 5, &ui_args);
        if (jsIsException(res)) return jsException();
        JS_FreeValue(ctx, res);
    }

    const d = unsafe { @as(*KeyboardEventData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;
    let ok = true;
    freeSlice(alloc, d.key);
    if (argc >= 5 && !jsIsUndefined(unsafe { argv[4] })) {
        d.key = dupeJsValueToString(ctx, unsafe { argv[4] }, alloc, &ok);
    } else {
        d.key = "";
    }
    if (argc >= 6 && !jsIsUndefined(unsafe { argv[5] })) {
        let loc_i: i32 = 0;
        * = JS_ToInt32(ctx, &loc_i, unsafe { argv[5] });
        d.location = @as(f64, @floatFromInt(@as(u32, @bitCast(loc_i))));
    } else {
        d.location = 0.0;
    }
    d.ctrl_key = if (argc >= 7) jsToBool(ctx, unsafe { argv[6] }) else false;
    d.alt_key = if (argc >= 8) jsToBool(ctx, unsafe { argv[7] }) else false;
    d.shift_key = if (argc >= 9) jsToBool(ctx, unsafe { argv[8] }) else false;
    d.meta_key = if (argc >= 10) jsToBool(ctx, unsafe { argv[9] }) else false;
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 4. FocusEvent
// ---------------------------------------------------------------------------

struct FocusEventData {
    ui: UIEventData,
    related_target: JSValue,
}

@c fn qjs_focusevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_focusevent_class_id)) {
        const data = unsafe { @as(*FocusEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.ui.view);
        JS_FreeValueRT(rt, data.related_target);
        unsafe { std.heap.c_allocator.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_focusevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_focusevent_class_id)) {
        const data = unsafe { @as(*FocusEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.ui.view, mark_func);
        JS_MarkValue(rt, data.related_target, mark_func);
    }
}

@c fn qjs_focusevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'FocusEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_focusevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(FocusEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initUIEventData(ctx, &data.ui, opts, &ok)) {
        JS_FreeValue(ctx, data.ui.view);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    data.related_target = readPropOrNull(ctx, opts, "relatedTarget", &ok);
    if (!ok) {
        JS_FreeValue(ctx, data.ui.view);
        JS_FreeValue(ctx, data.related_target);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_focusevent_get_relatedtarget(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_focusevent_class_id);
    if (ptr == null) return jsException();
    const has_rt = unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_hasRetargetedRelated") };
    if (jsToBool(ctx, has_rt)) {
        JS_FreeValue(ctx, has_rt);
        return unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_retargetedRelatedTarget") };
    }
    JS_FreeValue(ctx, has_rt);
    const d = unsafe { @as(*FocusEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.related_target);
}

// ---------------------------------------------------------------------------
// 5. InputEvent
// ---------------------------------------------------------------------------

struct InputEventData {
    ui: UIEventData,
    data: ([]u8)?,
    is_composing: bool,
    input_type: []u8,
    data_transfer: JSValue,
    target_ranges: JSValue,
}

@c fn qjs_inputevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_inputevent_class_id)) {
        const data = unsafe { @as(*InputEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, data.ui.view);
        freeOptSlice(alloc, data.data);
        freeSlice(alloc, data.input_type);
        JS_FreeValueRT(rt, data.data_transfer);
        JS_FreeValueRT(rt, data.target_ranges);
        unsafe { alloc.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_inputevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_inputevent_class_id)) {
        const data = unsafe { @as(*InputEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.ui.view, mark_func);
        JS_MarkValue(rt, data.data_transfer, mark_func);
        JS_MarkValue(rt, data.target_ranges, mark_func);
    }
}

@c fn qjs_inputevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'InputEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_inputevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(InputEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initUIEventData(ctx, &data.ui, opts, &ok)) {
        JS_FreeValue(ctx, data.ui.view);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    data.data = null;
    data.is_composing = false;
    data.input_type = "";
    data.data_transfer = jsNull();
    data.target_ranges = JS_NewArray(ctx);

    if (opts.tag == JS_TAG_OBJECT) {
        const tr_val = unsafe { JS_GetPropertyStr(ctx, opts, "targetRanges") };
        if (jsIsException(tr_val)) {
            ok = false;
        } else {
            defer JS_FreeValue(ctx, tr_val);
            if (!jsIsUndefined(tr_val)) {
                if (jsIsNull(tr_val) || !hasSymbolIterator(ctx, tr_val)) {
                    * = webidlThrowTypeError(ctx, "Failed to construct 'InputEvent': Failed to read the 'targetRanges' property from 'InputEventInit': The provided value cannot be converted to a sequence.");
                    ok = false;
                } else {
                    const arr = jsArrayFrom(ctx, tr_val);
                    if (jsIsException(arr)) {
                        ok = false;
                    } else {
                        const len = getArrayLength(ctx, arr);
                        let i: u32 = 0;
                        while (i < len) : (i += 1) {
                            const elem = JS_GetPropertyUint32(ctx, arr, i);
                            const valid = elem.tag == JS_TAG_OBJECT && isInstanceOfGlobal(ctx, elem, "StaticRange");
                            JS_FreeValue(ctx, elem);
                            if (!valid) {
                                * = webidlThrowTypeError(ctx, "Failed to construct 'InputEvent': Failed to read the 'targetRanges' property from 'InputEventInit': Failed to convert value to 'StaticRange'.");
                                ok = false;
                                break;
                            }
                        }
                        if (ok) {
                            JS_FreeValue(ctx, data.target_ranges);
                            data.target_ranges = arr;
                        } else {
                            JS_FreeValue(ctx, arr);
                        }
                    }
                }
            }
        }
    }

    if (ok) {
        data.data = readPropNullableString(ctx, opts, "data", alloc, &ok);
        data.is_composing = readPropBool(ctx, opts, "isComposing", &ok);
        data.input_type = readPropTypeofStringOrEmpty(ctx, opts, "inputType", alloc, &ok);
        data.data_transfer = readPropOrNull(ctx, opts, "dataTransfer", &ok);
    }

    if (!ok) {
        JS_FreeValue(ctx, data.ui.view);
        freeOptSlice(alloc, data.data);
        freeSlice(alloc, data.input_type);
        JS_FreeValue(ctx, data.data_transfer);
        JS_FreeValue(ctx, data.target_ranges);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_inputevent_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_inputevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*InputEventData, @ptrCast(ptr.?)) };
    if (s := d.data) return newJsStr(ctx, s);
    return jsNull();
}

@c fn qjs_inputevent_get_iscomposing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_inputevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*InputEventData, @ptrCast(ptr.?)) };
    return jsBool(d.is_composing);
}

@c fn qjs_inputevent_get_inputtype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_inputevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*InputEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.input_type);
}

@c fn qjs_inputevent_get_datatransfer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_inputevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*InputEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.data_transfer);
}

fn getInputRangeRoot(ctx: *JSContext, node: JSValue): JSValue {
    if (node.tag != JS_TAG_OBJECT) return jsNull();
    let cur = JS_DupValue(ctx, node);
    let guard: u32 = 0;
    while (guard < 4096) : (guard += 1) {
        const parent = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        if (jsIsException(parent) || jsIsNull(parent) || jsIsUndefined(parent) || parent.tag != JS_TAG_OBJECT) {
            if (!jsIsException(parent)) JS_FreeValue(ctx, parent);
            break;
        }
        JS_FreeValue(ctx, cur);
        cur = parent;
    }
    return cur;
}

@c fn qjs_inputevent_get_target_ranges(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_inputevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*InputEventData, @ptrCast(ptr.?)) };

    const ep_val = unsafe { JS_GetPropertyStr(ctx, this_val, "eventPhase") };
    defer JS_FreeValue(ctx, ep_val);
    let ep: i32 = 0;
    * = JS_ToInt32(ctx, &ep, ep_val);

    const out = JS_NewArray(ctx);
    const len = getArrayLength(ctx, d.target_ranges);
    if (len == 0) return out;

    if (ep != 0) {
        const cur_target = unsafe { JS_GetPropertyStr(ctx, this_val, "currentTarget") };
        defer JS_FreeValue(ctx, cur_target);
        const cur_root = getInputRangeRoot(ctx, cur_target);
        defer JS_FreeValue(ctx, cur_root);
        let out_idx: u32 = 0;
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const r = JS_GetPropertyUint32(ctx, d.target_ranges, i);
            const sc = unsafe { JS_GetPropertyStr(ctx, r, "startContainer") };
            const rr = getInputRangeRoot(ctx, sc);
            JS_FreeValue(ctx, sc);
            const same = rr.tag == cur_root.tag && rr.u.uint64 == cur_root.u.uint64;
            JS_FreeValue(ctx, rr);
            if (same) {
                * = JS_SetPropertyUint32(ctx, out, out_idx, r);
                out_idx += 1;
            } else {
                JS_FreeValue(ctx, r);
            }
        }
        return out;
    }

    let out_idx: u32 = 0;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const r = JS_GetPropertyUint32(ctx, d.target_ranges, i);
        const sc = unsafe { JS_GetPropertyStr(ctx, r, "startContainer") };
        const rr = getInputRangeRoot(ctx, sc);
        JS_FreeValue(ctx, sc);
        let is_shadow = false;
        if (rr.tag == JS_TAG_OBJECT) {
            const nt_val = unsafe { JS_GetPropertyStr(ctx, rr, "nodeType") };
            let nt: i32 = 0;
            * = JS_ToInt32(ctx, &nt, nt_val);
            JS_FreeValue(ctx, nt_val);
            if (nt == 11) {
                const host_val = unsafe { JS_GetPropertyStr(ctx, rr, "host") };
                is_shadow = jsToBool(ctx, host_val);
                JS_FreeValue(ctx, host_val);
            }
        }
        JS_FreeValue(ctx, rr);
        if (!is_shadow) {
            * = JS_SetPropertyUint32(ctx, out, out_idx, r);
            out_idx += 1;
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    return out;
}

// ---------------------------------------------------------------------------
// 6. CompositionEvent
// ---------------------------------------------------------------------------

struct CompositionEventData {
    ui: UIEventData,
    data: []u8,
}

@c fn qjs_compositionevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_compositionevent_class_id)) {
        const data = unsafe { @as(*CompositionEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, data.ui.view);
        freeSlice(alloc, data.data);
        unsafe { alloc.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_compositionevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_compositionevent_class_id)) {
        const data = unsafe { @as(*CompositionEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.ui.view, mark_func);
    }
}

@c fn qjs_compositionevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CompositionEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_compositionevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(CompositionEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initUIEventData(ctx, &data.ui, opts, &ok)) {
        JS_FreeValue(ctx, data.ui.view);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    data.data = readPropTypeofStringOrEmpty(ctx, opts, "data", alloc, &ok);
    if (!ok) {
        JS_FreeValue(ctx, data.ui.view);
        freeSlice(alloc, data.data);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_compositionevent_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_compositionevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*CompositionEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.data);
}

@c fn qjs_compositionevent_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_compositionevent_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'initCompositionEvent' on 'CompositionEvent': 1 argument required, but only 0 present.");
    if (isEventDispatching(ctx, this_val)) return jsUndefined();
    const init_ui = unsafe { JS_GetPropertyStr(ctx, this_val, "initUIEvent") };
    defer JS_FreeValue(ctx, init_ui);
    if (JS_IsFunction(ctx, init_ui)) {
        let ui_args: [5]JSValue = [
            if (argc >= 1) unsafe { argv[0] } else jsUndefined(),
            if (argc >= 2) unsafe { argv[1] } else jsUndefined(),
            if (argc >= 3) unsafe { argv[2] } else jsUndefined(),
            if (argc >= 4) unsafe { argv[3] } else jsUndefined(),
            jsInt(0),
        ];
        const res = JS_Call(ctx, init_ui, this_val, 5, &ui_args);
        if (jsIsException(res)) return jsException();
        JS_FreeValue(ctx, res);
    }

    const d = unsafe { @as(*CompositionEventData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;
    let ok = true;
    freeSlice(alloc, d.data);
    if (argc >= 5 && !jsIsUndefined(unsafe { argv[4] })) {
        d.data = dupeJsValueToString(ctx, unsafe { argv[4] }, alloc, &ok);
    } else {
        const s = "undefined";
        // QJS opaque GC-finalizer owned string copy
        const copy = unsafe { alloc.alloc(u8, s.len) } catch {
            d.data = "";
            return jsUndefined();
        };
        @memcpy(copy, s);
        d.data = copy;
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 7. TextEvent
// ---------------------------------------------------------------------------

struct TextEventData {
    ui: UIEventData,
    data: []u8,
}

@c fn qjs_textevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_textevent_class_id)) {
        const data = unsafe { @as(*TextEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, data.ui.view);
        freeSlice(alloc, data.data);
        unsafe { alloc.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_textevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_textevent_class_id)) {
        const data = unsafe { @as(*TextEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.ui.view, mark_func);
    }
}

@c fn qjs_textevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const allow_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_allow_textevent_ctor") };
    const allowed = jsToBool(ctx, allow_v);
    JS_FreeValue(ctx, allow_v);
    if (!allowed) {
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TextEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_textevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(TextEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initUIEventData(ctx, &data.ui, opts, &ok)) {
        JS_FreeValue(ctx, data.ui.view);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    data.data = readPropStringOrEmpty(ctx, opts, "data", alloc, &ok);
    if (!ok) {
        JS_FreeValue(ctx, data.ui.view);
        freeSlice(alloc, data.data);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_textevent_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_textevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TextEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.data);
}

@c fn qjs_textevent_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_textevent_class_id);
    if (ptr == null) return jsException();
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'initTextEvent' on 'TextEvent': 1 argument required, but only 0 present.");
    if (isEventDispatching(ctx, this_val)) return jsUndefined();
    const init_ui = unsafe { JS_GetPropertyStr(ctx, this_val, "initUIEvent") };
    defer JS_FreeValue(ctx, init_ui);
    if (JS_IsFunction(ctx, init_ui)) {
        let ui_args: [5]JSValue = [
            if (argc >= 1) unsafe { argv[0] } else jsUndefined(),
            if (argc >= 2) unsafe { argv[1] } else jsUndefined(),
            if (argc >= 3) unsafe { argv[2] } else jsUndefined(),
            if (argc >= 4) unsafe { argv[3] } else jsUndefined(),
            jsInt(0),
        ];
        const res = JS_Call(ctx, init_ui, this_val, 5, &ui_args);
        if (jsIsException(res)) return jsException();
        JS_FreeValue(ctx, res);
    }

    const d = unsafe { @as(*TextEventData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;
    let ok = true;
    freeSlice(alloc, d.data);
    if (argc >= 5 && !jsIsUndefined(unsafe { argv[4] })) {
        d.data = dupeJsValueToString(ctx, unsafe { argv[4] }, alloc, &ok);
    } else {
        const s = "undefined";
        // QJS opaque GC-finalizer owned string copy
        const copy = unsafe { alloc.alloc(u8, s.len) } catch {
            d.data = "";
            return jsUndefined();
        };
        @memcpy(copy, s);
        d.data = copy;
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 8. WheelEvent
// ---------------------------------------------------------------------------

struct WheelEventData {
    mouse: MouseEventData,
    delta_x: f64,
    delta_y: f64,
    delta_z: f64,
    delta_mode: f64,
    momentum: bool,
}

@c fn qjs_wheelevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_wheelevent_class_id)) {
        const data = unsafe { @as(*WheelEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.mouse.ui.view);
        JS_FreeValueRT(rt, data.mouse.related_target);
        unsafe { std.heap.c_allocator.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_wheelevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_wheelevent_class_id)) {
        const data = unsafe { @as(*WheelEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.mouse.ui.view, mark_func);
        JS_MarkValue(rt, data.mouse.related_target, mark_func);
    }
}

@c fn qjs_wheelevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'WheelEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_wheelevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(WheelEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initMouseEventData(ctx, &data.mouse, opts, &ok)) {
        JS_FreeValue(ctx, data.mouse.ui.view);
        JS_FreeValue(ctx, data.mouse.related_target);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    let has_val = false;
    data.delta_x = readPropNumberOr(ctx, opts, "deltaX", 0.0, &has_val, &ok);
    data.delta_y = readPropNumberOr(ctx, opts, "deltaY", 0.0, &has_val, &ok);
    data.delta_z = readPropNumberOr(ctx, opts, "deltaZ", 0.0, &has_val, &ok);
    data.delta_mode = readPropNumberOr(ctx, opts, "deltaMode", 0.0, &has_val, &ok);
    data.momentum = readPropBool(ctx, opts, "momentum", &ok);

    if (!ok) {
        JS_FreeValue(ctx, data.mouse.ui.view);
        JS_FreeValue(ctx, data.mouse.related_target);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_wheelevent_get_deltax(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_wheelevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*WheelEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.delta_x);
}

@c fn qjs_wheelevent_get_deltay(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_wheelevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*WheelEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.delta_y);
}

@c fn qjs_wheelevent_get_deltaz(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_wheelevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*WheelEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.delta_z);
}

@c fn qjs_wheelevent_get_deltamode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_wheelevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*WheelEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.delta_mode);
}

@c fn qjs_wheelevent_get_momentum(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_wheelevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*WheelEventData, @ptrCast(ptr.?)) };
    return jsBool(d.momentum);
}

// ---------------------------------------------------------------------------
// 9. PointerEvent
// ---------------------------------------------------------------------------

struct PointerEventData {
    mouse: MouseEventData,
    pointer_id: f64,
    width: f64,
    height: f64,
    pressure: f64,
    tangential_pressure: f64,
    tilt_x: f64,
    tilt_y: f64,
    twist: f64,
    altitude_angle: f64,
    azimuth_angle: f64,
    pointer_type: []u8,
    is_primary: bool,
    persistent_device_id: f64,
    coalesced: JSValue,
    predicted: JSValue,
}

@c fn qjs_pointerevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_pointerevent_class_id)) {
        const data = unsafe { @as(*PointerEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, data.mouse.ui.view);
        JS_FreeValueRT(rt, data.mouse.related_target);
        freeSlice(alloc, data.pointer_type);
        JS_FreeValueRT(rt, data.coalesced);
        JS_FreeValueRT(rt, data.predicted);
        unsafe { alloc.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_pointerevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_pointerevent_class_id)) {
        const data = unsafe { @as(*PointerEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.mouse.ui.view, mark_func);
        JS_MarkValue(rt, data.mouse.related_target, mark_func);
        JS_MarkValue(rt, data.coalesced, mark_func);
        JS_MarkValue(rt, data.predicted, mark_func);
    }
}

@c fn qjs_pointerevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'PointerEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_pointerevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(PointerEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initMouseEventData(ctx, &data.mouse, opts, &ok)) {
        JS_FreeValue(ctx, data.mouse.ui.view);
        JS_FreeValue(ctx, data.mouse.related_target);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    let has_val = false;
    data.pointer_id = readPropNumberOr(ctx, opts, "pointerId", 0.0, &has_val, &ok);
    data.width = readPropNumberOr(ctx, opts, "width", 1.0, &has_val, &ok);
    data.height = readPropNumberOr(ctx, opts, "height", 1.0, &has_val, &ok);
    data.pressure = readPropNumberOr(ctx, opts, "pressure", 0.0, &has_val, &ok);
    data.tangential_pressure = readPropNumberOr(ctx, opts, "tangentialPressure", 0.0, &has_val, &ok);
    data.tilt_x = readPropNumberOr(ctx, opts, "tiltX", 0.0, &has_val, &ok);
    data.tilt_y = readPropNumberOr(ctx, opts, "tiltY", 0.0, &has_val, &ok);
    data.twist = readPropNumberOr(ctx, opts, "twist", 0.0, &has_val, &ok);
    data.altitude_angle = readPropNumberOr(ctx, opts, "altitudeAngle", std.math.pi / 2.0, &has_val, &ok);
    data.azimuth_angle = readPropNumberOr(ctx, opts, "azimuthAngle", 0.0, &has_val, &ok);
    data.pointer_type = readPropTypeofStringOrEmpty(ctx, opts, "pointerType", alloc, &ok);
    data.is_primary = readPropBool(ctx, opts, "isPrimary", &ok);
    data.persistent_device_id = readPropNumberOr(ctx, opts, "persistentDeviceId", 0.0, &has_val, &ok);

    data.coalesced = JS_NewArray(ctx);
    data.predicted = JS_NewArray(ctx);
    if (opts.tag == JS_TAG_OBJECT) {
        const ce = unsafe { JS_GetPropertyStr(ctx, opts, "coalescedEvents") };
        if (JS_IsArray(ce)) {
            JS_FreeValue(ctx, data.coalesced);
            data.coalesced = jsSliceArray(ctx, ce);
        }
        JS_FreeValue(ctx, ce);
        const pe = unsafe { JS_GetPropertyStr(ctx, opts, "predictedEvents") };
        if (JS_IsArray(pe)) {
            JS_FreeValue(ctx, data.predicted);
            data.predicted = jsSliceArray(ctx, pe);
        }
        JS_FreeValue(ctx, pe);
    }

    if (!ok) {
        JS_FreeValue(ctx, data.mouse.ui.view);
        JS_FreeValue(ctx, data.mouse.related_target);
        freeSlice(alloc, data.pointer_type);
        JS_FreeValue(ctx, data.coalesced);
        JS_FreeValue(ctx, data.predicted);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_pointerevent_get_pointerid(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.pointer_id);
}

@c fn qjs_pointerevent_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.width);
}

@c fn qjs_pointerevent_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.height);
}

@c fn qjs_pointerevent_get_pressure(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.pressure);
}

@c fn qjs_pointerevent_get_tangentialpressure(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.tangential_pressure);
}

@c fn qjs_pointerevent_get_tiltx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.tilt_x);
}

@c fn qjs_pointerevent_get_tilty(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.tilt_y);
}

@c fn qjs_pointerevent_get_twist(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.twist);
}

@c fn qjs_pointerevent_get_altitudeangle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.altitude_angle);
}

@c fn qjs_pointerevent_get_azimuthangle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.azimuth_angle);
}

@c fn qjs_pointerevent_get_pointertype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.pointer_type);
}

@c fn qjs_pointerevent_get_isprimary(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsBool(d.is_primary);
}

@c fn qjs_pointerevent_get_persistentdeviceid(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsFloat(d.persistent_device_id);
}

@c fn qjs_pointerevent_get_coalesced(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    if (getArrayLength(ctx, d.coalesced) > 0) {
        return jsSliceArray(ctx, d.coalesced);
    }
    const trusted_val = unsafe { JS_GetPropertyStr(ctx, this_val, "isTrusted") };
    const is_trusted = jsToBool(ctx, trusted_val);
    JS_FreeValue(ctx, trusted_val);
    if (is_trusted) {
        const type_val = unsafe { JS_GetPropertyStr(ctx, this_val, "type") };
        defer JS_FreeValue(ctx, type_val);
        let len: usize = 0;
        const tptr = JS_ToCStringLen2(ctx, &len, type_val, 0);
        if (tptr != null) {
            defer JS_FreeCString(ctx, tptr);
            const ts = unsafe { tptr.?[0..len] };
            if (std.mem.eql(u8, ts, "pointermove") || std.mem.eql(u8, ts, "pointerrawupdate")) {
                const out = JS_NewArray(ctx);
                * = JS_SetPropertyUint32(ctx, out, 0, JS_DupValue(ctx, this_val));
                return out;
            }
        }
    }
    return JS_NewArray(ctx);
}

@c fn qjs_pointerevent_get_predicted(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pointerevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*PointerEventData, @ptrCast(ptr.?)) };
    return jsSliceArray(ctx, d.predicted);
}

// ---------------------------------------------------------------------------
// 10. DragEvent
// ---------------------------------------------------------------------------

struct DragEventData {
    mouse: MouseEventData,
    data_transfer: JSValue,
}

@c fn qjs_dragevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_dragevent_class_id)) {
        const data = unsafe { @as(*DragEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.mouse.ui.view);
        JS_FreeValueRT(rt, data.mouse.related_target);
        JS_FreeValueRT(rt, data.data_transfer);
        unsafe { std.heap.c_allocator.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_dragevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_dragevent_class_id)) {
        const data = unsafe { @as(*DragEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.mouse.ui.view, mark_func);
        JS_MarkValue(rt, data.mouse.related_target, mark_func);
        JS_MarkValue(rt, data.data_transfer, mark_func);
    }
}

@c fn qjs_dragevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DragEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_dragevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(DragEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initMouseEventData(ctx, &data.mouse, opts, &ok)) {
        JS_FreeValue(ctx, data.mouse.ui.view);
        JS_FreeValue(ctx, data.mouse.related_target);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    data.data_transfer = readPropOrNull(ctx, opts, "dataTransfer", &ok);
    if (!ok) {
        JS_FreeValue(ctx, data.mouse.ui.view);
        JS_FreeValue(ctx, data.mouse.related_target);
        JS_FreeValue(ctx, data.data_transfer);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_dragevent_get_datatransfer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_dragevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DragEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.data_transfer);
}

// ---------------------------------------------------------------------------
// 11. Touch
// ---------------------------------------------------------------------------

struct TouchData {
    identifier: i32,
    target: JSValue,
    unretargeted_target: JSValue,
    client_x: f64,
    client_y: f64,
    screen_x: f64,
    screen_y: f64,
    page_x: f64,
    page_y: f64,
    radius_x: f64,
    radius_y: f64,
    rotation_angle: f64,
    force: f64,
}

fn readTouchFiniteNum(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, fround: bool, ok: *bool): f64 {
    if (!ok.*) return 0.0;
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return 0.0;
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val)) return 0.0;
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) {
        ok.* = false;
        return 0.0;
    }
    if (!std.math.isFinite(d)) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'Touch': The provided double value is non-finite.");
        ok.* = false;
        return 0.0;
    }
    if (fround) {
        const f: f32 = @floatCast(d);
        return @as(f64, f);
    }
    return d;
}

@c fn qjs_touch_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_touch_class_id)) {
        const data = unsafe { @as(*TouchData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.target);
        JS_FreeValueRT(rt, data.unretargeted_target);
        unsafe { std.heap.c_allocator.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_touch_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_touch_class_id)) {
        const data = unsafe { @as(*TouchData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.target, mark_func);
        JS_MarkValue(rt, data.unretargeted_target, mark_func);
    }
}

@c fn qjs_touch_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Touch': Please use the 'new' operator.");
    }
    if (argc == 0 || unsafe { argv[0] }.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Touch': 1 argument required, and it must be an object.");
    }
    const init = unsafe { argv[0] };
    const id_val = unsafe { JS_GetPropertyStr(ctx, init, "identifier") };
    if (jsIsException(id_val)) return jsException();
    const id_missing = jsIsUndefined(id_val);
    let identifier: i32 = 0;
    if (!id_missing) {
        * = JS_ToInt32(ctx, &identifier, id_val);
    }
    JS_FreeValue(ctx, id_val);

    const target_val = unsafe { JS_GetPropertyStr(ctx, init, "target") };
    if (jsIsException(target_val)) return jsException();
    let target_ok = false;
    if (target_val.tag == JS_TAG_OBJECT) {
        const add_fn = unsafe { JS_GetPropertyStr(ctx, target_val, "addEventListener") };
        target_ok = JS_IsFunction(ctx, add_fn);
        JS_FreeValue(ctx, add_fn);
    }
    if (id_missing || !target_ok) {
        JS_FreeValue(ctx, target_val);
        return webidlThrowTypeError(ctx, "Failed to construct 'Touch': 'identifier' and 'target' (an EventTarget) are required.");
    }

    const obj = createSubclassInstance(ctx, g_touch_class_id, new_target);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, target_val);
        return jsException();
    }

    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(TouchData) } catch {
        JS_FreeValue(ctx, target_val);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    data.identifier = identifier;
    data.unretargeted_target = JS_DupValue(ctx, target_val);
    data.target = target_val;
    data.client_x = readTouchFiniteNum(ctx, init, "clientX", false, &ok);
    data.client_y = readTouchFiniteNum(ctx, init, "clientY", false, &ok);
    data.screen_x = readTouchFiniteNum(ctx, init, "screenX", false, &ok);
    data.screen_y = readTouchFiniteNum(ctx, init, "screenY", false, &ok);
    data.page_x = readTouchFiniteNum(ctx, init, "pageX", false, &ok);
    data.page_y = readTouchFiniteNum(ctx, init, "pageY", false, &ok);
    data.radius_x = readTouchFiniteNum(ctx, init, "radiusX", true, &ok);
    data.radius_y = readTouchFiniteNum(ctx, init, "radiusY", true, &ok);
    data.rotation_angle = readTouchFiniteNum(ctx, init, "rotationAngle", true, &ok);
    data.force = readTouchFiniteNum(ctx, init, "force", true, &ok);

    if (!ok) {
        JS_FreeValue(ctx, data.target);
        JS_FreeValue(ctx, data.unretargeted_target);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_touch_get_identifier(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsInt(d.identifier);
}

@c fn qjs_touch_get_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.target);
}

@c fn qjs_touch_get_clientx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.client_x);
}

@c fn qjs_touch_get_clienty(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.client_y);
}

@c fn qjs_touch_get_screenx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.screen_x);
}

@c fn qjs_touch_get_screeny(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.screen_y);
}

@c fn qjs_touch_get_pagex(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.page_x);
}

@c fn qjs_touch_get_pagey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.page_y);
}

@c fn qjs_touch_get_radiusx(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.radius_x);
}

@c fn qjs_touch_get_radiusy(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.radius_y);
}

@c fn qjs_touch_get_rotationangle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.rotation_angle);
}

@c fn qjs_touch_get_force(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touch_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchData, @ptrCast(ptr.?)) };
    return jsFloat(d.force);
}

// ---------------------------------------------------------------------------
// 12. TouchList
// ---------------------------------------------------------------------------

struct TouchListData {
    items: JSValue,
}

@c fn qjs_touchlist_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_touchlist_class_id)) {
        const data = unsafe { @as(*TouchListData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.items);
        unsafe { std.heap.c_allocator.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_touchlist_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_touchlist_class_id)) {
        const data = unsafe { @as(*TouchListData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.items, mark_func);
    }
}

@c fn qjs_touchlist_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn createTouchListFromArray(ctx: *JSContext, arr: JSValue): JSValue {
    const obj = JS_NewObjectClass(ctx, g_touchlist_class_id);
    if (jsIsException(obj)) return jsException();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(TouchListData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.items = JS_DupValue(ctx, arr);
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });

    const len = getArrayLength(ctx, arr);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const elem = JS_GetPropertyUint32(ctx, arr, i);
        * = JS_SetPropertyUint32(ctx, obj, i, elem);
    }
    return obj;
}

@c fn qjs_touchlist_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touchlist_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchListData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, @intCast(getArrayLength(ctx, d.items))));
}

@c fn qjs_touchlist_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_touchlist_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchListData, @ptrCast(ptr.?)) };
    let idx_i: i32 = 0;
    if (argc >= 1) {
        * = JS_ToInt32(ctx, &idx_i, unsafe { argv[0] });
    }
    const idx = @as(u32, @bitCast(idx_i));
    const len = getArrayLength(ctx, d.items);
    if (idx < len) return JS_GetPropertyUint32(ctx, d.items, idx);
    return jsNull();
}

@c fn qjs_touchlist_iterator(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touchlist_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchListData, @ptrCast(ptr.?)) };

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, iter_sym);
    const atom = JS_ValueToAtom(ctx, iter_sym);
    defer JS_FreeAtom(ctx, atom);
    const iter_fn = JS_GetProperty(ctx, d.items, atom);
    defer JS_FreeValue(ctx, iter_fn);
    let empty_args: [0]JSValue = [];
    return JS_Call(ctx, iter_fn, d.items, 0, &empty_args);
}

// ---------------------------------------------------------------------------
// 13. TouchEvent
// ---------------------------------------------------------------------------

struct TouchEventData {
    ui: UIEventData,
    touches: JSValue,
    target_touches: JSValue,
    changed_touches: JSValue,
    alt_key: bool,
    meta_key: bool,
    ctrl_key: bool,
    shift_key: bool,
}

fn toTouchList(ctx: *JSContext, input: JSValue, ok: *bool): JSValue {
    if (!ok.*) return jsNull();
    if (jsIsUndefined(input)) {
        const empty = JS_NewArray(ctx);
        defer JS_FreeValue(ctx, empty);
        return createTouchListFromArray(ctx, empty);
    }
    if (input.tag == JS_TAG_OBJECT && JS_GetOpaque(input, g_touchlist_class_id) != null) {
        return JS_DupValue(ctx, input);
    }
    if (!hasSymbolIterator(ctx, input)) {
        * = webidlThrowTypeError(ctx, "Failed to construct 'TouchEvent': The provided value cannot be converted to a sequence.");
        ok.* = false;
        return jsNull();
    }
    const arr = jsArrayFrom(ctx, input);
    if (jsIsException(arr)) {
        ok.* = false;
        return jsNull();
    }
    defer JS_FreeValue(ctx, arr);
    const len = getArrayLength(ctx, arr);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const elem = JS_GetPropertyUint32(ctx, arr, i);
        const is_touch = elem.tag == JS_TAG_OBJECT && JS_GetOpaque(elem, g_touch_class_id) != null;
        JS_FreeValue(ctx, elem);
        if (!is_touch) {
            * = webidlThrowTypeError(ctx, "Failed to construct 'TouchEvent': Failed to convert value to 'Touch'.");
            ok.* = false;
            return jsNull();
        }
    }
    return createTouchListFromArray(ctx, arr);
}

@c fn qjs_touchevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_touchevent_class_id)) {
        const data = unsafe { @as(*TouchEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.ui.view);
        JS_FreeValueRT(rt, data.touches);
        JS_FreeValueRT(rt, data.target_touches);
        JS_FreeValueRT(rt, data.changed_touches);
        unsafe { std.heap.c_allocator.destroy(data); } // QJS opaque GC finalizer
    }
}

@c fn qjs_touchevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_touchevent_class_id)) {
        const data = unsafe { @as(*TouchEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.ui.view, mark_func);
        JS_MarkValue(rt, data.touches, mark_func);
        JS_MarkValue(rt, data.target_touches, mark_func);
        JS_MarkValue(rt, data.changed_touches, mark_func);
    }
}

@c fn qjs_touchevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TouchEvent': Please use the 'new' operator.");
    }
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TouchEvent': 1 argument required, but only 0 present.");
    }
    const obj = createSubclassInstance(ctx, g_touchevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    // QJS opaque state owned by GC finalizer
    let data = unsafe { alloc.create(TouchEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    let ok = true;
    if (!initUIEventData(ctx, &data.ui, opts, &ok)) {
        JS_FreeValue(ctx, data.ui.view);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const t_val = if (opts.tag == JS_TAG_OBJECT) unsafe { JS_GetPropertyStr(ctx, opts, "touches") } else jsUndefined();
    data.touches = toTouchList(ctx, t_val, &ok);
    JS_FreeValue(ctx, t_val);

    const tt_val = if (opts.tag == JS_TAG_OBJECT) unsafe { JS_GetPropertyStr(ctx, opts, "targetTouches") } else jsUndefined();
    data.target_touches = toTouchList(ctx, tt_val, &ok);
    JS_FreeValue(ctx, tt_val);

    const ct_val = if (opts.tag == JS_TAG_OBJECT) unsafe { JS_GetPropertyStr(ctx, opts, "changedTouches") } else jsUndefined();
    data.changed_touches = toTouchList(ctx, ct_val, &ok);
    JS_FreeValue(ctx, ct_val);

    data.alt_key = readPropBool(ctx, opts, "altKey", &ok);
    data.meta_key = readPropBool(ctx, opts, "metaKey", &ok);
    data.ctrl_key = readPropBool(ctx, opts, "ctrlKey", &ok);
    data.shift_key = readPropBool(ctx, opts, "shiftKey", &ok);

    if (!ok) {
        JS_FreeValue(ctx, data.ui.view);
        JS_FreeValue(ctx, data.touches);
        JS_FreeValue(ctx, data.target_touches);
        JS_FreeValue(ctx, data.changed_touches);
        unsafe { alloc.destroy(data); }
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    * = JS_SetOpaque(obj, unsafe { @ptrCast(data) });
    return obj;
}

@c fn qjs_touchevent_get_touches(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touchevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.touches);
}

@c fn qjs_touchevent_get_targettouches(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touchevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.target_touches);
}

@c fn qjs_touchevent_get_changedtouches(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touchevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.changed_touches);
}

@c fn qjs_touchevent_get_altkey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touchevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchEventData, @ptrCast(ptr.?)) };
    return jsBool(d.alt_key);
}

@c fn qjs_touchevent_get_metakey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touchevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchEventData, @ptrCast(ptr.?)) };
    return jsBool(d.meta_key);
}

@c fn qjs_touchevent_get_ctrlkey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touchevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchEventData, @ptrCast(ptr.?)) };
    return jsBool(d.ctrl_key);
}

@c fn qjs_touchevent_get_shiftkey(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_touchevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*TouchEventData, @ptrCast(ptr.?)) };
    return jsBool(d.shift_key);
}

pub fn isTouchEventObject(ctx: *JSContext, ev: JSValue): bool {
    return g_touchevent_class_id != 0 && JS_GetOpaque(ev, g_touchevent_class_id) != null;
}

fn retargetSingleTouchList(
    ctx: *JSContext,
    tl_val: JSValue,
    current_target: JSValue,
    clear_to_null: bool,
    retarget_fn: *const fn (*JSContext, JSValue, JSValue): JSValue,
) {
    if (g_touchlist_class_id == 0 || g_touch_class_id == 0) return;
    const tl_ptr = JS_GetOpaque(tl_val, g_touchlist_class_id);
    if (tl_ptr == null) return;
    const tl = unsafe { @as(*TouchListData, @ptrCast(tl_ptr.?)) };
    const len = getArrayLength(ctx, tl.items);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const t_val = JS_GetPropertyUint32(ctx, tl.items, i);
        const t_ptr = JS_GetOpaque(t_val, g_touch_class_id);
        if (t_ptr != null) {
            const td = unsafe { @as(*TouchData, @ptrCast(t_ptr.?)) };
            JS_FreeValue(ctx, td.target);
            if (clear_to_null) {
                td.target = jsNull();
            } else {
                td.target = retarget_fn(ctx, td.unretargeted_target, current_target);
            }
        }
        JS_FreeValue(ctx, t_val);
    }
}

pub fn retargetTouchEventLists(
    ctx: *JSContext,
    ev: JSValue,
    current_target: JSValue,
    clear_to_null: bool,
    retarget_fn: *const fn (*JSContext, JSValue, JSValue): JSValue,
) {
    if (g_touchevent_class_id == 0) return;
    const te_ptr = JS_GetOpaque(ev, g_touchevent_class_id);
    if (te_ptr == null) return;
    const te = unsafe { @as(*TouchEventData, @ptrCast(te_ptr.?)) };
    retargetSingleTouchList(ctx, te.touches, current_target, clear_to_null, retarget_fn);
    retargetSingleTouchList(ctx, te.target_touches, current_target, clear_to_null, retarget_fn);
    retargetSingleTouchList(ctx, te.changed_touches, current_target, clear_to_null, retarget_fn);
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerUiEventSubclasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    const event_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    defer JS_FreeValue(ctx, event_ctor);
    let event_proto = jsUndefined();
    if (!jsIsUndefined(event_ctor) && !jsIsException(event_ctor)) {
        event_proto = unsafe { JS_GetPropertyStr(ctx, event_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, event_proto);

    // 1. UIEvent
    const ui_proto = registerUiEventClass(ctx, rt, global_obj, event_proto, 0, &g_uievent_class_id, "UIEvent", "UIEvent", qjs_uievent_finalizer, qjs_uievent_gc_mark, qjs_uievent_ctor, 1);
    defer JS_FreeValue(ctx, ui_proto);
    webidlDefineGetterSetter(ctx, ui_proto, "view", qjs_uievent_get_view, null);
    webidlDefineGetterSetter(ctx, ui_proto, "detail", qjs_uievent_get_detail, null);
    webidlDefineGetterSetter(ctx, ui_proto, "which", qjs_uievent_get_which, null);
    webidlDefineGetterSetter(ctx, ui_proto, "pseudoTarget", qjs_uievent_get_pseudotarget, null);
    webidlDefineMethod(ctx, ui_proto, "initUIEvent", qjs_uievent_init, 5);

    // 2. MouseEvent
    const mouse_proto = registerUiEventClass(ctx, rt, global_obj, ui_proto, g_uievent_class_id, &g_mouseevent_class_id, "MouseEvent", "MouseEvent", qjs_mouseevent_finalizer, qjs_mouseevent_gc_mark, qjs_mouseevent_ctor, 1);
    defer JS_FreeValue(ctx, mouse_proto);
    webidlDefineGetterSetter(ctx, mouse_proto, "screenX", qjs_mouseevent_get_screenx, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "screenY", qjs_mouseevent_get_screeny, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "clientX", qjs_mouseevent_get_clientx, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "clientY", qjs_mouseevent_get_clienty, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "pageX", qjs_mouseevent_get_pagex, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "pageY", qjs_mouseevent_get_pagey, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "offsetX", qjs_mouseevent_get_offsetx, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "offsetY", qjs_mouseevent_get_offsety, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "movementX", qjs_mouseevent_get_movementx, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "movementY", qjs_mouseevent_get_movementy, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "button", qjs_mouseevent_get_button, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "buttons", qjs_mouseevent_get_buttons, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "ctrlKey", qjs_mouseevent_get_ctrlkey, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "shiftKey", qjs_mouseevent_get_shiftkey, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "altKey", qjs_mouseevent_get_altkey, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "metaKey", qjs_mouseevent_get_metakey, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "relatedTarget", qjs_mouseevent_get_relatedtarget, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "x", qjs_mouseevent_get_clientx, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "y", qjs_mouseevent_get_clienty, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "layerX", qjs_mouseevent_get_layerx, null);
    webidlDefineGetterSetter(ctx, mouse_proto, "layerY", qjs_mouseevent_get_layery, null);
    webidlDefineMethod(ctx, mouse_proto, "getModifierState", qjs_mouseevent_get_modifier_state, 1);
    webidlDefineMethod(ctx, mouse_proto, "initMouseEvent", qjs_mouseevent_init, 15);

    // 3. KeyboardEvent
    const kb_proto = registerUiEventClass(ctx, rt, global_obj, ui_proto, g_uievent_class_id, &g_keyboardevent_class_id, "KeyboardEvent", "KeyboardEvent", qjs_keyboardevent_finalizer, qjs_keyboardevent_gc_mark, qjs_keyboardevent_ctor, 1);
    const kb_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "KeyboardEvent") };
    webidlDefineConstant(ctx, kb_ctor, kb_proto, "DOM_KEY_LOCATION_STANDARD", 0);
    webidlDefineConstant(ctx, kb_ctor, kb_proto, "DOM_KEY_LOCATION_LEFT", 1);
    webidlDefineConstant(ctx, kb_ctor, kb_proto, "DOM_KEY_LOCATION_RIGHT", 2);
    webidlDefineConstant(ctx, kb_ctor, kb_proto, "DOM_KEY_LOCATION_NUMPAD", 3);
    JS_FreeValue(ctx, kb_ctor);
    webidlDefineGetterSetter(ctx, kb_proto, "key", qjs_keyboardevent_get_key, null);
    webidlDefineGetterSetter(ctx, kb_proto, "code", qjs_keyboardevent_get_code, null);
    webidlDefineGetterSetter(ctx, kb_proto, "location", qjs_keyboardevent_get_location, null);
    webidlDefineGetterSetter(ctx, kb_proto, "repeat", qjs_keyboardevent_get_repeat, null);
    webidlDefineGetterSetter(ctx, kb_proto, "isComposing", qjs_keyboardevent_get_iscomposing, null);
    webidlDefineGetterSetter(ctx, kb_proto, "keyCode", qjs_keyboardevent_get_keycode, null);
    webidlDefineGetterSetter(ctx, kb_proto, "charCode", qjs_keyboardevent_get_charcode, null);
    webidlDefineGetterSetter(ctx, kb_proto, "which", qjs_keyboardevent_get_which, null);
    webidlDefineGetterSetter(ctx, kb_proto, "ctrlKey", qjs_keyboardevent_get_ctrlkey, null);
    webidlDefineGetterSetter(ctx, kb_proto, "shiftKey", qjs_keyboardevent_get_shiftkey, null);
    webidlDefineGetterSetter(ctx, kb_proto, "altKey", qjs_keyboardevent_get_altkey, null);
    webidlDefineGetterSetter(ctx, kb_proto, "metaKey", qjs_keyboardevent_get_metakey, null);
    webidlDefineMethod(ctx, kb_proto, "getModifierState", qjs_keyboardevent_get_modifier_state, 1);
    webidlDefineMethod(ctx, kb_proto, "initKeyboardEvent", qjs_keyboardevent_init, 10);
    JS_FreeValue(ctx, kb_proto);

    // 4. FocusEvent
    const focus_proto = registerUiEventClass(ctx, rt, global_obj, ui_proto, g_uievent_class_id, &g_focusevent_class_id, "FocusEvent", "FocusEvent", qjs_focusevent_finalizer, qjs_focusevent_gc_mark, qjs_focusevent_ctor, 1);
    webidlDefineGetterSetter(ctx, focus_proto, "relatedTarget", qjs_focusevent_get_relatedtarget, null);
    JS_FreeValue(ctx, focus_proto);

    // 5. InputEvent
    const input_proto = registerUiEventClass(ctx, rt, global_obj, ui_proto, g_uievent_class_id, &g_inputevent_class_id, "InputEvent", "InputEvent", qjs_inputevent_finalizer, qjs_inputevent_gc_mark, qjs_inputevent_ctor, 1);
    webidlDefineGetterSetter(ctx, input_proto, "data", qjs_inputevent_get_data, null);
    webidlDefineGetterSetter(ctx, input_proto, "isComposing", qjs_inputevent_get_iscomposing, null);
    webidlDefineGetterSetter(ctx, input_proto, "inputType", qjs_inputevent_get_inputtype, null);
    webidlDefineGetterSetter(ctx, input_proto, "dataTransfer", qjs_inputevent_get_datatransfer, null);
    webidlDefineMethod(ctx, input_proto, "getTargetRanges", qjs_inputevent_get_target_ranges, 0);
    JS_FreeValue(ctx, input_proto);

    // 6. CompositionEvent
    const comp_proto = registerUiEventClass(ctx, rt, global_obj, ui_proto, g_uievent_class_id, &g_compositionevent_class_id, "CompositionEvent", "CompositionEvent", qjs_compositionevent_finalizer, qjs_compositionevent_gc_mark, qjs_compositionevent_ctor, 1);
    webidlDefineGetterSetter(ctx, comp_proto, "data", qjs_compositionevent_get_data, null);
    webidlDefineMethod(ctx, comp_proto, "initCompositionEvent", qjs_compositionevent_init, 5);
    JS_FreeValue(ctx, comp_proto);

    // 7. TextEvent
    const text_proto = registerUiEventClass(ctx, rt, global_obj, ui_proto, g_uievent_class_id, &g_textevent_class_id, "TextEvent", "TextEvent", qjs_textevent_finalizer, qjs_textevent_gc_mark, qjs_textevent_ctor, 1);
    webidlDefineGetterSetter(ctx, text_proto, "data", qjs_textevent_get_data, null);
    webidlDefineMethod(ctx, text_proto, "initTextEvent", qjs_textevent_init, 5);
    JS_FreeValue(ctx, text_proto);

    // 8. WheelEvent (inherits MouseEvent)
    const wheel_proto = registerUiEventClass(ctx, rt, global_obj, mouse_proto, g_mouseevent_class_id, &g_wheelevent_class_id, "WheelEvent", "WheelEvent", qjs_wheelevent_finalizer, qjs_wheelevent_gc_mark, qjs_wheelevent_ctor, 1);
    const wheel_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "WheelEvent") };
    webidlDefineConstant(ctx, wheel_ctor, wheel_proto, "DOM_DELTA_PIXEL", 0);
    webidlDefineConstant(ctx, wheel_ctor, wheel_proto, "DOM_DELTA_LINE", 1);
    webidlDefineConstant(ctx, wheel_ctor, wheel_proto, "DOM_DELTA_PAGE", 2);
    JS_FreeValue(ctx, wheel_ctor);
    webidlDefineGetterSetter(ctx, wheel_proto, "deltaX", qjs_wheelevent_get_deltax, null);
    webidlDefineGetterSetter(ctx, wheel_proto, "deltaY", qjs_wheelevent_get_deltay, null);
    webidlDefineGetterSetter(ctx, wheel_proto, "deltaZ", qjs_wheelevent_get_deltaz, null);
    webidlDefineGetterSetter(ctx, wheel_proto, "deltaMode", qjs_wheelevent_get_deltamode, null);
    webidlDefineGetterSetter(ctx, wheel_proto, "momentum", qjs_wheelevent_get_momentum, null);
    JS_FreeValue(ctx, wheel_proto);

    // 9. PointerEvent (inherits MouseEvent)
    const ptr_proto = registerUiEventClass(ctx, rt, global_obj, mouse_proto, g_mouseevent_class_id, &g_pointerevent_class_id, "PointerEvent", "PointerEvent", qjs_pointerevent_finalizer, qjs_pointerevent_gc_mark, qjs_pointerevent_ctor, 1);
    webidlDefineGetterSetter(ctx, ptr_proto, "pointerId", qjs_pointerevent_get_pointerid, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "width", qjs_pointerevent_get_width, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "height", qjs_pointerevent_get_height, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "pressure", qjs_pointerevent_get_pressure, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "tangentialPressure", qjs_pointerevent_get_tangentialpressure, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "tiltX", qjs_pointerevent_get_tiltx, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "tiltY", qjs_pointerevent_get_tilty, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "twist", qjs_pointerevent_get_twist, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "altitudeAngle", qjs_pointerevent_get_altitudeangle, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "azimuthAngle", qjs_pointerevent_get_azimuthangle, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "pointerType", qjs_pointerevent_get_pointertype, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "isPrimary", qjs_pointerevent_get_isprimary, null);
    webidlDefineGetterSetter(ctx, ptr_proto, "persistentDeviceId", qjs_pointerevent_get_persistentdeviceid, null);
    webidlDefineMethod(ctx, ptr_proto, "getCoalescedEvents", qjs_pointerevent_get_coalesced, 0);
    webidlDefineMethod(ctx, ptr_proto, "getPredictedEvents", qjs_pointerevent_get_predicted, 0);
    JS_FreeValue(ctx, ptr_proto);

    // 10. DragEvent (inherits MouseEvent)
    const drag_proto = registerUiEventClass(ctx, rt, global_obj, mouse_proto, g_mouseevent_class_id, &g_dragevent_class_id, "DragEvent", "DragEvent", qjs_dragevent_finalizer, qjs_dragevent_gc_mark, qjs_dragevent_ctor, 1);
    webidlDefineGetterSetter(ctx, drag_proto, "dataTransfer", qjs_dragevent_get_datatransfer, null);
    JS_FreeValue(ctx, drag_proto);

    // 11. Touch
    const touch_proto = registerUiEventClass(ctx, rt, global_obj, jsUndefined(), 0, &g_touch_class_id, "Touch", "Touch", qjs_touch_finalizer, qjs_touch_gc_mark, qjs_touch_ctor, 1);
    webidlDefineGetterSetter(ctx, touch_proto, "identifier", qjs_touch_get_identifier, null);
    webidlDefineGetterSetter(ctx, touch_proto, "target", qjs_touch_get_target, null);
    webidlDefineGetterSetter(ctx, touch_proto, "clientX", qjs_touch_get_clientx, null);
    webidlDefineGetterSetter(ctx, touch_proto, "clientY", qjs_touch_get_clienty, null);
    webidlDefineGetterSetter(ctx, touch_proto, "screenX", qjs_touch_get_screenx, null);
    webidlDefineGetterSetter(ctx, touch_proto, "screenY", qjs_touch_get_screeny, null);
    webidlDefineGetterSetter(ctx, touch_proto, "pageX", qjs_touch_get_pagex, null);
    webidlDefineGetterSetter(ctx, touch_proto, "pageY", qjs_touch_get_pagey, null);
    webidlDefineGetterSetter(ctx, touch_proto, "radiusX", qjs_touch_get_radiusx, null);
    webidlDefineGetterSetter(ctx, touch_proto, "radiusY", qjs_touch_get_radiusy, null);
    webidlDefineGetterSetter(ctx, touch_proto, "rotationAngle", qjs_touch_get_rotationangle, null);
    webidlDefineGetterSetter(ctx, touch_proto, "force", qjs_touch_get_force, null);
    JS_FreeValue(ctx, touch_proto);

    // 12. TouchList
    const tl_proto = registerUiEventClass(ctx, rt, global_obj, jsUndefined(), 0, &g_touchlist_class_id, "TouchList", "TouchList", qjs_touchlist_finalizer, qjs_touchlist_gc_mark, qjs_touchlist_ctor, 0);
    webidlDefineGetterSetter(ctx, tl_proto, "length", qjs_touchlist_get_length, null);
    webidlDefineMethod(ctx, tl_proto, "item", qjs_touchlist_item, 1);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Symbol") };
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    const iter_atom = JS_ValueToAtom(ctx, iter_sym);
    const iter_fn = unsafe { JS_NewCFunction2(ctx, qjs_touchlist_iterator, "[Symbol.iterator]", 0, 0, 0) };
    * = JS_DefinePropertyValue(ctx, tl_proto, iter_atom, iter_fn, JS_PROP_CONFIGURABLE | 2);
    JS_FreeAtom(ctx, iter_atom);
    JS_FreeValue(ctx, iter_sym);
    JS_FreeValue(ctx, sym_ctor);
    JS_FreeValue(ctx, tl_proto);

    // 13. TouchEvent (inherits UIEvent)
    const te_proto = registerUiEventClass(ctx, rt, global_obj, ui_proto, g_uievent_class_id, &g_touchevent_class_id, "TouchEvent", "TouchEvent", qjs_touchevent_finalizer, qjs_touchevent_gc_mark, qjs_touchevent_ctor, 1);
    webidlDefineGetterSetter(ctx, te_proto, "touches", qjs_touchevent_get_touches, null);
    webidlDefineGetterSetter(ctx, te_proto, "targetTouches", qjs_touchevent_get_targettouches, null);
    webidlDefineGetterSetter(ctx, te_proto, "changedTouches", qjs_touchevent_get_changedtouches, null);
    webidlDefineGetterSetter(ctx, te_proto, "altKey", qjs_touchevent_get_altkey, null);
    webidlDefineGetterSetter(ctx, te_proto, "metaKey", qjs_touchevent_get_metakey, null);
    webidlDefineGetterSetter(ctx, te_proto, "ctrlKey", qjs_touchevent_get_ctrlkey, null);
    webidlDefineGetterSetter(ctx, te_proto, "shiftKey", qjs_touchevent_get_shiftkey, null);
    JS_FreeValue(ctx, te_proto);
}
