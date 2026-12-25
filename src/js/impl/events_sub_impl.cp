// src/js/impl/events_sub_impl.cp
// Native CP implementation for standalone Event subclasses

import { OwnedBytes } from "cap:col";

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
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetException,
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
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    JS_ToInt32,
    JS_ToFloat64,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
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
    webidlThrowDOMException,
    webidlToDouble,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

pub let g_errorevent_class_id: u32 = 0;
pub let g_hashchangeevent_class_id: u32 = 0;
pub let g_popstateevent_class_id: u32 = 0;
pub let g_pagetransitionevent_class_id: u32 = 0;
pub let g_transitionevent_class_id: u32 = 0;
pub let g_animationevent_class_id: u32 = 0;
pub let g_beforeunloadevent_class_id: u32 = 0;
pub let g_promiserejectionevent_class_id: u32 = 0;
pub let g_submitevent_class_id: u32 = 0;
pub let g_formdataevent_class_id: u32 = 0;
pub let g_storageevent_class_id: u32 = 0;
pub let g_messageevent_class_id: u32 = 0;
pub let g_gamepadevent_class_id: u32 = 0;
pub let g_clipboardevent_class_id: u32 = 0;
pub let g_spvevent_class_id: u32 = 0;
pub let g_devicemotioneventaccel_class_id: u32 = 0;
pub let g_devicemotioneventrot_class_id: u32 = 0;
pub let g_devicemotionevent_class_id: u32 = 0;
pub let g_deviceorientationevent_class_id: u32 = 0;
pub let g_toggleevent_class_id: u32 = 0;
pub let g_commandevent_class_id: u32 = 0;
pub let g_interestevent_class_id: u32 = 0;

// ---------------------------------------------------------------------------
// Shared Helpers
// ---------------------------------------------------------------------------

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return unsafe { JS_NewStringLen(ctx, "", 0) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn freeSlice(alloc: std.mem.Allocator, s: []u8) {
    // Releases heap-owned string slice stored inside QuickJS opaque EventData.
    if (s.len > 0) unsafe { alloc.free(s); }
}

fn freeOptSlice(alloc: std.mem.Allocator, opt: ([]u8)?) {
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
    const copy = unsafe { alloc.alloc(u8, len) } catch {
        ok.* = false;
        return "";
    };
    @memcpy(copy, unsafe { ptr.?[0..len] });
    return copy;
}

fn evSanitizeUSVBytes(s: []const u8, alloc: std.mem.Allocator, ok: *bool): []u8 {
    let has_surr = false;
    let j: usize = 0;
    while (j + 2 < s.len) : (j += 1) {
        if (s[j] == 0xED && s[j + 1] >= 0xA0 && s[j + 1] <= 0xBF && s[j + 2] >= 0x80 && s[j + 2] <= 0xBF) {
            has_surr = true;
            break;
        }
    }
    if (!has_surr) {
        const copy = unsafe { alloc.alloc(u8, s.len) } catch {
            ok.* = false;
            return "";
        };
        @memcpy(copy, s);
        return copy;
    }
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == 0xED && i + 2 < s.len && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            if (s[i + 1] <= 0xAF && i + 5 < s.len && s[i + 3] == 0xED && s[i + 4] >= 0xB0 && s[i + 4] <= 0xBF && s[i + 5] >= 0x80 && s[i + 5] <= 0xBF) {
                out.appendSlice(s[i .. i + 6]) catch {
                    ok.* = false;
                    return "";
                };
                i += 6;
                continue;
            }
            out.appendSlice("\xEF\xBF\xBD") catch {
                ok.* = false;
                return "";
            };
            i += 3;
            continue;
        }
        out.appendByte(s[i]) catch {
            ok.* = false;
            return "";
        };
        i += 1;
    }
    return out.toOwnedSlice() catch {
        ok.* = false;
        return "";
    };
}

fn dupeJsValueToUSVString(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator, ok: *bool): []u8 {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        ok.* = false;
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return "";
    return evSanitizeUSVBytes(unsafe { ptr.?[0..len] }, alloc, ok);
}

fn readPropUSVStringOrEmpty(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, alloc: std.mem.Allocator, ok: *bool): []u8 {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return "";
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return "";
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val)) return "";
    return dupeJsValueToUSVString(ctx, val, alloc, ok);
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
    if (jsIsUndefined(val)) {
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

fn readPropInt32(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, ok: *bool): i32 {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return 0;
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return 0;
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val)) return 0;
    let out: i32 = 0;
    if (JS_ToInt32(ctx, &out, val) < 0) {
        ok.* = false;
        return 0;
    }
    return out;
}

fn readPropNullableDouble(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, has_out: *bool, val_out: *f64, ok: *bool) {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) {
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val)) {
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    let d: f64 = 0.0;
    if (!webidlToDouble(ctx, val, &d)) {
        ok.* = false;
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    has_out.* = true;
    val_out.* = d;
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

fn registerEventSubclass(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    base_ctor: JSValue,
    base_proto: JSValue,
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
    webidlRegisterDescriptor(class_id.*, 0, name_s);

    const proto = JS_NewObject(ctx);
    if (!jsIsUndefined(base_proto) && !jsIsException(base_proto)) {
        * = JS_SetPrototype(ctx, proto, base_proto);
    }
    webidlDefineToStringTag(ctx, proto, name_s);
    JS_SetClassProto(ctx, class_id.*, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, ctor_fn, name_c, ctor_len, JS_CFUNC_constructor, 0) };
    if (!jsIsUndefined(base_ctor) && !jsIsException(base_ctor) && JS_IsFunction(ctx, base_ctor)) {
        * = JS_SetPrototype(ctx, ctor, base_ctor);
    }
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name_c, ctor, JS_PROP_C_W_E); }
    return proto;
}

// ---------------------------------------------------------------------------
// 1. ErrorEvent
// ---------------------------------------------------------------------------

struct ErrorEventData {
    message: []u8,
    filename: []u8,
    lineno: i32,
    colno: i32,
    error_val: JSValue,
}

@c fn qjs_errorevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_errorevent_class_id)) {
        const data = unsafe { @as(*ErrorEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSlice(alloc, data.message);
        freeSlice(alloc, data.filename);
        JS_FreeValueRT(rt, data.error_val);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_errorevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_errorevent_class_id)) {
        const data = unsafe { @as(*ErrorEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.error_val, mark_func);
    }
}

@c fn qjs_errorevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'ErrorEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_errorevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;
    const msg = readPropTypeofStringOrEmpty(ctx, opts, "message", alloc, &ok);
    const filename = readPropTypeofStringOrEmpty(ctx, opts, "filename", alloc, &ok);
    const lineno = readPropInt32(ctx, opts, "lineno", &ok);
    const colno = readPropInt32(ctx, opts, "colno", &ok);
    const err_val = readPropOrNull(ctx, opts, "error", &ok);
    if (!ok) {
        freeSlice(alloc, msg);
        freeSlice(alloc, filename);
        JS_FreeValue(ctx, err_val);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { alloc.create(ErrorEventData) } catch {
        freeSlice(alloc, msg);
        freeSlice(alloc, filename);
        JS_FreeValue(ctx, err_val);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = ErrorEventData{
        message: msg,
        filename: filename,
        lineno: lineno,
        colno: colno,
        error_val: err_val,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_errorevent_get_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_errorevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ErrorEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.message);
}

@c fn qjs_errorevent_get_filename(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_errorevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ErrorEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.filename);
}

@c fn qjs_errorevent_get_lineno(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_errorevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ErrorEventData, @ptrCast(ptr.?)) };
    return jsInt(data.lineno);
}

@c fn qjs_errorevent_get_colno(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_errorevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ErrorEventData, @ptrCast(ptr.?)) };
    return jsInt(data.colno);
}

@c fn qjs_errorevent_get_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_errorevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ErrorEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.error_val);
}

// ---------------------------------------------------------------------------
// 2. HashChangeEvent
// ---------------------------------------------------------------------------

struct HashChangeEventData {
    old_url: []u8,
    new_url: []u8,
}

@c fn qjs_hashchangeevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_hashchangeevent_class_id)) {
        const data = unsafe { @as(*HashChangeEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSlice(alloc, data.old_url);
        freeSlice(alloc, data.new_url);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_hashchangeevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'HashChangeEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_hashchangeevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;
    const old_url = readPropTypeofStringOrEmpty(ctx, opts, "oldURL", alloc, &ok);
    const new_url = readPropTypeofStringOrEmpty(ctx, opts, "newURL", alloc, &ok);
    if (!ok) {
        freeSlice(alloc, old_url);
        freeSlice(alloc, new_url);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { alloc.create(HashChangeEventData) } catch {
        freeSlice(alloc, old_url);
        freeSlice(alloc, new_url);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = HashChangeEventData{ old_url: old_url, new_url: new_url };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_hashchangeevent_get_oldurl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_hashchangeevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HashChangeEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.old_url);
}

@c fn qjs_hashchangeevent_get_newurl(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_hashchangeevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HashChangeEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.new_url);
}

// ---------------------------------------------------------------------------
// 3. PopStateEvent
// ---------------------------------------------------------------------------

struct PopStateEventData {
    state: JSValue,
    has_ua_visual_transition: bool,
}

@c fn qjs_popstateevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_popstateevent_class_id)) {
        const data = unsafe { @as(*PopStateEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.state);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_popstateevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_popstateevent_class_id)) {
        const data = unsafe { @as(*PopStateEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.state, mark_func);
    }
}

@c fn qjs_popstateevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'PopStateEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_popstateevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    let ok = true;
    const state = readPropOrNull(ctx, opts, "state", &ok);
    const has_ua = readPropBool(ctx, opts, "hasUAVisualTransition", &ok);
    if (!ok) {
        JS_FreeValue(ctx, state);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { std.heap.c_allocator.create(PopStateEventData) } catch {
        JS_FreeValue(ctx, state);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = PopStateEventData{ state: state, has_ua_visual_transition: has_ua };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_popstateevent_get_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_popstateevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*PopStateEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.state);
}

@c fn qjs_popstateevent_get_hasua(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_popstateevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*PopStateEventData, @ptrCast(ptr.?)) };
    return jsBool(data.has_ua_visual_transition);
}

// ---------------------------------------------------------------------------
// 4. PageTransitionEvent
// ---------------------------------------------------------------------------

struct PageTransitionEventData {
    persisted: bool,
}

@c fn qjs_pagetransitionevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_pagetransitionevent_class_id)) {
        const data = unsafe { @as(*PageTransitionEventData, @ptrCast(ptr)) };
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_pagetransitionevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'PageTransitionEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_pagetransitionevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    let ok = true;
    const persisted = readPropBool(ctx, opts, "persisted", &ok);
    if (!ok) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { std.heap.c_allocator.create(PageTransitionEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = PageTransitionEventData{ persisted: persisted };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_pagetransitionevent_get_persisted(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_pagetransitionevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*PageTransitionEventData, @ptrCast(ptr.?)) };
    return jsBool(data.persisted);
}

// ---------------------------------------------------------------------------
// 5. TransitionEvent
// ---------------------------------------------------------------------------

struct TransitionEventData {
    property_name: []u8,
    elapsed_time: f64,
    pseudo_element: []u8,
}

@c fn qjs_transitionevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_transitionevent_class_id)) {
        const data = unsafe { @as(*TransitionEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSlice(alloc, data.property_name);
        freeSlice(alloc, data.pseudo_element);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_transitionevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TransitionEvent': Please use the 'new' operator.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TransitionEvent': 1 argument required, but only 0 present.");
    }
    let opts = jsUndefined();
    if (argc >= 2) {
        const raw = unsafe { argv[1] };
        if (!jsIsUndefined(raw) && !jsIsNull(raw)) {
            if (raw.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to construct 'TransitionEvent': parameter 2 ('eventInitDict') is not an object.");
            }
            opts = raw;
        }
    }

    let ok = true;
    let has_et = false;
    let et: f64 = 0.0;
    readPropNullableDouble(ctx, opts, "elapsedTime", &has_et, &et, &ok);
    if (!ok) return jsException();

    const obj = createSubclassInstance(ctx, g_transitionevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const alloc = std.heap.c_allocator;
    const prop_name = readPropStringOrEmpty(ctx, opts, "propertyName", alloc, &ok);
    const pseudo_el = readPropStringOrEmpty(ctx, opts, "pseudoElement", alloc, &ok);
    if (!ok) {
        freeSlice(alloc, prop_name);
        freeSlice(alloc, pseudo_el);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { alloc.create(TransitionEventData) } catch {
        freeSlice(alloc, prop_name);
        freeSlice(alloc, pseudo_el);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = TransitionEventData{
        property_name: prop_name,
        elapsed_time: if (has_et) et else 0.0,
        pseudo_element: pseudo_el,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_transitionevent_get_propertyname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_transitionevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TransitionEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.property_name);
}

@c fn qjs_transitionevent_get_elapsedtime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_transitionevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TransitionEventData, @ptrCast(ptr.?)) };
    return jsFloat(data.elapsed_time);
}

@c fn qjs_transitionevent_get_pseudoelement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_transitionevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TransitionEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.pseudo_element);
}

// ---------------------------------------------------------------------------
// 6. AnimationEvent
// ---------------------------------------------------------------------------

struct AnimationEventData {
    animation_name: []u8,
    elapsed_time: f64,
    pseudo_element: []u8,
}

@c fn qjs_animationevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_animationevent_class_id)) {
        const data = unsafe { @as(*AnimationEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSlice(alloc, data.animation_name);
        freeSlice(alloc, data.pseudo_element);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_animationevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'AnimationEvent': Please use the 'new' operator.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'AnimationEvent': 1 argument required, but only 0 present.");
    }
    let opts = jsUndefined();
    if (argc >= 2) {
        const raw = unsafe { argv[1] };
        if (!jsIsUndefined(raw) && !jsIsNull(raw)) {
            if (raw.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to construct 'AnimationEvent': parameter 2 ('eventInitDict') is not an object.");
            }
            opts = raw;
        }
    }

    let ok = true;
    let has_et = false;
    let et: f64 = 0.0;
    readPropNullableDouble(ctx, opts, "elapsedTime", &has_et, &et, &ok);
    if (!ok) return jsException();

    const obj = createSubclassInstance(ctx, g_animationevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const alloc = std.heap.c_allocator;
    const anim_name = readPropStringOrEmpty(ctx, opts, "animationName", alloc, &ok);
    const pseudo_el = readPropStringOrEmpty(ctx, opts, "pseudoElement", alloc, &ok);
    if (!ok) {
        freeSlice(alloc, anim_name);
        freeSlice(alloc, pseudo_el);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { alloc.create(AnimationEventData) } catch {
        freeSlice(alloc, anim_name);
        freeSlice(alloc, pseudo_el);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = AnimationEventData{
        animation_name: anim_name,
        elapsed_time: if (has_et) et else 0.0,
        pseudo_element: pseudo_el,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_animationevent_get_animationname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animationevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AnimationEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.animation_name);
}

@c fn qjs_animationevent_get_elapsedtime(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animationevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AnimationEventData, @ptrCast(ptr.?)) };
    return jsFloat(data.elapsed_time);
}

@c fn qjs_animationevent_get_pseudoelement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_animationevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*AnimationEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.pseudo_element);
}

// ---------------------------------------------------------------------------
// 7. BeforeUnloadEvent
// ---------------------------------------------------------------------------

struct BeforeUnloadEventData {
    return_value: []u8,
}

@c fn qjs_beforeunloadevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_beforeunloadevent_class_id)) {
        const data = unsafe { @as(*BeforeUnloadEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSlice(alloc, data.return_value);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_beforeunloadevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'BeforeUnloadEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_beforeunloadevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;
    const rv = readPropTypeofStringOrEmpty(ctx, opts, "returnValue", alloc, &ok);
    if (!ok) {
        freeSlice(alloc, rv);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { alloc.create(BeforeUnloadEventData) } catch {
        freeSlice(alloc, rv);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = BeforeUnloadEventData{ return_value: rv };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_beforeunloadevent_get_returnvalue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_beforeunloadevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BeforeUnloadEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.return_value);
}

@c fn qjs_beforeunloadevent_set_returnvalue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_beforeunloadevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*BeforeUnloadEventData, @ptrCast(ptr.?)) };
    const alloc = std.heap.c_allocator;
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let new_rv: []u8 = "";
    if (!jsIsUndefined(val) && !jsIsNull(val)) {
        let ok = true;
        new_rv = dupeJsValueToString(ctx, val, alloc, &ok);
        if (!ok) return jsException();
    }
    freeSlice(alloc, data.return_value);
    data.return_value = new_rv;
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 8. PromiseRejectionEvent
// ---------------------------------------------------------------------------

struct PromiseRejectionEventData {
    promise: JSValue,
    reason: JSValue,
}

@c fn qjs_promiserejectionevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_promiserejectionevent_class_id)) {
        const data = unsafe { @as(*PromiseRejectionEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.promise);
        JS_FreeValueRT(rt, data.reason);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_promiserejectionevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_promiserejectionevent_class_id)) {
        const data = unsafe { @as(*PromiseRejectionEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.promise, mark_func);
        JS_MarkValue(rt, data.reason, mark_func);
    }
}

@c fn qjs_promiserejectionevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'PromiseRejectionEvent': Please use the 'new' operator.");
    }
    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const promise = if (opts.tag == JS_TAG_OBJECT) unsafe { JS_GetPropertyStr(ctx, opts, "promise") } else jsUndefined();
    if (jsIsException(promise)) return jsException();
    if (promise.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, promise);
        return webidlThrowTypeError(ctx, "Failed to construct 'PromiseRejectionEvent': the init dictionary needs a promise object.");
    }

    const obj = createSubclassInstance(ctx, g_promiserejectionevent_class_id, new_target);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, promise);
        return jsException();
    }
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, promise);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const reason = unsafe { JS_GetPropertyStr(ctx, opts, "reason") };
    if (jsIsException(reason)) {
        JS_FreeValue(ctx, promise);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { std.heap.c_allocator.create(PromiseRejectionEventData) } catch {
        JS_FreeValue(ctx, promise);
        JS_FreeValue(ctx, reason);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = PromiseRejectionEventData{ promise: promise, reason: reason };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_promiserejectionevent_get_promise(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_promiserejectionevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*PromiseRejectionEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.promise);
}

@c fn qjs_promiserejectionevent_get_reason(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_promiserejectionevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*PromiseRejectionEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.reason);
}

// ---------------------------------------------------------------------------
// 9. SubmitEvent
// ---------------------------------------------------------------------------

struct SubmitEventData {
    submitter: JSValue,
    agent_invoked: bool,
    respond_with_promise: JSValue,
    has_respond_with: bool,
}

@c fn qjs_submitevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_submitevent_class_id)) {
        const data = unsafe { @as(*SubmitEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.submitter);
        JS_FreeValueRT(rt, data.respond_with_promise);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_submitevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_submitevent_class_id)) {
        const data = unsafe { @as(*SubmitEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.submitter, mark_func);
        JS_MarkValue(rt, data.respond_with_promise, mark_func);
    }
}

@c fn qjs_submitevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'SubmitEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_submitevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    let ok = true;
    const submitter = readPropOrNull(ctx, opts, "submitter", &ok);
    if (!ok) {
        JS_FreeValue(ctx, submitter);
        JS_FreeValue(ctx, obj);
        return jsException();
    }
    let agent_invoked = false;
    if (opts.tag == JS_TAG_OBJECT) {
        const ai = unsafe { JS_GetPropertyStr(ctx, opts, "agentInvoked") };
        if (!jsIsException(ai)) {
            agent_invoked = jsToBool(ctx, ai);
            JS_FreeValue(ctx, ai);
        } else {
            * = JS_GetException(ctx);
        }
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { std.heap.c_allocator.create(SubmitEventData) } catch {
        JS_FreeValue(ctx, submitter);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = SubmitEventData{
        submitter: submitter,
        agent_invoked: agent_invoked,
        respond_with_promise: jsUndefined(),
        has_respond_with: false,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_submitevent_get_submitter(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_submitevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SubmitEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.submitter);
}

@c fn qjs_submitevent_get_agent_invoked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_submitevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SubmitEventData, @ptrCast(ptr.?)) };
    return jsBool(data.agent_invoked);
}

@c fn qjs_submitevent_respond_with(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_submitevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SubmitEventData, @ptrCast(ptr.?)) };
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'respondWith' on 'SubmitEvent': 1 argument required, but only 0 present.");
    }
    if (!data.agent_invoked) {
        return webidlThrowDOMException(ctx, "Failed to execute 'respondWith' on 'SubmitEvent': event was not agent-invoked.", "InvalidStateError");
    }
    const val = unsafe { argv[0] };
    JS_FreeValue(ctx, data.respond_with_promise);
    data.respond_with_promise = JS_DupValue(ctx, val);
    data.has_respond_with = true;
    unsafe {
        * = JS_SetPropertyStr(ctx, this_val, "_capsurf_hasRespondWith", jsBool(true));
        * = JS_SetPropertyStr(ctx, this_val, "_capsurf_respondWithPromise", JS_DupValue(ctx, val));
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 10. FormDataEvent
// ---------------------------------------------------------------------------

struct FormDataEventData {
    form_data: JSValue,
}

@c fn qjs_formdataevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_formdataevent_class_id)) {
        const data = unsafe { @as(*FormDataEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.form_data);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_formdataevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_formdataevent_class_id)) {
        const data = unsafe { @as(*FormDataEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.form_data, mark_func);
    }
}

fn isInstanceOfGlobalCtor(ctx: *JSContext, val: JSValue, ctor_name: [*c]const u8): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (jsIsUndefined(ctor) || jsIsException(ctor)) return false;
    const proto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    if (jsIsUndefined(proto) || jsIsException(proto)) return false;
    const is_proto = unsafe { JS_GetPropertyStr(ctx, proto, "isPrototypeOf") };
    defer JS_FreeValue(ctx, is_proto);
    if (!JS_IsFunction(ctx, is_proto)) return false;
    let args: [1]JSValue = [val];
    const res = JS_Call(ctx, is_proto, proto, 1, unsafe { @ptrCast(&args) });
    if (jsIsException(res)) {
        JS_FreeValue(ctx, res);
        return false;
    }
    const matched = jsToBool(ctx, res);
    JS_FreeValue(ctx, res);
    return matched;
}

@c fn qjs_formdataevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'FormDataEvent': Please use the 'new' operator.");
    }
    if (argc < 2 || unsafe { argv[1] }.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to construct 'FormDataEvent': Failed to read the 'formData' property from 'FormDataEventInit': Required member is undefined or not a FormData.");
    }
    const opts = unsafe { argv[1] };
    const form_data = unsafe { JS_GetPropertyStr(ctx, opts, "formData") };
    if (jsIsException(form_data)) return jsException();
    if (!isInstanceOfGlobalCtor(ctx, form_data, "FormData")) {
        JS_FreeValue(ctx, form_data);
        return webidlThrowTypeError(ctx, "Failed to construct 'FormDataEvent': Failed to read the 'formData' property from 'FormDataEventInit': Required member is undefined or not a FormData.");
    }

    const obj = createSubclassInstance(ctx, g_formdataevent_class_id, new_target);
    if (jsIsException(obj)) {
        JS_FreeValue(ctx, form_data);
        return jsException();
    }
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, form_data);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { std.heap.c_allocator.create(FormDataEventData) } catch {
        JS_FreeValue(ctx, form_data);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = FormDataEventData{ form_data: form_data };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_formdataevent_get_formdata(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_formdataevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*FormDataEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.form_data);
}

// ---------------------------------------------------------------------------
// 11. StorageEvent
// ---------------------------------------------------------------------------

struct StorageEventData {
    key: ([]u8)?,
    old_value: ([]u8)?,
    new_value: ([]u8)?,
    url: []u8,
    storage_area: JSValue,
}

@c fn qjs_storageevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_storageevent_class_id)) {
        const data = unsafe { @as(*StorageEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeOptSlice(alloc, data.key);
        freeOptSlice(alloc, data.old_value);
        freeOptSlice(alloc, data.new_value);
        freeSlice(alloc, data.url);
        JS_FreeValueRT(rt, data.storage_area);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_storageevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_storageevent_class_id)) {
        const data = unsafe { @as(*StorageEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.storage_area, mark_func);
    }
}

@c fn qjs_storageevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'StorageEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_storageevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;
    const key = readPropNullableString(ctx, opts, "key", alloc, &ok);
    const old_val = readPropNullableString(ctx, opts, "oldValue", alloc, &ok);
    const new_val = readPropNullableString(ctx, opts, "newValue", alloc, &ok);
    const url = readPropUSVStringOrEmpty(ctx, opts, "url", alloc, &ok);
    const area = readPropOrNull(ctx, opts, "storageArea", &ok);
    if (!ok) {
        freeOptSlice(alloc, key);
        freeOptSlice(alloc, old_val);
        freeOptSlice(alloc, new_val);
        freeSlice(alloc, url);
        JS_FreeValue(ctx, area);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { alloc.create(StorageEventData) } catch {
        freeOptSlice(alloc, key);
        freeOptSlice(alloc, old_val);
        freeOptSlice(alloc, new_val);
        freeSlice(alloc, url);
        JS_FreeValue(ctx, area);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = StorageEventData{
        key: key,
        old_value: old_val,
        new_value: new_val,
        url: url,
        storage_area: area,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_storageevent_get_key(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_storageevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*StorageEventData, @ptrCast(ptr.?)) };
    if (k := data.key) return newJsStr(ctx, k);
    return jsNull();
}

@c fn qjs_storageevent_get_oldvalue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_storageevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*StorageEventData, @ptrCast(ptr.?)) };
    if (v := data.old_value) return newJsStr(ctx, v);
    return jsNull();
}

@c fn qjs_storageevent_get_newvalue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_storageevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*StorageEventData, @ptrCast(ptr.?)) };
    if (v := data.new_value) return newJsStr(ctx, v);
    return jsNull();
}

@c fn qjs_storageevent_get_url(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_storageevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*StorageEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.url);
}

@c fn qjs_storageevent_get_storagearea(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_storageevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*StorageEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.storage_area);
}

@c fn qjs_storageevent_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_storageevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*StorageEventData, @ptrCast(ptr.?)) };
    if (!callThisInitEvent(ctx, this_val, argc, argv)) return jsException();

    const alloc = std.heap.c_allocator;
    let ok = true;
    let key: ([]u8)? = null;
    if (argc >= 4) {
        const v3 = unsafe { argv[3] };
        if (!jsIsUndefined(v3) && !jsIsNull(v3)) key = dupeJsValueToString(ctx, v3, alloc, &ok);
    }
    let old_val: ([]u8)? = null;
    if (argc >= 5 && ok) {
        const v4 = unsafe { argv[4] };
        if (!jsIsUndefined(v4) && !jsIsNull(v4)) old_val = dupeJsValueToString(ctx, v4, alloc, &ok);
    }
    let new_val: ([]u8)? = null;
    if (argc >= 6 && ok) {
        const v5 = unsafe { argv[5] };
        if (!jsIsUndefined(v5) && !jsIsNull(v5)) new_val = dupeJsValueToString(ctx, v5, alloc, &ok);
    }
    let url: []u8 = "";
    if (argc >= 7 && ok) {
        const v6 = unsafe { argv[6] };
        if (!jsIsUndefined(v6)) url = dupeJsValueToUSVString(ctx, v6, alloc, &ok);
    }
    if (!ok) {
        freeOptSlice(alloc, key);
        freeOptSlice(alloc, old_val);
        freeOptSlice(alloc, new_val);
        freeSlice(alloc, url);
        return jsException();
    }

    let area = jsNull();
    if (argc >= 8) {
        const v7 = unsafe { argv[7] };
        if (!jsIsUndefined(v7) && !jsIsNull(v7)) area = JS_DupValue(ctx, v7);
    }

    freeOptSlice(alloc, data.key);
    freeOptSlice(alloc, data.old_value);
    freeOptSlice(alloc, data.new_value);
    freeSlice(alloc, data.url);
    JS_FreeValue(ctx, data.storage_area);

    data.key = key;
    data.old_value = old_val;
    data.new_value = new_val;
    data.url = url;
    data.storage_area = area;
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 12. MessageEvent
// ---------------------------------------------------------------------------

struct MessageEventData {
    data: JSValue,
    origin: []u8,
    last_event_id: []u8,
    source: JSValue,
    ports: JSValue,
    user_activation: JSValue,
}

@c fn qjs_messageevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_messageevent_class_id)) {
        const d = unsafe { @as(*MessageEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, d.data);
        freeSlice(alloc, d.origin);
        freeSlice(alloc, d.last_event_id);
        JS_FreeValueRT(rt, d.source);
        JS_FreeValueRT(rt, d.ports);
        JS_FreeValueRT(rt, d.user_activation);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(d); }
    }
}

@c fn qjs_messageevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_messageevent_class_id)) {
        const d = unsafe { @as(*MessageEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.data, mark_func);
        JS_MarkValue(rt, d.source, mark_func);
        JS_MarkValue(rt, d.ports, mark_func);
        JS_MarkValue(rt, d.user_activation, mark_func);
    }
}

fn freezeArray(ctx: *JSContext, arr: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    if (jsIsUndefined(obj_ctor) || jsIsException(obj_ctor)) return arr;
    const freeze_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "freeze") };
    defer JS_FreeValue(ctx, freeze_fn);
    if (!JS_IsFunction(ctx, freeze_fn)) return arr;
    let args: [1]JSValue = [arr];
    const frozen = JS_Call(ctx, freeze_fn, obj_ctor, 1, unsafe { @ptrCast(&args) });
    JS_FreeValue(ctx, arr);
    return frozen;
}

fn normalizeMessageEventPorts(ctx: *JSContext, ports_val: JSValue): JSValue {
    if (jsIsUndefined(ports_val)) {
        return freezeArray(ctx, JS_NewArray(ctx));
    }
    if (jsIsNull(ports_val) || ports_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Failed to convert value to 'sequence<MessagePort>'.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, iter_sym);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Array") };
    defer JS_FreeValue(ctx, arr_ctor);
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    defer JS_FreeValue(ctx, from_fn);

    // Check typeof ports[Symbol.iterator] === "function"
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const reflect_obj = unsafe { JS_GetPropertyStr(ctx, global, "Reflect") };
    defer JS_FreeValue(ctx, reflect_obj);
    if (!jsIsUndefined(reflect_obj) && !jsIsException(reflect_obj)) {
        const get_fn = unsafe { JS_GetPropertyStr(ctx, reflect_obj, "get") };
        defer JS_FreeValue(ctx, get_fn);
        if (JS_IsFunction(ctx, get_fn)) {
            let get_args: [2]JSValue = [ports_val, iter_sym];
            const iter_fn = JS_Call(ctx, get_fn, reflect_obj, 2, unsafe { @ptrCast(&get_args) });
            if (jsIsException(iter_fn)) return jsException();
            const is_fn = JS_IsFunction(ctx, iter_fn);
            JS_FreeValue(ctx, iter_fn);
            if (!is_fn) {
                return webidlThrowTypeError(ctx, "Failed to convert value to 'sequence<MessagePort>'.");
            }
        }
    }

    if (!JS_IsFunction(ctx, from_fn)) {
        return freezeArray(ctx, JS_NewArray(ctx));
    }
    let args: [1]JSValue = [ports_val];
    const arr = JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&args) });
    if (jsIsException(arr)) return jsException();
    return freezeArray(ctx, arr);
}

@c fn qjs_messageevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'MessageEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_messageevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;

    const preserve_undef = readPropBool(ctx, opts, "_preserveUndefinedData", &ok);
    let msg_data = jsNull();
    if (ok && opts.tag == JS_TAG_OBJECT) {
        const raw_data = unsafe { JS_GetPropertyStr(ctx, opts, "data") };
        if (jsIsException(raw_data)) {
            ok = false;
        } else if (preserve_undef || !jsIsUndefined(raw_data)) {
            msg_data = raw_data;
        } else {
            JS_FreeValue(ctx, raw_data);
        }
    }

    const origin = readPropStringOrEmpty(ctx, opts, "origin", alloc, &ok);
    const last_id = readPropStringOrEmpty(ctx, opts, "lastEventId", alloc, &ok);
    const source = readPropOrNull(ctx, opts, "source", &ok);
    const user_act = readPropOrNull(ctx, opts, "userActivation", &ok);

    let ports_raw = jsUndefined();
    if (ok && opts.tag == JS_TAG_OBJECT) {
        ports_raw = unsafe { JS_GetPropertyStr(ctx, opts, "ports") };
        if (jsIsException(ports_raw)) ok = false;
    }
    let ports = jsUndefined();
    if (ok) {
        ports = normalizeMessageEventPorts(ctx, ports_raw);
        if (jsIsException(ports)) ok = false;
    }
    JS_FreeValue(ctx, ports_raw);

    if (!ok) {
        JS_FreeValue(ctx, msg_data);
        freeSlice(alloc, origin);
        freeSlice(alloc, last_id);
        JS_FreeValue(ctx, source);
        JS_FreeValue(ctx, user_act);
        JS_FreeValue(ctx, ports);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let d = unsafe { alloc.create(MessageEventData) } catch {
        JS_FreeValue(ctx, msg_data);
        freeSlice(alloc, origin);
        freeSlice(alloc, last_id);
        JS_FreeValue(ctx, source);
        JS_FreeValue(ctx, user_act);
        JS_FreeValue(ctx, ports);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    d.* = MessageEventData{
        data: msg_data,
        origin: origin,
        last_event_id: last_id,
        source: source,
        ports: ports,
        user_activation: user_act,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(d)) };
    return obj;
}

@c fn qjs_messageevent_get_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MessageEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.data);
}

@c fn qjs_messageevent_get_origin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MessageEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.origin);
}

@c fn qjs_messageevent_get_lasteventid(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MessageEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, d.last_event_id);
}

@c fn qjs_messageevent_get_source(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MessageEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.source);
}

@c fn qjs_messageevent_get_ports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MessageEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.ports);
}

@c fn qjs_messageevent_get_useractivation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_messageevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MessageEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, d.user_activation);
}

@c fn qjs_messageevent_init(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'initMessageEvent' on 'MessageEvent': 1 argument required, but only 0 present.");
    }
    const ptr = webidlCheckBrand(ctx, this_val, g_messageevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*MessageEventData, @ptrCast(ptr.?)) };
    if (!callThisInitEvent(ctx, this_val, argc, argv)) return jsException();

    const alloc = std.heap.c_allocator;
    let ok = true;

    let msg_data = jsNull();
    if (argc >= 4) {
        const v3 = unsafe { argv[3] };
        if (!jsIsUndefined(v3)) msg_data = JS_DupValue(ctx, v3);
    }
    let origin: []u8 = "";
    if (argc >= 5) {
        const v4 = unsafe { argv[4] };
        if (!jsIsUndefined(v4)) origin = dupeJsValueToString(ctx, v4, alloc, &ok);
    }
    let last_id: []u8 = "";
    if (argc >= 6 && ok) {
        const v5 = unsafe { argv[5] };
        if (!jsIsUndefined(v5)) last_id = dupeJsValueToString(ctx, v5, alloc, &ok);
    }
    let source = jsNull();
    if (argc >= 7 && ok) {
        const v6 = unsafe { argv[6] };
        if (!jsIsUndefined(v6) && !jsIsNull(v6)) source = JS_DupValue(ctx, v6);
    }
    let ports = jsUndefined();
    if (ok) {
        if (argc >= 8) {
            ports = normalizeMessageEventPorts(ctx, unsafe { argv[7] });
        } else {
            ports = freezeArray(ctx, JS_NewArray(ctx));
        }
        if (jsIsException(ports)) ok = false;
    }

    if (!ok) {
        JS_FreeValue(ctx, msg_data);
        freeSlice(alloc, origin);
        freeSlice(alloc, last_id);
        JS_FreeValue(ctx, source);
        JS_FreeValue(ctx, ports);
        return jsException();
    }

    JS_FreeValue(ctx, d.data);
    freeSlice(alloc, d.origin);
    freeSlice(alloc, d.last_event_id);
    JS_FreeValue(ctx, d.source);
    JS_FreeValue(ctx, d.ports);

    d.data = msg_data;
    d.origin = origin;
    d.last_event_id = last_id;
    d.source = source;
    d.ports = ports;
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 13. GamepadEvent
// ---------------------------------------------------------------------------

struct GamepadEventData {
    gamepad: JSValue,
}

@c fn qjs_gamepadevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_gamepadevent_class_id)) {
        const data = unsafe { @as(*GamepadEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.gamepad);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_gamepadevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_gamepadevent_class_id)) {
        const data = unsafe { @as(*GamepadEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.gamepad, mark_func);
    }
}

@c fn qjs_gamepadevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'GamepadEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_gamepadevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    let ok = true;
    const gamepad = readPropOrNull(ctx, opts, "gamepad", &ok);
    if (!ok) {
        JS_FreeValue(ctx, gamepad);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { std.heap.c_allocator.create(GamepadEventData) } catch {
        JS_FreeValue(ctx, gamepad);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = GamepadEventData{ gamepad: gamepad };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_gamepadevent_get_gamepad(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_gamepadevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*GamepadEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.gamepad);
}

// ---------------------------------------------------------------------------
// 14. ClipboardEvent
// ---------------------------------------------------------------------------

struct ClipboardEventData {
    clipboard_data: JSValue,
}

@c fn qjs_clipboardevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_clipboardevent_class_id)) {
        const data = unsafe { @as(*ClipboardEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.clipboard_data);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_clipboardevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_clipboardevent_class_id)) {
        const data = unsafe { @as(*ClipboardEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.clipboard_data, mark_func);
    }
}

@c fn qjs_clipboardevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'ClipboardEvent': Please use the 'new' operator.");
    }
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'ClipboardEvent': 1 argument required, but only 0 present.");
    }
    const obj = createSubclassInstance(ctx, g_clipboardevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    let ok = true;
    const cdata = readPropOrNull(ctx, opts, "clipboardData", &ok);
    if (!ok) {
        JS_FreeValue(ctx, cdata);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { std.heap.c_allocator.create(ClipboardEventData) } catch {
        JS_FreeValue(ctx, cdata);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = ClipboardEventData{ clipboard_data: cdata };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_clipboardevent_get_clipboarddata(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_clipboardevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ClipboardEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.clipboard_data);
}

// ---------------------------------------------------------------------------
// 15. SecurityPolicyViolationEvent
// ---------------------------------------------------------------------------

struct SpvEventData {
    document_uri: []u8,
    referrer: []u8,
    blocked_uri: []u8,
    violated_directive: []u8,
    effective_directive: []u8,
    original_policy: []u8,
    source_file: []u8,
    sample: []u8,
    disposition: []u8,
    status_code: u16,
    line_number: u32,
    column_number: u32,
}

@c fn qjs_spvevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_spvevent_class_id)) {
        const data = unsafe { @as(*SpvEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSlice(alloc, data.document_uri);
        freeSlice(alloc, data.referrer);
        freeSlice(alloc, data.blocked_uri);
        freeSlice(alloc, data.violated_directive);
        freeSlice(alloc, data.effective_directive);
        freeSlice(alloc, data.original_policy);
        freeSlice(alloc, data.source_file);
        freeSlice(alloc, data.sample);
        freeSlice(alloc, data.disposition);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

fn readPropUint32(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, ok: *bool): u32 {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) return 0;
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        return 0;
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val)) return 0;
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) {
        ok.* = false;
        return 0;
    }
    if (!std.math.isFinite(d)) return 0;
    const i: i64 = @intFromFloat(d);
    return @truncate(@as(u64, @bitCast(i)));
}

@c fn qjs_spvevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'SecurityPolicyViolationEvent': Please use the 'new' operator.");
    }
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'SecurityPolicyViolationEvent': 1 argument required, but only 0 present.");
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;

    let disp_slice: []u8 = "";
    if (opts.tag == JS_TAG_OBJECT) {
        const dval = unsafe { JS_GetPropertyStr(ctx, opts, "disposition") };
        if (jsIsException(dval)) return jsException();
        defer JS_FreeValue(ctx, dval);
        if (!jsIsUndefined(dval)) {
            disp_slice = dupeJsValueToString(ctx, dval, alloc, &ok);
            if (!ok) return jsException();
        }
    }
    if (disp_slice.len == 0) {
        disp_slice = unsafe { alloc.dupe(u8, "enforce") } catch return jsException();
    }
    if (!std.mem.eql(u8, disp_slice, "enforce") && !std.mem.eql(u8, disp_slice, "report")) {
        freeSlice(alloc, disp_slice);
        return webidlThrowTypeError(ctx, "Failed to construct 'SecurityPolicyViolationEvent': Invalid enum value for SecurityPolicyViolationEventDisposition.");
    }

    const obj = createSubclassInstance(ctx, g_spvevent_class_id, new_target);
    if (jsIsException(obj)) {
        freeSlice(alloc, disp_slice);
        return jsException();
    }

    // SecurityPolicyViolationEvent passes { bubbles: true, cancelable: false, composed: true } to Event
    const base_opts = JS_NewObject(ctx);
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, base_opts, "bubbles", jsBool(true), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, base_opts, "cancelable", jsBool(false), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, base_opts, "composed", jsBool(true), JS_PROP_C_W_E);
    }
    let base_args: [2]JSValue = [unsafe { argv[0] }, base_opts];
    const base_ok = callBaseEventCtor(ctx, obj, 2, unsafe { @ptrCast(&base_args) });
    JS_FreeValue(ctx, base_opts);
    if (!base_ok) {
        freeSlice(alloc, disp_slice);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const doc_uri = readPropStringOrEmpty(ctx, opts, "documentURI", alloc, &ok);
    const referrer = readPropStringOrEmpty(ctx, opts, "referrer", alloc, &ok);
    const blocked_uri = readPropStringOrEmpty(ctx, opts, "blockedURI", alloc, &ok);
    const violated_dir = readPropStringOrEmpty(ctx, opts, "violatedDirective", alloc, &ok);
    const effective_dir = readPropStringOrEmpty(ctx, opts, "effectiveDirective", alloc, &ok);
    const orig_policy = readPropStringOrEmpty(ctx, opts, "originalPolicy", alloc, &ok);
    const source_file = readPropStringOrEmpty(ctx, opts, "sourceFile", alloc, &ok);
    const sample = readPropStringOrEmpty(ctx, opts, "sample", alloc, &ok);
    const status_code_u32 = readPropUint32(ctx, opts, "statusCode", &ok);
    const line_num = readPropUint32(ctx, opts, "lineNumber", &ok);
    const col_num = readPropUint32(ctx, opts, "columnNumber", &ok);

    if (!ok) {
        freeSlice(alloc, doc_uri);
        freeSlice(alloc, referrer);
        freeSlice(alloc, blocked_uri);
        freeSlice(alloc, violated_dir);
        freeSlice(alloc, effective_dir);
        freeSlice(alloc, orig_policy);
        freeSlice(alloc, source_file);
        freeSlice(alloc, sample);
        freeSlice(alloc, disp_slice);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { alloc.create(SpvEventData) } catch {
        freeSlice(alloc, doc_uri);
        freeSlice(alloc, referrer);
        freeSlice(alloc, blocked_uri);
        freeSlice(alloc, violated_dir);
        freeSlice(alloc, effective_dir);
        freeSlice(alloc, orig_policy);
        freeSlice(alloc, source_file);
        freeSlice(alloc, sample);
        freeSlice(alloc, disp_slice);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = SpvEventData{
        document_uri: doc_uri,
        referrer: referrer,
        blocked_uri: blocked_uri,
        violated_directive: violated_dir,
        effective_directive: effective_dir,
        original_policy: orig_policy,
        source_file: source_file,
        sample: sample,
        disposition: disp_slice,
        status_code: @as(u16, @truncate(status_code_u32 & 0xFFFF)),
        line_number: line_num,
        column_number: col_num,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_spvevent_get_documenturi(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return newJsStr(ctx, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.document_uri);
}

@c fn qjs_spvevent_get_referrer(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return newJsStr(ctx, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.referrer);
}

@c fn qjs_spvevent_get_blockeduri(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return newJsStr(ctx, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.blocked_uri);
}

@c fn qjs_spvevent_get_violateddirective(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return newJsStr(ctx, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.violated_directive);
}

@c fn qjs_spvevent_get_effectivedirective(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return newJsStr(ctx, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.effective_directive);
}

@c fn qjs_spvevent_get_originalpolicy(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return newJsStr(ctx, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.original_policy);
}

@c fn qjs_spvevent_get_sourcefile(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return newJsStr(ctx, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.source_file);
}

@c fn qjs_spvevent_get_sample(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return newJsStr(ctx, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.sample);
}

@c fn qjs_spvevent_get_disposition(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return newJsStr(ctx, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.disposition);
}

@c fn qjs_spvevent_get_statuscode(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return jsInt(@as(i32, unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.status_code));
}

@c fn qjs_spvevent_get_linenumber(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return jsFloat(@as(f64, @floatFromInt(unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.line_number)));
}

@c fn qjs_spvevent_get_columnnumber(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_spvevent_class_id);
    if (ptr == null) return jsException();
    return jsFloat(@as(f64, @floatFromInt(unsafe { @as(*SpvEventData, @ptrCast(ptr.?)) }.column_number)));
}

// ---------------------------------------------------------------------------
// 16. DeviceMotionEventAcceleration & 17. DeviceMotionEventRotationRate
// ---------------------------------------------------------------------------

struct DeviceAccelData {
    has_x: bool,
    x: f64,
    has_y: bool,
    y: f64,
    has_z: bool,
    z: f64,
}

@c fn qjs_accel_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_devicemotioneventaccel_class_id)) {
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(unsafe { @as(*DeviceAccelData, @ptrCast(ptr)) }); }
    }
}

@c fn qjs_accel_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_accel_get_x(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotioneventaccel_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceAccelData, @ptrCast(ptr.?)) };
    return if (d.has_x) jsFloat(d.x) else jsNull();
}

@c fn qjs_accel_get_y(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotioneventaccel_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceAccelData, @ptrCast(ptr.?)) };
    return if (d.has_y) jsFloat(d.y) else jsNull();
}

@c fn qjs_accel_get_z(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotioneventaccel_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceAccelData, @ptrCast(ptr.?)) };
    return if (d.has_z) jsFloat(d.z) else jsNull();
}

fn newDeviceAccel(ctx: *JSContext, init_val: JSValue, ok: *bool): JSValue {
    let has_x = false; let x: f64 = 0.0;
    let has_y = false; let y: f64 = 0.0;
    let has_z = false; let z: f64 = 0.0;
    readPropNullableDouble(ctx, init_val, "x", &has_x, &x, ok);
    readPropNullableDouble(ctx, init_val, "y", &has_y, &y, ok);
    readPropNullableDouble(ctx, init_val, "z", &has_z, &z, ok);
    if (!ok.*) return jsNull();

    const obj = JS_NewObjectClass(ctx, g_devicemotioneventaccel_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        ok.* = false;
        return jsNull();
    }
    // QuickJS opaque EventData; released in GC finalizer.
    let data = unsafe { std.heap.c_allocator.create(DeviceAccelData) } catch {
        JS_FreeValue(ctx, obj);
        ok.* = false;
        return jsNull();
    };
    data.* = DeviceAccelData{ has_x: has_x, x: x, has_y: has_y, y: y, has_z: has_z, z: z };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

struct DeviceRotData {
    has_alpha: bool,
    alpha: f64,
    has_beta: bool,
    beta: f64,
    has_gamma: bool,
    gamma: f64,
}

@c fn qjs_rot_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_devicemotioneventrot_class_id)) {
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(unsafe { @as(*DeviceRotData, @ptrCast(ptr)) }); }
    }
}

@c fn qjs_rot_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_rot_get_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotioneventrot_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceRotData, @ptrCast(ptr.?)) };
    return if (d.has_alpha) jsFloat(d.alpha) else jsNull();
}

@c fn qjs_rot_get_beta(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotioneventrot_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceRotData, @ptrCast(ptr.?)) };
    return if (d.has_beta) jsFloat(d.beta) else jsNull();
}

@c fn qjs_rot_get_gamma(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotioneventrot_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceRotData, @ptrCast(ptr.?)) };
    return if (d.has_gamma) jsFloat(d.gamma) else jsNull();
}

fn newDeviceRot(ctx: *JSContext, init_val: JSValue, ok: *bool): JSValue {
    let has_a = false; let a: f64 = 0.0;
    let has_b = false; let b: f64 = 0.0;
    let has_g = false; let g: f64 = 0.0;
    readPropNullableDouble(ctx, init_val, "alpha", &has_a, &a, ok);
    readPropNullableDouble(ctx, init_val, "beta", &has_b, &b, ok);
    readPropNullableDouble(ctx, init_val, "gamma", &has_g, &g, ok);
    if (!ok.*) return jsNull();

    const obj = JS_NewObjectClass(ctx, g_devicemotioneventrot_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) {
        ok.* = false;
        return jsNull();
    }
    // QuickJS opaque EventData; released in GC finalizer.
    let data = unsafe { std.heap.c_allocator.create(DeviceRotData) } catch {
        JS_FreeValue(ctx, obj);
        ok.* = false;
        return jsNull();
    };
    data.* = DeviceRotData{ has_alpha: has_a, alpha: a, has_beta: has_b, beta: b, has_gamma: has_g, gamma: g };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

// ---------------------------------------------------------------------------
// 18. DeviceMotionEvent
// ---------------------------------------------------------------------------

struct DeviceMotionEventData {
    acceleration: JSValue,
    acceleration_including_gravity: JSValue,
    rotation_rate: JSValue,
    interval: f64,
}

@c fn qjs_devicemotionevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_devicemotionevent_class_id)) {
        const d = unsafe { @as(*DeviceMotionEventData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, d.acceleration);
        JS_FreeValueRT(rt, d.acceleration_including_gravity);
        JS_FreeValueRT(rt, d.rotation_rate);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(d); }
    }
}

@c fn qjs_devicemotionevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_devicemotionevent_class_id)) {
        const d = unsafe { @as(*DeviceMotionEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, d.acceleration, mark_func);
        JS_MarkValue(rt, d.acceleration_including_gravity, mark_func);
        JS_MarkValue(rt, d.rotation_rate, mark_func);
    }
}

@c fn qjs_devicemotionevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DeviceMotionEvent': Please use the 'new' operator.");
    }
    if (argc == 0) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DeviceMotionEvent': 1 argument required, but only 0 present.");
    }
    const obj = createSubclassInstance(ctx, g_devicemotionevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    let ok = true;

    let accel = jsNull();
    if (opts.tag == JS_TAG_OBJECT) {
        const a_init = unsafe { JS_GetPropertyStr(ctx, opts, "acceleration") };
        if (jsIsException(a_init)) ok = false else if (!jsIsUndefined(a_init) && !jsIsNull(a_init)) {
            accel = newDeviceAccel(ctx, a_init, &ok);
        }
        JS_FreeValue(ctx, a_init);
    }

    let accel_g = jsNull();
    if (ok && opts.tag == JS_TAG_OBJECT) {
        const ag_init = unsafe { JS_GetPropertyStr(ctx, opts, "accelerationIncludingGravity") };
        if (jsIsException(ag_init)) ok = false else if (!jsIsUndefined(ag_init) && !jsIsNull(ag_init)) {
            accel_g = newDeviceAccel(ctx, ag_init, &ok);
        }
        JS_FreeValue(ctx, ag_init);
    }

    let rot = jsNull();
    if (ok && opts.tag == JS_TAG_OBJECT) {
        const r_init = unsafe { JS_GetPropertyStr(ctx, opts, "rotationRate") };
        if (jsIsException(r_init)) ok = false else if (!jsIsUndefined(r_init) && !jsIsNull(r_init)) {
            rot = newDeviceRot(ctx, r_init, &ok);
        }
        JS_FreeValue(ctx, r_init);
    }

    let interval: f64 = 0.0;
    if (ok && opts.tag == JS_TAG_OBJECT) {
        const iv = unsafe { JS_GetPropertyStr(ctx, opts, "interval") };
        if (jsIsException(iv)) {
            ok = false;
        } else {
            if (iv.tag == JS_TAG_INT || iv.tag == JS_TAG_FLOAT64) {
                * = JS_ToFloat64(ctx, &interval, iv);
            }
            JS_FreeValue(ctx, iv);
        }
    }

    if (!ok) {
        JS_FreeValue(ctx, accel);
        JS_FreeValue(ctx, accel_g);
        JS_FreeValue(ctx, rot);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { std.heap.c_allocator.create(DeviceMotionEventData) } catch {
        JS_FreeValue(ctx, accel);
        JS_FreeValue(ctx, accel_g);
        JS_FreeValue(ctx, rot);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = DeviceMotionEventData{
        acceleration: accel,
        acceleration_including_gravity: accel_g,
        rotation_rate: rot,
        interval: interval,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_devicemotionevent_get_accel(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotionevent_class_id);
    if (ptr == null) return jsException();
    return JS_DupValue(ctx, unsafe { @as(*DeviceMotionEventData, @ptrCast(ptr.?)) }.acceleration);
}

@c fn qjs_devicemotionevent_get_accel_g(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotionevent_class_id);
    if (ptr == null) return jsException();
    return JS_DupValue(ctx, unsafe { @as(*DeviceMotionEventData, @ptrCast(ptr.?)) }.acceleration_including_gravity);
}

@c fn qjs_devicemotionevent_get_rot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotionevent_class_id);
    if (ptr == null) return jsException();
    return JS_DupValue(ctx, unsafe { @as(*DeviceMotionEventData, @ptrCast(ptr.?)) }.rotation_rate);
}

@c fn qjs_devicemotionevent_get_interval(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_devicemotionevent_class_id);
    if (ptr == null) return jsException();
    return jsFloat(unsafe { @as(*DeviceMotionEventData, @ptrCast(ptr.?)) }.interval);
}

// ---------------------------------------------------------------------------
// 19. DeviceOrientationEvent
// ---------------------------------------------------------------------------

struct DeviceOrientationEventData {
    has_alpha: bool,
    alpha: f64,
    has_beta: bool,
    beta: f64,
    has_gamma: bool,
    gamma: f64,
    absolute: bool,
}

@c fn qjs_deviceorientationevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_deviceorientationevent_class_id)) {
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { std.heap.c_allocator.destroy(unsafe { @as(*DeviceOrientationEventData, @ptrCast(ptr)) }); }
    }
}

fn readPropNumberOrNull(ctx: *JSContext, opts: JSValue, prop: [*c]const u8, has_out: *bool, val_out: *f64, ok: *bool) {
    if (!ok.* || opts.tag != JS_TAG_OBJECT) {
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    const val = unsafe { JS_GetPropertyStr(ctx, opts, prop) };
    if (jsIsException(val)) {
        ok.* = false;
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val)) {
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) {
        ok.* = false;
        has_out.* = false;
        val_out.* = 0.0;
        return;
    }
    has_out.* = true;
    val_out.* = d;
}

@c fn qjs_deviceorientationevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DeviceOrientationEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_deviceorientationevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    let ok = true;
    let has_a = false; let a: f64 = 0.0;
    let has_b = false; let b: f64 = 0.0;
    let has_g = false; let g: f64 = 0.0;
    readPropNumberOrNull(ctx, opts, "alpha", &has_a, &a, &ok);
    readPropNumberOrNull(ctx, opts, "beta", &has_b, &b, &ok);
    readPropNumberOrNull(ctx, opts, "gamma", &has_g, &g, &ok);
    const abs_val = readPropBool(ctx, opts, "absolute", &ok);
    if (!ok) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.

    let data = unsafe { std.heap.c_allocator.create(DeviceOrientationEventData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = DeviceOrientationEventData{
        has_alpha: has_a,
        alpha: a,
        has_beta: has_b,
        beta: b,
        has_gamma: has_g,
        gamma: g,
        absolute: abs_val,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_deviceorientationevent_get_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_deviceorientationevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceOrientationEventData, @ptrCast(ptr.?)) };
    return if (d.has_alpha) jsFloat(d.alpha) else jsNull();
}

@c fn qjs_deviceorientationevent_get_beta(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_deviceorientationevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceOrientationEventData, @ptrCast(ptr.?)) };
    return if (d.has_beta) jsFloat(d.beta) else jsNull();
}

@c fn qjs_deviceorientationevent_get_gamma(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_deviceorientationevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceOrientationEventData, @ptrCast(ptr.?)) };
    return if (d.has_gamma) jsFloat(d.gamma) else jsNull();
}

@c fn qjs_deviceorientationevent_get_absolute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_deviceorientationevent_class_id);
    if (ptr == null) return jsException();
    const d = unsafe { @as(*DeviceOrientationEventData, @ptrCast(ptr.?)) };
    return jsBool(d.absolute);
}

// ---------------------------------------------------------------------------
// 20. ToggleEvent
// ---------------------------------------------------------------------------

struct ToggleEventData {
    old_state: []u8,
    new_state: []u8,
    source: JSValue,
}

@c fn qjs_toggleevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_toggleevent_class_id)) {
        const data = unsafe { @as(*ToggleEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSlice(alloc, data.old_state);
        freeSlice(alloc, data.new_state);
        JS_FreeValueRT(rt, data.source);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_toggleevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_toggleevent_class_id)) {
        const data = unsafe { @as(*ToggleEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.source, mark_func);
    }
}

@c fn qjs_toggleevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'ToggleEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_toggleevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;
    const old_state = readPropStringOrEmpty(ctx, opts, "oldState", alloc, &ok);
    const new_state = readPropStringOrEmpty(ctx, opts, "newState", alloc, &ok);
    const source = readPropOrNull(ctx, opts, "source", &ok);
    if (!ok) {
        freeSlice(alloc, old_state);
        freeSlice(alloc, new_state);
        JS_FreeValue(ctx, source);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.
    let data = unsafe { alloc.create(ToggleEventData) } catch {
        freeSlice(alloc, old_state);
        freeSlice(alloc, new_state);
        JS_FreeValue(ctx, source);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = ToggleEventData{
        old_state: old_state,
        new_state: new_state,
        source: source,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_toggleevent_get_oldstate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_toggleevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ToggleEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.old_state);
}

@c fn qjs_toggleevent_get_newstate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_toggleevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ToggleEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.new_state);
}

@c fn qjs_toggleevent_get_source(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_toggleevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ToggleEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.source);
}

// ---------------------------------------------------------------------------
// 21. CommandEvent
// ---------------------------------------------------------------------------

struct CommandEventData {
    source: JSValue,
    command: []u8,
}

@c fn qjs_commandevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_commandevent_class_id)) {
        const data = unsafe { @as(*CommandEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, data.source);
        freeSlice(alloc, data.command);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_commandevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_commandevent_class_id)) {
        const data = unsafe { @as(*CommandEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.source, mark_func);
    }
}

@c fn qjs_commandevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CommandEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_commandevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;
    const source = readPropOrNull(ctx, opts, "source", &ok);
    const command = readPropStringOrEmpty(ctx, opts, "command", alloc, &ok);
    if (!ok) {
        JS_FreeValue(ctx, source);
        freeSlice(alloc, command);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.
    let data = unsafe { alloc.create(CommandEventData) } catch {
        JS_FreeValue(ctx, source);
        freeSlice(alloc, command);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = CommandEventData{
        source: source,
        command: command,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_commandevent_get_source(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_commandevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CommandEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.source);
}

@c fn qjs_commandevent_get_command(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_commandevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*CommandEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.command);
}

// ---------------------------------------------------------------------------
// 22. InterestEvent
// ---------------------------------------------------------------------------

struct InterestEventData {
    source: JSValue,
}

@c fn qjs_interestevent_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_interestevent_class_id)) {
        const data = unsafe { @as(*InterestEventData, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, data.source);
        // QuickJS GC finalizer releases opaque EventData.
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_interestevent_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_interestevent_class_id)) {
        const data = unsafe { @as(*InterestEventData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.source, mark_func);
    }
}

@c fn qjs_interestevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'InterestEvent': Please use the 'new' operator.");
    }
    const obj = createSubclassInstance(ctx, g_interestevent_class_id, new_target);
    if (jsIsException(obj)) return jsException();
    if (!callBaseEventCtor(ctx, obj, argc, argv)) {
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    const opts = if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) unsafe { argv[1] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    let ok = true;
    const source = readPropOrNull(ctx, opts, "source", &ok);
    if (!ok) {
        JS_FreeValue(ctx, source);
        JS_FreeValue(ctx, obj);
        return jsException();
    }

    // QuickJS opaque EventData; released in GC finalizer.
    let data = unsafe { alloc.create(InterestEventData) } catch {
        JS_FreeValue(ctx, source);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = InterestEventData{
        source: source,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_interestevent_get_source(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_interestevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*InterestEventData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.source);
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerStandaloneEventSubclasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    const event_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    defer JS_FreeValue(ctx, event_ctor);
    let event_proto = jsUndefined();
    if (!jsIsUndefined(event_ctor) && !jsIsException(event_ctor)) {
        event_proto = unsafe { JS_GetPropertyStr(ctx, event_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, event_proto);

    // 1. ErrorEvent
    const err_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_errorevent_class_id, "ErrorEvent", "ErrorEvent", qjs_errorevent_finalizer, qjs_errorevent_gc_mark, qjs_errorevent_ctor, 1);
    webidlDefineGetterSetter(ctx, err_proto, "message", qjs_errorevent_get_message, null);
    webidlDefineGetterSetter(ctx, err_proto, "filename", qjs_errorevent_get_filename, null);
    webidlDefineGetterSetter(ctx, err_proto, "lineno", qjs_errorevent_get_lineno, null);
    webidlDefineGetterSetter(ctx, err_proto, "colno", qjs_errorevent_get_colno, null);
    webidlDefineGetterSetter(ctx, err_proto, "error", qjs_errorevent_get_error, null);
    JS_FreeValue(ctx, err_proto);

    // 2. HashChangeEvent
    const hc_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_hashchangeevent_class_id, "HashChangeEvent", "HashChangeEvent", qjs_hashchangeevent_finalizer, null, qjs_hashchangeevent_ctor, 1);
    webidlDefineGetterSetter(ctx, hc_proto, "oldURL", qjs_hashchangeevent_get_oldurl, null);
    webidlDefineGetterSetter(ctx, hc_proto, "newURL", qjs_hashchangeevent_get_newurl, null);
    JS_FreeValue(ctx, hc_proto);

    // 3. PopStateEvent
    const ps_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_popstateevent_class_id, "PopStateEvent", "PopStateEvent", qjs_popstateevent_finalizer, qjs_popstateevent_gc_mark, qjs_popstateevent_ctor, 1);
    webidlDefineGetterSetter(ctx, ps_proto, "state", qjs_popstateevent_get_state, null);
    webidlDefineGetterSetter(ctx, ps_proto, "hasUAVisualTransition", qjs_popstateevent_get_hasua, null);
    JS_FreeValue(ctx, ps_proto);

    // 4. PageTransitionEvent
    const pt_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_pagetransitionevent_class_id, "PageTransitionEvent", "PageTransitionEvent", qjs_pagetransitionevent_finalizer, null, qjs_pagetransitionevent_ctor, 1);
    webidlDefineGetterSetter(ctx, pt_proto, "persisted", qjs_pagetransitionevent_get_persisted, null);
    JS_FreeValue(ctx, pt_proto);

    // 5. TransitionEvent
    const tr_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_transitionevent_class_id, "TransitionEvent", "TransitionEvent", qjs_transitionevent_finalizer, null, qjs_transitionevent_ctor, 1);
    webidlDefineGetterSetter(ctx, tr_proto, "propertyName", qjs_transitionevent_get_propertyname, null);
    webidlDefineGetterSetter(ctx, tr_proto, "elapsedTime", qjs_transitionevent_get_elapsedtime, null);
    webidlDefineGetterSetter(ctx, tr_proto, "pseudoElement", qjs_transitionevent_get_pseudoelement, null);
    JS_FreeValue(ctx, tr_proto);

    // 6. AnimationEvent
    const an_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_animationevent_class_id, "AnimationEvent", "AnimationEvent", qjs_animationevent_finalizer, null, qjs_animationevent_ctor, 1);
    webidlDefineGetterSetter(ctx, an_proto, "animationName", qjs_animationevent_get_animationname, null);
    webidlDefineGetterSetter(ctx, an_proto, "elapsedTime", qjs_animationevent_get_elapsedtime, null);
    webidlDefineGetterSetter(ctx, an_proto, "pseudoElement", qjs_animationevent_get_pseudoelement, null);
    JS_FreeValue(ctx, an_proto);

    // 7. BeforeUnloadEvent
    const bu_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_beforeunloadevent_class_id, "BeforeUnloadEvent", "BeforeUnloadEvent", qjs_beforeunloadevent_finalizer, null, qjs_beforeunloadevent_ctor, 0);
    webidlDefineGetterSetter(ctx, bu_proto, "returnValue", qjs_beforeunloadevent_get_returnvalue, qjs_beforeunloadevent_set_returnvalue);
    JS_FreeValue(ctx, bu_proto);

    // 8. PromiseRejectionEvent
    const pr_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_promiserejectionevent_class_id, "PromiseRejectionEvent", "PromiseRejectionEvent", qjs_promiserejectionevent_finalizer, qjs_promiserejectionevent_gc_mark, qjs_promiserejectionevent_ctor, 2);
    webidlDefineGetterSetter(ctx, pr_proto, "promise", qjs_promiserejectionevent_get_promise, null);
    webidlDefineGetterSetter(ctx, pr_proto, "reason", qjs_promiserejectionevent_get_reason, null);
    JS_FreeValue(ctx, pr_proto);

    // 9. SubmitEvent
    const sub_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_submitevent_class_id, "SubmitEvent", "SubmitEvent", qjs_submitevent_finalizer, qjs_submitevent_gc_mark, qjs_submitevent_ctor, 1);
    webidlDefineGetterSetter(ctx, sub_proto, "submitter", qjs_submitevent_get_submitter, null);
    webidlDefineGetterSetter(ctx, sub_proto, "agentInvoked", qjs_submitevent_get_agent_invoked, null);
    webidlDefineMethod(ctx, sub_proto, "respondWith", qjs_submitevent_respond_with, 1);
    JS_FreeValue(ctx, sub_proto);

    // 10. FormDataEvent
    const fd_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_formdataevent_class_id, "FormDataEvent", "FormDataEvent", qjs_formdataevent_finalizer, qjs_formdataevent_gc_mark, qjs_formdataevent_ctor, 2);
    webidlDefineGetterSetter(ctx, fd_proto, "formData", qjs_formdataevent_get_formdata, null);
    JS_FreeValue(ctx, fd_proto);

    // 11. StorageEvent
    const st_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_storageevent_class_id, "StorageEvent", "StorageEvent", qjs_storageevent_finalizer, qjs_storageevent_gc_mark, qjs_storageevent_ctor, 1);
    webidlDefineGetterSetter(ctx, st_proto, "key", qjs_storageevent_get_key, null);
    webidlDefineGetterSetter(ctx, st_proto, "oldValue", qjs_storageevent_get_oldvalue, null);
    webidlDefineGetterSetter(ctx, st_proto, "newValue", qjs_storageevent_get_newvalue, null);
    webidlDefineGetterSetter(ctx, st_proto, "url", qjs_storageevent_get_url, null);
    webidlDefineGetterSetter(ctx, st_proto, "storageArea", qjs_storageevent_get_storagearea, null);
    webidlDefineMethod(ctx, st_proto, "initStorageEvent", qjs_storageevent_init, 1);
    JS_FreeValue(ctx, st_proto);

    // 12. MessageEvent
    const msg_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_messageevent_class_id, "MessageEvent", "MessageEvent", qjs_messageevent_finalizer, qjs_messageevent_gc_mark, qjs_messageevent_ctor, 1);
    webidlDefineGetterSetter(ctx, msg_proto, "data", qjs_messageevent_get_data, null);
    webidlDefineGetterSetter(ctx, msg_proto, "origin", qjs_messageevent_get_origin, null);
    webidlDefineGetterSetter(ctx, msg_proto, "lastEventId", qjs_messageevent_get_lasteventid, null);
    webidlDefineGetterSetter(ctx, msg_proto, "source", qjs_messageevent_get_source, null);
    webidlDefineGetterSetter(ctx, msg_proto, "ports", qjs_messageevent_get_ports, null);
    webidlDefineGetterSetter(ctx, msg_proto, "userActivation", qjs_messageevent_get_useractivation, null);
    webidlDefineMethod(ctx, msg_proto, "initMessageEvent", qjs_messageevent_init, 1);
    JS_FreeValue(ctx, msg_proto);

    // 13. GamepadEvent
    const gp_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_gamepadevent_class_id, "GamepadEvent", "GamepadEvent", qjs_gamepadevent_finalizer, qjs_gamepadevent_gc_mark, qjs_gamepadevent_ctor, 1);
    webidlDefineGetterSetter(ctx, gp_proto, "gamepad", qjs_gamepadevent_get_gamepad, null);
    JS_FreeValue(ctx, gp_proto);

    // 14. ClipboardEvent
    const cb_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_clipboardevent_class_id, "ClipboardEvent", "ClipboardEvent", qjs_clipboardevent_finalizer, qjs_clipboardevent_gc_mark, qjs_clipboardevent_ctor, 1);
    webidlDefineGetterSetter(ctx, cb_proto, "clipboardData", qjs_clipboardevent_get_clipboarddata, null);
    JS_FreeValue(ctx, cb_proto);

    // 15. SecurityPolicyViolationEvent
    const spv_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_spvevent_class_id, "SecurityPolicyViolationEvent", "SecurityPolicyViolationEvent", qjs_spvevent_finalizer, null, qjs_spvevent_ctor, 1);
    webidlDefineGetterSetter(ctx, spv_proto, "documentURI", qjs_spvevent_get_documenturi, null);
    webidlDefineGetterSetter(ctx, spv_proto, "referrer", qjs_spvevent_get_referrer, null);
    webidlDefineGetterSetter(ctx, spv_proto, "blockedURI", qjs_spvevent_get_blockeduri, null);
    webidlDefineGetterSetter(ctx, spv_proto, "violatedDirective", qjs_spvevent_get_violateddirective, null);
    webidlDefineGetterSetter(ctx, spv_proto, "effectiveDirective", qjs_spvevent_get_effectivedirective, null);
    webidlDefineGetterSetter(ctx, spv_proto, "originalPolicy", qjs_spvevent_get_originalpolicy, null);
    webidlDefineGetterSetter(ctx, spv_proto, "sourceFile", qjs_spvevent_get_sourcefile, null);
    webidlDefineGetterSetter(ctx, spv_proto, "sample", qjs_spvevent_get_sample, null);
    webidlDefineGetterSetter(ctx, spv_proto, "disposition", qjs_spvevent_get_disposition, null);
    webidlDefineGetterSetter(ctx, spv_proto, "statusCode", qjs_spvevent_get_statuscode, null);
    webidlDefineGetterSetter(ctx, spv_proto, "lineNumber", qjs_spvevent_get_linenumber, null);
    webidlDefineGetterSetter(ctx, spv_proto, "columnNumber", qjs_spvevent_get_columnnumber, null);
    JS_FreeValue(ctx, spv_proto);

    // 16. DeviceMotionEventAcceleration (inherits Object.prototype)
    const accel_proto = registerEventSubclass(ctx, rt, global_obj, jsUndefined(), jsUndefined(), &g_devicemotioneventaccel_class_id, "DeviceMotionEventAcceleration", "DeviceMotionEventAcceleration", qjs_accel_finalizer, null, qjs_accel_ctor, 0);
    webidlDefineGetterSetter(ctx, accel_proto, "x", qjs_accel_get_x, null);
    webidlDefineGetterSetter(ctx, accel_proto, "y", qjs_accel_get_y, null);
    webidlDefineGetterSetter(ctx, accel_proto, "z", qjs_accel_get_z, null);
    JS_FreeValue(ctx, accel_proto);

    // 17. DeviceMotionEventRotationRate (inherits Object.prototype)
    const rot_proto = registerEventSubclass(ctx, rt, global_obj, jsUndefined(), jsUndefined(), &g_devicemotioneventrot_class_id, "DeviceMotionEventRotationRate", "DeviceMotionEventRotationRate", qjs_rot_finalizer, null, qjs_rot_ctor, 0);
    webidlDefineGetterSetter(ctx, rot_proto, "alpha", qjs_rot_get_alpha, null);
    webidlDefineGetterSetter(ctx, rot_proto, "beta", qjs_rot_get_beta, null);
    webidlDefineGetterSetter(ctx, rot_proto, "gamma", qjs_rot_get_gamma, null);
    JS_FreeValue(ctx, rot_proto);

    // 18. DeviceMotionEvent
    const dm_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_devicemotionevent_class_id, "DeviceMotionEvent", "DeviceMotionEvent", qjs_devicemotionevent_finalizer, qjs_devicemotionevent_gc_mark, qjs_devicemotionevent_ctor, 1);
    webidlDefineGetterSetter(ctx, dm_proto, "acceleration", qjs_devicemotionevent_get_accel, null);
    webidlDefineGetterSetter(ctx, dm_proto, "accelerationIncludingGravity", qjs_devicemotionevent_get_accel_g, null);
    webidlDefineGetterSetter(ctx, dm_proto, "rotationRate", qjs_devicemotionevent_get_rot, null);
    webidlDefineGetterSetter(ctx, dm_proto, "interval", qjs_devicemotionevent_get_interval, null);
    JS_FreeValue(ctx, dm_proto);

    // 19. DeviceOrientationEvent
    const do_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_deviceorientationevent_class_id, "DeviceOrientationEvent", "DeviceOrientationEvent", qjs_deviceorientationevent_finalizer, null, qjs_deviceorientationevent_ctor, 1);
    webidlDefineGetterSetter(ctx, do_proto, "alpha", qjs_deviceorientationevent_get_alpha, null);
    webidlDefineGetterSetter(ctx, do_proto, "beta", qjs_deviceorientationevent_get_beta, null);
    webidlDefineGetterSetter(ctx, do_proto, "gamma", qjs_deviceorientationevent_get_gamma, null);
    webidlDefineGetterSetter(ctx, do_proto, "absolute", qjs_deviceorientationevent_get_absolute, null);
    JS_FreeValue(ctx, do_proto);

    // 20. ToggleEvent
    const toggle_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_toggleevent_class_id, "ToggleEvent", "ToggleEvent", qjs_toggleevent_finalizer, qjs_toggleevent_gc_mark, qjs_toggleevent_ctor, 1);
    webidlDefineGetterSetter(ctx, toggle_proto, "oldState", qjs_toggleevent_get_oldstate, null);
    webidlDefineGetterSetter(ctx, toggle_proto, "newState", qjs_toggleevent_get_newstate, null);
    webidlDefineGetterSetter(ctx, toggle_proto, "source", qjs_toggleevent_get_source, null);
    JS_FreeValue(ctx, toggle_proto);

    // 21. CommandEvent
    const cmd_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_commandevent_class_id, "CommandEvent", "CommandEvent", qjs_commandevent_finalizer, qjs_commandevent_gc_mark, qjs_commandevent_ctor, 1);
    webidlDefineGetterSetter(ctx, cmd_proto, "source", qjs_commandevent_get_source, null);
    webidlDefineGetterSetter(ctx, cmd_proto, "command", qjs_commandevent_get_command, null);
    JS_FreeValue(ctx, cmd_proto);

    // 22. InterestEvent
    const interest_proto = registerEventSubclass(ctx, rt, global_obj, event_ctor, event_proto, &g_interestevent_class_id, "InterestEvent", "InterestEvent", qjs_interestevent_finalizer, qjs_interestevent_gc_mark, qjs_interestevent_ctor, 1);
    webidlDefineGetterSetter(ctx, interest_proto, "source", qjs_interestevent_get_source, null);
    JS_FreeValue(ctx, interest_proto);
}
