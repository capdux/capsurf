// src/js/impl/html_reflect_impl.cp
// Generic WebIDL attribute reflection helpers for HTML/SVG elements (Phase 1320B)

import {
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_GetPropertyStr,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_FreeValue,
    jsInt,
    jsBool,
    jsUndefined,
    jsNull,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../qjs_engine.cp";
import { webidlThrowTypeError } from "../webidl_runtime.cp";

fn callElGetAttr(ctx: *JSContext, this_val: JSValue, attr: []const u8): JSValue {
    const f = JS_GetPropertyStr(ctx, this_val, "getAttribute");
    defer JS_FreeValue(ctx, f);
    let args: [1]JSValue = [jsNewString(ctx, attr)];
    defer JS_FreeValue(ctx, args[0]);
    return JS_Call(ctx, f, this_val, 1, &args);
}

fn callElSetAttr(ctx: *JSContext, this_val: JSValue, attr: []const u8, val_js: JSValue) {
    const f = JS_GetPropertyStr(ctx, this_val, "setAttribute");
    defer JS_FreeValue(ctx, f);
    let args: [2]JSValue = [jsNewString(ctx, attr), val_js];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, this_val, 2, &args);
    JS_FreeValue(ctx, res);
}

fn callElRemoveAttr(ctx: *JSContext, this_val: JSValue, attr: []const u8) {
    const f = JS_GetPropertyStr(ctx, this_val, "removeAttribute");
    defer JS_FreeValue(ctx, f);
    let args: [1]JSValue = [jsNewString(ctx, attr)];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, this_val, 1, &args);
    JS_FreeValue(ctx, res);
}

fn callElHasAttr(ctx: *JSContext, this_val: JSValue, attr: []const u8): bool {
    const f = JS_GetPropertyStr(ctx, this_val, "hasAttribute");
    defer JS_FreeValue(ctx, f);
    let args: [1]JSValue = [jsNewString(ctx, attr)];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, this_val, 1, &args);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return JS_ToBool(ctx, res) > 0;
}

pub fn htmlReflectGetStr(ctx: *JSContext, this_val: JSValue, attr: []const u8): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const res = callElGetAttr(ctx, this_val, attr);
    if (jsIsException(res)) return res;
    if (jsIsNull(res) || jsIsUndefined(res)) {
        JS_FreeValue(ctx, res);
        return jsNewString(ctx, "");
    }
    return res;
}

pub fn htmlReflectSetStr(ctx: *JSContext, this_val: JSValue, attr: []const u8, val: JSValue): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return jsUndefined();
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    const js_s = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, js_s);
    callElSetAttr(ctx, this_val, attr, js_s);
    return jsUndefined();
}

pub fn htmlReflectGetBool(ctx: *JSContext, this_val: JSValue, attr: []const u8): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(callElHasAttr(ctx, this_val, attr));
}

pub fn htmlReflectSetBool(ctx: *JSContext, this_val: JSValue, attr: []const u8, val: JSValue): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (JS_ToBool(ctx, val) > 0) {
        const empty = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty);
        callElSetAttr(ctx, this_val, attr, empty);
    } else {
        callElRemoveAttr(ctx, this_val, attr);
    }
    return jsUndefined();
}

pub fn htmlReflectGetInt(ctx: *JSContext, this_val: JSValue, attr: []const u8, def_val: i32): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const res = callElGetAttr(ctx, this_val, attr);
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return jsInt(def_val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, res, 0);
    if (ptr == null) return jsInt(def_val);
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trim(u8, unsafe { ptr.?[0..len] }, " \t\n\r\x0c");
    if (s.len == 0) return jsInt(def_val);
    let i: usize = 0;
    if (s[0] == '+' || s[0] == '-') i = 1;
    let end = i;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) {}
    if (end == i) return jsInt(def_val);
    const parsed = std.fmt.parseInt(i32, s[0..end], 10) catch return jsInt(def_val);
    return jsInt(parsed);
}

pub fn htmlReflectSetInt(ctx: *JSContext, this_val: JSValue, attr: []const u8, val: JSValue): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, val);
    let buf: [32]u8 = undefined;
    const formatted = std.fmt.bufPrint(buf[0..], "{d}", .{n}) catch return jsUndefined();
    const js_s = jsNewString(ctx, formatted);
    defer JS_FreeValue(ctx, js_s);
    callElSetAttr(ctx, this_val, attr, js_s);
    return jsUndefined();
}

pub fn htmlReflectGetUInt(ctx: *JSContext, this_val: JSValue, attr: []const u8, def_val: i32): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    const res = callElGetAttr(ctx, this_val, attr);
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return jsInt(def_val);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, res, 0);
    if (ptr == null) return jsInt(def_val);
    defer JS_FreeCString(ctx, ptr);
    const s = std.mem.trimStart(u8, unsafe { ptr.?[0..len] }, " \t\n\r\x0c");
    let end: usize = 0;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) {}
    if (end == 0) return jsInt(def_val);
    const parsed = std.fmt.parseInt(i64, s[0..end], 10) catch return jsInt(def_val);
    if (parsed < 0 || parsed > 2147483647) return jsInt(def_val);
    return jsInt(@as(i32, @intCast(parsed)));
}

pub fn htmlReflectSetUInt(ctx: *JSContext, this_val: JSValue, attr: []const u8, val: JSValue, def_val: i32): JSValue {
    if (this_val.tag != JS_TAG_OBJECT) return webidlThrowTypeError(ctx, "Illegal invocation");
    let f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &f, val);
    let u_val: i32 = def_val;
    if (!std.math.isNan(f) && !std.math.isInf(f)) {
        const trunc = @trunc(f);
        const mod_val = @mod(trunc, 4294967296.0);
        const norm_u: i64 = if (mod_val < 0.0) @as(i64, @intFromFloat(mod_val + 4294967296.0)) else @as(i64, @intFromFloat(mod_val));
        if (norm_u >= 0 && norm_u <= 2147483647) {
            u_val = @as(i32, @intCast(norm_u));
        }
    }
    let buf: [32]u8 = undefined;
    const formatted = std.fmt.bufPrint(buf[0..], "{d}", .{u_val}) catch return jsUndefined();
    const js_s = jsNewString(ctx, formatted);
    defer JS_FreeValue(ctx, js_s);
    callElSetAttr(ctx, this_val, attr, js_s);
    return jsUndefined();
}
