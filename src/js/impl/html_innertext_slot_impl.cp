// src/js/impl/html_innertext_slot_impl.cp
// Native CP implementation for HTMLElement constructor, GlobalEventHandlers,
// innerText/outerText rendering engine, Shadow DOM slot assignment,
// hyperlink decomposition, defineAttrTokenList, and script forceAsync tracking.

import { OwnedBytes } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_NewArray,
    JS_IsArray,
    JS_IsFunction,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_FreeAtom,
    JS_DefinePropertyGetSet,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ValueToAtom,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_MarkValue,
    JS_GetGlobalObject,
    JS_GetRuntime,
    JS_GetException,
    JS_Throw,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_TAG_FLOAT64,
    jsInt,
    jsBool,
    jsNull,
    jsUndefined,
    jsException,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import { OwnedBytes, ManagedVec } from "cap:col";
import {
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    fn JS_IsSameValue(ctx: *JSContext, op1: JSValue, op2: JSValue): bool;
    fn JS_NewObjectProto(ctx: *JSContext, proto: JSValue): JSValue;
    fn JS_HasProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): i32;
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
    fn JS_GetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): JSValue;
    fn JS_SetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32, val: JSValue): i32;
    fn JS_EnqueueJob(
        ctx: *JSContext,
        job_func: (@c fn(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue),
        argc: i32,
        argv: [*]const JSValue!,
    ): i32;
}

pub let g_html_its_realm_state_class_id: u32 = 0;

struct HtmlItsRealmState {
    force_async_scripts: JSValue,
    upgrade_targets: JSValue,
    construction_stacks: JSValue,
    html_event_handlers: JSValue,
    doc_event_handlers: JSValue,
    pending_slot_change_hosts: JSValue,
    signal_slots: JSValue,
    html_element_ctor: JSValue,
    html_element_proto: JSValue,
}

@c fn qjs_its_realm_state_gc_mark(
    rt: *JSRuntime,
    val: JSValue,
    mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?,
) {
    if (ptr := JS_GetOpaque(val, g_html_its_realm_state_class_id)) {
        const s = unsafe { @as(*HtmlItsRealmState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.force_async_scripts, mark_func);
        JS_MarkValue(rt, s.upgrade_targets, mark_func);
        JS_MarkValue(rt, s.construction_stacks, mark_func);
        JS_MarkValue(rt, s.html_event_handlers, mark_func);
        JS_MarkValue(rt, s.doc_event_handlers, mark_func);
        JS_MarkValue(rt, s.pending_slot_change_hosts, mark_func);
        JS_MarkValue(rt, s.signal_slots, mark_func);
        JS_MarkValue(rt, s.html_element_ctor, mark_func);
        JS_MarkValue(rt, s.html_element_proto, mark_func);
    }
}

@c fn qjs_its_realm_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_html_its_realm_state_class_id)) {
        const s = unsafe { @as(*HtmlItsRealmState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.force_async_scripts);
        JS_FreeValueRT(rt, s.upgrade_targets);
        JS_FreeValueRT(rt, s.construction_stacks);
        JS_FreeValueRT(rt, s.html_event_handlers);
        JS_FreeValueRT(rt, s.doc_event_handlers);
        JS_FreeValueRT(rt, s.pending_slot_change_hosts);
        JS_FreeValueRT(rt, s.signal_slots);
        JS_FreeValueRT(rt, s.html_element_ctor);
        JS_FreeValueRT(rt, s.html_element_proto);
        // QuickJS opaque realm state freed by GC finalizer.
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

fn itsGetRealmState(ctx: *JSContext): (*HtmlItsRealmState)? {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_html_its_realm_state") };
    defer JS_FreeValue(ctx, holder);
    if (ptr := JS_GetOpaque(holder, g_html_its_realm_state_class_id)) {
        return unsafe { @as(*HtmlItsRealmState, @ptrCast(ptr)) };
    }
    return null;
}

// ============================================================================
// JS Call, Property & String Helpers
// ============================================================================

fn itsIsObject(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn itsIsNonFuncObject(ctx: *JSContext, v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT && !JS_IsFunction(ctx, v);
}

fn itsIsTruthy(ctx: *JSContext, v: JSValue): bool {
    return JS_ToBool(ctx, v) > 0;
}

fn itsCall0(ctx: *JSContext, func: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, func, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn itsCall1(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, func, this_val, 1, unsafe { @ptrCast(&args[0]) });
}

fn itsCall2(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, func, this_val, 2, unsafe { @ptrCast(&args[0]) });
}

fn itsCall3(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    let args: [3]JSValue = [a0, a1, a2];
    return JS_Call(ctx, func, this_val, 3, unsafe { @ptrCast(&args[0]) });
}

fn itsCallMethod0(ctx: *JSContext, obj: JSValue, method_name: [*:0]const u8): JSValue {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, method_name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return itsCall0(ctx, fn_val, obj);
}

fn itsCallMethod1(ctx: *JSContext, obj: JSValue, method_name: [*:0]const u8, a0: JSValue): JSValue {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, method_name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return itsCall1(ctx, fn_val, obj, a0);
}

fn itsCallMethod2(ctx: *JSContext, obj: JSValue, method_name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, method_name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return itsCall2(ctx, fn_val, obj, a0, a1);
}

fn itsNewGlobal0(ctx: *JSContext, ctor_name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn itsNewGlobal1(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
}

fn itsNewGlobal2(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return JS_CallConstructor(ctx, ctor, 2, unsafe { @ptrCast(&args[0]) });
}

fn itsNewNullProtoObject(ctx: *JSContext): JSValue {
    return JS_NewObjectProto(ctx, jsNull());
}

// Low-level byte slice helpers for RenderedItem owned buffers and C-FFI string bridging.
fn itsFreeBytes(alloc: std.mem.Allocator, s: []u8) {
    if (s.len > 0) {
        unsafe { alloc.free(s); }
    }
}

fn itsAllocBytes(alloc: std.mem.Allocator, n: usize): ([]u8)? {
    return unsafe { alloc.alloc(u8, n) } catch return null;
}

fn itsOwnedToSlice(ob: *OwnedBytes): []u8 {
    return ob.toOwnedSlice() catch {
        let empty: [0]u8 = [];
        return empty[0..0];
    };
}

fn itsClearException(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn itsToSliceAlloc(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const cstr_opt = unsafe { JS_ToCStringLen2(ctx, &len, val, 0) };
    if (cstr_opt == null) {
        itsClearException(ctx);
        return null;
    }
    const cstr = cstr_opt.?;
    defer JS_FreeCString(ctx, cstr);
    const buf = itsAllocBytes(alloc, len) orelse return null;
    if (len > 0) {
        const src = unsafe { cstr[0..len] };
        std.mem.copyForwards(u8, buf, src);
    }
    return buf;
}

fn itsGetPropStrAlloc(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, alloc: std.mem.Allocator): ([]u8)? {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsException(v)) {
        itsClearException(ctx);
        return null;
    }
    if (jsIsNull(v) || jsIsUndefined(v)) return null;
    return itsToSliceAlloc(ctx, v, alloc);
}

fn itsAsciiLowerInPlace(s: []u8) {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c >= 'A' && c <= 'Z') {
            s[i] = c + 32;
        }
    }
}

fn itsTrimSlice(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len) : (start += 1) {
        const c = s[start];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0C && c != 0x0B) break;
    }
    let end: usize = s.len;
    while (end > start) {
        const c = s[end - 1];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0C && c != 0x0B) break;
        end -= 1;
    }
    return s[start..end];
}

fn itsTrimLowerDup(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const t = itsTrimSlice(raw);
    const out = itsAllocBytes(alloc, t.len) orelse return null;
    std.mem.copyForwards(u8, out, t);
    itsAsciiLowerInPlace(out);
    return out;
}

fn itsGetNodeType(ctx: *JSContext, node: JSValue): i32 {
    if (!itsIsObject(node)) return 0;
    const nt = unsafe { JS_GetPropertyStr(ctx, node, "nodeType") };
    defer JS_FreeValue(ctx, nt);
    if (jsIsException(nt)) {
        itsClearException(ctx);
        return 0;
    }
    let out: i32 = 0;
    if (JS_ToInt32(ctx, &out, nt) != 0) {
        itsClearException(ctx);
        return 0;
    }
    return out;
}

fn itsGetArrayLength(ctx: *JSContext, arr: JSValue): u32 {
    const len_v = unsafe { JS_GetPropertyStr(ctx, arr, "length") };
    defer JS_FreeValue(ctx, len_v);
    if (jsIsException(len_v)) {
        itsClearException(ctx);
        return 0;
    }
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, len_v) != 0) {
        itsClearException(ctx);
        return 0;
    }
    if (n <= 0) return 0;
    return @as(u32, @intCast(n));
}

fn itsHasOwnPropStr(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): bool {
    if (!itsIsObject(obj)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    const has_own = unsafe { JS_GetPropertyStr(ctx, proto, "hasOwnProperty") };
    defer JS_FreeValue(ctx, has_own);
    if (!JS_IsFunction(ctx, has_own)) return false;
    const key = unsafe { JS_NewStringLen(ctx, prop, std.mem.len(prop)) };
    defer JS_FreeValue(ctx, key);
    const res = itsCall1(ctx, has_own, obj, key);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        itsClearException(ctx);
        return false;
    }
    return itsIsTruthy(ctx, res);
}

fn itsHasOwnSymbolToStringTag(ctx: *JSContext, obj: JSValue): bool {
    if (!itsIsObject(obj)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    const tag_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "toStringTag") };
    defer JS_FreeValue(ctx, tag_sym);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    defer JS_FreeValue(ctx, proto);
    const has_own = unsafe { JS_GetPropertyStr(ctx, proto, "hasOwnProperty") };
    defer JS_FreeValue(ctx, has_own);
    if (!JS_IsFunction(ctx, has_own)) return false;
    const res = itsCall1(ctx, has_own, obj, tag_sym);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        itsClearException(ctx);
        return false;
    }
    return itsIsTruthy(ctx, res);
}

fn itsArrayFrom(ctx: *JSContext, val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const arr_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Array") };
    defer JS_FreeValue(ctx, arr_ctor);
    const from_fn = unsafe { JS_GetPropertyStr(ctx, arr_ctor, "from") };
    defer JS_FreeValue(ctx, from_fn);
    if (!JS_IsFunction(ctx, from_fn)) return JS_NewArray(ctx);
    const res = itsCall1(ctx, from_fn, arr_ctor, val);
    if (jsIsException(res)) {
        itsClearException(ctx);
        return JS_NewArray(ctx);
    }
    return res;
}

fn itsGetChildrenArray(ctx: *JSContext, node: JSValue): JSValue {
    const cn = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    if (!jsIsNull(cn) && !jsIsUndefined(cn) && !jsIsException(cn)) {
        defer JS_FreeValue(ctx, cn);
        return itsArrayFrom(ctx, cn);
    }
    if (jsIsException(cn)) itsClearException(ctx);
    JS_FreeValue(ctx, cn);

    const ch = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
    if (!jsIsNull(ch) && !jsIsUndefined(ch) && !jsIsException(ch)) {
        defer JS_FreeValue(ctx, ch);
        return itsArrayFrom(ctx, ch);
    }
    if (jsIsException(ch)) itsClearException(ctx);
    JS_FreeValue(ctx, ch);

    return JS_NewArray(ctx);
}

fn itsGetDocumentObj(ctx: *JSContext, doc_opt: JSValue): JSValue {
    if (itsIsTruthy(ctx, doc_opt)) {
        if (itsGetNodeType(ctx, doc_opt) == 9) return JS_DupValue(ctx, doc_opt);
        const ce = unsafe { JS_GetPropertyStr(ctx, doc_opt, "createElement") };
        const has_ce = JS_IsFunction(ctx, ce);
        JS_FreeValue(ctx, ce);
        if (has_ce) return JS_DupValue(ctx, doc_opt);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    if (!jsIsNull(doc) && !jsIsUndefined(doc) && !jsIsException(doc)) return doc;
    if (jsIsException(doc)) itsClearException(ctx);
    JS_FreeValue(ctx, doc);
    return jsNull();
}

// ============================================================================
// 1. Script forceAsync Tracking (WeakSet)
// ============================================================================

@c fn qjs_its_mark_script_force_async(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const el = unsafe { argv[0] };
    if (!itsIsNonFuncObject(ctx, el)) return jsUndefined();
    if (state := itsGetRealmState(ctx)) {
        const res = itsCallMethod1(ctx, state.force_async_scripts, "add", el);
        if (jsIsException(res)) itsClearException(ctx);
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_its_clear_script_force_async(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const el = unsafe { argv[0] };
    if (!itsIsNonFuncObject(ctx, el)) return jsUndefined();
    if (state := itsGetRealmState(ctx)) {
        const res = itsCallMethod1(ctx, state.force_async_scripts, "delete", el);
        if (jsIsException(res)) itsClearException(ctx);
        JS_FreeValue(ctx, res);
    }
    return jsUndefined();
}

@c fn qjs_its_is_script_force_async(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const el = unsafe { argv[0] };
    if (!itsIsNonFuncObject(ctx, el)) return jsBool(false);
    if (state := itsGetRealmState(ctx)) {
        const res = itsCallMethod1(ctx, state.force_async_scripts, "has", el);
        defer JS_FreeValue(ctx, res);
        if (jsIsException(res)) {
            itsClearException(ctx);
            return jsBool(false);
        }
        return jsBool(itsIsTruthy(ctx, res));
    }
    return jsBool(false);
}

// ============================================================================
// 2. HTMLElement Constructor & _upgradeTarget
// ============================================================================

const ITS_ALREADY_CONSTRUCTED_SENTINEL = "__CAPSURF_ALREADY_CONSTRUCTED__";

fn itsIsAlreadyConstructedSentinel(ctx: *JSContext, val: JSValue): bool {
    if (val.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const cstr_opt = unsafe { JS_ToCStringLen2(ctx, &len, val, 0) };
    if (cstr_opt == null) {
        itsClearException(ctx);
        return false;
    }
    const cstr = cstr_opt.?;
    defer JS_FreeCString(ctx, cstr);
    const s = unsafe { cstr[0..len] };
    return std.mem.eql(u8, s, ITS_ALREADY_CONSTRUCTED_SENTINEL);
}

@c fn qjs_its_html_element_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const state = itsGetRealmState(ctx) orelse return webidlThrowTypeError(ctx, "Illegal constructor");

    if (JS_IsSameValue(ctx, new_target, state.html_element_ctor)) {
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }

    if (itsIsTruthy(ctx, new_target)) {
        const stack = itsCallMethod1(ctx, state.construction_stacks, "get", new_target);
        defer JS_FreeValue(ctx, stack);
        if (jsIsException(stack)) {
            itsClearException(ctx);
        } else if (itsIsObject(stack)) {
            const slen = itsGetArrayLength(ctx, stack);
            if (slen > 0) {
                const top_idx = @as(u32, @intCast(slen - 1));
                const el = JS_GetPropertyUint32(ctx, stack, top_idx);
                if (!jsIsException(el)) {
                    if (itsIsAlreadyConstructedSentinel(ctx, el)) {
                        JS_FreeValue(ctx, el);
                        return webidlThrowTypeError(ctx, "The result must not have attributes or already be constructed");
                    }
                    * = JS_SetPropertyUint32(ctx, stack, top_idx, jsNewString(ctx, ITS_ALREADY_CONSTRUCTED_SENTINEL));
                    const idx_v = itsCallMethod1(ctx, state.upgrade_targets, "indexOf", el);
                    defer JS_FreeValue(ctx, idx_v);
                    let u_idx: i32 = -1;
                    if (!jsIsException(idx_v) && JS_ToInt32(ctx, &u_idx, idx_v) == 0 && u_idx != -1) {
                        const sp = itsCallMethod2(ctx, state.upgrade_targets, "splice", jsInt(u_idx), jsInt(1));
                        JS_FreeValue(ctx, sp);
                    }
                    return el;
                }
                itsClearException(ctx);
                JS_FreeValue(ctx, el);
            }
        }
    }

    if (itsGetArrayLength(ctx, state.upgrade_targets) > 0) {
        const popped = itsCallMethod0(ctx, state.upgrade_targets, "pop");
        if (!jsIsException(popped)) return popped;
        itsClearException(ctx);
        JS_FreeValue(ctx, popped);
    }

    if (itsIsTruthy(ctx, new_target)) {
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const get_ce = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getCustomElementByCtor") };
        defer JS_FreeValue(ctx, get_ce);
        if (JS_IsFunction(ctx, get_ce)) {
            const def = itsCall1(ctx, get_ce, g, new_target);
            defer JS_FreeValue(ctx, def);
            if (jsIsException(def)) {
                itsClearException(ctx);
            } else if (itsIsObject(def)) {
                const ext_tag = unsafe { JS_GetPropertyStr(ctx, def, "extendsTag") };
                defer JS_FreeValue(ctx, ext_tag);
                const has_ext = ext_tag.tag == JS_TAG_STRING && itsIsTruthy(ctx, ext_tag);
                const create_raw = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_createRawElement") };
                defer JS_FreeValue(ctx, create_raw);
                if (JS_IsFunction(ctx, create_raw)) {
                    let doc = jsUndefined();
                    const reg_map = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_ce_ctor_to_state") };
                    if (itsIsObject(reg_map)) {
                        const get_fn = unsafe { JS_GetPropertyStr(ctx, reg_map, "get") };
                        if (JS_IsFunction(ctx, get_fn)) {
                            let rg_args: [1]JSValue = [ new_target ];
                            const reg_obj = unsafe { JS_Call(ctx, get_fn, reg_map, 1, @ptrCast(&rg_args[0])) };
                            if (!jsIsException(reg_obj) && itsIsObject(reg_obj)) {
                                const rdoc = unsafe { JS_GetPropertyStr(ctx, reg_obj, "_ownerDocument") };
                                if (!jsIsException(rdoc) && itsIsObject(rdoc)) {
                                    doc = rdoc;
                                } else if (jsIsException(rdoc)) {
                                    itsClearException(ctx);
                                } else {
                                    JS_FreeValue(ctx, rdoc);
                                }
                                JS_FreeValue(ctx, reg_obj);
                            } else if (jsIsException(reg_obj)) {
                                itsClearException(ctx);
                            } else {
                                JS_FreeValue(ctx, reg_obj);
                            }
                        }
                        if (jsIsException(get_fn)) itsClearException(ctx) else JS_FreeValue(ctx, get_fn);
                    }
                    if (jsIsException(reg_map)) itsClearException(ctx) else JS_FreeValue(ctx, reg_map);
                    if (!itsIsObject(doc)) {
                        JS_FreeValue(ctx, doc);
                        doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
                    }
                    defer JS_FreeValue(ctx, doc);
                    const name_v = unsafe { JS_GetPropertyStr(ctx, def, "name") };
                    defer JS_FreeValue(ctx, name_v);
                    const tag_v = if (has_ext) ext_tag else name_v;
                    const el = itsCall2(ctx, create_raw, g, doc, tag_v);
                    if (jsIsException(el)) {
                        itsClearException(ctx);
                        JS_FreeValue(ctx, el);
                    } else if (itsIsTruthy(ctx, el)) {
                        if (has_ext) {
                            unsafe { * = JS_DefinePropertyValueStr(ctx, el, "_isValue", JS_DupValue(ctx, name_v), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE); }
                        }
                        const target_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
                        if (jsIsException(target_proto)) {
                            JS_FreeValue(ctx, el);
                            return target_proto;
                        }
                        if (itsIsObject(target_proto)) {
                            * = JS_SetPrototype(ctx, el, target_proto);
                            JS_FreeValue(ctx, target_proto);
                        } else {
                            JS_FreeValue(ctx, target_proto);
                            let realm_win = jsUndefined();
                            let cur_nt = JS_DupValue(ctx, new_target);
                            let ptm = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_proxy_target_map") };
                            if (itsIsObject(ptm)) {
                                const get_fn = unsafe { JS_GetPropertyStr(ctx, ptm, "get") };
                                if (JS_IsFunction(ctx, get_fn)) {
                                    let depth: i32 = 0;
                                    while (depth < 16) : (depth += 1) {
                                        let g_args: [1]JSValue = [ cur_nt ];
                                        const next_t = unsafe { JS_Call(ctx, get_fn, ptm, 1, @ptrCast(&g_args[0])) };
                                        if (jsIsException(next_t)) {
                                            const e = JS_GetException(ctx);
                                            JS_FreeValue(ctx, e);
                                            break;
                                        }
                                        if (!itsIsObject(next_t)) {
                                            JS_FreeValue(ctx, next_t);
                                            break;
                                        }
                                        JS_FreeValue(ctx, cur_nt);
                                        cur_nt = next_t;
                                    }
                                }
                                JS_FreeValue(ctx, get_fn);
                            }
                            JS_FreeValue(ctx, ptm);
                            const gcr = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getCallbackRealm") };
                            if (JS_IsFunction(ctx, gcr)) {
                                let r_args: [1]JSValue = [ cur_nt ];
                                const rv = unsafe { JS_Call(ctx, gcr, g, 1, @ptrCast(&r_args[0])) };
                                if (jsIsException(rv)) {
                                    const e = JS_GetException(ctx);
                                    JS_FreeValue(ctx, e);
                                } else if (itsIsObject(rv)) {
                                    realm_win = rv;
                                } else {
                                    JS_FreeValue(ctx, rv);
                                }
                            }
                            JS_FreeValue(ctx, gcr);
                            JS_FreeValue(ctx, cur_nt);
                            let html_ctor = if (itsIsObject(realm_win)) unsafe { JS_GetPropertyStr(ctx, realm_win, "HTMLElement") } else jsUndefined();
                            if (!itsIsObject(html_ctor)) {
                                JS_FreeValue(ctx, html_ctor);
                                html_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
                            }
                            JS_FreeValue(ctx, realm_win);
                            if (itsIsObject(html_ctor)) {
                                const fallback_proto = unsafe { JS_GetPropertyStr(ctx, html_ctor, "prototype") };
                                if (itsIsObject(fallback_proto)) {
                                    * = JS_SetPrototype(ctx, el, fallback_proto);
                                }
                                JS_FreeValue(ctx, fallback_proto);
                            }
                            JS_FreeValue(ctx, html_ctor);
                        }
                        const state_str = jsNewString(ctx, "custom");
                        unsafe { * = JS_SetPropertyStr(ctx, el, "_customElementState", state_str); }
                        return el;
                    } else {
                        JS_FreeValue(ctx, el);
                    }
                }
            }
        }
        return webidlThrowTypeError(ctx, "Illegal constructor");
    }

    return jsUndefined();
}

@c fn qjs_its_upgrade_target_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const state = itsGetRealmState(ctx) orelse return jsNull();
    const len = itsGetArrayLength(ctx, state.upgrade_targets);
    if (len == 0) return jsNull();
    return JS_GetPropertyUint32(ctx, state.upgrade_targets, len - 1);
}

@c fn qjs_its_upgrade_target_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const state = itsGetRealmState(ctx) orelse return jsUndefined();
    const val = unsafe { argv[0] };
    if (jsIsNull(val) || jsIsUndefined(val)) {
        if (itsGetArrayLength(ctx, state.upgrade_targets) > 0) {
            const p = itsCallMethod0(ctx, state.upgrade_targets, "pop");
            JS_FreeValue(ctx, p);
        }
    } else {
        const p = itsCallMethod1(ctx, state.upgrade_targets, "push", val);
        JS_FreeValue(ctx, p);
    }
    return jsUndefined();
}

// ============================================================================
// 3. GlobalEventHandlers IDL Accessors
// ============================================================================

const GLOBAL_EVENT_HANDLER_NAMES: [86]cstring = [
    "onabort", "onanimationcancel", "onanimationend", "onanimationiteration", "onanimationstart",
    "onauxclick", "onbeforeinput", "onbeforematch", "onbeforetoggle", "onblur", "oncancel", "oncanplay",
    "oncanplaythrough", "onchange", "onclick", "onclose", "oncontextmenu",
    "oncopy", "oncut", "ondblclick", "ondrag", "ondragend", "ondragenter",
    "ondragleave", "ondragover", "ondragstart", "ondrop", "ondurationchange",
    "onemptied", "onended", "onerror", "onfocus", "onformdata", "ongotpointercapture",
    "oninput", "oninvalid", "onkeydown", "onkeypress", "onkeyup", "onload",
    "onloadeddata", "onloadedmetadata", "onloadstart", "onlostpointercapture",
    "onmousedown", "onmouseenter", "onmouseleave", "onmousemove", "onmouseout",
    "onmouseover", "onmouseup", "onpaste", "onpause", "onplay", "onplaying",
    "onpointercancel", "onpointerdown", "onpointerenter", "onpointerleave",
    "onpointermove", "onpointerout", "onpointerover", "onpointerup", "onprogress",
    "onratechange", "onreset", "onresize", "onscroll", "onscrollend", "onseeked",
    "onseeking", "onselect", "onselectionchange", "onselectstart", "onstalled",
    "onsubmit", "onsuspend", "ontimeupdate", "ontoggle", "ontransitioncancel",
    "ontransitionend", "ontransitionrun", "ontransitionstart", "onvolumechange",
    "onwaiting", "onwheel",
];

const DOC_EXTRA_HANDLER_NAMES: [8]cstring = [
    "onvisibilitychange",
    "onsecuritypolicyviolation",
    "ontouchstart",
    "ontouchmove",
    "ontouchend",
    "ontouchcancel",
    "onfullscreenchange",
    "onfullscreenerror",
];

fn itsGetEventHandlerName(idx: i32): [*:0]const u8 {
    if (idx >= 0 && idx < 86) {
        return unsafe { @ptrCast(GLOBAL_EVENT_HANDLER_NAMES[@as(usize, @intCast(idx))].ptr) };
    }
    const extra_idx = idx - 86;
    if (extra_idx >= 0 && extra_idx < 8) {
        return unsafe { @ptrCast(DOC_EXTRA_HANDLER_NAMES[@as(usize, @intCast(extra_idx))].ptr) };
    }
    return unsafe { @ptrCast(DOC_EXTRA_HANDLER_NAMES[0].ptr) };
}

fn itsIsValidHtmlElementReceiver(ctx: *JSContext, obj: JSValue): bool {
    if (!itsIsNonFuncObject(ctx, obj)) return false;
    if (itsHasOwnPropStr(ctx, obj, "constructor")) {
        const ctor = unsafe { JS_GetPropertyStr(ctx, obj, "constructor") };
        defer JS_FreeValue(ctx, ctor);
        if (itsIsTruthy(ctx, ctor)) {
            const cproto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
            defer JS_FreeValue(ctx, cproto);
            if (JS_IsSameValue(ctx, cproto, obj)) return false;
        }
    }
    if (itsHasOwnSymbolToStringTag(ctx, obj)) return false;
    return itsGetNodeType(ctx, obj) == 1;
}

@c fn qjs_its_html_ev_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const prop = itsGetEventHandlerName(magic);
    const prop_slice = std.mem.span(prop);
    const is_lenient = std.mem.eql(u8, prop_slice, "onmouseenter") || std.mem.eql(u8, prop_slice, "onmouseleave");
    if (!itsIsValidHtmlElementReceiver(ctx, this_val)) {
        if (is_lenient) return jsUndefined();
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }

    const state = itsGetRealmState(ctx) orelse return jsNull();
    const m = itsCallMethod1(ctx, state.html_event_handlers, "get", this_val);
    defer JS_FreeValue(ctx, m);
    if (itsIsObject(m) && itsHasOwnPropStr(ctx, m, prop)) {
        return unsafe { JS_GetPropertyStr(ctx, m, prop) };
    }

    const get_attr = unsafe { JS_GetPropertyStr(ctx, this_val, "getAttribute") };
    defer JS_FreeValue(ctx, get_attr);
    if (JS_IsFunction(ctx, get_attr)) {
        const prop_js = unsafe { JS_NewStringLen(ctx, prop, prop_slice.len) };
        defer JS_FreeValue(ctx, prop_js);
        const attr = itsCall1(ctx, get_attr, this_val, prop_js);
        defer JS_FreeValue(ctx, attr);
        if (jsIsException(attr)) return jsException();
        if (attr.tag == JS_TAG_STRING) {
            const g = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, g);
            const mark_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_markHtmlEventHandlerHydrated") };
            defer JS_FreeValue(ctx, mark_fn);
            if (JS_IsFunction(ctx, mark_fn)) {
                const mr = itsCall2(ctx, mark_fn, g, this_val, prop_js);
                if (jsIsException(mr)) itsClearException(ctx);
                JS_FreeValue(ctx, mr);
            }

            let fn_ctor = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_orig_Function") };
            if (!JS_IsFunction(ctx, fn_ctor)) {
                JS_FreeValue(ctx, fn_ctor);
                fn_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Function") };
            }
            defer JS_FreeValue(ctx, fn_ctor);
            let owner_doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
            let owner_win = if (itsIsObject(owner_doc)) unsafe { JS_GetPropertyStr(ctx, owner_doc, "defaultView") } else jsUndefined();
            const use_owner_realm = itsIsObject(owner_win) && owner_win.u.uint64 != g.u.uint64;
            defer JS_FreeValue(ctx, owner_win);
            defer JS_FreeValue(ctx, owner_doc);
            let compiled = jsUndefined();
            if (use_owner_realm) {
                const body_wrap_js =
                    if (std.mem.eql(u8, prop_slice, "onerror"))
                        "return (function(window,document,event,source,lineno,colno,error){var _s=globalThis.__capsurf_active_window_stack;if(!Array.isArray(_s)){_s=[];globalThis.__capsurf_active_window_stack=_s;}_s.push(window);try{with(window){"
                    else
                        "return (function(window,document,event){var _s=globalThis.__capsurf_active_window_stack;if(!Array.isArray(_s)){_s=[];globalThis.__capsurf_active_window_stack=_s;}_s.push(window);try{with(window){";
                let attr_len: usize = 0;
                const attr_ptr = JS_ToCStringLen2(ctx, &attr_len, attr, 0);
                if (attr_ptr != null) {
                    const attr_s = unsafe { attr_ptr.?[0..attr_len] };
                    const tail_s = "}}finally{_s.pop();}}).bind(null,__win,__doc);";
                    let buf = OwnedBytes.init(std.heap.c_allocator);
                    defer buf.deinit();
                    const ok_b = (buf.appendSlice(body_wrap_js) catch null) != null &&
                        (buf.appendSlice(attr_s) catch null) != null &&
                        (buf.appendSlice(tail_s) catch null) != null;
                    JS_FreeCString(ctx, attr_ptr);
                    if (ok_b) {
                        const w0 = jsNewString(ctx, "__win");
                        const w1 = jsNewString(ctx, "__doc");
                        const wb = jsNewString(ctx, buf.asSlice());
                        let wargs: [3]JSValue = [w0, w1, wb];
                        const factory = JS_CallConstructor(ctx, fn_ctor, 3, unsafe { @ptrCast(&wargs[0]) });
                        JS_FreeValue(ctx, w0);
                        JS_FreeValue(ctx, w1);
                        JS_FreeValue(ctx, wb);
                        if (!jsIsException(factory)) {
                            let cargs2: [2]JSValue = [owner_win, owner_doc];
                            compiled = JS_Call(ctx, factory, jsUndefined(), 2, unsafe { @ptrCast(&cargs2[0]) });
                            JS_FreeValue(ctx, factory);
                        } else {
                            compiled = factory;
                        }
                    }
                }
            } else if (std.mem.eql(u8, prop_slice, "onerror")) {
                const s0 = jsNewString(ctx, "event");
                const s1 = jsNewString(ctx, "source");
                const s2 = jsNewString(ctx, "lineno");
                const s3 = jsNewString(ctx, "colno");
                const s4 = jsNewString(ctx, "error");
                let fargs: [6]JSValue = [s0, s1, s2, s3, s4, attr];
                compiled = JS_CallConstructor(ctx, fn_ctor, 6, unsafe { @ptrCast(&fargs[0]) });
                JS_FreeValue(ctx, s0);
                JS_FreeValue(ctx, s1);
                JS_FreeValue(ctx, s2);
                JS_FreeValue(ctx, s3);
                JS_FreeValue(ctx, s4);
            } else {
                const s0 = jsNewString(ctx, "event");
                let fargs: [2]JSValue = [s0, attr];
                compiled = JS_CallConstructor(ctx, fn_ctor, 2, unsafe { @ptrCast(&fargs[0]) });
                JS_FreeValue(ctx, s0);
            }

            let map_obj = jsUndefined();
            if (itsIsObject(m)) {
                map_obj = JS_DupValue(ctx, m);
            } else {
                map_obj = itsNewNullProtoObject(ctx);
                const sr = itsCallMethod2(ctx, state.html_event_handlers, "set", this_val, map_obj);
                JS_FreeValue(ctx, sr);
            }
            defer JS_FreeValue(ctx, map_obj);

            if (jsIsException(compiled)) {
                const err_val = JS_GetException(ctx);
                defer JS_FreeValue(ctx, err_val);
                JS_FreeValue(ctx, compiled);
                unsafe { * = JS_SetPropertyStr(ctx, map_obj, prop, jsNull()); }
                const report_fn = unsafe { JS_GetPropertyStr(ctx, g, "reportError") };
                defer JS_FreeValue(ctx, report_fn);
                if (JS_IsFunction(ctx, report_fn)) {
                    const rr = itsCall1(ctx, report_fn, g, err_val);
                    if (jsIsException(rr)) itsClearException(ctx);
                    JS_FreeValue(ctx, rr);
                }
            } else {
                unsafe { * = JS_SetPropertyStr(ctx, map_obj, prop, JS_DupValue(ctx, compiled)); }
                return compiled;
            }
        }
    }

    return jsNull();
}

@c fn qjs_its_html_ev_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const prop = itsGetEventHandlerName(magic);
    const prop_slice = std.mem.span(prop);
    const is_lenient = std.mem.eql(u8, prop_slice, "onmouseenter") || std.mem.eql(u8, prop_slice, "onmouseleave");
    if (!itsIsValidHtmlElementReceiver(ctx, this_val)) {
        if (is_lenient) return jsUndefined();
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }

    const state = itsGetRealmState(ctx) orelse return jsUndefined();
    let map_obj = itsCallMethod1(ctx, state.html_event_handlers, "get", this_val);
    if (!itsIsObject(map_obj)) {
        JS_FreeValue(ctx, map_obj);
        map_obj = itsNewNullProtoObject(ctx);
        const sr = itsCallMethod2(ctx, state.html_event_handlers, "set", this_val, map_obj);
        JS_FreeValue(ctx, sr);
    }
    defer JS_FreeValue(ctx, map_obj);

    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const val = if (v.tag == JS_TAG_OBJECT) JS_DupValue(ctx, v) else jsNull();
    unsafe { * = JS_SetPropertyStr(ctx, map_obj, prop, JS_DupValue(ctx, val)); }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const mark_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_markHtmlEventHandlerHydrated") };
    defer JS_FreeValue(ctx, mark_fn);
    if (JS_IsFunction(ctx, mark_fn)) {
        const prop_js = unsafe { JS_NewStringLen(ctx, prop, prop_slice.len) };
        defer JS_FreeValue(ctx, prop_js);
        const mr = itsCall2(ctx, mark_fn, g, this_val, prop_js);
        if (jsIsException(mr)) itsClearException(ctx);
        JS_FreeValue(ctx, mr);
    }
    const set_slot = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_setEventHandlerSlot") };
    defer JS_FreeValue(ctx, set_slot);
    if (JS_IsFunction(ctx, set_slot)) {
        const ev_type = prop_slice[2..];
        const ev_js = unsafe { JS_NewStringLen(ctx, ev_type.ptr, ev_type.len) };
        defer JS_FreeValue(ctx, ev_js);
        const sr = itsCall3(ctx, set_slot, g, this_val, ev_js, val);
        if (jsIsException(sr)) itsClearException(ctx);
        JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, val);
    return jsUndefined();
}

@c fn qjs_its_clear_html_ev_cache(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const state = itsGetRealmState(ctx) orelse return jsUndefined();
    const el = unsafe { argv[0] };
    const prop_v = unsafe { argv[1] };
    const m = itsCallMethod1(ctx, state.html_event_handlers, "get", el);
    defer JS_FreeValue(ctx, m);
    if (itsIsObject(m)) {
        let plen: usize = 0;
        const cstr_opt = unsafe { JS_ToCStringLen2(ctx, &plen, prop_v, 0) };
        if (cs_ptr := cstr_opt) {
            defer JS_FreeCString(ctx, cs_ptr);
            if (itsHasOwnPropStr(ctx, m, unsafe { @ptrCast(cs_ptr) })) {
                const atom = JS_NewAtom(ctx, cs_ptr);
                * = JS_DeleteProperty(ctx, m, atom, 0);
                JS_FreeAtom(ctx, atom);
            }
        } else {
            itsClearException(ctx);
        }
    }
    return jsUndefined();
}

fn itsIsValidDocumentReceiver(ctx: *JSContext, obj: JSValue): bool {
    if (!itsIsNonFuncObject(ctx, obj)) return false;
    if (itsHasOwnPropStr(ctx, obj, "constructor")) {
        const ctor = unsafe { JS_GetPropertyStr(ctx, obj, "constructor") };
        defer JS_FreeValue(ctx, ctor);
        if (itsIsTruthy(ctx, ctor)) {
            const cproto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
            defer JS_FreeValue(ctx, cproto);
            if (JS_IsSameValue(ctx, cproto, obj)) return false;
        }
    }
    if (itsHasOwnSymbolToStringTag(ctx, obj)) return false;
    return itsGetNodeType(ctx, obj) == 9;
}

@c fn qjs_its_doc_ev_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const prop = itsGetEventHandlerName(magic);
    const prop_slice = std.mem.span(prop);
    const is_lenient = std.mem.eql(u8, prop_slice, "onmouseenter") || std.mem.eql(u8, prop_slice, "onmouseleave");
    if (!itsIsValidDocumentReceiver(ctx, this_val)) {
        if (is_lenient) return jsUndefined();
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = itsGetRealmState(ctx) orelse return jsNull();
    const m = itsCallMethod1(ctx, state.doc_event_handlers, "get", this_val);
    defer JS_FreeValue(ctx, m);
    if (itsIsObject(m) && itsHasOwnPropStr(ctx, m, prop)) {
        return unsafe { JS_GetPropertyStr(ctx, m, prop) };
    }
    return jsNull();
}

@c fn qjs_its_doc_ev_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const prop = itsGetEventHandlerName(magic);
    const prop_slice = std.mem.span(prop);
    const is_lenient = std.mem.eql(u8, prop_slice, "onmouseenter") || std.mem.eql(u8, prop_slice, "onmouseleave");
    if (!itsIsValidDocumentReceiver(ctx, this_val)) {
        if (is_lenient) return jsUndefined();
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const state = itsGetRealmState(ctx) orelse return jsUndefined();
    let map_obj = itsCallMethod1(ctx, state.doc_event_handlers, "get", this_val);
    if (!itsIsObject(map_obj)) {
        JS_FreeValue(ctx, map_obj);
        map_obj = itsNewNullProtoObject(ctx);
        const sr = itsCallMethod2(ctx, state.doc_event_handlers, "set", this_val, map_obj);
        JS_FreeValue(ctx, sr);
    }
    defer JS_FreeValue(ctx, map_obj);

    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const val = if (v.tag == JS_TAG_OBJECT) JS_DupValue(ctx, v) else jsNull();
    unsafe { * = JS_SetPropertyStr(ctx, map_obj, prop, JS_DupValue(ctx, val)); }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const mark_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_markHtmlEventHandlerHydrated") };
    defer JS_FreeValue(ctx, mark_fn);
    if (JS_IsFunction(ctx, mark_fn)) {
        const prop_js = unsafe { JS_NewStringLen(ctx, prop, prop_slice.len) };
        defer JS_FreeValue(ctx, prop_js);
        const mr = itsCall2(ctx, mark_fn, g, this_val, prop_js);
        if (jsIsException(mr)) itsClearException(ctx);
        JS_FreeValue(ctx, mr);
    }
    const set_slot = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_setEventHandlerSlot") };
    defer JS_FreeValue(ctx, set_slot);
    if (JS_IsFunction(ctx, set_slot)) {
        const ev_type = prop_slice[2..];
        const ev_js = unsafe { JS_NewStringLen(ctx, ev_type.ptr, ev_type.len) };
        defer JS_FreeValue(ctx, ev_js);
        const sr = itsCall3(ctx, set_slot, g, this_val, ev_js, val);
        if (jsIsException(sr)) itsClearException(ctx);
        JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, val);
    return jsUndefined();
}

fn itsInstallEventHandlers(ctx: *JSContext, html_proto: JSValue) {
    let dummy: [1]JSValue = [jsUndefined()];
    let i: usize = 0;
    while (i < 86) : (i += 1) {
        const prop: [*:0]const u8 = unsafe { @ptrCast(GLOBAL_EVENT_HANDLER_NAMES[i].ptr) };
        if (itsHasOwnPropStr(ctx, html_proto, prop)) continue;
        const prop_slice = std.mem.span(prop);

        let gname_buf: [64]u8 = undefined;
        let sname_buf: [64]u8 = undefined;
        let gname_lit: cstring = "get";
        let sname_lit: cstring = "set";
        let gname: [*:0]const u8 = unsafe { @ptrCast(gname_lit.ptr) };
        let sname: [*:0]const u8 = unsafe { @ptrCast(sname_lit.ptr) };
        if (prop_slice.len + 5 < gname_buf.len) {
            std.mem.copyForwards(u8, gname_buf[0..4], "get ");
            std.mem.copyForwards(u8, gname_buf[4 .. 4 + prop_slice.len], prop_slice);
            gname_buf[4 + prop_slice.len] = 0;
            gname = unsafe { @ptrCast(&gname_buf[0]) };

            std.mem.copyForwards(u8, sname_buf[0..4], "set ");
            std.mem.copyForwards(u8, sname_buf[4 .. 4 + prop_slice.len], prop_slice);
            sname_buf[4 + prop_slice.len] = 0;
            sname = unsafe { @ptrCast(&sname_buf[0]) };
        }

        const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_html_ev_get, gname, 0, @as(i32, @intCast(i)), 0, @ptrCast(&dummy[0])) };
        const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_html_ev_set, sname, 1, @as(i32, @intCast(i)), 0, @ptrCast(&dummy[0])) };
        const atom = JS_NewAtom(ctx, prop);
        * = JS_DefinePropertyGetSet(ctx, html_proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, atom);
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Document") };
    defer JS_FreeValue(ctx, doc_ctor);
    if (itsIsTruthy(ctx, doc_ctor)) {
        const doc_proto = unsafe { JS_GetPropertyStr(ctx, doc_ctor, "prototype") };
        defer JS_FreeValue(ctx, doc_proto);
        if (itsIsObject(doc_proto)) {
            let di: usize = 0;
            while (di < 94) : (di += 1) {
                const prop = itsGetEventHandlerName(@as(i32, @intCast(di)));
                if (itsHasOwnPropStr(ctx, doc_proto, prop)) continue;
                const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_doc_ev_get, prop, 0, @as(i32, @intCast(di)), 0, @ptrCast(&dummy[0])) };
                const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_doc_ev_set, prop, 1, @as(i32, @intCast(di)), 0, @ptrCast(&dummy[0])) };
                const atom = JS_NewAtom(ctx, prop);
                * = JS_DefinePropertyGetSet(ctx, doc_proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
                JS_FreeAtom(ctx, atom);
            }
        }
    }
}

// ============================================================================
// 4. innerText / outerText Rendering Engine
// ============================================================================

fn itsCreateRenderedTextFragmentImpl(ctx: *JSContext, str_val: JSValue, doc_val: JSValue): JSValue {
    const d = itsGetDocumentObj(ctx, doc_val);
    defer JS_FreeValue(ctx, d);

    let frag = jsUndefined();
    const g_cdf = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_cdf);
    const native_cdf = unsafe { JS_GetPropertyStr(ctx, g_cdf, "__capsurf_native_createDocumentFragment") };
    defer JS_FreeValue(ctx, native_cdf);
    if (itsIsObject(d) && JS_IsFunction(ctx, native_cdf)) {
        frag = itsCall0(ctx, native_cdf, d);
    } else {
        const create_frag_fn = if (itsIsObject(d)) unsafe { JS_GetPropertyStr(ctx, d, "createDocumentFragment") } else jsUndefined();
        defer JS_FreeValue(ctx, create_frag_fn);
        if (JS_IsFunction(ctx, create_frag_fn)) {
            frag = itsCall0(ctx, create_frag_fn, d);
        } else {
            frag = itsNewGlobal0(ctx, "DocumentFragment");
        }
    }
    if (jsIsException(frag)) return frag;

    const create_text_fn = if (itsIsObject(d)) unsafe { JS_GetPropertyStr(ctx, d, "createTextNode") } else jsUndefined();
    defer JS_FreeValue(ctx, create_text_fn);
    const has_create_text = JS_IsFunction(ctx, create_text_fn);

    const create_el_fn = if (itsIsObject(d)) unsafe { JS_GetPropertyStr(ctx, d, "createElement") } else jsUndefined();
    defer JS_FreeValue(ctx, create_el_fn);
    const has_create_el = JS_IsFunction(ctx, create_el_fn);

    const append_fn = unsafe { JS_GetPropertyStr(ctx, frag, "appendChild") };
    defer JS_FreeValue(ctx, append_fn);

    let slen: usize = 0;
    const cstr_opt = unsafe { JS_ToCStringLen2(ctx, &slen, str_val, 0) };
    if (cstr_opt == null) {
        JS_FreeValue(ctx, frag);
        return jsException();
    }
    const cstr = cstr_opt.?;
    defer JS_FreeCString(ctx, cstr);
    const bytes = unsafe { cstr[0..slen] };

    let pos: usize = 0;
    while (pos < bytes.len) {
        const start = pos;
        while (pos < bytes.len && bytes[pos] != 10 && bytes[pos] != 13) : (pos += 1) {}
        if (pos > start) {
            const chunk = unsafe { JS_NewStringLen(ctx, bytes[start..pos].ptr, pos - start) };
            let text_node = jsUndefined();
            if (has_create_text) {
                text_node = itsCall1(ctx, create_text_fn, d, chunk);
            } else {
                text_node = itsNewGlobal1(ctx, "Text", chunk);
            }
            JS_FreeValue(ctx, chunk);
            if (!jsIsException(text_node) && JS_IsFunction(ctx, append_fn)) {
                const ar = itsCall1(ctx, append_fn, frag, text_node);
                if (jsIsException(ar)) itsClearException(ctx);
                JS_FreeValue(ctx, ar);
            }
            JS_FreeValue(ctx, text_node);
        }
        while (pos < bytes.len && (bytes[pos] == 10 || bytes[pos] == 13)) {
            if (bytes[pos] == 13 && pos + 1 < bytes.len && bytes[pos + 1] == 10) {
                pos += 2;
            } else {
                pos += 1;
            }
            if (has_create_el) {
                const br_name = jsNewString(ctx, "br");
                const br = itsCall1(ctx, create_el_fn, d, br_name);
                JS_FreeValue(ctx, br_name);
                if (!jsIsException(br) && itsIsTruthy(ctx, br) && JS_IsFunction(ctx, append_fn)) {
                    const ar = itsCall1(ctx, append_fn, frag, br);
                    if (jsIsException(ar)) itsClearException(ctx);
                    JS_FreeValue(ctx, ar);
                }
                JS_FreeValue(ctx, br);
            }
        }
    }

    return frag;
}

@c fn qjs_its_create_rendered_text_fragment(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const str_val = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "");
    const doc_val = if (argc >= 2) unsafe { argv[1] } else jsNull();
    const res = itsCreateRenderedTextFragmentImpl(ctx, str_val, doc_val);
    if (argc < 1) JS_FreeValue(ctx, str_val);
    return res;
}

fn itsGetComputedStyleSafe(ctx: *JSContext, el: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "getComputedStyle") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const res = itsCall1(ctx, fn_val, g, el);
    if (jsIsException(res)) {
        itsClearException(ctx);
        return jsNull();
    }
    return res;
}

fn itsGetComputedStylePseudoSafe(ctx: *JSContext, el: JSValue, pseudo: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "getComputedStyle") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const p_val = jsNewString(ctx, pseudo);
    defer JS_FreeValue(ctx, p_val);
    const res = itsCall2(ctx, fn_val, g, el, p_val);
    if (jsIsException(res)) {
        itsClearException(ctx);
        return jsNull();
    }
    return res;
}

fn itsIsHiddenTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "script") ||
        std.mem.eql(u8, tag, "style") ||
        std.mem.eql(u8, tag, "noscript") ||
        std.mem.eql(u8, tag, "noembed") ||
        std.mem.eql(u8, tag, "noframes") ||
        std.mem.eql(u8, tag, "template") ||
        std.mem.eql(u8, tag, "head") ||
        std.mem.eql(u8, tag, "title") ||
        std.mem.eql(u8, tag, "meta") ||
        std.mem.eql(u8, tag, "link") ||
        std.mem.eql(u8, tag, "base") ||
        std.mem.eql(u8, tag, "rp");
}

fn itsIsSvgHiddenTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "defs") ||
        std.mem.eql(u8, tag, "title") ||
        std.mem.eql(u8, tag, "desc") ||
        std.mem.eql(u8, tag, "stop") ||
        std.mem.eql(u8, tag, "metadata") ||
        std.mem.eql(u8, tag, "symbol") ||
        std.mem.eql(u8, tag, "clippath") ||
        std.mem.eql(u8, tag, "mask") ||
        std.mem.eql(u8, tag, "pattern") ||
        std.mem.eql(u8, tag, "marker") ||
        std.mem.eql(u8, tag, "lineargradient") ||
        std.mem.eql(u8, tag, "radialgradient") ||
        std.mem.eql(u8, tag, "filter") ||
        std.mem.eql(u8, tag, "script") ||
        std.mem.eql(u8, tag, "style") ||
        std.mem.eql(u8, tag, "animate") ||
        std.mem.eql(u8, tag, "animatetransform") ||
        std.mem.eql(u8, tag, "animatemotion") ||
        std.mem.eql(u8, tag, "set") ||
        std.mem.eql(u8, tag, "mpath") ||
        std.mem.eql(u8, tag, "view") ||
        std.mem.eql(u8, tag, "cursor") ||
        std.mem.eql(u8, tag, "font");
}

fn itsIsSvgTextTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "text") ||
        std.mem.eql(u8, tag, "tspan") ||
        std.mem.eql(u8, tag, "textpath");
}

fn itsIsBlockDisplay(disp: []const u8): bool {
    return std.mem.eql(u8, disp, "block") ||
        std.mem.eql(u8, disp, "flex") ||
        std.mem.eql(u8, disp, "grid") ||
        std.mem.eql(u8, disp, "list-item") ||
        std.mem.eql(u8, disp, "table") ||
        std.mem.eql(u8, disp, "table-caption") ||
        std.mem.eql(u8, disp, "flow-root");
}

fn itsIsTableRowGroupDisplay(disp: []const u8): bool {
    return std.mem.eql(u8, disp, "table-row-group") ||
        std.mem.eql(u8, disp, "table-header-group") ||
        std.mem.eql(u8, disp, "table-footer-group");
}

fn itsIsTableWsContainer(tag: []const u8, disp: []const u8): bool {
    return std.mem.eql(u8, tag, "table") ||
        std.mem.eql(u8, tag, "thead") ||
        std.mem.eql(u8, tag, "tbody") ||
        std.mem.eql(u8, tag, "tfoot") ||
        std.mem.eql(u8, tag, "tr") ||
        std.mem.eql(u8, tag, "colgroup") ||
        std.mem.eql(u8, disp, "table") ||
        std.mem.eql(u8, disp, "inline-table") ||
        itsIsTableRowGroupDisplay(disp) ||
        std.mem.eql(u8, disp, "table-row") ||
        std.mem.eql(u8, disp, "table-column-group");
}

fn itsIsOnlyAsciiWs(s: []const u8): bool {
    for (c of s) {
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != '\x0c') {
            return false;
        }
    }
    return true;
}

fn itsIsTextNodeOnlyWs(ctx: *JSContext, node: JSValue, alloc: std.mem.Allocator): bool {
    const tc = unsafe { JS_GetPropertyStr(ctx, node, "textContent") };
    if (!jsIsUndefined(tc) && !jsIsNull(tc) && !jsIsException(tc)) {
        defer JS_FreeValue(ctx, tc);
        if (s := itsToSliceAlloc(ctx, tc, alloc)) {
            defer itsFreeBytes(alloc, s);
            return itsIsOnlyAsciiWs(s);
        }
    } else {
        if (jsIsException(tc)) itsClearException(ctx);
        JS_FreeValue(ctx, tc);
    }
    const nv = unsafe { JS_GetPropertyStr(ctx, node, "nodeValue") };
    if (!jsIsUndefined(nv) && !jsIsNull(nv) && !jsIsException(nv)) {
        defer JS_FreeValue(ctx, nv);
        if (s := itsToSliceAlloc(ctx, nv, alloc)) {
            defer itsFreeBytes(alloc, s);
            return itsIsOnlyAsciiWs(s);
        }
    } else {
        if (jsIsException(nv)) itsClearException(ctx);
        JS_FreeValue(ctx, nv);
    }
    const d = unsafe { JS_GetPropertyStr(ctx, node, "data") };
    defer JS_FreeValue(ctx, d);
    if (!jsIsUndefined(d) && !jsIsNull(d) && !jsIsException(d)) {
        if (s := itsToSliceAlloc(ctx, d, alloc)) {
            defer itsFreeBytes(alloc, s);
            return itsIsOnlyAsciiWs(s);
        }
    } else if (jsIsException(d)) {
        itsClearException(ctx);
    }
    return false;
}

fn itsIsBlockTag(tag: []const u8): bool {
    return std.mem.eql(u8, tag, "html") || std.mem.eql(u8, tag, "body") ||
        std.mem.eql(u8, tag, "div") || std.mem.eql(u8, tag, "p") ||
        std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") ||
        std.mem.eql(u8, tag, "h3") || std.mem.eql(u8, tag, "h4") ||
        std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6") ||
        std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "ol") ||
        std.mem.eql(u8, tag, "li") || std.mem.eql(u8, tag, "dl") ||
        std.mem.eql(u8, tag, "dt") || std.mem.eql(u8, tag, "dd") ||
        std.mem.eql(u8, tag, "section") || std.mem.eql(u8, tag, "article") ||
        std.mem.eql(u8, tag, "nav") || std.mem.eql(u8, tag, "aside") ||
        std.mem.eql(u8, tag, "header") || std.mem.eql(u8, tag, "footer") ||
        std.mem.eql(u8, tag, "main") || std.mem.eql(u8, tag, "form") ||
        std.mem.eql(u8, tag, "fieldset") || std.mem.eql(u8, tag, "blockquote") ||
        std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "hr") ||
        std.mem.eql(u8, tag, "figure") || std.mem.eql(u8, tag, "figcaption") ||
        std.mem.eql(u8, tag, "address") || std.mem.eql(u8, tag, "details") ||
        std.mem.eql(u8, tag, "summary") || std.mem.eql(u8, tag, "dialog") ||
        std.mem.eql(u8, tag, "optgroup") || std.mem.eql(u8, tag, "option");
}

fn itsGetLowerTagAlloc(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (ln := itsGetPropStrAlloc(ctx, el, "localName", alloc)) {
        defer itsFreeBytes(alloc, ln);
        if (ln.len > 0) return itsTrimLowerDup(alloc, ln);
    }
    if (tn := itsGetPropStrAlloc(ctx, el, "tagName", alloc)) {
        defer itsFreeBytes(alloc, tn);
        return itsTrimLowerDup(alloc, tn);
    }
    return itsAllocBytes(alloc, 0);
}

fn itsGetElDisplayWithCs(ctx: *JSContext, el: JSValue, cs: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    const tag = itsGetLowerTagAlloc(ctx, el, alloc) orelse return null;
    defer itsFreeBytes(alloc, tag);

    const style = unsafe { JS_GetPropertyStr(ctx, el, "style") };
    defer JS_FreeValue(ctx, style);
    if (itsIsObject(style)) {
        if (d := itsGetPropStrAlloc(ctx, style, "display", alloc)) {
            defer itsFreeBytes(alloc, d);
            const tl = itsTrimLowerDup(alloc, d) orelse return null;
            if (tl.len > 0) return tl;
            itsFreeBytes(alloc, tl);
        }
    }

    if (std.mem.eql(u8, tag, "rp")) {
        const out = itsAllocBytes(alloc, 4) orelse return null;
        std.mem.copyForwards(u8, out, "none");
        return out;
    }

    if (itsIsObject(cs)) {
        if (d := itsGetPropStrAlloc(ctx, cs, "display", alloc)) {
            defer itsFreeBytes(alloc, d);
            const tl = itsTrimLowerDup(alloc, d) orelse return null;
            if (tl.len > 0) {
                if (std.mem.eql(u8, tl, "block") && !itsIsBlockTag(tag)) {
                    let keep_block = false;
                    if (fl := itsGetStylePropTrimLower(ctx, cs, el, "float", "float", alloc)) {
                        defer itsFreeBytes(alloc, fl);
                        if (fl.len > 0 && !std.mem.eql(u8, fl, "none")) keep_block = true;
                    }
                    if (!keep_block) {
                        if (pos := itsGetStylePropTrimLower(ctx, cs, el, "position", "position", alloc)) {
                            defer itsFreeBytes(alloc, pos);
                            if (std.mem.eql(u8, pos, "absolute") || std.mem.eql(u8, pos, "fixed")) keep_block = true;
                        }
                    }
                    if (!keep_block) {
                        const pe = itsGetParentElOrNode(ctx, el);
                        defer JS_FreeValue(ctx, pe);
                        if (itsGetNodeType(ctx, pe) == 1) {
                            const pcs = itsGetComputedStyleSafe(ctx, pe);
                            defer JS_FreeValue(ctx, pcs);
                            if (itsIsObject(pcs)) {
                                if (pd := itsGetPropStrAlloc(ctx, pcs, "display", alloc)) {
                                    defer itsFreeBytes(alloc, pd);
                                    if (pdl := itsTrimLowerDup(alloc, pd)) {
                                        defer itsFreeBytes(alloc, pdl);
                                        if (std.mem.eql(u8, pdl, "flex") || std.mem.eql(u8, pdl, "inline-flex") ||
                                            std.mem.eql(u8, pdl, "grid") || std.mem.eql(u8, pdl, "inline-grid")) {
                                            keep_block = true;
                                        }
                                    }
                                }
                            }
                        }
                    }
                    if (!keep_block) {
                        itsFreeBytes(alloc, tl);
                        const inl = itsAllocBytes(alloc, 6) orelse return null;
                        std.mem.copyForwards(u8, inl, "inline");
                        return inl;
                    }
                }
                return tl;
            }
            itsFreeBytes(alloc, tl);
        }
    }

    let lit: []const u8 = "inline";
    if (itsIsHiddenTag(tag)) lit = "none"
    else if (std.mem.eql(u8, tag, "table")) lit = "table"
    else if (std.mem.eql(u8, tag, "tr")) lit = "table-row"
    else if (std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th")) lit = "table-cell"
    else if (std.mem.eql(u8, tag, "tbody")) lit = "table-row-group"
    else if (std.mem.eql(u8, tag, "thead")) lit = "table-header-group"
    else if (std.mem.eql(u8, tag, "tfoot")) lit = "table-footer-group"
    else if (itsIsBlockTag(tag)) lit = "block";

    const out = itsAllocBytes(alloc, lit.len) orelse return null;
    std.mem.copyForwards(u8, out, lit);
    return out;
}

fn itsIsContentVisibilitySkipped(ctx: *JSContext, el: JSValue, cs_opt: JSValue): bool {
    const alloc = std.heap.c_allocator;
    let owned_cs = jsNull();
    let c = cs_opt;
    if (!itsIsTruthy(ctx, cs_opt)) {
        owned_cs = itsGetComputedStyleSafe(ctx, el);
        c = owned_cs;
    }
    defer JS_FreeValue(ctx, owned_cs);

    if (itsIsObject(c)) {
        if (raw_cv := itsGetPropStrAlloc(ctx, c, "contentVisibility", alloc)) {
            defer itsFreeBytes(alloc, raw_cv);
            if (cv := itsTrimLowerDup(alloc, raw_cv)) {
                defer itsFreeBytes(alloc, cv);
                if (std.mem.eql(u8, cv, "hidden")) return true;
                if (std.mem.eql(u8, cv, "auto") && itsIsObject(el)) {
                    const gbr = unsafe { JS_GetPropertyStr(ctx, el, "getBoundingClientRect") };
                    defer JS_FreeValue(ctx, gbr);
                    if (JS_IsFunction(ctx, gbr)) {
                        const rect = itsCall0(ctx, gbr, el);
                        defer JS_FreeValue(ctx, rect);
                        if (jsIsException(rect)) {
                            itsClearException(ctx);
                        } else if (itsIsObject(rect)) {
                            const g = JS_GetGlobalObject(ctx);
                            defer JS_FreeValue(ctx, g);
                            const win = unsafe { JS_GetPropertyStr(ctx, g, "window") };
                            defer JS_FreeValue(ctx, win);
                            let vw: f64 = 1280.0;
                            let vh: f64 = 720.0;
                            if (itsIsObject(win)) {
                                const iw = unsafe { JS_GetPropertyStr(ctx, win, "innerWidth") };
                                defer JS_FreeValue(ctx, iw);
                                const ih = unsafe { JS_GetPropertyStr(ctx, win, "innerHeight") };
                                defer JS_FreeValue(ctx, ih);
                                let tmp: f64 = 0.0;
                                if (itsIsTruthy(ctx, iw) && JS_ToFloat64(ctx, &tmp, iw) == 0) vw = tmp;
                                if (itsIsTruthy(ctx, ih) && JS_ToFloat64(ctx, &tmp, ih) == 0) vh = tmp;
                            }
                            let bottom: f64 = 0.0;
                            let top: f64 = 0.0;
                            let right: f64 = 0.0;
                            let left: f64 = 0.0;
                            const vb = unsafe { JS_GetPropertyStr(ctx, rect, "bottom") };
                            const vt = unsafe { JS_GetPropertyStr(ctx, rect, "top") };
                            const vr = unsafe { JS_GetPropertyStr(ctx, rect, "right") };
                            const vl = unsafe { JS_GetPropertyStr(ctx, rect, "left") };
                            const ok = JS_ToFloat64(ctx, &bottom, vb) == 0 &&
                                JS_ToFloat64(ctx, &top, vt) == 0 &&
                                JS_ToFloat64(ctx, &right, vr) == 0 &&
                                JS_ToFloat64(ctx, &left, vl) == 0;
                            JS_FreeValue(ctx, vb);
                            JS_FreeValue(ctx, vt);
                            JS_FreeValue(ctx, vr);
                            JS_FreeValue(ctx, vl);
                            if (ok && (bottom <= 0.0 || top >= vh || right <= 0.0 || left >= vw)) {
                                return true;
                            }
                        }
                    }
                }
            }
        }
    }
    return false;
}

fn itsGetParentElOrNode(ctx: *JSContext, el: JSValue): JSValue {
    const pe = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
    if (itsIsTruthy(ctx, pe) && !jsIsException(pe)) return pe;
    if (jsIsException(pe)) itsClearException(ctx);
    JS_FreeValue(ctx, pe);

    const pn = unsafe { JS_GetPropertyStr(ctx, el, "parentNode") };
    if (jsIsException(pn)) {
        itsClearException(ctx);
        JS_FreeValue(ctx, pn);
        return jsNull();
    }
    return pn;
}

fn itsIsElementBeingRendered(ctx: *JSContext, el: JSValue): bool {
    if (itsGetNodeType(ctx, el) != 1) return false;
    const conn = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
    defer JS_FreeValue(ctx, conn);
    if (conn.tag == JS_TAG_BOOL && !itsIsTruthy(ctx, conn)) return false;

    const alloc = std.heap.c_allocator;
    let cur = JS_DupValue(ctx, el);
    while (itsGetNodeType(ctx, cur) == 1) {
        const cs = itsGetComputedStyleSafe(ctx, cur);
        const disp = itsGetElDisplayWithCs(ctx, cur, cs, alloc);
        JS_FreeValue(ctx, cs);
        if (d := disp) {
            const is_none = std.mem.eql(u8, d, "none");
            itsFreeBytes(alloc, d);
            if (is_none) {
                JS_FreeValue(ctx, cur);
                return false;
            }
        }
        if (itsIsContentVisibilitySkipped(ctx, cur, jsNull())) {
            JS_FreeValue(ctx, cur);
            return false;
        }
        const next = itsGetParentElOrNode(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return true;
}

enum RenderedItemKind {
    Text,
    Br,
    Tab,
    Rb,
    InlineAtomicStart,
    InlineAtomicEnd,
}

struct RenderedItem {
    kind: RenderedItemKind,
    text: []u8,
    preserve_ws: bool,
    count: usize,
}

fn itsFreeRenderedItems(alloc: std.mem.Allocator, items: *ManagedVec<RenderedItem>) {
    for (it of items.items) {
        if (it.kind == .Text && it.text.len > 0) {
            itsFreeBytes(alloc, it.text);
        }
    }
    items.deinit();
}

fn itsHasNextRenderedSiblingWithDisplay(ctx: *JSContext, el: JSValue, target_disp: []const u8): bool {
    const alloc = std.heap.c_allocator;
    const parent = unsafe { JS_GetPropertyStr(ctx, el, "parentNode") };
    defer JS_FreeValue(ctx, parent);
    if (itsIsObject(parent)) {
        const siblings = itsGetChildrenArray(ctx, parent);
        defer JS_FreeValue(ctx, siblings);
        const len = itsGetArrayLength(ctx, siblings);
        let found = false;
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const sib = JS_GetPropertyUint32(ctx, siblings, i);
            defer JS_FreeValue(ctx, sib);
            if (!found) {
                if (JS_IsSameValue(ctx, sib, el)) found = true;
                continue;
            }
            if (itsGetNodeType(ctx, sib) == 1) {
                const cs = itsGetComputedStyleSafe(ctx, sib);
                const d_opt = itsGetElDisplayWithCs(ctx, sib, cs, alloc);
                JS_FreeValue(ctx, cs);
                if (d := d_opt) {
                    defer itsFreeBytes(alloc, d);
                    if (!std.mem.eql(u8, d, "none")) {
                        return std.mem.eql(u8, d, target_disp);
                    }
                }
            }
        }
        if (found) return false;
    }

    let sib = unsafe { JS_GetPropertyStr(ctx, el, "nextSibling") };
    while (itsIsObject(sib)) {
        if (itsGetNodeType(ctx, sib) == 1) {
            const cs = itsGetComputedStyleSafe(ctx, sib);
            const d_opt = itsGetElDisplayWithCs(ctx, sib, cs, alloc);
            JS_FreeValue(ctx, cs);
            if (d := d_opt) {
                defer itsFreeBytes(alloc, d);
                if (!std.mem.eql(u8, d, "none")) {
                    JS_FreeValue(ctx, sib);
                    return std.mem.eql(u8, d, target_disp);
                }
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, sib, "nextSibling") };
        JS_FreeValue(ctx, sib);
        sib = next;
    }
    JS_FreeValue(ctx, sib);
    return false;
}

fn itsHasRenderedRow(ctx: *JSContext, group: JSValue, alloc: std.mem.Allocator): bool {
    const kids = itsGetChildrenArray(ctx, group);
    defer JS_FreeValue(ctx, kids);
    const len = itsGetArrayLength(ctx, kids);
    if (len > 0) {
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, kids, i);
            defer JS_FreeValue(ctx, ch);
            if (itsGetNodeType(ctx, ch) == 1) {
                const cs = itsGetComputedStyleSafe(ctx, ch);
                const d_opt = itsGetElDisplayWithCs(ctx, ch, cs, alloc);
                JS_FreeValue(ctx, cs);
                if (d := d_opt) {
                    defer itsFreeBytes(alloc, d);
                    if (std.mem.eql(u8, d, "table-row")) return true;
                }
            }
        }
        return false;
    }
    let ch = unsafe { JS_GetPropertyStr(ctx, group, "firstChild") };
    while (itsIsObject(ch)) {
        if (itsGetNodeType(ctx, ch) == 1) {
            const cs = itsGetComputedStyleSafe(ctx, ch);
            const d_opt = itsGetElDisplayWithCs(ctx, ch, cs, alloc);
            JS_FreeValue(ctx, cs);
            if (d := d_opt) {
                defer itsFreeBytes(alloc, d);
                if (std.mem.eql(u8, d, "table-row")) {
                    JS_FreeValue(ctx, ch);
                    return true;
                }
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, ch, "nextSibling") };
        JS_FreeValue(ctx, ch);
        ch = next;
    }
    JS_FreeValue(ctx, ch);
    return false;
}

fn itsHasNextRenderedRowGroupWithRow(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): bool {
    const parent = unsafe { JS_GetPropertyStr(ctx, el, "parentNode") };
    defer JS_FreeValue(ctx, parent);
    if (itsIsObject(parent)) {
        const siblings = itsGetChildrenArray(ctx, parent);
        defer JS_FreeValue(ctx, siblings);
        const len = itsGetArrayLength(ctx, siblings);
        let found = false;
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const sib = JS_GetPropertyUint32(ctx, siblings, i);
            defer JS_FreeValue(ctx, sib);
            if (!found) {
                if (JS_IsSameValue(ctx, sib, el)) found = true;
                continue;
            }
            if (itsGetNodeType(ctx, sib) == 1) {
                const cs = itsGetComputedStyleSafe(ctx, sib);
                const d_opt = itsGetElDisplayWithCs(ctx, sib, cs, alloc);
                JS_FreeValue(ctx, cs);
                if (d := d_opt) {
                    defer itsFreeBytes(alloc, d);
                    if (std.mem.eql(u8, d, "none")) continue;
                    if (std.mem.eql(u8, d, "table-row")) return true;
                    if (itsIsTableRowGroupDisplay(d) && itsHasRenderedRow(ctx, sib, alloc)) return true;
                }
            }
        }
        if (found) return false;
    }
    let sib = unsafe { JS_GetPropertyStr(ctx, el, "nextSibling") };
    while (itsIsObject(sib)) {
        if (itsGetNodeType(ctx, sib) == 1) {
            const cs = itsGetComputedStyleSafe(ctx, sib);
            const d_opt = itsGetElDisplayWithCs(ctx, sib, cs, alloc);
            JS_FreeValue(ctx, cs);
            if (d := d_opt) {
                defer itsFreeBytes(alloc, d);
                if (!std.mem.eql(u8, d, "none")) {
                    if (std.mem.eql(u8, d, "table-row") ||
                        (itsIsTableRowGroupDisplay(d) && itsHasRenderedRow(ctx, sib, alloc))) {
                        JS_FreeValue(ctx, sib);
                        return true;
                    }
                }
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, sib, "nextSibling") };
        JS_FreeValue(ctx, sib);
        sib = next;
    }
    JS_FreeValue(ctx, sib);
    return false;
}

fn itsGetCsPropTrimLower(
    ctx: *JSContext,
    cs: JSValue,
    camel: [*:0]const u8,
    kebab: [*:0]const u8,
    alloc: std.mem.Allocator,
): ([]u8)? {
    if (!itsIsObject(cs)) return null;
    if (v1 := itsGetPropStrAlloc(ctx, cs, camel, alloc)) {
        defer itsFreeBytes(alloc, v1);
        if (tl := itsTrimLowerDup(alloc, v1)) {
            if (tl.len > 0) return tl;
            itsFreeBytes(alloc, tl);
        }
    }
    if (v2 := itsGetPropStrAlloc(ctx, cs, kebab, alloc)) {
        defer itsFreeBytes(alloc, v2);
        if (tl := itsTrimLowerDup(alloc, v2)) {
            if (tl.len > 0) return tl;
            itsFreeBytes(alloc, tl);
        }
    }
    return null;
}

fn itsGetStylePropTrimLower(
    ctx: *JSContext,
    cs: JSValue,
    node: JSValue,
    camel: [*:0]const u8,
    kebab: [*:0]const u8,
    alloc: std.mem.Allocator,
): ([]u8)? {
    if (v := itsGetCsPropTrimLower(ctx, cs, camel, kebab, alloc)) {
        return v;
    }
    const style = unsafe { JS_GetPropertyStr(ctx, node, "style") };
    defer JS_FreeValue(ctx, style);
    if (itsIsObject(style)) {
        if (v3 := itsGetPropStrAlloc(ctx, style, camel, alloc)) {
            defer itsFreeBytes(alloc, v3);
            if (tl := itsTrimLowerDup(alloc, v3)) {
                if (tl.len > 0) return tl;
                itsFreeBytes(alloc, tl);
            }
        }
    }
    return null;
}

fn itsIsZeroLength(s: []const u8): bool {
    if (s.len == 0) return false;
    if (s[0] != '0') return false;
    let i: usize = 1;
    if (i < s.len && s[i] == '.') {
        i += 1;
        let saw_digit = false;
        while (i < s.len && s[i] == '0') : (i += 1) {
            saw_digit = true;
        }
        if (!saw_digit) return false;
    }
    if (i < s.len && s[i] >= '0' && s[i] <= '9') return false;
    const unit = s[i..];
    return unit.len == 0 ||
        std.mem.eql(u8, unit, "px") ||
        std.mem.eql(u8, unit, "em") ||
        std.mem.eql(u8, unit, "rem") ||
        std.mem.eql(u8, unit, "ch") ||
        std.mem.eql(u8, unit, "ex") ||
        std.mem.eql(u8, unit, "%") ||
        std.mem.eql(u8, unit, "vw") ||
        std.mem.eql(u8, unit, "vh") ||
        std.mem.eql(u8, unit, "vmin") ||
        std.mem.eql(u8, unit, "vmax") ||
        std.mem.eql(u8, unit, "pt") ||
        std.mem.eql(u8, unit, "cm") ||
        std.mem.eql(u8, unit, "mm") ||
        std.mem.eql(u8, unit, "in") ||
        std.mem.eql(u8, unit, "pc") ||
        std.mem.eql(u8, unit, "q");
}

fn itsHasZeroWidth(ctx: *JSContext, cs: JSValue, node: JSValue, alloc: std.mem.Allocator): bool {
    if (cw := itsGetCsPropTrimLower(ctx, cs, "width", "width", alloc)) {
        defer itsFreeBytes(alloc, cw);
        if (itsIsZeroLength(cw)) return true;
    }
    const style = unsafe { JS_GetPropertyStr(ctx, node, "style") };
    defer JS_FreeValue(ctx, style);
    if (itsIsObject(style)) {
        if (sw := itsGetPropStrAlloc(ctx, style, "width", alloc)) {
            defer itsFreeBytes(alloc, sw);
            if (tl := itsTrimLowerDup(alloc, sw)) {
                defer itsFreeBytes(alloc, tl);
                if (itsIsZeroLength(tl)) return true;
            }
        }
    }
    return false;
}

fn itsGetLangAttrTrimLower(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    const get_attr = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, get_attr);
    if (JS_IsFunction(ctx, get_attr)) {
        const k = jsNewString(ctx, "lang");
        const v = itsCall1(ctx, get_attr, el, k);
        JS_FreeValue(ctx, k);
        defer JS_FreeValue(ctx, v);
        if (!jsIsException(v) && !jsIsNull(v) && !jsIsUndefined(v)) {
            if (raw := itsToSliceAlloc(ctx, v, alloc)) {
                defer itsFreeBytes(alloc, raw);
                return itsTrimLowerDup(alloc, raw);
            }
        } else if (jsIsException(v)) {
            itsClearException(ctx);
        }
    }
    const lang_prop = unsafe { JS_GetPropertyStr(ctx, el, "lang") };
    defer JS_FreeValue(ctx, lang_prop);
    if (!jsIsException(lang_prop) && !jsIsNull(lang_prop) && !jsIsUndefined(lang_prop)) {
        if (raw := itsToSliceAlloc(ctx, lang_prop, alloc)) {
            defer itsFreeBytes(alloc, raw);
            if (tl := itsTrimLowerDup(alloc, raw)) {
                if (tl.len > 0) return tl;
                itsFreeBytes(alloc, tl);
            }
        }
    } else if (jsIsException(lang_prop)) {
        itsClearException(ctx);
    }
    return null;
}

fn itsIsTurkishOrAzeriLang(lang: []const u8): bool {
    if (lang.len < 2) return false;
    const is_tr = lang[0] == 't' && lang[1] == 'r';
    const is_az = lang[0] == 'a' && lang[1] == 'z';
    if (!is_tr && !is_az) return false;
    return lang.len == 2 || lang[2] == '-' || lang[2] == '_';
}

fn itsApplyFirstLineTransform(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    items: *ManagedVec<RenderedItem>,
    items_start: usize,
    node: JSValue,
    cs: JSValue,
    base_tt: []const u8,
    lang: []const u8,
) {
    const fl_cs = itsGetComputedStylePseudoSafe(ctx, node, "::first-line");
    defer JS_FreeValue(ctx, fl_cs);
    if (!itsIsObject(fl_cs)) return;

    const fl_tt = itsGetCsPropTrimLower(ctx, fl_cs, "textTransform", "text-transform", alloc) orelse return;
    defer itsFreeBytes(alloc, fl_tt);

    if (std.mem.eql(u8, fl_tt, base_tt)) return;
    if (!std.mem.eql(u8, fl_tt, "uppercase") && !std.mem.eql(u8, fl_tt, "lowercase")) return;

    const zero_width = itsHasZeroWidth(ctx, cs, node, alloc);
    let seen_text = false;
    let idx: usize = items_start;
    while (idx < items.items.len) : (idx += 1) {
        const kind = items.items[idx].kind;
        if (kind == .Br) {
            if (seen_text) break;
            break;
        }
        if (kind == .Rb) {
            if (seen_text) break;
            continue;
        }
        if (kind != .Text) continue;

        const cur_txt = items.items[idx].text;
        if (cur_txt.len == 0) continue;

        if (zero_width) {
            let split_idx: usize = cur_txt.len;
            let pos: usize = 0;
            while (pos < cur_txt.len) : (pos += 1) {
                const c = cur_txt[pos];
                const is_ws = c == ' ' || c == '\t' || c == '\n' || c == '\r';
                if (!is_ws) {
                    seen_text = true;
                } else if (seen_text) {
                    split_idx = pos;
                    break;
                }
            }
            if (split_idx < cur_txt.len) {
                if (split_idx > 0) {
                    const prefix_dup = itsAllocBytes(alloc, split_idx) orelse break;
                    std.mem.copyForwards(u8, prefix_dup, cur_txt[0..split_idx]);
                    const prefix_tt = itsApplyTextTransform(ctx, alloc, prefix_dup, fl_tt, lang);
                    defer itsFreeBytes(alloc, prefix_tt);
                    const rest = cur_txt[split_idx..];
                    const joined = itsAllocBytes(alloc, prefix_tt.len + rest.len) orelse break;
                    std.mem.copyForwards(u8, joined[0..prefix_tt.len], prefix_tt);
                    std.mem.copyForwards(u8, joined[prefix_tt.len..], rest);
                    itsFreeBytes(alloc, cur_txt);
                    items.items[idx].text = joined;
                }
                break;
            }
            if (seen_text) {
                items.items[idx].text = itsApplyTextTransform(ctx, alloc, cur_txt, fl_tt, lang);
            }
        } else {
            seen_text = true;
            items.items[idx].text = itsApplyTextTransform(ctx, alloc, cur_txt, fl_tt, lang);
        }
    }
}

fn itsApplyFirstLetterTransform(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    items: *ManagedVec<RenderedItem>,
    items_start: usize,
    node: JSValue,
    lang: []const u8,
) {
    const fl_cs = itsGetComputedStylePseudoSafe(ctx, node, "::first-letter");
    defer JS_FreeValue(ctx, fl_cs);
    if (!itsIsObject(fl_cs)) return;

    const fl_tt = itsGetCsPropTrimLower(ctx, fl_cs, "textTransform", "text-transform", alloc) orelse return;
    defer itsFreeBytes(alloc, fl_tt);

    const eff_tt: []const u8 = if (std.mem.eql(u8, fl_tt, "capitalize"))
        "uppercase"
    else if (std.mem.eql(u8, fl_tt, "uppercase") || std.mem.eql(u8, fl_tt, "lowercase"))
        fl_tt
    else
        return;

    let idx: usize = items_start;
    while (idx < items.items.len) : (idx += 1) {
        const kind = items.items[idx].kind;
        if (kind == .Br || kind == .InlineAtomicStart || kind == .InlineAtomicEnd) break;
        if (kind == .Rb) continue;
        if (kind != .Text) continue;

        const cur_txt = items.items[idx].text;
        if (cur_txt.len == 0) continue;

        let pos: usize = 0;
        while (pos < cur_txt.len) : (pos += 1) {
            const c = cur_txt[pos];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0C) break;
        }
        if (pos >= cur_txt.len) continue;

        let end: usize = pos;
        while (end < cur_txt.len) {
            const c = cur_txt[end];
            const is_ascii_alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
            const is_ws = c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C;
            if (is_ws) break;
            if (c < 0x80 && !is_ascii_alnum) {
                end += 1;
                continue;
            }
            const clen: usize = if (c < 0x80)
                1
            else if ((c & 0xE0) == 0xC0)
                2
            else if ((c & 0xF0) == 0xE0)
                3
            else if ((c & 0xF8) == 0xF0)
                4
            else
                1;
            end += clen;
            if (end > cur_txt.len) end = cur_txt.len;
            break;
        }
        if (end <= pos) break;

        const mid_len = end - pos;
        const mid_dup = itsAllocBytes(alloc, mid_len) orelse break;
        std.mem.copyForwards(u8, mid_dup, cur_txt[pos..end]);
        const mid_tt = itsApplyTextTransform(ctx, alloc, mid_dup, eff_tt, lang);
        defer itsFreeBytes(alloc, mid_tt);

        const prefix = cur_txt[0..pos];
        const suffix = cur_txt[end..];
        const joined = itsAllocBytes(alloc, prefix.len + mid_tt.len + suffix.len) orelse break;
        if (prefix.len > 0) std.mem.copyForwards(u8, joined[0..prefix.len], prefix);
        if (mid_tt.len > 0) std.mem.copyForwards(u8, joined[prefix.len..prefix.len + mid_tt.len], mid_tt);
        if (suffix.len > 0) std.mem.copyForwards(u8, joined[prefix.len + mid_tt.len..], suffix);
        itsFreeBytes(alloc, cur_txt);
        items.items[idx].text = joined;
        break;
    }
}

fn itsApplyTextTransform(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    raw: []u8,
    tt: []const u8,
    lang: []const u8,
): []u8 {
    if (std.mem.eql(u8, tt, "none") || tt.len == 0) return raw;
    const is_upper = std.mem.eql(u8, tt, "uppercase");
    const is_lower = std.mem.eql(u8, tt, "lowercase");
    if (!is_upper && !is_lower) return raw;

    const is_tr_az = itsIsTurkishOrAzeriLang(lang);
    let src: []u8 = raw;
    let has_non_ascii = false;

    if (is_tr_az) {
        let out = OwnedBytes.init(alloc);
        let i: usize = 0;
        let ok = true;
        while (i < raw.len) {
            const c = raw[i];
            if (is_upper && c == 'i') {
                out.appendByte(0xC4) catch {
                    ok = false;
                    break;
                };
                out.appendByte(0xB0) catch {
                    ok = false;
                    break;
                };
                i += 1;
            } else if (is_upper && c == 0xC4 && i + 1 < raw.len && raw[i + 1] == 0xB1) {
                out.appendByte('I') catch {
                    ok = false;
                    break;
                };
                i += 2;
            } else if (is_upper && c == 0xC4 && i + 1 < raw.len && raw[i + 1] == 0xB0) {
                out.appendByte(0xC4) catch {
                    ok = false;
                    break;
                };
                out.appendByte(0xB0) catch {
                    ok = false;
                    break;
                };
                i += 2;
            } else if (is_lower && c == 0xC4 && i + 1 < raw.len && raw[i + 1] == 0xB0) {
                out.appendByte('i') catch {
                    ok = false;
                    break;
                };
                i += 2;
            } else if (is_lower && c == 0xC4 && i + 1 < raw.len && raw[i + 1] == 0xB1) {
                out.appendByte(0xC4) catch {
                    ok = false;
                    break;
                };
                out.appendByte(0xB1) catch {
                    ok = false;
                    break;
                };
                i += 2;
            } else if (is_lower && c == 'I' && i + 2 < raw.len && raw[i + 1] == 0xCC && raw[i + 2] == 0x87) {
                out.appendByte('i') catch {
                    ok = false;
                    break;
                };
                i += 3;
            } else if (is_lower && c == 'I') {
                out.appendByte(0xC4) catch {
                    ok = false;
                    break;
                };
                out.appendByte(0xB1) catch {
                    ok = false;
                    break;
                };
                i += 1;
            } else if (is_upper && c >= 'a' && c <= 'z') {
                out.appendByte(c - 32) catch {
                    ok = false;
                    break;
                };
                i += 1;
            } else if (is_lower && c >= 'A' && c <= 'Z') {
                out.appendByte(c + 32) catch {
                    ok = false;
                    break;
                };
                i += 1;
            } else {
                if (c >= 0x80) has_non_ascii = true;
                out.appendByte(c) catch {
                    ok = false;
                    break;
                };
                i += 1;
            }
        }
        if (ok) {
            if (owned := out.toOwnedSlice() catch null) {
                itsFreeBytes(alloc, raw);
                if (!has_non_ascii) return owned;
                src = owned;
            } else {
                out.deinit();
                for (b of raw) {
                    if (b >= 0x80) {
                        has_non_ascii = true;
                        break;
                    }
                }
            }
        } else {
            out.deinit();
            for (b of raw) {
                if (b >= 0x80) {
                    has_non_ascii = true;
                    break;
                }
            }
        }
    } else {
        for (b of raw) {
            if (b >= 0x80) {
                has_non_ascii = true;
                break;
            }
        }
        if (!has_non_ascii) {
            let i: usize = 0;
            while (i < raw.len) : (i += 1) {
                const c = raw[i];
                if (is_upper && c >= 'a' && c <= 'z') raw[i] = c - 32;
                if (is_lower && c >= 'A' && c <= 'Z') raw[i] = c + 32;
            }
            return raw;
        }
    }

    const s_js = unsafe { JS_NewStringLen(ctx, src.ptr, src.len) };
    defer JS_FreeValue(ctx, s_js);
    const out_js = if (is_upper) itsCallMethod0(ctx, s_js, "toUpperCase") else itsCallMethod0(ctx, s_js, "toLowerCase");
    defer JS_FreeValue(ctx, out_js);
    if (!jsIsException(out_js)) {
        if (out_buf := itsToSliceAlloc(ctx, out_js, alloc)) {
            itsFreeBytes(alloc, src);
            return out_buf;
        }
    } else {
        itsClearException(ctx);
    }
    return src;
}

fn itsNormalizeCrLf(alloc: std.mem.Allocator, src: []const u8): ([]u8)? {
    let out = OwnedBytes.init(alloc);
    errdefer out.deinit();
    let i: usize = 0;
    while (i < src.len) {
        if (src[i] == '\r') {
            out.appendByte('\n') catch return null;
            if (i + 1 < src.len && src[i + 1] == '\n') {
                i += 2;
            } else {
                i += 1;
            }
        } else {
            out.appendByte(src[i]) catch return null;
            i += 1;
        }
    }
    return out.toOwnedSlice() catch null;
}

fn itsCollapseSpaces(alloc: std.mem.Allocator, src: []const u8, include_newlines: bool): ([]u8)? {
    let out = OwnedBytes.init(alloc);
    errdefer out.deinit();
    let in_ws = false;
    for (c of src) {
        const is_ws = if (include_newlines)
            (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C)
        else
            (c == ' ' || c == '\t' || c == 0x0C);
        if (is_ws) {
            if (!in_ws) {
                out.appendByte(' ') catch return null;
                in_ws = true;
            }
        } else {
            out.appendByte(c) catch return null;
            in_ws = false;
        }
    }
    return out.toOwnedSlice() catch null;
}

fn itsIsSelectOptionHidden(ctx: *JSContext, el: JSValue, alloc: std.mem.Allocator): bool {
    const hid = unsafe { JS_GetPropertyStr(ctx, el, "hidden") };
    const is_hid = hid.tag == JS_TAG_BOOL && itsIsTruthy(ctx, hid);
    JS_FreeValue(ctx, hid);
    if (is_hid) return true;

    const has_attr_fn = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, has_attr_fn);
    if (JS_IsFunction(ctx, has_attr_fn)) {
        const h_str = jsNewString(ctx, "hidden");
        const hr = itsCall1(ctx, has_attr_fn, el, h_str);
        JS_FreeValue(ctx, h_str);
        const has_h = !jsIsException(hr) && itsIsTruthy(ctx, hr);
        if (jsIsException(hr)) itsClearException(ctx);
        JS_FreeValue(ctx, hr);
        if (has_h) return true;
    }

    const cs = itsGetComputedStyleSafe(ctx, el);
    defer JS_FreeValue(ctx, cs);
    if (disp := itsGetElDisplayWithCs(ctx, el, cs, alloc)) {
        defer itsFreeBytes(alloc, disp);
        if (std.mem.eql(u8, disp, "none")) return true;
    }
    if (itsIsContentVisibilitySkipped(ctx, el, cs)) return true;
    return false;
}

fn itsWalkSelectContents(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    items: *ManagedVec<RenderedItem>,
    node: JSValue,
    inherited_vis: []const u8,
    inherited_ws: []const u8,
    inherited_tt: []const u8,
    inherited_lang: []const u8,
    seen_option: bool,
): bool {
    let seen = seen_option;
    const kids = itsGetChildrenArray(ctx, node);
    defer JS_FreeValue(ctx, kids);
    const klen = itsGetArrayLength(ctx, kids);
    if (klen > 0) {
        let ki: u32 = 0;
        while (ki < klen) : (ki += 1) {
            const child = JS_GetPropertyUint32(ctx, kids, ki);
            defer JS_FreeValue(ctx, child);
            if (!itsIsObject(child) || itsGetNodeType(ctx, child) != 1) continue;
            const ctag = itsGetLowerTagAlloc(ctx, child, alloc) orelse continue;
            defer itsFreeBytes(alloc, ctag);
            if (std.mem.eql(u8, ctag, "optgroup")) {
                if (itsIsSelectOptionHidden(ctx, child, alloc)) continue;
                * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: 1 }) catch {};
                seen = itsWalkSelectContents(ctx, alloc, items, child, inherited_vis, inherited_ws, inherited_tt, inherited_lang, seen);
                * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: 1 }) catch {};
            } else if (std.mem.eql(u8, ctag, "option")) {
                if (itsIsSelectOptionHidden(ctx, child, alloc)) continue;
                * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: 1 }) catch {};
                seen = true;
                itsWalkRenderedText(ctx, alloc, items, child, inherited_vis, inherited_ws, inherited_tt, inherited_lang, false, false, false);
                * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: 1 }) catch {};
            } else if (!itsIsHiddenTag(ctag)) {
                if (itsIsSelectOptionHidden(ctx, child, alloc)) continue;
                seen = itsWalkSelectContents(ctx, alloc, items, child, inherited_vis, inherited_ws, inherited_tt, inherited_lang, seen);
            }
        }
    } else {
        let ch = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
        while (itsIsObject(ch)) {
            const next = unsafe { JS_GetPropertyStr(ctx, ch, "nextSibling") };
            if (itsGetNodeType(ctx, ch) == 1) {
                if (ctag := itsGetLowerTagAlloc(ctx, ch, alloc)) {
                    defer itsFreeBytes(alloc, ctag);
                    if (std.mem.eql(u8, ctag, "optgroup")) {
                        if (!itsIsSelectOptionHidden(ctx, ch, alloc)) {
                            * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: 1 }) catch {};
                            seen = itsWalkSelectContents(ctx, alloc, items, ch, inherited_vis, inherited_ws, inherited_tt, inherited_lang, seen);
                            * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: 1 }) catch {};
                        }
                    } else if (std.mem.eql(u8, ctag, "option")) {
                        if (!itsIsSelectOptionHidden(ctx, ch, alloc)) {
                            * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: 1 }) catch {};
                            seen = true;
                            itsWalkRenderedText(ctx, alloc, items, ch, inherited_vis, inherited_ws, inherited_tt, inherited_lang, false, false, false);
                            * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: 1 }) catch {};
                        }
                    } else if (!itsIsHiddenTag(ctag)) {
                        if (!itsIsSelectOptionHidden(ctx, ch, alloc)) {
                            seen = itsWalkSelectContents(ctx, alloc, items, ch, inherited_vis, inherited_ws, inherited_tt, inherited_lang, seen);
                        }
                    }
                }
            }
            JS_FreeValue(ctx, ch);
            ch = next;
        }
        JS_FreeValue(ctx, ch);
    }
    return seen;
}

fn itsWalkRenderedText(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    items: *ManagedVec<RenderedItem>,
    node: JSValue,
    inherited_vis: []const u8,
    inherited_ws: []const u8,
    inherited_tt: []const u8,
    inherited_lang: []const u8,
    is_root: bool,
    in_svg: bool,
    in_svg_text: bool,
) {
    if (!itsIsObject(node)) return;
    const nt = itsGetNodeType(ctx, node);
    if (nt == 3) {
        if (in_svg && !in_svg_text) return;
        if (std.mem.eql(u8, inherited_vis, "hidden") || std.mem.eql(u8, inherited_vis, "collapse")) return;

        let raw_opt: ([]u8)? = null;
        const tc = unsafe { JS_GetPropertyStr(ctx, node, "textContent") };
        if (!jsIsUndefined(tc) && !jsIsNull(tc) && !jsIsException(tc)) {
            if (s := itsToSliceAlloc(ctx, tc, alloc)) {
                if (s.len > 0) raw_opt = s else itsFreeBytes(alloc, s);
            }
        } else if (jsIsException(tc)) {
            itsClearException(ctx);
        }
        JS_FreeValue(ctx, tc);

        if (raw_opt == null) {
            const nv = unsafe { JS_GetPropertyStr(ctx, node, "nodeValue") };
            if (!jsIsUndefined(nv) && !jsIsNull(nv) && !jsIsException(nv)) {
                raw_opt = itsToSliceAlloc(ctx, nv, alloc);
            } else {
                if (jsIsException(nv)) itsClearException(ctx);
                const d = unsafe { JS_GetPropertyStr(ctx, node, "data") };
                if (!jsIsUndefined(d) && !jsIsNull(d) && !jsIsException(d)) {
                    raw_opt = itsToSliceAlloc(ctx, d, alloc);
                } else if (jsIsException(d)) {
                    itsClearException(ctx);
                }
                JS_FreeValue(ctx, d);
            }
            JS_FreeValue(ctx, nv);
        }

        const raw0 = raw_opt orelse return;
        if (raw0.len == 0) {
            itsFreeBytes(alloc, raw0);
            return;
        }
        const raw = itsApplyTextTransform(ctx, alloc, raw0, inherited_tt, inherited_lang);
        defer itsFreeBytes(alloc, raw);

        const preserve = std.mem.eql(u8, inherited_ws, "pre") ||
            std.mem.eql(u8, inherited_ws, "pre-wrap") ||
            std.mem.eql(u8, inherited_ws, "break-spaces");

        if (preserve) {
            if (norm := itsNormalizeCrLf(alloc, raw)) {
                items.push(RenderedItem{
                    .kind: .Text,
                    .text: norm,
                    .preserve_ws: true,
                    .count: 0,
                }) catch itsFreeBytes(alloc, norm);
            }
        } else if (std.mem.eql(u8, inherited_ws, "pre-line")) {
            if (norm := itsNormalizeCrLf(alloc, raw)) {
                defer itsFreeBytes(alloc, norm);
                let start: usize = 0;
                let part_idx: usize = 0;
                let pos: usize = 0;
                while (pos <= norm.len) : (pos += 1) {
                    if (pos == norm.len || norm[pos] == '\n') {
                        if (part_idx > 0) {
                            * = items.push(RenderedItem{ .kind: .Br, .text: "", .preserve_ws: false, .count: 0 }) catch {};
                        }
                        if (col := itsCollapseSpaces(alloc, norm[start..pos], false)) {
                            if (col.len > 0) {
                                items.push(RenderedItem{ .kind: .Text, .text: col, .preserve_ws: false, .count: 0 }) catch itsFreeBytes(alloc, col);
                            } else {
                                itsFreeBytes(alloc, col);
                            }
                        }
                        start = pos + 1;
                        part_idx += 1;
                    }
                }
            }
        } else {
            if (col := itsCollapseSpaces(alloc, raw, true)) {
                if (col.len > 0) {
                    items.push(RenderedItem{ .kind: .Text, .text: col, .preserve_ws: false, .count: 0 }) catch itsFreeBytes(alloc, col);
                } else {
                    itsFreeBytes(alloc, col);
                }
            }
        }
        return;
    }

    if (nt != 1) return;

    const tag = itsGetLowerTagAlloc(ctx, node, alloc) orelse return;
    defer itsFreeBytes(alloc, tag);

    if (!is_root && std.mem.eql(u8, tag, "noscript")) return;
    if (!is_root && (std.mem.eql(u8, tag, "noembed") || std.mem.eql(u8, tag, "noframes"))) {
        let has_override = false;
        const st = unsafe { JS_GetPropertyStr(ctx, node, "style") };
        if (itsIsObject(st)) {
            if (d := itsGetPropStrAlloc(ctx, st, "display", alloc)) {
                defer itsFreeBytes(alloc, d);
                if (itsTrimSlice(d).len > 0) has_override = true;
            }
        }
        JS_FreeValue(ctx, st);
        if (!has_override) return;
    }
    if (!is_root && in_svg && itsIsSvgHiddenTag(tag)) return;
    if (!is_root) {
        const hid = unsafe { JS_GetPropertyStr(ctx, node, "hidden") };
        const is_hid = hid.tag == JS_TAG_BOOL && itsIsTruthy(ctx, hid);
        JS_FreeValue(ctx, hid);
        if (is_hid) return;

        const has_attr_fn = unsafe { JS_GetPropertyStr(ctx, node, "hasAttribute") };
        defer JS_FreeValue(ctx, has_attr_fn);
        if (JS_IsFunction(ctx, has_attr_fn)) {
            const h_str = jsNewString(ctx, "hidden");
            const hr = itsCall1(ctx, has_attr_fn, node, h_str);
            JS_FreeValue(ctx, h_str);
            const has_h = !jsIsException(hr) && itsIsTruthy(ctx, hr);
            if (jsIsException(hr)) itsClearException(ctx);
            JS_FreeValue(ctx, hr);
            if (has_h) return;
        }
    }

    const cs = itsGetComputedStyleSafe(ctx, node);
    defer JS_FreeValue(ctx, cs);
    const disp = itsGetElDisplayWithCs(ctx, node, cs, alloc) orelse return;
    defer itsFreeBytes(alloc, disp);

    if (!is_root && std.mem.eql(u8, disp, "none")) return;
    if (!is_root && itsIsContentVisibilitySkipped(ctx, node, cs)) return;

    let vis_owned: ([]u8)? = itsGetStylePropTrimLower(ctx, cs, node, "visibility", "visibility", alloc);
    defer if (v := vis_owned) itsFreeBytes(alloc, v);
    const vis: []const u8 = vis_owned ?? inherited_vis;

    let ws_owned: ([]u8)? = itsGetStylePropTrimLower(ctx, cs, node, "whiteSpace", "white-space", alloc);
    defer if (w := ws_owned) itsFreeBytes(alloc, w);
    const ws: []const u8 = if (ws_owned != null) ws_owned.? else if (std.mem.eql(u8, tag, "pre") || std.mem.eql(u8, tag, "textarea")) "pre" else inherited_ws;

    let tt_owned: ([]u8)? = itsGetStylePropTrimLower(ctx, cs, node, "textTransform", "text-transform", alloc);
    defer if (t := tt_owned) itsFreeBytes(alloc, t);
    const tt: []const u8 = tt_owned ?? inherited_tt;

    let lang_owned: ([]u8)? = itsGetLangAttrTrimLower(ctx, node, alloc);
    defer if (l := lang_owned) itsFreeBytes(alloc, l);
    const lang: []const u8 = lang_owned ?? inherited_lang;

    const vis_hidden = std.mem.eql(u8, vis, "hidden") || std.mem.eql(u8, vis, "collapse");

    if (std.mem.eql(u8, tag, "br")) {
        if (!is_root && !vis_hidden) {
            * = items.push(RenderedItem{ .kind: .Br, .text: "", .preserve_ws: false, .count: 0 }) catch {};
        }
        return;
    }

    const is_p = std.mem.eql(u8, tag, "p");
    const is_opt = std.mem.eql(u8, tag, "optgroup") || std.mem.eql(u8, tag, "option");
    const is_block = !is_root && (itsIsBlockDisplay(disp) || is_p || is_opt);
    const is_atomic_inline = !is_root && !is_block && (
        std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "select") || std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "canvas") ||
        std.mem.eql(u8, tag, "video") || std.mem.eql(u8, tag, "audio") ||
        std.mem.eql(u8, tag, "svg") || std.mem.eql(u8, tag, "object") ||
        std.mem.eql(u8, tag, "iframe") || std.mem.eql(u8, tag, "meter") ||
        std.mem.eql(u8, tag, "progress") ||
        std.mem.eql(u8, disp, "inline-block") ||
        std.mem.eql(u8, disp, "inline-flex") ||
        std.mem.eql(u8, disp, "inline-grid")
    );
    if (is_atomic_inline && !vis_hidden) {
        * = items.push(RenderedItem{ .kind: .InlineAtomicStart, .text: "", .preserve_ws: false, .count: 0 }) catch {};
    }
    if (is_block) {
        * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: if (is_p && !vis_hidden) 2 else 1 }) catch {};
    }
    if (std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "textarea") ||
        std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "canvas") ||
        std.mem.eql(u8, tag, "iframe") || std.mem.eql(u8, tag, "audio") ||
        std.mem.eql(u8, tag, "video") || std.mem.eql(u8, tag, "object")) {
        if (is_atomic_inline && !vis_hidden) {
            * = items.push(RenderedItem{ .kind: .InlineAtomicEnd, .text: "", .preserve_ws: false, .count: 0 }) catch {};
        }
        return;
    }

    if (own_cv := itsGetStylePropTrimLower(ctx, cs, node, "contentVisibility", "content-visibility", alloc)) {
        const skip_cv = std.mem.eql(u8, own_cv, "hidden");
        itsFreeBytes(alloc, own_cv);
        if (skip_cv) return;
    }

    if (std.mem.eql(u8, tag, "select")) {
        * = itsWalkSelectContents(ctx, alloc, items, node, vis, ws, tt, lang, false);
        if (!is_root && is_block) {
            * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: 1 }) catch {};
        }
        if (is_atomic_inline && !vis_hidden) {
            * = items.push(RenderedItem{ .kind: .InlineAtomicEnd, .text: "", .preserve_ws: false, .count: 0 }) catch {};
        }
        return;
    }

    let is_closed_details = false;
    if (std.mem.eql(u8, tag, "details")) {
        let is_open = false;
        const op = unsafe { JS_GetPropertyStr(ctx, node, "open") };
        if (op.tag == JS_TAG_BOOL) {
            is_open = itsIsTruthy(ctx, op);
        }
        JS_FreeValue(ctx, op);
        if (!is_open) {
            const has_attr_fn = unsafe { JS_GetPropertyStr(ctx, node, "hasAttribute") };
            defer JS_FreeValue(ctx, has_attr_fn);
            if (JS_IsFunction(ctx, has_attr_fn)) {
                const o_str = jsNewString(ctx, "open");
                const orv = itsCall1(ctx, has_attr_fn, node, o_str);
                JS_FreeValue(ctx, o_str);
                if (!jsIsException(orv) && itsIsTruthy(ctx, orv)) {
                    is_open = true;
                } else if (jsIsException(orv)) {
                    itsClearException(ctx);
                }
                JS_FreeValue(ctx, orv);
            }
        }
        is_closed_details = !is_open;
    }

    const is_block_container = is_block || (is_root && itsIsBlockDisplay(disp));
    const items_start = items.items.len;

    let child_in_svg = in_svg;
    let child_in_svg_text = in_svg_text;
    if (std.mem.eql(u8, tag, "svg")) {
        child_in_svg = true;
        child_in_svg_text = false;
    } else if (in_svg && std.mem.eql(u8, tag, "foreignobject")) {
        child_in_svg = false;
        child_in_svg_text = false;
    } else if (in_svg && itsIsSvgTextTag(tag)) {
        child_in_svg_text = true;
    }

    const skip_ws_text = itsIsTableWsContainer(tag, disp);
    const kids = itsGetChildrenArray(ctx, node);
    defer JS_FreeValue(ctx, kids);
    const klen = itsGetArrayLength(ctx, kids);
    if (klen > 0) {
        let ki: u32 = 0;
        while (ki < klen) : (ki += 1) {
            const child = JS_GetPropertyUint32(ctx, kids, ki);
            if (is_closed_details) {
                let is_summary = false;
                if (itsGetNodeType(ctx, child) == 1) {
                    if (ctag := itsGetLowerTagAlloc(ctx, child, alloc)) {
                        is_summary = std.mem.eql(u8, ctag, "summary");
                        itsFreeBytes(alloc, ctag);
                    }
                }
                if (is_summary) {
                    itsWalkRenderedText(ctx, alloc, items, child, vis, ws, tt, lang, false, child_in_svg, child_in_svg_text);
                    JS_FreeValue(ctx, child);
                    break;
                }
                JS_FreeValue(ctx, child);
                continue;
            }
            if (!(skip_ws_text && itsGetNodeType(ctx, child) == 3 && itsIsTextNodeOnlyWs(ctx, child, alloc))) {
                itsWalkRenderedText(ctx, alloc, items, child, vis, ws, tt, lang, false, child_in_svg, child_in_svg_text);
            }
            JS_FreeValue(ctx, child);
        }
    } else {
        let ch = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
        while (itsIsObject(ch)) {
            if (is_closed_details) {
                let is_summary = false;
                if (itsGetNodeType(ctx, ch) == 1) {
                    if (ctag := itsGetLowerTagAlloc(ctx, ch, alloc)) {
                        is_summary = std.mem.eql(u8, ctag, "summary");
                        itsFreeBytes(alloc, ctag);
                    }
                }
                if (is_summary) {
                    itsWalkRenderedText(ctx, alloc, items, ch, vis, ws, tt, lang, false, child_in_svg, child_in_svg_text);
                    JS_FreeValue(ctx, ch);
                    ch = jsUndefined();
                    break;
                }
                const next = unsafe { JS_GetPropertyStr(ctx, ch, "nextSibling") };
                JS_FreeValue(ctx, ch);
                ch = next;
                continue;
            }
            if (!(skip_ws_text && itsGetNodeType(ctx, ch) == 3 && itsIsTextNodeOnlyWs(ctx, ch, alloc))) {
                itsWalkRenderedText(ctx, alloc, items, ch, vis, ws, tt, lang, false, child_in_svg, child_in_svg_text);
            }
            const next = unsafe { JS_GetPropertyStr(ctx, ch, "nextSibling") };
            JS_FreeValue(ctx, ch);
            ch = next;
        }
        JS_FreeValue(ctx, ch);
    }

    if (is_block_container && items.items.len > items_start) {
        itsApplyFirstLineTransform(ctx, alloc, items, items_start, node, cs, tt, lang);
        itsApplyFirstLetterTransform(ctx, alloc, items, items_start, node, lang);
    }

    if (!is_root) {
        if (std.mem.eql(u8, disp, "table-cell")) {
            if (itsHasNextRenderedSiblingWithDisplay(ctx, node, "table-cell")) {
                * = items.push(RenderedItem{ .kind: .Tab, .text: "", .preserve_ws: false, .count: 0 }) catch {};
            }
        } else if (std.mem.eql(u8, disp, "table-row")) {
            if (itsHasNextRenderedSiblingWithDisplay(ctx, node, "table-row")) {
                * = items.push(RenderedItem{ .kind: .Br, .text: "", .preserve_ws: false, .count: 0 }) catch {};
            }
        } else if (itsIsTableRowGroupDisplay(disp)) {
            if (itsHasRenderedRow(ctx, node, alloc) && itsHasNextRenderedRowGroupWithRow(ctx, node, alloc)) {
                * = items.push(RenderedItem{ .kind: .Br, .text: "", .preserve_ws: false, .count: 0 }) catch {};
            }
        } else if (is_block) {
            * = items.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: if (is_p && !vis_hidden) 2 else 1 }) catch {};
        }
    }
    if (is_atomic_inline && !vis_hidden) {
        * = items.push(RenderedItem{ .kind: .InlineAtomicEnd, .text: "", .preserve_ws: false, .count: 0 }) catch {};
    }
}

fn itsCollectRenderedTextImpl(ctx: *JSContext, root: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    let items = ManagedVec<RenderedItem>.init(alloc);
    defer itsFreeRenderedItems(alloc, &items);

    const root_cs = itsGetComputedStyleSafe(ctx, root);
    defer JS_FreeValue(ctx, root_cs);

    let root_vis_owned: ([]u8)? = null;
    if (itsIsObject(root_cs)) {
        if (v := itsGetPropStrAlloc(ctx, root_cs, "visibility", alloc)) {
            defer itsFreeBytes(alloc, v);
            if (tl := itsTrimLowerDup(alloc, v)) {
                if (tl.len > 0) root_vis_owned = tl else itsFreeBytes(alloc, tl);
            }
        }
    }
    defer if (v := root_vis_owned) itsFreeBytes(alloc, v);
    const root_vis: []const u8 = root_vis_owned ?? "visible";

    const root_tag = itsGetLowerTagAlloc(ctx, root, alloc) orelse return jsNewString(ctx, "");
    defer itsFreeBytes(alloc, root_tag);

    let root_ws_owned: ([]u8)? = null;
    if (itsIsObject(root_cs)) {
        if (v1 := itsGetPropStrAlloc(ctx, root_cs, "whiteSpace", alloc)) {
            defer itsFreeBytes(alloc, v1);
            if (tl := itsTrimLowerDup(alloc, v1)) {
                if (tl.len > 0) root_ws_owned = tl else itsFreeBytes(alloc, tl);
            }
        }
        if (root_ws_owned == null) {
            if (v2 := itsGetPropStrAlloc(ctx, root_cs, "white-space", alloc)) {
                defer itsFreeBytes(alloc, v2);
                if (tl := itsTrimLowerDup(alloc, v2)) {
                    if (tl.len > 0) root_ws_owned = tl else itsFreeBytes(alloc, tl);
                }
            }
        }
    }
    defer if (w := root_ws_owned) itsFreeBytes(alloc, w);
    const root_ws: []const u8 = if (root_ws_owned != null) root_ws_owned.? else if (std.mem.eql(u8, root_tag, "pre")) "pre" else "normal";

    let root_tt_owned: ([]u8)? = null;
    let root_lang_owned: ([]u8)? = null;
    let cur = JS_DupValue(ctx, root);
    while (itsGetNodeType(ctx, cur) == 1) {
        if (root_tt_owned == null) {
            let ccs = if (JS_IsSameValue(ctx, cur, root)) JS_DupValue(ctx, root_cs) else itsGetComputedStyleSafe(ctx, cur);
            const ctt = itsGetStylePropTrimLower(ctx, ccs, cur, "textTransform", "text-transform", alloc);
            JS_FreeValue(ctx, ccs);
            if (ctt != null) {
                root_tt_owned = ctt;
            }
        }
        if (root_lang_owned == null) {
            const clang = itsGetLangAttrTrimLower(ctx, cur, alloc);
            if (clang != null) {
                root_lang_owned = clang;
            }
        }
        if (root_tt_owned != null && root_lang_owned != null) break;
        const next = itsGetParentElOrNode(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    defer if (t := root_tt_owned) itsFreeBytes(alloc, t);
    const root_tt: []const u8 = root_tt_owned ?? "none";
    defer if (l := root_lang_owned) itsFreeBytes(alloc, l);
    const root_lang: []const u8 = root_lang_owned ?? "";

    itsWalkRenderedText(ctx, alloc, &items, root, root_vis, root_ws, root_tt, root_lang, true, false, false);

    // 1. Merge consecutive collapsible text items and collapse adjacent spaces
    let merged = ManagedVec<RenderedItem>.init(alloc);
    defer itsFreeRenderedItems(alloc, &merged);

    for (it of items.items) {
        if (it.kind == .Rb) {
            if (merged.items.len > 0 && merged.items[merged.items.len - 1].kind == .Rb) {
                const prev_cnt = merged.items[merged.items.len - 1].count;
                if (it.count > prev_cnt) merged.items[merged.items.len - 1].count = it.count;
            } else {
                * = merged.push(RenderedItem{ .kind: .Rb, .text: "", .preserve_ws: false, .count: it.count }) catch {};
            }
        } else if (it.kind == .Text && !it.preserve_ws) {
            if (merged.items.len > 0 && merged.items[merged.items.len - 1].kind == .Text && !merged.items[merged.items.len - 1].preserve_ws) {
                const prev_txt = merged.items[merged.items.len - 1].text;
                let joined = OwnedBytes.init(alloc);
                * = joined.appendSlice(prev_txt) catch {};
                * = joined.appendSlice(it.text) catch {};
                const joined_slice = joined.toOwnedSlice() catch "";
                const collapsed = itsCollapseSpaces(alloc, joined_slice, false) orelse joined_slice;
                const diff_ptr = unsafe { @intFromPtr(collapsed.ptr) != @intFromPtr(joined_slice.ptr) };
                if (diff_ptr && joined_slice.len > 0) itsFreeBytes(alloc, joined_slice);
                if (prev_txt.len > 0) itsFreeBytes(alloc, prev_txt);
                const col_owned = itsAllocBytes(alloc, collapsed.len) orelse {
                    if (diff_ptr && collapsed.len > 0) itsFreeBytes(alloc, collapsed);
                    continue;
                };
                if (col_owned.len > 0) std.mem.copyForwards(u8, col_owned, collapsed);
                if (diff_ptr && collapsed.len > 0) itsFreeBytes(alloc, collapsed);
                merged.items[merged.items.len - 1].text = col_owned;
            } else {
                const dup = itsAllocBytes(alloc, it.text.len) orelse continue;
                std.mem.copyForwards(u8, dup, it.text);
                merged.push(RenderedItem{ .kind: .Text, .text: dup, .preserve_ws: false, .count: 0 }) catch itsFreeBytes(alloc, dup);
            }
        } else if (it.kind == .Text) {
            const dup = itsAllocBytes(alloc, it.text.len) orelse continue;
            std.mem.copyForwards(u8, dup, it.text);
            merged.push(RenderedItem{ .kind: .Text, .text: dup, .preserve_ws: true, .count: 0 }) catch itsFreeBytes(alloc, dup);
        } else {
            * = merged.push(RenderedItem{ .kind: it.kind, .text: "", .preserve_ws: false, .count: it.count }) catch {};
        }
    }

    // 2. Trim collapsible spaces adjacent to line breaks, tabs, or boundaries
    let mi: usize = 0;
    while (mi < merged.items.len) : (mi += 1) {
        if (merged.items[mi].kind == .Text && !merged.items[mi].preserve_ws) {
            const prev_break = mi == 0 ||
                merged.items[mi - 1].kind == .Br ||
                merged.items[mi - 1].kind == .Rb ||
                merged.items[mi - 1].kind == .Tab ||
                merged.items[mi - 1].kind == .InlineAtomicStart;
            const next_break = mi + 1 >= merged.items.len ||
                merged.items[mi + 1].kind == .Br ||
                merged.items[mi + 1].kind == .Rb ||
                merged.items[mi + 1].kind == .Tab ||
                merged.items[mi + 1].kind == .InlineAtomicEnd;

            let s: []const u8 = merged.items[mi].text;
            if (prev_break) {
                while (s.len > 0 && s[0] == ' ') s = s[1..];
            }
            if (next_break) {
                while (s.len > 0 && s[s.len - 1] == ' ') s = s[0 .. s.len - 1];
            }
            if (s.len != merged.items[mi].text.len) {
                const trimmed = itsAllocBytes(alloc, s.len) orelse continue;
                std.mem.copyForwards(u8, trimmed, s);
                if (merged.items[mi].text.len > 0) itsFreeBytes(alloc, merged.items[mi].text);
                merged.items[mi].text = trimmed;
            }
        }
    }

    // 3. Remove empty text items and re-merge adjacent rb items
    let cleaned = ManagedVec<RenderedItem>.init(alloc);
    defer cleaned.deinit();

    for (it of merged.items) {
        if (it.kind == .Text && it.text.len == 0) continue;
        if (it.kind == .InlineAtomicStart || it.kind == .InlineAtomicEnd) continue;
        if (it.kind == .Rb) {
            if (cleaned.items.len > 0 && cleaned.items[cleaned.items.len - 1].kind == .Rb) {
                if (it.count > cleaned.items[cleaned.items.len - 1].count) {
                    cleaned.items[cleaned.items.len - 1].count = it.count;
                }
                continue;
            }
        }
        * = cleaned.push(it) catch {};
    }

    // 4. Drop leading and trailing required line breaks
    let start_idx: usize = 0;
    while (start_idx < cleaned.items.len && cleaned.items[start_idx].kind == .Rb) : (start_idx += 1) {}
    let end_idx: usize = cleaned.items.len;
    while (end_idx > start_idx && cleaned.items[end_idx - 1].kind == .Rb) : (end_idx -= 1) {}

    // 5. Serialize
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let ci = start_idx;
    while (ci < end_idx) : (ci += 1) {
        const it = cleaned.items[ci];
        if (it.kind == .Text) {
            * = out.appendSlice(it.text) catch {};
        } else if (it.kind == .Br) {
            * = out.appendByte('\n') catch {};
        } else if (it.kind == .Tab) {
            * = out.appendByte('\t') catch {};
        } else if (it.kind == .Rb) {
            let k: usize = 0;
            while (k < it.count) : (k += 1) {
                * = out.appendByte('\n') catch {};
            }
        }
    }

    if (out.items.len == 0) return jsNewString(ctx, "");
    return unsafe { JS_NewStringLen(ctx, out.items.ptr, out.items.len) };
}

@c fn qjs_its_collect_rendered_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    return itsCollectRenderedTextImpl(ctx, unsafe { argv[0] });
}

@c fn qjs_its_inner_text_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!itsRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let anc = itsGetParentElOrNode(ctx, this_val);
    while (itsGetNodeType(ctx, anc) == 1) {
        if (itsIsContentVisibilitySkipped(ctx, anc, jsNull())) {
            JS_FreeValue(ctx, anc);
            return jsNewString(ctx, "");
        }
        const next = itsGetParentElOrNode(ctx, anc);
        JS_FreeValue(ctx, anc);
        anc = next;
    }
    JS_FreeValue(ctx, anc);

    if (!itsIsElementBeingRendered(ctx, this_val)) {
        const tc = unsafe { JS_GetPropertyStr(ctx, this_val, "textContent") };
        if (jsIsNull(tc) || jsIsUndefined(tc)) {
            JS_FreeValue(ctx, tc);
            return jsNewString(ctx, "");
        }
        return tc;
    }
    return itsCollectRenderedTextImpl(ctx, this_val);
}

@c fn qjs_its_inner_text_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!itsRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const str_val = if (jsIsNull(v)) jsNewString(ctx, "") else JS_DupValue(ctx, v);
    defer JS_FreeValue(ctx, str_val);

    const owner_doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    defer JS_FreeValue(ctx, owner_doc);
    const frag = itsCreateRenderedTextFragmentImpl(ctx, str_val, owner_doc);
    defer JS_FreeValue(ctx, frag);
    if (jsIsException(frag)) return jsException();

    const existing = itsGetChildrenArray(ctx, this_val);
    defer JS_FreeValue(ctx, existing);
    const remove_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "removeChild") };
    defer JS_FreeValue(ctx, remove_fn);
    if (JS_IsFunction(ctx, remove_fn)) {
        const len = itsGetArrayLength(ctx, existing);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const ch = JS_GetPropertyUint32(ctx, existing, i);
            const rr = itsCall1(ctx, remove_fn, this_val, ch);
            if (jsIsException(rr)) itsClearException(ctx);
            JS_FreeValue(ctx, rr);
            JS_FreeValue(ctx, ch);
        }
    }

    const first = unsafe { JS_GetPropertyStr(ctx, frag, "firstChild") };
    defer JS_FreeValue(ctx, first);
    if (itsIsTruthy(ctx, first)) {
        const ar = itsCallMethod1(ctx, this_val, "appendChild", frag);
        if (jsIsException(ar)) return ar;
        JS_FreeValue(ctx, ar);
    }
    return jsUndefined();
}

fn itsRequireElementBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!itsIsObject(this_val)) return false;
    if (itsHasOwnPropStr(ctx, this_val, "constructor")) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        itsClearException(ctx);
        return false;
    }
    if (jsIsUndefined(nt_v) || jsIsNull(nt_v)) {
        JS_FreeValue(ctx, nt_v);
        return false;
    }
    let nt: i32 = 0;
    const rc = unsafe { JS_ToInt32(ctx, &nt, nt_v) };
    JS_FreeValue(ctx, nt_v);
    if (rc < 0) {
        itsClearException(ctx);
        return false;
    }
    return nt == 1;
}

@c fn qjs_its_draggable_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!itsRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const alloc = std.heap.c_allocator;
    const get_attr = unsafe { JS_GetPropertyStr(ctx, this_val, "getAttribute") };
    defer JS_FreeValue(ctx, get_attr);
    if (JS_IsFunction(ctx, get_attr)) {
        const k = jsNewString(ctx, "draggable");
        const attr = itsCall1(ctx, get_attr, this_val, k);
        JS_FreeValue(ctx, k);
        defer JS_FreeValue(ctx, attr);
        if (jsIsException(attr)) return jsException();
        if (attr.tag == JS_TAG_STRING) {
            if (s := itsToSliceAlloc(ctx, attr, alloc)) {
                defer itsFreeBytes(alloc, s);
                itsAsciiLowerInPlace(s);
                if (std.mem.eql(u8, s, "true")) return jsBool(true);
                if (std.mem.eql(u8, s, "false")) return jsBool(false);
            }
        }
    }
    if (tag := itsGetLowerTagAlloc(ctx, this_val, alloc)) {
        defer itsFreeBytes(alloc, tag);
        if (std.mem.eql(u8, tag, "img")) return jsBool(true);
        if (std.mem.eql(u8, tag, "a")) {
            const has_attr = unsafe { JS_GetPropertyStr(ctx, this_val, "hasAttribute") };
            defer JS_FreeValue(ctx, has_attr);
            if (JS_IsFunction(ctx, has_attr)) {
                const hk = jsNewString(ctx, "href");
                const hr = itsCall1(ctx, has_attr, this_val, hk);
                JS_FreeValue(ctx, hk);
                defer JS_FreeValue(ctx, hr);
                if (!jsIsException(hr)) return jsBool(itsIsTruthy(ctx, hr));
                itsClearException(ctx);
            } else if (JS_IsFunction(ctx, get_attr)) {
                const hk = jsNewString(ctx, "href");
                const hv = itsCall1(ctx, get_attr, this_val, hk);
                JS_FreeValue(ctx, hk);
                defer JS_FreeValue(ctx, hv);
                if (!jsIsException(hv)) return jsBool(!jsIsNull(hv));
                itsClearException(ctx);
            }
        }
    }
    return jsBool(false);
}

@c fn qjs_its_draggable_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!itsRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = if (itsIsTruthy(ctx, val)) jsNewString(ctx, "true") else jsNewString(ctx, "false");
    defer JS_FreeValue(ctx, s);
    const k = jsNewString(ctx, "draggable");
    defer JS_FreeValue(ctx, k);
    const sr = itsCallMethod2(ctx, this_val, "setAttribute", k, s);
    if (jsIsException(sr)) return sr;
    JS_FreeValue(ctx, sr);
    return jsUndefined();
}

@c fn qjs_its_outer_text_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!itsRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return unsafe { JS_GetPropertyStr(ctx, this_val, "innerText") };
}

fn itsMergeAdjacentTextNodes(ctx: *JSContext, parent: JSValue, a: JSValue, b: JSValue) {
    const alloc = std.heap.c_allocator;
    let buf = OwnedBytes.init(alloc);
    defer buf.deinit();

    const a_data = unsafe { JS_GetPropertyStr(ctx, a, "data") };
    if (!jsIsUndefined(a_data) && !jsIsException(a_data)) {
        if (s := itsToSliceAlloc(ctx, a_data, alloc)) {
            * = buf.appendSlice(s) catch {};
            itsFreeBytes(alloc, s);
        }
    } else {
        if (jsIsException(a_data)) itsClearException(ctx);
        const a_tc = unsafe { JS_GetPropertyStr(ctx, a, "textContent") };
        if (!jsIsUndefined(a_tc) && !jsIsNull(a_tc) && !jsIsException(a_tc)) {
            if (s := itsToSliceAlloc(ctx, a_tc, alloc)) {
                * = buf.appendSlice(s) catch {};
                itsFreeBytes(alloc, s);
            }
        } else if (jsIsException(a_tc)) itsClearException(ctx);
        JS_FreeValue(ctx, a_tc);
    }
    JS_FreeValue(ctx, a_data);

    const b_data = unsafe { JS_GetPropertyStr(ctx, b, "data") };
    if (!jsIsUndefined(b_data) && !jsIsException(b_data)) {
        if (s := itsToSliceAlloc(ctx, b_data, alloc)) {
            * = buf.appendSlice(s) catch {};
            itsFreeBytes(alloc, s);
        }
    } else {
        if (jsIsException(b_data)) itsClearException(ctx);
        const b_tc = unsafe { JS_GetPropertyStr(ctx, b, "textContent") };
        if (!jsIsUndefined(b_tc) && !jsIsNull(b_tc) && !jsIsException(b_tc)) {
            if (s := itsToSliceAlloc(ctx, b_tc, alloc)) {
                * = buf.appendSlice(s) catch {};
                itsFreeBytes(alloc, s);
            }
        } else if (jsIsException(b_tc)) itsClearException(ctx);
        JS_FreeValue(ctx, b_tc);
    }
    JS_FreeValue(ctx, b_data);

    const merged_js = unsafe { JS_NewStringLen(ctx, buf.items.ptr, buf.items.len) };
    unsafe { * = JS_SetPropertyStr(ctx, a, "data", merged_js); }
    const rr = itsCallMethod1(ctx, parent, "removeChild", b);
    if (jsIsException(rr)) itsClearException(ctx);
    JS_FreeValue(ctx, rr);
}

@c fn qjs_its_outer_text_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!itsRequireElementBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const parent = unsafe { JS_GetPropertyStr(ctx, this_val, "parentNode") };
    defer JS_FreeValue(ctx, parent);
    if (!itsIsTruthy(ctx, parent)) {
        return webidlThrowDOMException(ctx, "The node has no parent.", "NoModificationAllowedError");
    }

    const before_kids = itsGetChildrenArray(ctx, parent);
    defer JS_FreeValue(ctx, before_kids);
    const b_len = itsGetArrayLength(ctx, before_kids);
    const idx_v = itsCallMethod1(ctx, before_kids, "indexOf", this_val);
    defer JS_FreeValue(ctx, idx_v);
    let self_idx: i32 = -1;
    if (!jsIsException(idx_v)) {
        * = JS_ToInt32(ctx, &self_idx, idx_v);
    } else {
        itsClearException(ctx);
    }

    let prev = if (self_idx > 0)
        JS_GetPropertyUint32(ctx, before_kids, @as(u32, @intCast(self_idx - 1)))
    else
        unsafe { JS_GetPropertyStr(ctx, this_val, "previousSibling") };
    defer JS_FreeValue(ctx, prev);

    let next = if (self_idx >= 0 && @as(u32, @intCast(self_idx + 1)) < b_len)
        JS_GetPropertyUint32(ctx, before_kids, @as(u32, @intCast(self_idx + 1)))
    else
        unsafe { JS_GetPropertyStr(ctx, this_val, "nextSibling") };
    defer JS_FreeValue(ctx, next);

    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const str_val = if (jsIsNull(v)) jsNewString(ctx, "") else JS_DupValue(ctx, v);
    defer JS_FreeValue(ctx, str_val);

    const owner_doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    defer JS_FreeValue(ctx, owner_doc);
    const doc = itsGetDocumentObj(ctx, owner_doc);
    defer JS_FreeValue(ctx, doc);

    const frag = itsCreateRenderedTextFragmentImpl(ctx, str_val, doc);
    defer JS_FreeValue(ctx, frag);
    if (jsIsException(frag)) return jsException();

    let first = unsafe { JS_GetPropertyStr(ctx, frag, "firstChild") };
    if (!itsIsTruthy(ctx, first)) {
        JS_FreeValue(ctx, first);
        const empty_s = jsNewString(ctx, "");
        let empty_text = jsUndefined();
        const ct_fn = if (itsIsObject(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "createTextNode") } else jsUndefined();
        defer JS_FreeValue(ctx, ct_fn);
        if (JS_IsFunction(ctx, ct_fn)) {
            empty_text = itsCall1(ctx, ct_fn, doc, empty_s);
        } else {
            empty_text = itsNewGlobal1(ctx, "Text", empty_s);
        }
        JS_FreeValue(ctx, empty_s);
        const ar = itsCallMethod1(ctx, frag, "appendChild", empty_text);
        JS_FreeValue(ctx, ar);
        JS_FreeValue(ctx, empty_text);
        first = unsafe { JS_GetPropertyStr(ctx, frag, "firstChild") };
    }
    defer JS_FreeValue(ctx, first);

    const last = unsafe { JS_GetPropertyStr(ctx, frag, "lastChild") };
    defer JS_FreeValue(ctx, last);

    const prev_is_text = itsGetNodeType(ctx, prev) == 3;
    const next_is_text = itsGetNodeType(ctx, next) == 3;
    if (itsIsTruthy(ctx, first) && JS_IsSameValue(ctx, first, last) && itsGetNodeType(ctx, first) == 3 && (prev_is_text || next_is_text)) {
        const fdata = unsafe { JS_GetPropertyStr(ctx, first, "data") };
        defer JS_FreeValue(ctx, fdata);
        const alloc = std.heap.c_allocator;
        const txt_slice = if (!jsIsNull(fdata) && !jsIsUndefined(fdata))
            (itsToSliceAlloc(ctx, fdata, alloc) orelse (itsAllocBytes(alloc, 0) orelse return jsUndefined()))
        else
            (itsAllocBytes(alloc, 0) orelse return jsUndefined());
        defer itsFreeBytes(alloc, txt_slice);

        if (prev_is_text && next_is_text) {
            let merged = OwnedBytes.init(alloc);
            defer merged.deinit();
            const pd = unsafe { JS_GetPropertyStr(ctx, prev, "data") };
            if (!jsIsNull(pd) && !jsIsUndefined(pd)) {
                if (s := itsToSliceAlloc(ctx, pd, alloc)) {
                    * = merged.appendSlice(s) catch {};
                    itsFreeBytes(alloc, s);
                }
            }
            JS_FreeValue(ctx, pd);
            * = merged.appendSlice(txt_slice) catch {};
            const nd = unsafe { JS_GetPropertyStr(ctx, next, "data") };
            if (!jsIsNull(nd) && !jsIsUndefined(nd)) {
                if (s := itsToSliceAlloc(ctx, nd, alloc)) {
                    * = merged.appendSlice(s) catch {};
                    itsFreeBytes(alloc, s);
                }
            }
            JS_FreeValue(ctx, nd);
            unsafe { * = JS_SetPropertyStr(ctx, prev, "data", JS_NewStringLen(ctx, merged.items.ptr, merged.items.len)); }
            JS_FreeValue(ctx, itsCallMethod1(ctx, parent, "removeChild", this_val));
            JS_FreeValue(ctx, itsCallMethod1(ctx, parent, "removeChild", next));
            return jsUndefined();
        }
        if (prev_is_text) {
            let merged = OwnedBytes.init(alloc);
            defer merged.deinit();
            const pd = unsafe { JS_GetPropertyStr(ctx, prev, "data") };
            if (!jsIsNull(pd) && !jsIsUndefined(pd)) {
                if (s := itsToSliceAlloc(ctx, pd, alloc)) {
                    * = merged.appendSlice(s) catch {};
                    itsFreeBytes(alloc, s);
                }
            }
            JS_FreeValue(ctx, pd);
            * = merged.appendSlice(txt_slice) catch {};
            unsafe { * = JS_SetPropertyStr(ctx, prev, "data", JS_NewStringLen(ctx, merged.items.ptr, merged.items.len)); }
            JS_FreeValue(ctx, itsCallMethod1(ctx, parent, "removeChild", this_val));
            return jsUndefined();
        }
        if (next_is_text) {
            let merged = OwnedBytes.init(alloc);
            defer merged.deinit();
            * = merged.appendSlice(txt_slice) catch {};
            const nd = unsafe { JS_GetPropertyStr(ctx, next, "data") };
            if (!jsIsNull(nd) && !jsIsUndefined(nd)) {
                if (s := itsToSliceAlloc(ctx, nd, alloc)) {
                    * = merged.appendSlice(s) catch {};
                    itsFreeBytes(alloc, s);
                }
            }
            JS_FreeValue(ctx, nd);
            unsafe { * = JS_SetPropertyStr(ctx, next, "data", JS_NewStringLen(ctx, merged.items.ptr, merged.items.len)); }
            JS_FreeValue(ctx, itsCallMethod1(ctx, parent, "removeChild", this_val));
            return jsUndefined();
        }
    }

    const rcr = itsCallMethod2(ctx, parent, "replaceChild", frag, this_val);
    if (jsIsException(rcr)) return rcr;
    JS_FreeValue(ctx, rcr);

    if (next_is_text) {
        const after1 = itsGetChildrenArray(ctx, parent);
        defer JS_FreeValue(ctx, after1);
        const ni_v = itsCallMethod1(ctx, after1, "indexOf", next);
        defer JS_FreeValue(ctx, ni_v);
        let ni: i32 = -1;
        if (!jsIsException(ni_v)) * = JS_ToInt32(ctx, &ni, ni_v);
        if (ni > 0) {
            const before_next = JS_GetPropertyUint32(ctx, after1, @as(u32, @intCast(ni - 1)));
            defer JS_FreeValue(ctx, before_next);
            if (itsGetNodeType(ctx, before_next) == 3) {
                itsMergeAdjacentTextNodes(ctx, parent, before_next, next);
            }
        }
    }
    if (prev_is_text) {
        const after2 = itsGetChildrenArray(ctx, parent);
        defer JS_FreeValue(ctx, after2);
        const a2_len = itsGetArrayLength(ctx, after2);
        const pi_v = itsCallMethod1(ctx, after2, "indexOf", prev);
        defer JS_FreeValue(ctx, pi_v);
        let pi: i32 = -1;
        if (!jsIsException(pi_v)) * = JS_ToInt32(ctx, &pi, pi_v);
        if (pi >= 0 && @as(u32, @intCast(pi + 1)) < a2_len) {
            const after_prev = JS_GetPropertyUint32(ctx, after2, @as(u32, @intCast(pi + 1)));
            defer JS_FreeValue(ctx, after_prev);
            if (itsGetNodeType(ctx, after_prev) == 3) {
                itsMergeAdjacentTextNodes(ctx, parent, prev, after_prev);
            }
        }
    }

    return jsUndefined();
}

// ============================================================================
// 5. Shadow DOM Slot Helpers & assignedSlot
// ============================================================================

fn itsCollectSlotsWalk(ctx: *JSContext, node: JSValue, slots: JSValue, upgrade_fn: JSValue, has_upgrade: bool) {
    if (!itsIsObject(node)) return;
    const kids = itsGetChildrenArray(ctx, node);
    defer JS_FreeValue(ctx, kids);
    const len = itsGetArrayLength(ctx, kids);
    const alloc = std.heap.c_allocator;
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, kids, i);
        defer JS_FreeValue(ctx, c);
        if (!itsIsObject(c)) continue;
        if (itsGetNodeType(ctx, c) == 1) {
            if (tag := itsGetLowerTagAlloc(ctx, c, alloc)) {
                const is_slot = std.mem.eql(u8, tag, "slot");
                itsFreeBytes(alloc, tag);
                if (is_slot) {
                    if (has_upgrade) {
                        const up = itsCall1(ctx, upgrade_fn, jsUndefined(), c);
                        if (!jsIsException(up)) {
                            JS_FreeValue(ctx, itsCallMethod1(ctx, slots, "push", up));
                        } else {
                            itsClearException(ctx);
                            JS_FreeValue(ctx, itsCallMethod1(ctx, slots, "push", c));
                        }
                        JS_FreeValue(ctx, up);
                    } else {
                        JS_FreeValue(ctx, itsCallMethod1(ctx, slots, "push", c));
                    }
                }
            }
            itsCollectSlotsWalk(ctx, c, slots, upgrade_fn, has_upgrade);
        }
    }
}

fn itsCollectSlotsInShadowRootImpl(ctx: *JSContext, root: JSValue): JSValue {
    const slots = JS_NewArray(ctx);
    if (!itsIsTruthy(ctx, root)) return slots;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const upgrade_fn = unsafe { JS_GetPropertyStr(ctx, g, "upgradeElement") };
    defer JS_FreeValue(ctx, upgrade_fn);
    itsCollectSlotsWalk(ctx, root, slots, upgrade_fn, JS_IsFunction(ctx, upgrade_fn));
    return slots;
}

@c fn qjs_its_collect_slots_in_shadow_root(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const root = if (argc >= 1) unsafe { argv[0] } else jsNull();
    return itsCollectSlotsInShadowRootImpl(ctx, root);
}

fn itsGetAttrOrEmptyAlloc(ctx: *JSContext, el: JSValue, attr_name: [*:0]const u8, alloc: std.mem.Allocator): []u8 {
    const get_attr = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, get_attr);
    if (JS_IsFunction(ctx, get_attr)) {
        const k = unsafe { JS_NewStringLen(ctx, attr_name, std.mem.len(attr_name)) };
        const v = itsCall1(ctx, get_attr, el, k);
        JS_FreeValue(ctx, k);
        defer JS_FreeValue(ctx, v);
        if (!jsIsException(v) && !jsIsNull(v) && !jsIsUndefined(v)) {
            if (s := itsToSliceAlloc(ctx, v, alloc)) return s;
        } else if (jsIsException(v)) {
            itsClearException(ctx);
        }
    }
    return itsAllocBytes(alloc, 0) orelse return @as([]u8, unsafe { @constCast("") });
}

fn itsFindAssignedSlotForNodeImpl(ctx: *JSContext, node: JSValue, include_closed: bool): JSValue {
    const nt = itsGetNodeType(ctx, node);
    if (nt != 1 && nt != 3) return jsNull();
    const parent = unsafe { JS_GetPropertyStr(ctx, node, "parentNode") };
    defer JS_FreeValue(ctx, parent);
    if (!itsIsObject(parent)) return jsNull();

    const root = unsafe { JS_GetPropertyStr(ctx, parent, "_shadowRoot") };
    defer JS_FreeValue(ctx, root);
    if (!itsIsObject(root)) return jsNull();

    const alloc = std.heap.c_allocator;
    if (!include_closed) {
        const mode = itsGetPropStrAlloc(ctx, root, "mode", alloc);
        defer if (m := mode) itsFreeBytes(alloc, m);
        if (mode == null || !std.mem.eql(u8, mode.?, "open")) return jsNull();
    }

    if (sa := itsGetPropStrAlloc(ctx, root, "slotAssignment", alloc)) {
        const is_manual = std.mem.eql(u8, sa, "manual");
        itsFreeBytes(alloc, sa);
        if (is_manual) {
            const ms = unsafe { JS_GetPropertyStr(ctx, node, "_manualSlot") };
            if (itsIsObject(ms)) {
                const gr = itsCallMethod0(ctx, ms, "getRootNode");
                defer JS_FreeValue(ctx, gr);
                if (!jsIsException(gr) && JS_IsSameValue(ctx, gr, root)) return ms;
                if (jsIsException(gr)) itsClearException(ctx);
            }
            JS_FreeValue(ctx, ms);
            return jsNull();
        }
    }

    const target_name = if (nt == 1) itsGetAttrOrEmptyAlloc(ctx, node, "slot", alloc) else (itsAllocBytes(alloc, 0) orelse "");
    defer if (target_name.len > 0) itsFreeBytes(alloc, unsafe { @constCast(target_name) });

    const slots = itsCollectSlotsInShadowRootImpl(ctx, root);
    defer JS_FreeValue(ctx, slots);
    const len = itsGetArrayLength(ctx, slots);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const s = JS_GetPropertyUint32(ctx, slots, i);
        const sname = itsGetAttrOrEmptyAlloc(ctx, s, "name", alloc);
        const eq = std.mem.eql(u8, sname, target_name);
        if (sname.len > 0) itsFreeBytes(alloc, sname);
        if (eq) return s;
        JS_FreeValue(ctx, s);
    }
    return jsNull();
}

@c fn qjs_its_find_assigned_slot_for_node(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const inc = if (argc >= 2) itsIsTruthy(ctx, unsafe { argv[1] }) else false;
    return itsFindAssignedSlotForNodeImpl(ctx, unsafe { argv[0] }, inc);
}

fn itsIsValidSlotableReceiver(ctx: *JSContext, obj: JSValue): bool {
    if (!itsIsNonFuncObject(ctx, obj)) return false;
    if (itsHasOwnPropStr(ctx, obj, "constructor")) {
        const ctor = unsafe { JS_GetPropertyStr(ctx, obj, "constructor") };
        defer JS_FreeValue(ctx, ctor);
        if (itsIsTruthy(ctx, ctor)) {
            const cproto = unsafe { JS_GetPropertyStr(ctx, ctor, "prototype") };
            defer JS_FreeValue(ctx, cproto);
            if (JS_IsSameValue(ctx, cproto, obj)) return false;
        }
    }
    if (itsHasOwnSymbolToStringTag(ctx, obj)) return false;
    const nt = itsGetNodeType(ctx, obj);
    return nt == 1 || nt == 3;
}

@c fn qjs_its_assigned_slot_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!itsIsValidSlotableReceiver(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    return itsFindAssignedSlotForNodeImpl(ctx, this_val, false);
}

fn itsComputeAssignedNodesForSlotImpl(ctx: *JSContext, slot: JSValue): JSValue {
    if (!itsIsObject(slot)) return JS_NewArray(ctx);
    const gr_fn = unsafe { JS_GetPropertyStr(ctx, slot, "getRootNode") };
    defer JS_FreeValue(ctx, gr_fn);
    if (!JS_IsFunction(ctx, gr_fn)) return JS_NewArray(ctx);

    const root = itsCall0(ctx, gr_fn, slot);
    defer JS_FreeValue(ctx, root);
    if (jsIsException(root)) {
        itsClearException(ctx);
        return JS_NewArray(ctx);
    }
    if (!itsIsObject(root)) return JS_NewArray(ctx);

    const host = unsafe { JS_GetPropertyStr(ctx, root, "host") };
    defer JS_FreeValue(ctx, host);
    if (!itsIsObject(host)) return JS_NewArray(ctx);

    const alloc = std.heap.c_allocator;
    if (sa := itsGetPropStrAlloc(ctx, root, "slotAssignment", alloc)) {
        const is_manual = std.mem.eql(u8, sa, "manual");
        itsFreeBytes(alloc, sa);
        if (is_manual) {
            const out = JS_NewArray(ctx);
            const manual = unsafe { JS_GetPropertyStr(ctx, slot, "_manualAssignedNodes") };
            defer JS_FreeValue(ctx, manual);
            if (itsIsObject(manual)) {
                const mlen = itsGetArrayLength(ctx, manual);
                let i: u32 = 0;
                while (i < mlen) : (i += 1) {
                    const n = JS_GetPropertyUint32(ctx, manual, i);
                    defer JS_FreeValue(ctx, n);
                    if (!itsIsObject(n)) continue;
                    const np = unsafe { JS_GetPropertyStr(ctx, n, "parentNode") };
                    const nms = unsafe { JS_GetPropertyStr(ctx, n, "_manualSlot") };
                    const is_match = JS_IsSameValue(ctx, np, host) && JS_IsSameValue(ctx, nms, slot);
                    JS_FreeValue(ctx, np);
                    JS_FreeValue(ctx, nms);
                    if (is_match) JS_FreeValue(ctx, itsCallMethod1(ctx, out, "push", n));
                }
            }
            return out;
        }
    }

    const slot_name = itsGetAttrOrEmptyAlloc(ctx, slot, "name", alloc);
    defer if (slot_name.len > 0) itsFreeBytes(alloc, slot_name);

    const slots = itsCollectSlotsInShadowRootImpl(ctx, root);
    defer JS_FreeValue(ctx, slots);
    const slen = itsGetArrayLength(ctx, slots);
    let first_match = jsNull();
    let si: u32 = 0;
    while (si < slen) : (si += 1) {
        const s = JS_GetPropertyUint32(ctx, slots, si);
        const sn = itsGetAttrOrEmptyAlloc(ctx, s, "name", alloc);
        const eq = std.mem.eql(u8, sn, slot_name);
        if (sn.len > 0) itsFreeBytes(alloc, sn);
        if (eq) {
            first_match = s;
            break;
        }
        JS_FreeValue(ctx, s);
    }
    defer JS_FreeValue(ctx, first_match);

    if (!JS_IsSameValue(ctx, first_match, slot)) return JS_NewArray(ctx);

    const host_kids = itsGetChildrenArray(ctx, host);
    defer JS_FreeValue(ctx, host_kids);
    const hlen = itsGetArrayLength(ctx, host_kids);
    const assigned = JS_NewArray(ctx);
    let hi: u32 = 0;
    while (hi < hlen) : (hi += 1) {
        const child = JS_GetPropertyUint32(ctx, host_kids, hi);
        defer JS_FreeValue(ctx, child);
        if (!itsIsObject(child)) continue;
        const cnt = itsGetNodeType(ctx, child);
        if (cnt == 1) {
            const cs = itsGetAttrOrEmptyAlloc(ctx, child, "slot", alloc);
            const eq = std.mem.eql(u8, cs, slot_name);
            if (cs.len > 0) itsFreeBytes(alloc, cs);
            if (eq) JS_FreeValue(ctx, itsCallMethod1(ctx, assigned, "push", child));
        } else if (cnt == 3) {
            if (slot_name.len == 0) JS_FreeValue(ctx, itsCallMethod1(ctx, assigned, "push", child));
        }
    }
    return assigned;
}

@c fn qjs_its_compute_assigned_nodes_for_slot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return JS_NewArray(ctx);
    return itsComputeAssignedNodesForSlotImpl(ctx, unsafe { argv[0] });
}

fn itsArraysDiffer(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    const la = itsGetArrayLength(ctx, a);
    const lb = itsGetArrayLength(ctx, b);
    if (la != lb) return true;
    let i: u32 = 0;
    while (i < lb) : (i += 1) {
        const va = JS_GetPropertyUint32(ctx, a, i);
        const vb = JS_GetPropertyUint32(ctx, b, i);
        const same = JS_IsSameValue(ctx, va, vb);
        JS_FreeValue(ctx, va);
        JS_FreeValue(ctx, vb);
        if (!same) return true;
    }
    return false;
}

@c fn qjs_its_slot_set_foreach(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsUndefined();
    const s = unsafe { argv[0] };
    const seen = unsafe { func_data[0] };
    const all = unsafe { func_data[1] };
    const has = itsCallMethod1(ctx, seen, "has", s);
    const is_has = !jsIsException(has) && itsIsTruthy(ctx, has);
    if (jsIsException(has)) itsClearException(ctx);
    JS_FreeValue(ctx, has);
    if (!is_has) {
        JS_FreeValue(ctx, itsCallMethod1(ctx, seen, "add", s));
        JS_FreeValue(ctx, itsCallMethod1(ctx, all, "push", s));
    }
    return jsUndefined();
}

@c fn qjs_its_collect_set_foreach(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsUndefined();
    const out = unsafe { func_data[0] };
    JS_FreeValue(ctx, itsCallMethod1(ctx, out, "push", unsafe { argv[0] }));
    return jsUndefined();
}

fn itsTakeSignalSlotsImpl(ctx: *JSContext): JSValue {
    const out = JS_NewArray(ctx);
    const state = itsGetRealmState(ctx) orelse return out;
    let fdata: [1]JSValue = [out];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_its_collect_set_foreach, "", 1, 0, 1, @ptrCast(&fdata[0])) };
    defer JS_FreeValue(ctx, cb);
    JS_FreeValue(ctx, itsCallMethod1(ctx, state.signal_slots, "forEach", cb));
    const slen = itsGetArrayLength(ctx, out);
    if (slen > 0) {
        JS_FreeValue(ctx, itsCallMethod0(ctx, state.signal_slots, "clear"));
    }
    return out;
}

fn itsDispatchSignalSlotsImpl(ctx: *JSContext, slots_arr: JSValue) {
    if (!itsIsObject(slots_arr)) return;
    const alen = itsGetArrayLength(ctx, slots_arr);
    let ai: u32 = 0;
    while (ai < alen) : (ai += 1) {
        const s = JS_GetPropertyUint32(ctx, slots_arr, ai);
        defer JS_FreeValue(ctx, s);
        if (!itsIsObject(s)) continue;
        const disp_fn = unsafe { JS_GetPropertyStr(ctx, s, "dispatchEvent") };
        defer JS_FreeValue(ctx, disp_fn);
        if (JS_IsFunction(ctx, disp_fn)) {
            const ev_name = jsNewString(ctx, "slotchange");
            const opts = JS_NewObject(ctx);
            unsafe {
                * = JS_SetPropertyStr(ctx, opts, "bubbles", jsBool(true));
                * = JS_SetPropertyStr(ctx, opts, "cancelable", jsBool(false));
                * = JS_SetPropertyStr(ctx, opts, "composed", jsBool(false));
            }
            const ev = itsNewGlobal2(ctx, "Event", ev_name, opts);
            JS_FreeValue(ctx, ev_name);
            JS_FreeValue(ctx, opts);
            if (!jsIsException(ev)) {
                const dr = itsCall1(ctx, disp_fn, s, ev);
                if (jsIsException(dr)) itsClearException(ctx);
                JS_FreeValue(ctx, dr);
            } else {
                itsClearException(ctx);
            }
            JS_FreeValue(ctx, ev);
        }
    }
}

@c fn qjs_its_take_signal_slots(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    return itsTakeSignalSlotsImpl(ctx);
}

@c fn qjs_its_dispatch_signal_slots(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1) {
        itsDispatchSignalSlotsImpl(ctx, unsafe { argv[0] });
    }
    return jsUndefined();
}

@c fn qjs_its_flush_slot_changes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const snap = itsTakeSignalSlotsImpl(ctx);
    defer JS_FreeValue(ctx, snap);
    itsDispatchSignalSlotsImpl(ctx, snap);
    return jsUndefined();
}

@c fn qjs_its_slotchange_job(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const snap = itsTakeSignalSlotsImpl(ctx);
    defer JS_FreeValue(ctx, snap);
    itsDispatchSignalSlotsImpl(ctx, snap);
    return jsUndefined();
}

@c fn qjs_its_schedule_slot_change(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const host = unsafe { argv[0] };
    if (!itsIsObject(host)) return jsUndefined();
    const root = unsafe { JS_GetPropertyStr(ctx, host, "_shadowRoot") };
    defer JS_FreeValue(ctx, root);
    if (!itsIsTruthy(ctx, root)) return jsUndefined();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const epoch_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_domMutationEpoch") };
    let epoch: i32 = 0;
    if (!jsIsException(epoch_v) && !jsIsUndefined(epoch_v) && !jsIsNull(epoch_v)) {
        * = JS_ToInt32(ctx, &epoch, epoch_v);
    }
    JS_FreeValue(ctx, epoch_v);
    unsafe { * = JS_SetPropertyStr(ctx, g, "__capsurf_domMutationEpoch", jsInt(epoch + 1)); }

    const seen = itsNewGlobal0(ctx, "Set");
    defer JS_FreeValue(ctx, seen);
    const all_slots = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, all_slots);

    const slots = itsCollectSlotsInShadowRootImpl(ctx, root);
    defer JS_FreeValue(ctx, slots);
    const slen = itsGetArrayLength(ctx, slots);
    let si: u32 = 0;
    while (si < slen) : (si += 1) {
        const s = JS_GetPropertyUint32(ctx, slots, si);
        const has = itsCallMethod1(ctx, seen, "has", s);
        const is_has = !jsIsException(has) && itsIsTruthy(ctx, has);
        if (jsIsException(has)) itsClearException(ctx);
        JS_FreeValue(ctx, has);
        if (!is_has) {
            JS_FreeValue(ctx, itsCallMethod1(ctx, seen, "add", s));
            JS_FreeValue(ctx, itsCallMethod1(ctx, all_slots, "push", s));
        }
        JS_FreeValue(ctx, s);
    }

    const pset = unsafe { JS_GetPropertyStr(ctx, host, "_pendingSlotSet") };
    defer JS_FreeValue(ctx, pset);
    if (itsIsObject(pset)) {
        let fdata: [2]JSValue = [seen, all_slots];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_its_slot_set_foreach, "", 1, 0, 2, @ptrCast(&fdata[0])) };
        defer JS_FreeValue(ctx, cb);
        JS_FreeValue(ctx, itsCallMethod1(ctx, pset, "forEach", cb));
        JS_FreeValue(ctx, itsCallMethod0(ctx, pset, "clear"));
    }

    const state = itsGetRealmState(ctx) orelse return jsUndefined();
    let any_signaled = false;
    const alen = itsGetArrayLength(ctx, all_slots);
    let i: u32 = 0;
    while (i < alen) : (i += 1) {
        const s = JS_GetPropertyUint32(ctx, all_slots, i);
        defer JS_FreeValue(ctx, s);

        let prev = unsafe { JS_GetPropertyStr(ctx, s, "_lastAssignedNodes") };
        if (!itsIsObject(prev)) {
            JS_FreeValue(ctx, prev);
            prev = JS_NewArray(ctx);
        }
        defer JS_FreeValue(ctx, prev);

        const cur = itsComputeAssignedNodesForSlotImpl(ctx, s);
        const dirty_v = unsafe { JS_GetPropertyStr(ctx, s, "_slotchangeDirty") };
        const is_dirty = itsIsTruthy(ctx, dirty_v);
        JS_FreeValue(ctx, dirty_v);

        const changed = is_dirty || itsArraysDiffer(ctx, prev, cur);
        unsafe { * = JS_SetPropertyStr(ctx, s, "_slotchangeDirty", jsBool(false)); }
        unsafe { * = JS_SetPropertyStr(ctx, s, "_lastAssignedNodes", cur); }

        if (changed) {
            JS_FreeValue(ctx, itsCallMethod1(ctx, state.signal_slots, "add", s));
            any_signaled = true;
        }
    }

    if (!any_signaled) return jsUndefined();

    // Per WHATWG DOM spec, signaling a slot change queues the shared mutation observer compound microtask.
    const sched_mo = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_scheduleMutationDelivery") };
    defer JS_FreeValue(ctx, sched_mo);
    if (JS_IsFunction(ctx, sched_mo)) {
        JS_FreeValue(ctx, itsCall0(ctx, sched_mo, g));
    } else {
        let job_args: [1]JSValue = [host];
        * = unsafe { JS_EnqueueJob(ctx, qjs_its_slotchange_job, 1, @ptrCast(&job_args[0])) };
    }
    return jsUndefined();
}

// ============================================================================
// 6. Hyperlink Decomposition & defineAttrTokenList
// ============================================================================

fn itsHasCesu8Surrogate(s: []const u8): bool {
    let i: usize = 0;
    while (i + 2 < s.len) : (i += 1) {
        if (s[i] == 0xED && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            return true;
        }
    }
    return false;
}

fn itsSanitizeUSVAlloc(s: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == 0xED && i + 2 < s.len && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            if (s[i + 1] <= 0xAF && i + 5 < s.len && s[i + 3] == 0xED && s[i + 4] >= 0xB0 && s[i + 4] <= 0xBF && s[i + 5] >= 0x80 && s[i + 5] <= 0xBF) {
                out.appendSlice(s[i .. i + 6]) catch {
                    out.deinit();
                    return null;
                };
                i += 6;
                continue;
            }
            out.appendSlice("\xEF\xBF\xBD") catch {
                out.deinit();
                return null;
            };
            i += 3;
            continue;
        }
        out.appendByte(s[i]) catch {
            out.deinit();
            return null;
        };
        i += 1;
    }
    return out.toOwnedSlice() catch {
        out.deinit();
        return null;
    };
}

fn itsToUSVJsValue(ctx: *JSContext, val: JSValue): JSValue {
    const alloc = std.heap.c_allocator;
    const raw_s = itsToSliceAlloc(ctx, val, alloc) orelse return JS_DupValue(ctx, val);
    defer itsFreeBytes(alloc, raw_s);
    if (!itsHasCesu8Surrogate(raw_s)) return JS_DupValue(ctx, val);
    const san = itsSanitizeUSVAlloc(raw_s, alloc) orelse return JS_DupValue(ctx, val);
    defer itsFreeBytes(alloc, san);
    return unsafe { JS_NewStringLen(ctx, san.ptr, san.len) };
}

fn itsResolveHyperlinkHrefWithCharsetImpl(ctx: *JSContext, el: JSValue, raw_val: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const owner_doc = if (itsIsObject(el)) unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") } else jsNull();
    const doc = itsGetDocumentObj(ctx, owner_doc);
    JS_FreeValue(ctx, owner_doc);
    defer JS_FreeValue(ctx, doc);

    let base = jsUndefined();
    if (itsIsObject(doc)) {
        const b = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
        if (itsIsTruthy(ctx, b) && !jsIsException(b)) {
            base = b;
        } else {
            if (jsIsException(b)) itsClearException(ctx);
            JS_FreeValue(ctx, b);
        }
    }
    if (jsIsUndefined(base)) {
        const loc = unsafe { JS_GetPropertyStr(ctx, g, "location") };
        defer JS_FreeValue(ctx, loc);
        if (itsIsObject(loc)) {
            base = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
        } else {
            base = jsNewString(ctx, "http://localhost/");
        }
    }
    defer JS_FreeValue(ctx, base);

    const parsed = itsNewGlobal2(ctx, "URL", raw_val, base);
    if (jsIsException(parsed)) {
        itsClearException(ctx);
        return itsToUSVJsValue(ctx, raw_val);
    }
    defer JS_FreeValue(ctx, parsed);

    const alloc = std.heap.c_allocator;
    const proto_s = itsGetPropStrAlloc(ctx, parsed, "protocol", alloc) orelse (itsAllocBytes(alloc, 0) orelse return JS_DupValue(ctx, raw_val));
    defer itsFreeBytes(alloc, proto_s);
    itsAsciiLowerInPlace(proto_s);

    const is_ws = std.mem.eql(u8, proto_s, "ws:") || std.mem.eql(u8, proto_s, "wss:");
    const is_special = std.mem.eql(u8, proto_s, "http:") ||
        std.mem.eql(u8, proto_s, "https:") ||
        std.mem.eql(u8, proto_s, "ftp:") ||
        std.mem.eql(u8, proto_s, "file:") ||
        is_ws;

    let doc_charset = if (itsIsObject(doc)) unsafe { JS_GetPropertyStr(ctx, doc, "characterSet") } else jsUndefined();
    if (!itsIsTruthy(ctx, doc_charset) || jsIsException(doc_charset)) {
        if (jsIsException(doc_charset)) itsClearException(ctx);
        JS_FreeValue(ctx, doc_charset);
        doc_charset = jsNewString(ctx, "UTF-8");
    }
    defer JS_FreeValue(ctx, doc_charset);

    const utf8_js = jsNewString(ctx, "UTF-8");
    defer JS_FreeValue(ctx, utf8_js);
    const query_charset = if (is_special && !is_ws) doc_charset else utf8_js;

    const enc_non_ascii = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_encodeUtf8ComponentNonAscii") };
    defer JS_FreeValue(ctx, enc_non_ascii);
    const enc_query = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_encodeQueryInCharset") };
    defer JS_FreeValue(ctx, enc_query);

    const parsed_href = unsafe { JS_GetPropertyStr(ctx, parsed, "href") };
    if (!JS_IsFunction(ctx, enc_non_ascii) || !JS_IsFunction(ctx, enc_query)) {
        return parsed_href;
    }
    defer JS_FreeValue(ctx, parsed_href);

    const raw_s = itsToSliceAlloc(ctx, raw_val, alloc) orelse return JS_DupValue(ctx, parsed_href);
    defer itsFreeBytes(alloc, raw_s);
    const href_s = itsToSliceAlloc(ctx, parsed_href, alloc) orelse return JS_DupValue(ctx, parsed_href);
    defer itsFreeBytes(alloc, href_s);

    let raw_no_hash: []const u8 = raw_s;
    let raw_hash: []const u8 = "";
    if (hi := std.mem.indexOfScalar(u8, raw_s, '#')) {
        raw_hash = raw_s[hi..];
        raw_no_hash = raw_s[0..hi];
    }
    let has_raw_query = false;
    let raw_query: []const u8 = "";
    if (qi := std.mem.indexOfScalar(u8, raw_no_hash, '?')) {
        has_raw_query = true;
        raw_query = raw_no_hash[qi + 1 ..];
    }

    let href_no_hash: []const u8 = href_s;
    let href_hash: []const u8 = "";
    if (hpos := std.mem.indexOfScalar(u8, href_s, '#')) {
        href_hash = href_s[hpos..];
        href_no_hash = href_s[0..hpos];
    }
    let qpos_opt: usize? = std.mem.indexOfScalar(u8, href_no_hash, '?');
    const base_part: []const u8 = if (qp := qpos_opt) href_no_hash[0..qp] else href_no_hash;

    const base_js = unsafe { JS_NewStringLen(ctx, base_part.ptr, base_part.len) };
    const enc_base = itsCall1(ctx, enc_non_ascii, g, base_js);
    JS_FreeValue(ctx, base_js);
    defer JS_FreeValue(ctx, enc_base);
    if (jsIsException(enc_base)) return jsException();

    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    if (bs := itsToSliceAlloc(ctx, enc_base, alloc)) {
        * = out.appendSlice(bs) catch {};
        itsFreeBytes(alloc, bs);
    }

    if (has_raw_query) {
        const rq_js = unsafe { JS_NewStringLen(ctx, raw_query.ptr, raw_query.len) };
        const eq_res = itsCall3(ctx, enc_query, g, rq_js, query_charset, jsBool(false));
        JS_FreeValue(ctx, rq_js);
        defer JS_FreeValue(ctx, eq_res);
        if (jsIsException(eq_res)) return jsException();
        * = out.appendByte('?') catch {};
        if (qs := itsToSliceAlloc(ctx, eq_res, alloc)) {
            * = out.appendSlice(qs) catch {};
            itsFreeBytes(alloc, qs);
        }
    } else if (qp := qpos_opt) {
        const hq = href_no_hash[qp + 1 ..];
        const hq_js = unsafe { JS_NewStringLen(ctx, hq.ptr, hq.len) };
        const eq_res = itsCall3(ctx, enc_query, g, hq_js, query_charset, jsBool(false));
        JS_FreeValue(ctx, hq_js);
        defer JS_FreeValue(ctx, eq_res);
        if (jsIsException(eq_res)) return jsException();
        * = out.appendByte('?') catch {};
        if (qs := itsToSliceAlloc(ctx, eq_res, alloc)) {
            * = out.appendSlice(qs) catch {};
            itsFreeBytes(alloc, qs);
        }
    }

    const hash_src: []const u8 = if (raw_hash.len > 0) raw_hash else href_hash;
    if (hash_src.len > 0) {
        const hs_js = unsafe { JS_NewStringLen(ctx, hash_src.ptr, hash_src.len) };
        const eh_res = itsCall1(ctx, enc_non_ascii, g, hs_js);
        JS_FreeValue(ctx, hs_js);
        defer JS_FreeValue(ctx, eh_res);
        if (jsIsException(eh_res)) return jsException();
        if (hs := itsToSliceAlloc(ctx, eh_res, alloc)) {
            * = out.appendSlice(hs) catch {};
            itsFreeBytes(alloc, hs);
        }
    }

    return unsafe { JS_NewStringLen(ctx, out.items.ptr, out.items.len) };
}

@c fn qjs_its_resolve_hyperlink_href(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    return itsResolveHyperlinkHrefWithCharsetImpl(ctx, unsafe { argv[0] }, unsafe { argv[1] });
}

const URL_PROP_NAMES: [8]cstring = [
    "origin", "protocol", "host", "hostname", "port", "pathname", "search", "hash",
];

@c fn qjs_its_link_href_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const k = jsNewString(ctx, "href");
    defer JS_FreeValue(ctx, k);
    const raw = itsCallMethod1(ctx, this_val, "getAttribute", k);
    defer JS_FreeValue(ctx, raw);
    if (jsIsException(raw)) return jsException();
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsNewString(ctx, "");
    return itsResolveHyperlinkHrefWithCharsetImpl(ctx, this_val, raw);
}

@c fn qjs_its_link_href_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const alloc = std.heap.c_allocator;
    const s = itsToSliceAlloc(ctx, v, alloc) orelse return jsException();
    defer itsFreeBytes(alloc, s);
    const k = jsNewString(ctx, "href");
    defer JS_FreeValue(ctx, k);
    let sv = unsafe { JS_NewStringLen(ctx, s.ptr, s.len) };
    if (itsHasCesu8Surrogate(s)) {
        if (san := itsSanitizeUSVAlloc(s, alloc)) {
            defer itsFreeBytes(alloc, san);
            JS_FreeValue(ctx, sv);
            sv = unsafe { JS_NewStringLen(ctx, san.ptr, san.len) };
        }
    }
    defer JS_FreeValue(ctx, sv);
    const res = itsCallMethod2(ctx, this_val, "setAttribute", k, sv);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_its_link_url_prop_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = func_data;
    const prop: [*:0]const u8 = unsafe { @ptrCast(URL_PROP_NAMES[@as(usize, @intCast(magic))].ptr) };
    const prop_s = std.mem.span(prop);

    const k = jsNewString(ctx, "href");
    defer JS_FreeValue(ctx, k);
    const raw = itsCallMethod1(ctx, this_val, "getAttribute", k);
    defer JS_FreeValue(ctx, raw);
    if (jsIsException(raw)) return jsException();
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        if (std.mem.eql(u8, prop_s, "protocol")) return jsNewString(ctx, ":");
        return jsNewString(ctx, "");
    }

    const resolved = unsafe { JS_GetPropertyStr(ctx, this_val, "href") };
    if (jsIsException(resolved)) {
        itsClearException(ctx);
        if (std.mem.eql(u8, prop_s, "protocol")) return jsNewString(ctx, ":");
        if (std.mem.eql(u8, prop_s, "origin")) return jsNewString(ctx, "null");
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, resolved);

    const alloc = std.heap.c_allocator;
    if (std.mem.eql(u8, prop_s, "search")) {
        const rs = itsToSliceAlloc(ctx, resolved, alloc) orelse return jsNewString(ctx, "");
        defer itsFreeBytes(alloc, rs);
        const no_hash: []const u8 = if (hi := std.mem.indexOfScalar(u8, rs, '#')) rs[0..hi] else rs;
        if (qi := std.mem.indexOfScalar(u8, no_hash, '?')) {
            if (qi + 1 < no_hash.len) {
                return unsafe { JS_NewStringLen(ctx, no_hash[qi..].ptr, no_hash.len - qi) };
            }
        }
        return jsNewString(ctx, "");
    }
    if (std.mem.eql(u8, prop_s, "hash")) {
        const rs = itsToSliceAlloc(ctx, resolved, alloc) orelse return jsNewString(ctx, "");
        defer itsFreeBytes(alloc, rs);
        if (hi := std.mem.indexOfScalar(u8, rs, '#')) {
            if (hi + 1 < rs.len) {
                return unsafe { JS_NewStringLen(ctx, rs[hi..].ptr, rs.len - hi) };
            }
        }
        return jsNewString(ctx, "");
    }

    const u = itsNewGlobal1(ctx, "URL", resolved);
    if (jsIsException(u)) {
        itsClearException(ctx);
        if (std.mem.eql(u8, prop_s, "protocol")) return jsNewString(ctx, ":");
        if (std.mem.eql(u8, prop_s, "origin")) return jsNewString(ctx, "null");
        return jsNewString(ctx, "");
    }
    defer JS_FreeValue(ctx, u);
    return unsafe { JS_GetPropertyStr(ctx, u, prop) };
}

@c fn qjs_its_link_url_prop_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = func_data;
    const prop: [*:0]const u8 = unsafe { @ptrCast(URL_PROP_NAMES[@as(usize, @intCast(magic))].ptr) };
    const k = jsNewString(ctx, "href");
    defer JS_FreeValue(ctx, k);
    const raw = itsCallMethod1(ctx, this_val, "getAttribute", k);
    defer JS_FreeValue(ctx, raw);
    if (jsIsException(raw)) {
        itsClearException(ctx);
        return jsUndefined();
    }
    if (jsIsNull(raw) || jsIsUndefined(raw)) return jsUndefined();

    const resolved = unsafe { JS_GetPropertyStr(ctx, this_val, "href") };
    if (jsIsException(resolved)) {
        itsClearException(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, resolved);

    const u = itsNewGlobal1(ctx, "URL", resolved);
    if (jsIsException(u)) {
        itsClearException(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, u);

    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, u, prop, JS_DupValue(ctx, v)); }
    const new_href = unsafe { JS_GetPropertyStr(ctx, u, "href") };
    if (!jsIsException(new_href)) {
        unsafe { * = JS_SetPropertyStr(ctx, this_val, "href", new_href); }
    } else {
        itsClearException(ctx);
    }
    return jsUndefined();
}

@c fn qjs_its_link_target_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const k = jsNewString(ctx, "target");
    defer JS_FreeValue(ctx, k);
    const v = itsCallMethod1(ctx, this_val, "getAttribute", k);
    if (jsIsException(v)) return v;
    if (!itsIsTruthy(ctx, v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    return v;
}

@c fn qjs_its_link_target_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = itsToSliceAlloc(ctx, v, std.heap.c_allocator) orelse return jsException();
    defer itsFreeBytes(std.heap.c_allocator, s);
    const k = jsNewString(ctx, "target");
    const sv = unsafe { JS_NewStringLen(ctx, s.ptr, s.len) };
    defer JS_FreeValue(ctx, k);
    defer JS_FreeValue(ctx, sv);
    const res = itsCallMethod2(ctx, this_val, "setAttribute", k, sv);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_its_link_rel_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const k = jsNewString(ctx, "rel");
    defer JS_FreeValue(ctx, k);
    const v = itsCallMethod1(ctx, this_val, "getAttribute", k);
    if (jsIsException(v)) return v;
    if (!itsIsTruthy(ctx, v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    return v;
}

@c fn qjs_its_link_rel_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = itsToSliceAlloc(ctx, v, std.heap.c_allocator) orelse return jsException();
    defer itsFreeBytes(std.heap.c_allocator, s);
    const k = jsNewString(ctx, "rel");
    const sv = unsafe { JS_NewStringLen(ctx, s.ptr, s.len) };
    defer JS_FreeValue(ctx, k);
    defer JS_FreeValue(ctx, sv);
    const res = itsCallMethod2(ctx, this_val, "setAttribute", k, sv);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_its_link_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    return unsafe { JS_GetPropertyStr(ctx, this_val, "href") };
}

fn itsInstallHyperlinkDecompositionImpl(ctx: *JSContext, proto: JSValue) {
    if (!itsIsObject(proto)) return;
    webidlDefineGetterSetter(ctx, proto, "href", qjs_its_link_href_get, qjs_its_link_href_set);

    let dummy: [1]JSValue = [jsUndefined()];
    let i: usize = 0;
    while (i < 8) : (i += 1) {
        const prop: [*:0]const u8 = unsafe { @ptrCast(URL_PROP_NAMES[i].ptr) };
        const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_link_url_prop_get, prop, 0, @as(i32, @intCast(i)), 0, @ptrCast(&dummy[0])) };
        const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_link_url_prop_set, prop, 1, @as(i32, @intCast(i)), 0, @ptrCast(&dummy[0])) };
        const atom = JS_NewAtom(ctx, prop);
        * = JS_DefinePropertyGetSet(ctx, proto, atom, getter, setter, JS_PROP_CONFIGURABLE);
        JS_FreeAtom(ctx, atom);
    }

    webidlDefineGetterSetter(ctx, proto, "target", qjs_its_link_target_get, qjs_its_link_target_set);
    webidlDefineGetterSetter(ctx, proto, "rel", qjs_its_link_rel_get, qjs_its_link_rel_set);
    webidlDefineMethod(ctx, proto, "toString", qjs_its_link_to_string, 0);
}

@c fn qjs_its_install_hyperlink_decomposition(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    itsInstallHyperlinkDecompositionImpl(ctx, unsafe { argv[0] });
    return jsUndefined();
}

// defineAttrTokenList(proto, propName, attrName, supportedSet)
@c fn qjs_its_dtl_getter_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const owner = unsafe { func_data[0] };
    const attr_name = unsafe { func_data[1] };
    const v = itsCallMethod1(ctx, owner, "getAttribute", attr_name);
    if (jsIsException(v)) return v;
    if (!itsIsTruthy(ctx, v)) {
        JS_FreeValue(ctx, v);
        return jsNewString(ctx, "");
    }
    return v;
}

@c fn qjs_its_dtl_setter_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    const owner = unsafe { func_data[0] };
    const attr_name = unsafe { func_data[1] };
    const val = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = itsToSliceAlloc(ctx, val, std.heap.c_allocator) orelse return jsException();
    defer itsFreeBytes(std.heap.c_allocator, s);
    const sv = unsafe { JS_NewStringLen(ctx, s.ptr, s.len) };
    defer JS_FreeValue(ctx, sv);
    const res = itsCallMethod2(ctx, owner, "setAttribute", attr_name, sv);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_its_dtl_prop_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = argc;
    * = argv;
    * = magic;
    const slot_name = unsafe { func_data[0] };
    const attr_name = unsafe { func_data[1] };
    const supported_set = unsafe { func_data[2] };

    const slot_atom = JS_ValueToAtom(ctx, slot_name);
    defer JS_FreeAtom(ctx, slot_atom);
    let existing = JS_GetProperty(ctx, this_val, slot_atom);
    if (jsIsException(existing)) return existing;
    if (itsIsTruthy(ctx, existing)) return existing;
    JS_FreeValue(ctx, existing);

    let cb_data: [2]JSValue = [this_val, attr_name];
    const g_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_its_dtl_getter_cb, "", 0, 0, 2, @ptrCast(&cb_data[0])) };
    const s_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_its_dtl_setter_cb, "", 1, 0, 2, @ptrCast(&cb_data[0])) };
    const sup = if (itsIsTruthy(ctx, supported_set)) supported_set else jsNull();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dtl_ctor = unsafe { JS_GetPropertyStr(ctx, g, "DOMTokenList") };
    defer JS_FreeValue(ctx, dtl_ctor);
    let ctor_args: [3]JSValue = [g_fn, s_fn, sup];
    const dtl = JS_CallConstructor(ctx, dtl_ctor, 3, unsafe { @ptrCast(&ctor_args[0]) });
    JS_FreeValue(ctx, g_fn);
    JS_FreeValue(ctx, s_fn);
    if (jsIsException(dtl)) return dtl;

    * = JS_SetProperty(ctx, this_val, slot_atom, JS_DupValue(ctx, dtl));
    return dtl;
}

@c fn qjs_its_dtl_prop_set(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = magic;
    const attr_name = unsafe { func_data[1] };
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const s = itsToSliceAlloc(ctx, v, std.heap.c_allocator) orelse return jsException();
    defer itsFreeBytes(std.heap.c_allocator, s);
    const sv = unsafe { JS_NewStringLen(ctx, s.ptr, s.len) };
    defer JS_FreeValue(ctx, sv);
    const res = itsCallMethod2(ctx, this_val, "setAttribute", attr_name, sv);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_its_define_attr_token_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const proto = unsafe { argv[0] };
    const prop_name = unsafe { argv[1] };
    const attr_name = unsafe { argv[2] };
    const supported_set = if (argc >= 4) unsafe { argv[3] } else jsNull();
    if (!itsIsObject(proto)) return jsUndefined();

    const alloc = std.heap.c_allocator;
    const ps = itsToSliceAlloc(ctx, prop_name, alloc) orelse return jsUndefined();
    defer itsFreeBytes(alloc, ps);

    let slot_buf = OwnedBytes.init(alloc);
    defer slot_buf.deinit();
    * = slot_buf.appendSlice("_dtl_") catch {};
    * = slot_buf.appendSlice(ps) catch {};
    const slot_js = unsafe { JS_NewStringLen(ctx, slot_buf.items.ptr, slot_buf.items.len) };
    defer JS_FreeValue(ctx, slot_js);

    let fdata: [3]JSValue = [slot_js, attr_name, supported_set];
    const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_dtl_prop_get, "", 0, 0, 3, @ptrCast(&fdata[0])) };
    const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_dtl_prop_set, "", 1, 0, 3, @ptrCast(&fdata[0])) };
    const atom = JS_ValueToAtom(ctx, prop_name);
    * = JS_DefinePropertyGetSet(ctx, proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, atom);
    return jsUndefined();
}

// ============================================================================
// 7. Realm Registration Entrypoint
// ============================================================================

fn registerHtmlInnerTextAndSlotImpl(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_html_its_realm_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_html_its_realm_state_class_id);
    }
    let state_def = JSClassDef{
        class_name: "__CapsurfHtmlItsRealmState",
        finalizer: qjs_its_realm_state_finalizer,
        gc_mark: qjs_its_realm_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_html_its_realm_state_class_id, &state_def);

    const alloc = std.heap.c_allocator;
    // QuickJS opaque realm state freed by qjs_its_realm_state_finalizer.
    let state = unsafe { alloc.create(HtmlItsRealmState) } catch return;

    const el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Element") };
    defer JS_FreeValue(ctx, el_ctor);
    let el_proto = if (itsIsTruthy(ctx, el_ctor))
        unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") }
    else
        JS_NewObject(ctx);
    if (!itsIsObject(el_proto)) {
        JS_FreeValue(ctx, el_proto);
        el_proto = JS_NewObject(ctx);
    }
    defer JS_FreeValue(ctx, el_proto);

    const html_ctor = JS_NewCFunction2(ctx, qjs_its_html_element_ctor, "HTMLElement", 0, JS_CFUNC_constructor, 0);
    const html_proto = JS_NewObjectProto(ctx, el_proto);
    JS_SetConstructor(ctx, html_ctor, html_proto);
    webidlDefineToStringTag(ctx, html_proto, "HTMLElement");

    // Copy Element.prototype.style descriptor onto HTMLElement.prototype as own accessor
    const obj_ctor = JS_GetPropertyStr(ctx, global_obj, "Object");
    const gopd = JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor");
    const def_prop = JS_GetPropertyStr(ctx, obj_ctor, "defineProperty");
    if (JS_IsFunction(ctx, gopd) && JS_IsFunction(ctx, def_prop)) {
        const style_k = jsNewString(ctx, "style");
        let ga: [2]JSValue = [el_proto, style_k];
        const style_desc = unsafe { JS_Call(ctx, gopd, obj_ctor, 2, @ptrCast(&ga[0])) };
        if (!jsIsException(style_desc) && itsIsObject(style_desc)) {
            let da: [3]JSValue = [html_proto, style_k, style_desc];
            const dr = unsafe { JS_Call(ctx, def_prop, obj_ctor, 3, @ptrCast(&da[0])) };
            if (jsIsException(dr)) itsClearException(ctx) else JS_FreeValue(ctx, dr);
        } else if (jsIsException(style_desc)) {
            itsClearException(ctx);
        }
        JS_FreeValue(ctx, style_desc);
        JS_FreeValue(ctx, style_k);
    }
    JS_FreeValue(ctx, def_prop);
    JS_FreeValue(ctx, gopd);
    JS_FreeValue(ctx, obj_ctor);

    // Define HTMLElement._upgradeTarget
    const ut_get = JS_NewCFunction2(ctx, qjs_its_upgrade_target_get, "get _upgradeTarget", 0, JS_CFUNC_generic, 0);
    const ut_set = JS_NewCFunction2(ctx, qjs_its_upgrade_target_set, "set _upgradeTarget", 1, JS_CFUNC_generic, 0);
    const ut_atom = JS_NewAtom(ctx, "_upgradeTarget");
    * = JS_DefinePropertyGetSet(ctx, html_ctor, ut_atom, ut_get, ut_set, JS_PROP_CONFIGURABLE);
    JS_FreeAtom(ctx, ut_atom);

    // Call markNative(HTMLElement, "HTMLElement") if available
    const mark_native = unsafe { JS_GetPropertyStr(ctx, global_obj, "markNative") };
    defer JS_FreeValue(ctx, mark_native);
    if (JS_IsFunction(ctx, mark_native)) {
        const nm = jsNewString(ctx, "HTMLElement");
        const mr = itsCall2(ctx, mark_native, global_obj, html_ctor, nm);
        if (jsIsException(mr)) itsClearException(ctx);
        JS_FreeValue(ctx, mr);
        JS_FreeValue(ctx, nm);
    }

    const upgrade_targets = JS_NewArray(ctx);
    const construction_stacks = itsNewGlobal0(ctx, "Map");

    state.* = HtmlItsRealmState{
        force_async_scripts: itsNewGlobal0(ctx, "WeakSet"),
        upgrade_targets: JS_DupValue(ctx, upgrade_targets),
        construction_stacks: JS_DupValue(ctx, construction_stacks),
        html_event_handlers: itsNewGlobal0(ctx, "WeakMap"),
        doc_event_handlers: itsNewGlobal0(ctx, "WeakMap"),
        pending_slot_change_hosts: itsNewGlobal0(ctx, "Set"),
        signal_slots: itsNewGlobal0(ctx, "Set"),
        html_element_ctor: JS_DupValue(ctx, html_ctor),
        html_element_proto: JS_DupValue(ctx, html_proto),
    };

    const holder = JS_NewObjectClass(ctx, g_html_its_realm_state_class_id);
    if (!jsIsException(holder)) {
        * = unsafe { JS_SetOpaque(holder, @ptrCast(state)) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_html_its_realm_state", holder, 0); }
    } else {
        JS_FreeValue(ctx, holder);
        unsafe { alloc.destroy(state); }
    }

    unsafe {
        * = JS_SetPropertyStr(ctx, global_obj, "_constructionStacks", construction_stacks);
        * = JS_SetPropertyStr(ctx, global_obj, "_upgradeTargets", upgrade_targets);
        * = JS_SetPropertyStr(ctx, global_obj, "HTMLElement", JS_DupValue(ctx, html_ctor));
    }

    const gthis = unsafe { JS_GetPropertyStr(ctx, global_obj, "globalThis") };
    defer JS_FreeValue(ctx, gthis);
    if (itsIsObject(gthis)) {
        unsafe { * = JS_SetPropertyStr(ctx, gthis, "HTMLElement", JS_DupValue(ctx, html_ctor)); }
    }
    const win = unsafe { JS_GetPropertyStr(ctx, global_obj, "window") };
    defer JS_FreeValue(ctx, win);
    if (itsIsObject(win)) {
        unsafe { * = JS_SetPropertyStr(ctx, win, "HTMLElement", JS_DupValue(ctx, html_ctor)); }
    }

    // Script forceAsync globals
    webidlDefineMethod(ctx, global_obj, "__capsurf_markScriptForceAsync", qjs_its_mark_script_force_async, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_clearScriptForceAsync", qjs_its_clear_script_force_async, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_isScriptForceAsync", qjs_its_is_script_force_async, 1);

    // Trigger batch1 / batch3 / batch2 if already registered
    const b1 = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_register_html_classes_batch1") };
    defer JS_FreeValue(ctx, b1);
    if (JS_IsFunction(ctx, b1)) JS_FreeValue(ctx, itsCall0(ctx, b1, global_obj));

    const b3 = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_register_html_classes_batch3") };
    defer JS_FreeValue(ctx, b3);
    if (JS_IsFunction(ctx, b3)) JS_FreeValue(ctx, itsCall0(ctx, b3, global_obj));

    const b2 = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_register_html_classes_batch2") };
    defer JS_FreeValue(ctx, b2);
    if (JS_IsFunction(ctx, b2)) JS_FreeValue(ctx, itsCall0(ctx, b2, global_obj));

    // GlobalEventHandlers on HTMLElement.prototype & Document.prototype
    itsInstallEventHandlers(ctx, html_proto);
    webidlDefineMethod(ctx, global_obj, "__capsurf_clearHtmlEventHandlerCache", qjs_its_clear_html_ev_cache, 2);

    // innerText, draggable, outerText on HTMLElement.prototype
    const it_atom = unsafe { JS_NewAtom(ctx, "innerText") };
    defer JS_FreeAtom(ctx, it_atom);
    const it_get = unsafe { JS_NewCFunction2(ctx, qjs_its_inner_text_get, "get innerText", 0, JS_CFUNC_generic, 0) };
    const it_set = unsafe { JS_NewCFunction2(ctx, qjs_its_inner_text_set, "set innerText", 1, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, html_proto, it_atom, it_get, it_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    const drag_atom = unsafe { JS_NewAtom(ctx, "draggable") };
    defer JS_FreeAtom(ctx, drag_atom);
    const drag_get = unsafe { JS_NewCFunction2(ctx, qjs_its_draggable_get, "get draggable", 0, JS_CFUNC_generic, 0) };
    const drag_set = unsafe { JS_NewCFunction2(ctx, qjs_its_draggable_set, "set draggable", 1, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, html_proto, drag_atom, drag_get, drag_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    const ot_atom = unsafe { JS_NewAtom(ctx, "outerText") };
    defer JS_FreeAtom(ctx, ot_atom);
    const ot_get = unsafe { JS_NewCFunction2(ctx, qjs_its_outer_text_get, "get outerText", 0, JS_CFUNC_generic, 0) };
    const ot_set = unsafe { JS_NewCFunction2(ctx, qjs_its_outer_text_set, "set outerText", 1, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, html_proto, ot_atom, ot_get, ot_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);

    // Rendering helpers exported on global
    webidlDefineMethod(ctx, global_obj, "__capsurf_createRenderedTextFragment", qjs_its_create_rendered_text_fragment, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_collectRenderedText", qjs_its_collect_rendered_text, 1);

    // Shadow DOM Slot helpers & Element/Text.prototype.assignedSlot
    webidlDefineMethod(ctx, global_obj, "__capsurf_collectSlotsInShadowRoot", qjs_its_collect_slots_in_shadow_root, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_findAssignedSlot", qjs_its_find_assigned_slot_for_node, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_findAssignedSlotForNode", qjs_its_find_assigned_slot_for_node, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_computeAssignedNodesForSlot", qjs_its_compute_assigned_nodes_for_slot, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_scheduleSlotChange", qjs_its_schedule_slot_change, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_flushSlotChanges", qjs_its_flush_slot_changes, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_takeSignalSlots", qjs_its_take_signal_slots, 0);
    webidlDefineMethod(ctx, global_obj, "__capsurf_dispatchSignalSlots", qjs_its_dispatch_signal_slots, 1);

    webidlDefineGetterSetter(ctx, el_proto, "assignedSlot", qjs_its_assigned_slot_get, null);
    let fs_dummy: [1]JSValue = [jsUndefined()];
    const fs_indices: [2]i32 = [92, 93];
    for (fs_idx of fs_indices) {
        const prop = itsGetEventHandlerName(fs_idx);
        if (itsHasOwnPropStr(ctx, el_proto, prop)) continue;
        const prop_slice = std.mem.span(prop);
        let gname_buf: [64]u8 = undefined;
        let sname_buf: [64]u8 = undefined;
        std.mem.copyForwards(u8, gname_buf[0..4], "get ");
        std.mem.copyForwards(u8, gname_buf[4 .. 4 + prop_slice.len], prop_slice);
        gname_buf[4 + prop_slice.len] = 0;
        std.mem.copyForwards(u8, sname_buf[0..4], "set ");
        std.mem.copyForwards(u8, sname_buf[4 .. 4 + prop_slice.len], prop_slice);
        sname_buf[4 + prop_slice.len] = 0;
        const getter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_html_ev_get, @ptrCast(&gname_buf[0]), 0, fs_idx, 0, @ptrCast(&fs_dummy[0])) };
        const setter = unsafe { JS_NewCFunctionData2(ctx, qjs_its_html_ev_set, @ptrCast(&sname_buf[0]), 1, fs_idx, 0, @ptrCast(&fs_dummy[0])) };
        const atom = JS_NewAtom(ctx, prop);
        * = JS_DefinePropertyGetSet(ctx, el_proto, atom, getter, setter, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
        JS_FreeAtom(ctx, atom);
    }
    const text_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Text") };
    defer JS_FreeValue(ctx, text_ctor);
    if (itsIsTruthy(ctx, text_ctor)) {
        const text_proto = unsafe { JS_GetPropertyStr(ctx, text_ctor, "prototype") };
        defer JS_FreeValue(ctx, text_proto);
        if (itsIsObject(text_proto)) {
            webidlDefineGetterSetter(ctx, text_proto, "assignedSlot", qjs_its_assigned_slot_get, null);
        }
    }

    // Hyperlink decomposition & defineAttrTokenList
    webidlDefineMethod(ctx, global_obj, "__capsurf_resolveHyperlinkHrefWithCharset", qjs_its_resolve_hyperlink_href, 2);
    webidlDefineMethod(ctx, global_obj, "__capsurf_installHyperlinkDecomposition", qjs_its_install_hyperlink_decomposition, 1);
    webidlDefineMethod(ctx, global_obj, "__capsurf_defineAttrTokenList", qjs_its_define_attr_token_list, 4);

    JS_FreeValue(ctx, html_ctor);
    JS_FreeValue(ctx, html_proto);
}

@c fn qjs_register_html_innertext_slot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    registerHtmlInnerTextAndSlotImpl(ctx, rt, g);
    return jsBool(true);
}

pub fn registerHtmlInnerTextAndSlot(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_register_html_innertext_slot", qjs_register_html_innertext_slot, 0);
}
