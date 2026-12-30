// src/js/impl/navigator_impl.cp
// Native CP implementation for Navigator, Screen, ScreenOrientation,
// MediaQueryList, MediaQueryListEvent, and matchMedia.

import { OwnedBytes } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_BOOL,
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
    JS_SetPropertyUint32,
    JS_IsArray,
    JS_SetPropertyStr,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_GetArrayBuffer,
    JS_GetTypedArrayBuffer,
    JS_GetException,
    JS_IsFunction,
    JS_NewPromiseCapability,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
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
    webidlCheckBrand,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlToDouble,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import { getUserActivationClassId } from "./html_element_impl.cp";

pub let g_navigator_class_id: u32 = 0;
pub let g_plugin_array_class_id: u32 = 0;
pub let g_mime_type_array_class_id: u32 = 0;
pub let g_plugin_class_id: u32 = 0;
pub let g_mime_type_class_id: u32 = 0;
pub let g_screenorientation_class_id: u32 = 0;
pub let g_screen_class_id: u32 = 0;
pub let g_mediaquerylist_class_id: u32 = 0;
pub let g_mediaquerylistevent_class_id: u32 = 0;

let g_navigator_brand_sentinel: u8 = 0;

const BEACON_QUOTA_BYTES: usize = 65536;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

// Opaque string slices stored inside QuickJS navigator/media objects and freed by GC finalizers.
fn freeSlice(alloc: std.mem.Allocator, s: []u8) {
    if (s.len > 0) unsafe { alloc.free(s); }
}

fn dupeSlice(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    if (s.len == 0) {
        let empty: [0]u8 = [];
        return empty[0..0];
    }
    const copy = unsafe { alloc.alloc(u8, s.len) } catch return null;
    @memcpy(copy, s);
    return copy;
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn makeRejectedPromise(ctx: *JSContext, err_val: JSValue): JSValue {
    let funcs: [2]JSValue = [jsUndefined(), jsUndefined()];
    const promise = JS_NewPromiseCapability(ctx, unsafe { @ptrCast(&funcs[0]) });
    if (jsIsException(promise)) {
        JS_FreeValue(ctx, err_val);
        return promise;
    }
    let args: [1]JSValue = [err_val];
    const r = JS_Call(ctx, funcs[1], jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
    JS_FreeValue(ctx, err_val);
    JS_FreeValue(ctx, funcs[0]);
    JS_FreeValue(ctx, funcs[1]);
    return promise;
}

fn rejectTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    * = webidlThrowTypeError(ctx, msg);
    const ex = JS_GetException(ctx);
    return makeRejectedPromise(ctx, ex);
}

fn rejectDOMException(ctx: *JSContext, msg: []const u8, dom_name: []const u8): JSValue {
    * = webidlThrowDOMException(ctx, msg, dom_name);
    const ex = JS_GetException(ctx);
    return makeRejectedPromise(ctx, ex);
}

fn isAsciiSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C || c == 0x0B;
}

fn asciiToLower(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && isAsciiSpace(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && isAsciiSpace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn eqlLowerAscii(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (asciiToLower(a[i]) != asciiToLower(b[i])) return false;
    }
    return true;
}

fn containsLowerSubstr(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    while (i <= haystack.len - needle.len) : (i += 1) {
        if (eqlLowerAscii(haystack[i..(i + needle.len)], needle)) return true;
    }
    return false;
}

fn parseFloatSimple(s: []const u8): f64? {
    if (s.len == 0) return null;
    let seen_digit = false;
    let seen_dot = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c >= '0' && c <= '9') {
            seen_digit = true;
        } else if (c == '.' && !seen_dot) {
            seen_dot = true;
        } else {
            return null;
        }
    }
    if (!seen_digit) return null;
    const val = std.fmt.parseFloat(f64, s) catch return null;
    if (std.math.isNan(val)) return null;
    return val;
}

// ---------------------------------------------------------------------------
// 1. Navigator
// ---------------------------------------------------------------------------

struct NavigatorData {
    user_activation: JSValue,
    plugins: JSValue,
    mime_types: JSValue,
}

@c fn qjs_navigator_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_navigator_class_id)) {
        const data = unsafe { @as(*NavigatorData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.user_activation);
        JS_FreeValueRT(rt, data.plugins);
        JS_FreeValueRT(rt, data.mime_types);
        // QuickJS opaque objects freed in GC finalizers.
        unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_navigator_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_navigator_class_id)) {
        const data = unsafe { @as(*NavigatorData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.user_activation, mark_func);
        JS_MarkValue(rt, data.plugins, mark_func);
        JS_MarkValue(rt, data.mime_types, mark_func);
    }
}

@c fn qjs_navigator_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_navigator_get_oscpu(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "Linux x86_64");
}

@c fn qjs_navigator_taint_enabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return jsBool(false);
}

@c fn qjs_navigator_java_enabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return jsBool(false);
}

@c fn qjs_navigator_get_user_activation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_navigator_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*NavigatorData, @ptrCast(ptr.?)) };
    if (jsIsUndefined(data.user_activation)) {
        const ua_cid = getUserActivationClassId();
        if (ua_cid != 0) {
            const ua = JS_NewObjectClass(ctx, ua_cid);
            if (jsIsException(ua)) return jsException();
            * = unsafe { JS_SetOpaque(ua, @ptrCast(&g_navigator_brand_sentinel)) };
            data.user_activation = ua;
        } else {
            const global = JS_GetGlobalObject(ctx);
            const ua_ctor = unsafe { JS_GetPropertyStr(ctx, global, "UserActivation") };
            const ua_proto = unsafe { JS_GetPropertyStr(ctx, ua_ctor, "prototype") };
            const ua = JS_NewObject(ctx);
            if (!jsIsUndefined(ua_proto) && !jsIsException(ua_proto) && ua_proto.tag == JS_TAG_OBJECT) {
                * = JS_SetPrototype(ctx, ua, ua_proto);
            }
            JS_FreeValue(ctx, ua_proto);
            JS_FreeValue(ctx, ua_ctor);
            JS_FreeValue(ctx, global);
            data.user_activation = ua;
        }
    }
    return JS_DupValue(ctx, data.user_activation);
}

@c fn qjs_navigator_get_plugins(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_navigator_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*NavigatorData, @ptrCast(ptr.?)) };
    if (jsIsUndefined(data.plugins)) {
        const pa = JS_NewObjectClass(ctx, g_plugin_array_class_id);
        if (jsIsException(pa)) return jsException();
        * = unsafe { JS_SetOpaque(pa, @ptrCast(&g_navigator_brand_sentinel)) };
        data.plugins = pa;
    }
    return JS_DupValue(ctx, data.plugins);
}

@c fn qjs_navigator_get_mime_types(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_navigator_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*NavigatorData, @ptrCast(ptr.?)) };
    if (jsIsUndefined(data.mime_types)) {
        const ma = JS_NewObjectClass(ctx, g_mime_type_array_class_id);
        if (jsIsException(ma)) return jsException();
        * = unsafe { JS_SetOpaque(ma, @ptrCast(&g_navigator_brand_sentinel)) };
        data.mime_types = ma;
    }
    return JS_DupValue(ctx, data.mime_types);
}

@c fn qjs_plugin_array_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_plugin_array_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_array_class_id) == null) return jsException();
    return jsInt(0);
}

@c fn qjs_plugin_array_refresh(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_array_class_id) == null) return jsException();
    return jsUndefined();
}

@c fn qjs_plugin_array_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_array_class_id) == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'item' on 'PluginArray': 1 argument required, but only 0 present.");
    }
    return jsNull();
}

@c fn qjs_plugin_array_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_array_class_id) == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'namedItem' on 'PluginArray': 1 argument required, but only 0 present.");
    }
    return jsNull();
}

@c fn qjs_mime_type_array_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_mime_type_array_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_mime_type_array_class_id) == null) return jsException();
    return jsInt(0);
}

@c fn qjs_mime_type_array_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_mime_type_array_class_id) == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'item' on 'MimeTypeArray': 1 argument required, but only 0 present.");
    }
    return jsNull();
}

@c fn qjs_mime_type_array_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_mime_type_array_class_id) == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'namedItem' on 'MimeTypeArray': 1 argument required, but only 0 present.");
    }
    return jsNull();
}

@c fn qjs_plugin_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_plugin_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_class_id) == null) return jsException();
    return newJsStr(ctx, "");
}

@c fn qjs_plugin_get_description(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_class_id) == null) return jsException();
    return newJsStr(ctx, "");
}

@c fn qjs_plugin_get_filename(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_class_id) == null) return jsException();
    return newJsStr(ctx, "");
}

@c fn qjs_plugin_get_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_class_id) == null) return jsException();
    return jsInt(0);
}

@c fn qjs_plugin_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_class_id) == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'item' on 'Plugin': 1 argument required, but only 0 present.");
    }
    return jsNull();
}

@c fn qjs_plugin_named_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_plugin_class_id) == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'namedItem' on 'Plugin': 1 argument required, but only 0 present.");
    }
    return jsNull();
}

@c fn qjs_mime_type_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_mime_type_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_mime_type_class_id) == null) return jsException();
    return newJsStr(ctx, "");
}

@c fn qjs_mime_type_get_description(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_mime_type_class_id) == null) return jsException();
    return newJsStr(ctx, "");
}

@c fn qjs_mime_type_get_suffixes(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_mime_type_class_id) == null) return jsException();
    return newJsStr(ctx, "");
}

@c fn qjs_mime_type_get_enabled_plugin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_mime_type_class_id) == null) return jsException();
    return jsNull();
}

@c fn qjs_navigator_get_user_agent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36");
}

@c fn qjs_navigator_get_app_version(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/136.0.0.0 Safari/537.36");
}

@c fn qjs_navigator_get_platform(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "Linux x86_64");
}

@c fn qjs_navigator_get_app_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "Netscape");
}

@c fn qjs_navigator_get_app_code_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "Mozilla");
}

@c fn qjs_navigator_get_product(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "Gecko");
}

@c fn qjs_navigator_get_product_sub(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "20030107");
}

@c fn qjs_uad_get_high_entropy_values(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const res = JS_NewObject(ctx);
    if (jsIsException(res)) return res;

    const brands = JS_NewArray(ctx);
    const b0 = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, b0, "brand", newJsStr(ctx, "Chromium"));
        * = JS_SetPropertyStr(ctx, b0, "version", newJsStr(ctx, "136"));
        * = JS_SetPropertyUint32(ctx, brands, 0, b0);
    }
    const b1 = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, b1, "brand", newJsStr(ctx, "Not.A/Brand"));
        * = JS_SetPropertyStr(ctx, b1, "version", newJsStr(ctx, "99"));
        * = JS_SetPropertyUint32(ctx, brands, 1, b1);
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, res, "brands", brands);
        * = JS_SetPropertyStr(ctx, res, "mobile", jsBool(false));
        * = JS_SetPropertyStr(ctx, res, "platform", newJsStr(ctx, "Linux"));
    }

    if (argc >= 1 && JS_IsArray(unsafe { argv[0] })) {
        const hints = unsafe { argv[0] };
        const len_v = unsafe { JS_GetPropertyStr(ctx, hints, "length") };
        let hlen: i32 = 0;
        * = JS_ToInt32(ctx, &hlen, len_v);
        JS_FreeValue(ctx, len_v);
        let hi: i32 = 0;
        while (hi < hlen && hi < 32) : (hi += 1) {
            const hv = unsafe { JS_GetPropertyUint32(ctx, hints, @as(u32, @intCast(hi))) };
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx, &slen, hv, 0);
            JS_FreeValue(ctx, hv);
            if (sptr != null) {
                const hs = unsafe { sptr.?[0..slen] };
                if (std.mem.eql(u8, hs, "architecture")) {
                    unsafe { * = JS_SetPropertyStr(ctx, res, "architecture", newJsStr(ctx, "x86")); }
                } else if (std.mem.eql(u8, hs, "bitness")) {
                    unsafe { * = JS_SetPropertyStr(ctx, res, "bitness", newJsStr(ctx, "64")); }
                } else if (std.mem.eql(u8, hs, "platformVersion")) {
                    unsafe { * = JS_SetPropertyStr(ctx, res, "platformVersion", newJsStr(ctx, "6.8.0")); }
                } else if (std.mem.eql(u8, hs, "uaFullVersion")) {
                    unsafe { * = JS_SetPropertyStr(ctx, res, "uaFullVersion", newJsStr(ctx, "136.0.0.0")); }
                } else if (std.mem.eql(u8, hs, "model")) {
                    unsafe { * = JS_SetPropertyStr(ctx, res, "model", newJsStr(ctx, "")); }
                } else if (std.mem.eql(u8, hs, "wow64")) {
                    unsafe { * = JS_SetPropertyStr(ctx, res, "wow64", jsBool(false)); }
                } else if (std.mem.eql(u8, hs, "formFactors")) {
                    const ff = JS_NewArray(ctx);
                    unsafe {
                        * = JS_SetPropertyUint32(ctx, ff, 0, newJsStr(ctx, "Desktop"));
                        * = JS_SetPropertyStr(ctx, res, "formFactors", ff);
                    }
                } else if (std.mem.eql(u8, hs, "fullVersionList")) {
                    const fvl = JS_NewArray(ctx);
                    const f0 = JS_NewObject(ctx);
                    const f1 = JS_NewObject(ctx);
                    unsafe {
                        * = JS_SetPropertyStr(ctx, f0, "brand", newJsStr(ctx, "Chromium"));
                        * = JS_SetPropertyStr(ctx, f0, "version", newJsStr(ctx, "136.0.0.0"));
                        * = JS_SetPropertyUint32(ctx, fvl, 0, f0);
                        * = JS_SetPropertyStr(ctx, f1, "brand", newJsStr(ctx, "Not.A/Brand"));
                        * = JS_SetPropertyStr(ctx, f1, "version", newJsStr(ctx, "99.0.0.0"));
                        * = JS_SetPropertyUint32(ctx, fvl, 1, f1);
                        * = JS_SetPropertyStr(ctx, res, "fullVersionList", fvl);
                    }
                }
                JS_FreeCString(ctx, sptr);
            }
        }
    }

    const prom_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Promise") };
    defer JS_FreeValue(ctx, prom_ctor);
    if (prom_ctor.tag == JS_TAG_OBJECT) {
        const res_fn = unsafe { JS_GetPropertyStr(ctx, prom_ctor, "resolve") };
        defer JS_FreeValue(ctx, res_fn);
        if (JS_IsFunction(ctx, res_fn)) {
            let pargs: [1]JSValue = [res];
            const p = unsafe { JS_Call(ctx, res_fn, prom_ctor, 1, @ptrCast(&pargs[0])) };
            JS_FreeValue(ctx, res);
            return p;
        }
    }
    return res;
}

@c fn qjs_uad_to_json(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    const obj = JS_NewObject(ctx);
    const brands = JS_NewArray(ctx);
    const b0 = JS_NewObject(ctx);
    const b1 = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, b0, "brand", newJsStr(ctx, "Chromium"));
        * = JS_SetPropertyStr(ctx, b0, "version", newJsStr(ctx, "136"));
        * = JS_SetPropertyUint32(ctx, brands, 0, b0);
        * = JS_SetPropertyStr(ctx, b1, "brand", newJsStr(ctx, "Not.A/Brand"));
        * = JS_SetPropertyStr(ctx, b1, "version", newJsStr(ctx, "99"));
        * = JS_SetPropertyUint32(ctx, brands, 1, b1);
        * = JS_SetPropertyStr(ctx, obj, "brands", brands);
        * = JS_SetPropertyStr(ctx, obj, "mobile", jsBool(false));
        * = JS_SetPropertyStr(ctx, obj, "platform", newJsStr(ctx, "Linux"));
    }
    return obj;
}

@c fn qjs_navigator_get_user_agent_data(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    const cached = unsafe { JS_GetPropertyStr(ctx, this_val, "__capsurf_ua_data") };
    if (!jsIsException(cached) && cached.tag == JS_TAG_OBJECT && !jsIsNull(cached)) {
        return cached;
    }
    if (jsIsException(cached)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
    } else {
        JS_FreeValue(ctx, cached);
    }
    const uad = JS_NewObject(ctx);
    const brands = JS_NewArray(ctx);
    const b0 = JS_NewObject(ctx);
    const b1 = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, b0, "brand", newJsStr(ctx, "Chromium"));
        * = JS_SetPropertyStr(ctx, b0, "version", newJsStr(ctx, "136"));
        * = JS_SetPropertyUint32(ctx, brands, 0, b0);
        * = JS_SetPropertyStr(ctx, b1, "brand", newJsStr(ctx, "Not.A/Brand"));
        * = JS_SetPropertyStr(ctx, b1, "version", newJsStr(ctx, "99"));
        * = JS_SetPropertyUint32(ctx, brands, 1, b1);
        * = JS_SetPropertyStr(ctx, uad, "brands", brands);
        * = JS_SetPropertyStr(ctx, uad, "mobile", jsBool(false));
        * = JS_SetPropertyStr(ctx, uad, "platform", newJsStr(ctx, "Linux"));
    }
    webidlDefineMethod(ctx, uad, "getHighEntropyValues", qjs_uad_get_high_entropy_values, 1);
    webidlDefineMethod(ctx, uad, "toJSON", qjs_uad_to_json, 0);
    webidlDefineToStringTag(ctx, uad, "NavigatorUAData");
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, this_val, "__capsurf_ua_data", JS_DupValue(ctx, uad), 0x03);
    }
    return uad;
}

@c fn qjs_navigator_get_vendor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "Google Inc.");
}

@c fn qjs_navigator_get_vendor_sub(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "");
}

@c fn qjs_navigator_get_language(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return newJsStr(ctx, "en-US");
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
    const frozen = JS_Call(ctx, freeze_fn, obj_ctor, 1, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, arr);
    return frozen;
}

@c fn qjs_navigator_get_languages(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    const arr = JS_NewArray(ctx);
    if (jsIsException(arr)) return jsException();
    unsafe {
        * = JS_DefinePropertyValueStr(ctx, arr, "0", newJsStr(ctx, "en-US"), JS_PROP_C_W_E);
        * = JS_DefinePropertyValueStr(ctx, arr, "1", newJsStr(ctx, "en"), JS_PROP_C_W_E);
    }
    return freezeArray(ctx, arr);
}

@c fn qjs_navigator_get_online(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return jsBool(true);
}

@c fn qjs_navigator_get_cookie_enabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return jsBool(true);
}

@c fn qjs_navigator_get_hardware_concurrency(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return jsInt(8);
}

@c fn qjs_navigator_get_device_memory(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return jsInt(8);
}

@c fn qjs_navigator_get_max_touch_points(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return jsInt(0);
}

@c fn qjs_navigator_get_webdriver(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return jsBool(true);
}

@c fn qjs_navigator_get_pdf_viewer_enabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    return jsBool(true);
}

@c fn qjs_beacon_release_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    let byte_len: f64 = 0.0;
    const d_val = unsafe { func_data[0] };
    * = webidlToDouble(ctx, d_val, &byte_len);

    const cur_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes") };
    let cur: f64 = 0.0;
    if (!jsIsUndefined(cur_val) && !jsIsNull(cur_val) && !jsIsException(cur_val)) {
        * = webidlToDouble(ctx, cur_val, &cur);
    }
    JS_FreeValue(ctx, cur_val);
    let next_val = cur - byte_len;
    if (next_val < 0.0) next_val = 0.0;
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes", jsFloat(next_val)); }
    return jsUndefined();
}

fn getBeaconDataByteLength(ctx: *JSContext, data: JSValue): usize {
    if (jsIsUndefined(data) || jsIsNull(data)) return 0;
    if (data.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const p = JS_ToCStringLen2(ctx, &len, data, 0);
        if (p != null) {
            JS_FreeCString(ctx, p);
            return len;
        }
        return 0;
    }
    if (data.tag == JS_TAG_OBJECT) {
        let ab_len: usize = 0;
        if (JS_GetArrayBuffer(ctx, &ab_len, data) != null) {
            return ab_len;
        }
        let byte_offset: usize = 0;
        let byte_length: usize = 0;
        let bytes_per_elem: usize = 0;
        const buf = JS_GetTypedArrayBuffer(ctx, data, &byte_offset, &byte_length, &bytes_per_elem);
        if (!jsIsException(buf)) {
            JS_FreeValue(ctx, buf);
            return byte_length;
        }
        clearPendingException(ctx);

        const bl_prop = unsafe { JS_GetPropertyStr(ctx, data, "byteLength") };
        if (!jsIsUndefined(bl_prop) && !jsIsNull(bl_prop) && !jsIsException(bl_prop)) {
            let d: f64 = 0.0;
            if (webidlToDouble(ctx, bl_prop, &d) && d >= 0.0) {
                JS_FreeValue(ctx, bl_prop);
                return @as(usize, @intFromFloat(d));
            }
        }
        JS_FreeValue(ctx, bl_prop);

        const len_prop = unsafe { JS_GetPropertyStr(ctx, data, "length") };
        if (!jsIsUndefined(len_prop) && !jsIsNull(len_prop) && !jsIsException(len_prop)) {
            let d: f64 = 0.0;
            if (webidlToDouble(ctx, len_prop, &d) && d >= 0.0) {
                JS_FreeValue(ctx, len_prop);
                return @as(usize, @intFromFloat(d));
            }
        }
        JS_FreeValue(ctx, len_prop);
    }
    let str_len: usize = 0;
    const sp = JS_ToCStringLen2(ctx, &str_len, data, 0);
    if (sp != null) {
        JS_FreeCString(ctx, sp);
        return str_len;
    }
    clearPendingException(ctx);
    return 0;
}

@c fn qjs_navigator_register_protocol_handler(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'registerProtocolHandler' on 'Navigator': 2 arguments required, but fewer present.");
    }
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (sptr == null) return jsException();
    JS_FreeCString(ctx, sptr);
    let ulen: usize = 0;
    const uptr = JS_ToCStringLen2(ctx, &ulen, unsafe { argv[1] }, 0);
    if (uptr == null) return jsException();
    JS_FreeCString(ctx, uptr);
    return jsUndefined();
}

@c fn qjs_navigator_unregister_protocol_handler(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    if (argc < 2) {
        return webidlThrowTypeError(ctx, "Failed to execute 'unregisterProtocolHandler' on 'Navigator': 2 arguments required, but fewer present.");
    }
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, unsafe { argv[0] }, 0);
    if (sptr == null) return jsException();
    JS_FreeCString(ctx, sptr);
    let ulen: usize = 0;
    const uptr = JS_ToCStringLen2(ctx, &ulen, unsafe { argv[1] }, 0);
    if (uptr == null) return jsException();
    JS_FreeCString(ctx, uptr);
    return jsUndefined();
}

@c fn qjs_navigator_send_beacon(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_navigator_class_id) == null) return jsException();
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'sendBeacon' on 'Navigator': 1 argument required, but only 0 present.");
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    // Resolve base URL: document.URL || location.href || "about:blank"
    let base_val = jsUndefined();
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (doc.tag == JS_TAG_OBJECT) {
        const doc_url = unsafe { JS_GetPropertyStr(ctx, doc, "URL") };
        if (!jsIsUndefined(doc_url) && !jsIsNull(doc_url) && !jsIsException(doc_url) && jsToBool(ctx, doc_url)) {
            base_val = doc_url;
        } else {
            JS_FreeValue(ctx, doc_url);
        }
    }
    JS_FreeValue(ctx, doc);
    if (jsIsUndefined(base_val)) {
        const loc = unsafe { JS_GetPropertyStr(ctx, global, "location") };
        if (loc.tag == JS_TAG_OBJECT) {
            const loc_href = unsafe { JS_GetPropertyStr(ctx, loc, "href") };
            if (!jsIsUndefined(loc_href) && !jsIsNull(loc_href) && !jsIsException(loc_href) && jsToBool(ctx, loc_href)) {
                base_val = loc_href;
            } else {
                JS_FreeValue(ctx, loc_href);
            }
        }
        JS_FreeValue(ctx, loc);
    }
    if (jsIsUndefined(base_val)) {
        base_val = newJsStr(ctx, "about:blank");
    }
    defer JS_FreeValue(ctx, base_val);

    // Resolve URL via global URL constructor
    let full_url = jsUndefined();
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, global, "URL") };
    if (JS_IsFunction(ctx, url_ctor)) {
        let ulen: usize = 0;
        const uptr = JS_ToCStringLen2(ctx, &ulen, unsafe { argv[0] }, 0);
        if (uptr == null) {
            JS_FreeValue(ctx, url_ctor);
            return jsException();
        }
        const url_str_val = unsafe { JS_NewStringLen(ctx, uptr, ulen) };
        JS_FreeCString(ctx, uptr);
        let u_args: [2]JSValue = [url_str_val, base_val];
        const url_obj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&u_args)) };
        JS_FreeValue(ctx, url_str_val);
        JS_FreeValue(ctx, url_ctor);
        if (jsIsException(url_obj)) return jsException();
        full_url = unsafe { JS_GetPropertyStr(ctx, url_obj, "href") };
        JS_FreeValue(ctx, url_obj);
        if (jsIsException(full_url)) return jsException();
    } else {
        JS_FreeValue(ctx, url_ctor);
        full_url = JS_DupValue(ctx, unsafe { argv[0] });
    }
    defer JS_FreeValue(ctx, full_url);

    const data_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const byte_len = getBeaconDataByteLength(ctx, data_arg);

    const cur_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes") };
    let cur_in_flight: usize = 0;
    if (!jsIsUndefined(cur_val) && !jsIsNull(cur_val) && !jsIsException(cur_val)) {
        let d: f64 = 0.0;
        if (webidlToDouble(ctx, cur_val, &d) && d > 0.0) {
            cur_in_flight = @as(usize, @intFromFloat(d));
        }
    }
    JS_FreeValue(ctx, cur_val);

    if (cur_in_flight + byte_len > BEACON_QUOTA_BYTES) {
        return jsBool(false);
    }

    const new_in_flight = cur_in_flight + byte_len;
    unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes", jsFloat(@as(f64, @floatFromInt(new_in_flight)))); }

    // Schedule release via queueMicrotask or setTimeout
    let data_arr: [1]JSValue = [jsFloat(@as(f64, @floatFromInt(byte_len)))];
    const rel_fn = unsafe { JS_NewCFunctionData2(ctx, qjs_beacon_release_cb, "beaconRelease", 0, 0, 1, @ptrCast(&data_arr[0])) };
    let scheduled = false;
    const qm_fn = unsafe { JS_GetPropertyStr(ctx, global, "queueMicrotask") };
    if (JS_IsFunction(ctx, qm_fn)) {
        let q_args: [1]JSValue = [rel_fn];
        const qr = unsafe { JS_Call(ctx, qm_fn, jsUndefined(), 1, @ptrCast(&q_args[0])) };
        if (!jsIsException(qr)) {
            JS_FreeValue(ctx, qr);
            scheduled = true;
        } else {
            clearPendingException(ctx);
        }
    }
    JS_FreeValue(ctx, qm_fn);

    if (!scheduled) {
        const st_fn = unsafe { JS_GetPropertyStr(ctx, global, "setTimeout") };
        if (JS_IsFunction(ctx, st_fn)) {
            let s_args: [2]JSValue = [rel_fn, jsInt(0)];
            const sr = unsafe { JS_Call(ctx, st_fn, jsUndefined(), 2, @ptrCast(&s_args[0])) };
            if (!jsIsException(sr)) {
                JS_FreeValue(ctx, sr);
                scheduled = true;
            } else {
                clearPendingException(ctx);
            }
        }
        JS_FreeValue(ctx, st_fn);
    }
    if (!scheduled) {
        unsafe { * = JS_SetPropertyStr(ctx, global, "__capsurf_inFlightBeaconBytes", jsFloat(@as(f64, @floatFromInt(cur_in_flight)))); }
    }
    JS_FreeValue(ctx, rel_fn);

    // Record fetch if native hook exists
    const rec_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_native_record_fetch") };
    if (JS_IsFunction(ctx, rec_fn)) {
        const ct_val = newJsStr(ctx, "text/plain");
        const m_val = newJsStr(ctx, "POST");
        const body_val = if (argc >= 2) unsafe { argv[1] } else jsNull();
        let r_args: [4]JSValue = [full_url, ct_val, m_val, body_val];
        const rr = unsafe { JS_Call(ctx, rec_fn, jsUndefined(), 4, @ptrCast(&r_args[0])) };
        if (jsIsException(rr)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, rr);
        }
        JS_FreeValue(ctx, ct_val);
        JS_FreeValue(ctx, m_val);
    }
    JS_FreeValue(ctx, rec_fn);

    return jsBool(true);
}

// ---------------------------------------------------------------------------
// 2. ScreenOrientation & Screen
// ---------------------------------------------------------------------------

struct ScreenOrientationData {
    onchange: JSValue,
}

@c fn qjs_screenorientation_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_screenorientation_class_id)) {
        const data = unsafe { @as(*ScreenOrientationData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.onchange);
        // QuickJS opaque objects freed in GC finalizers.
    unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_screenorientation_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_screenorientation_class_id)) {
        const data = unsafe { @as(*ScreenOrientationData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.onchange, mark_func);
    }
}

@c fn qjs_screenorientation_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_screenorientation_get_angle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_screenorientation_class_id) == null) return jsException();
    return jsInt(0);
}

@c fn qjs_screenorientation_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_screenorientation_class_id) == null) return jsException();
    return newJsStr(ctx, "landscape-primary");
}

@c fn qjs_screenorientation_get_onchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_screenorientation_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ScreenOrientationData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.onchange);
}

@c fn qjs_screenorientation_set_onchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    const ptr = webidlCheckBrand(ctx, this_val, g_screenorientation_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ScreenOrientationData, @ptrCast(ptr.?)) };
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    JS_FreeValue(ctx, data.onchange);
    if (JS_IsFunction(ctx, v)) {
        data.onchange = JS_DupValue(ctx, v);
    } else {
        data.onchange = jsNull();
    }
    return jsUndefined();
}

fn isValidOrientation(s: []const u8): bool {
    if (std.mem.eql(u8, s, "any")) return true;
    if (std.mem.eql(u8, s, "natural")) return true;
    if (std.mem.eql(u8, s, "landscape")) return true;
    if (std.mem.eql(u8, s, "portrait")) return true;
    if (std.mem.eql(u8, s, "portrait-primary")) return true;
    if (std.mem.eql(u8, s, "portrait-secondary")) return true;
    if (std.mem.eql(u8, s, "landscape-primary")) return true;
    if (std.mem.eql(u8, s, "landscape-secondary")) return true;
    return false;
}

@c fn qjs_screenorientation_lock(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (JS_GetOpaque(this_val, g_screenorientation_class_id) == null) {
        return rejectTypeError(ctx, "Illegal invocation");
    }
    if (argc < 1) {
        return rejectTypeError(ctx, "Failed to execute 'lock' on 'ScreenOrientation': invalid orientation.");
    }
    const arg0 = unsafe { argv[0] };
    if (arg0.tag != JS_TAG_STRING) {
        return rejectTypeError(ctx, "Failed to execute 'lock' on 'ScreenOrientation': invalid orientation.");
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, arg0, 0);
    if (ptr == null) {
        clearPendingException(ctx);
        return rejectTypeError(ctx, "Failed to execute 'lock' on 'ScreenOrientation': invalid orientation.");
    }
    const orient = unsafe { ptr.?[0..len] };
    const valid = isValidOrientation(orient);
    JS_FreeCString(ctx, ptr);
    if (!valid) {
        return rejectTypeError(ctx, "Failed to execute 'lock' on 'ScreenOrientation': invalid orientation.");
    }
    return rejectDOMException(ctx, "screen.orientation.lock() is not available on this device.", "NotSupportedError");
}

@c fn qjs_screenorientation_unlock(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_screenorientation_class_id) == null) return jsException();
    return jsUndefined();
}

struct ScreenData {
    orientation: JSValue,
}

@c fn qjs_screen_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_screen_class_id)) {
        const data = unsafe { @as(*ScreenData, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, data.orientation);
        // QuickJS opaque objects freed in GC finalizers.
    unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_screen_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_screen_class_id)) {
        const data = unsafe { @as(*ScreenData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.orientation, mark_func);
    }
}

@c fn qjs_screen_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_screen_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_screen_class_id) == null) return jsException();
    return jsInt(1920);
}

@c fn qjs_screen_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_screen_class_id) == null) return jsException();
    return jsInt(1080);
}

@c fn qjs_screen_get_avail_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_screen_class_id) == null) return jsException();
    return jsInt(1920);
}

@c fn qjs_screen_get_avail_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_screen_class_id) == null) return jsException();
    return jsInt(1080);
}

@c fn qjs_screen_get_color_depth(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_screen_class_id) == null) return jsException();
    return jsInt(24);
}

@c fn qjs_screen_get_pixel_depth(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (webidlCheckBrand(ctx, this_val, g_screen_class_id) == null) return jsException();
    return jsInt(24);
}

@c fn qjs_screen_get_orientation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_screen_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*ScreenData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.orientation);
}

// ---------------------------------------------------------------------------
// 3. MediaQueryListEvent (inherits Event.prototype)
// ---------------------------------------------------------------------------

struct MediaQueryListEventData {
    media: []u8,
    matches: bool,
}

@c fn qjs_mediaquerylistevent_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (ptr := JS_GetOpaque(val, g_mediaquerylistevent_class_id)) {
        const data = unsafe { @as(*MediaQueryListEventData, @ptrCast(ptr)) };
        freeSlice(std.heap.c_allocator, data.media);
        // QuickJS opaque objects freed in GC finalizers.
    unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_mediaquerylistevent_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'MediaQueryListEvent': Please use the 'new' operator.");
    }
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to construct 'MediaQueryListEvent': 1 argument required, but only 0 present.");
    }

    const obj = JS_NewObjectClass(ctx, g_mediaquerylistevent_class_id);
    if (jsIsUndefined(obj) || jsIsException(obj)) return jsException();
    const nt_proto = unsafe { JS_GetPropertyStr(ctx, new_target, "prototype") };
    if (!jsIsUndefined(nt_proto) && !jsIsException(nt_proto)) {
        * = JS_SetPrototype(ctx, obj, nt_proto);
    }
    JS_FreeValue(ctx, nt_proto);

    // Call Event constructor on obj
    const global = JS_GetGlobalObject(ctx);
    const event_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Event") };
    JS_FreeValue(ctx, global);
    if (!jsIsUndefined(event_ctor) && !jsIsException(event_ctor)) {
        const res = JS_Call(ctx, event_ctor, obj, argc, argv);
        if (jsIsException(res)) {
            JS_FreeValue(ctx, event_ctor);
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        JS_FreeValue(ctx, res);
    }
    JS_FreeValue(ctx, event_ctor);

    const alloc = std.heap.c_allocator;
    let media_slice: []u8 = [];
    let matches = false;

    if (argc >= 2 && unsafe { argv[1] }.tag == JS_TAG_OBJECT) {
        const init = unsafe { argv[1] };
        const m_val = unsafe { JS_GetPropertyStr(ctx, init, "media") };
        if (jsIsException(m_val)) {
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        if (!jsIsUndefined(m_val)) {
            let mlen: usize = 0;
            const mptr = JS_ToCStringLen2(ctx, &mlen, m_val, 0);
            if (mptr == null) {
                JS_FreeValue(ctx, m_val);
                JS_FreeValue(ctx, obj);
                return jsException();
            }
            const duped = dupeSlice(alloc, unsafe { mptr.?[0..mlen] });
            JS_FreeCString(ctx, mptr);
            if (duped == null) {
                JS_FreeValue(ctx, m_val);
                JS_FreeValue(ctx, obj);
                return jsException();
            }
            media_slice = duped.?;
        }
        JS_FreeValue(ctx, m_val);

        const mt_val = unsafe { JS_GetPropertyStr(ctx, init, "matches") };
        if (jsIsException(mt_val)) {
            freeSlice(alloc, media_slice);
            JS_FreeValue(ctx, obj);
            return jsException();
        }
        matches = jsToBool(ctx, mt_val);
        JS_FreeValue(ctx, mt_val);
    }

    // QuickJS opaque object freed in qjs_mql_event_finalizer.
    let data = unsafe { alloc.create(MediaQueryListEventData) } catch {
        freeSlice(alloc, media_slice);
        JS_FreeValue(ctx, obj);
        return jsException();
    };
    data.* = MediaQueryListEventData{
        media: media_slice,
        matches: matches,
    };
    * = unsafe { JS_SetOpaque(obj, @ptrCast(data)) };
    return obj;
}

@c fn qjs_mediaquerylistevent_get_media(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mediaquerylistevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MediaQueryListEventData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.media);
}

@c fn qjs_mediaquerylistevent_get_matches(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mediaquerylistevent_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MediaQueryListEventData, @ptrCast(ptr.?)) };
    return jsBool(data.matches);
}

// ---------------------------------------------------------------------------
// 4. MediaQueryList & matchMedia & evaluateMediaFeature
// ---------------------------------------------------------------------------

struct MediaQueryListData {
    media: []u8,
    matches: bool,
    onchange: JSValue,
}

@c fn qjs_mediaquerylist_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_mediaquerylist_class_id)) {
        const data = unsafe { @as(*MediaQueryListData, @ptrCast(ptr)) };
        freeSlice(std.heap.c_allocator, data.media);
        JS_FreeValueRT(rt, data.onchange);
        // QuickJS opaque objects freed in GC finalizers.
    unsafe { std.heap.c_allocator.destroy(data); }
    }
}

@c fn qjs_mediaquerylist_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_mediaquerylist_class_id)) {
        const data = unsafe { @as(*MediaQueryListData, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.onchange, mark_func);
    }
}

@c fn qjs_mediaquerylist_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

@c fn qjs_mediaquerylist_get_media(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mediaquerylist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MediaQueryListData, @ptrCast(ptr.?)) };
    return newJsStr(ctx, data.media);
}

@c fn qjs_mediaquerylist_get_matches(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mediaquerylist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MediaQueryListData, @ptrCast(ptr.?)) };
    return jsBool(data.matches);
}

@c fn qjs_mediaquerylist_get_onchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const ptr = webidlCheckBrand(ctx, this_val, g_mediaquerylist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MediaQueryListData, @ptrCast(ptr.?)) };
    return JS_DupValue(ctx, data.onchange);
}

@c fn qjs_mediaquerylist_set_onchange(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const ptr = webidlCheckBrand(ctx, this_val, g_mediaquerylist_class_id);
    if (ptr == null) return jsException();
    const data = unsafe { @as(*MediaQueryListData, @ptrCast(ptr.?)) };
    const v = if (argc >= 1) unsafe { argv[0] } else jsNull();
    JS_FreeValue(ctx, data.onchange);
    if (JS_IsFunction(ctx, v)) {
        data.onchange = JS_DupValue(ctx, v);
    } else {
        data.onchange = jsNull();
    }
    return jsUndefined();
}

@c fn qjs_mediaquerylist_add_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_mediaquerylist_class_id) == null) return jsException();
    if (argc < 1) return jsUndefined();
    const fn_val = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const add_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "addEventListener") };
    defer JS_FreeValue(ctx, add_fn);
    if (JS_IsFunction(ctx, add_fn)) {
        const ch_str = newJsStr(ctx, "change");
        let args: [2]JSValue = [ch_str, fn_val];
        const r = unsafe { JS_Call(ctx, add_fn, this_val, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, ch_str);
        if (jsIsException(r)) return jsException();
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_mediaquerylist_remove_listener(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (webidlCheckBrand(ctx, this_val, g_mediaquerylist_class_id) == null) return jsException();
    if (argc < 1) return jsUndefined();
    const fn_val = unsafe { argv[0] };
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const rem_fn = unsafe { JS_GetPropertyStr(ctx, this_val, "removeEventListener") };
    defer JS_FreeValue(ctx, rem_fn);
    if (JS_IsFunction(ctx, rem_fn)) {
        const ch_str = newJsStr(ctx, "change");
        let args: [2]JSValue = [ch_str, fn_val];
        const r = unsafe { JS_Call(ctx, rem_fn, this_val, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, ch_str);
        if (jsIsException(r)) return jsException();
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

fn parseLengthPxWithVp(val: []const u8, w: f64, h: f64): f64? {
    const t = trimAscii(val);
    if (t.len == 0) return null;
    let num_end: usize = 0;
    while (num_end < t.len && ((t[num_end] >= '0' && t[num_end] <= '9') || t[num_end] == '.')) : (num_end += 1) {}
    if (num_end == 0) return null;
    const num_opt = parseFloatSimple(t[0..num_end]);
    if (num_opt == null) return null;
    const num = num_opt.?;
    let rest = trimAscii(t[num_end..]);
    if (rest.len == 0 || eqlLowerAscii(rest, "px")) {
        return num;
    }
    if (eqlLowerAscii(rest, "em") || eqlLowerAscii(rest, "rem")) {
        return num * 16.0;
    }
    if (rest.len >= 3 && (rest[0] == 's' || rest[0] == 'S' || rest[0] == 'l' || rest[0] == 'L' || rest[0] == 'd' || rest[0] == 'D')) {
        if (rest[1] == 'v' || rest[1] == 'V') rest = rest[1..];
    }
    if (eqlLowerAscii(rest, "vw") || eqlLowerAscii(rest, "vi")) {
        return num * w / 100.0;
    }
    if (eqlLowerAscii(rest, "vh") || eqlLowerAscii(rest, "vb")) {
        return num * h / 100.0;
    }
    if (eqlLowerAscii(rest, "vmin")) {
        const m = if (w < h) w else h;
        return num * m / 100.0;
    }
    if (eqlLowerAscii(rest, "vmax")) {
        const m = if (w > h) w else h;
        return num * m / 100.0;
    }
    return null;
}

fn parseLengthPx(val: []const u8): f64? {
    return parseLengthPxWithVp(val, 0.0, 0.0);
}

fn parseResolutionDpr(val: []const u8): f64? {
    const t = trimAscii(val);
    if (t.len == 0) return null;
    let num_end: usize = 0;
    while (num_end < t.len && ((t[num_end] >= '0' && t[num_end] <= '9') || t[num_end] == '.')) : (num_end += 1) {}
    if (num_end == 0) return null;
    const num_opt = parseFloatSimple(t[0..num_end]);
    if (num_opt == null) return null;
    const num = num_opt.?;
    const unit = trimAscii(t[num_end..]);
    if (eqlLowerAscii(unit, "dppx") || eqlLowerAscii(unit, "x")) {
        return num;
    }
    if (eqlLowerAscii(unit, "dpi")) {
        return num / 96.0;
    }
    return null;
}

fn getEmulatedFeature(ctx: *JSContext, global: JSValue, feat: []const u8, alloc: std.mem.Allocator): ([]u8)? {
    const ef = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_emulated_features") };
    defer JS_FreeValue(ctx, ef);
    if (ef.tag != JS_TAG_OBJECT) return null;
    let c_key_owned = OwnedBytes.init(alloc);
    c_key_owned.reserve(feat.len + 1) catch return null;
    let c_key = c_key_owned.buf[0 .. feat.len + 1];
    @memcpy(c_key[0..feat.len], feat);
    c_key[feat.len] = 0;
    const val = unsafe { JS_GetPropertyStr(ctx, ef, @ptrCast(c_key.ptr)) };
    defer JS_FreeValue(ctx, val);
    if (jsIsUndefined(val) || jsIsNull(val) || jsIsException(val)) {
        if (jsIsException(val)) clearPendingException(ctx);
        return null;
    }
    let len: usize = 0;
    const p = JS_ToCStringLen2(ctx, &len, val, 0);
    if (p == null) {
        clearPendingException(ctx);
        return null;
    }
    const res = dupeSlice(alloc, unsafe { p.?[0..len] });
    JS_FreeCString(ctx, p);
    return res;
}

fn navJsToStrAlloc(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    if (jsIsUndefined(val) || jsIsNull(val) || jsIsException(val)) {
        if (jsIsException(val)) clearPendingException(ctx);
        return null;
    }
    let len: usize = 0;
    const p = JS_ToCStringLen2(ctx, &len, val, 0);
    if (p == null) {
        clearPendingException(ctx);
        return null;
    }
    const res = dupeSlice(alloc, unsafe { p.?[0..len] });
    JS_FreeCString(ctx, p);
    return res;
}

fn navIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn navIsIdentChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

fn navResolveColorSchemeVal(raw: []const u8, for_meta: bool): i8 {
    const t = trimAscii(raw);
    if (t.len == 0) return 0;
    let has_light = false;
    let has_dark = false;
    let has_normal = false;
    let has_only = false;
    let tok_count: usize = 0;
    let scheme_count: usize = 0;
    let i: usize = 0;
    while (i < t.len) {
        while (i < t.len && navIsWs(t[i])) : (i += 1) {}
        if (i >= t.len) break;
        const start = i;
        while (i < t.len && !navIsWs(t[i])) : (i += 1) {}
        const tok = t[start..i];
        tok_count += 1;
        let k: usize = 0;
        while (k < tok.len) : (k += 1) {
            if (!navIsIdentChar(tok[k])) return 0;
        }
        if (eqlLowerAscii(tok, "normal")) {
            has_normal = true;
        } else if (eqlLowerAscii(tok, "only")) {
            has_only = true;
        } else {
            scheme_count += 1;
            if (eqlLowerAscii(tok, "light")) has_light = true;
            if (eqlLowerAscii(tok, "dark")) has_dark = true;
        }
    }
    if (tok_count == 0) return 0;
    if (has_normal && tok_count > 1) return 0;
    if (has_only && scheme_count == 0) return 0;
    if (has_normal) return if (for_meta) 1 else 0;
    if (has_dark && !has_light) return 2;
    if (has_light && !has_dark) return 1;
    if (has_light && has_dark) return if (for_meta) 1 else 0;
    return 0;
}

fn navResolveFrameElementColorScheme(ctx: *JSContext, frame_el: JSValue, alloc: std.mem.Allocator): i8 {
    if (frame_el.tag != JS_TAG_OBJECT) return 0;
    const style_obj = unsafe { JS_GetPropertyStr(ctx, frame_el, "style") };
    if (jsIsException(style_obj)) {
        clearPendingException(ctx);
    } else if (style_obj.tag == JS_TAG_OBJECT) {
        const cs_v = unsafe { JS_GetPropertyStr(ctx, style_obj, "colorScheme") };
        if (cs_opt := navJsToStrAlloc(ctx, cs_v, alloc)) {
            defer freeSlice(alloc, cs_opt);
            const r = navResolveColorSchemeVal(cs_opt, false);
            JS_FreeValue(ctx, cs_v);
            JS_FreeValue(ctx, style_obj);
            if (r != 0) return r;
        } else {
            JS_FreeValue(ctx, cs_v);
            JS_FreeValue(ctx, style_obj);
        }
    } else {
        JS_FreeValue(ctx, style_obj);
    }
    const get_attr = unsafe { JS_GetPropertyStr(ctx, frame_el, "getAttribute") };
    defer JS_FreeValue(ctx, get_attr);
    if (!JS_IsFunction(ctx, get_attr)) return 0;
    const j_style = newJsStr(ctx, "style");
    defer JS_FreeValue(ctx, j_style);
    let args: [1]JSValue = [j_style];
    const st_attr = unsafe { JS_Call(ctx, get_attr, frame_el, 1, @ptrCast(&args[0])) };
    defer JS_FreeValue(ctx, st_attr);
    if (st_opt := navJsToStrAlloc(ctx, st_attr, alloc)) {
        defer freeSlice(alloc, st_opt);
        let p: usize = 0;
        while (p < st_opt.len) {
            while (p < st_opt.len && (navIsWs(st_opt[p]) || st_opt[p] == ';')) : (p += 1) {}
            const ns = p;
            while (p < st_opt.len && st_opt[p] != ':' && st_opt[p] != ';') : (p += 1) {}
            if (p >= st_opt.len || st_opt[p] != ':') {
                while (p < st_opt.len && st_opt[p] != ';') : (p += 1) {}
                continue;
            }
            const prop = trimAscii(st_opt[ns..p]);
            p += 1;
            const vs = p;
            while (p < st_opt.len && st_opt[p] != ';') : (p += 1) {}
            const val = trimAscii(st_opt[vs..p]);
            if (eqlLowerAscii(prop, "color-scheme")) {
                const r = navResolveColorSchemeVal(val, false);
                if (r != 0) return r;
            }
        }
    }
    return 0;
}

fn navResolveDocMetaColorScheme(ctx: *JSContext, doc: JSValue, alloc: std.mem.Allocator): i8 {
    if (doc.tag != JS_TAG_OBJECT) return 0;
    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return 0;
    const j_sel = newJsStr(ctx, "meta[name]");
    defer JS_FreeValue(ctx, j_sel);
    let args: [1]JSValue = [j_sel];
    const metas = unsafe { JS_Call(ctx, qsa, doc, 1, @ptrCast(&args[0])) };
    defer JS_FreeValue(ctx, metas);
    if (jsIsException(metas)) {
        clearPendingException(ctx);
        return 0;
    }
    if (metas.tag != JS_TAG_OBJECT) return 0;
    const len_v = unsafe { JS_GetPropertyStr(ctx, metas, "length") };
    let len_i: i32 = 0;
    * = unsafe { JS_ToInt32(ctx, &len_i, len_v) };
    JS_FreeValue(ctx, len_v);
    let i: i32 = 0;
    while (i < len_i) : (i += 1) {
        const m = JS_GetPropertyUint32(ctx, metas, @as(u32, @intCast(i)));
        defer JS_FreeValue(ctx, m);
        if (m.tag != JS_TAG_OBJECT) continue;
        const get_attr = unsafe { JS_GetPropertyStr(ctx, m, "getAttribute") };
        defer JS_FreeValue(ctx, get_attr);
        if (!JS_IsFunction(ctx, get_attr)) continue;
        const j_name = newJsStr(ctx, "name");
        defer JS_FreeValue(ctx, j_name);
        let na_args: [1]JSValue = [j_name];
        const na_v = unsafe { JS_Call(ctx, get_attr, m, 1, @ptrCast(&na_args[0])) };
        const name_opt = navJsToStrAlloc(ctx, na_v, alloc);
        JS_FreeValue(ctx, na_v);
        if (name_s := name_opt) {
            const is_cs = eqlLowerAscii(trimAscii(name_s), "color-scheme");
            freeSlice(alloc, name_s);
            if (!is_cs) continue;
        } else {
            continue;
        }
        const j_cnt = newJsStr(ctx, "content");
        defer JS_FreeValue(ctx, j_cnt);
        let ca_args: [1]JSValue = [j_cnt];
        const ca_v = unsafe { JS_Call(ctx, get_attr, m, 1, @ptrCast(&ca_args[0])) };
        const cnt_opt = navJsToStrAlloc(ctx, ca_v, alloc);
        JS_FreeValue(ctx, ca_v);
        if (cnt_s := cnt_opt) {
            const r = navResolveColorSchemeVal(cnt_s, true);
            freeSlice(alloc, cnt_s);
            if (r != 0) return r;
        }
    }
    return 0;
}

fn navGetFrameElementForWin(ctx: *JSContext, win: JSValue): JSValue {
    if (win.tag != JS_TAG_OBJECT) return jsNull();
    const fe = unsafe { JS_GetPropertyStr(ctx, win, "frameElement") };
    if (jsIsException(fe)) {
        clearPendingException(ctx);
    } else if (fe.tag == JS_TAG_OBJECT) {
        return fe;
    } else {
        JS_FreeValue(ctx, fe);
    }
    const doc = unsafe { JS_GetPropertyStr(ctx, win, "document") };
    if (jsIsException(doc)) {
        clearPendingException(ctx);
        return jsNull();
    }
    defer JS_FreeValue(ctx, doc);
    if (doc.tag != JS_TAG_OBJECT) return jsNull();
    const ife = unsafe { JS_GetPropertyStr(ctx, doc, "_iframeElement") };
    if (jsIsException(ife)) {
        clearPendingException(ctx);
        return jsNull();
    }
    if (ife.tag == JS_TAG_OBJECT) return ife;
    JS_FreeValue(ctx, ife);
    return jsNull();
}

fn getPreferredColorScheme(ctx: *JSContext, start_win: JSValue, alloc: std.mem.Allocator): []const u8 {
    let cur = JS_DupValue(ctx, start_win);
    defer JS_FreeValue(ctx, cur);
    let depth: i32 = 0;
    while (depth < 16) : (depth += 1) {
        const frame_el = navGetFrameElementForWin(ctx, cur);
        if (frame_el.tag == JS_TAG_OBJECT) {
            defer JS_FreeValue(ctx, frame_el);
            const el_cs = navResolveFrameElementColorScheme(ctx, frame_el, alloc);
            if (el_cs == 2) return "dark";
            if (el_cs == 1) return "light";
            const pdoc = unsafe { JS_GetPropertyStr(ctx, frame_el, "ownerDocument") };
            if (jsIsException(pdoc)) {
                clearPendingException(ctx);
                break;
            }
            defer JS_FreeValue(ctx, pdoc);
            if (pdoc.tag != JS_TAG_OBJECT) break;
            const meta_cs = navResolveDocMetaColorScheme(ctx, pdoc, alloc);
            if (meta_cs == 2) return "dark";
            if (meta_cs == 1) return "light";
            const pwin = unsafe { JS_GetPropertyStr(ctx, pdoc, "defaultView") };
            if (jsIsException(pwin)) {
                clearPendingException(ctx);
                break;
            }
            if (pwin.tag != JS_TAG_OBJECT) {
                JS_FreeValue(ctx, pwin);
                break;
            }
            JS_FreeValue(ctx, cur);
            cur = pwin;
            continue;
        }
        JS_FreeValue(ctx, frame_el);
        const ef_opt = getEmulatedFeature(ctx, cur, "prefers-color-scheme", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            if (eqlLowerAscii(ef_v, "dark")) return "dark";
            if (eqlLowerAscii(ef_v, "light")) return "light";
        }
        break;
    }
    return "light";
}

fn getGlobalNumberOr(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, fallback: f64): f64 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v) || jsIsException(v)) {
        if (jsIsException(v)) clearPendingException(ctx);
        return fallback;
    }
    let d: f64 = 0.0;
    if (webidlToDouble(ctx, v, &d) && d != 0.0 && !std.math.isNan(d)) {
        return d;
    }
    return fallback;
}

fn getScreenDim(ctx: *JSContext, global: JSValue, prop: [*:0]const u8, fallback: f64): f64 {
    const scr = unsafe { JS_GetPropertyStr(ctx, global, "screen") };
    defer JS_FreeValue(ctx, scr);
    if (scr.tag != JS_TAG_OBJECT) return fallback;
    return getGlobalNumberOr(ctx, scr, prop, fallback);
}

fn evaluateMediaFeature(
    ctx: *JSContext,
    global: JSValue,
    feature_str: []const u8,
    w: f64,
    h: f64,
    dpr: f64,
    alloc: std.mem.Allocator,
): bool? {
    if (feature_str.len < 2 || feature_str[0] != '(' || feature_str[feature_str.len - 1] != ')') return null;
    const inner = trimAscii(feature_str[1..(feature_str.len - 1)]);
    if (inner.len == 0) return null;

    let colon_idx: usize? = null;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        if (inner[i] == ':') {
            colon_idx = i;
            break;
        }
    }

    let feat_raw: []const u8 = inner;
    let val_raw: []const u8 = "";
    if (ci := colon_idx) {
        feat_raw = trimAscii(inner[0..ci]);
        val_raw = trimAscii(inner[(ci + 1)..]);
    } else {
        // Check range comparison syntax: e.g. (width = 100vw), (100vw = width), (width >= 800px)
        let op_idx: usize? = null;
        let op_len: usize = 0;
        let op_kind: u8 = 0; // 1:'=', 2:'<', 3:'<=', 4:'>', 5:'>='
        let ri: usize = 0;
        while (ri < inner.len) : (ri += 1) {
            const c = inner[ri];
            if (c == '<' || c == '>' || c == '=') {
                op_idx = ri;
                if (c == '<') {
                    if (ri + 1 < inner.len && inner[ri + 1] == '=') {
                        op_len = 2;
                        op_kind = 3;
                    } else {
                        op_len = 1;
                        op_kind = 2;
                    }
                } else if (c == '>') {
                    if (ri + 1 < inner.len && inner[ri + 1] == '=') {
                        op_len = 2;
                        op_kind = 5;
                    } else {
                        op_len = 1;
                        op_kind = 4;
                    }
                } else {
                    op_len = 1;
                    op_kind = 1;
                }
                break;
            }
        }
        if (oi := op_idx) {
            const lhs_raw = trimAscii(inner[0..oi]);
            const rhs_raw = trimAscii(inner[(oi + op_len)..]);
            const lhs_is_feat = eqlLowerAscii(lhs_raw, "width") || eqlLowerAscii(lhs_raw, "height");
            const rhs_is_feat = eqlLowerAscii(rhs_raw, "width") || eqlLowerAscii(rhs_raw, "height");
            if (lhs_is_feat && !rhs_is_feat) {
                const px_opt = parseLengthPxWithVp(rhs_raw, w, h);
                if (px_opt == null) return null;
                const actual = if (eqlLowerAscii(lhs_raw, "width")) w else h;
                const expected = px_opt.?;
                const eps: f64 = 0.0001;
                if (op_kind == 1) return (if (actual > expected) (actual - expected) else (expected - actual)) <= eps;
                if (op_kind == 2) return actual + eps < expected;
                if (op_kind == 3) return actual <= expected + eps;
                if (op_kind == 4) return actual > expected + eps;
                if (op_kind == 5) return actual + eps >= expected;
            } else if (rhs_is_feat && !lhs_is_feat) {
                const px_opt = parseLengthPxWithVp(lhs_raw, w, h);
                if (px_opt == null) return null;
                const actual = if (eqlLowerAscii(rhs_raw, "width")) w else h;
                const expected = px_opt.?;
                const eps: f64 = 0.0001;
                if (op_kind == 1) return (if (actual > expected) (actual - expected) else (expected - actual)) <= eps;
                if (op_kind == 2) return expected + eps < actual;
                if (op_kind == 3) return expected <= actual + eps;
                if (op_kind == 4) return expected > actual + eps;
                if (op_kind == 5) return expected + eps >= actual;
            }
            return null;
        }
    }

    // Validate feat_raw is [a-z-]+
    if (feat_raw.len == 0) return null;
    let fi: usize = 0;
    while (fi < feat_raw.len) : (fi += 1) {
        const ch = asciiToLower(feat_raw[fi]);
        if (!((ch >= 'a' && ch <= 'z') || ch == '-')) return null;
    }

    if (eqlLowerAscii(feat_raw, "min-width") || eqlLowerAscii(feat_raw, "max-width") || eqlLowerAscii(feat_raw, "width")) {
        const px_opt = parseLengthPxWithVp(val_raw, w, h);
        if (px_opt == null) return null;
        const px = px_opt.?;
        const eps: f64 = 0.0001;
        if (eqlLowerAscii(feat_raw, "min-width")) return w + eps >= px;
        if (eqlLowerAscii(feat_raw, "max-width")) return w <= px + eps;
        return (if (w > px) (w - px) else (px - w)) <= eps;
    }
    if (eqlLowerAscii(feat_raw, "min-height") || eqlLowerAscii(feat_raw, "max-height") || eqlLowerAscii(feat_raw, "height")) {
        const px_opt = parseLengthPxWithVp(val_raw, w, h);
        if (px_opt == null) return null;
        const px = px_opt.?;
        const eps: f64 = 0.0001;
        if (eqlLowerAscii(feat_raw, "min-height")) return h + eps >= px;
        if (eqlLowerAscii(feat_raw, "max-height")) return h <= px + eps;
        return (if (h > px) (h - px) else (px - h)) <= eps;
    }
    if (eqlLowerAscii(feat_raw, "min-device-width") || eqlLowerAscii(feat_raw, "max-device-width") || eqlLowerAscii(feat_raw, "device-width")) {
        const px_opt = parseLengthPx(val_raw);
        if (px_opt == null) return null;
        const px = px_opt.?;
        const dw = getScreenDim(ctx, global, "width", w);
        if (eqlLowerAscii(feat_raw, "min-device-width")) return dw >= px;
        if (eqlLowerAscii(feat_raw, "max-device-width")) return dw <= px;
        return dw == px;
    }
    if (eqlLowerAscii(feat_raw, "min-device-height") || eqlLowerAscii(feat_raw, "max-device-height") || eqlLowerAscii(feat_raw, "device-height")) {
        const px_opt = parseLengthPx(val_raw);
        if (px_opt == null) return null;
        const px = px_opt.?;
        const dh = getScreenDim(ctx, global, "height", h);
        if (eqlLowerAscii(feat_raw, "min-device-height")) return dh >= px;
        if (eqlLowerAscii(feat_raw, "max-device-height")) return dh <= px;
        return dh == px;
    }
    if (eqlLowerAscii(feat_raw, "orientation")) {
        if (eqlLowerAscii(val_raw, "landscape")) return w >= h;
        if (eqlLowerAscii(val_raw, "portrait")) return w < h;
        return null;
    }
    if (eqlLowerAscii(feat_raw, "prefers-color-scheme")) {
        if (!eqlLowerAscii(val_raw, "light") && !eqlLowerAscii(val_raw, "dark")) return null;
        const pcs = getPreferredColorScheme(ctx, global, alloc);
        return eqlLowerAscii(val_raw, pcs);
    }
    if (eqlLowerAscii(feat_raw, "prefers-reduced-motion")) {
        if (!eqlLowerAscii(val_raw, "no-preference") && !eqlLowerAscii(val_raw, "reduce")) return null;
        const ef_opt = getEmulatedFeature(ctx, global, "prefers-reduced-motion", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "no-preference");
    }
    if (eqlLowerAscii(feat_raw, "forced-colors")) {
        if (val_raw.len == 0) return false;
        if (!eqlLowerAscii(val_raw, "none") && !eqlLowerAscii(val_raw, "active")) return null;
        const ef_opt = getEmulatedFeature(ctx, global, "forced-colors", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "none");
    }
    if (eqlLowerAscii(feat_raw, "inverted-colors")) {
        if (val_raw.len == 0) return false;
        if (!eqlLowerAscii(val_raw, "none") && !eqlLowerAscii(val_raw, "inverted")) return null;
        const ef_opt = getEmulatedFeature(ctx, global, "inverted-colors", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "none");
    }
    if (eqlLowerAscii(feat_raw, "prefers-contrast")) {
        if (val_raw.len == 0) return false;
        if (!eqlLowerAscii(val_raw, "no-preference") && !eqlLowerAscii(val_raw, "more") && !eqlLowerAscii(val_raw, "less") && !eqlLowerAscii(val_raw, "custom")) return null;
        const ef_opt = getEmulatedFeature(ctx, global, "prefers-contrast", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "no-preference");
    }
    if (eqlLowerAscii(feat_raw, "display-mode")) {
        if (val_raw.len == 0) return true;
        const valid = eqlLowerAscii(val_raw, "fullscreen") || eqlLowerAscii(val_raw, "standalone") ||
            eqlLowerAscii(val_raw, "minimal-ui") || eqlLowerAscii(val_raw, "browser") ||
            eqlLowerAscii(val_raw, "picture-in-picture") || eqlLowerAscii(val_raw, "window-controls-overlay") ||
            eqlLowerAscii(val_raw, "unframed");
        if (!valid) return null;
        const ef_opt = getEmulatedFeature(ctx, global, "display-mode", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "browser");
    }
    if (eqlLowerAscii(feat_raw, "display-state")) {
        if (val_raw.len == 0) return true;
        const valid = eqlLowerAscii(val_raw, "normal") || eqlLowerAscii(val_raw, "minimized") ||
            eqlLowerAscii(val_raw, "maximized") || eqlLowerAscii(val_raw, "fullscreen");
        if (!valid) return null;
        const ef_opt = getEmulatedFeature(ctx, global, "display-state", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "normal");
    }
    if (eqlLowerAscii(feat_raw, "dynamic-range") || eqlLowerAscii(feat_raw, "video-dynamic-range")) {
        if (val_raw.len == 0) return false;
        if (!eqlLowerAscii(val_raw, "standard") && !eqlLowerAscii(val_raw, "high")) return null;
        const ef_name: []const u8 = if (eqlLowerAscii(feat_raw, "dynamic-range")) "dynamic-range" else "video-dynamic-range";
        const ef_opt = getEmulatedFeature(ctx, global, ef_name, alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "standard");
    }
    if (eqlLowerAscii(feat_raw, "hover") || eqlLowerAscii(feat_raw, "any-hover")) {
        if (val_raw.len == 0) return true;
        if (!eqlLowerAscii(val_raw, "none") && !eqlLowerAscii(val_raw, "hover")) return null;
        const ef_opt = getEmulatedFeature(ctx, global, if (eqlLowerAscii(feat_raw, "any-hover")) "any-hover" else "hover", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "hover");
    }
    if (eqlLowerAscii(feat_raw, "pointer") || eqlLowerAscii(feat_raw, "any-pointer")) {
        if (val_raw.len == 0) return true;
        if (!eqlLowerAscii(val_raw, "none") && !eqlLowerAscii(val_raw, "coarse") && !eqlLowerAscii(val_raw, "fine")) return null;
        const ef_opt = getEmulatedFeature(ctx, global, if (eqlLowerAscii(feat_raw, "any-pointer")) "any-pointer" else "pointer", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "fine");
    }
    if (eqlLowerAscii(feat_raw, "color-gamut")) {
        if (val_raw.len == 0) return true;
        if (!eqlLowerAscii(val_raw, "srgb") && !eqlLowerAscii(val_raw, "p3") && !eqlLowerAscii(val_raw, "rec2020")) return null;
        const ef_opt = getEmulatedFeature(ctx, global, "color-gamut", alloc);
        if (ef_v := ef_opt) {
            defer freeSlice(alloc, ef_v);
            return eqlLowerAscii(val_raw, ef_v);
        }
        return eqlLowerAscii(val_raw, "srgb");
    }
    if (eqlLowerAscii(feat_raw, "update")) {
        if (val_raw.len == 0) return true;
        if (!eqlLowerAscii(val_raw, "none") && !eqlLowerAscii(val_raw, "slow") && !eqlLowerAscii(val_raw, "fast")) return null;
        return eqlLowerAscii(val_raw, "fast");
    }
    if (eqlLowerAscii(feat_raw, "scripting")) {
        if (val_raw.len == 0) return true;
        if (!eqlLowerAscii(val_raw, "none") && !eqlLowerAscii(val_raw, "initial-only") && !eqlLowerAscii(val_raw, "enabled")) return null;
        return eqlLowerAscii(val_raw, "enabled");
    }
    if (eqlLowerAscii(feat_raw, "min-resolution") || eqlLowerAscii(feat_raw, "max-resolution") || eqlLowerAscii(feat_raw, "resolution")) {
        const target_dpr_opt = parseResolutionDpr(val_raw);
        if (target_dpr_opt == null) return null;
        const target_dpr = target_dpr_opt.?;
        if (eqlLowerAscii(feat_raw, "min-resolution")) return dpr >= target_dpr;
        if (eqlLowerAscii(feat_raw, "max-resolution")) return dpr <= target_dpr;
        return dpr == target_dpr;
    }
    return null;
}

fn stripCssComments(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    let buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 1 < s.len && s[i] == '/' && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < s.len && !(s[i] == '*' && s[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < s.len) i += 2 else i = s.len;
        } else {
            buf.appendByte(s[i]) catch return null;
            i += 1;
        }
    }
    return buf.toOwnedSlice() catch return null;
}

fn serializeMediaQueryBranch(alloc: std.mem.Allocator, raw_branch: []const u8): ([]u8)? {
    const trimmed = trimAscii(raw_branch);
    if (trimmed.len == 0) {
        return dupeSlice(alloc, "not all");
    }

    // Collapse whitespace
    let collapsed = OwnedBytes.init(alloc);
    let in_ws = false;
    let i: usize = 0;
    while (i < trimmed.len) : (i += 1) {
        if (isAsciiSpace(trimmed[i])) {
            if (!in_ws) {
                collapsed.appendByte(' ') catch return null;
                in_ws = true;
            }
        } else {
            collapsed.appendByte(trimmed[i]) catch return null;
            in_ws = false;
        }
    }

    // Balance parentheses
    let open_p: usize = 0;
    for (c of collapsed.asSlice()) {
        if (c == '(') {
            open_p += 1;
        } else if (c == ')') {
            if (open_p == 0) return dupeSlice(alloc, "not all");
            open_p -= 1;
        }
    }
    while (open_p > 0) : (open_p -= 1) {
        collapsed.appendByte(')') catch return null;
    }

    // Normalize: "( " -> "(", " )" -> ")", " : " -> ": ", "digit / digit" -> "digit / digit"
    const src = collapsed.asSlice();
    let out = OwnedBytes.init(alloc);
    i = 0;
    while (i < src.len) {
        const ch = src[i];
        if (ch == '(') {
            out.appendByte('(') catch return null;
            i += 1;
            while (i < src.len && src[i] == ' ') : (i += 1) {}
            continue;
        }
        if (ch == ' ' && i + 1 < src.len && src[i + 1] == ')') {
            i += 1;
            continue;
        }
        if (ch == ' ' && i + 1 < src.len && src[i + 1] == ':') {
            i += 1;
            continue;
        }
        if (ch == ':') {
            out.appendByte(':') catch return null;
            i += 1;
            while (i < src.len && src[i] == ' ') : (i += 1) {}
            if (i < src.len) {
                out.appendByte(' ') catch return null;
            }
            continue;
        }
        if (ch == '/' && out.len > 0) {
            // Check if preceded by digit (possibly with space) and followed by digit (possibly with space)
            let prev_idx = out.len;
            while (prev_idx > 0 && out.items[prev_idx - 1] == ' ') : (prev_idx -= 1) {}
            let next_idx = i + 1;
            while (next_idx < src.len && src[next_idx] == ' ') : (next_idx += 1) {}
            const prev_is_digit = prev_idx > 0 && out.items[prev_idx - 1] >= '0' && out.items[prev_idx - 1] <= '9';
            const next_is_digit = next_idx < src.len && src[next_idx] >= '0' && src[next_idx] <= '9';
            if (prev_is_digit && next_is_digit) {
                out.truncate(prev_idx);
                out.appendSlice(" / ") catch return null;
                i = next_idx;
                continue;
            }
        }
        out.appendByte(ch) catch return null;
        i += 1;
    }
    return out.toOwnedSlice() catch return null;
}

fn serializeMediaQueryList(alloc: std.mem.Allocator, query: []const u8): ([]u8)? {
    const nc_opt = stripCssComments(alloc, query);
    if (nc_opt == null) return null;
    const no_comments = nc_opt.?;
    defer freeSlice(alloc, no_comments);
    const trimmed = trimAscii(no_comments);
    if (trimmed.len == 0) return dupeSlice(alloc, "");

    let out = OwnedBytes.init(alloc);
    let start: usize = 0;
    let first = true;
    let i: usize = 0;
    let p_depth: usize = 0;
    while (i <= trimmed.len) : (i += 1) {
        if (i < trimmed.len) {
            if (trimmed[i] == '(') {
                p_depth += 1;
            } else if (trimmed[i] == ')' && p_depth > 0) {
                p_depth -= 1;
            }
        }
        if (i == trimmed.len || (trimmed[i] == ',' && p_depth == 0)) {
            const branch = trimmed[start..i];
            const sb_opt = serializeMediaQueryBranch(alloc, branch);
            if (sb_opt == null) return null;
            const sb = sb_opt.?;
            defer freeSlice(alloc, sb);
            if (!first) {
                out.appendSlice(", ") catch return null;
            }
            out.appendSlice(sb) catch return null;
            first = false;
            start = i + 1;
        }
    }
    return out.toOwnedSlice() catch return null;
}

fn hasDigitDotDigit(s: []const u8): bool {
    if (s.len < 3) return false;
    let i: usize = 0;
    while (i + 2 < s.len) : (i += 1) {
        if (s[i] >= '0' && s[i] <= '9' && s[i + 1] == '.' && s[i + 2] >= '0' && s[i + 2] <= '9') {
            return true;
        }
    }
    return false;
}

fn evaluateMediaQuery(ctx: *JSContext, global: JSValue, query: []const u8, alloc: std.mem.Allocator): bool {
    const nc_opt = stripCssComments(alloc, query);
    if (nc_opt == null) return false;
    const no_comments = nc_opt.?;
    defer freeSlice(alloc, no_comments);
    const raw = trimAscii(no_comments);
    if (raw.len == 0) return true;

    const w = getGlobalNumberOr(ctx, global, "innerWidth", 1280.0);
    const h = getGlobalNumberOr(ctx, global, "innerHeight", 720.0);
    const dpr = getGlobalNumberOr(ctx, global, "devicePixelRatio", 1.0);

    // Resolve emulated media
    let cur_media_buf: []u8 = [];
    let cur_media: []const u8 = "screen";
    const em_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_emulated_media") };
    if (!jsIsUndefined(em_val) && !jsIsNull(em_val) && !jsIsException(em_val)) {
        let mlen: usize = 0;
        const mptr = JS_ToCStringLen2(ctx, &mlen, em_val, 0);
        if (mptr != null) {
            if (duped := dupeSlice(alloc, unsafe { mptr.?[0..mlen] })) {
                cur_media_buf = duped;
                cur_media = cur_media_buf;
            }
            JS_FreeCString(ctx, mptr);
        }
    } else if (jsIsException(em_val)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, em_val);
    defer freeSlice(alloc, cur_media_buf);

    // Optional native evaluator fast-path
    const native_eval = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_eval_media_query") };
    if (JS_IsFunction(ctx, native_eval) &&
        !containsLowerSubstr(raw, "device-") &&
        !containsLowerSubstr(raw, "resolution") &&
        !containsLowerSubstr(raw, "aspect-ratio") &&
        !containsLowerSubstr(raw, "prefers-") &&
        !containsLowerSubstr(raw, "hover") &&
        !containsLowerSubstr(raw, "em") &&
        !containsLowerSubstr(raw, "display-mode") &&
        !containsLowerSubstr(raw, "display-state") &&
        !containsLowerSubstr(raw, "dynamic-range") &&
        !containsLowerSubstr(raw, "forced-colors") &&
        !containsLowerSubstr(raw, "inverted-colors") &&
        !containsLowerSubstr(raw, "random(") &&
        !hasDigitDotDigit(raw))
    {
        const q_val = newJsStr(ctx, raw);
        const m_val = newJsStr(ctx, cur_media);
        let args: [4]JSValue = [q_val, jsFloat(w), jsFloat(h), m_val];
        const res = unsafe { JS_Call(ctx, native_eval, jsUndefined(), 4, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, q_val);
        JS_FreeValue(ctx, m_val);
        if (res.tag == JS_TAG_BOOL) {
            const b = jsToBool(ctx, res);
            JS_FreeValue(ctx, res);
            JS_FreeValue(ctx, native_eval);
            return b;
        }
        if (jsIsException(res)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, res);
        }
    }
    JS_FreeValue(ctx, native_eval);

    // Split by ','
    let b_start: usize = 0;
    let bi: usize = 0;
    let b_depth: usize = 0;
    while (bi <= raw.len) : (bi += 1) {
        if (bi < raw.len) {
            if (raw[bi] == '(') {
                b_depth += 1;
            } else if (raw[bi] == ')' && b_depth > 0) {
                b_depth -= 1;
            }
        }
        if (bi == raw.len || (raw[bi] == ',' && b_depth == 0)) {
            let branch = trimAscii(raw[b_start..bi]);
            b_start = bi + 1;
            if (branch.len == 0) continue;

            let negate = false;
            if (branch.len >= 4 && eqlLowerAscii(branch[0..3], "not") && isAsciiSpace(branch[3])) {
                negate = true;
                branch = trimAscii(branch[3..]);
            } else if (branch.len >= 5 && eqlLowerAscii(branch[0..4], "only") && isAsciiSpace(branch[4])) {
                branch = trimAscii(branch[4..]);
            }

            // Split by /\s+and\s+/
            let branch_state: bool? = true;
            let p_start: usize = 0;
            let pi: usize = 0;
            while (pi <= branch.len) {
                let is_and_sep = false;
                let sep_len: usize = 0;
                if (pi == branch.len) {
                    is_and_sep = true;
                } else if (isAsciiSpace(branch[pi])) {
                    let ws1 = pi;
                    while (ws1 < branch.len && isAsciiSpace(branch[ws1])) : (ws1 += 1) {}
                    if (ws1 + 3 < branch.len && eqlLowerAscii(branch[ws1..(ws1 + 3)], "and") && isAsciiSpace(branch[ws1 + 3])) {
                        let ws2 = ws1 + 3;
                        while (ws2 < branch.len && isAsciiSpace(branch[ws2])) : (ws2 += 1) {}
                        is_and_sep = true;
                        sep_len = ws2 - pi;
                    }
                }

                if (is_and_sep) {
                    const part = trimAscii(branch[p_start..pi]);
                    p_start = pi + sep_len;
                    pi = p_start;
                    if (part.len == 0) {
                        branch_state = false;
                        break;
                    }
                    if (part[0] == '(' && part[part.len - 1] == ')') {
                        const f_res = evaluateMediaFeature(ctx, global, part, w, h, dpr, alloc);
                        if (f_res == null) {
                            branch_state = null;
                        } else if (!f_res.?) {
                            branch_state = false;
                            break;
                        }
                    } else if (eqlLowerAscii(part, "all")) {
                        // matches
                    } else if (eqlLowerAscii(part, "screen") || eqlLowerAscii(part, "print")) {
                        if (!eqlLowerAscii(part, cur_media)) {
                            branch_state = false;
                            break;
                        }
                    } else {
                        branch_state = false;
                        break;
                    }
                    if (sep_len == 0) break;
                } else {
                    pi += 1;
                }
            }

            if (bs := branch_state) {
                const final_branch = if (negate) !bs else bs;
                if (final_branch) return true;
            }
        }
    }
    return false;
}

@c fn qjs_match_media(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    let query_slice: []const u8 = "";
    let query_ptr: [*]const u8!? = null;
    let query_len: usize = 0;
    if (argc >= 1 && !jsIsUndefined(unsafe { argv[0] })) {
        query_ptr = JS_ToCStringLen2(ctx, &query_len, unsafe { argv[0] }, 0);
        if (query_ptr == null) return jsException();
        query_slice = unsafe { query_ptr.?[0..query_len] };
    }
    defer if (query_ptr != null) JS_FreeCString(ctx, query_ptr);

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let target_win = global;
    let release_target = false;
    if (this_val.tag == JS_TAG_OBJECT) {
        const fe = navGetFrameElementForWin(ctx, this_val);
        if (fe.tag == JS_TAG_OBJECT) {
            JS_FreeValue(ctx, fe);
            target_win = JS_DupValue(ctx, this_val);
            release_target = true;
        } else {
            JS_FreeValue(ctx, fe);
        }
    }
    defer if (release_target) JS_FreeValue(ctx, target_win);

    const matches = evaluateMediaQuery(ctx, target_win, query_slice, alloc);
    const ser_opt = serializeMediaQueryList(alloc, query_slice);
    if (ser_opt == null) return jsException();
    const serialized = ser_opt.?;

    const mql = JS_NewObjectClass(ctx, g_mediaquerylist_class_id);
    if (jsIsUndefined(mql) || jsIsException(mql)) {
        freeSlice(alloc, serialized);
        return jsException();
    }

    // QuickJS opaque object freed in qjs_mql_finalizer.
    let data = unsafe { alloc.create(MediaQueryListData) } catch {
        freeSlice(alloc, serialized);
        JS_FreeValue(ctx, mql);
        return jsException();
    };
    data.* = MediaQueryListData{
        media: serialized,
        matches: matches,
        onchange: jsNull(),
    };
    * = unsafe { JS_SetOpaque(mql, @ptrCast(data)) };
    return mql;
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

pub fn registerNavigatorClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // Resolve EventTarget.prototype and Event.prototype
    const et_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "EventTarget") };
    defer JS_FreeValue(ctx, et_ctor);
    let et_proto = jsUndefined();
    if (!jsIsUndefined(et_ctor) && !jsIsException(et_ctor)) {
        et_proto = unsafe { JS_GetPropertyStr(ctx, et_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, et_proto);

    const ev_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Event") };
    defer JS_FreeValue(ctx, ev_ctor);
    let ev_proto = jsUndefined();
    if (!jsIsUndefined(ev_ctor) && !jsIsException(ev_ctor)) {
        ev_proto = unsafe { JS_GetPropertyStr(ctx, ev_ctor, "prototype") };
    }
    defer JS_FreeValue(ctx, ev_proto);

    // 1. Navigator
    if (g_navigator_class_id == 0) * = JS_NewClassID(rt, &g_navigator_class_id);
    let nav_def = JSClassDef{
        class_name: "Navigator",
        finalizer: qjs_navigator_finalizer,
        gc_mark: qjs_navigator_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_navigator_class_id, &nav_def);
    webidlRegisterDescriptor(g_navigator_class_id, 0, "Navigator");
    const nav_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, nav_proto, "userAgent", qjs_navigator_get_user_agent, null);
    webidlDefineGetterSetter(ctx, nav_proto, "userAgentData", qjs_navigator_get_user_agent_data, null);
    webidlDefineGetterSetter(ctx, nav_proto, "appVersion", qjs_navigator_get_app_version, null);
    webidlDefineGetterSetter(ctx, nav_proto, "platform", qjs_navigator_get_platform, null);
    webidlDefineGetterSetter(ctx, nav_proto, "oscpu", qjs_navigator_get_oscpu, null);
    webidlDefineGetterSetter(ctx, nav_proto, "appName", qjs_navigator_get_app_name, null);
    webidlDefineGetterSetter(ctx, nav_proto, "appCodeName", qjs_navigator_get_app_code_name, null);
    webidlDefineGetterSetter(ctx, nav_proto, "product", qjs_navigator_get_product, null);
    webidlDefineGetterSetter(ctx, nav_proto, "productSub", qjs_navigator_get_product_sub, null);
    webidlDefineGetterSetter(ctx, nav_proto, "vendor", qjs_navigator_get_vendor, null);
    webidlDefineGetterSetter(ctx, nav_proto, "vendorSub", qjs_navigator_get_vendor_sub, null);
    webidlDefineGetterSetter(ctx, nav_proto, "language", qjs_navigator_get_language, null);
    webidlDefineGetterSetter(ctx, nav_proto, "languages", qjs_navigator_get_languages, null);
    webidlDefineGetterSetter(ctx, nav_proto, "onLine", qjs_navigator_get_online, null);
    webidlDefineGetterSetter(ctx, nav_proto, "cookieEnabled", qjs_navigator_get_cookie_enabled, null);
    webidlDefineGetterSetter(ctx, nav_proto, "hardwareConcurrency", qjs_navigator_get_hardware_concurrency, null);
    webidlDefineGetterSetter(ctx, nav_proto, "deviceMemory", qjs_navigator_get_device_memory, null);
    webidlDefineGetterSetter(ctx, nav_proto, "maxTouchPoints", qjs_navigator_get_max_touch_points, null);
    webidlDefineGetterSetter(ctx, nav_proto, "webdriver", qjs_navigator_get_webdriver, null);
    webidlDefineGetterSetter(ctx, nav_proto, "pdfViewerEnabled", qjs_navigator_get_pdf_viewer_enabled, null);
    webidlDefineGetterSetter(ctx, nav_proto, "userActivation", qjs_navigator_get_user_activation, null);
    webidlDefineGetterSetter(ctx, nav_proto, "plugins", qjs_navigator_get_plugins, null);
    webidlDefineGetterSetter(ctx, nav_proto, "mimeTypes", qjs_navigator_get_mime_types, null);
    webidlDefineMethod(ctx, nav_proto, "taintEnabled", qjs_navigator_taint_enabled, 0);
    webidlDefineMethod(ctx, nav_proto, "javaEnabled", qjs_navigator_java_enabled, 0);
    webidlDefineMethod(ctx, nav_proto, "sendBeacon", qjs_navigator_send_beacon, 1);
    webidlDefineMethod(ctx, nav_proto, "registerProtocolHandler", qjs_navigator_register_protocol_handler, 2);
    webidlDefineMethod(ctx, nav_proto, "unregisterProtocolHandler", qjs_navigator_unregister_protocol_handler, 2);
    webidlDefineToStringTag(ctx, nav_proto, "Navigator");
    JS_SetClassProto(ctx, g_navigator_class_id, JS_DupValue(ctx, nav_proto));

    const nav_ctor = unsafe { JS_NewCFunction2(ctx, qjs_navigator_ctor, "Navigator", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, nav_ctor, nav_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Navigator", nav_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, nav_proto);

    // 1b. PluginArray
    if (g_plugin_array_class_id == 0) * = JS_NewClassID(rt, &g_plugin_array_class_id);
    let pa_def = JSClassDef{
        class_name: "PluginArray",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_plugin_array_class_id, &pa_def);
    webidlRegisterDescriptor(g_plugin_array_class_id, 0, "PluginArray");
    const pa_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, pa_proto, "length", qjs_plugin_array_get_length, null);
    webidlDefineMethod(ctx, pa_proto, "refresh", qjs_plugin_array_refresh, 0);
    webidlDefineMethod(ctx, pa_proto, "item", qjs_plugin_array_item, 1);
    webidlDefineMethod(ctx, pa_proto, "namedItem", qjs_plugin_array_named_item, 1);
    webidlDefineToStringTag(ctx, pa_proto, "PluginArray");
    JS_SetClassProto(ctx, g_plugin_array_class_id, JS_DupValue(ctx, pa_proto));
    const pa_ctor = unsafe { JS_NewCFunction2(ctx, qjs_plugin_array_ctor, "PluginArray", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, pa_ctor, pa_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "PluginArray", pa_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, pa_proto);

    // 1c. MimeTypeArray
    if (g_mime_type_array_class_id == 0) * = JS_NewClassID(rt, &g_mime_type_array_class_id);
    let ma_def = JSClassDef{
        class_name: "MimeTypeArray",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_mime_type_array_class_id, &ma_def);
    webidlRegisterDescriptor(g_mime_type_array_class_id, 0, "MimeTypeArray");
    const ma_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, ma_proto, "length", qjs_mime_type_array_get_length, null);
    webidlDefineMethod(ctx, ma_proto, "item", qjs_mime_type_array_item, 1);
    webidlDefineMethod(ctx, ma_proto, "namedItem", qjs_mime_type_array_named_item, 1);
    webidlDefineToStringTag(ctx, ma_proto, "MimeTypeArray");
    JS_SetClassProto(ctx, g_mime_type_array_class_id, JS_DupValue(ctx, ma_proto));
    const ma_ctor = unsafe { JS_NewCFunction2(ctx, qjs_mime_type_array_ctor, "MimeTypeArray", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ma_ctor, ma_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "MimeTypeArray", ma_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, ma_proto);

    // 1d. Plugin
    if (g_plugin_class_id == 0) * = JS_NewClassID(rt, &g_plugin_class_id);
    let p_def = JSClassDef{
        class_name: "Plugin",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_plugin_class_id, &p_def);
    webidlRegisterDescriptor(g_plugin_class_id, 0, "Plugin");
    const p_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, p_proto, "name", qjs_plugin_get_name, null);
    webidlDefineGetterSetter(ctx, p_proto, "description", qjs_plugin_get_description, null);
    webidlDefineGetterSetter(ctx, p_proto, "filename", qjs_plugin_get_filename, null);
    webidlDefineGetterSetter(ctx, p_proto, "length", qjs_plugin_get_length, null);
    webidlDefineMethod(ctx, p_proto, "item", qjs_plugin_item, 1);
    webidlDefineMethod(ctx, p_proto, "namedItem", qjs_plugin_named_item, 1);
    webidlDefineToStringTag(ctx, p_proto, "Plugin");
    JS_SetClassProto(ctx, g_plugin_class_id, JS_DupValue(ctx, p_proto));
    const p_ctor = unsafe { JS_NewCFunction2(ctx, qjs_plugin_ctor, "Plugin", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, p_ctor, p_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Plugin", p_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, p_proto);

    // 1e. MimeType
    if (g_mime_type_class_id == 0) * = JS_NewClassID(rt, &g_mime_type_class_id);
    let mt_def = JSClassDef{
        class_name: "MimeType",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_mime_type_class_id, &mt_def);
    webidlRegisterDescriptor(g_mime_type_class_id, 0, "MimeType");
    const mt_proto = JS_NewObject(ctx);
    webidlDefineGetterSetter(ctx, mt_proto, "type", qjs_mime_type_get_type, null);
    webidlDefineGetterSetter(ctx, mt_proto, "description", qjs_mime_type_get_description, null);
    webidlDefineGetterSetter(ctx, mt_proto, "suffixes", qjs_mime_type_get_suffixes, null);
    webidlDefineGetterSetter(ctx, mt_proto, "enabledPlugin", qjs_mime_type_get_enabled_plugin, null);
    webidlDefineToStringTag(ctx, mt_proto, "MimeType");
    JS_SetClassProto(ctx, g_mime_type_class_id, JS_DupValue(ctx, mt_proto));
    const mt_ctor = unsafe { JS_NewCFunction2(ctx, qjs_mime_type_ctor, "MimeType", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mt_ctor, mt_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "MimeType", mt_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mt_proto);

    const nav_inst = JS_NewObjectClass(ctx, g_navigator_class_id);
    if (!jsIsException(nav_inst)) {
        // QuickJS opaque object freed in GC finalizer.
        if (nav_data := unsafe { std.heap.c_allocator.create(NavigatorData) } catch null) {
            nav_data.* = NavigatorData{
                user_activation: jsUndefined(),
                plugins: jsUndefined(),
                mime_types: jsUndefined(),
            };
            * = unsafe { JS_SetOpaque(nav_inst, @ptrCast(nav_data)) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "navigator", nav_inst, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE); }
        } else {
            JS_FreeValue(ctx, nav_inst);
        }
    }

    // 2. ScreenOrientation (inherits EventTarget.prototype)
    if (g_screenorientation_class_id == 0) * = JS_NewClassID(rt, &g_screenorientation_class_id);
    let so_def = JSClassDef{
        class_name: "ScreenOrientation",
        finalizer: qjs_screenorientation_finalizer,
        gc_mark: qjs_screenorientation_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_screenorientation_class_id, &so_def);
    webidlRegisterDescriptor(g_screenorientation_class_id, 0, "ScreenOrientation");
    const so_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, so_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, so_proto, "angle", qjs_screenorientation_get_angle, null);
    webidlDefineGetterSetter(ctx, so_proto, "type", qjs_screenorientation_get_type, null);
    webidlDefineGetterSetter(ctx, so_proto, "onchange", qjs_screenorientation_get_onchange, qjs_screenorientation_set_onchange);
    webidlDefineMethod(ctx, so_proto, "lock", qjs_screenorientation_lock, 1);
    webidlDefineMethod(ctx, so_proto, "unlock", qjs_screenorientation_unlock, 0);
    webidlDefineToStringTag(ctx, so_proto, "ScreenOrientation");
    JS_SetClassProto(ctx, g_screenorientation_class_id, JS_DupValue(ctx, so_proto));

    const so_ctor = unsafe { JS_NewCFunction2(ctx, qjs_screenorientation_ctor, "ScreenOrientation", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, so_ctor, so_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "ScreenOrientation", so_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, so_proto);

    let so_inst = jsNull();
    const so_obj = JS_NewObjectClass(ctx, g_screenorientation_class_id);
    if (!jsIsException(so_obj)) {
        // QuickJS opaque object freed in GC finalizer.
        if (so_data := unsafe { std.heap.c_allocator.create(ScreenOrientationData) } catch null) {
            so_data.* = ScreenOrientationData{ onchange: jsNull() };
            * = unsafe { JS_SetOpaque(so_obj, @ptrCast(so_data)) };
            so_inst = so_obj;
        } else {
            JS_FreeValue(ctx, so_obj);
        }
    }

    // 3. Screen (inherits EventTarget.prototype)
    if (g_screen_class_id == 0) * = JS_NewClassID(rt, &g_screen_class_id);
    let scr_def = JSClassDef{
        class_name: "Screen",
        finalizer: qjs_screen_finalizer,
        gc_mark: qjs_screen_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_screen_class_id, &scr_def);
    webidlRegisterDescriptor(g_screen_class_id, 0, "Screen");
    const scr_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, scr_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, scr_proto, "width", qjs_screen_get_width, null);
    webidlDefineGetterSetter(ctx, scr_proto, "height", qjs_screen_get_height, null);
    webidlDefineGetterSetter(ctx, scr_proto, "availWidth", qjs_screen_get_avail_width, null);
    webidlDefineGetterSetter(ctx, scr_proto, "availHeight", qjs_screen_get_avail_height, null);
    webidlDefineGetterSetter(ctx, scr_proto, "colorDepth", qjs_screen_get_color_depth, null);
    webidlDefineGetterSetter(ctx, scr_proto, "pixelDepth", qjs_screen_get_pixel_depth, null);
    webidlDefineGetterSetter(ctx, scr_proto, "orientation", qjs_screen_get_orientation, null);
    webidlDefineToStringTag(ctx, scr_proto, "Screen");
    JS_SetClassProto(ctx, g_screen_class_id, JS_DupValue(ctx, scr_proto));

    const scr_ctor = unsafe { JS_NewCFunction2(ctx, qjs_screen_ctor, "Screen", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, scr_ctor, scr_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "Screen", scr_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, scr_proto);

    const scr_inst = JS_NewObjectClass(ctx, g_screen_class_id);
    if (!jsIsException(scr_inst)) {
        // QuickJS opaque object freed in GC finalizer.
        if (scr_data := unsafe { std.heap.c_allocator.create(ScreenData) } catch null) {
            scr_data.* = ScreenData{ orientation: so_inst };
            * = unsafe { JS_SetOpaque(scr_inst, @ptrCast(scr_data)) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "screen", scr_inst, JS_PROP_C_W_E); }
        } else {
            JS_FreeValue(ctx, so_inst);
            JS_FreeValue(ctx, scr_inst);
        }
    } else {
        JS_FreeValue(ctx, so_inst);
    }

    // 4. MediaQueryList (inherits EventTarget.prototype)
    if (g_mediaquerylist_class_id == 0) * = JS_NewClassID(rt, &g_mediaquerylist_class_id);
    let mql_def = JSClassDef{
        class_name: "MediaQueryList",
        finalizer: qjs_mediaquerylist_finalizer,
        gc_mark: qjs_mediaquerylist_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_mediaquerylist_class_id, &mql_def);
    webidlRegisterDescriptor(g_mediaquerylist_class_id, 0, "MediaQueryList");
    const mql_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(et_proto) && !jsIsException(et_proto) && et_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, mql_proto, et_proto);
    }
    webidlDefineGetterSetter(ctx, mql_proto, "media", qjs_mediaquerylist_get_media, null);
    webidlDefineGetterSetter(ctx, mql_proto, "matches", qjs_mediaquerylist_get_matches, null);
    webidlDefineGetterSetter(ctx, mql_proto, "onchange", qjs_mediaquerylist_get_onchange, qjs_mediaquerylist_set_onchange);
    webidlDefineMethod(ctx, mql_proto, "addListener", qjs_mediaquerylist_add_listener, 1);
    webidlDefineMethod(ctx, mql_proto, "removeListener", qjs_mediaquerylist_remove_listener, 1);
    webidlDefineToStringTag(ctx, mql_proto, "MediaQueryList");
    JS_SetClassProto(ctx, g_mediaquerylist_class_id, JS_DupValue(ctx, mql_proto));

    const mql_ctor = unsafe { JS_NewCFunction2(ctx, qjs_mediaquerylist_ctor, "MediaQueryList", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mql_ctor, mql_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "MediaQueryList", mql_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mql_proto);

    // 5. MediaQueryListEvent (inherits Event.prototype)
    if (g_mediaquerylistevent_class_id == 0) * = JS_NewClassID(rt, &g_mediaquerylistevent_class_id);
    let mqle_def = JSClassDef{
        class_name: "MediaQueryListEvent",
        finalizer: qjs_mediaquerylistevent_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_mediaquerylistevent_class_id, &mqle_def);
    webidlRegisterDescriptor(g_mediaquerylistevent_class_id, 0, "MediaQueryListEvent");
    const mqle_proto = JS_NewObject(ctx);
    if (!jsIsUndefined(ev_proto) && !jsIsException(ev_proto) && ev_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, mqle_proto, ev_proto);
    }
    webidlDefineGetterSetter(ctx, mqle_proto, "media", qjs_mediaquerylistevent_get_media, null);
    webidlDefineGetterSetter(ctx, mqle_proto, "matches", qjs_mediaquerylistevent_get_matches, null);
    webidlDefineToStringTag(ctx, mqle_proto, "MediaQueryListEvent");
    JS_SetClassProto(ctx, g_mediaquerylistevent_class_id, JS_DupValue(ctx, mqle_proto));

    const mqle_ctor = unsafe { JS_NewCFunction2(ctx, qjs_mediaquerylistevent_ctor, "MediaQueryListEvent", 1, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, mqle_ctor, mqle_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "MediaQueryListEvent", mqle_ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, mqle_proto);

    // 6. matchMedia
    webidlDefineMethod(ctx, global_obj, "matchMedia", qjs_match_media, 1);
}
