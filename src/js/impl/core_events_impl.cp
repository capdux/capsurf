// src/js/impl/core_events_impl.cp
// Native CP implementation for Core DOM Events & DOMException (Phase 1314)

import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSValue,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_NewError,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    jsInt,
    jsFloat,
    jsBool,
    jsNull,
    jsUndefined,
    jsException,
    jsIsNull,
    JS_TAG_OBJECT,
    jsIsUndefined,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlDefineGetterSetter,
} from "../webidl_runtime.cp";

pub let g_domexception_class_id: u32 = 0;
pub let g_quota_exceeded_error_class_id: u32 = 0;

@c {
    fn JS_IsError(val: JSValue): bool;
}

@c fn qjs_error_is_error_with_domexception(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx;
    * = this_val;
    if (argc < 1) return jsBool(false);
    const arg = unsafe { argv[0] };
    if (JS_IsError(arg)) return jsBool(true);
    if (g_domexception_class_id != 0) {
        if (JS_GetOpaque(arg, g_domexception_class_id) != null) return jsBool(true);
    }
    if (g_quota_exceeded_error_class_id != 0) {
        if (JS_GetOpaque(arg, g_quota_exceeded_error_class_id) != null) return jsBool(true);
    }
    return jsBool(false);
}

struct DomExceptionData {
    name: []u8,
    message: []u8,
    code: u16,
    has_quota: bool,
    quota: f64,
    has_requested: bool,
    requested: f64,
}

fn lookupDomExceptionCode(name: []const u8): u16 {
    if (std.mem.eql(u8, name, "IndexSizeError")) return 1;
    if (std.mem.eql(u8, name, "HierarchyRequestError")) return 3;
    if (std.mem.eql(u8, name, "WrongDocumentError")) return 4;
    if (std.mem.eql(u8, name, "InvalidCharacterError")) return 5;
    if (std.mem.eql(u8, name, "NoModificationAllowedError")) return 7;
    if (std.mem.eql(u8, name, "NotFoundError")) return 8;
    if (std.mem.eql(u8, name, "NotSupportedError")) return 9;
    if (std.mem.eql(u8, name, "InUseAttributeError")) return 10;
    if (std.mem.eql(u8, name, "InvalidStateError")) return 11;
    if (std.mem.eql(u8, name, "SyntaxError")) return 12;
    if (std.mem.eql(u8, name, "InvalidModificationError")) return 13;
    if (std.mem.eql(u8, name, "NamespaceError")) return 14;
    if (std.mem.eql(u8, name, "InvalidAccessError")) return 15;
    if (std.mem.eql(u8, name, "TypeMismatchError")) return 17;
    if (std.mem.eql(u8, name, "SecurityError")) return 18;
    if (std.mem.eql(u8, name, "NetworkError")) return 19;
    if (std.mem.eql(u8, name, "AbortError")) return 20;
    if (std.mem.eql(u8, name, "URLMismatchError")) return 21;
    if (std.mem.eql(u8, name, "QuotaExceededError")) return 22;
    if (std.mem.eql(u8, name, "TimeoutError")) return 23;
    if (std.mem.eql(u8, name, "InvalidNodeTypeError")) return 24;
    if (std.mem.eql(u8, name, "DataCloneError")) return 25;
    return 0;
}

@c fn qjs_domexception_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_domexception_class_id)) {
        const data = unsafe { @as(*DomExceptionData, @ptrCast(ptr)) };
        // QuickJS GC finalizer owns heap-allocated opaque DomExceptionData.
        unsafe {
            const alloc = std.heap.c_allocator;
            if (data.name.len > 0) alloc.free(data.name);
            if (data.message.len > 0) alloc.free(data.message);
            alloc.destroy(data);
        }
    }
}

@c fn qjs_domexception_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'DOMException': Please use the 'new' operator.");
    }
    let msg_slice: []const u8 = "";
    let msg_ptr: [*]const u8!? = null;
    let msg_len: usize = 0;
    if (argc >= 1) {
        const arg0 = unsafe { argv[0] };
        if (!jsIsUndefined(arg0)) {
            msg_ptr = JS_ToCStringLen2(ctx, &msg_len, arg0, 0);
            if (msg_ptr == null) return jsException();
            msg_slice = unsafe { msg_ptr.?[0..msg_len] };
        }
    }
    defer if (msg_ptr != null) JS_FreeCString(ctx, msg_ptr);

    let name_slice: []const u8 = "Error";
    let name_ptr: [*]const u8!? = null;
    let name_len: usize = 0;
    if (argc >= 2) {
        const arg1 = unsafe { argv[1] };
        if (!jsIsUndefined(arg1)) {
            name_ptr = JS_ToCStringLen2(ctx, &name_len, arg1, 0);
            if (name_ptr == null) return jsException();
            name_slice = unsafe { name_ptr.?[0..name_len] };
        }
    }
    defer if (name_ptr != null) JS_FreeCString(ctx, name_ptr);

    // Allocate opaque DomExceptionData transferred to QuickJS GC finalizer.
    let data: *DomExceptionData = undefined;
    let name_copy: []u8 = undefined;
    let msg_copy: []u8 = undefined;
    unsafe {
        const alloc = std.heap.c_allocator;
        data = alloc.create(DomExceptionData) catch return jsException();
        name_copy = alloc.alloc(u8, name_slice.len) catch {
            alloc.destroy(data);
            return jsException();
        };
        @memcpy(name_copy, name_slice);
        msg_copy = alloc.alloc(u8, msg_slice.len) catch {
            alloc.free(name_copy);
            alloc.destroy(data);
            return jsException();
        };
        @memcpy(msg_copy, msg_slice);
    }

    data.* = DomExceptionData{
        name: name_copy,
        message: msg_copy,
        code: lookupDomExceptionCode(name_slice),
        has_quota: false,
        quota: 0.0,
        has_requested: false,
        requested: 0.0,
    };

    const obj = JS_NewObjectClass(ctx, g_domexception_class_id);
    if (jsIsUndefined(obj)) {
        unsafe {
            const alloc = std.heap.c_allocator;
            alloc.free(name_copy);
            alloc.free(msg_copy);
            alloc.destroy(data);
        }
        return jsException();
    }
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    const tmp_err = JS_NewError(ctx);
    if (!jsIsUndefined(tmp_err)) {
        const stack_val = unsafe { JS_GetPropertyStr(ctx, tmp_err, "stack") };
        if (!jsIsUndefined(stack_val)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "stack", stack_val, JS_PROP_C_W_E); }
        } else {
            JS_FreeValue(ctx, stack_val);
        }
        JS_FreeValue(ctx, tmp_err);
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_domexception_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_domexception_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*DomExceptionData, @ptrCast(ptr.?)) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(data.name.ptr), data.name.len) };
}

@c fn qjs_domexception_get_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_domexception_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*DomExceptionData, @ptrCast(ptr.?)) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(data.message.ptr), data.message.len) };
}

@c fn qjs_domexception_get_code(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_domexception_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*DomExceptionData, @ptrCast(ptr.?)) };
    return jsInt(@as(i32, data.code));
}

fn defConst(ctx: *JSContext, obj: JSValue, name: [*c]const u8, val: i32) {
    unsafe { * = JS_DefinePropertyValueStr(ctx, obj, name, jsInt(val), JS_PROP_ENUMERABLE); }
}

fn attachDomExceptionConstants(ctx: *JSContext, obj: JSValue) {
    defConst(ctx, obj, "INDEX_SIZE_ERR", 1);
    defConst(ctx, obj, "DOMSTRING_SIZE_ERR", 2);
    defConst(ctx, obj, "HIERARCHY_REQUEST_ERR", 3);
    defConst(ctx, obj, "WRONG_DOCUMENT_ERR", 4);
    defConst(ctx, obj, "INVALID_CHARACTER_ERR", 5);
    defConst(ctx, obj, "NO_DATA_ALLOWED_ERR", 6);
    defConst(ctx, obj, "NO_MODIFICATION_ALLOWED_ERR", 7);
    defConst(ctx, obj, "NOT_FOUND_ERR", 8);
    defConst(ctx, obj, "NOT_SUPPORTED_ERR", 9);
    defConst(ctx, obj, "INUSE_ATTRIBUTE_ERR", 10);
    defConst(ctx, obj, "INVALID_STATE_ERR", 11);
    defConst(ctx, obj, "SYNTAX_ERR", 12);
    defConst(ctx, obj, "INVALID_MODIFICATION_ERR", 13);
    defConst(ctx, obj, "NAMESPACE_ERR", 14);
    defConst(ctx, obj, "INVALID_ACCESS_ERR", 15);
    defConst(ctx, obj, "VALIDATION_ERR", 16);
    defConst(ctx, obj, "TYPE_MISMATCH_ERR", 17);
    defConst(ctx, obj, "SECURITY_ERR", 18);
    defConst(ctx, obj, "NETWORK_ERR", 19);
    defConst(ctx, obj, "ABORT_ERR", 20);
    defConst(ctx, obj, "URL_MISMATCH_ERR", 21);
    defConst(ctx, obj, "QUOTA_EXCEEDED_ERR", 22);
    defConst(ctx, obj, "TIMEOUT_ERR", 23);
    defConst(ctx, obj, "INVALID_NODE_TYPE_ERR", 24);
    defConst(ctx, obj, "DATA_CLONE_ERR", 25);
}

pub fn registerNativeDomException(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_domexception_class_id == 0) {
        * = JS_NewClassID(rt, &g_domexception_class_id);
    }
    let class_def = JSClassDef {
        class_name: "DOMException",
        finalizer: qjs_domexception_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_domexception_class_id, &class_def);
    webidlRegisterDescriptor(g_domexception_class_id, 0, "DOMException");

    const proto = JS_NewObject(ctx);
    const err_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Error") };
    if (!jsIsUndefined(err_ctor)) {
        const err_proto = unsafe { JS_GetPropertyStr(ctx, err_ctor, "prototype") };
        if (!jsIsUndefined(err_proto)) {
            * = JS_SetPrototype(ctx, proto, err_proto);
        }
        JS_FreeValue(ctx, err_proto);
        const is_err_fn = unsafe { JS_NewCFunction2(ctx, qjs_error_is_error_with_domexception, "isError", 1, JS_CFUNC_generic, 0) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, err_ctor, "isError", is_err_fn, JS_PROP_WRITABLE | JS_PROP_CONFIGURABLE); }
    }
    JS_FreeValue(ctx, err_ctor);

    webidlDefineGetterSetter(ctx, proto, "name", qjs_domexception_get_name, null);
    webidlDefineGetterSetter(ctx, proto, "message", qjs_domexception_get_message, null);
    webidlDefineGetterSetter(ctx, proto, "code", qjs_domexception_get_code, null);
    attachDomExceptionConstants(ctx, proto);

    JS_SetClassProto(ctx, g_domexception_class_id, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_domexception_ctor, "DOMException", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    attachDomExceptionConstants(ctx, ctor);

    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "DOMException", ctor, JS_PROP_C_W_E); }

    // Register QuotaExceededError : DOMException
    if (g_quota_exceeded_error_class_id == 0) {
        * = JS_NewClassID(rt, &g_quota_exceeded_error_class_id);
    }
    let qee_class_def = JSClassDef {
        class_name: "QuotaExceededError",
        finalizer: qjs_quota_exceeded_error_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_quota_exceeded_error_class_id, &qee_class_def);
    webidlRegisterDescriptor(g_quota_exceeded_error_class_id, g_domexception_class_id, "QuotaExceededError");

    const qee_proto = JS_NewObject(ctx);
    * = JS_SetPrototype(ctx, qee_proto, proto);
    webidlDefineGetterSetter(ctx, qee_proto, "quota", qjs_quota_exceeded_error_get_quota, null);
    webidlDefineGetterSetter(ctx, qee_proto, "requested", qjs_quota_exceeded_error_get_requested, null);
    JS_SetClassProto(ctx, g_quota_exceeded_error_class_id, JS_DupValue(ctx, qee_proto));

    const qee_ctor = unsafe { JS_NewCFunction2(ctx, qjs_quota_exceeded_error_ctor, "QuotaExceededError", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, qee_ctor, qee_proto);
    * = JS_SetPrototype(ctx, qee_ctor, ctor);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "QuotaExceededError", qee_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, qee_proto);
    JS_FreeValue(ctx, proto);
}

@c fn qjs_quota_exceeded_error_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_quota_exceeded_error_class_id)) {
        const data = unsafe { @as(*DomExceptionData, @ptrCast(ptr)) };
        // QuickJS GC finalizer owns heap-allocated opaque DomExceptionData.
        unsafe {
            const alloc = std.heap.c_allocator;
            if (data.name.len > 0) alloc.free(data.name);
            if (data.message.len > 0) alloc.free(data.message);
            alloc.destroy(data);
        }
    }
}

@c fn qjs_quota_exceeded_error_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'QuotaExceededError': Please use the 'new' operator.");
    }
    let msg_slice: []const u8 = "";
    let msg_ptr: [*]const u8!? = null;
    let msg_len: usize = 0;
    if (argc >= 1) {
        const arg0 = unsafe { argv[0] };
        if (!jsIsUndefined(arg0)) {
            msg_ptr = JS_ToCStringLen2(ctx, &msg_len, arg0, 0);
            if (msg_ptr == null) return jsException();
            msg_slice = unsafe { msg_ptr.?[0..msg_len] };
        }
    }
    defer if (msg_ptr != null) JS_FreeCString(ctx, msg_ptr);

    let has_quota = false;
    let quota_val: f64 = 0.0;
    let has_requested = false;
    let requested_val: f64 = 0.0;
    if (argc >= 2) {
        const arg1 = unsafe { argv[1] };
        if (!jsIsUndefined(arg1) && !jsIsNull(arg1)) {
            if (arg1.tag != JS_TAG_OBJECT) {
                return webidlThrowTypeError(ctx, "Failed to construct 'QuotaExceededError': The provided value is not of type 'QuotaExceededErrorOptions'.");
            }
            const qv = unsafe { JS_GetPropertyStr(ctx, arg1, "quota") };
            defer JS_FreeValue(ctx, qv);
            if (!jsIsUndefined(qv)) {
                if (JS_ToFloat64(ctx, &quota_val, qv) < 0) return jsException();
                has_quota = true;
            }
            const rv = unsafe { JS_GetPropertyStr(ctx, arg1, "requested") };
            defer JS_FreeValue(ctx, rv);
            if (!jsIsUndefined(rv)) {
                if (JS_ToFloat64(ctx, &requested_val, rv) < 0) return jsException();
                has_requested = true;
            }
        }
    }

    const qee_name: []const u8 = "QuotaExceededError";
    // Allocate opaque DomExceptionData transferred to QuickJS GC finalizer.
    let data: *DomExceptionData = undefined;
    let name_copy: []u8 = undefined;
    let msg_copy: []u8 = undefined;
    unsafe {
        const alloc = std.heap.c_allocator;
        data = alloc.create(DomExceptionData) catch return jsException();
        name_copy = alloc.alloc(u8, qee_name.len) catch {
            alloc.destroy(data);
            return jsException();
        };
        @memcpy(name_copy, qee_name);
        msg_copy = alloc.alloc(u8, msg_slice.len) catch {
            alloc.free(name_copy);
            alloc.destroy(data);
            return jsException();
        };
        @memcpy(msg_copy, msg_slice);
    }

    data.* = DomExceptionData{
        name: name_copy,
        message: msg_copy,
        code: 22,
        has_quota: has_quota,
        quota: quota_val,
        has_requested: has_requested,
        requested: requested_val,
    };

    const obj = JS_NewObjectClass(ctx, g_quota_exceeded_error_class_id);
    if (jsIsUndefined(obj)) {
        unsafe {
            const alloc = std.heap.c_allocator;
            alloc.free(name_copy);
            alloc.free(msg_copy);
            alloc.destroy(data);
        }
        return jsException();
    }
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);
    const tmp_err = JS_NewError(ctx);
    if (!jsIsUndefined(tmp_err)) {
        const stack_val = unsafe { JS_GetPropertyStr(ctx, tmp_err, "stack") };
        if (!jsIsUndefined(stack_val)) {
            unsafe { * = JS_DefinePropertyValueStr(ctx, obj, "stack", stack_val, JS_PROP_C_W_E); }
        } else {
            JS_FreeValue(ctx, stack_val);
        }
        JS_FreeValue(ctx, tmp_err);
    }
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_quota_exceeded_error_get_quota(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_quota_exceeded_error_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*DomExceptionData, @ptrCast(ptr.?)) };
    if (!data.has_quota) return jsNull();
    return jsFloat(data.quota);
}

@c fn qjs_quota_exceeded_error_get_requested(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_quota_exceeded_error_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*DomExceptionData, @ptrCast(ptr.?)) };
    if (!data.has_requested) return jsNull();
    return jsFloat(data.requested);
}
