// src/js/impl/highlight_scheduler_impl.cp
// Native CP implementation for CSS Custom Highlight API (Highlight, HighlightRegistry)
// and Prioritized Task Scheduling API (TaskSignal, TaskController, Scheduler)

import { OwnedBytes, ManagedVec } from "cap:col";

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
    JS_GetProperty,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewPromiseCapability,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsArray,
    JS_IsFunction,
    JS_GetException,
    JS_Throw,
    JS_PROP_C_W_E,
    JS_PROP_ENUMERABLE,
    JS_PROP_CONFIGURABLE,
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
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

pub let g_highlight_class_id: u32 = 0;
pub let g_highlight_registry_class_id: u32 = 0;
pub let g_hs_iter_class_id: u32 = 0;
pub let g_tasksignal_class_id: u32 = 0;
pub let g_taskcontroller_class_id: u32 = 0;
pub let g_scheduler_class_id: u32 = 0;

// ---------------------------------------------------------------------------
// Shared Helpers
// ---------------------------------------------------------------------------

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn getSymbolIteratorAtom(ctx: *JSContext): u32 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    if (jsIsUndefined(sym_ctor) || jsIsException(sym_ctor)) {
        clearPendingException(ctx);
        return 0;
    }
    const iter_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "iterator") };
    defer JS_FreeValue(ctx, iter_sym);
    if (jsIsUndefined(iter_sym) || jsIsException(iter_sym)) {
        clearPendingException(ctx);
        return 0;
    }
    return JS_ValueToAtom(ctx, iter_sym);
}

fn jsValToAllocString(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (cstr == null) return null;
    defer JS_FreeCString(ctx, cstr);
    let ob = OwnedBytes.fromSlice(std.heap.c_allocator, unsafe { cstr.?[0..len] }) catch return null;
    defer ob.deinit();
    return ob.toOwnedSlice() catch return null;
}

fn createTypeErrorValue(ctx: *JSContext, msg: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "TypeError") };
    defer JS_FreeValue(ctx, ctor);
    if (jsIsUndefined(ctor) || jsIsException(ctor)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    const msg_val = newJsStr(ctx, msg);
    let args: [1]JSValue = [msg_val];
    const err_obj = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, msg_val);
    if (jsIsException(err_obj)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return err_obj;
}

fn createDOMExceptionValue(ctx: *JSContext, msg: []const u8, name: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, ctor);
    if (jsIsUndefined(ctor) || jsIsException(ctor)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    const msg_val = newJsStr(ctx, msg);
    const name_val = newJsStr(ctx, name);
    let args: [2]JSValue = [msg_val, name_val];
    const err_obj = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, msg_val);
    JS_FreeValue(ctx, name_val);
    if (jsIsException(err_obj)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return err_obj;
}

fn createEventValue(ctx: *JSContext, evt_type: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    defer JS_FreeValue(ctx, ctor);
    if (jsIsUndefined(ctor) || jsIsException(ctor)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    const type_val = newJsStr(ctx, evt_type);
    let args: [1]JSValue = [type_val];
    const evt = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, type_val);
    if (jsIsException(evt)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return evt;
}

fn callGlobalSetTimeout(ctx: *JSContext, cb: JSValue, delay_ms: f64): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const st_fn = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
    defer JS_FreeValue(ctx, st_fn);
    if (!JS_IsFunction(ctx, st_fn)) {
        return jsInt(0);
    }
    const delay_val = jsFloat(delay_ms);
    let args: [2]JSValue = [cb, delay_val];
    const res = unsafe { JS_Call(ctx, st_fn, global, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return jsInt(0);
    }
    return res;
}

fn callGlobalClearTimeout(ctx: *JSContext, timer_id: JSValue) {
    if (jsIsUndefined(timer_id) || jsIsNull(timer_id)) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ct_fn = unsafe { JS_GetPropertyStr(ctx, global, "clearTimeout") };
    defer JS_FreeValue(ctx, ct_fn);
    if (!JS_IsFunction(ctx, ct_fn)) return;
    let args: [1]JSValue = [timer_id];
    const res = unsafe { JS_Call(ctx, ct_fn, global, 1, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, res);
    }
}

fn sameValueZero(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (a.tag == b.tag) {
        if (a.tag == JS_TAG_OBJECT) {
            return unsafe { a.u.uint64 == b.u.uint64 };
        }
        if (a.tag == 0 || a.tag == 1) {
            return unsafe { a.u.uint64 == b.u.uint64 };
        }
        if (a.tag == 2 || a.tag == 3) {
            return true;
        }
    }
    // Fallback for strings / numbers / mixed numeric tags
    let len_a: usize = 0;
    let len_b: usize = 0;
    const sa = JS_ToCStringLen2(ctx, &len_a, a, 0);
    const sb = JS_ToCStringLen2(ctx, &len_b, b, 0);
    if (sa != null && sb != null && a.tag == b.tag) {
        const eq = len_a == len_b && std.mem.eql(u8, unsafe { sa.?[0..len_a] }, unsafe { sb.?[0..len_b] });
        JS_FreeCString(ctx, sa);
        JS_FreeCString(ctx, sb);
        return eq;
    }
    if (sa != null) JS_FreeCString(ctx, sa);
    if (sb != null) JS_FreeCString(ctx, sb);
    return false;
}

// ---------------------------------------------------------------------------
// Shared Native Iterator (for Highlight & HighlightRegistry)
// ---------------------------------------------------------------------------

// kind:
//   0 = Highlight values / keys
//   1 = Highlight entries ([v, v])
//   2 = HighlightRegistry keys
//   3 = HighlightRegistry values
//   4 = HighlightRegistry entries ([k, v])
struct HsIteratorData {
    target: JSValue,
    index: usize,
    kind: u8,
}

@c fn qjs_hs_iter_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_hs_iter_class_id)) {
        const data = unsafe { @as(*HsIteratorData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.target);
        // QuickJS opaque state object released by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_hs_iter_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_hs_iter_class_id)) {
        const data = unsafe { @as(*HsIteratorData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.target, mark_func);
    }
}

@c fn qjs_hs_iter_self(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = argc;
    * = argv;
    return JS_DupValue(ctx, this_val);
}

fn makeIterResult(ctx: *JSContext, val: JSValue, done: bool): JSValue {
    const res = JS_NewObject(ctx);
    if (jsIsException(res)) {
        JS_FreeValue(ctx, val);
        return res;
    }
    * = unsafe { JS_DefinePropertyValueStr(ctx, res, "value", val, JS_PROP_C_W_E) };
    * = unsafe { JS_DefinePropertyValueStr(ctx, res, "done", jsBool(done), JS_PROP_C_W_E) };
    return res;
}

@c fn qjs_hs_iter_next(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_hs_iter_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HsIteratorData, @ptrCast(ptr.?)) };

    if (data.kind <= 1) {
        const hl_ptr = JS_GetOpaque(data.target, g_highlight_class_id);
        if (hl_ptr == null) {
            return makeIterResult(ctx, jsUndefined(), true);
        }
        const hl = unsafe { @as(*HighlightData, @ptrCast(hl_ptr.?)) };
        if (data.index >= hl.items.items.len) {
            return makeIterResult(ctx, jsUndefined(), true);
        }
        const item = hl.items.items[data.index];
        data.index += 1;
        if (data.kind == 0) {
            return makeIterResult(ctx, JS_DupValue(ctx, item), false);
        }
        const pair = JS_NewArray(ctx);
        if (jsIsException(pair)) return pair;
        * = unsafe { JS_SetPropertyUint32(ctx, pair, 0, JS_DupValue(ctx, item)) };
        * = unsafe { JS_SetPropertyUint32(ctx, pair, 1, JS_DupValue(ctx, item)) };
        return makeIterResult(ctx, pair, false);
    }

    const reg_ptr = JS_GetOpaque(data.target, g_highlight_registry_class_id);
    if (reg_ptr == null) {
        return makeIterResult(ctx, jsUndefined(), true);
    }
    const reg = unsafe { @as(*HighlightRegistryData, @ptrCast(reg_ptr.?)) };
    if (data.index >= reg.entries.items.len) {
        return makeIterResult(ctx, jsUndefined(), true);
    }
    const ent = reg.entries.items[data.index];
    data.index += 1;
    if (data.kind == 2) {
        return makeIterResult(ctx, newJsStr(ctx, ent.key), false);
    }
    if (data.kind == 3) {
        return makeIterResult(ctx, JS_DupValue(ctx, ent.val), false);
    }
    const pair = JS_NewArray(ctx);
    if (jsIsException(pair)) return pair;
    * = unsafe { JS_SetPropertyUint32(ctx, pair, 0, newJsStr(ctx, ent.key)) };
    * = unsafe { JS_SetPropertyUint32(ctx, pair, 1, JS_DupValue(ctx, ent.val)) };
    return makeIterResult(ctx, pair, false);
}

fn createHsIterator(ctx: *JSContext, target: JSValue, kind: u8): JSValue {
    const obj = JS_NewObjectClass(ctx, g_hs_iter_class_id);
    if (jsIsException(obj)) return obj;
    // QuickJS opaque state object released by GC finalizer (`qjs_hs_iter_finalizer`).
    let data = unsafe { std.heap.c_allocator.create(HsIteratorData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = HsIteratorData{
        target: JS_DupValue(ctx, target),
        index: 0,
        kind: kind,
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

// ---------------------------------------------------------------------------
// 1. Highlight (CSS Custom Highlight API)
// ---------------------------------------------------------------------------

struct HighlightData {
    items: ManagedVec<JSValue>,
    priority: i32,
    hl_type: u8, // 0 = "highlight", 1 = "spelling-error", 2 = "grammar-error"
}

fn highlightTypeStr(t: u8): []const u8 {
    if (t == 1) return "spelling-error";
    if (t == 2) return "grammar-error";
    return "highlight";
}

fn parseHighlightType(s: []const u8): u8? {
    if (std.mem.eql(u8, s, "highlight")) return 0;
    if (std.mem.eql(u8, s, "spelling-error")) return 1;
    if (std.mem.eql(u8, s, "grammar-error")) return 2;
    return null;
}

fn hasPropDefined(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return false;
    }
    const ok = !jsIsUndefined(v);
    JS_FreeValue(ctx, v);
    return ok;
}

fn isAbstractRange(ctx: *JSContext, v: JSValue): bool {
    if (v.tag != JS_TAG_OBJECT) return false;
    if (!hasPropDefined(ctx, v, "startContainer")) return false;
    if (!hasPropDefined(ctx, v, "endContainer")) return false;
    if (!hasPropDefined(ctx, v, "startOffset")) return false;
    if (!hasPropDefined(ctx, v, "endOffset")) return false;
    return true;
}

fn highlightContains(ctx: *JSContext, data: *const HighlightData, v: JSValue): usize? {
    let i: usize = 0;
    while (i < data.items.items.len) : (i += 1) {
        if (sameValueZero(ctx, data.items.items[i], v)) {
            return i;
        }
    }
    return null;
}

@c fn qjs_highlight_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_highlight_class_id)) {
        const data = unsafe { @as(*HighlightData, @ptrCast(ptr)) };
        for (item of data.items.items) {
            JS_FreeValueRT(rt, item);
        }
        data.items.deinit();
        // QuickJS opaque state object released by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_highlight_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_highlight_class_id)) {
        const data = unsafe { @as(*HighlightData, @ptrCast(ptr)) };
        for (item of data.items.items) {
            JS_MarkValue(rt, item, mark_func);
        }
    }
}

@c fn qjs_highlight_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'Highlight': Please use the 'new' operator.");
    }
    let items = ManagedVec<JSValue>.init(std.heap.c_allocator);
    let i: i32 = 0;
    while (i < argc) : (i += 1) {
        const r = unsafe { argv[@as(usize, @intCast(i))] };
        if (!isAbstractRange(ctx, r)) {
            for (item of items.items) {
                JS_FreeValue(ctx, item);
            }
            items.deinit();
            let msg_ob = OwnedBytes.init(std.heap.c_allocator);
            defer msg_ob.deinit();
            msg_ob.appendFmt(
                "Failed to construct 'Highlight': parameter {d} is not of type 'AbstractRange'.",
                .{ i + 1 },
            ) catch {
                return webidlThrowTypeError(ctx, "Failed to construct 'Highlight': parameter is not of type 'AbstractRange'.");
            };
            return webidlThrowTypeError(ctx, msg_ob.asSlice());
        }
        if (items.items.len == 0) {
            items.push(JS_DupValue(ctx, r)) catch {
                items.deinit();
                return jsException();
            };
        } else {
            let dup = false;
            for (existing of items.items) {
                if (sameValueZero(ctx, existing, r)) {
                    dup = true;
                    break;
                }
            }
            if (!dup) {
                items.push(JS_DupValue(ctx, r)) catch {
                    for (item of items.items) JS_FreeValue(ctx, item);
                    items.deinit();
                    return jsException();
                };
            }
        }
    }

    const obj = JS_NewObjectClass(ctx, g_highlight_class_id);
    if (jsIsException(obj)) {
        for (item of items.items) JS_FreeValue(ctx, item);
        items.deinit();
        return obj;
    }

    // QuickJS opaque state object released by GC finalizer (`qjs_highlight_finalizer`).
    let data = unsafe { std.heap.c_allocator.create(HighlightData) } catch {
        for (item of items.items) JS_FreeValue(ctx, item);
        items.deinit();
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = HighlightData{
        items: move items,
        priority: 0,
        hl_type: 0,
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_highlight_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, @intCast(data.items.items.len)));
}

@c fn qjs_highlight_get_priority(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    return jsInt(data.priority);
}

@c fn qjs_highlight_set_priority(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    if (argc < 1) {
        data.priority = 0;
        return jsUndefined();
    }
    let f: f64 = 0.0;
    if (unsafe { JS_ToFloat64(ctx, &f, argv[0]) } != 0) {
        return jsException();
    }
    if (!std.math.isFinite(f)) {
        data.priority = 0;
    } else {
        const truncated = @trunc(f);
        const mod_val = @rem(truncated, 4294967296.0);
        let iv = @as(i64, @intFromFloat(mod_val));
        if (iv >= 2147483648) iv -= 4294967296;
        if (iv < -2147483648) iv += 4294967296;
        data.priority = @as(i32, @intCast(iv));
    }
    return jsUndefined();
}

@c fn qjs_highlight_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, highlightTypeStr(data.hl_type));
}

@c fn qjs_highlight_set_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    if (argc < 1) return jsUndefined();
    let len: usize = 0;
    const cstr = unsafe { JS_ToCStringLen2(ctx, &len, argv[0], 0) };
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    if (t := parseHighlightType(unsafe { cstr.?[0..len] })) {
        data.hl_type = t;
    }
    return jsUndefined();
}

@c fn qjs_highlight_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return jsBool(highlightContains(ctx, data, val) != null);
}

@c fn qjs_highlight_add(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!isAbstractRange(ctx, val)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'add' on 'Highlight': parameter 1 is not of type 'AbstractRange'.");
    }
    if (highlightContains(ctx, data, val) == null) {
        data.items.push(JS_DupValue(ctx, val)) catch return jsException();
    }
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_highlight_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (idx := highlightContains(ctx, data, val)) {
        if (removed := data.items.orderedRemove(idx)) {
            JS_FreeValue(ctx, removed);
        }
        return jsBool(true);
    }
    return jsBool(false);
}

@c fn qjs_highlight_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    for (item of data.items.items) {
        JS_FreeValue(ctx, item);
    }
    data.items.clearRetainingCapacity();
    return jsUndefined();
}

@c fn qjs_highlight_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_highlight_class_id) == null) return jsException();
    return createHsIterator(ctx, this_val, 0);
}

@c fn qjs_highlight_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_highlight_class_id) == null) return jsException();
    return createHsIterator(ctx, this_val, 1);
}

@c fn qjs_highlight_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightData, @ptrCast(ptr.?)) };
    const cb = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!JS_IsFunction(ctx, cb)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'forEach' on 'Highlight': parameter 1 is not of type 'Function'.");
    }
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let i: usize = 0;
    while (i < data.items.items.len) : (i += 1) {
        const item = data.items.items[i];
        let call_args: [3]JSValue = [item, item, this_val];
        const res = unsafe { JS_Call(ctx, cb, this_arg, 3, @ptrCast(&call_args[0])) };
        if (jsIsException(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 2. HighlightRegistry (CSS.highlights)
// ---------------------------------------------------------------------------

struct RegistryEntry {
    key: []u8,
    val: JSValue,
}

struct HighlightRegistryData {
    entries: ManagedVec<RegistryEntry>,
}

fn findRegistryIndex(data: *const HighlightRegistryData, key: []const u8): usize? {
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        if (std.mem.eql(u8, data.entries.items[i].key, key)) {
            return i;
        }
    }
    return null;
}

@c fn qjs_hreg_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_highlight_registry_class_id)) {
        const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr)) };
        for (ent of data.entries.items) {
            unsafe { std.heap.c_allocator.free(ent.key); }
            JS_FreeValueRT(rt, ent.val);
        }
        data.entries.deinit();
        // QuickJS opaque state object released by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_hreg_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_highlight_registry_class_id)) {
        const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr)) };
        for (ent of data.entries.items) {
            JS_MarkValue(rt, ent.val, mark_func);
        }
    }
}

@c fn qjs_hreg_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn createHighlightRegistryObj(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_highlight_registry_class_id);
    if (jsIsException(obj)) return obj;
    // QuickJS opaque state object released by GC finalizer (`qjs_hreg_finalizer`).
    let data = unsafe { std.heap.c_allocator.create(HighlightRegistryData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = HighlightRegistryData{
        entries: ManagedVec<RegistryEntry>.init(std.heap.c_allocator),
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_hreg_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, @intCast(data.entries.items.len)));
}

@c fn qjs_hreg_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr.?)) };
    const k_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, k_val, 0);
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    if (idx := findRegistryIndex(data, unsafe { cstr.?[0..len] })) {
        return JS_DupValue(ctx, data.entries.items[idx].val);
    }
    return jsUndefined();
}

@c fn qjs_hreg_has(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr.?)) };
    const k_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, k_val, 0);
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    return jsBool(findRegistryIndex(data, unsafe { cstr.?[0..len] }) != null);
}

@c fn qjs_hreg_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr.?)) };
    const k_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const v_val = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    if (JS_GetOpaque(v_val, g_highlight_class_id) == null) {
        return webidlThrowTypeError(ctx, "Failed to execute 'set' on 'HighlightRegistry': parameter 2 is not of type 'Highlight'.");
    }
    const key_opt = jsValToAllocString(ctx, k_val);
    if (key_opt == null) return jsException();
    const key = key_opt.?;
    if (idx := findRegistryIndex(data, key)) {
        unsafe { std.heap.c_allocator.free(key); }
        JS_FreeValue(ctx, data.entries.items[idx].val);
        data.entries.items[idx].val = JS_DupValue(ctx, v_val);
    } else {
        data.entries.push(RegistryEntry{
            key: key,
            val: JS_DupValue(ctx, v_val),
        }) catch {
            unsafe { std.heap.c_allocator.free(key); }
            return jsException();
        };
    }
    return JS_DupValue(ctx, this_val);
}

@c fn qjs_hreg_delete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr.?)) };
    const k_val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, k_val, 0);
    if (cstr == null) return jsException();
    defer JS_FreeCString(ctx, cstr);
    if (idx := findRegistryIndex(data, unsafe { cstr.?[0..len] })) {
        const ent = data.entries.orderedRemove(idx).?;
        unsafe { std.heap.c_allocator.free(ent.key); }
        JS_FreeValue(ctx, ent.val);
        return jsBool(true);
    }
    return jsBool(false);
}

@c fn qjs_hreg_clear(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr.?)) };
    for (ent of data.entries.items) {
        unsafe { std.heap.c_allocator.free(ent.key); }
        JS_FreeValue(ctx, ent.val);
    }
    data.entries.clearRetainingCapacity();
    return jsUndefined();
}

@c fn qjs_hreg_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id) == null) return jsException();
    return createHsIterator(ctx, this_val, 2);
}

@c fn qjs_hreg_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id) == null) return jsException();
    return createHsIterator(ctx, this_val, 3);
}

@c fn qjs_hreg_entries(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id) == null) return jsException();
    return createHsIterator(ctx, this_val, 4);
}

@c fn qjs_hreg_for_each(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr.?)) };
    const cb = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!JS_IsFunction(ctx, cb)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'forEach' on 'HighlightRegistry': parameter 1 is not of type 'Function'.");
    }
    const this_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let i: usize = 0;
    while (i < data.entries.items.len) : (i += 1) {
        const ent = data.entries.items[i];
        const k_js = newJsStr(ctx, ent.key);
        let call_args: [3]JSValue = [ent.val, k_js, this_val];
        const res = unsafe { JS_Call(ctx, cb, this_arg, 3, @ptrCast(&call_args[0])) };
        JS_FreeValue(ctx, k_js);
        if (jsIsException(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

fn hregStrictEq(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    if (a.tag == JS_TAG_OBJECT) return a.u.uint64 == b.u.uint64;
    return false;
}

fn hregGetIntProp(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, fallback: i32): i32 {
    if (obj.tag != JS_TAG_OBJECT) return fallback;
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    let out: i32 = fallback;
    if (JS_ToInt32(ctx, &out, v) == 0) return out;
    return fallback;
}

fn hregGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (arr.tag != JS_TAG_OBJECT) return 0;
    const n = hregGetIntProp(ctx, arr, "length", 0);
    if (n <= 0) return 0;
    return @intCast(n);
}

fn hregIsShadowRoot(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_OBJECT) return false;
    if (hregGetIntProp(ctx, val, "nodeType", 0) != 11) return false;
    const host = JS_GetPropertyStr(ctx, val, "host");
    const has_host = host.tag == JS_TAG_OBJECT;
    JS_FreeValue(ctx, host);
    return has_host;
}

fn hregCallMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const fn_v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    const res = unsafe { JS_Call(ctx, fn_v, obj, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return res;
}

fn hregCallMethod2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    if (obj.tag != JS_TAG_OBJECT) return jsUndefined();
    const fn_v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, fn_v);
    if (!JS_IsFunction(ctx, fn_v)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    const res = unsafe { JS_Call(ctx, fn_v, obj, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return res;
}

fn hregRectContains(ctx: *JSContext, rect: JSValue, vx: f64, vy: f64): bool {
    if (rect.tag != JS_TAG_OBJECT) return false;
    const w_v = JS_GetPropertyStr(ctx, rect, "width");
    const h_v = JS_GetPropertyStr(ctx, rect, "height");
    const l_v = JS_GetPropertyStr(ctx, rect, "left");
    const r_v = JS_GetPropertyStr(ctx, rect, "right");
    const t_v = JS_GetPropertyStr(ctx, rect, "top");
    const b_v = JS_GetPropertyStr(ctx, rect, "bottom");
    defer {
        JS_FreeValue(ctx, w_v);
        JS_FreeValue(ctx, h_v);
        JS_FreeValue(ctx, l_v);
        JS_FreeValue(ctx, r_v);
        JS_FreeValue(ctx, t_v);
        JS_FreeValue(ctx, b_v);
    }
    let w: f64 = 0.0;
    let h: f64 = 0.0;
    let l: f64 = 0.0;
    let r: f64 = 0.0;
    let t: f64 = 0.0;
    let b: f64 = 0.0;
    if (JS_ToFloat64(ctx, &w, w_v) != 0 || JS_ToFloat64(ctx, &h, h_v) != 0) return false;
    if (w <= 0.0 || h <= 0.0) return false;
    if (JS_ToFloat64(ctx, &l, l_v) != 0 || JS_ToFloat64(ctx, &r, r_v) != 0) return false;
    if (JS_ToFloat64(ctx, &t, t_v) != 0 || JS_ToFloat64(ctx, &b, b_v) != 0) return false;
    return vx >= l && vx <= r && vy >= t && vy <= b;
}

fn hregGetInternalShadowRoot(ctx: *JSContext, el: JSValue): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    let sr = JS_GetPropertyStr(ctx, el, "_shadowRoot");
    if (hregIsShadowRoot(ctx, sr)) return sr;
    JS_FreeValue(ctx, sr);
    sr = JS_GetPropertyStr(ctx, el, "shadowRoot");
    if (hregIsShadowRoot(ctx, sr)) return sr;
    JS_FreeValue(ctx, sr);
    return jsNull();
}

fn hregHasShadowRoot(ctx: *JSContext, el: JSValue): bool {
    const sr = hregGetInternalShadowRoot(ctx, el);
    const ok = sr.tag == JS_TAG_OBJECT;
    JS_FreeValue(ctx, sr);
    return ok;
}

fn hregSlotTreeContainsAssignedNode(ctx: *JSContext, root: JSValue, target: JSValue): bool {
    if (root.tag != JS_TAG_OBJECT) return false;
    let kids = JS_GetPropertyStr(ctx, root, "children");
    if (kids.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, kids);
        kids = JS_GetPropertyStr(ctx, root, "childNodes");
    }
    defer JS_FreeValue(ctx, kids);
    if (kids.tag != JS_TAG_OBJECT) return false;
    const klen = hregGetArrayLen(ctx, kids);
    let i: u32 = 0;
    while (i < klen) : (i += 1) {
        const k = JS_GetPropertyUint32(ctx, kids, i);
        if (hregGetIntProp(ctx, k, "nodeType", 0) == 1) {
            const tag_v = JS_GetPropertyStr(ctx, k, "localName");
            let is_slot = false;
            let tlen: usize = 0;
            const cstr = JS_ToCStringLen2(ctx, &tlen, tag_v, 0);
            if (cstr != null) {
                is_slot = std.mem.eql(u8, unsafe { cstr.?[0..tlen] }, "slot");
                JS_FreeCString(ctx, cstr);
            }
            JS_FreeValue(ctx, tag_v);
            if (is_slot) {
                const an = hregCallMethod0(ctx, k, "assignedNodes");
                if (an.tag == JS_TAG_OBJECT) {
                    const alen = hregGetArrayLen(ctx, an);
                    let ai: u32 = 0;
                    while (ai < alen) : (ai += 1) {
                        const ak = JS_GetPropertyUint32(ctx, an, ai);
                        const eq = hregStrictEq(ak, target);
                        JS_FreeValue(ctx, ak);
                        if (eq) {
                            JS_FreeValue(ctx, an);
                            JS_FreeValue(ctx, k);
                            return true;
                        }
                    }
                }
                JS_FreeValue(ctx, an);
            }
            if (hregSlotTreeContainsAssignedNode(ctx, k, target)) {
                JS_FreeValue(ctx, k);
                return true;
            }
        }
        JS_FreeValue(ctx, k);
    }
    return false;
}

fn hregIsUnslottedLightChild(ctx: *JSContext, node: JSValue): bool {
    let cur = JS_DupValue(ctx, node);
    let guard: i32 = 0;
    while (cur.tag == JS_TAG_OBJECT && guard < 128) : (guard += 1) {
        const pn = JS_GetPropertyStr(ctx, cur, "parentNode");
        if (pn.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, pn);
            JS_FreeValue(ctx, cur);
            return false;
        }
        if (hregGetIntProp(ctx, pn, "nodeType", 0) == 1) {
            const sr = hregGetInternalShadowRoot(ctx, pn);
            if (sr.tag == JS_TAG_OBJECT) {
                const aslot = JS_GetPropertyStr(ctx, cur, "assignedSlot");
                let is_slotted = aslot.tag == JS_TAG_OBJECT;
                JS_FreeValue(ctx, aslot);
                if (!is_slotted) {
                    is_slotted = hregSlotTreeContainsAssignedNode(ctx, sr, cur);
                }
                JS_FreeValue(ctx, sr);
                if (!is_slotted) {
                    JS_FreeValue(ctx, pn);
                    JS_FreeValue(ctx, cur);
                    return true;
                }
            } else {
                JS_FreeValue(ctx, sr);
            }
        }
        JS_FreeValue(ctx, cur);
        cur = pn;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn hregIsDescendantOf(ctx: *JSContext, node: JSValue, ancestor: JSValue): bool {
    if (node.tag != JS_TAG_OBJECT || ancestor.tag != JS_TAG_OBJECT) return false;
    let cur = JS_DupValue(ctx, node);
    let guard: i32 = 0;
    while (cur.tag == JS_TAG_OBJECT && guard < 128) : (guard += 1) {
        if (hregStrictEq(cur, ancestor)) {
            JS_FreeValue(ctx, cur);
            return true;
        }
        const pn = JS_GetPropertyStr(ctx, cur, "parentNode");
        JS_FreeValue(ctx, cur);
        cur = pn;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn hregPointInSiblingShadowHost(ctx: *JSContext, text_node: JSValue, vx: f64, vy: f64): bool {
    const pn = JS_GetPropertyStr(ctx, text_node, "parentNode");
    defer JS_FreeValue(ctx, pn);
    if (pn.tag != JS_TAG_OBJECT) return false;
    const cn = JS_GetPropertyStr(ctx, pn, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (cn.tag != JS_TAG_OBJECT) return false;
    const clen = hregGetArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, cn, i);
        if (hregGetIntProp(ctx, ch, "nodeType", 0) == 1 && hregHasShadowRoot(ctx, ch)) {
            const hr = hregCallMethod0(ctx, ch, "getBoundingClientRect");
            const hit = hregRectContains(ctx, hr, vx, vy);
            JS_FreeValue(ctx, hr);
            if (hit) {
                JS_FreeValue(ctx, ch);
                return true;
            }
        }
        JS_FreeValue(ctx, ch);
    }
    return false;
}

struct HregPrevBlockInfo {
    has_prev: bool,
    left: f64,
    bottom: f64,
    height: f64,
}

fn hregPrevBlockSiblingInfo(ctx: *JSContext, text_node: JSValue): HregPrevBlockInfo {
    let info = HregPrevBlockInfo{ has_prev: false, left: 0.0, bottom: 0.0, height: 0.0 };
    const pn = JS_GetPropertyStr(ctx, text_node, "parentNode");
    defer JS_FreeValue(ctx, pn);
    if (pn.tag != JS_TAG_OBJECT) return info;
    const cn = JS_GetPropertyStr(ctx, pn, "childNodes");
    defer JS_FreeValue(ctx, cn);
    if (cn.tag != JS_TAG_OBJECT) return info;
    const clen = hregGetArrayLen(ctx, cn);
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = JS_GetPropertyUint32(ctx, cn, i);
        if (hregStrictEq(ch, text_node)) {
            JS_FreeValue(ctx, ch);
            break;
        }
        if (hregGetIntProp(ctx, ch, "nodeType", 0) == 1) {
            const hr = hregCallMethod0(ctx, ch, "getBoundingClientRect");
            if (hr.tag == JS_TAG_OBJECT) {
                const l_v = JS_GetPropertyStr(ctx, hr, "left");
                const b_v = JS_GetPropertyStr(ctx, hr, "bottom");
                const w_v = JS_GetPropertyStr(ctx, hr, "width");
                const h_v = JS_GetPropertyStr(ctx, hr, "height");
                let l: f64 = 0.0;
                let b: f64 = 0.0;
                let w: f64 = 0.0;
                let h: f64 = 0.0;
                if (JS_ToFloat64(ctx, &l, l_v) == 0 && JS_ToFloat64(ctx, &b, b_v) == 0 && JS_ToFloat64(ctx, &w, w_v) == 0 && JS_ToFloat64(ctx, &h, h_v) == 0) {
                    if (w > 0.0 && h > 0.0 && (!info.has_prev || b > info.bottom)) {
                        info.has_prev = true;
                        info.left = l;
                        info.bottom = b;
                        info.height = h;
                    }
                }
                JS_FreeValue(ctx, l_v);
                JS_FreeValue(ctx, b_v);
                JS_FreeValue(ctx, w_v);
                JS_FreeValue(ctx, h_v);
            }
            JS_FreeValue(ctx, hr);
        }
        JS_FreeValue(ctx, ch);
    }
    return info;
}

fn hregRectContainsAdjusted(ctx: *JSContext, rect: JSValue, vx: f64, vy: f64, prev: HregPrevBlockInfo): bool {
    if (hregRectContains(ctx, rect, vx, vy)) return true;
    if (!prev.has_prev || rect.tag != JS_TAG_OBJECT) return false;
    const w_v = JS_GetPropertyStr(ctx, rect, "width");
    const h_v = JS_GetPropertyStr(ctx, rect, "height");
    const l_v = JS_GetPropertyStr(ctx, rect, "left");
    const t_v = JS_GetPropertyStr(ctx, rect, "top");
    defer {
        JS_FreeValue(ctx, w_v);
        JS_FreeValue(ctx, h_v);
        JS_FreeValue(ctx, l_v);
        JS_FreeValue(ctx, t_v);
    }
    let w: f64 = 0.0;
    let h: f64 = 0.0;
    let l: f64 = 0.0;
    let t: f64 = 0.0;
    if (JS_ToFloat64(ctx, &w, w_v) != 0 || JS_ToFloat64(ctx, &h, h_v) != 0) return false;
    if (w <= 0.0 || h <= 0.0) return false;
    if (JS_ToFloat64(ctx, &l, l_v) != 0 || JS_ToFloat64(ctx, &t, t_v) != 0) return false;
    if (t < prev.bottom) {
        const adj_l = if (l < prev.left) prev.left else l;
        const adj_r = adj_l + w;
        const adj_t = prev.bottom;
        const adj_h = if (prev.height > h) prev.height else h;
        const adj_b = adj_t + adj_h;
        if (vx >= adj_l && vx <= adj_r && vy >= adj_t && vy <= adj_b) return true;
    }
    return false;
}

fn hregTextSliceHitsPoint(ctx: *JSContext, doc: JSValue, text_node: JSValue, s_off: i32, e_off: i32, vx: f64, vy: f64, in_shadow_root: bool, hit_el: JSValue): bool {
    if (e_off <= s_off) return false;
    if (hregIsUnslottedLightChild(ctx, text_node)) return false;
    if (!in_shadow_root) {
        if (hit_el.tag == JS_TAG_OBJECT && hregHasShadowRoot(ctx, hit_el) && !hregIsDescendantOf(ctx, text_node, hit_el)) {
            return false;
        }
        if (hregPointInSiblingShadowHost(ctx, text_node, vx, vy)) {
            return false;
        }
    }
    const prev_blk = if (!in_shadow_root) hregPrevBlockSiblingInfo(ctx, text_node) else HregPrevBlockInfo{ has_prev: false, left: 0.0, bottom: 0.0, height: 0.0 };
    const tmp = hregCallMethod0(ctx, doc, "createRange");
    if (tmp.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, tmp);
        return false;
    }
    defer JS_FreeValue(ctx, tmp);
    const ss = hregCallMethod2(ctx, tmp, "setStart", text_node, jsInt(s_off));
    JS_FreeValue(ctx, ss);
    const se = hregCallMethod2(ctx, tmp, "setEnd", text_node, jsInt(e_off));
    JS_FreeValue(ctx, se);

    const rects = hregCallMethod0(ctx, tmp, "getClientRects");
    if (rects.tag == JS_TAG_OBJECT) {
        const rlen = hregGetArrayLen(ctx, rects);
        let ri: u32 = 0;
        while (ri < rlen) : (ri += 1) {
            const rc = JS_GetPropertyUint32(ctx, rects, ri);
            const hit = hregRectContainsAdjusted(ctx, rc, vx, vy, prev_blk);
            JS_FreeValue(ctx, rc);
            if (hit) {
                JS_FreeValue(ctx, rects);
                return true;
            }
        }
        JS_FreeValue(ctx, rects);
        if (rlen > 0) return false;
    } else {
        JS_FreeValue(ctx, rects);
    }

    const br = hregCallMethod0(ctx, tmp, "getBoundingClientRect");
    const hit = hregRectContainsAdjusted(ctx, br, vx, vy, prev_blk);
    JS_FreeValue(ctx, br);
    return hit;
}

fn hregIsSlotWithAssignedNodes(ctx: *JSContext, el: JSValue): bool {
    const tag_v = JS_GetPropertyStr(ctx, el, "localName");
    defer JS_FreeValue(ctx, tag_v);
    let len: usize = 0;
    const cstr = JS_ToCStringLen2(ctx, &len, tag_v, 0);
    if (cstr == null) return false;
    const is_slot = std.mem.eql(u8, unsafe { cstr.?[0..len] }, "slot");
    JS_FreeCString(ctx, cstr);
    if (!is_slot) return false;
    const an = hregCallMethod0(ctx, el, "assignedNodes");
    defer JS_FreeValue(ctx, an);
    return an.tag == JS_TAG_OBJECT && hregGetArrayLen(ctx, an) > 0;
}

fn hregWalkRangeHitsPoint(
    ctx: *JSContext,
    doc: JSValue,
    node: JSValue,
    sc: JSValue,
    so: i32,
    ec: JSValue,
    eo: i32,
    vx: f64,
    vy: f64,
    in_shadow_root: bool,
    hit_el: JSValue,
    in_range: *bool,
    done: *bool,
): bool {
    if (done.* || node.tag != JS_TAG_OBJECT) return false;
    const nt = hregGetIntProp(ctx, node, "nodeType", 0);
    if (nt == 3) {
        const tlen = hregGetIntProp(ctx, node, "length", 0);
        const is_s = hregStrictEq(node, sc);
        const is_e = hregStrictEq(node, ec);
        if (is_s && is_e) {
            done.* = true;
            return hregTextSliceHitsPoint(ctx, doc, node, so, eo, vx, vy, in_shadow_root, hit_el);
        }
        if (is_s) {
            in_range.* = true;
            return hregTextSliceHitsPoint(ctx, doc, node, so, tlen, vx, vy, in_shadow_root, hit_el);
        }
        if (is_e) {
            in_range.* = false;
            done.* = true;
            return hregTextSliceHitsPoint(ctx, doc, node, 0, eo, vx, vy, in_shadow_root, hit_el);
        }
        if (in_range.*) {
            return hregTextSliceHitsPoint(ctx, doc, node, 0, tlen, vx, vy, in_shadow_root, hit_el);
        }
        return false;
    }

    if (nt == 1 && hregIsSlotWithAssignedNodes(ctx, node)) {
        // Fallback children of a slot with assigned nodes are not painted.
        if (hregStrictEq(node, sc)) in_range.* = true;
        if (hregStrictEq(node, ec)) {
            in_range.* = false;
            done.* = true;
        }
        return false;
    }

    const is_s_container = hregStrictEq(node, sc);
    const is_e_container = hregStrictEq(node, ec);
    const cn = JS_GetPropertyStr(ctx, node, "childNodes");
    defer JS_FreeValue(ctx, cn);
    const clen: u32 = if (cn.tag == JS_TAG_OBJECT) hregGetArrayLen(ctx, cn) else 0;

    let ci: u32 = 0;
    while (ci <= clen) : (ci += 1) {
        const ci_i32: i32 = @intCast(ci);
        if (is_s_container && ci_i32 == so) {
            in_range.* = true;
        }
        if (is_e_container && ci_i32 == eo) {
            in_range.* = false;
            done.* = true;
            return false;
        }
        if (ci < clen) {
            const ch = JS_GetPropertyUint32(ctx, cn, ci);
            const hit = hregWalkRangeHitsPoint(ctx, doc, ch, sc, so, ec, eo, vx, vy, in_shadow_root, hit_el, in_range, done);
            JS_FreeValue(ctx, ch);
            if (hit) return true;
            if (done.*) return false;
        }
    }
    return false;
}

fn hregRangeHitsPoint(ctx: *JSContext, doc: JSValue, range_obj: JSValue, vx: f64, vy: f64, allowed_srs: []const JSValue, hit_el: JSValue): bool {
    if (range_obj.tag != JS_TAG_OBJECT) return false;
    const sc = JS_GetPropertyStr(ctx, range_obj, "startContainer");
    const ec = JS_GetPropertyStr(ctx, range_obj, "endContainer");
    defer JS_FreeValue(ctx, sc);
    defer JS_FreeValue(ctx, ec);
    if (sc.tag != JS_TAG_OBJECT || ec.tag != JS_TAG_OBJECT) return false;

    const so = hregGetIntProp(ctx, range_obj, "startOffset", 0);
    const eo = hregGetIntProp(ctx, range_obj, "endOffset", 0);
    if (hregStrictEq(sc, ec) && so == eo) return false;

    const conn_v = JS_GetPropertyStr(ctx, sc, "isConnected");
    const is_conn = jsToBool(ctx, conn_v);
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return false;

    const s_root = hregCallMethod0(ctx, sc, "getRootNode");
    const e_root = hregCallMethod0(ctx, ec, "getRootNode");
    defer JS_FreeValue(ctx, s_root);
    defer JS_FreeValue(ctx, e_root);
    if (!hregStrictEq(s_root, e_root)) return false;

    const in_shadow_root = hregIsShadowRoot(ctx, s_root);
    if (in_shadow_root) {
        let allowed = false;
        for (asr of allowed_srs) {
            if (hregStrictEq(asr, s_root)) {
                allowed = true;
                break;
            }
        }
        if (!allowed) return false;
    }

    if (hregStrictEq(sc, ec) && hregGetIntProp(ctx, sc, "nodeType", 0) == 3) {
        return hregTextSliceHitsPoint(ctx, doc, sc, so, eo, vx, vy, in_shadow_root, hit_el);
    }

    let in_range = false;
    let done = false;
    return hregWalkRangeHitsPoint(ctx, doc, s_root, sc, so, ec, eo, vx, vy, in_shadow_root, hit_el, &in_range, &done);
}

struct HighlightHitCandidate {
    hl_val: JSValue,
    priority: i32,
    reg_idx: usize,
    ranges_arr: JSValue,
}

@c fn qjs_hreg_highlights_from_point(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_highlight_registry_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*HighlightRegistryData, @ptrCast(ptr.?)) };

    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'highlightsFromPoint' on 'HighlightRegistry': 2 arguments required.");
    }
    let vx: f64 = 0.0;
    let vy: f64 = 0.0;
    if (JS_ToFloat64(ctx, &vx, unsafe { argv[0] }) != 0 || JS_ToFloat64(ctx, &vy, unsafe { argv[1] }) != 0) {
        return jsException();
    }

    const alloc = std.heap.c_allocator;
    let allowed_srs = ManagedVec<JSValue>.init(alloc);
    defer {
        for (sr_it of allowed_srs.items) JS_FreeValue(ctx, sr_it);
        allowed_srs.deinit();
    }

    if (argc >= 3) {
        const opt = unsafe { argv[2] };
        if (!jsIsUndefined(opt) && !jsIsNull(opt)) {
            if (opt.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to execute 'highlightsFromPoint' on 'HighlightRegistry': parameter 3 is not of type 'HighlightsFromPointOptions'.");
            }
            const srs = JS_GetPropertyStr(ctx, opt, "shadowRoots");
            defer JS_FreeValue(ctx, srs);
            if (!jsIsUndefined(srs) && !jsIsNull(srs)) {
                if (srs.tag != JS_TAG_OBJECT) {
                    return webidlThrowTypeError(ctx, "Failed to execute 'highlightsFromPoint' on 'HighlightRegistry': shadowRoots must be a sequence.");
                }
                const slen = hregGetArrayLen(ctx, srs);
                let si: u32 = 0;
                while (si < slen) : (si += 1) {
                    const item = JS_GetPropertyUint32(ctx, srs, si);
                    if (!hregIsShadowRoot(ctx, item)) {
                        JS_FreeValue(ctx, item);
                        return webidlThrowTypeError(ctx, "Failed to execute 'highlightsFromPoint' on 'HighlightRegistry': shadowRoots items must be ShadowRoot instances.");
                    }
                    allowed_srs.push(item) catch {
                        JS_FreeValue(ctx, item);
                    };
                }
            }
        }
    }

    const out = JS_NewArray(ctx);
    if (!std.math.isFinite(vx) || !std.math.isFinite(vy)) return out;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = JS_GetPropertyStr(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return out;

    const hit_el = hregCallMethod2(ctx, doc, "elementFromPoint", jsFloat(vx), jsFloat(vy));
    defer JS_FreeValue(ctx, hit_el);

    let hits = ManagedVec<HighlightHitCandidate>.init(alloc);
    defer {
        for (h of hits.items) {
            JS_FreeValue(ctx, h.ranges_arr);
        }
        hits.deinit();
    }

    let ei: usize = 0;
    while (ei < data.entries.items.len) : (ei += 1) {
        const ent = data.entries.items[ei];
        const hl_ptr = JS_GetOpaque(ent.val, g_highlight_class_id);
        if (hl_ptr == null) continue;
        const hl_data = unsafe { @as(*HighlightData, @ptrCast(hl_ptr.?)) };

        let matched_arr = jsUndefined();
        let m_count: u32 = 0;
        for (rng of hl_data.items.items) {
            if (hregRangeHitsPoint(ctx, doc, rng, vx, vy, allowed_srs.items, hit_el)) {
                if (matched_arr.tag != JS_TAG_OBJECT) {
                    matched_arr = JS_NewArray(ctx);
                }
                * = JS_SetPropertyUint32(ctx, matched_arr, m_count, JS_DupValue(ctx, rng));
                m_count += 1;
            }
        }
        if (m_count > 0) {
            hits.push(HighlightHitCandidate{
                hl_val: ent.val,
                priority: hl_data.priority,
                reg_idx: ei,
                ranges_arr: matched_arr,
            }) catch {
                JS_FreeValue(ctx, matched_arr);
            };
        }
    }

    // Sort by priority DESC, then registration index DESC (later registered on top)
    let si: usize = 1;
    while (si < hits.items.len) : (si += 1) {
        const key = hits.items[si];
        let sj: usize = si;
        while (sj > 0) {
            const prev = hits.items[sj - 1];
            const should_swap = (key.priority > prev.priority) || (key.priority == prev.priority && key.reg_idx > prev.reg_idx);
            if (!should_swap) break;
            hits.items[sj] = prev;
            sj -= 1;
        }
        hits.items[sj] = key;
    }

    let oi: u32 = 0;
    for (h of hits.items) {
        const res_obj = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, res_obj, "highlight", JS_DupValue(ctx, h.hl_val));
        * = JS_SetPropertyStr(ctx, res_obj, "ranges", JS_DupValue(ctx, h.ranges_arr));
        * = JS_SetPropertyUint32(ctx, out, oi, res_obj);
        oi += 1;
    }
    return out;
}

// ---------------------------------------------------------------------------
// 3. TaskSignal & TaskController (Prioritized Task Scheduling API)
// ---------------------------------------------------------------------------

// Priority codes:
//   0 = "user-blocking"
//   1 = "user-visible" (default)
//   2 = "background"
fn priorityCodeToStr(code: u8): []const u8 {
    if (code == 0) return "user-blocking";
    if (code == 2) return "background";
    return "user-visible";
}

fn parseTaskPriority(s: []const u8): u8? {
    if (std.mem.eql(u8, s, "user-blocking")) return 0;
    if (std.mem.eql(u8, s, "user-visible")) return 1;
    if (std.mem.eql(u8, s, "background")) return 2;
    return null;
}

struct TaskSignalData {
    aborted: bool,
    reason: JSValue,
    onabort: JSValue,
    priority: u8,
    onprioritychange: JSValue,
    priority_changing: bool,
    dependents: ManagedVec<JSValue>,
}

struct TaskControllerData {
    signal: JSValue,
}

@c fn qjs_tasksignal_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_tasksignal_class_id)) {
        const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.reason);
        JS_FreeValueRT(rt, data.onabort);
        JS_FreeValueRT(rt, data.onprioritychange);
        for (dep of data.dependents.items) {
            JS_FreeValueRT(rt, dep);
        }
        data.dependents.deinit();
        // QuickJS opaque state object released by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_tasksignal_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_tasksignal_class_id)) {
        const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.reason, mark_func);
        JS_MarkValue(rt, data.onabort, mark_func);
        JS_MarkValue(rt, data.onprioritychange, mark_func);
        for (dep of data.dependents.items) {
            JS_MarkValue(rt, dep, mark_func);
        }
    }
}

fn createTaskSignalObj(ctx: *JSContext, priority: u8): JSValue {
    const obj = JS_NewObjectClass(ctx, g_tasksignal_class_id);
    if (jsIsException(obj)) return obj;
    // QuickJS opaque state object released by GC finalizer (`qjs_tasksignal_finalizer`).
    let data = unsafe { std.heap.c_allocator.create(TaskSignalData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = TaskSignalData{
        aborted: false,
        reason: jsUndefined(),
        onabort: jsUndefined(),
        priority: priority,
        onprioritychange: jsUndefined(),
        priority_changing: false,
        dependents: ManagedVec<JSValue>.init(std.heap.c_allocator),
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

fn dispatchSignalEvent(ctx: *JSContext, sig_obj: JSValue, handler: JSValue, evt: JSValue) {
    if (JS_IsFunction(ctx, handler)) {
        let args: [1]JSValue = [evt];
        const r = unsafe { JS_Call(ctx, handler, sig_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
    const disp_fn = unsafe { JS_GetPropertyStr(ctx, sig_obj, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp_fn);
    if (JS_IsFunction(ctx, disp_fn)) {
        let args: [1]JSValue = [evt];
        const r = unsafe { JS_Call(ctx, disp_fn, sig_obj, 1, @ptrCast(&args[0])) };
        if (jsIsException(r)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
    }
}

fn abortTaskSignalInternal(ctx: *JSContext, sig_obj: JSValue, reason_arg: JSValue) {
    const ptr = JS_GetOpaque(sig_obj, g_tasksignal_class_id);
    if (ptr == null) return;
    const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr.?)) };
    if (data.aborted) return;

    data.aborted = true;
    JS_FreeValue(ctx, data.reason);
    if (jsIsUndefined(reason_arg)) {
        data.reason = createDOMExceptionValue(ctx, "The task was aborted.", "AbortError");
    } else {
        data.reason = JS_DupValue(ctx, reason_arg);
    }

    const evt = createEventValue(ctx, "abort");
    if (!jsIsUndefined(evt)) {
        dispatchSignalEvent(ctx, sig_obj, data.onabort, evt);
        JS_FreeValue(ctx, evt);
    }

    for (dep of data.dependents.items) {
        abortTaskSignalInternal(ctx, dep, data.reason);
    }
}

@c fn qjs_tasksignal_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_tasksignal_get_aborted(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_tasksignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr.?)) };
    return jsBool(data.aborted);
}

@c fn qjs_tasksignal_get_reason(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_tasksignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.reason);
}

@c fn qjs_tasksignal_get_onabort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_tasksignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr.?)) };
    if (JS_IsFunction(ctx, data.onabort)) return JS_DupValue(ctx, data.onabort);
    return jsNull();
}

@c fn qjs_tasksignal_set_onabort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_tasksignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.onabort);
    if (argc >= 1) {
        const arg0 = unsafe { argv[0] };
        if (JS_IsFunction(ctx, arg0)) {
            data.onabort = JS_DupValue(ctx, arg0);
        } else {
            data.onabort = jsUndefined();
        }
    } else {
        data.onabort = jsUndefined();
    }
    return jsUndefined();
}

@c fn qjs_tasksignal_get_priority(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_tasksignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, priorityCodeToStr(data.priority));
}

@c fn qjs_tasksignal_get_onprioritychange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_tasksignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr.?)) };
    if (JS_IsFunction(ctx, data.onprioritychange)) return JS_DupValue(ctx, data.onprioritychange);
    return jsNull();
}

@c fn qjs_tasksignal_set_onprioritychange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_tasksignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr.?)) };
    JS_FreeValue(ctx, data.onprioritychange);
    if (argc >= 1) {
        const arg0 = unsafe { argv[0] };
        if (JS_IsFunction(ctx, arg0)) {
            data.onprioritychange = JS_DupValue(ctx, arg0);
        } else {
            data.onprioritychange = jsUndefined();
        }
    } else {
        data.onprioritychange = jsUndefined();
    }
    return jsUndefined();
}

@c fn qjs_tasksignal_throw_if_aborted(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_tasksignal_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskSignalData, @ptrCast(ptr.?)) };
    if (data.aborted) {
        return JS_Throw(ctx, JS_DupValue(ctx, data.reason));
    }
    return jsUndefined();
}

@c fn qjs_tasksignal_source_abort_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const composite = unsafe { func_data[0] };
    const src = unsafe { func_data[1] };
    const reason = unsafe { JS_GetPropertyStr(ctx, src, "reason") };
    abortTaskSignalInternal(ctx, composite, reason);
    JS_FreeValue(ctx, reason);
    return jsUndefined();
}

@c fn qjs_tasksignal_any(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'TaskSignal': 1 argument required, but only 0 present.");
    }
    const signals_arg = unsafe { argv[0] };
    if (!JS_IsArray(signals_arg)) {
        return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'TaskSignal': parameter 1 is not an array.");
    }

    let prio: u8 = 1; // "user-visible"
    if (argc >= 2) {
        const init_val = unsafe { argv[1] };
        if (!jsIsUndefined(init_val) && !jsIsNull(init_val)) {
            if (init_val.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'TaskSignal': parameter 2 ('init') is not an object.");
            }
            const p_val = unsafe { JS_GetPropertyStr(ctx, init_val, "priority") };
            if (jsIsException(p_val)) return p_val;
            defer JS_FreeValue(ctx, p_val);
            if (!jsIsUndefined(p_val)) {
                if (JS_GetOpaque(p_val, g_tasksignal_class_id) != null) {
                    const src_ts = unsafe { @as(*TaskSignalData, @ptrCast(JS_GetOpaque(p_val, g_tasksignal_class_id).?)) };
                    prio = src_ts.priority;
                } else {
                    let plen: usize = 0;
                    const pcstr = JS_ToCStringLen2(ctx, &plen, p_val, 0);
                    if (pcstr == null) return jsException();
                    const parsed = parseTaskPriority(unsafe { pcstr.?[0..plen] });
                    JS_FreeCString(ctx, pcstr);
                    if (parsed == null) {
                        return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'TaskSignal': invalid TaskPriority.");
                    }
                    prio = parsed.?;
                }
            }
        }
    }

    const len_val = unsafe { JS_GetPropertyStr(ctx, signals_arg, "length") };
    defer JS_FreeValue(ctx, len_val);
    let len_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &len_f, len_val) != 0) return jsException();
    const count = @as(u32, @intFromFloat(len_f));

    const composite = createTaskSignalObj(ctx, prio);
    if (jsIsException(composite)) return composite;

    let i: u32 = 0;
    while (i < count) : (i += 1) {
        const s = JS_GetPropertyUint32(ctx, signals_arg, i);
        if (jsIsException(s)) {
            JS_FreeValue(ctx, composite);
            return s;
        }
        defer JS_FreeValue(ctx, s);
        if (s.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, composite);
            return webidlThrowTypeError(ctx, "Failed to execute 'any' on 'TaskSignal': element is not an AbortSignal.");
        }
        const aborted_val = unsafe { JS_GetPropertyStr(ctx, s, "aborted") };
        if (jsIsException(aborted_val)) {
            JS_FreeValue(ctx, composite);
            return aborted_val;
        }
        const is_aborted = jsToBool(ctx, aborted_val);
        JS_FreeValue(ctx, aborted_val);
        if (is_aborted) {
            const reason_val = unsafe { JS_GetPropertyStr(ctx, s, "reason") };
            abortTaskSignalInternal(ctx, composite, reason_val);
            JS_FreeValue(ctx, reason_val);
            return composite;
        }
    }

    i = 0;
    while (i < count) : (i += 1) {
        const s = JS_GetPropertyUint32(ctx, signals_arg, i);
        if (jsIsException(s)) continue;
        defer JS_FreeValue(ctx, s);
        if (ts_ptr := JS_GetOpaque(s, g_tasksignal_class_id)) {
            const ts_data = unsafe { @as(*TaskSignalData, @ptrCast(ts_ptr)) };
            ts_data.dependents.push(JS_DupValue(ctx, composite)) catch {};
        } else {
            const add_fn = unsafe { JS_GetPropertyStr(ctx, s, "addEventListener") };
            defer JS_FreeValue(ctx, add_fn);
            if (JS_IsFunction(ctx, add_fn)) {
                let fdata: [2]JSValue = [composite, s];
                const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_tasksignal_source_abort_cb, "onSourceAbort", 0, 0, 2, @ptrCast(&fdata[0])) };
                const evt_name = newJsStr(ctx, "abort");
                let add_args: [2]JSValue = [evt_name, cb];
                const r = unsafe { JS_Call(ctx, add_fn, s, 2, @ptrCast(&add_args[0])) };
                JS_FreeValue(ctx, evt_name);
                JS_FreeValue(ctx, cb);
                if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
            }
        }
    }
    return composite;
}

// TaskController
@c fn qjs_taskcontroller_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_taskcontroller_class_id)) {
        const data = unsafe { @as(*TaskControllerData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.signal);
        // QuickJS opaque state object released by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_taskcontroller_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_taskcontroller_class_id)) {
        const data = unsafe { @as(*TaskControllerData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.signal, mark_func);
    }
}

@c fn qjs_taskcontroller_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'TaskController': Please use the 'new' operator.");
    }
    let prio: u8 = 1; // "user-visible"
    if (argc >= 1) {
        const init_val = unsafe { argv[0] };
        if (!jsIsUndefined(init_val) && !jsIsNull(init_val)) {
            if (init_val.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to construct 'TaskController': parameter 1 ('init') is not an object.");
            }
            const p_val = unsafe { JS_GetPropertyStr(ctx, init_val, "priority") };
            if (jsIsException(p_val)) return p_val;
            defer JS_FreeValue(ctx, p_val);
            if (!jsIsUndefined(p_val)) {
                let len: usize = 0;
                const cstr = JS_ToCStringLen2(ctx, &len, p_val, 0);
                if (cstr == null) return jsException();
                const parsed = parseTaskPriority(unsafe { cstr.?[0..len] });
                JS_FreeCString(ctx, cstr);
                if (parsed == null) {
                    return webidlThrowTypeError(ctx, "Failed to construct 'TaskController': invalid TaskPriority.");
                }
                prio = parsed.?;
            }
        }
    }

    const obj = JS_NewObjectClass(ctx, g_taskcontroller_class_id);
    if (jsIsException(obj)) return obj;
    const sig = createTaskSignalObj(ctx, prio);
    if (jsIsException(sig)) {
        JS_FreeValue(ctx, obj);
        return sig;
    }
    // QuickJS opaque state object released by GC finalizer (`qjs_taskcontroller_finalizer`).
    let data = unsafe { std.heap.c_allocator.create(TaskControllerData) } catch {
        JS_FreeValue(ctx, sig);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = TaskControllerData{
        signal: sig,
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

@c fn qjs_taskcontroller_get_signal(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_taskcontroller_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskControllerData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.signal);
}

@c fn qjs_taskcontroller_abort(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_taskcontroller_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskControllerData, @ptrCast(ptr.?)) };
    const reason_arg = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    abortTaskSignalInternal(ctx, data.signal, reason_arg);
    return jsUndefined();
}

@c fn qjs_taskcontroller_set_priority(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_taskcontroller_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*TaskControllerData, @ptrCast(ptr.?)) };
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setPriority' on 'TaskController': 1 argument required, but only 0 present.");
    }
    let len: usize = 0;
    const cstr = unsafe { JS_ToCStringLen2(ctx, &len, argv[0], 0) };
    if (cstr == null) return jsException();
    const parsed = parseTaskPriority(unsafe { cstr.?[0..len] });
    JS_FreeCString(ctx, cstr);
    if (parsed == null) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setPriority' on 'TaskController': invalid TaskPriority.");
    }
    const new_prio = parsed.?;

    const sig_ptr = JS_GetOpaque(data.signal, g_tasksignal_class_id);
    if (sig_ptr == null) return jsUndefined();
    const sig_data = unsafe { @as(*TaskSignalData, @ptrCast(sig_ptr.?)) };
    if (sig_data.priority_changing) {
        return webidlThrowDOMException(ctx, "Cannot change priority while prioritychange event is being dispatched.", "NotAllowedError");
    }
    if (sig_data.priority == new_prio) {
        return jsUndefined();
    }

    const prev_prio = sig_data.priority;
    sig_data.priority = new_prio;
    sig_data.priority_changing = true;

    const evt = createEventValue(ctx, "prioritychange");
    if (!jsIsUndefined(evt)) {
        * = unsafe { JS_DefinePropertyValueStr(ctx, evt, "previousPriority", newJsStr(ctx, priorityCodeToStr(prev_prio)), JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE) };
        dispatchSignalEvent(ctx, data.signal, sig_data.onprioritychange, evt);
        JS_FreeValue(ctx, evt);
    }

    sig_data.priority_changing = false;
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// 4. Scheduler (window.scheduler)
// ---------------------------------------------------------------------------

struct SchedulerTask {
    cb: JSValue,
    resolve: JSValue,
    reject: JSValue,
    signal: JSValue,
    on_abort_fn: JSValue,
    delay_timer_id: JSValue,
    initiator_url: JSValue,
    priority: u8,
    aborted: bool,
    is_yield: bool,
}

fn getCurrentInitiatorUrl(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return jsUndefined();

    const cur_script = unsafe { JS_GetPropertyStr(ctx, doc, "_currentScript") };
    defer JS_FreeValue(ctx, cur_script);
    if (cur_script.tag == JS_TAG_OBJECT) {
        const src_val = unsafe { JS_GetPropertyStr(ctx, cur_script, "src") };
        if (jsIsException(src_val)) {
            clearPendingException(ctx);
        } else if (!jsIsUndefined(src_val) && !jsIsNull(src_val)) {
            let len: usize = 0;
            const cstr = JS_ToCStringLen2(ctx, &len, src_val, 0);
            if (cstr != null) {
                const ok = len > 0;
                JS_FreeCString(ctx, cstr);
                if (ok) return src_val;
            } else {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, src_val);
        } else {
            JS_FreeValue(ctx, src_val);
        }
    }
    return jsUndefined();
}

struct SchedulerData {
    q_blocking: ManagedVec<*SchedulerTask!>,
    q_visible: ManagedVec<*SchedulerTask!>,
    q_background: ManagedVec<*SchedulerTask!>,
    delayed: ManagedVec<*SchedulerTask!>,
    drain_timer_id: JSValue,
    drain_fn: JSValue,
}

fn freeSchedulerTaskRT(rt: *JSRuntime, task: *SchedulerTask!) {
    JS_FreeValueRT(rt, task.cb);
    JS_FreeValueRT(rt, task.resolve);
    JS_FreeValueRT(rt, task.reject);
    JS_FreeValueRT(rt, task.signal);
    JS_FreeValueRT(rt, task.on_abort_fn);
    JS_FreeValueRT(rt, task.delay_timer_id);
    JS_FreeValueRT(rt, task.initiator_url);
    // SchedulerTask is heap-allocated for QuickJS async queue lifetime.
    unsafe { std.heap.c_allocator.destroy(task); }
}

fn markSchedulerTask(rt: *JSRuntime, task: *SchedulerTask!, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    JS_MarkValue(rt, task.cb, mark_func);
    JS_MarkValue(rt, task.resolve, mark_func);
    JS_MarkValue(rt, task.reject, mark_func);
    JS_MarkValue(rt, task.signal, mark_func);
    JS_MarkValue(rt, task.on_abort_fn, mark_func);
    JS_MarkValue(rt, task.delay_timer_id, mark_func);
    JS_MarkValue(rt, task.initiator_url, mark_func);
}

@c fn qjs_scheduler_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_scheduler_class_id)) {
        const data = unsafe { @as(*SchedulerData, @ptrCast(ptr)) };
        for (t of data.q_blocking.items) freeSchedulerTaskRT(rt, t);
        for (t of data.q_visible.items) freeSchedulerTaskRT(rt, t);
        for (t of data.q_background.items) freeSchedulerTaskRT(rt, t);
        for (t of data.delayed.items) freeSchedulerTaskRT(rt, t);
        data.q_blocking.deinit();
        data.q_visible.deinit();
        data.q_background.deinit();
        data.delayed.deinit();
        JS_FreeValueRT(rt, data.drain_timer_id);
        JS_FreeValueRT(rt, data.drain_fn);
        // QuickJS opaque state object released by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_scheduler_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_scheduler_class_id)) {
        const data = unsafe { @as(*SchedulerData, @ptrCast(ptr)) };
        for (t of data.q_blocking.items) markSchedulerTask(rt, t, mark_func);
        for (t of data.q_visible.items) markSchedulerTask(rt, t, mark_func);
        for (t of data.q_background.items) markSchedulerTask(rt, t, mark_func);
        for (t of data.delayed.items) markSchedulerTask(rt, t, mark_func);
        JS_MarkValue(rt, data.drain_timer_id, mark_func);
        JS_MarkValue(rt, data.drain_fn, mark_func);
    }
}

fn schedulerHasPending(data: *const SchedulerData): bool {
    return data.q_blocking.items.len > 0 || data.q_visible.items.len > 0 || data.q_background.items.len > 0;
}

fn scheduleSchedulerDrain(ctx: *JSContext, sched_obj: JSValue, data: *SchedulerData) {
    if (!jsIsUndefined(data.drain_timer_id) && !jsIsNull(data.drain_timer_id)) {
        let tid_val: f64 = 0.0;
        if (JS_ToFloat64(ctx, &tid_val, data.drain_timer_id) == 0 && tid_val != 0.0) {
            return;
        }
    }
    if (!schedulerHasPending(data)) return;
    if (jsIsUndefined(data.drain_fn)) {
        let fdata: [1]JSValue = [sched_obj];
        data.drain_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_scheduler_drain_cb, "schedulerDrain", 0, 0, 1, @ptrCast(&fdata[0])) };
    }
    JS_FreeValue(ctx, data.drain_timer_id);
    data.drain_timer_id = callGlobalSetTimeout(ctx, data.drain_fn, 0.0);
}

fn getSignalAbortReason(ctx: *JSContext, sig: JSValue): JSValue {
    const r = unsafe { JS_GetPropertyStr(ctx, sig, "reason") };
    if (jsIsException(r)) {
        clearPendingException(ctx);
        return createDOMExceptionValue(ctx, "The task was aborted.", "AbortError");
    }
    if (jsIsUndefined(r)) {
        return createDOMExceptionValue(ctx, "The task was aborted.", "AbortError");
    }
    return r;
}

fn isSignalAborted(ctx: *JSContext, sig: JSValue): bool {
    if (jsIsUndefined(sig) || jsIsNull(sig)) return false;
    const v = unsafe { JS_GetPropertyStr(ctx, sig, "aborted") };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return false;
    }
    const b = jsToBool(ctx, v);
    JS_FreeValue(ctx, v);
    return b;
}

@c fn qjs_scheduler_drain_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const sched_obj = unsafe { func_data[0] };
    const ptr = JS_GetOpaque(sched_obj, g_scheduler_class_id);
    if (ptr == null) return jsUndefined();
    const data = unsafe { @as(*SchedulerData, @ptrCast(ptr.?)) };

    JS_FreeValue(ctx, data.drain_timer_id);
    data.drain_timer_id = jsInt(0);

    // Pop first non-aborted task; clean up any aborted tasks safely with ctx
    let next_task: (*SchedulerTask!)? = null;
    while (data.q_blocking.items.len > 0) {
        const t = data.q_blocking.orderedRemove(0).?;
        if (!t.aborted) {
            next_task = t;
            break;
        }
        JS_FreeValue(ctx, t.cb);
        JS_FreeValue(ctx, t.resolve);
        JS_FreeValue(ctx, t.reject);
        JS_FreeValue(ctx, t.signal);
        JS_FreeValue(ctx, t.on_abort_fn);
        JS_FreeValue(ctx, t.delay_timer_id);
        JS_FreeValue(ctx, t.initiator_url);
        unsafe { std.heap.c_allocator.destroy(t); }
    }
    if (next_task == null) {
        while (data.q_visible.items.len > 0) {
            const t = data.q_visible.orderedRemove(0).?;
            if (!t.aborted) {
                next_task = t;
                break;
            }
            JS_FreeValue(ctx, t.cb);
            JS_FreeValue(ctx, t.resolve);
            JS_FreeValue(ctx, t.reject);
            JS_FreeValue(ctx, t.signal);
            JS_FreeValue(ctx, t.on_abort_fn);
            JS_FreeValue(ctx, t.delay_timer_id);
            JS_FreeValue(ctx, t.initiator_url);
            unsafe { std.heap.c_allocator.destroy(t); }
        }
    }
    if (next_task == null) {
        while (data.q_background.items.len > 0) {
            const t = data.q_background.orderedRemove(0).?;
            if (!t.aborted) {
                next_task = t;
                break;
            }
            JS_FreeValue(ctx, t.cb);
            JS_FreeValue(ctx, t.resolve);
            JS_FreeValue(ctx, t.reject);
            JS_FreeValue(ctx, t.signal);
            JS_FreeValue(ctx, t.on_abort_fn);
            JS_FreeValue(ctx, t.delay_timer_id);
            JS_FreeValue(ctx, t.initiator_url);
            unsafe { std.heap.c_allocator.destroy(t); }
        }
    }

    if (schedulerHasPending(data)) {
        scheduleSchedulerDrain(ctx, sched_obj, data);
    }

    if (next_task == null) return jsUndefined();
    const task = next_task.?;

    if (!jsIsUndefined(task.signal) && !jsIsNull(task.signal) && !jsIsUndefined(task.on_abort_fn)) {
        const rem_fn = unsafe { JS_GetPropertyStr(ctx, task.signal, "removeEventListener") };
        if (JS_IsFunction(ctx, rem_fn)) {
            const evt_name = newJsStr(ctx, "abort");
            let rargs: [2]JSValue = [evt_name, task.on_abort_fn];
            const r = unsafe { JS_Call(ctx, rem_fn, task.signal, 2, @ptrCast(&rargs[0])) };
            JS_FreeValue(ctx, evt_name);
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, rem_fn);
    }

    if (isSignalAborted(ctx, task.signal)) {
        const reason = getSignalAbortReason(ctx, task.signal);
        let rej_args: [1]JSValue = [reason];
        const r = unsafe { JS_Call(ctx, task.reject, jsUndefined(), 1, @ptrCast(&rej_args[0])) };
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, reason);
    } else if (task.is_yield) {
        let res_args: [1]JSValue = [jsUndefined()];
        const r = unsafe { JS_Call(ctx, task.resolve, jsUndefined(), 1, @ptrCast(&res_args[0])) };
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    } else {
        const global = JS_GetGlobalObject(ctx);
        const has_init = !jsIsUndefined(task.initiator_url) && !jsIsNull(task.initiator_url);
        let prev_init = jsUndefined();
        if (has_init) {
            prev_init = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_current_initiator_url") };
            if (jsIsException(prev_init)) {
                clearPendingException(ctx);
                prev_init = jsUndefined();
            }
            * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_current_initiator_url", JS_DupValue(ctx, task.initiator_url)) };
        }
        let dummy: [1]JSValue = [jsUndefined()];
        const cb_res = unsafe { JS_Call(ctx, task.cb, jsUndefined(), 0, @ptrCast(&dummy[0])) };
        if (has_init) {
            * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_current_initiator_url", prev_init) };
        }
        JS_FreeValue(ctx, global);
        if (jsIsException(cb_res)) {
            const exc = JS_GetException(ctx);
            let rej_args: [1]JSValue = [exc];
            const r = unsafe { JS_Call(ctx, task.reject, jsUndefined(), 1, @ptrCast(&rej_args[0])) };
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, exc);
        } else {
            let res_args: [1]JSValue = [cb_res];
            const r = unsafe { JS_Call(ctx, task.resolve, jsUndefined(), 1, @ptrCast(&res_args[0])) };
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
            JS_FreeValue(ctx, cb_res);
        }
    }

    JS_FreeValue(ctx, task.cb);
    JS_FreeValue(ctx, task.resolve);
    JS_FreeValue(ctx, task.reject);
    JS_FreeValue(ctx, task.signal);
    JS_FreeValue(ctx, task.on_abort_fn);
    JS_FreeValue(ctx, task.delay_timer_id);
    JS_FreeValue(ctx, task.initiator_url);
    unsafe { std.heap.c_allocator.destroy(task); }
    return jsUndefined();
}

fn markTaskAborted(ctx: *JSContext, task: *SchedulerTask) {
    task.*.aborted = true;
    const tid = task.*.delay_timer_id;
    task.*.delay_timer_id = jsInt(0);
    if (!jsIsUndefined(tid) && !jsIsNull(tid)) {
        callGlobalClearTimeout(ctx, tid);
        JS_FreeValue(ctx, tid);
    }
}

@c fn qjs_scheduler_task_abort_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const sched_obj = unsafe { func_data[0] };
    const task_ptr_val = unsafe { func_data[1] };
    let ptr_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &ptr_f, task_ptr_val) != 0) return jsUndefined();
    const task_addr = @as(usize, @intFromFloat(ptr_f));
    if (task_addr == 0) return jsUndefined();
    const raw_p: *! = unsafe { @ptrFromInt(task_addr) };
    let task = unsafe { @as(*SchedulerTask, @ptrCast(raw_p)) };

    if (task.aborted) return jsUndefined();
    markTaskAborted(ctx, task);

    if (!jsIsUndefined(task.signal) && !jsIsNull(task.signal) && !jsIsUndefined(task.on_abort_fn)) {
        const rem_fn = unsafe { JS_GetPropertyStr(ctx, task.signal, "removeEventListener") };
        if (JS_IsFunction(ctx, rem_fn)) {
            const evt_name = newJsStr(ctx, "abort");
            let rargs: [2]JSValue = [evt_name, task.on_abort_fn];
            const r = unsafe { JS_Call(ctx, rem_fn, task.signal, 2, @ptrCast(&rargs[0])) };
            JS_FreeValue(ctx, evt_name);
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, rem_fn);
    }

    const reason = getSignalAbortReason(ctx, task.signal);
    let rej_args: [1]JSValue = [reason];
    const r = unsafe { JS_Call(ctx, task.reject, jsUndefined(), 1, @ptrCast(&rej_args[0])) };
    if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, reason);

    * = sched_obj;
    return jsUndefined();
}

@c fn qjs_scheduler_delay_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const sched_obj = unsafe { func_data[0] };
    const task_ptr_val = unsafe { func_data[1] };
    const s_ptr = JS_GetOpaque(sched_obj, g_scheduler_class_id);
    if (s_ptr == null) return jsUndefined();
    const data = unsafe { @as(*SchedulerData, @ptrCast(s_ptr.?)) };

    let ptr_f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &ptr_f, task_ptr_val) != 0) return jsUndefined();
    const task_addr = @as(usize, @intFromFloat(ptr_f));
    if (task_addr == 0) return jsUndefined();

    let found_idx: usize? = null;
    let i: usize = 0;
    while (i < data.delayed.items.len) : (i += 1) {
        if (unsafe { @intFromPtr(data.delayed.items[i]) } == task_addr) {
            found_idx = i;
            break;
        }
    }
    if (found_idx == null) return jsUndefined();
    let task = data.delayed.orderedRemove(found_idx.?) orelse return jsUndefined();
    JS_FreeValue(ctx, task.delay_timer_id);
    task.*.delay_timer_id = jsInt(0);

    if (task.aborted) {
        JS_FreeValue(ctx, task.cb);
        JS_FreeValue(ctx, task.resolve);
        JS_FreeValue(ctx, task.reject);
        JS_FreeValue(ctx, task.signal);
        JS_FreeValue(ctx, task.on_abort_fn);
        JS_FreeValue(ctx, task.delay_timer_id);
        unsafe { std.heap.c_allocator.destroy(task); }
        return jsUndefined();
    }

    if (task.priority == 0) {
        data.q_blocking.push(task) catch {};
    } else if (task.priority == 2) {
        data.q_background.push(task) catch {};
    } else {
        data.q_visible.push(task) catch {};
    }
    scheduleSchedulerDrain(ctx, sched_obj, data);
    return jsUndefined();
}

@c fn qjs_scheduler_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn createSchedulerObj(ctx: *JSContext): JSValue {
    const obj = JS_NewObjectClass(ctx, g_scheduler_class_id);
    if (jsIsException(obj)) return obj;
    // QuickJS opaque state object released by GC finalizer (`qjs_scheduler_finalizer`).
    let data = unsafe { std.heap.c_allocator.create(SchedulerData) } catch {
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = SchedulerData{
        q_blocking: ManagedVec<*SchedulerTask!>.init(std.heap.c_allocator),
        q_visible: ManagedVec<*SchedulerTask!>.init(std.heap.c_allocator),
        q_background: ManagedVec<*SchedulerTask!>.init(std.heap.c_allocator),
        delayed: ManagedVec<*SchedulerTask!>.init(std.heap.c_allocator),
        drain_timer_id: jsInt(0),
        drain_fn: jsUndefined(),
    };
    unsafe { JS_SetOpaque(obj, @ptrCast(data)); }
    return obj;
}

fn rejectPromiseWithTypeError(ctx: *JSContext, resolving: *const [2]JSValue, msg: []const u8) {
    const err_obj = createTypeErrorValue(ctx, msg);
    let args: [1]JSValue = [err_obj];
    const r = unsafe { JS_Call(ctx, resolving[1], jsUndefined(), 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, err_obj);
    JS_FreeValue(ctx, resolving[0]);
    JS_FreeValue(ctx, resolving[1]);
}

@c fn qjs_scheduler_post_task(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_scheduler_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SchedulerData, @ptrCast(ptr.?)) };

    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&resolving[0])) };
    if (jsIsException(promise)) return promise;

    const cb = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (!JS_IsFunction(ctx, cb)) {
        rejectPromiseWithTypeError(ctx, &resolving, "Failed to execute 'postTask' on 'Scheduler': parameter 1 is not of type 'Function'.");
        return promise;
    }

    let sig = jsUndefined();
    let prio: u8 = 1; // "user-visible"
    let has_explicit_prio = false;
    let delay_ms: f64 = 0.0;

    if (argc >= 2) {
        const opts = unsafe { argv[1] };
        if (!jsIsUndefined(opts) && !jsIsNull(opts)) {
            if (opts.tag != JS_TAG_OBJECT) {
                rejectPromiseWithTypeError(ctx, &resolving, "Failed to execute 'postTask' on 'Scheduler': parameter 2 ('options') is not an object.");
                return promise;
            }

        const sig_val = unsafe { JS_GetPropertyStr(ctx, opts, "signal") };
        if (jsIsException(sig_val)) {
            clearPendingException(ctx);
            rejectPromiseWithTypeError(ctx, &resolving, "Failed to execute 'postTask' on 'Scheduler': Failed to read the 'signal' property from 'SchedulerPostTaskOptions'.");
            return promise;
        }
        if (!jsIsUndefined(sig_val) && !jsIsNull(sig_val)) {
            if (sig_val.tag != JS_TAG_OBJECT || !hasPropDefined(ctx, sig_val, "aborted")) {
                JS_FreeValue(ctx, sig_val);
                rejectPromiseWithTypeError(ctx, &resolving, "Failed to execute 'postTask' on 'Scheduler': Failed to read the 'signal' property from 'SchedulerPostTaskOptions': Failed to convert value to 'AbortSignal'.");
                return promise;
            }
            sig = JS_DupValue(ctx, sig_val);
            JS_FreeValue(ctx, sig_val);
        } else {
            JS_FreeValue(ctx, sig_val);
        }

        const prio_val = unsafe { JS_GetPropertyStr(ctx, opts, "priority") };
        if (jsIsException(prio_val)) {
            clearPendingException(ctx);
            JS_FreeValue(ctx, sig);
            rejectPromiseWithTypeError(ctx, &resolving, "Failed to execute 'postTask' on 'Scheduler': Failed to read 'priority'.");
            return promise;
        }
        if (!jsIsUndefined(prio_val)) {
            let plen: usize = 0;
            const pcstr = JS_ToCStringLen2(ctx, &plen, prio_val, 0);
            if (pcstr == null) {
                clearPendingException(ctx);
                JS_FreeValue(ctx, prio_val);
                JS_FreeValue(ctx, sig);
                rejectPromiseWithTypeError(ctx, &resolving, "Failed to execute 'postTask' on 'Scheduler': invalid TaskPriority.");
                return promise;
            }
            const pstr = unsafe { pcstr.?[0..plen] };
            const parsed = parseTaskPriority(pstr);
            if (parsed == null) {
                let msg_ob = OwnedBytes.init(std.heap.c_allocator);
                defer msg_ob.deinit();
                msg_ob.appendFmt(
                    "Failed to execute 'postTask' on 'Scheduler': The provided value '{s}' is not a valid enum value of type TaskPriority.",
                    .{ pstr },
                ) catch {
                    JS_FreeCString(ctx, pcstr);
                    JS_FreeValue(ctx, prio_val);
                    JS_FreeValue(ctx, sig);
                    rejectPromiseWithTypeError(ctx, &resolving, "Failed to execute 'postTask' on 'Scheduler': invalid TaskPriority.");
                    return promise;
                };
                JS_FreeCString(ctx, pcstr);
                JS_FreeValue(ctx, prio_val);
                JS_FreeValue(ctx, sig);
                rejectPromiseWithTypeError(ctx, &resolving, msg_ob.asSlice());
                return promise;
            }
            JS_FreeCString(ctx, pcstr);
            prio = parsed.?;
            has_explicit_prio = true;
        }
        JS_FreeValue(ctx, prio_val);

        const delay_val = unsafe { JS_GetPropertyStr(ctx, opts, "delay") };
        if (jsIsException(delay_val)) {
            clearPendingException(ctx);
            JS_FreeValue(ctx, sig);
            rejectPromiseWithTypeError(ctx, &resolving, "Failed to execute 'postTask' on 'Scheduler': invalid delay.");
            return promise;
        }
        if (!jsIsUndefined(delay_val)) {
            if (JS_ToFloat64(ctx, &delay_ms, delay_val) != 0 || !std.math.isFinite(delay_ms) || delay_ms < 0.0) {
                clearPendingException(ctx);
                JS_FreeValue(ctx, delay_val);
                JS_FreeValue(ctx, sig);
                rejectPromiseWithTypeError(ctx, &resolving, "Failed to execute 'postTask' on 'Scheduler': 'delay' must be a non-negative number.");
                return promise;
            }
        }
        JS_FreeValue(ctx, delay_val);
        }
    }

    if (!has_explicit_prio && !jsIsUndefined(sig)) {
        if (ts_ptr := JS_GetOpaque(sig, g_tasksignal_class_id)) {
            const ts_data = unsafe { @as(*TaskSignalData, @ptrCast(ts_ptr)) };
            prio = ts_data.priority;
        } else {
            const sp_val = unsafe { JS_GetPropertyStr(ctx, sig, "priority") };
            if (!jsIsException(sp_val) && !jsIsUndefined(sp_val)) {
                let splen: usize = 0;
                const spc = JS_ToCStringLen2(ctx, &splen, sp_val, 0);
                if (spc != null) {
                    if (parsed := parseTaskPriority(unsafe { spc.?[0..splen] })) {
                        prio = parsed;
                    }
                    JS_FreeCString(ctx, spc);
                }
            } else if (jsIsException(sp_val)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, sp_val);
        }
    }

    if (!jsIsUndefined(sig) && isSignalAborted(ctx, sig)) {
        const reason = getSignalAbortReason(ctx, sig);
        let rej_args: [1]JSValue = [reason];
        const r = unsafe { JS_Call(ctx, resolving[1], jsUndefined(), 1, @ptrCast(&rej_args[0])) };
        if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
        JS_FreeValue(ctx, reason);
        JS_FreeValue(ctx, sig);
        JS_FreeValue(ctx, resolving[0]);
        JS_FreeValue(ctx, resolving[1]);
        return promise;
    }

    // SchedulerTask is heap-allocated for QuickJS async queue lifetime.
    let task = unsafe { std.heap.c_allocator.create(SchedulerTask) } catch {
        JS_FreeValue(ctx, sig);
        JS_FreeValue(ctx, resolving[0]);
        JS_FreeValue(ctx, resolving[1]);
        JS_FreeValue(ctx, promise);
        return jsException();
    };
    task.* = SchedulerTask{
        cb: JS_DupValue(ctx, cb),
        resolve: resolving[0],
        reject: resolving[1],
        signal: sig,
        on_abort_fn: jsUndefined(),
        delay_timer_id: jsInt(0),
        initiator_url: getCurrentInitiatorUrl(ctx),
        priority: prio,
        aborted: false,
        is_yield: false,
    };

    const task_addr_val = jsFloat(@as(f64, @floatFromInt(unsafe { @intFromPtr(task) })));

    if (!jsIsUndefined(sig)) {
        const add_fn = unsafe { JS_GetPropertyStr(ctx, sig, "addEventListener") };
        if (JS_IsFunction(ctx, add_fn)) {
            let fdata: [2]JSValue = [this_val, task_addr_val];
            task.on_abort_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_scheduler_task_abort_cb, "onTaskAbort", 0, 0, 2, @ptrCast(&fdata[0])) };
            const evt_name = newJsStr(ctx, "abort");
            const opt_obj = JS_NewObject(ctx);
            * = unsafe { JS_DefinePropertyValueStr(ctx, opt_obj, "once", jsBool(true), JS_PROP_C_W_E) };
            let add_args: [3]JSValue = [evt_name, task.on_abort_fn, opt_obj];
            const r = unsafe { JS_Call(ctx, add_fn, sig, 3, @ptrCast(&add_args[0])) };
            JS_FreeValue(ctx, evt_name);
            JS_FreeValue(ctx, opt_obj);
            if (jsIsException(r)) clearPendingException(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, add_fn);
    }

    if (delay_ms > 0.0) {
        data.delayed.push(task) catch {
            JS_FreeValue(ctx, task.cb);
            JS_FreeValue(ctx, task.resolve);
            JS_FreeValue(ctx, task.reject);
            JS_FreeValue(ctx, task.signal);
            JS_FreeValue(ctx, task.on_abort_fn);
            JS_FreeValue(ctx, task.initiator_url);
            unsafe { std.heap.c_allocator.destroy(task); }
            JS_FreeValue(ctx, promise);
            return jsException();
        };
        let fdata: [2]JSValue = [this_val, task_addr_val];
        const delay_cb = unsafe { JS_NewCFunctionData2(ctx, qjs_scheduler_delay_cb, "onTaskDelay", 0, 0, 2, @ptrCast(&fdata[0])) };
        task.delay_timer_id = callGlobalSetTimeout(ctx, delay_cb, delay_ms);
        JS_FreeValue(ctx, delay_cb);
    } else {
        if (prio == 0) {
            data.q_blocking.push(task) catch {};
        } else if (prio == 2) {
            data.q_background.push(task) catch {};
        } else {
            data.q_visible.push(task) catch {};
        }
        scheduleSchedulerDrain(ctx, this_val, data);
    }

    return promise;
}

@c fn qjs_scheduler_yield(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_scheduler_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*SchedulerData, @ptrCast(ptr.?)) };

    let resolving: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = unsafe { JS_NewPromiseCapability(ctx, @ptrCast(&resolving[0])) };
    if (jsIsException(promise)) return promise;

    // SchedulerTask is heap-allocated for QuickJS async queue lifetime.
    let task = unsafe { std.heap.c_allocator.create(SchedulerTask) } catch {
        JS_FreeValue(ctx, resolving[0]);
        JS_FreeValue(ctx, resolving[1]);
        JS_FreeValue(ctx, promise);
        return jsException();
    };
    task.* = SchedulerTask{
        cb: jsUndefined(),
        resolve: resolving[0],
        reject: resolving[1],
        signal: jsUndefined(),
        on_abort_fn: jsUndefined(),
        delay_timer_id: jsInt(0),
        initiator_url: jsUndefined(),
        priority: 1,
        aborted: false,
        is_yield: true,
    };
    data.q_visible.push(task) catch {};
    scheduleSchedulerDrain(ctx, this_val, data);
    return promise;
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerHighlightSchedulerClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    const iter_atom = getSymbolIteratorAtom(ctx);

    // 0. Shared Iterator Class
    if (g_hs_iter_class_id == 0) * = JS_NewClassID(rt, &g_hs_iter_class_id);
    let iter_def = JSClassDef{
        class_name: "Highlight Iterator",
        finalizer: qjs_hs_iter_finalizer,
        gc_mark: qjs_hs_iter_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_hs_iter_class_id, &iter_def);
    webidlRegisterDescriptor(g_hs_iter_class_id, 0, "Highlight Iterator");
    const iter_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, iter_proto, "next", qjs_hs_iter_next, 0);
    if (iter_atom != 0) {
        const self_fn = unsafe { JS_NewCFunction2(ctx, qjs_hs_iter_self, "[Symbol.iterator]", 0, 0, 0) };
        * = JS_DefinePropertyValue(ctx, iter_proto, iter_atom, self_fn, JS_PROP_C_W_E);
    }
    JS_SetClassProto(ctx, g_hs_iter_class_id, iter_proto);

    // 1. Highlight
    if (g_highlight_class_id == 0) * = JS_NewClassID(rt, &g_highlight_class_id);
    let hl_def = JSClassDef{
        class_name: "Highlight",
        finalizer: qjs_highlight_finalizer,
        gc_mark: qjs_highlight_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_highlight_class_id, &hl_def);
    webidlRegisterDescriptor(g_highlight_class_id, 0, "Highlight");
    const hl_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, hl_proto, "size", qjs_highlight_get_size, null);
    webidlDefineGetterSetter(ctx, hl_proto, "priority", qjs_highlight_get_priority, qjs_highlight_set_priority);
    webidlDefineGetterSetter(ctx, hl_proto, "type", qjs_highlight_get_type, qjs_highlight_set_type);
    webidlDefineMethod(ctx, hl_proto, "has", qjs_highlight_has, 1);
    webidlDefineMethod(ctx, hl_proto, "add", qjs_highlight_add, 1);
    webidlDefineMethod(ctx, hl_proto, "delete", qjs_highlight_delete, 1);
    webidlDefineMethod(ctx, hl_proto, "clear", qjs_highlight_clear, 0);
    webidlDefineMethod(ctx, hl_proto, "keys", qjs_highlight_values, 0);
    webidlDefineMethod(ctx, hl_proto, "values", qjs_highlight_values, 0);
    webidlDefineMethod(ctx, hl_proto, "entries", qjs_highlight_entries, 0);
    webidlDefineMethod(ctx, hl_proto, "forEach", qjs_highlight_for_each, 1);
    if (iter_atom != 0) {
        const val_fn = unsafe { JS_GetPropertyStr(ctx, hl_proto, "values") };
        * = JS_DefinePropertyValue(ctx, hl_proto, iter_atom, val_fn, JS_PROP_C_W_E);
    }
    webidlDefineToStringTag(ctx, hl_proto, "Highlight");
    JS_SetClassProto(ctx, g_highlight_class_id, JS_DupValue(ctx, hl_proto));
    const hl_ctor = unsafe { JS_NewCFunction2(ctx, qjs_highlight_ctor, "Highlight", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, hl_ctor, hl_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Highlight", hl_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, hl_proto);

    // 2. HighlightRegistry + CSS.highlights
    if (g_highlight_registry_class_id == 0) * = JS_NewClassID(rt, &g_highlight_registry_class_id);
    let hreg_def = JSClassDef{
        class_name: "HighlightRegistry",
        finalizer: qjs_hreg_finalizer,
        gc_mark: qjs_hreg_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_highlight_registry_class_id, &hreg_def);
    webidlRegisterDescriptor(g_highlight_registry_class_id, 0, "HighlightRegistry");
    const hreg_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, hreg_proto, "size", qjs_hreg_get_size, null);
    webidlDefineMethod(ctx, hreg_proto, "get", qjs_hreg_get, 1);
    webidlDefineMethod(ctx, hreg_proto, "has", qjs_hreg_has, 1);
    webidlDefineMethod(ctx, hreg_proto, "set", qjs_hreg_set, 2);
    webidlDefineMethod(ctx, hreg_proto, "delete", qjs_hreg_delete, 1);
    webidlDefineMethod(ctx, hreg_proto, "clear", qjs_hreg_clear, 0);
    webidlDefineMethod(ctx, hreg_proto, "keys", qjs_hreg_keys, 0);
    webidlDefineMethod(ctx, hreg_proto, "values", qjs_hreg_values, 0);
    webidlDefineMethod(ctx, hreg_proto, "entries", qjs_hreg_entries, 0);
    webidlDefineMethod(ctx, hreg_proto, "forEach", qjs_hreg_for_each, 1);
    webidlDefineMethod(ctx, hreg_proto, "highlightsFromPoint", qjs_hreg_highlights_from_point, 2);
    if (iter_atom != 0) {
        const ent_fn = unsafe { JS_GetPropertyStr(ctx, hreg_proto, "entries") };
        * = JS_DefinePropertyValue(ctx, hreg_proto, iter_atom, ent_fn, JS_PROP_C_W_E);
        JS_FreeAtom(ctx, iter_atom);
    }
    webidlDefineToStringTag(ctx, hreg_proto, "HighlightRegistry");
    JS_SetClassProto(ctx, g_highlight_registry_class_id, JS_DupValue(ctx, hreg_proto));
    const hreg_ctor = unsafe { JS_NewCFunction2(ctx, qjs_hreg_ctor, "HighlightRegistry", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, hreg_ctor, hreg_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "HighlightRegistry", hreg_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, hreg_proto);

    const css_obj = unsafe { JS_GetPropertyStr(ctx, global_obj, "CSS") };
    if (!jsIsUndefined(css_obj) && !jsIsException(css_obj) && css_obj.tag == JS_TAG_OBJECT) {
        const reg_inst = createHighlightRegistryObj(ctx);
        if (!jsIsException(reg_inst)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, css_obj, "highlights", reg_inst, JS_PROP_ENUMERABLE | JS_PROP_CONFIGURABLE); }
        }
    } else if (jsIsException(css_obj)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, css_obj);

    // 3. TaskSignal (inherits AbortSignal.prototype or EventTarget.prototype)
    let parent_proto = jsUndefined();
    const as_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "AbortSignal") };
    if (!jsIsUndefined(as_ctor) && !jsIsException(as_ctor)) {
        parent_proto = unsafe { JS_GetPropertyStr(ctx, as_ctor, "prototype") };
    } else if (jsIsException(as_ctor)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, as_ctor);
    if (jsIsUndefined(parent_proto) || jsIsException(parent_proto) || parent_proto.tag != JS_TAG_OBJECT) {
        if (jsIsException(parent_proto)) clearPendingException(ctx);
        JS_FreeValue(ctx, parent_proto);
        parent_proto = jsUndefined();
        const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
        if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
            parent_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
        } else if (jsIsException(et_ctor)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, et_ctor);
    }

    if (g_tasksignal_class_id == 0) * = JS_NewClassID(rt, &g_tasksignal_class_id);
    let ts_def = JSClassDef{
        class_name: "TaskSignal",
        finalizer: qjs_tasksignal_finalizer,
        gc_mark: qjs_tasksignal_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_tasksignal_class_id, &ts_def);
    webidlRegisterDescriptor(g_tasksignal_class_id, 0, "TaskSignal");
    const ts_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(parent_proto) && !jsIsException(parent_proto) && parent_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, ts_proto, parent_proto);
    }
    JS_FreeValue(ctx, parent_proto);
    webidlDefineGetterSetter(ctx, ts_proto, "aborted", qjs_tasksignal_get_aborted, null);
    webidlDefineGetterSetter(ctx, ts_proto, "reason", qjs_tasksignal_get_reason, null);
    webidlDefineGetterSetter(ctx, ts_proto, "onabort", qjs_tasksignal_get_onabort, qjs_tasksignal_set_onabort);
    webidlDefineGetterSetter(ctx, ts_proto, "priority", qjs_tasksignal_get_priority, null);
    webidlDefineGetterSetter(ctx, ts_proto, "onprioritychange", qjs_tasksignal_get_onprioritychange, qjs_tasksignal_set_onprioritychange);
    webidlDefineMethod(ctx, ts_proto, "throwIfAborted", qjs_tasksignal_throw_if_aborted, 0);
    webidlDefineToStringTag(ctx, ts_proto, "TaskSignal");
    JS_SetClassProto(ctx, g_tasksignal_class_id, JS_DupValue(ctx, ts_proto));
    const ts_ctor = unsafe { JS_NewCFunction2(ctx, qjs_tasksignal_ctor, "TaskSignal", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ts_ctor, ts_proto);
    webidlDefineMethod(ctx, ts_ctor, "any", qjs_tasksignal_any, 1);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TaskSignal", ts_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ts_proto);

    // 4. TaskController
    if (g_taskcontroller_class_id == 0) * = JS_NewClassID(rt, &g_taskcontroller_class_id);
    let tc_def = JSClassDef{
        class_name: "TaskController",
        finalizer: qjs_taskcontroller_finalizer,
        gc_mark: qjs_taskcontroller_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_taskcontroller_class_id, &tc_def);
    webidlRegisterDescriptor(g_taskcontroller_class_id, 0, "TaskController");
    const tc_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, tc_proto, "signal", qjs_taskcontroller_get_signal, null);
    webidlDefineMethod(ctx, tc_proto, "abort", qjs_taskcontroller_abort, 0);
    webidlDefineMethod(ctx, tc_proto, "setPriority", qjs_taskcontroller_set_priority, 1);
    webidlDefineToStringTag(ctx, tc_proto, "TaskController");
    JS_SetClassProto(ctx, g_taskcontroller_class_id, JS_DupValue(ctx, tc_proto));
    const tc_ctor = unsafe { JS_NewCFunction2(ctx, qjs_taskcontroller_ctor, "TaskController", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, tc_ctor, tc_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "TaskController", tc_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, tc_proto);

    // 5. Scheduler & window.scheduler
    if (g_scheduler_class_id == 0) * = JS_NewClassID(rt, &g_scheduler_class_id);
    let sch_def = JSClassDef{
        class_name: "Scheduler",
        finalizer: qjs_scheduler_finalizer,
        gc_mark: qjs_scheduler_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_scheduler_class_id, &sch_def);
    webidlRegisterDescriptor(g_scheduler_class_id, 0, "Scheduler");
    const sch_proto = JS_NewObject(ctx);
    webidlDefineMethod(ctx, sch_proto, "postTask", qjs_scheduler_post_task, 1);
    webidlDefineMethod(ctx, sch_proto, "yield", qjs_scheduler_yield, 0);
    webidlDefineToStringTag(ctx, sch_proto, "Scheduler");
    JS_SetClassProto(ctx, g_scheduler_class_id, JS_DupValue(ctx, sch_proto));
    const sch_ctor = unsafe { JS_NewCFunction2(ctx, qjs_scheduler_ctor, "Scheduler", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, sch_ctor, sch_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Scheduler", sch_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, sch_proto);

    const sch_inst = createSchedulerObj(ctx);
    if (!jsIsException(sch_inst)) {
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "scheduler", sch_inst, JS_PROP_C_W_E); }
    }
}
