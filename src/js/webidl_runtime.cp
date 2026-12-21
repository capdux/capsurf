// src/js/webidl_runtime.cp
// WebIDL Runtime Helpers for QuickJS-CP Generated Bindings
// Mirrors Moli's brand registry + argument validation + exception semantics.

import { OwnedBytes } from "cap:col";
import {
    JSContext,
    JSRuntime,
    JSValue,
    JS_NewClassID,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_FreeAtom,
    JS_ValueToAtom,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    jsInt,
    JS_NewObject,
    JS_NewCFunction2,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    JS_GetException,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_Throw,
    JS_CallConstructor,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_TAG_OBJECT,
    JS_PROP_C_W_E,
    JS_CFUNC_generic,
    jsUndefined,
    jsNull,
    jsException,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "./qjs_engine.cp";

@c {
    "quickjs.h",
    fn JS_HasException(ctx: *JSContext): i32;
}

pub struct ClassDescriptor {
    class_id: u32,
    parent_id: u32,
    name: []const u8,
}

const MAX_WEBIDL_CLASSES: usize = 1024;
let g_webidl_class_id_lock: std.atomic.Value(u32) = std.atomic.Value(u32).init(0);
let g_webidl_desc_lock: std.atomic.Value(u32) = std.atomic.Value(u32).init(0);
let g_class_descs: [MAX_WEBIDL_CLASSES]ClassDescriptor = [ClassDescriptor { class_id: 0, parent_id: 0, name: "" }; MAX_WEBIDL_CLASSES];
let g_class_desc_count: usize = 0;

pub fn webidlEnsureClassId(rt: *JSRuntime, cid_ptr: *u32) {
    if (@atomicLoad(u32, cid_ptr, .acquire) != 0) return;
    while (g_webidl_class_id_lock.cmpxchgWeak(0, 1, .acquire, .monotonic) != null) {
        std.atomic.spinLoopHint();
    }
    defer g_webidl_class_id_lock.store(0, .release);
    if (cid_ptr.* == 0) {
        let tmp: u32 = 0;
        * = JS_NewClassID(rt, &tmp);
        @atomicStore(u32, cid_ptr, tmp, .release);
    }
}

pub fn webidlRegisterDescriptor(class_id: u32, parent_id: u32, name: []const u8) {
    while (g_webidl_desc_lock.cmpxchgWeak(0, 1, .acquire, .monotonic) != null) {
        std.atomic.spinLoopHint();
    }
    defer g_webidl_desc_lock.store(0, .release);
    let i: usize = 0;
    while (i < g_class_desc_count) : (i += 1) {
        if (g_class_descs[i].class_id == class_id) {
            g_class_descs[i].parent_id = parent_id;
            g_class_descs[i].name = name;
            return;
        }
    }
    if (g_class_desc_count < MAX_WEBIDL_CLASSES) {
        g_class_descs[g_class_desc_count] = ClassDescriptor {
            class_id: class_id,
            parent_id: parent_id,
            name: name,
        };
        g_class_desc_count += 1;
    }
}

fn webidlIsSubtype(actual_cid: u32, expected_cid: u32): bool {
    if (actual_cid == expected_cid) return true;
    let cur = actual_cid;
    let guard: usize = 0;
    while (cur != 0 && guard < 32) : (guard += 1) {
        let found = false;
        let i: usize = 0;
        while (i < g_class_desc_count) : (i += 1) {
            if (g_class_descs[i].class_id == cur) {
                cur = g_class_descs[i].parent_id;
                found = true;
                break;
            }
        }
        if (!found) break;
        if (cur == expected_cid) return true;
    }
    return false;
}

pub fn webidlCheckBrand(ctx: *JSContext, val: JSValue, expected_cid: u32): *!? {
    if (val.tag != JS_TAG_OBJECT) {
        * = webidlThrowTypeError(ctx, "Illegal invocation");
        return null;
    }
    if (ptr := JS_GetOpaque(val, expected_cid)) {
        return ptr;
    }
    while (g_webidl_desc_lock.cmpxchgWeak(0, 1, .acquire, .monotonic) != null) {
        std.atomic.spinLoopHint();
    }
    let i: usize = 0;
    while (i < g_class_desc_count) : (i += 1) {
        const cid = g_class_descs[i].class_id;
        if (cid != 0 && cid != expected_cid && webidlIsSubtype(cid, expected_cid)) {
            if (ptr := JS_GetOpaque(val, cid)) {
                g_webidl_desc_lock.store(0, .release);
                return ptr;
            }
        }
    }
    g_webidl_desc_lock.store(0, .release);
    * = webidlThrowTypeError(ctx, "Illegal invocation");
    return null;
}

pub fn webidlThrowError(ctx: *JSContext, ctor_name: []const u8, msg: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let cname_buf: [64]u8 = [0; 64];
    const clen = @min(ctor_name.len, cname_buf.len - 1);
    @memcpy(cname_buf[0..clen], ctor_name[0..clen]);
    cname_buf[clen] = 0;

    const ctor = unsafe { JS_GetPropertyStr(ctx, global, @ptrCast(&cname_buf)) };
    defer JS_FreeValue(ctx, ctor);

    const msg_val = unsafe { JS_NewStringLen(ctx, @ptrCast(msg.ptr), msg.len) };
    let args: [1]JSValue = [msg_val];
    const err_obj = unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args)) };
    JS_FreeValue(ctx, msg_val);

    if (jsIsException(err_obj)) {
        return jsException();
    }
    return JS_Throw(ctx, err_obj);
}

pub fn webidlThrowTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    return webidlThrowError(ctx, "TypeError", msg);
}

pub fn webidlThrowRangeError(ctx: *JSContext, msg: []const u8): JSValue {
    return webidlThrowError(ctx, "RangeError", msg);
}

pub fn webidlThrowDOMException(ctx: *JSContext, msg: []const u8, dom_name: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "DOMException") };
    defer JS_FreeValue(ctx, ctor);

    const msg_val = unsafe { JS_NewStringLen(ctx, @ptrCast(msg.ptr), msg.len) };
    const name_val = unsafe { JS_NewStringLen(ctx, @ptrCast(dom_name.ptr), dom_name.len) };
    let args: [2]JSValue = [msg_val, name_val];
    const err_obj = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args)) };
    JS_FreeValue(ctx, msg_val);
    JS_FreeValue(ctx, name_val);

    if (jsIsException(err_obj)) {
        return jsException();
    }
    return JS_Throw(ctx, err_obj);
}

pub fn webidlRequireArgc(ctx: *JSContext, argc: i32, min_argc: i32, iface: []const u8, member: []const u8): bool {
    if (argc >= min_argc) return true;
    let buf: [256]u8 = [0; 256];
    const msg = std.fmt.bufPrint(&buf, "Failed to execute '{s}' on '{s}': {d} argument(s) required, but only {d} present.", .{ member, iface, min_argc, argc }) catch "Not enough arguments";
    * = webidlThrowTypeError(ctx, msg);
    return false;
}

pub fn webidlToBoolean(ctx: *JSContext, val: JSValue): bool {
    return JS_ToBool(ctx, val) > 0;
}

pub fn webidlToInt32(ctx: *JSContext, val: JSValue, out: *i32): bool {
    let res: i32 = 0;
    if (JS_ToInt32(ctx, &res, val) < 0) return false;
    out.* = res;
    return true;
}

pub fn webidlToDouble(ctx: *JSContext, val: JSValue, out: *f64): bool {
    let res: f64 = 0.0;
    if (JS_ToFloat64(ctx, &res, val) < 0) return false;
    if (!std.math.isFinite(res)) {
        * = webidlThrowTypeError(ctx, "The provided double value is non-finite.");
        return false;
    }
    out.* = res;
    return true;
}

pub fn webidlDefineMethod(ctx: *JSContext, obj: JSValue, name: []const u8, func: (@c fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue), length: i32) {
    let name_buf: [128]u8 = [0; 128];
    const nlen = @min(name.len, name_buf.len - 1);
    @memcpy(name_buf[0..nlen], name[0..nlen]);
    name_buf[nlen] = 0;
    const f = unsafe { JS_NewCFunction2(ctx, func, @ptrCast(&name_buf), length, JS_CFUNC_generic, 0) };
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, @ptrCast(&name_buf), f, JS_PROP_C_W_E); }
}

pub fn webidlDefineGetterSetter(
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
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g_fn, s_fn, JS_PROP_C_W_E);
}

pub fn webidlExtractBytes(ctx: *JSContext, val: JSValue, allocator: std.mem.Allocator): ([]u8)? {
    let offset: usize = 0;
    let byte_len: usize = 0;
    let bpe: usize = 0;
    const view_ab = JS_GetTypedArrayBuffer(ctx, val, &offset, &byte_len, &bpe);
    if (!jsIsException(view_ab)) {
        defer JS_FreeValue(ctx, view_ab);
        if (byte_len == 0) {
            let empty = OwnedBytes.init(allocator);
            return empty.toOwnedSlice() catch null;
        }
        let full_len: usize = 0;
        const full_ptr = JS_GetArrayBuffer(ctx, &full_len, view_ab);
        if (full_ptr == null) {
            if (JS_HasException(ctx) != 0) {
                const exc2 = JS_GetException(ctx);
                JS_FreeValue(ctx, exc2);
            }
            return null;
        }
        if (offset + byte_len <= full_len) {
            let out = OwnedBytes.fromSlice(allocator, unsafe { full_ptr.?[offset .. offset + byte_len] }) catch return null;
            return out.toOwnedSlice() catch null;
        }
        let empty = OwnedBytes.init(allocator);
        return empty.toOwnedSlice() catch null;
    }
    const ta_exc = JS_GetException(ctx);
    JS_FreeValue(ctx, ta_exc);

    let ab_len: usize = 0;
    const ab_ptr = JS_GetArrayBuffer(ctx, &ab_len, val);
    if (ab_ptr != null) {
        let out = OwnedBytes.init(allocator);
        if (ab_len > 0) {
            out.appendSlice(unsafe { ab_ptr.?[0..ab_len] }) catch return null;
        }
        return out.toOwnedSlice() catch null;
    }
    if (JS_HasException(ctx) != 0) {
        const ab_exc = JS_GetException(ctx);
        JS_FreeValue(ctx, ab_exc);
        return null;
    }
    // Valid 0-byte ArrayBuffer (ab_ptr == null, no exception)
    let empty = OwnedBytes.init(allocator);
    return empty.toOwnedSlice() catch null;
}

pub fn webidlDefineToStringTag(ctx: *JSContext, proto: JSValue, name: []const u8) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const sym_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Symbol") };
    defer JS_FreeValue(ctx, sym_ctor);
    if (jsIsUndefined(sym_ctor) || jsIsException(sym_ctor)) return;

    const tag_sym = unsafe { JS_GetPropertyStr(ctx, sym_ctor, "toStringTag") };
    defer JS_FreeValue(ctx, tag_sym);
    if (jsIsUndefined(tag_sym) || jsIsException(tag_sym)) return;

    const atom = JS_ValueToAtom(ctx, tag_sym);
    defer JS_FreeAtom(ctx, atom);

    const name_val = unsafe { JS_NewStringLen(ctx, @ptrCast(name.ptr), name.len) };
    * = JS_DefinePropertyValue(ctx, proto, atom, name_val, JS_PROP_CONFIGURABLE);
}

pub fn webidlDefineConstant(ctx: *JSContext, ctor: JSValue, proto: JSValue, name: [*:0]const u8, val: i32) {
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, ctor, name, jsInt(val), JS_PROP_ENUMERABLE);
        * = JS_DefinePropertyValueStr(ctx, proto, name, jsInt(val), JS_PROP_ENUMERABLE);
    }
}
