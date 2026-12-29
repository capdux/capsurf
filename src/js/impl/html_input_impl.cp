// src/js/impl/html_input_impl.cp
// Native CP implementation for HTMLInputElement (aligned with src/js/shim/element/forms/input.js, validity.js, selection.js)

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
    JS_IsFunction,
    JS_IsArray,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewAtom,
    JS_FreeAtom,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewCFunction2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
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
    JS_PROP_CONFIGURABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_WRITABLE,
    JS_PROP_C_W_E,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    jsInt,
    jsFloat,
    jsBool,
    jsNull,
    jsUndefined,
    jsNewString,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
    jsException,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
    webidlToBoolean,
} from "../webidl_runtime.cp";
import {
    htmlReflectGetStr,
    htmlReflectSetStr,
    htmlReflectGetBool,
    htmlReflectSetBool,
    htmlReflectGetUInt,
    htmlReflectSetUInt,
} from "./html_reflect_impl.cp";

@c {
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_CallConstructor2(ctx: *JSContext, func_obj: JSValue, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
}

pub let g_input_realm_state_class_id: u32 = 0;
pub let g_html_input_element_class_id: u32 = 0;

struct InputRealmState {
    validity_cache: JSValue,
    orig_set_attr: JSValue,
    orig_remove_attr: JSValue,
    ctor: JSValue,
}

@c fn qjs_input_realm_state_gc_mark(
    rt: *JSRuntime,
    val: JSValue,
    mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?,
) {
    if (ptr := JS_GetOpaque(val, g_input_realm_state_class_id)) {
        const s = unsafe { @as(*InputRealmState, @ptrCast(ptr)) };
        JS_MarkValue(rt, s.validity_cache, mark_func);
        JS_MarkValue(rt, s.orig_set_attr, mark_func);
        JS_MarkValue(rt, s.orig_remove_attr, mark_func);
        JS_MarkValue(rt, s.ctor, mark_func);
    }
}

@c fn qjs_input_realm_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_input_realm_state_class_id)) {
        const s = unsafe { @as(*InputRealmState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, s.validity_cache);
        JS_FreeValueRT(rt, s.orig_set_attr);
        JS_FreeValueRT(rt, s.orig_remove_attr);
        JS_FreeValueRT(rt, s.ctor);
        unsafe { std.heap.c_allocator.destroy(s); }
    }
}

// ============================================================================
// JS Value & String Helpers
// ============================================================================

fn isObjectOrFunction(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn jsCall0(ctx: *JSContext, func: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_Call(ctx, func, this_val, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn jsCall1(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return JS_Call(ctx, func, this_val, 1, unsafe { @ptrCast(&args[0]) });
}

fn jsCall2(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return JS_Call(ctx, func, this_val, 2, unsafe { @ptrCast(&args[0]) });
}

fn jsNewGlobalInstance0(ctx: *JSContext, ctor_name: [*:0]const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    return JS_CallConstructor(ctx, ctor, 0, unsafe { @ptrCast(&dummy[0]) });
}

fn jsNewGlobalInstance1(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
}

fn jsNewGlobalInstance2(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return JS_CallConstructor(ctx, ctor, 2, unsafe { @ptrCast(&args[0]) });
}

fn getRealmState(ctx: *JSContext): (*InputRealmState)? {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_input_realm_state") };
    defer JS_FreeValue(ctx, holder);
    if (ptr := JS_GetOpaque(holder, g_input_realm_state_class_id)) {
        return unsafe { @as(*InputRealmState, @ptrCast(ptr)) };
    }
    return null;
}

fn jsValToList(ctx: *JSContext, val: JSValue): OwnedBytes {
    let list = OwnedBytes.init(std.heap.c_allocator);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return list;
    defer JS_FreeCString(ctx, ptr);
    if (len > 0) {
        list.appendSlice(unsafe { ptr.?[0..len] }) catch {};
    }
    return list;
}

fn getAttrList(ctx: *JSContext, el: JSValue, attr: []const u8, has_out: *bool): OwnedBytes {
    const v = getAttrVal(ctx, el, attr);
    defer JS_FreeValue(ctx, v);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        has_out.* = false;
        return OwnedBytes.init(std.heap.c_allocator);
    }
    has_out.* = true;
    return jsValToList(ctx, v);
}

fn jsValToAlloc(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const buf = unsafe { std.heap.c_allocator.alloc(u8, len) } catch return null;
    if (len > 0) {
        @memcpy(buf, unsafe { ptr.?[0..len] });
    }
    return buf;
}

fn jsValToSlice(ctx: *JSContext, val: JSValue, buf: []u8): usize {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return 0;
    defer JS_FreeCString(ctx, ptr);
    const copy_len = @min(len, buf.len);
    if (copy_len > 0) {
        @memcpy(buf[0..copy_len], unsafe { ptr.?[0..copy_len] });
    }
    return copy_len;
}

fn asciiLowerSlice(src: []const u8, dst: []u8): []const u8 {
    const n = @min(src.len, dst.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const c = src[i];
        dst[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return dst[0..n];
}

fn asciiLowerAlloc(src: []const u8): ([]u8)? {
    let buf = unsafe { std.heap.c_allocator.alloc(u8, src.len) } catch return null;
    let i: usize = 0;
    while (i < src.len) : (i += 1) {
        const c = src[i];
        buf[i] = if (c >= 'A' && c <= 'Z') c + 32 else c;
    }
    return buf;
}

fn trimAsciiWs(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end) {
        const c = s[start];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C) {
            start += 1;
        } else {
            break;
        }
    }
    while (end > start) {
        const c = s[end - 1];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0C) {
            end -= 1;
        } else {
            break;
        }
    }
    return s[start..end];
}

fn callMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    const f = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    return jsCall0(ctx, f, obj);
}

fn callMethod1(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue): JSValue {
    const f = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    return jsCall1(ctx, f, obj, a0);
}

fn callMethod2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const f = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    return jsCall2(ctx, f, obj, a0, a1);
}

fn argAt(argc: i32, argv: [*]const JSValue!, idx: i32): JSValue {
    if (idx < 0 || idx >= argc) return jsUndefined();
    return unsafe { argv[@as(usize, @intCast(idx))] };
}

fn toConstOpt(s: ([]u8)?): ([]const u8)? {
    if (v := s) return v;
    return null;
}

fn getAttrVal(ctx: *JSContext, el: JSValue, attr: []const u8): JSValue {
    const js_a = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, js_a);
    return callMethod1(ctx, el, "getAttribute", js_a);
}

fn hasAttrBool(ctx: *JSContext, el: JSValue, attr: []const u8): bool {
    const js_a = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, js_a);
    const res = callMethod1(ctx, el, "hasAttribute", js_a);
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn setAttrStr(ctx: *JSContext, el: JSValue, attr: []const u8, val: []const u8) {
    const js_a = jsNewString(ctx, attr);
    const js_v = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, js_a);
    defer JS_FreeValue(ctx, js_v);
    const f = unsafe { JS_GetPropertyStr(ctx, el, "setAttribute") };
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        const res = jsCall2(ctx, f, el, js_a, js_v);
        JS_FreeValue(ctx, res);
    }
}

fn setAttrJsVal(ctx: *JSContext, el: JSValue, attr: []const u8, js_v: JSValue) {
    const js_a = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, js_a);
    const f = unsafe { JS_GetPropertyStr(ctx, el, "setAttribute") };
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        const res = jsCall2(ctx, f, el, js_a, js_v);
        JS_FreeValue(ctx, res);
    }
}

fn removeAttr(ctx: *JSContext, el: JSValue, attr: []const u8) {
    const js_a = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, js_a);
    const res = callMethod1(ctx, el, "removeAttribute", js_a);
    JS_FreeValue(ctx, res);
}

fn getPropStrVal(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): JSValue {
    return unsafe { JS_GetPropertyStr(ctx, obj, prop) };
}

fn setPropStrVal(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, val: JSValue) {
    unsafe { * = JS_SetPropertyStr(ctx, obj, prop, val); }
}

fn getPropBool(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): bool {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    return JS_ToBool(ctx, v) > 0;
}

fn getPropU32(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8): u32 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return 0;
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, v) < 0 || n < 0) return 0;
    return @as(u32, @intCast(n));
}

fn getTagLower(ctx: *JSContext, el: JSValue, buf: []u8): []const u8 {
    if (!isObjectOrFunction(el)) return "";
    let tv = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    if (jsIsUndefined(tv) || jsIsNull(tv)) {
        JS_FreeValue(ctx, tv);
        tv = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return "";
    let raw_buf: [64]u8 = [0; 64];
    const n = jsValToSlice(ctx, tv, raw_buf[0..]);
    return asciiLowerSlice(raw_buf[0..n], buf);
}

fn isSameJsObject(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (!isObjectOrFunction(a) || !isObjectOrFunction(b)) return false;
    const na = unsafe { JS_GetPropertyStr(ctx, a, "_nid") };
    const nb = unsafe { JS_GetPropertyStr(ctx, b, "_nid") };
    defer JS_FreeValue(ctx, na);
    defer JS_FreeValue(ctx, nb);
    if (!jsIsUndefined(na) && !jsIsNull(na) && !jsIsUndefined(nb) && !jsIsNull(nb)) {
        let ia: i32 = 0;
        let ib: i32 = 0;
        if (JS_ToInt32(ctx, &ia, na) >= 0 && JS_ToInt32(ctx, &ib, nb) >= 0 && ia > 0) {
            return ia == ib;
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    const is_fn = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "is") };
    defer JS_FreeValue(ctx, is_fn);
    if (JS_IsFunction(ctx, is_fn)) {
        const res = jsCall2(ctx, is_fn, obj_ctor, a, b);
        defer JS_FreeValue(ctx, res);
        return JS_ToBool(ctx, res) > 0;
    }
    return false;
}

// ============================================================================
// Input Type Normalization & Value Mode
// ============================================================================

const InputValueMode = enum {
    value,
    default,
    default_on,
    filename,
};

fn isValidInputType(lower: []const u8): bool {
    if (std.mem.eql(u8, lower, "button")) return true;
    if (std.mem.eql(u8, lower, "checkbox")) return true;
    if (std.mem.eql(u8, lower, "color")) return true;
    if (std.mem.eql(u8, lower, "date")) return true;
    if (std.mem.eql(u8, lower, "datetime-local")) return true;
    if (std.mem.eql(u8, lower, "email")) return true;
    if (std.mem.eql(u8, lower, "file")) return true;
    if (std.mem.eql(u8, lower, "hidden")) return true;
    if (std.mem.eql(u8, lower, "image")) return true;
    if (std.mem.eql(u8, lower, "month")) return true;
    if (std.mem.eql(u8, lower, "number")) return true;
    if (std.mem.eql(u8, lower, "password")) return true;
    if (std.mem.eql(u8, lower, "radio")) return true;
    if (std.mem.eql(u8, lower, "range")) return true;
    if (std.mem.eql(u8, lower, "reset")) return true;
    if (std.mem.eql(u8, lower, "search")) return true;
    if (std.mem.eql(u8, lower, "submit")) return true;
    if (std.mem.eql(u8, lower, "tel")) return true;
    if (std.mem.eql(u8, lower, "text")) return true;
    if (std.mem.eql(u8, lower, "time")) return true;
    if (std.mem.eql(u8, lower, "url")) return true;
    if (std.mem.eql(u8, lower, "week")) return true;
    return false;
}

fn normalizeInputTypeLen(raw: []const u8, out_buf: []u8): usize {
    if (raw.len > 0 && raw.len <= 64) {
        let lower_buf: [64]u8 = [0; 64];
        const lowered = asciiLowerSlice(raw, lower_buf[0..]);
        const trimmed = trimAsciiWs(lowered);
        if (isValidInputType(trimmed) && trimmed.len <= out_buf.len) {
            @memcpy(out_buf[0..trimmed.len], trimmed);
            return trimmed.len;
        }
    }
    @memcpy(out_buf[0..4], "text");
    return 4;
}

fn normalizeInputTypeStr(raw: []const u8, out_buf: []u8): []const u8 {
    return out_buf[0..normalizeInputTypeLen(raw, out_buf)];
}

fn getElNormalizedTypeLen(ctx: *JSContext, el: JSValue, out_buf: []u8): usize {
    const tv = getAttrVal(ctx, el, "type");
    defer JS_FreeValue(ctx, tv);
    if (!jsIsNull(tv) && !jsIsUndefined(tv)) {
        let raw_buf: [64]u8 = [0; 64];
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
        if (ptr != null) {
            defer JS_FreeCString(ctx, ptr);
            if (len > 0 && len <= raw_buf.len) {
                @memcpy(raw_buf[0..len], unsafe { ptr.?[0..len] });
                return normalizeInputTypeLen(raw_buf[0..len], out_buf);
            }
        }
    }
    @memcpy(out_buf[0..4], "text");
    return 4;
}

fn getElNormalizedType(ctx: *JSContext, el: JSValue, out_buf: []u8): []const u8 {
    return out_buf[0..getElNormalizedTypeLen(ctx, el, out_buf)];
}

fn getInputValueMode(t: []const u8): InputValueMode {
    if (std.mem.eql(u8, t, "checkbox") || std.mem.eql(u8, t, "radio")) return .default_on;
    if (std.mem.eql(u8, t, "file")) return .filename;
    if (
        std.mem.eql(u8, t, "hidden") ||
        std.mem.eql(u8, t, "submit") ||
        std.mem.eql(u8, t, "reset") ||
        std.mem.eql(u8, t, "image") ||
        std.mem.eql(u8, t, "button")
    ) {
        return .default;
    }
    return .value;
}

fn isSelectableInputType(t: []const u8): bool {
    return std.mem.eql(u8, t, "text") ||
        std.mem.eql(u8, t, "search") ||
        std.mem.eql(u8, t, "url") ||
        std.mem.eql(u8, t, "tel") ||
        std.mem.eql(u8, t, "password");
}

fn isSteppableInputType(t: []const u8): bool {
    return std.mem.eql(u8, t, "number") ||
        std.mem.eql(u8, t, "range") ||
        std.mem.eql(u8, t, "date") ||
        std.mem.eql(u8, t, "month") ||
        std.mem.eql(u8, t, "week") ||
        std.mem.eql(u8, t, "time") ||
        std.mem.eql(u8, t, "datetime-local");
}

fn acceptsValueAsDateType(t: []const u8): bool {
    return std.mem.eql(u8, t, "date") ||
        std.mem.eql(u8, t, "month") ||
        std.mem.eql(u8, t, "week") ||
        std.mem.eql(u8, t, "time");
}

// ============================================================================
// Date / Time / Number Parsing & Serialization (aligned with validity.js)
// ============================================================================

const MS_PER_SECOND: f64 = 1000.0;
const MS_PER_MINUTE: f64 = 60.0 * 1000.0;
const MS_PER_HOUR: f64 = 60.0 * 60.0 * 1000.0;
const MS_PER_DAY: f64 = 24.0 * 60.0 * 60.0 * 1000.0;
const MS_PER_WEEK: f64 = 7.0 * 24.0 * 60.0 * 60.0 * 1000.0;
const STEP_ALIGNMENT_EPSILON: f64 = 1.0e-9;
const MONTH_VALUE_EPOCH_YEAR: i64 = 1970;

fn stepDefaultForType(t: []const u8): f64 {
    if (std.mem.eql(u8, t, "date")) return MS_PER_DAY;
    if (std.mem.eql(u8, t, "month")) return 1.0;
    if (std.mem.eql(u8, t, "week")) return MS_PER_WEEK;
    if (std.mem.eql(u8, t, "time") || std.mem.eql(u8, t, "datetime-local")) return MS_PER_MINUTE;
    return 1.0;
}

fn stepScaleForType(t: []const u8): f64 {
    if (std.mem.eql(u8, t, "date")) return MS_PER_DAY;
    if (std.mem.eql(u8, t, "week")) return MS_PER_WEEK;
    if (std.mem.eql(u8, t, "time") || std.mem.eql(u8, t, "datetime-local")) return MS_PER_SECOND;
    return 1.0;
}

fn stepBaseDefaultForType(t: []const u8): f64 {
    if (std.mem.eql(u8, t, "week")) return -3.0 * MS_PER_DAY;
    return 0.0;
}

fn isLeapYear(y: i64): bool {
    return (@mod(y, 4) == 0 && @mod(y, 100) != 0) || @mod(y, 400) == 0;
}

fn daysInMonth(y: i64, m: i64): i64 {
    if (m == 1 || m == 3 || m == 5 || m == 7 || m == 8 || m == 10 || m == 12) return 31;
    if (m == 4 || m == 6 || m == 9 || m == 11) return 30;
    if (m == 2) return if (isLeapYear(y)) 29 else 28;
    return 0;
}

// Civil date to days since 1970-01-01 (Howard Hinnant's algorithm)
fn daysFromCivil(y_in: i64, m_in: i64, d: i64): i64 {
    let y = y_in;
    if (m_in <= 2) y -= 1;
    const era: i64 = if (y >= 0) @divTrunc(y, 400) else @divTrunc(y - 399, 400);
    const yoe: i64 = y - era * 400;
    const m_adj: i64 = if (m_in > 2) m_in - 3 else m_in + 9;
    const doy: i64 = @divTrunc(153 * m_adj + 2, 5) + d - 1;
    const doe: i64 = yoe * 365 + @divTrunc(yoe, 4) - @divTrunc(yoe, 100) + doy;
    return era * 146097 + doe - 719468;
}

struct CivilDate {
    year: i64,
    month: i64,
    day: i64,
}

fn civilFromDays(z_in: i64): CivilDate {
    const z = z_in + 719468;
    const era: i64 = if (z >= 0) @divTrunc(z, 146097) else @divTrunc(z - 146096, 146097);
    const doe: i64 = z - era * 146097;
    const yoe: i64 = @divTrunc(doe - @divTrunc(doe, 1460) + @divTrunc(doe, 36524) - @divTrunc(doe, 146096), 365);
    const y_raw: i64 = yoe + era * 400;
    const doy: i64 = doe - (365 * yoe + @divTrunc(yoe, 4) - @divTrunc(yoe, 100));
    const mp: i64 = @divTrunc(5 * doy + 2, 153);
    const d: i64 = doy - @divTrunc(153 * mp + 2, 5) + 1;
    const m: i64 = if (mp < 10) mp + 3 else mp - 9;
    const year: i64 = if (m <= 2) y_raw + 1 else y_raw;
    return CivilDate{ year: year, month: m, day: d };
}

// 0 = Sunday, 1 = Monday, ..., 6 = Saturday
fn dayOfWeekFromDays(days: i64): i64 {
    return @mod(days + 4, 7);
}

fn isDigits(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

fn parseUint(s: []const u8): i64? {
    if (!isDigits(s)) return null;
    return std.fmt.parseInt(i64, s, 10) catch null;
}

fn isValidYMD(y: i64, m: i64, d: i64): bool {
    if (y < 1) return false;
    if (m < 1 || m > 12) return false;
    if (d < 1 || d > daysInMonth(y, m)) return false;
    return true;
}

fn weeksInISOYear(y: i64): i64 {
    const jan1 = dayOfWeekFromDays(daysFromCivil(y, 1, 1));
    if (jan1 == 4 || (isLeapYear(y) && jan1 == 3)) return 53;
    return 52;
}

fn isoWeekMondayDays(y: i64, w: i64): i64 {
    const jan4 = daysFromCivil(y, 1, 4);
    const jan4_dow = dayOfWeekFromDays(jan4);
    const iso_day: i64 = if (jan4_dow == 0) 7 else jan4_dow;
    const week1_monday = jan4 - (iso_day - 1);
    return week1_monday + (w - 1) * 7;
}

fn parseInputDate(s: []const u8): f64? {
    const d1 = std.mem.indexOfScalar(u8, s, '-') ?? return null;
    if (d1 < 4) return null;
    if (s.len != d1 + 6) return null;
    if (s[d1 + 3] != '-') return null;
    const y = parseUint(s[0..d1]) ?? return null;
    const mo = parseUint(s[d1 + 1 .. d1 + 3]) ?? return null;
    const d = parseUint(s[d1 + 4 .. d1 + 6]) ?? return null;
    if (!isValidYMD(y, mo, d)) return null;
    return @as(f64, @floatFromInt(daysFromCivil(y, mo, d))) * MS_PER_DAY;
}

fn parseInputMonth(s: []const u8): f64? {
    const d1 = std.mem.indexOfScalar(u8, s, '-') ?? return null;
    if (d1 < 4 || s.len != d1 + 3) return null;
    const y = parseUint(s[0..d1]) ?? return null;
    const mo = parseUint(s[d1 + 1 .. d1 + 3]) ?? return null;
    if (y < 1 || mo < 1 || mo > 12) return null;
    return @as(f64, @floatFromInt((y - MONTH_VALUE_EPOCH_YEAR) * 12 + (mo - 1)));
}

fn parseInputWeek(s: []const u8): f64? {
    const d1 = std.mem.indexOfScalar(u8, s, '-') ?? return null;
    if (d1 < 4 || s.len != d1 + 4) return null;
    if (s[d1 + 1] != 'W') return null;
    const y = parseUint(s[0..d1]) ?? return null;
    const w = parseUint(s[d1 + 2 .. d1 + 4]) ?? return null;
    if (y < 1 || w < 1 || w > weeksInISOYear(y)) return null;
    return @as(f64, @floatFromInt(isoWeekMondayDays(y, w))) * MS_PER_DAY;
}

fn parseInputTime(s: []const u8): f64? {
    if (s.len < 5) return null;
    if (s[2] != ':') return null;
    const h = parseUint(s[0..2]) ?? return null;
    const mi = parseUint(s[3..5]) ?? return null;
    let sec: i64 = 0;
    let ms: i64 = 0;
    if (s.len > 5) {
        if (s[5] != ':' || s.len < 8) return null;
        sec = parseUint(s[6..8]) ?? return null;
        if (s.len > 8) {
            if (s[8] != '.' || s.len < 10 || s.len > 12) return null;
            const frac_str = s[9..];
            const frac = parseUint(frac_str) ?? return null;
            if (frac_str.len == 1) ms = frac * 100;
            else if (frac_str.len == 2) ms = frac * 10;
            else ms = frac;
        }
    }
    if (h > 23 || mi > 59 || sec > 59) return null;
    return @as(f64, @floatFromInt(h)) * MS_PER_HOUR +
        @as(f64, @floatFromInt(mi)) * MS_PER_MINUTE +
        @as(f64, @floatFromInt(sec)) * MS_PER_SECOND +
        @as(f64, @floatFromInt(ms));
}

fn parseInputDateTimeLocal(s: []const u8): f64? {
    const d1 = std.mem.indexOfScalar(u8, s, '-') ?? return null;
    if (d1 < 4 || s.len < d1 + 12) return null;
    if (s[d1 + 3] != '-') return null;
    const sep = s[d1 + 6];
    if (sep != 'T' && sep != ' ') return null;
    const y = parseUint(s[0..d1]) ?? return null;
    if (y > 275760) return null;
    const mo = parseUint(s[d1 + 1 .. d1 + 3]) ?? return null;
    const d = parseUint(s[d1 + 4 .. d1 + 6]) ?? return null;
    if (!isValidYMD(y, mo, d)) return null;
    const time_ms = parseInputTime(s[d1 + 7 ..]) ?? return null;
    const total = @as(f64, @floatFromInt(daysFromCivil(y, mo, d))) * MS_PER_DAY + time_ms;
    if (!std.math.isFinite(total) || total < -8.64e15 || total > 8.64e15) return null;
    return total;
}

fn isValidNumberStr(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '-') i += 1;
    if (i >= s.len) return false;
    let has_digits = false;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        has_digits = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        let has_frac = false;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            has_frac = true;
        }
        if (!has_frac) return false;
        has_digits = true;
    }
    if (!has_digits) return false;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        let has_exp = false;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            has_exp = true;
        }
        if (!has_exp) return false;
    }
    return i == s.len;
}

fn parseInputNumber(s: []const u8): f64? {
    if (!isValidNumberStr(s)) return null;
    const n = std.fmt.parseFloat(f64, s) catch return null;
    if (!std.math.isFinite(n)) return null;
    return n;
}

fn parseInputByType(t: []const u8, s: []const u8): f64? {
    if (s.len == 0) return null;
    if (std.mem.eql(u8, t, "date")) return parseInputDate(s);
    if (std.mem.eql(u8, t, "month")) return parseInputMonth(s);
    if (std.mem.eql(u8, t, "week")) return parseInputWeek(s);
    if (std.mem.eql(u8, t, "time")) return parseInputTime(s);
    if (std.mem.eql(u8, t, "datetime-local")) return parseInputDateTimeLocal(s);
    if (std.mem.eql(u8, t, "number") || std.mem.eql(u8, t, "range")) return parseInputNumber(s);
    return null;
}

fn padInt(val: i64, width: usize, out: []u8, pos: *usize) {
    let v = val;
    if (v < 0) {
        if (pos.* < out.len) {
            out[pos.*] = '-';
            pos.* += 1;
        }
        v = -v;
    }
    let tmp: [32]u8 = [0; 32];
    const s = std.fmt.bufPrint(tmp[0..], "{d}", .{v}) catch "";
    if (s.len < width) {
        let pad = width - s.len;
        while (pad > 0) : (pad -= 1) {
            if (pos.* < out.len) {
                out[pos.*] = '0';
                pos.* += 1;
            }
        }
    }
    const n = @min(s.len, out.len - pos.*);
    if (n > 0) {
        @memcpy(out[pos.* .. pos.* + n], s[0..n]);
        pos.* += n;
    }
}

fn serializeInputDate(ms: f64, out: []u8): []const u8 {
    if (!std.math.isFinite(ms)) return "";
    const days_f = @floor(ms / MS_PER_DAY);
    if (days_f < -9007199254740991.0 || days_f > 9007199254740991.0) return "";
    const days: i64 = @intFromFloat(days_f);
    const cd = civilFromDays(days);
    let pos: usize = 0;
    padInt(cd.year, 4, out, &pos);
    if (pos < out.len) { out[pos] = '-'; pos += 1; }
    padInt(cd.month, 2, out, &pos);
    if (pos < out.len) { out[pos] = '-'; pos += 1; }
    padInt(cd.day, 2, out, &pos);
    return out[0..pos];
}

fn serializeInputMonth(n_months: f64, out: []u8): []const u8 {
    if (!std.math.isFinite(n_months)) return "";
    const total_f = @floor(n_months);
    if (total_f < -9007199254740991.0 || total_f > 9007199254740991.0) return "";
    const total: i64 = @intFromFloat(total_f);
    const y = MONTH_VALUE_EPOCH_YEAR + @divFloor(total, 12);
    const m = @mod(total, 12) + 1;
    let pos: usize = 0;
    padInt(y, 4, out, &pos);
    if (pos < out.len) { out[pos] = '-'; pos += 1; }
    padInt(m, 2, out, &pos);
    return out[0..pos];
}

fn serializeInputWeek(ms: f64, out: []u8): []const u8 {
    if (!std.math.isFinite(ms)) return "";
    const days_f = @floor(ms / MS_PER_DAY);
    if (days_f < -9007199254740991.0 || days_f > 9007199254740991.0) return "";
    const days: i64 = @intFromFloat(days_f);
    const dow0 = dayOfWeekFromDays(days);
    const iso_dow: i64 = if (dow0 == 0) 7 else dow0;
    const thursday_days = days + (4 - iso_dow);
    const cd = civilFromDays(thursday_days);
    const y = cd.year;
    const week1_monday = isoWeekMondayDays(y, 1);
    const w = @divTrunc(thursday_days - week1_monday, 7) + 1;
    let pos: usize = 0;
    padInt(y, 4, out, &pos);
    if (pos + 2 <= out.len) {
        out[pos] = '-';
        out[pos + 1] = 'W';
        pos += 2;
    }
    padInt(w, 2, out, &pos);
    return out[0..pos];
}

fn serializeInputTime(ms: f64, out: []u8): []const u8 {
    if (!std.math.isFinite(ms)) return "";
    let norm_f = @rem(@floor(ms), 86400000.0);
    if (norm_f < 0.0) norm_f += 86400000.0;
    const norm: i64 = @intFromFloat(norm_f);
    const h = @divTrunc(norm, 3600000);
    const mi = @divTrunc(@mod(norm, 3600000), 60000);
    const s = @divTrunc(@mod(norm, 60000), 1000);
    const frac = @mod(norm, 1000);
    let pos: usize = 0;
    padInt(h, 2, out, &pos);
    if (pos < out.len) { out[pos] = ':'; pos += 1; }
    padInt(mi, 2, out, &pos);
    if (s != 0 || frac != 0) {
        if (pos < out.len) { out[pos] = ':'; pos += 1; }
        padInt(s, 2, out, &pos);
    }
    if (frac != 0) {
        if (pos < out.len) { out[pos] = '.'; pos += 1; }
        padInt(frac, 3, out, &pos);
    }
    return out[0..pos];
}

fn serializeInputDateTimeLocal(ms: f64, out: []u8): []const u8 {
    if (!std.math.isFinite(ms)) return "";
    const total_f = @floor(ms);
    if (total_f < -8.64e15 || total_f > 8.64e15) return "";
    const total_ms_i: i64 = @intFromFloat(total_f);
    const day_ms: i64 = 86400000;
    const days = @divFloor(total_ms_i, day_ms);
    const norm = @mod(total_ms_i, day_ms);
    const cd = civilFromDays(days);
    if (cd.year < 1 || cd.year > 275760) return "";
    const h = @divTrunc(norm, 3600000);
    const mi = @divTrunc(@mod(norm, 3600000), 60000);
    const s = @divTrunc(@mod(norm, 60000), 1000);
    const frac = @mod(norm, 1000);
    let pos: usize = 0;
    padInt(cd.year, 4, out, &pos);
    if (pos < out.len) { out[pos] = '-'; pos += 1; }
    padInt(cd.month, 2, out, &pos);
    if (pos < out.len) { out[pos] = '-'; pos += 1; }
    padInt(cd.day, 2, out, &pos);
    if (pos < out.len) { out[pos] = 'T'; pos += 1; }
    padInt(h, 2, out, &pos);
    if (pos < out.len) { out[pos] = ':'; pos += 1; }
    padInt(mi, 2, out, &pos);
    if (s != 0 || frac != 0) {
        if (pos < out.len) { out[pos] = ':'; pos += 1; }
        padInt(s, 2, out, &pos);
    }
    if (frac != 0) {
        if (pos < out.len) { out[pos] = '.'; pos += 1; }
        padInt(frac, 3, out, &pos);
        while (pos > 0 && out[pos - 1] == '0') : (pos -= 1) {}
    }
    return out[0..pos];
}

fn serializeNumberJsLen(ctx: *JSContext, n: f64, out: []u8): usize {
    const jv = jsFloat(n);
    return jsValToSlice(ctx, jv, out);
}

fn serializeInputByTypeLen(ctx: *JSContext, t: []const u8, n: f64, out: []u8): usize {
    if (std.mem.eql(u8, t, "date")) return serializeInputDate(n, out).len;
    if (std.mem.eql(u8, t, "month")) return serializeInputMonth(n, out).len;
    if (std.mem.eql(u8, t, "week")) return serializeInputWeek(n, out).len;
    if (std.mem.eql(u8, t, "time")) return serializeInputTime(n, out).len;
    if (std.mem.eql(u8, t, "datetime-local")) return serializeInputDateTimeLocal(n, out).len;
    return serializeNumberJsLen(ctx, n, out);
}

fn jsPrecision(ctx: *JSContext, n: f64, prec: i32): f64 {
    const jv = jsFloat(n);
    const p_fn = unsafe { JS_GetPropertyStr(ctx, jv, "toPrecision") };
    defer JS_FreeValue(ctx, p_fn);
    if (JS_IsFunction(ctx, p_fn)) {
        const res = jsCall1(ctx, p_fn, jv, jsInt(prec));
        defer JS_FreeValue(ctx, res);
        let out_n: f64 = n;
        if (JS_ToFloat64(ctx, &out_n, res) >= 0) return out_n;
    }
    return n;
}

// ============================================================================
// Step & Sanitization
// ============================================================================

fn resolvedInputStep(t: []const u8, step_attr: ([]const u8)?): f64? {
    if (sa := step_attr) {
        if (std.ascii.eqlIgnoreCase(sa, "any")) return null;
        if (sa.len == 0) return stepDefaultForType(t);
        const n = std.fmt.parseFloat(f64, sa) catch return stepDefaultForType(t);
        if (!std.math.isFinite(n) || n <= 0.0) return stepDefaultForType(t);
        return n * stepScaleForType(t);
    }
    return stepDefaultForType(t);
}

fn resolvedInputStepBase(t: []const u8, min_attr: ([]const u8)?, val_attr: ([]const u8)?): f64 {
    if (ma := min_attr) {
        if (ma.len > 0) {
            if (m := parseInputByType(t, ma)) return m;
        }
    }
    if (va := val_attr) {
        if (va.len > 0) {
            if (v := parseInputByType(t, va)) return v;
        }
    }
    return stepBaseDefaultForType(t);
}

fn stripNewlinesAlloc(s: []const u8): ([]u8)? {
    let out = unsafe { std.heap.c_allocator.alloc(u8, s.len) } catch return null;
    let pos: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] != '\n' && s[i] != '\r') {
            out[pos] = s[i];
            pos += 1;
        }
    }
    if (pos == s.len) return out;
    const trimmed = unsafe { std.heap.c_allocator.realloc(out, pos) } catch return out[0..pos];
    return trimmed;
}

fn sanitizeInputValueAlloc(
    ctx: *JSContext,
    t: []const u8,
    raw: []const u8,
    multiple: bool,
    min_attr: ([]const u8)?,
    max_attr: ([]const u8)?,
    step_attr: ([]const u8)?,
): ([]u8)? {
    if (std.mem.eql(u8, t, "text") || std.mem.eql(u8, t, "search") || std.mem.eql(u8, t, "tel") || std.mem.eql(u8, t, "password")) {
        return stripNewlinesAlloc(raw);
    }
    if (std.mem.eql(u8, t, "url")) {
        const no_nl = stripNewlinesAlloc(raw) ?? return null;
        defer unsafe { std.heap.c_allocator.free(no_nl); }
        const tr = trimAsciiWs(no_nl);
        const out = unsafe { std.heap.c_allocator.alloc(u8, tr.len) } catch return null;
        @memcpy(out, tr);
        return out;
    }
    if (std.mem.eql(u8, t, "email")) {
        const no_nl = stripNewlinesAlloc(raw) ?? return null;
        defer unsafe { std.heap.c_allocator.free(no_nl); }
        if (!multiple) {
            const tr = trimAsciiWs(no_nl);
            const out = unsafe { std.heap.c_allocator.alloc(u8, tr.len) } catch return null;
            @memcpy(out, tr);
            return out;
        }
        let list = OwnedBytes.init(std.heap.c_allocator);
        let first = true;
        let it = std.mem.splitScalar(u8, no_nl, ',');
        while (part := it.next()) {
            if (!first) {
                list.appendByte(',') catch {};
            }
            first = false;
            const tr = trimAsciiWs(part);
            list.appendSlice(tr) catch {};
        }
        return list.toOwnedSlice() catch null;
    }
    if (std.mem.eql(u8, t, "number")) {
        if (parseInputNumber(raw) == null) {
            return unsafe { std.heap.c_allocator.alloc(u8, 0) } catch null;
        }
        const out = unsafe { std.heap.c_allocator.alloc(u8, raw.len) } catch return null;
        @memcpy(out, raw);
        return out;
    }
    if (std.mem.eql(u8, t, "date") || std.mem.eql(u8, t, "month") || std.mem.eql(u8, t, "week") || std.mem.eql(u8, t, "time")) {
        if (parseInputByType(t, raw) == null) {
            return unsafe { std.heap.c_allocator.alloc(u8, 0) } catch null;
        }
        const out = unsafe { std.heap.c_allocator.alloc(u8, raw.len) } catch return null;
        @memcpy(out, raw);
        return out;
    }
    if (std.mem.eql(u8, t, "datetime-local")) {
        if (ms := parseInputDateTimeLocal(raw)) {
            if (std.math.isFinite(ms)) {
                let buf: [64]u8 = [0; 64];
                const norm = serializeInputDateTimeLocal(ms, buf[0..]);
                const out = unsafe { std.heap.c_allocator.alloc(u8, norm.len) } catch return null;
                if (norm.len > 0) @memcpy(out, norm);
                return out;
            }
        }
        return unsafe { std.heap.c_allocator.alloc(u8, 0) } catch null;
    }
    if (std.mem.eql(u8, t, "range")) {
        let min_v: f64 = 0.0;
        let max_v: f64 = 100.0;
        if (ma := min_attr) {
            if (ma.len > 0) {
                if (m := parseInputNumber(ma)) min_v = m;
            }
        }
        if (mxa := max_attr) {
            if (mxa.len > 0) {
                if (m := parseInputNumber(mxa)) max_v = m;
            }
        }
        let n_opt = parseInputNumber(raw);
        let n: f64 = 0.0;
        if (nv := n_opt) {
            n = nv;
        } else {
            n = if (max_v < min_v) min_v else min_v + (max_v - min_v) / 2.0;
        }
        if (n > max_v) n = max_v;
        if (n < min_v) n = min_v;
        if (step := resolvedInputStep(t, step_attr)) {
            if (max_v >= min_v) {
                const base = resolvedInputStepBase(t, min_attr, null);
                const off = (n - base) / step;
                if (@abs(off - @round(off)) > STEP_ALIGNMENT_EPSILON) {
                    const low = base + @floor(off) * step;
                    const high = base + @ceil(off) * step;
                    let cand = if (n - low < high - n) low else high;
                    if (cand > max_v) cand = low;
                    if (cand < min_v) cand = high;
                    if (cand >= min_v && cand <= max_v) {
                        n = jsPrecision(ctx, cand, 15);
                    }
                }
            }
        }
        let num_buf: [64]u8 = [0; 64];
        const s_len = serializeNumberJsLen(ctx, n, num_buf[0..]);
        const s = num_buf[0..s_len];
        const out = unsafe { std.heap.c_allocator.alloc(u8, s.len) } catch return null;
        @memcpy(out, s);
        return out;
    }
    if (std.mem.eql(u8, t, "color")) {
        const no_nl = stripNewlinesAlloc(raw) ?? return null;
        defer unsafe { std.heap.c_allocator.free(no_nl); }
        let valid_hex = no_nl.len == 7 && no_nl[0] == '#';
        if (valid_hex) {
            let i: usize = 1;
            while (i < 7) : (i += 1) {
                const c = no_nl[i];
                const is_hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                if (!is_hex) {
                    valid_hex = false;
                    break;
                }
            }
        }
        if (valid_hex) {
            return asciiLowerAlloc(no_nl);
        }
        const out = unsafe { std.heap.c_allocator.alloc(u8, 7) } catch return null;
        @memcpy(out, "#000000");
        return out;
    }
    const out = unsafe { std.heap.c_allocator.alloc(u8, raw.len) } catch return null;
    @memcpy(out, raw);
    return out;
}

fn sanitizeForInputJs(ctx: *JSContext, el: JSValue, raw_val: JSValue): JSValue {
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, el, type_buf[0..]);
    const t = type_buf[0..t_len];
    let raw_list = jsValToList(ctx, raw_val);
    const multiple = hasAttrBool(ctx, el, "multiple");

    let has_min = false;
    let min_list = getAttrList(ctx, el, "min", &has_min);

    let has_max = false;
    let max_list = getAttrList(ctx, el, "max", &has_max);

    let has_step = false;
    let step_list = getAttrList(ctx, el, "step", &has_step);

    const min_s: ([]const u8)? = if (has_min) min_list.asSlice() else null;
    const max_s: ([]const u8)? = if (has_max) max_list.asSlice() else null;
    const step_s: ([]const u8)? = if (has_step) step_list.asSlice() else null;

    const sanitized_opt = sanitizeInputValueAlloc(ctx, t, raw_list.asSlice(), multiple, min_s, max_s, step_s);
    if (sanitized := sanitized_opt) {
        defer unsafe { std.heap.c_allocator.free(sanitized); }
        return jsNewString(ctx, sanitized);
    }
    return jsNewString(ctx, "");
}

// ============================================================================
// Form Association Lookup
// ============================================================================

fn walkFindFormById(ctx: *JSContext, node: JSValue, form_id: []const u8): JSValue {
    if (!isObjectOrFunction(node)) return jsNull();
    const nt_v = unsafe { JS_GetPropertyStr(ctx, node, "nodeType") };
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt == 1) {
        let tag_buf: [32]u8 = [0; 32];
        const tag = getTagLower(ctx, node, tag_buf[0..]);
        if (std.mem.eql(u8, tag, "form")) {
            const nid_v = getAttrVal(ctx, node, "id");
            defer JS_FreeValue(ctx, nid_v);
            if (!jsIsNull(nid_v) && !jsIsUndefined(nid_v)) {
                if (nid_s := jsValToAlloc(ctx, nid_v)) {
                    defer unsafe { std.heap.c_allocator.free(nid_s); }
                    if (std.mem.eql(u8, nid_s, form_id)) {
                        return JS_DupValue(ctx, node);
                    }
                }
            }
        }
    }
    let child = unsafe { JS_GetPropertyStr(ctx, node, "firstChild") };
    while (isObjectOrFunction(child)) {
        const found = walkFindFormById(ctx, child, form_id);
        if (!jsIsNull(found)) {
            JS_FreeValue(ctx, child);
            return found;
        }
        JS_FreeValue(ctx, found);
        const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
        JS_FreeValue(ctx, child);
        child = next;
    }
    JS_FreeValue(ctx, child);
    return jsNull();
}

fn findAssociatedForm(ctx: *JSContext, element: JSValue): JSValue {
    if (!isObjectOrFunction(element)) return jsNull();
    const has_form_attr = hasAttrBool(ctx, element, "form");
    if (has_form_attr) {
        const ic = unsafe { JS_GetPropertyStr(ctx, element, "isConnected") };
        const is_conn = JS_ToBool(ctx, ic) > 0;
        JS_FreeValue(ctx, ic);
        if (!is_conn) return jsNull();
        const form_attr_v = getAttrVal(ctx, element, "form");
        defer JS_FreeValue(ctx, form_attr_v);
        if (jsIsNull(form_attr_v) || jsIsUndefined(form_attr_v)) return jsNull();
        const form_id = jsValToAlloc(ctx, form_attr_v) ?? return jsNull();
        defer unsafe { std.heap.c_allocator.free(form_id); }
        if (form_id.len == 0) return jsNull();

        const root = callMethod0(ctx, element, "getRootNode");
        defer JS_FreeValue(ctx, root);
        if (isObjectOrFunction(root)) {
            const get_by_id = unsafe { JS_GetPropertyStr(ctx, root, "getElementById") };
            defer JS_FreeValue(ctx, get_by_id);
            if (JS_IsFunction(ctx, get_by_id)) {
                const f = jsCall1(ctx, get_by_id, root, form_attr_v);
                if (isObjectOrFunction(f)) {
                    let tag_buf: [32]u8 = [0; 32];
                    if (std.mem.eql(u8, getTagLower(ctx, f, tag_buf[0..]), "form")) {
                        return f;
                    }
                }
                JS_FreeValue(ctx, f);
                return jsNull();
            }
        }
        let walk_root = if (isObjectOrFunction(root)) JS_DupValue(ctx, root) else JS_DupValue(ctx, element);
        if (!isObjectOrFunction(root)) {
            while (true) {
                const p = unsafe { JS_GetPropertyStr(ctx, walk_root, "parentNode") };
                if (!isObjectOrFunction(p)) {
                    JS_FreeValue(ctx, p);
                    break;
                }
                JS_FreeValue(ctx, walk_root);
                walk_root = p;
            }
        }
        defer JS_FreeValue(ctx, walk_root);
        return walkFindFormById(ctx, walk_root, form_id);
    }

    let curr = unsafe { JS_GetPropertyStr(ctx, element, "parentElement") };
    if (!isObjectOrFunction(curr)) {
        JS_FreeValue(ctx, curr);
        curr = unsafe { JS_GetPropertyStr(ctx, element, "parentNode") };
    }
    while (isObjectOrFunction(curr)) {
        let tag_buf: [32]u8 = [0; 32];
        if (std.mem.eql(u8, getTagLower(ctx, curr, tag_buf[0..]), "form")) {
            return curr;
        }
        let next = unsafe { JS_GetPropertyStr(ctx, curr, "parentElement") };
        if (!isObjectOrFunction(next)) {
            JS_FreeValue(ctx, next);
            next = unsafe { JS_GetPropertyStr(ctx, curr, "parentNode") };
        }
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return jsNull();
}

// ============================================================================
// Core Value / Type Getters & Setters
// ============================================================================

fn getInputTypeStr(ctx: *JSContext, el: JSValue, buf: []u8): []const u8 {
    return getElNormalizedType(ctx, el, buf);
}

fn getInputValueJs(ctx: *JSContext, el: JSValue): JSValue {
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, el, type_buf[0..]);
    const t = type_buf[0..t_len];
    const mode = getInputValueMode(t);
    const attr = getAttrVal(ctx, el, "value");

    if (mode == .default_on) {
        if (!jsIsNull(attr) && !jsIsUndefined(attr)) return attr;
        JS_FreeValue(ctx, attr);
        return jsNewString(ctx, "on");
    }
    if (mode == .default) {
        if (!jsIsNull(attr) && !jsIsUndefined(attr)) return attr;
        JS_FreeValue(ctx, attr);
        return jsNewString(ctx, "");
    }
    if (mode == .filename) {
        JS_FreeValue(ctx, attr);
        const fl = unsafe { JS_GetPropertyStr(ctx, el, "_fileList") };
        defer JS_FreeValue(ctx, fl);
        if (isObjectOrFunction(fl) && getPropU32(ctx, fl, "length") > 0) {
            const f0 = JS_GetPropertyUint32(ctx, fl, 0);
            defer JS_FreeValue(ctx, f0);
            if (isObjectOrFunction(f0)) {
                const name_v = unsafe { JS_GetPropertyStr(ctx, f0, "name") };
                defer JS_FreeValue(ctx, name_v);
                if (name_s := jsValToAlloc(ctx, name_v)) {
                    defer unsafe { std.heap.c_allocator.free(name_s); }
                    let out = unsafe { std.heap.c_allocator.alloc(u8, 12 + name_s.len) catch return jsNewString(ctx, "") };
                    defer unsafe { std.heap.c_allocator.free(out); }
                    @memcpy(out[0..12], "C:\\fakepath\\");
                    @memcpy(out[12..], name_s);
                    return jsNewString(ctx, out);
                }
            }
        }
        if (getPropBool(ctx, el, "_valueDirty")) {
            const v = unsafe { JS_GetPropertyStr(ctx, el, "_value") };
            if (!jsIsNull(v) && !jsIsUndefined(v)) return v;
            JS_FreeValue(ctx, v);
        }
        return jsNewString(ctx, "");
    }

    if (getPropBool(ctx, el, "_valueDirty")) {
        JS_FreeValue(ctx, attr);
        const v = unsafe { JS_GetPropertyStr(ctx, el, "_value") };
        if (jsIsUndefined(v) || jsIsNull(v)) {
            JS_FreeValue(ctx, v);
            return jsNewString(ctx, "");
        }
        return v;
    }
    defer JS_FreeValue(ctx, attr);
    if (jsIsNull(attr) || jsIsUndefined(attr)) {
        const empty_js = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty_js);
        return sanitizeForInputJs(ctx, el, empty_js);
    }
    return sanitizeForInputJs(ctx, el, attr);
}

fn setInputValueJs(ctx: *JSContext, el: JSValue, v: JSValue): JSValue {
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, el, type_buf[0..]);
    const t = type_buf[0..t_len];
    const mode = getInputValueMode(t);

    let str_val = if (jsIsNull(v)) jsNewString(ctx, "") else JS_DupValue(ctx, v);
    let len_check: usize = 0;
    const str_ptr = JS_ToCStringLen2(ctx, &len_check, str_val, 0);
    if (str_ptr == null) {
        JS_FreeValue(ctx, str_val);
        return jsUndefined();
    }
    const str_js = jsNewString(ctx, unsafe { str_ptr.?[0..len_check] });
    JS_FreeCString(ctx, str_ptr);
    JS_FreeValue(ctx, str_val);
    defer JS_FreeValue(ctx, str_js);

    if (mode == .filename) {
        if (len_check != 0) {
            return webidlThrowDOMException(ctx, "HTMLInputElement.value: setting non-empty value on file input not allowed", "InvalidStateError");
        }
        setPropStrVal(ctx, el, "_valueDirty", jsBool(true));
        setPropStrVal(ctx, el, "_value", jsNewString(ctx, ""));
        setPropStrVal(ctx, el, "_fileList", jsNull());
        return jsUndefined();
    }

    if (mode == .default || mode == .default_on) {
        setAttrJsVal(ctx, el, "value", str_js);
        return jsUndefined();
    }

    const cur_val = getInputValueJs(ctx, el);
    defer JS_FreeValue(ctx, cur_val);
    const next_val = sanitizeForInputJs(ctx, el, str_js);
    setPropStrVal(ctx, el, "_valueDirty", jsBool(true));
    setPropStrVal(ctx, el, "_value", JS_DupValue(ctx, next_val));

    let cur_len: usize = 0;
    let next_len: usize = 0;
    const cur_p = JS_ToCStringLen2(ctx, &cur_len, cur_val, 0);
    const next_p = JS_ToCStringLen2(ctx, &next_len, next_val, 0);
    let changed = true;
    if (cur_p != null && next_p != null) {
        const cur_s = unsafe { cur_p.?[0..cur_len] };
        const next_s = unsafe { next_p.?[0..next_len] };
        changed = !std.mem.eql(u8, cur_s, next_s);
    }
    if (cur_p != null) JS_FreeCString(ctx, cur_p);
    if (next_p != null) JS_FreeCString(ctx, next_p);

    if (changed) {
        const u_len = getPropU32(ctx, next_val, "length");
        const j_len = jsInt(@as(i32, @intCast(u_len)));
        setPropStrVal(ctx, el, "_selectionStart", j_len);
        setPropStrVal(ctx, el, "_selectionEnd", j_len);
        setPropStrVal(ctx, el, "_selectionDirection", jsNewString(ctx, "none"));
    }
    JS_FreeValue(ctx, next_val);
    return jsUndefined();
}

fn hiClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn hiRequireInputBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!isObjectOrFunction(this_val)) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        hiClearExc(ctx);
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
        hiClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "tagName") };
    if (jsIsException(tv)) {
        hiClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        hiClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 5) return false;
    let lower_buf: [5]u8 = [0; 5];
    const lower = asciiLowerSlice(unsafe { ptr.?[0..5] }, lower_buf[0..]);
    return std.mem.eql(u8, lower, "input");
}

@c fn qjs_input_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let type_buf: [32]u8 = [0; 32];
    return jsNewString(ctx, getInputTypeStr(ctx, this_val, type_buf[0..]));
}

@c fn qjs_input_set_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    let old_type_buf: [32]u8 = [0; 32];
    const old_t = getInputTypeStr(ctx, this_val, old_type_buf[0..]);
    const old_mode = getInputValueMode(old_t);
    const old_sel = isSelectableInputType(old_t);

    let new_raw_buf: [64]u8 = [0; 64];
    let new_len: usize = 0;
    const v_ptr = JS_ToCStringLen2(ctx, &new_len, v, 0);
    let new_t_buf: [32]u8 = [0; 32];
    let new_t: []const u8 = "text";
    if (v_ptr != null) {
        const copy_n = @min(new_len, new_raw_buf.len);
        if (copy_n > 0) @memcpy(new_raw_buf[0..copy_n], unsafe { v_ptr.?[0..copy_n] });
        if (new_len <= new_raw_buf.len) {
            new_t = normalizeInputTypeStr(new_raw_buf[0..copy_n], new_t_buf[0..]);
        }
        JS_FreeCString(ctx, v_ptr);
    }
    const new_mode = getInputValueMode(new_t);
    const new_sel = isSelectableInputType(new_t);

    setAttrJsVal(ctx, this_val, "type", v);

    const dirty = getPropBool(ctx, this_val, "_valueDirty");
    if (old_mode == .value && (new_mode == .default || new_mode == .default_on)) {
        if (dirty) {
            const cur_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_value") };
            defer JS_FreeValue(ctx, cur_v);
            if (!jsIsUndefined(cur_v) && !jsIsNull(cur_v)) {
                let l: usize = 0;
                const p = JS_ToCStringLen2(ctx, &l, cur_v, 0);
                if (p != null) {
                    if (l > 0) setAttrStr(ctx, this_val, "value", unsafe { p.?[0..l] });
                    JS_FreeCString(ctx, p);
                }
            }
        }
    } else if ((old_mode == .default || old_mode == .default_on) && new_mode == .value) {
        const attr = getAttrVal(ctx, this_val, "value");
        defer JS_FreeValue(ctx, attr);
        setPropStrVal(ctx, this_val, "_valueDirty", jsBool(false));
        if (!jsIsNull(attr) && !jsIsUndefined(attr)) {
            setPropStrVal(ctx, this_val, "_value", sanitizeForInputJs(ctx, this_val, attr));
        } else {
            setPropStrVal(ctx, this_val, "_value", jsNewString(ctx, ""));
        }
    } else if (new_mode == .filename || (old_mode == .filename && new_mode != .filename)) {
        setPropStrVal(ctx, this_val, "_valueDirty", jsBool(false));
        setPropStrVal(ctx, this_val, "_value", jsNewString(ctx, ""));
    } else if (new_mode == .value && dirty) {
        const cur_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_value") };
        defer JS_FreeValue(ctx, cur_v);
        if (!jsIsUndefined(cur_v)) {
            setPropStrVal(ctx, this_val, "_value", sanitizeForInputJs(ctx, this_val, cur_v));
        }
    }

    if (!old_sel && new_sel) {
        setPropStrVal(ctx, this_val, "_selectionStart", jsInt(0));
        setPropStrVal(ctx, this_val, "_selectionEnd", jsInt(0));
        setPropStrVal(ctx, this_val, "_selectionDirection", jsNewString(ctx, "none"));
    } else if (new_sel) {
        const cur_val = getInputValueJs(ctx, this_val);
        defer JS_FreeValue(ctx, cur_val);
        const len = getPropU32(ctx, cur_val, "length");
        const s0 = getPropU32(ctx, this_val, "_selectionStart");
        const s1 = getPropU32(ctx, this_val, "_selectionEnd");
        if (s0 > len) setPropStrVal(ctx, this_val, "_selectionStart", jsInt(@as(i32, @intCast(len))));
        if (s1 > len) setPropStrVal(ctx, this_val, "_selectionEnd", jsInt(@as(i32, @intCast(len))));
    }
    return jsUndefined();
}

@c fn qjs_input_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return getInputValueJs(ctx, this_val);
}

@c fn qjs_input_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return setInputValueJs(ctx, this_val, v);
}

@c fn qjs_input_get_files(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let type_buf: [32]u8 = [0; 32];
    if (!std.mem.eql(u8, getInputTypeStr(ctx, this_val, type_buf[0..]), "file")) return jsNull();
    const fl = unsafe { JS_GetPropertyStr(ctx, this_val, "_fileList") };
    if (!jsIsUndefined(fl) && !jsIsNull(fl)) return fl;
    JS_FreeValue(ctx, fl);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const create_fl = unsafe { JS_GetPropertyStr(ctx, g, "createFileList") };
    defer JS_FreeValue(ctx, create_fl);
    const arr = JS_NewArray(ctx);
    let new_fl = jsUndefined();
    if (JS_IsFunction(ctx, create_fl)) {
        new_fl = jsCall1(ctx, create_fl, g, arr);
        JS_FreeValue(ctx, arr);
    } else {
        new_fl = arr;
    }
    setPropStrVal(ctx, this_val, "_fileList", JS_DupValue(ctx, new_fl));
    return new_fl;
}

@c fn qjs_input_set_files(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let type_buf: [32]u8 = [0; 32];
    if (!std.mem.eql(u8, getInputTypeStr(ctx, this_val, type_buf[0..]), "file")) return jsUndefined();
    const v = argAt(argc, argv, 0);
    if (jsIsNull(v)) return jsUndefined();

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fl_ctor = unsafe { JS_GetPropertyStr(ctx, g, "FileList") };
    defer JS_FreeValue(ctx, fl_ctor);
    if (JS_IsFunction(ctx, fl_ctor) && JS_IsInstanceOf(ctx, v, fl_ctor) <= 0) {
        return webidlThrowTypeError(ctx, "Failed to set the 'files' property on 'HTMLInputElement': Failed to convert value to 'FileList'.");
    }

    setPropStrVal(ctx, this_val, "_fileList", JS_DupValue(ctx, v));
    setPropStrVal(ctx, this_val, "_valueDirty", jsBool(true));

    if (isObjectOrFunction(v) && getPropU32(ctx, v, "length") > 0) {
        const f0 = JS_GetPropertyUint32(ctx, v, 0);
        defer JS_FreeValue(ctx, f0);
        if (isObjectOrFunction(f0)) {
            const name_v = unsafe { JS_GetPropertyStr(ctx, f0, "name") };
            defer JS_FreeValue(ctx, name_v);
            if (name_s := jsValToAlloc(ctx, name_v)) {
                defer unsafe { std.heap.c_allocator.free(name_s); }
                let out = unsafe { std.heap.c_allocator.alloc(u8, 12 + name_s.len) catch return jsUndefined() };
                defer unsafe { std.heap.c_allocator.free(out); }
                @memcpy(out[0..12], "C:\\fakepath\\");
                @memcpy(out[12..], name_s);
                setPropStrVal(ctx, this_val, "_value", jsNewString(ctx, out));
                return jsUndefined();
            }
        }
    }
    setPropStrVal(ctx, this_val, "_value", jsNewString(ctx, ""));
    return jsUndefined();
}

@c fn qjs_input_get_default_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "value");
}

@c fn qjs_input_set_default_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "value", v);
}

fn syncNativeCheckedState(ctx: *JSContext, el: JSValue, b: bool) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_set_checked_state") };
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        let args: [2]JSValue = [el, jsBool(b)];
        const res = unsafe { JS_Call(ctx, fn_v, g, 2, @ptrCast(&args[0])) };
        JS_FreeValue(ctx, res);
    }
}

@c fn qjs_input_get_checked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (getPropBool(ctx, this_val, "_checkedDirty")) {
        return jsBool(getPropBool(ctx, this_val, "_checked"));
    }
    return jsBool(hasAttrBool(ctx, this_val, "checked"));
}

@c fn qjs_input_set_checked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    const b = JS_ToBool(ctx, v) > 0;
    setPropStrVal(ctx, this_val, "_checkedDirty", jsBool(true));
    setPropStrVal(ctx, this_val, "_checked", jsBool(b));
    syncNativeCheckedState(ctx, this_val, b);

    let type_buf: [32]u8 = [0; 32];
    const is_radio = std.mem.eql(u8, getInputTypeStr(ctx, this_val, type_buf[0..]), "radio");
    if (is_radio && b) {
        const my_name_v = htmlReflectGetStr(ctx, this_val, "name");
        defer JS_FreeValue(ctx, my_name_v);
        const my_name = jsValToAlloc(ctx, my_name_v) ?? return jsUndefined();
        defer unsafe { std.heap.c_allocator.free(my_name); }
        if (my_name.len == 0) return jsUndefined();

        const my_form = findAssociatedForm(ctx, this_val);
        defer JS_FreeValue(ctx, my_form);

        let root = callMethod0(ctx, this_val, "getRootNode");
        if (!isObjectOrFunction(root)) {
            JS_FreeValue(ctx, root);
            root = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
        }
        if (!isObjectOrFunction(root)) {
            JS_FreeValue(ctx, root);
            const g = JS_GetGlobalObject(ctx);
            root = unsafe { JS_GetPropertyStr(ctx, g, "document") };
            JS_FreeValue(ctx, g);
        }
        defer JS_FreeValue(ctx, root);
        if (!isObjectOrFunction(root)) return jsUndefined();

        const sel = jsNewString(ctx, "input[type=\"radio\"]");
        defer JS_FreeValue(ctx, sel);
        const radios = callMethod1(ctx, root, "querySelectorAll", sel);
        defer JS_FreeValue(ctx, radios);
        const n = getPropU32(ctx, radios, "length");
        let i: u32 = 0;
        while (i < n) : (i += 1) {
            const r = JS_GetPropertyUint32(ctx, radios, i);
            if (!isObjectOrFunction(r)) {
                JS_FreeValue(ctx, r);
                continue;
            }
            if (!isSameJsObject(ctx, r, this_val)) {
                const r_name_v = htmlReflectGetStr(ctx, r, "name");
                let same_name = false;
                if (r_name := jsValToAlloc(ctx, r_name_v)) {
                    same_name = std.mem.eql(u8, r_name, my_name);
                    unsafe { std.heap.c_allocator.free(r_name); }
                }
                JS_FreeValue(ctx, r_name_v);
                if (same_name) {
                    const r_form = findAssociatedForm(ctx, r);
                    const same_form = (jsIsNull(my_form) && jsIsNull(r_form)) || isSameJsObject(ctx, my_form, r_form);
                    JS_FreeValue(ctx, r_form);
                    if (same_form) {
                        setPropStrVal(ctx, r, "_checkedDirty", jsBool(true));
                        setPropStrVal(ctx, r, "_checked", jsBool(false));
                        syncNativeCheckedState(ctx, r, false);
                    }
                }
            }
            JS_FreeValue(ctx, r);
        }
    }
    return jsUndefined();
}

@c fn qjs_input_get_default_checked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "checked");
}

@c fn qjs_input_set_default_checked(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "checked", v);
}

@c fn qjs_input_get_indeterminate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(getPropBool(ctx, this_val, "_indeterminate"));
}

@c fn qjs_input_set_indeterminate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    setPropStrVal(ctx, this_val, "_indeterminate", jsBool(JS_ToBool(ctx, v) > 0));
    return jsUndefined();
}

@c fn qjs_input_get_text_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = getInputValueJs(ctx, this_val);
    defer JS_FreeValue(ctx, v);
    return jsInt(@as(i32, @intCast(getPropU32(ctx, v, "length"))));
}

// ============================================================================
// valueAsNumber / valueAsDate / stepUp / stepDown
// ============================================================================

@c fn qjs_input_get_value_as_number(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, this_val, type_buf[0..]);
    const t = type_buf[0..t_len];
    if (!isSteppableInputType(t)) return jsFloat(std.math.nan(f64));
    const v = getInputValueJs(ctx, this_val);
    defer JS_FreeValue(ctx, v);
    const s = jsValToAlloc(ctx, v) ?? return jsFloat(std.math.nan(f64));
    defer unsafe { std.heap.c_allocator.free(s); }
    if (parsed := parseInputByType(t, s)) {
        return jsFloat(parsed);
    }
    return jsFloat(std.math.nan(f64));
}

@c fn qjs_input_set_value_as_number(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    let n: f64 = 0.0;
    if (JS_ToFloat64(ctx, &n, v) < 0) return jsUndefined();
    if (std.math.isInf(n)) {
        return webidlThrowTypeError(ctx, "valueAsNumber: value is infinite");
    }
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, this_val, type_buf[0..]);
    const t = type_buf[0..t_len];
    if (!isSteppableInputType(t)) {
        return webidlThrowDOMException(ctx, "valueAsNumber: not supported on input type", "InvalidStateError");
    }
    if (std.math.isNan(n)) {
        const empty_js = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty_js);
        return setInputValueJs(ctx, this_val, empty_js);
    }
    let ser_buf: [128]u8 = [0; 128];
    const s_len = serializeInputByTypeLen(ctx, t, n, ser_buf[0..]);
    const s = ser_buf[0..s_len];
    if (parseInputByType(t, s) == null) {
        const empty_js = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty_js);
        return setInputValueJs(ctx, this_val, empty_js);
    }
    const s_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_js);
    return setInputValueJs(ctx, this_val, s_js);
}

@c fn qjs_input_get_value_as_date(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, this_val, type_buf[0..]);
    const t = type_buf[0..t_len];
    if (!acceptsValueAsDateType(t)) return jsNull();
    const v = getInputValueJs(ctx, this_val);
    defer JS_FreeValue(ctx, v);
    const s = jsValToAlloc(ctx, v) ?? return jsNull();
    defer unsafe { std.heap.c_allocator.free(s); }
    const n = parseInputByType(t, s) ?? return jsNull();
    if (std.mem.eql(u8, t, "month")) {
        const m_idx: i64 = @intFromFloat(@floor(n));
        const y = MONTH_VALUE_EPOCH_YEAR + @divFloor(m_idx, 12);
        const mo = @mod(m_idx, 12) + 1;
        const ms = @as(f64, @floatFromInt(daysFromCivil(y, mo, 1))) * MS_PER_DAY;
        return jsNewGlobalInstance1(ctx, "Date", jsFloat(ms));
    }
    return jsNewGlobalInstance1(ctx, "Date", jsFloat(n));
}

@c fn qjs_input_set_value_as_date(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, this_val, type_buf[0..]);
    const t = type_buf[0..t_len];
    if (!acceptsValueAsDateType(t)) {
        return webidlThrowDOMException(ctx, "valueAsDate: not supported on input type", "InvalidStateError");
    }
    if (jsIsNull(v)) {
        const empty_js = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty_js);
        return setInputValueJs(ctx, this_val, empty_js);
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const date_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Date") };
    defer JS_FreeValue(ctx, date_ctor);
    if (!JS_IsFunction(ctx, date_ctor) || JS_IsInstanceOf(ctx, v, date_ctor) <= 0) {
        return webidlThrowTypeError(ctx, "valueAsDate: expected Date or null");
    }
    const time_v = callMethod0(ctx, v, "getTime");
    defer JS_FreeValue(ctx, time_v);
    let ms: f64 = 0.0;
    if (JS_ToFloat64(ctx, &ms, time_v) < 0 || std.math.isNan(ms)) {
        const empty_js = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty_js);
        return setInputValueJs(ctx, this_val, empty_js);
    }

    let ser_buf: [128]u8 = [0; 128];
    let out_len: usize = 0;
    if (std.mem.eql(u8, t, "month")) {
        const y_v = callMethod0(ctx, v, "getUTCFullYear");
        const m_v = callMethod0(ctx, v, "getUTCMonth");
        defer JS_FreeValue(ctx, y_v);
        defer JS_FreeValue(ctx, m_v);
        let y: i32 = 1970;
        let mo: i32 = 0;
        * = JS_ToInt32(ctx, &y, y_v);
        * = JS_ToInt32(ctx, &mo, m_v);
        const n_months = @as(f64, @floatFromInt((@as(i64, y) - MONTH_VALUE_EPOCH_YEAR) * 12 + @as(i64, mo)));
        out_len = serializeInputMonth(n_months, ser_buf[0..]).len;
    } else {
        out_len = serializeInputByTypeLen(ctx, t, ms, ser_buf[0..]);
    }
    let out_s = ser_buf[0..out_len];
    if (parseInputByType(t, out_s) == null) out_s = "";
    const s_js = jsNewString(ctx, out_s);
    defer JS_FreeValue(ctx, s_js);
    return setInputValueJs(ctx, this_val, s_js);
}

fn applyStep(ctx: *JSContext, input: JSValue, n_step: i32): JSValue {
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, input, type_buf[0..]);
    const t = type_buf[0..t_len];
    if (!isSteppableInputType(t)) {
        return webidlThrowDOMException(ctx, "stepUp/stepDown: not supported on input type", "InvalidStateError");
    }

    let has_step = false;
    let step_list = getAttrList(ctx, input, "step", &has_step);
    const step_s: ([]const u8)? = if (has_step) step_list.asSlice() else null;

    const step = resolvedInputStep(t, step_s) ?? {
        return webidlThrowDOMException(ctx, "stepUp/stepDown: step=any not supported", "InvalidStateError");
    };

    let has_min = false;
    let min_list = getAttrList(ctx, input, "min", &has_min);
    const min_s: ([]const u8)? = if (has_min) min_list.asSlice() else null;

    let has_max = false;
    let max_list = getAttrList(ctx, input, "max", &has_max);
    const max_s: ([]const u8)? = if (has_max) max_list.asSlice() else null;

    let has_va = false;
    let va_list = getAttrList(ctx, input, "value", &has_va);
    const va_s: ([]const u8)? = if (has_va) va_list.asSlice() else null;

    if (n_step == 0) return jsUndefined();

    const base = resolvedInputStepBase(t, min_s, va_s);
    let min_f: f64? = null;
    let max_f: f64? = null;
    if (ms := min_s) {
        if (ms.len > 0) min_f = parseInputByType(t, ms);
    }
    if (mxs := max_s) {
        if (mxs.len > 0) max_f = parseInputByType(t, mxs);
    }
    if (std.mem.eql(u8, t, "range")) {
        if (min_f == null) min_f = 0.0;
        if (max_f == null) max_f = 100.0;
    }

    const cur_v = getInputValueJs(ctx, input);
    defer JS_FreeValue(ctx, cur_v);
    const cur_s = jsValToAlloc(ctx, cur_v) ?? "";
    defer if (cur_s.len > 0) unsafe { std.heap.c_allocator.free(cur_s); }

    let current: f64 = 0.0;
    if (parsed := parseInputByType(t, cur_s)) {
        current = parsed;
    } else {
        if (mn := min_f) {
            if (current < mn) current = mn;
        }
        if (mx := max_f) {
            if (current > mx) current = mx;
        }
    }

    const nf: f64 = @floatFromInt(n_step);
    const offset = (current - base) / step;
    const step_eps = @max(STEP_ALIGNMENT_EPSILON, @abs(offset) * 1.0e-12);
    let next: f64 = 0.0;
    if (@abs(offset - @round(offset)) > step_eps) {
        if (n_step > 0) {
            next = base + (@ceil(offset - step_eps) + (nf - 1.0)) * step;
        } else {
            next = base + (@floor(offset + step_eps) + (nf + 1.0)) * step;
        }
    } else {
        next = current + nf * step;
    }
    if (mx := max_f) {
        if (next > mx) {
            const overshoot = @ceil((next - mx) / step - step_eps);
            next = next - overshoot * step;
        }
    }
    if (mn := min_f) {
        if (next < mn) {
            const undershoot = @ceil((mn - next) / step - step_eps);
            next = next + undershoot * step;
        }
    }
    if (std.mem.eql(u8, t, "number") || std.mem.eql(u8, t, "range")) {
        next = jsPrecision(ctx, next, 12);
    } else {
        next = @round(next);
    }
    if (mn := min_f) {
        if (next < mn) return jsUndefined();
    }
    if (mx := max_f) {
        if (next > mx) return jsUndefined();
    }
    if (n_step > 0 && next < current) return jsUndefined();
    if (n_step < 0 && next > current) return jsUndefined();

    let ser_buf: [128]u8 = [0; 128];
    const next_len = serializeInputByTypeLen(ctx, t, next, ser_buf[0..]);
    const next_s = ser_buf[0..next_len];
    const next_js = jsNewString(ctx, next_s);
    defer JS_FreeValue(ctx, next_js);
    return setInputValueJs(ctx, input, next_js);
}

fn parseStepArg(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): i32 {
    if (argc == 0) return 1;
    const a0 = argAt(argc, argv, 0);
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, a0) < 0 || !std.math.isFinite(d)) return 0;
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, a0);
    return n;
}

@c fn qjs_input_step_up(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return applyStep(ctx, this_val, parseStepArg(ctx, argc, argv));
}

@c fn qjs_input_step_down(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return applyStep(ctx, this_val, -parseStepArg(ctx, argc, argv));
}

// ============================================================================
// Reflected & Attribute Properties
// ============================================================================

@c fn qjs_input_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "name");
}

@c fn qjs_input_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    const s = jsValToAlloc(ctx, v) ?? return jsUndefined();
    defer unsafe { std.heap.c_allocator.free(s); }
    // Replace any lone CESU-8 surrogates (0xED 0xA0..0xBF 0x80..0xBF) with U+FFFD
    let out = OwnedBytes.init(std.heap.c_allocator);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 2 < s.len && s[i] == 0xED && s[i + 1] >= 0xA0 && s[i + 1] <= 0xBF && s[i + 2] >= 0x80 && s[i + 2] <= 0xBF) {
            if (s[i + 1] <= 0xAF && i + 5 < s.len && s[i + 3] == 0xED && s[i + 4] >= 0xB0 && s[i + 4] <= 0xBF && s[i + 5] >= 0x80 && s[i + 5] <= 0xBF) {
                out.appendSlice(s[i .. i + 6]) catch {};
                i += 6;
                continue;
            }
            out.appendSlice("\xEF\xBF\xBD") catch {};
            i += 3;
            continue;
        }
        out.appendByte(s[i]) catch {};
        i += 1;
    }
    setAttrStr(ctx, this_val, "name", out.asSlice());
    return jsUndefined();
}

@c fn qjs_input_get_dirname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "dirname");
}
@c fn qjs_input_set_dirname(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "dirname", v);
}

@c fn qjs_input_get_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "disabled");
}
@c fn qjs_input_set_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "disabled", v);
}

@c fn qjs_input_get_form_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const resolve_fn = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_resolveFormActionUrl") };
    defer JS_FreeValue(ctx, resolve_fn);
    if (JS_IsFunction(ctx, resolve_fn)) {
        const attr_name = jsNewString(ctx, "formaction");
        defer JS_FreeValue(ctx, attr_name);
        return jsCall2(ctx, resolve_fn, g, this_val, attr_name);
    }
    return htmlReflectGetStr(ctx, this_val, "formaction");
}
@c fn qjs_input_set_form_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "formaction", v);
}

@c fn qjs_input_get_required(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "required");
}
@c fn qjs_input_set_required(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "required", v);
}

@c fn qjs_input_get_read_only(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "readonly");
}
@c fn qjs_input_set_read_only(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "readonly", v);
}

@c fn qjs_input_get_multiple(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "multiple");
}
@c fn qjs_input_set_multiple(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "multiple", v);
}

@c fn qjs_input_get_webkitdirectory(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "webkitdirectory");
}
@c fn qjs_input_set_webkitdirectory(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "webkitdirectory", v);
}

@c fn qjs_input_get_autofocus(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "autofocus");
}
@c fn qjs_input_set_autofocus(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "autofocus", v);
}

@c fn qjs_input_get_placeholder(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "placeholder");
}
@c fn qjs_input_set_placeholder(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "placeholder", v);
}

@c fn qjs_input_get_autocomplete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "autocomplete");
}
@c fn qjs_input_set_autocomplete(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "autocomplete", v);
}

@c fn qjs_input_get_pattern(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "pattern");
}
@c fn qjs_input_set_pattern(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "pattern", v);
}

@c fn qjs_input_get_min(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "min");
}
@c fn qjs_input_set_min(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "min", v);
}

@c fn qjs_input_get_max(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "max");
}
@c fn qjs_input_set_max(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "max", v);
}

@c fn qjs_input_get_step(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "step");
}
@c fn qjs_input_set_step(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "step", v);
}

fn getNonNegIntAttr(ctx: *JSContext, el: JSValue, attr: []const u8, def_val: i32, min_ok: i32): i32 {
    const av = getAttrVal(ctx, el, attr);
    defer JS_FreeValue(ctx, av);
    if (jsIsNull(av) || jsIsUndefined(av)) return def_val;
    const s_raw = jsValToAlloc(ctx, av) ?? return def_val;
    defer unsafe { std.heap.c_allocator.free(s_raw); }
    const s = std.mem.trimStart(u8, s_raw, " \t\n\r\x0c");
    if (s.len == 0) return def_val;
    let i: usize = 0;
    let is_neg = false;
    if (s[0] == '+') {
        i = 1;
    } else if (s[0] == '-') {
        is_neg = true;
        i = 1;
    }
    let end = i;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) {}
    if (end == i) return def_val;
    const parsed = std.fmt.parseInt(i64, s[i..end], 10) catch return def_val;
    if (is_neg && parsed != 0) return def_val;
    if (parsed < @as(i64, min_ok) || parsed > 2147483647) return def_val;
    return @as(i32, @intCast(parsed));
}

@c fn qjs_input_get_max_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(getNonNegIntAttr(ctx, this_val, "maxlength", -1, 0));
}
@c fn qjs_input_set_max_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, v);
    if (n < 0) return webidlThrowDOMException(ctx, "maxLength: negative value", "IndexSizeError");
    let buf: [32]u8 = [0; 32];
    const s = std.fmt.bufPrint(buf[0..], "{d}", .{n}) catch "0";
    setAttrStr(ctx, this_val, "maxlength", s);
    return jsUndefined();
}

@c fn qjs_input_get_min_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(getNonNegIntAttr(ctx, this_val, "minlength", -1, 0));
}
@c fn qjs_input_set_min_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, v);
    if (n < 0) return webidlThrowDOMException(ctx, "minLength: negative value", "IndexSizeError");
    let buf: [32]u8 = [0; 32];
    const s = std.fmt.bufPrint(buf[0..], "{d}", .{n}) catch "0";
    setAttrStr(ctx, this_val, "minlength", s);
    return jsUndefined();
}

@c fn qjs_input_get_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsInt(getNonNegIntAttr(ctx, this_val, "size", 20, 1));
}
@c fn qjs_input_set_size(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    let raw: i32 = 0;
    if (JS_ToInt32(ctx, &raw, v) != 0) return jsException();
    const n = @as(u32, @bitCast(raw));
    if (n == 0) return webidlThrowDOMException(ctx, "size: value must be > 0", "IndexSizeError");
    const refl_n: u32 = if (n > 2147483647) 20 else n;
    let buf: [32]u8 = [0; 32];
    const s = std.fmt.bufPrint(buf[0..], "{d}", .{refl_n}) catch "20";
    setAttrStr(ctx, this_val, "size", s);
    return jsUndefined();
}

@c fn qjs_input_get_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "alpha");
}
@c fn qjs_input_set_alpha(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "alpha", v);
}

@c fn qjs_input_get_switch_attr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "switch");
}
@c fn qjs_input_set_switch_attr(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "switch", v);
}

@c fn qjs_input_get_form_enctype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = getAttrVal(ctx, this_val, "formenctype");
    defer JS_FreeValue(ctx, av);
    if (jsIsNull(av) || jsIsUndefined(av)) return jsNewString(ctx, "");
    const s = jsValToAlloc(ctx, av) ?? return jsNewString(ctx, "");
    defer unsafe { std.heap.c_allocator.free(s); }
    if (std.ascii.eqlIgnoreCase(s, "multipart/form-data")) return jsNewString(ctx, "multipart/form-data");
    if (std.ascii.eqlIgnoreCase(s, "text/plain")) return jsNewString(ctx, "text/plain");
    return jsNewString(ctx, "application/x-www-form-urlencoded");
}
@c fn qjs_input_set_form_enctype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "formenctype", v);
}

@c fn qjs_input_get_form_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = getAttrVal(ctx, this_val, "formmethod");
    defer JS_FreeValue(ctx, av);
    if (jsIsNull(av) || jsIsUndefined(av)) return jsNewString(ctx, "");
    const s = jsValToAlloc(ctx, av) ?? return jsNewString(ctx, "");
    defer unsafe { std.heap.c_allocator.free(s); }
    if (std.ascii.eqlIgnoreCase(s, "post")) return jsNewString(ctx, "post");
    if (std.ascii.eqlIgnoreCase(s, "dialog")) return jsNewString(ctx, "dialog");
    return jsNewString(ctx, "get");
}
@c fn qjs_input_set_form_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "formmethod", v);
}

@c fn qjs_input_get_form_novalidate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetBool(ctx, this_val, "formnovalidate");
}
@c fn qjs_input_set_form_novalidate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetBool(ctx, this_val, "formnovalidate", v);
}

@c fn qjs_input_get_form_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "formtarget");
}
@c fn qjs_input_set_form_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "formtarget", v);
}

@c fn qjs_input_get_accept(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "accept");
}
@c fn qjs_input_set_accept(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "accept", v);
}

@c fn qjs_input_get_alt(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "alt");
}
@c fn qjs_input_set_alt(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "alt", v);
}

@c fn qjs_input_get_align(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "align");
}
@c fn qjs_input_set_align(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "align", v);
}

@c fn qjs_input_get_use_map(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return htmlReflectGetStr(ctx, this_val, "usemap");
}
@c fn qjs_input_set_use_map(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "usemap", v);
}

@c fn qjs_input_get_src(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const raw = getAttrVal(ctx, this_val, "src");
    if (jsIsException(raw)) return raw;
    if (jsIsNull(raw) || jsIsUndefined(raw)) {
        JS_FreeValue(ctx, raw);
        return jsNewString(ctx, "");
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let base_v = jsUndefined();
    const doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    if (doc.tag == JS_TAG_OBJECT) {
        const bu = unsafe { JS_GetPropertyStr(ctx, doc, "baseURI") };
        if (bu.tag == JS_TAG_STRING) base_v = bu else JS_FreeValue(ctx, bu);
    }
    JS_FreeValue(ctx, doc);
    if (jsIsUndefined(base_v)) {
        const gdoc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
        if (gdoc.tag == JS_TAG_OBJECT) {
            const bu = unsafe { JS_GetPropertyStr(ctx, gdoc, "baseURI") };
            if (bu.tag == JS_TAG_STRING) base_v = bu else JS_FreeValue(ctx, bu);
        }
        JS_FreeValue(ctx, gdoc);
    }
    if (jsIsUndefined(base_v)) base_v = jsNewString(ctx, "http://localhost/");
    defer JS_FreeValue(ctx, base_v);
    const url_ctor = unsafe { JS_GetPropertyStr(ctx, g, "URL") };
    defer JS_FreeValue(ctx, url_ctor);
    if (JS_IsFunction(ctx, url_ctor)) {
        let uargs: [2]JSValue = [raw, base_v];
        const uobj = unsafe { JS_CallConstructor(ctx, url_ctor, 2, @ptrCast(&uargs[0])) };
        if (!jsIsException(uobj)) {
            const href = unsafe { JS_GetPropertyStr(ctx, uobj, "href") };
            JS_FreeValue(ctx, uobj);
            if (!jsIsException(href) && href.tag == JS_TAG_STRING) {
                JS_FreeValue(ctx, raw);
                return href;
            }
            JS_FreeValue(ctx, href);
        } else {
            const exc = JS_GetException(ctx);
            JS_FreeValue(ctx, exc);
        }
    }
    return raw;
}
@c fn qjs_input_set_src(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    const ret = htmlReflectSetStr(ctx, this_val, "src", v);
    if (getPropBool(ctx, this_val, "isConnected")) {
        let tbuf: [32]u8 = [0; 32];
        const t = getInputTypeStr(ctx, this_val, tbuf[0..]);
        if (std.mem.eql(u8, t, "image")) {
            const src_val = getAttrVal(ctx, this_val, "src");
            defer JS_FreeValue(ctx, src_val);
            if (src_val.tag == JS_TAG_STRING) {
                let slen: usize = 0;
                const sptr = JS_ToCStringLen2(ctx, &slen, src_val, 0);
                if (sptr != null) {
                    JS_FreeCString(ctx, sptr);
                    if (slen > 0) {
                        const g = JS_GetGlobalObject(ctx);
                        defer JS_FreeValue(ctx, g);
                        const loader = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_triggerImageLoad") };
                        defer JS_FreeValue(ctx, loader);
                        if (JS_IsFunction(ctx, loader)) {
                            let args: [3]JSValue = [this_val, src_val, jsBool(true)];
                            const r = unsafe { JS_Call(ctx, loader, jsUndefined(), 3, @ptrCast(&args[0])) };
                            if (jsIsException(r)) {
                                JS_FreeValue(ctx, JS_GetException(ctx));
                            } else {
                                JS_FreeValue(ctx, r);
                            }
                        }
                    }
                }
            }
        }
    }
    return ret;
}

@c fn qjs_input_get_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let tbuf: [32]u8 = [0; 32];
    const t = getInputTypeStr(ctx, this_val, tbuf[0..]);
    if (!std.mem.eql(u8, t, "image")) return jsInt(0);
    return htmlReflectGetUInt(ctx, this_val, "width", 0);
}
@c fn qjs_input_set_width(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetUInt(ctx, this_val, "width", v, 0);
}

@c fn qjs_input_get_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let tbuf: [32]u8 = [0; 32];
    const t = getInputTypeStr(ctx, this_val, tbuf[0..]);
    if (!std.mem.eql(u8, t, "image")) return jsInt(0);
    return htmlReflectGetUInt(ctx, this_val, "height", 0);
}
@c fn qjs_input_set_height(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetUInt(ctx, this_val, "height", v, 0);
}

@c fn qjs_input_get_color_space(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = getAttrVal(ctx, this_val, "colorspace");
    defer JS_FreeValue(ctx, av);
    if (!jsIsNull(av) && !jsIsUndefined(av)) {
        if (s := jsValToAlloc(ctx, av)) {
            defer unsafe { std.heap.c_allocator.free(s); }
            if (std.ascii.eqlIgnoreCase(s, "display-p3")) {
                return jsNewString(ctx, "display-p3");
            }
        }
    }
    return jsNewString(ctx, "limited-srgb");
}
@c fn qjs_input_set_color_space(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = argAt(argc, argv, 0);
    return htmlReflectSetStr(ctx, this_val, "colorspace", v);
}

// ============================================================================
// setAttribute / removeAttribute Overrides
// ============================================================================

fn maybeResanitizeEmailMultiple(ctx: *JSContext, el: JSValue, attr_name_val: JSValue) {
    let buf: [32]u8 = [0; 32];
    const n = jsValToSlice(ctx, attr_name_val, buf[0..]);
    if (std.ascii.eqlIgnoreCase(buf[0..n], "multiple")) {
        let type_buf: [32]u8 = [0; 32];
        if (std.mem.eql(u8, getInputTypeStr(ctx, el, type_buf[0..]), "email") && getPropBool(ctx, el, "_valueDirty")) {
            const cur_v = unsafe { JS_GetPropertyStr(ctx, el, "_value") };
            defer JS_FreeValue(ctx, cur_v);
            setPropStrVal(ctx, el, "_value", sanitizeForInputJs(ctx, el, cur_v));
        }
    }
}

fn callElementProtoAttrMethod(ctx: *JSContext, this_val: JSValue, is_set: bool, a0: JSValue, a1: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    defer JS_FreeValue(ctx, el_ctor);
    if (isObjectOrFunction(el_ctor)) {
        const el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
        defer JS_FreeValue(ctx, el_proto);
        if (isObjectOrFunction(el_proto)) {
            const m = unsafe { JS_GetPropertyStr(ctx, el_proto, if (is_set) "setAttribute" else "removeAttribute") };
            defer JS_FreeValue(ctx, m);
            if (JS_IsFunction(ctx, m)) {
                return if (is_set) jsCall2(ctx, m, this_val, a0, a1) else jsCall1(ctx, m, this_val, a0);
            }
        }
    }
    return jsUndefined();
}

@c fn qjs_input_set_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const name_v = argAt(argc, argv, 0);
    const val_v = argAt(argc, argv, 1);
    const res = callElementProtoAttrMethod(ctx, this_val, true, name_v, val_v);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    maybeResanitizeEmailMultiple(ctx, this_val, name_v);
    return jsUndefined();
}

@c fn qjs_input_remove_attribute(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const name_v = argAt(argc, argv, 0);
    const res = callElementProtoAttrMethod(ctx, this_val, false, name_v, jsUndefined());
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    maybeResanitizeEmailMultiple(ctx, this_val, name_v);
    return jsUndefined();
}

// ============================================================================
// form / list / popoverTargetElement
// ============================================================================

@c fn qjs_input_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return findAssociatedForm(ctx, this_val);
}

fn hiHasOwnProp(ctx: *JSContext, obj: JSValue, prop_name: []const u8): bool {
    if (!isObjectOrFunction(obj)) return false;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    if (!isObjectOrFunction(obj_ctor)) return false;
    const obj_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "prototype") };
    defer JS_FreeValue(ctx, obj_proto);
    if (!isObjectOrFunction(obj_proto)) return false;
    const hop = unsafe { JS_GetPropertyStr(ctx, obj_proto, "hasOwnProperty") };
    defer JS_FreeValue(ctx, hop);
    if (!JS_IsFunction(ctx, hop)) return false;
    const key = jsNewString(ctx, prop_name);
    defer JS_FreeValue(ctx, key);
    const res = jsCall1(ctx, hop, obj, key);
    if (jsIsException(res)) {
        hiClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn hiRequireInputLabelsBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!isObjectOrFunction(this_val)) return false;
    if (hiHasOwnProp(ctx, this_val, "constructor")) return false;
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        hiClearExc(ctx);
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
        hiClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const lv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(lv)) {
        hiClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, lv);
    if (jsIsUndefined(lv) || jsIsNull(lv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, lv, 0);
    if (ptr == null) {
        hiClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 5) return false;
    let lower_buf: [5]u8 = [0; 5];
    const lower = asciiLowerSlice(unsafe { ptr.?[0..5] }, lower_buf[0..]);
    return std.mem.eql(u8, lower, "input");
}

@c fn qjs_input_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputLabelsBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let type_buf: [32]u8 = [0; 32];
    const t = getInputTypeStr(ctx, this_val, type_buf[0..]);
    if (std.mem.eql(u8, t, "hidden")) return jsNull();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getLabelsForControl") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    return jsCall1(ctx, fn_val, jsUndefined(), this_val);
}

fn walkFindById(ctx: *JSContext, node: JSValue, target_id: []const u8): JSValue {
    if (!isObjectOrFunction(node)) return jsNull();
    const nt_v = unsafe { JS_GetPropertyStr(ctx, node, "nodeType") };
    let nt: i32 = 0;
    * = JS_ToInt32(ctx, &nt, nt_v);
    JS_FreeValue(ctx, nt_v);
    if (nt == 1) {
        const nid_v = getAttrVal(ctx, node, "id");
        defer JS_FreeValue(ctx, nid_v);
        if (!jsIsNull(nid_v) && !jsIsUndefined(nid_v)) {
            if (nid_s := jsValToAlloc(ctx, nid_v)) {
                defer unsafe { std.heap.c_allocator.free(nid_s); }
                if (std.mem.eql(u8, nid_s, target_id)) {
                    return JS_DupValue(ctx, node);
                }
            }
        }
    }
    let kids = unsafe { JS_GetPropertyStr(ctx, node, "_children") };
    if (!isObjectOrFunction(kids)) {
        JS_FreeValue(ctx, kids);
        kids = unsafe { JS_GetPropertyStr(ctx, node, "childNodes") };
    }
    defer JS_FreeValue(ctx, kids);
    const len = getPropU32(ctx, kids, "length");
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const c = JS_GetPropertyUint32(ctx, kids, i);
        const found = walkFindById(ctx, c, target_id);
        JS_FreeValue(ctx, c);
        if (!jsIsNull(found)) return found;
        JS_FreeValue(ctx, found);
    }
    return jsNull();
}

@c fn qjs_input_get_list(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, this_val, type_buf[0..]);
    const t = type_buf[0..t_len];
    if (
        std.mem.eql(u8, t, "hidden") || std.mem.eql(u8, t, "password") ||
        std.mem.eql(u8, t, "checkbox") || std.mem.eql(u8, t, "radio") ||
        std.mem.eql(u8, t, "file") || std.mem.eql(u8, t, "submit") ||
        std.mem.eql(u8, t, "image") || std.mem.eql(u8, t, "reset") ||
        std.mem.eql(u8, t, "button")
    ) {
        return jsNull();
    }
    const list_id_v = getAttrVal(ctx, this_val, "list");
    defer JS_FreeValue(ctx, list_id_v);
    if (jsIsNull(list_id_v) || jsIsUndefined(list_id_v)) return jsNull();
    const list_id = jsValToAlloc(ctx, list_id_v) ?? return jsNull();
    defer unsafe { std.heap.c_allocator.free(list_id); }
    if (list_id.len == 0) return jsNull();

    const root = callMethod0(ctx, this_val, "getRootNode");
    defer JS_FreeValue(ctx, root);
    if (!isObjectOrFunction(root)) return jsNull();

    let el = jsNull();
    const get_by_id = unsafe { JS_GetPropertyStr(ctx, root, "getElementById") };
    if (JS_IsFunction(ctx, get_by_id)) {
        el = jsCall1(ctx, get_by_id, root, list_id_v);
    } else {
        el = walkFindById(ctx, root, list_id);
    }
    JS_FreeValue(ctx, get_by_id);

    if (!isObjectOrFunction(el)) {
        JS_FreeValue(ctx, el);
        return jsNull();
    }
    let tag_buf: [32]u8 = [0; 32];
    if (!std.mem.eql(u8, getTagLower(ctx, el, tag_buf[0..]), "datalist")) {
        JS_FreeValue(ctx, el);
        return jsNull();
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const upgrade_fn = unsafe { JS_GetPropertyStr(ctx, g, "upgradeElement") };
    defer JS_FreeValue(ctx, upgrade_fn);
    if (JS_IsFunction(ctx, upgrade_fn)) {
        const up = jsCall1(ctx, upgrade_fn, g, el);
        JS_FreeValue(ctx, el);
        return up;
    }
    return el;
}

fn checkIsInputInstance(ctx: *JSContext, val: JSValue): bool {
    if (rs := getRealmState(ctx)) {
        if (JS_IsFunction(ctx, rs.ctor)) {
            return JS_IsInstanceOf(ctx, val, rs.ctor) > 0;
        }
    }
    return false;
}

fn hiGetOrCreateGlobalWeakMap(ctx: *JSContext, prop_name: [*c]const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const existing = unsafe { JS_GetPropertyStr(ctx, global, prop_name) };
    if (!jsIsException(existing) && existing.tag == JS_TAG_OBJECT) return existing;
    if (jsIsException(existing)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, existing);
    const wm_ctor = unsafe { JS_GetPropertyStr(ctx, global, "WeakMap") };
    defer JS_FreeValue(ctx, wm_ctor);
    if (!JS_IsFunction(ctx, wm_ctor)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    const wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(wm)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    * = unsafe { JS_DefinePropertyValueStr(ctx, global, prop_name, JS_DupValue(ctx, wm), JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    return wm;
}

fn hiWeakMapGet(ctx: *JSContext, prop_name: [*c]const u8, el: JSValue): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const wm = hiGetOrCreateGlobalWeakMap(ctx, prop_name);
    defer JS_FreeValue(ctx, wm);
    if (wm.tag != JS_TAG_OBJECT) return jsUndefined();
    const get_fn = unsafe { JS_GetPropertyStr(ctx, wm, "get") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return jsUndefined();
    let args: [1]JSValue = [el];
    const r = unsafe { JS_Call(ctx, get_fn, wm, 1, @ptrCast(&args[0])) };
    if (jsIsException(r)) {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return jsUndefined();
    }
    return r;
}

fn hiWeakMapSet(ctx: *JSContext, prop_name: [*c]const u8, el: JSValue, val: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    const wm = hiGetOrCreateGlobalWeakMap(ctx, prop_name);
    defer JS_FreeValue(ctx, wm);
    if (wm.tag != JS_TAG_OBJECT) return;
    const set_fn = unsafe { JS_GetPropertyStr(ctx, wm, "set") };
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    let args: [2]JSValue = [el, val];
    const r = unsafe { JS_Call(ctx, set_fn, wm, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
}

@c fn qjs_input_get_popover_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputLabelsBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const stored = unsafe { JS_GetPropertyStr(ctx, this_val, "_popoverTargetElement") };
    if (!jsIsException(stored) && !jsIsUndefined(stored)) {
        if (jsIsNull(stored)) return stored;
        const r1 = callMethod0(ctx, this_val, "getRootNode");
        const r2 = callMethod0(ctx, stored, "getRootNode");
        const same = isSameJsObject(ctx, r1, r2);
        JS_FreeValue(ctx, r1);
        JS_FreeValue(ctx, r2);
        if (same) return stored;
        JS_FreeValue(ctx, stored);
        return jsNull();
    }
    if (jsIsException(stored)) hiClearExc(ctx) else JS_FreeValue(ctx, stored);

    const explicit = hiWeakMapGet(ctx, "__capsurf_popoverTargetExplicitMap", this_val);
    if (!jsIsUndefined(explicit) && !jsIsNull(explicit)) {
        const r1 = callMethod0(ctx, this_val, "getRootNode");
        const r2 = callMethod0(ctx, explicit, "getRootNode");
        const same = isSameJsObject(ctx, r1, r2);
        JS_FreeValue(ctx, r1);
        JS_FreeValue(ctx, r2);
        if (same) return explicit;
        JS_FreeValue(ctx, explicit);
        return jsNull();
    }
    JS_FreeValue(ctx, explicit);

    const id_v = getAttrVal(ctx, this_val, "popovertarget");
    defer JS_FreeValue(ctx, id_v);
    if (jsIsNull(id_v) || jsIsUndefined(id_v) || JS_ToBool(ctx, id_v) <= 0) return jsNull();

    let root = callMethod0(ctx, this_val, "getRootNode");
    if (isObjectOrFunction(root)) {
        const res = callMethod1(ctx, root, "getElementById", id_v);
        JS_FreeValue(ctx, root);
        if (isObjectOrFunction(res)) return res;
        JS_FreeValue(ctx, res);
    } else {
        JS_FreeValue(ctx, root);
    }
    const doc = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    defer JS_FreeValue(ctx, doc);
    if (isObjectOrFunction(doc)) {
        const res = callMethod1(ctx, doc, "getElementById", id_v);
        if (isObjectOrFunction(res)) return res;
        JS_FreeValue(ctx, res);
    }
    return jsNull();
}

@c fn qjs_input_set_popover_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputLabelsBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const v = argAt(argc, argv, 0);
    if (jsIsNull(v) || jsIsUndefined(v)) {
        * = JS_SetPropertyStr(ctx, this_val, "_popoverTargetElement", jsNull());
        hiWeakMapSet(ctx, "__capsurf_popoverTargetExplicitMap", this_val, jsNull());
        hiWeakMapSet(ctx, "__capsurf_settingPopoverTargetMap", this_val, jsBool(true));
        removeAttr(ctx, this_val, "popovertarget");
        hiWeakMapSet(ctx, "__capsurf_settingPopoverTargetMap", this_val, jsBool(false));
        return jsUndefined();
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    defer JS_FreeValue(ctx, el_ctor);
    if (JS_IsFunction(ctx, el_ctor) && JS_IsInstanceOf(ctx, v, el_ctor) <= 0) {
        return webidlThrowTypeError(ctx, "Failed to set the 'popoverTargetElement' property on 'HTMLInputElement': parameter 1 is not of type 'Element'.");
    }
    * = JS_SetPropertyStr(ctx, this_val, "_popoverTargetElement", JS_DupValue(ctx, v));
    hiWeakMapSet(ctx, "__capsurf_popoverTargetExplicitMap", this_val, v);
    hiWeakMapSet(ctx, "__capsurf_settingPopoverTargetMap", this_val, jsBool(true));
    setAttrStr(ctx, this_val, "popovertarget", "");
    hiWeakMapSet(ctx, "__capsurf_settingPopoverTargetMap", this_val, jsBool(false));
    return jsUndefined();
}

@c fn qjs_input_get_popover_target_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputLabelsBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const av = getAttrVal(ctx, this_val, "popovertargetaction");
    defer JS_FreeValue(ctx, av);
    if (jsIsNull(av) || jsIsUndefined(av)) return jsNewString(ctx, "toggle");
    let len: usize = 0;
    const ptr_opt = JS_ToCStringLen2(ctx, &len, av, 0);
    if (p := ptr_opt) {
        defer JS_FreeCString(ctx, p);
        if (len == 0 || len > 16) return jsNewString(ctx, "toggle");
        let lower: [16]u8 = [0; 16];
        let i: usize = 0;
        while (i < len) : (i += 1) {
            const ch = unsafe { p[i] };
            lower[i] = if (ch >= 'A' && ch <= 'Z') ch + 32 else ch;
        }
        const s = lower[0..len];
        if (std.mem.eql(u8, s, "show")) return jsNewString(ctx, "show");
        if (std.mem.eql(u8, s, "hide")) return jsNewString(ctx, "hide");
        return jsNewString(ctx, "toggle");
    }
    hiClearExc(ctx);
    return jsNewString(ctx, "toggle");
}

@c fn qjs_input_set_popover_target_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputLabelsBrand(ctx, this_val)) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    if (argc >= 1) {
        setAttrJsVal(ctx, this_val, "popovertargetaction", unsafe { argv[0] });
    } else {
        setAttrStr(ctx, this_val, "popovertargetaction", "");
    }
    return jsUndefined();
}

// ============================================================================
// Constraint Validation (willValidate, validity, validationMessage, etc.)
// ============================================================================

fn isDisabledByAncestorFieldset(ctx: *JSContext, control: JSValue): bool {
    let prev = JS_DupValue(ctx, control);
    let p = unsafe { JS_GetPropertyStr(ctx, control, "parentNode") };
    if (!isObjectOrFunction(p)) {
        JS_FreeValue(ctx, p);
        p = unsafe { JS_GetPropertyStr(ctx, control, "parentElement") };
    }
    while (isObjectOrFunction(p)) {
        let tag_buf: [32]u8 = [0; 32];
        if (std.mem.eql(u8, getTagLower(ctx, p, tag_buf[0..]), "fieldset")) {
            if (getPropBool(ctx, p, "disabled") || hasAttrBool(ctx, p, "disabled")) {
                let first_legend = jsNull();
                let child = unsafe { JS_GetPropertyStr(ctx, p, "firstChild") };
                while (isObjectOrFunction(child)) {
                    const nt_v = unsafe { JS_GetPropertyStr(ctx, child, "nodeType") };
                    let nt: i32 = 0;
                    * = JS_ToInt32(ctx, &nt, nt_v);
                    JS_FreeValue(ctx, nt_v);
                    if (nt == 1) {
                        let ctag_buf: [32]u8 = [0; 32];
                        if (std.mem.eql(u8, getTagLower(ctx, child, ctag_buf[0..]), "legend")) {
                            first_legend = child;
                            break;
                        }
                    }
                    const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
                    JS_FreeValue(ctx, child);
                    child = next;
                }
                if (jsIsNull(first_legend)) {
                    JS_FreeValue(ctx, child);
                    JS_FreeValue(ctx, prev);
                    JS_FreeValue(ctx, p);
                    return true;
                }
                const is_first_legend = isSameJsObject(ctx, prev, first_legend);
                JS_FreeValue(ctx, first_legend);
                if (!is_first_legend) {
                    JS_FreeValue(ctx, prev);
                    JS_FreeValue(ctx, p);
                    return true;
                }
            }
        }
        JS_FreeValue(ctx, prev);
        prev = p;
        p = unsafe { JS_GetPropertyStr(ctx, prev, "parentNode") };
        if (!isObjectOrFunction(p)) {
            JS_FreeValue(ctx, p);
            p = unsafe { JS_GetPropertyStr(ctx, prev, "parentElement") };
        }
    }
    JS_FreeValue(ctx, prev);
    JS_FreeValue(ctx, p);
    return false;
}

fn hasAncestorDatalist(ctx: *JSContext, control: JSValue): bool {
    let p = unsafe { JS_GetPropertyStr(ctx, control, "parentNode") };
    if (!isObjectOrFunction(p)) {
        JS_FreeValue(ctx, p);
        p = unsafe { JS_GetPropertyStr(ctx, control, "parentElement") };
    }
    while (isObjectOrFunction(p)) {
        let tag_buf: [32]u8 = [0; 32];
        if (std.mem.eql(u8, getTagLower(ctx, p, tag_buf[0..]), "datalist")) {
            JS_FreeValue(ctx, p);
            return true;
        }
        let next = unsafe { JS_GetPropertyStr(ctx, p, "parentNode") };
        if (!isObjectOrFunction(next)) {
            JS_FreeValue(ctx, next);
            next = unsafe { JS_GetPropertyStr(ctx, p, "parentElement") };
        }
        JS_FreeValue(ctx, p);
        p = next;
    }
    JS_FreeValue(ctx, p);
    return false;
}

fn isControlDisabled(ctx: *JSContext, control: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_v = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_isElementDisabled") };
    defer JS_FreeValue(ctx, fn_v);
    if (JS_IsFunction(ctx, fn_v)) {
        const res = jsCall1(ctx, fn_v, g, control);
        defer JS_FreeValue(ctx, res);
        return JS_ToBool(ctx, res) > 0;
    }
    return getPropBool(ctx, control, "disabled");
}

fn computeWillValidate(ctx: *JSContext, control: JSValue): bool {
    if (!isObjectOrFunction(control)) return false;
    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, control, type_buf[0..]);
    const t = type_buf[0..t_len];
    if (
        std.mem.eql(u8, t, "hidden") || std.mem.eql(u8, t, "reset") ||
        std.mem.eql(u8, t, "submit") || std.mem.eql(u8, t, "button") ||
        std.mem.eql(u8, t, "image")
    ) {
        return false;
    }
    if (isControlDisabled(ctx, control) || hasAttrBool(ctx, control, "readonly")) return false;
    if (isDisabledByAncestorFieldset(ctx, control)) return false;
    if (hasAncestorDatalist(ctx, control)) return false;
    return true;
}

fn isValidEmailAddress(s: []const u8): bool {
    if (s.len == 0) return false;
    const at_idx = std.mem.indexOfScalar(u8, s, '@') ?? return false;
    if (at_idx == 0 || at_idx + 1 >= s.len) return false;
    const local = s[0..at_idx];
    const domain = s[at_idx + 1 ..];
    let i: usize = 0;
    while (i < local.len) : (i += 1) {
        const c = local[i];
        const ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '.' || c == '!' || c == '#' || c == '$' || c == '%' || c == '&' || c == '\'' ||
            c == '*' || c == '+' || c == '/' || c == '=' || c == '?' || c == '^' || c == '_' ||
            c == '`' || c == '{' || c == '|' || c == '}' || c == '~' || c == '-';
        if (!ok) return false;
    }
    let it = std.mem.splitScalar(u8, domain, '.');
    let label_count: usize = 0;
    while (lbl := it.next()) {
        label_count += 1;
        if (lbl.len == 0 || lbl.len > 63) return false;
        if (lbl[0] == '-' || lbl[lbl.len - 1] == '-') return false;
        let j: usize = 0;
        while (j < lbl.len) : (j += 1) {
            const c = lbl[j];
            const ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
            if (!ok) return false;
        }
    }
    return label_count >= 1;
}

fn isValidUrlString(ctx: *JSContext, s: []const u8): bool {
    if (s.len == 0) return false;
    const s_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_js);
    const u = jsNewGlobalInstance1(ctx, "URL", s_js);
    defer JS_FreeValue(ctx, u);
    return !jsIsException(u) && isObjectOrFunction(u);
}

fn testPatternRegexJs(ctx: *JSContext, pattern: []const u8, val: []const u8): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const re_ctor = unsafe { JS_GetPropertyStr(ctx, g, "RegExp") };
    defer JS_FreeValue(ctx, re_ctor);
    if (!JS_IsFunction(ctx, re_ctor)) return true;

    const pat_js = jsNewString(ctx, pattern);
    const flags_v = jsNewString(ctx, "v");
    defer JS_FreeValue(ctx, pat_js);
    defer JS_FreeValue(ctx, flags_v);

    // Validate pattern compiles with "v" flag
    const check_re = jsNewGlobalInstance2(ctx, "RegExp", pat_js, flags_v);
    if (jsIsException(check_re) || !isObjectOrFunction(check_re)) {
        JS_FreeValue(ctx, check_re);
        return true;
    }
    JS_FreeValue(ctx, check_re);

    let wrapped = unsafe { std.heap.c_allocator.alloc(u8, pattern.len + 6) } catch return true;
    defer unsafe { std.heap.c_allocator.free(wrapped); }
    @memcpy(wrapped[0..4], "^(?:");
    @memcpy(wrapped[4 .. 4 + pattern.len], pattern);
    @memcpy(wrapped[4 + pattern.len ..], ")$");
    const w_js = jsNewString(ctx, wrapped);
    defer JS_FreeValue(ctx, w_js);
    const re = jsNewGlobalInstance2(ctx, "RegExp", w_js, flags_v);
    defer JS_FreeValue(ctx, re);
    if (jsIsException(re) || !isObjectOrFunction(re)) return true;

    const val_js = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, val_js);
    const res = callMethod1(ctx, re, "test", val_js);
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

struct ValidityFlags {
    value_missing: bool,
    type_mismatch: bool,
    pattern_mismatch: bool,
    too_long: bool,
    too_short: bool,
    range_underflow: bool,
    range_overflow: bool,
    step_mismatch: bool,
    bad_input: bool,
    custom_error: bool,
    valid: bool,
}

fn computeValidityFlags(ctx: *JSContext, control: JSValue): ValidityFlags {
    let f = ValidityFlags{
        value_missing: false,
        type_mismatch: false,
        pattern_mismatch: false,
        too_long: false,
        too_short: false,
        range_underflow: false,
        range_overflow: false,
        step_mismatch: false,
        bad_input: false,
        custom_error: false,
        valid: true,
    };
    if (!isObjectOrFunction(control)) return f;

    const cvm_v = unsafe { JS_GetPropertyStr(ctx, control, "_customValidityMessage") };
    if (!jsIsUndefined(cvm_v) && !jsIsNull(cvm_v) && JS_ToBool(ctx, cvm_v) > 0) {
        f.custom_error = true;
    }
    JS_FreeValue(ctx, cvm_v);

    let type_buf: [32]u8 = [0; 32];
    const t_len = getElNormalizedTypeLen(ctx, control, type_buf[0..]);
    const t = type_buf[0..t_len];
    const val_v = getInputValueJs(ctx, control);
    defer JS_FreeValue(ctx, val_v);
    const val_s = jsValToAlloc(ctx, val_v) ?? "";
    defer if (val_s.len > 0) unsafe { std.heap.c_allocator.free(val_s); }
    const val_js_len = getPropU32(ctx, val_v, "length");

    const required = hasAttrBool(ctx, control, "required");
    if (
        required &&
        !std.mem.eql(u8, t, "submit") && !std.mem.eql(u8, t, "reset") &&
        !std.mem.eql(u8, t, "button") && !std.mem.eql(u8, t, "image")
    ) {
        if (std.mem.eql(u8, t, "checkbox") || std.mem.eql(u8, t, "radio")) {
            const chk_v = qjs_input_get_checked(ctx, control, 0, unsafe { @ptrCast(&val_v) });
            const is_chk = JS_ToBool(ctx, chk_v) > 0;
            JS_FreeValue(ctx, chk_v);
            if (!is_chk) f.value_missing = true;
        } else if (val_s.len == 0) {
            f.value_missing = true;
        }
    }

    const multiple = hasAttrBool(ctx, control, "multiple");
    if (val_s.len > 0) {
        if (std.mem.eql(u8, t, "email")) {
            if (multiple) {
                let it = std.mem.splitScalar(u8, val_s, ',');
                while (part := it.next()) {
                    const no_nl = stripNewlinesAlloc(part) ?? continue;
                    const tr = trimAsciiWs(no_nl);
                    const ok = isValidEmailAddress(tr);
                    unsafe { std.heap.c_allocator.free(no_nl); }
                    if (!ok) {
                        f.type_mismatch = true;
                        break;
                    }
                }
            } else {
                const no_nl = stripNewlinesAlloc(val_s) ?? "";
                const tr = trimAsciiWs(no_nl);
                if (!isValidEmailAddress(tr)) f.type_mismatch = true;
                if (no_nl.len > 0) unsafe { std.heap.c_allocator.free(no_nl); }
            }
        } else if (std.mem.eql(u8, t, "url")) {
            const no_nl = stripNewlinesAlloc(val_s) ?? "";
            const tr = trimAsciiWs(no_nl);
            if (!isValidUrlString(ctx, tr)) f.type_mismatch = true;
            if (no_nl.len > 0) unsafe { std.heap.c_allocator.free(no_nl); }
        }
    }

    const pat_v = getAttrVal(ctx, control, "pattern");
    defer JS_FreeValue(ctx, pat_v);
    if (val_s.len > 0 && !jsIsNull(pat_v) && !jsIsUndefined(pat_v)) {
        if (pat_s := jsValToAlloc(ctx, pat_v)) {
            defer unsafe { std.heap.c_allocator.free(pat_s); }
            if (pat_s.len > 0) {
                if (std.mem.eql(u8, t, "email") && multiple) {
                    let it = std.mem.splitScalar(u8, val_s, ',');
                    while (part := it.next()) {
                        const no_nl = stripNewlinesAlloc(part) ?? continue;
                        const tr = trimAsciiWs(no_nl);
                        const ok = testPatternRegexJs(ctx, pat_s, tr);
                        unsafe { std.heap.c_allocator.free(no_nl); }
                        if (!ok) {
                            f.pattern_mismatch = true;
                            break;
                        }
                    }
                } else {
                    if (!testPatternRegexJs(ctx, pat_s, val_s)) {
                        f.pattern_mismatch = true;
                    }
                }
            }
        }
    }

    if (getPropBool(ctx, control, "_userEdited")) {
        const ml = getNonNegIntAttr(ctx, control, "maxlength", -1, 0);
        if (ml >= 0 && val_js_len > @as(u32, @intCast(ml))) f.too_long = true;
        const mn = getNonNegIntAttr(ctx, control, "minlength", -1, 0);
        if (mn >= 0 && val_js_len > 0 && val_js_len < @as(u32, @intCast(mn))) f.too_short = true;
    }

    if (isSteppableInputType(t) && val_s.len > 0) {
        if (num := parseInputByType(t, val_s)) {
            const min_v = getAttrVal(ctx, control, "min");
            const max_v = getAttrVal(ctx, control, "max");
            defer JS_FreeValue(ctx, min_v);
            defer JS_FreeValue(ctx, max_v);

            let min_n: f64? = null;
            if (!jsIsNull(min_v) && !jsIsUndefined(min_v)) {
                if (ms := jsValToAlloc(ctx, min_v)) {
                    if (ms.len > 0) min_n = parseInputByType(t, ms);
                    unsafe { std.heap.c_allocator.free(ms); }
                }
            }
            let max_n: f64? = null;
            if (!jsIsNull(max_v) && !jsIsUndefined(max_v)) {
                if (mxs := jsValToAlloc(ctx, max_v)) {
                    if (mxs.len > 0) max_n = parseInputByType(t, mxs);
                    unsafe { std.heap.c_allocator.free(mxs); }
                }
            }
            if (mn := min_n) {
                if (num < mn) f.range_underflow = true;
            }
            if (mx := max_n) {
                if (num > mx) f.range_overflow = true;
            }

            let has_step = false;
            let step_list = getAttrList(ctx, control, "step", &has_step);
            const step_s: ([]const u8)? = if (has_step) step_list.asSlice() else null;

            if (step := resolvedInputStep(t, step_s)) {
                if (step > 0.0) {
                    let base: f64 = if (std.mem.eql(u8, t, "week")) -3.0 * MS_PER_DAY else 0.0;
                    if (mn := min_n) base = mn;
                    const diff = (num - base) / step;
                    if (@abs(diff - @round(diff)) > STEP_ALIGNMENT_EPSILON) {
                        f.step_mismatch = true;
                    }
                }
            }
        } else {
            f.bad_input = true;
        }
    }

    f.valid = !(f.value_missing || f.type_mismatch || f.pattern_mismatch || f.too_long ||
        f.too_short || f.range_underflow || f.range_overflow || f.step_mismatch ||
        f.bad_input || f.custom_error);
    return f;
}

@c fn qjs_input_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(computeWillValidate(ctx, this_val));
}

@c fn qjs_input_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (rs := getRealmState(ctx)) {
        if (isObjectOrFunction(rs.validity_cache) && isObjectOrFunction(this_val)) {
            const cached = callMethod1(ctx, rs.validity_cache, "get", this_val);
            if (!jsIsUndefined(cached) && !jsIsNull(cached)) return cached;
            JS_FreeValue(ctx, cached);
        }
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const vs_fn = unsafe { JS_GetPropertyStr(ctx, g, "makeValidityState") };
    defer JS_FreeValue(ctx, vs_fn);
    let st = jsUndefined();
    if (JS_IsFunction(ctx, vs_fn)) {
        let args: [1]JSValue = [this_val];
        st = JS_Call(ctx, vs_fn, jsUndefined(), 1, unsafe { @ptrCast(&args[0]) });
    } else {
        st = JS_NewObject(ctx);
    }
    if (!jsIsException(st) && isObjectOrFunction(this_val)) {
        if (rs := getRealmState(ctx)) {
            if (isObjectOrFunction(rs.validity_cache)) {
                const set_fn = unsafe { JS_GetPropertyStr(ctx, rs.validity_cache, "set") };
                if (JS_IsFunction(ctx, set_fn)) {
                    const res = jsCall2(ctx, set_fn, rs.validity_cache, this_val, st);
                    JS_FreeValue(ctx, res);
                }
                JS_FreeValue(ctx, set_fn);
            }
        }
    }
    return st;
}

@c fn qjs_input_get_validation_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!computeWillValidate(ctx, this_val)) return jsNewString(ctx, "");
    const f = computeValidityFlags(ctx, this_val);
    if (f.valid) return jsNewString(ctx, "");
    if (f.custom_error) {
        const cvm = unsafe { JS_GetPropertyStr(ctx, this_val, "_customValidityMessage") };
        if (!jsIsUndefined(cvm) && !jsIsNull(cvm) && JS_ToBool(ctx, cvm) > 0) return cvm;
        JS_FreeValue(ctx, cvm);
    }
    if (f.value_missing) return jsNewString(ctx, "Please fill out this field.");
    if (f.type_mismatch) return jsNewString(ctx, "Please enter a valid value.");
    if (f.pattern_mismatch) return jsNewString(ctx, "Please match the requested format.");
    if (f.too_long) return jsNewString(ctx, "Please shorten this text.");
    if (f.too_short) return jsNewString(ctx, "Please lengthen this text.");
    if (f.range_underflow) return jsNewString(ctx, "Value is below the minimum.");
    if (f.range_overflow) return jsNewString(ctx, "Value is above the maximum.");
    if (f.step_mismatch) return jsNewString(ctx, "Please enter a valid value.");
    if (f.bad_input) return jsNewString(ctx, "Please enter a valid value.");
    return jsNewString(ctx, "");
}

@c fn qjs_input_set_custom_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'setCustomValidity' on 'HTMLInputElement': 1 argument required, but only 0 present.");
    const msg_v = argAt(argc, argv, 0);
    if (jsIsNull(msg_v) || jsIsUndefined(msg_v)) {
        setPropStrVal(ctx, this_val, "_customValidityMessage", jsNewString(ctx, ""));
        return jsUndefined();
    }
    const s = jsValToAlloc(ctx, msg_v) ?? return jsUndefined();
    defer unsafe { std.heap.c_allocator.free(s); }
    let out = OwnedBytes.init(std.heap.c_allocator);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '\r') {
            out.appendByte('\n') catch {};
            if (i + 1 < s.len && s[i + 1] == '\n') i += 1;
        } else {
            out.appendByte(s[i]) catch {};
        }
    }
    setPropStrVal(ctx, this_val, "_customValidityMessage", jsNewString(ctx, out.asSlice()));
    return jsUndefined();
}

@c fn qjs_input_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!computeWillValidate(ctx, this_val)) return jsBool(true);
    const f = computeValidityFlags(ctx, this_val);
    if (!f.valid) {
        const opts = JS_NewObject(ctx);
        setPropStrVal(ctx, opts, "bubbles", jsBool(false));
        setPropStrVal(ctx, opts, "cancelable", jsBool(true));
        const ev_type = jsNewString(ctx, "invalid");
        const evt = jsNewGlobalInstance2(ctx, "Event", ev_type, opts);
        JS_FreeValue(ctx, ev_type);
        JS_FreeValue(ctx, opts);
        defer JS_FreeValue(ctx, evt);

        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const dispatch_trusted = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_dispatchTrustedEvent") };
        defer JS_FreeValue(ctx, dispatch_trusted);
        if (JS_IsFunction(ctx, dispatch_trusted)) {
            const res = jsCall2(ctx, dispatch_trusted, g, this_val, evt);
            JS_FreeValue(ctx, res);
        } else {
            const res = callMethod1(ctx, this_val, "dispatchEvent", evt);
            JS_FreeValue(ctx, res);
        }
        return jsBool(false);
    }
    return jsBool(true);
}

@c fn qjs_input_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    return qjs_input_check_validity(ctx, this_val, argc, argv);
}

// ============================================================================
// Selection Mixin (selectionStart, selectionEnd, selectionDirection, setSelectionRange, select, setRangeText)
// ============================================================================

fn supportsSelection(ctx: *JSContext, el: JSValue): bool {
    if (!isObjectOrFunction(el)) return false;
    let type_buf: [32]u8 = [0; 32];
    return isSelectableInputType(getInputTypeStr(ctx, el, type_buf[0..]));
}

fn scheduleSelectEvents(ctx: *JSContext, el: JSValue, range_changed: bool) {
    if (!range_changed) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const helper = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_scheduleInputSelectEvents") };
    defer JS_FreeValue(ctx, helper);
    if (JS_IsFunction(ctx, helper)) {
        const res = jsCall1(ctx, helper, g, el);
        JS_FreeValue(ctx, res);
    }
}

fn setSelectionRangeImpl(ctx: *JSContext, el: JSValue, start_v: JSValue, end_v: JSValue, dir_v: JSValue): JSValue {
    if (!supportsSelection(ctx, el)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const cur_val = getInputValueJs(ctx, el);
    defer JS_FreeValue(ctx, cur_val);
    const len = getPropU32(ctx, cur_val, "length");

    let raw_start: u32 = 0;
    if (!jsIsNull(start_v) && !jsIsUndefined(start_v)) {
        let s_i: i32 = 0;
        * = JS_ToInt32(ctx, &s_i, start_v);
        raw_start = @bitCast(s_i);
    }
    let raw_end: u32 = 0;
    if (!jsIsNull(end_v) && !jsIsUndefined(end_v)) {
        let e_i: i32 = 0;
        * = JS_ToInt32(ctx, &e_i, end_v);
        raw_end = @bitCast(e_i);
    }
    const b = @min(raw_end, len);
    const a = @min(raw_start, b);

    let dir_buf: [16]u8 = [0; 16];
    const dn = if (!jsIsUndefined(dir_v) && !jsIsNull(dir_v)) jsValToSlice(ctx, dir_v, dir_buf[0..]) else 0;
    const d_s = dir_buf[0..dn];
    let dir: []const u8 = "none";
    if (std.mem.eql(u8, d_s, "forward")) dir = "forward";
    else if (std.mem.eql(u8, d_s, "backward")) dir = "backward";

    const prev_start = getPropU32(ctx, el, "_selectionStart");
    const prev_end = getPropU32(ctx, el, "_selectionEnd");
    const prev_dir_v = unsafe { JS_GetPropertyStr(ctx, el, "_selectionDirection") };
    let prev_dir_buf: [16]u8 = [0; 16];
    let dir_changed = false;
    if (!jsIsUndefined(prev_dir_v) && !jsIsNull(prev_dir_v)) {
        const pdn = jsValToSlice(ctx, prev_dir_v, prev_dir_buf[0..]);
        dir_changed = !std.mem.eql(u8, prev_dir_buf[0..pdn], dir);
    } else {
        dir_changed = !std.mem.eql(u8, "none", dir);
    }
    JS_FreeValue(ctx, prev_dir_v);
    const range_changed = (prev_start != a || prev_end != b || dir_changed);

    setPropStrVal(ctx, el, "_selectionStart", jsInt(@as(i32, @intCast(a))));
    setPropStrVal(ctx, el, "_selectionEnd", jsInt(@as(i32, @intCast(b))));
    setPropStrVal(ctx, el, "_selectionDirection", jsNewString(ctx, dir));
    {
        const g = JS_GetGlobalObject(ctx);
        const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
        JS_FreeValue(ctx, g);
        if (isObjectOrFunction(doc)) {
            if (b > a) {
                unsafe { * = JS_SetPropertyStr(ctx, doc, "_capsurfLastSelControl", JS_DupValue(ctx, el)); }
            } else {
                const cur_last = unsafe { JS_GetPropertyStr(ctx, doc, "_capsurfLastSelControl") };
                if (isSameJsObject(ctx, cur_last, el)) {
                    unsafe { * = JS_SetPropertyStr(ctx, doc, "_capsurfLastSelControl", jsNull()); }
                }
                JS_FreeValue(ctx, cur_last);
            }
        }
        JS_FreeValue(ctx, doc);
    }

    scheduleSelectEvents(ctx, el, range_changed);
    return jsUndefined();
}

@c fn qjs_input_get_sel_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!supportsSelection(ctx, this_val)) return jsNull();
    return jsInt(@as(i32, @intCast(getPropU32(ctx, this_val, "_selectionStart"))));
}
@c fn qjs_input_set_sel_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!supportsSelection(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const v = argAt(argc, argv, 0);
    let n_i: i32 = 0;
    * = JS_ToInt32(ctx, &n_i, v);
    const n_u: u32 = @bitCast(n_i);
    const cur_end = getPropU32(ctx, this_val, "_selectionEnd");
    const next_end = @max(n_u, cur_end);
    const dir_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    defer JS_FreeValue(ctx, dir_v);
    return setSelectionRangeImpl(ctx, this_val, jsInt(@as(i32, @intCast(@min(n_u, 0x7FFFFFFF)))), jsInt(@as(i32, @intCast(@min(next_end, 0x7FFFFFFF)))), dir_v);
}

@c fn qjs_input_get_sel_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!supportsSelection(ctx, this_val)) return jsNull();
    return jsInt(@as(i32, @intCast(getPropU32(ctx, this_val, "_selectionEnd"))));
}
@c fn qjs_input_set_sel_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!supportsSelection(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const v = argAt(argc, argv, 0);
    let n_i: i32 = 0;
    * = JS_ToInt32(ctx, &n_i, v);
    const cur_start = getPropU32(ctx, this_val, "_selectionStart");
    const dir_v = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    defer JS_FreeValue(ctx, dir_v);
    return setSelectionRangeImpl(ctx, this_val, jsInt(@as(i32, @intCast(@min(cur_start, 0x7FFFFFFF)))), jsInt(n_i), dir_v);
}

@c fn qjs_input_get_sel_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!supportsSelection(ctx, this_val)) return jsNull();
    const d = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    if (!jsIsUndefined(d) && !jsIsNull(d)) return d;
    JS_FreeValue(ctx, d);
    return jsNewString(ctx, "none");
}
@c fn qjs_input_set_sel_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!supportsSelection(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const v = argAt(argc, argv, 0);
    const cur_start = getPropU32(ctx, this_val, "_selectionStart");
    const cur_end = getPropU32(ctx, this_val, "_selectionEnd");
    return setSelectionRangeImpl(ctx, this_val, jsInt(@as(i32, @intCast(@min(cur_start, 0x7FFFFFFF)))), jsInt(@as(i32, @intCast(@min(cur_end, 0x7FFFFFFF)))), v);
}

@c fn qjs_input_set_selection_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 2) return webidlThrowTypeError(ctx, "Failed to execute 'setSelectionRange' on 'HTMLInputElement': 2 arguments required.");
    const s = argAt(argc, argv, 0);
    const e = argAt(argc, argv, 1);
    const d = argAt(argc, argv, 2);
    return setSelectionRangeImpl(ctx, this_val, s, e, d);
}

@c fn qjs_input_select(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!supportsSelection(ctx, this_val)) {
        let type_buf: [32]u8 = [0; 32];
        if (std.mem.eql(u8, getInputTypeStr(ctx, this_val, type_buf[0..]), "number")) {
            setPropStrVal(ctx, this_val, "_numSelAll", jsBool(true));
        }
        return jsUndefined();
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    defer JS_FreeValue(ctx, doc);
    let need_focus = true;
    if (isObjectOrFunction(doc)) {
        const ae = unsafe { JS_GetPropertyStr(ctx, doc, "activeElement") };
        if (isSameJsObject(ctx, ae, this_val)) need_focus = false;
        JS_FreeValue(ctx, ae);
    }
    if (need_focus) {
        const focus_opts = JS_NewObject(ctx);
        setPropStrVal(ctx, focus_opts, "preventScroll", jsBool(true));
        const res = callMethod1(ctx, this_val, "focus", focus_opts);
        JS_FreeValue(ctx, focus_opts);
        JS_FreeValue(ctx, res);
    }
    const cur_val = getInputValueJs(ctx, this_val);
    defer JS_FreeValue(ctx, cur_val);
    const len = getPropU32(ctx, cur_val, "length");
    const none_s = jsNewString(ctx, "none");
    defer JS_FreeValue(ctx, none_s);
    return setSelectionRangeImpl(ctx, this_val, jsInt(0), jsInt(@as(i32, @intCast(len))), none_s);
}

@c fn qjs_input_set_range_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!hiRequireInputBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setRangeText': 1 argument required, but only 0 present.");
    }
    if (!supportsSelection(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const repl_v = argAt(argc, argv, 0);
    const repl_len = getPropU32(ctx, repl_v, "length");
    const cur_val = getInputValueJs(ctx, this_val);
    defer JS_FreeValue(ctx, cur_val);
    const len = getPropU32(ctx, cur_val, "length");

    const old_start = getPropU32(ctx, this_val, "_selectionStart");
    const old_end = getPropU32(ctx, this_val, "_selectionEnd");
    const old_dir = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    defer JS_FreeValue(ctx, old_dir);

    let s: u32 = old_start;
    let e: u32 = old_end;
    const a1 = argAt(argc, argv, 1);
    const a2 = argAt(argc, argv, 2);
    if (argc >= 2 && !(jsIsUndefined(a1) && (argc < 3 || jsIsUndefined(a2)))) {
        let s_i: i32 = 0;
        let e_i: i32 = 0;
        * = JS_ToInt32(ctx, &s_i, a1);
        if (argc >= 3) * = JS_ToInt32(ctx, &e_i, a2);
        const s_u: u32 = @bitCast(s_i);
        const e_u: u32 = @bitCast(e_i);
        if (s_u > e_u) {
            return webidlThrowDOMException(ctx, "Failed to execute 'setRangeText': The provided start value is greater than the end value.", "IndexSizeError");
        }
        s = @min(s_u, len);
        e = @min(e_u, len);
    }

    let mode_buf: [16]u8 = [0; 16];
    let mode_s: []const u8 = "preserve";
    const a3 = argAt(argc, argv, 3);
    if (argc >= 4 && !jsIsUndefined(a3)) {
        const mn = jsValToSlice(ctx, a3, mode_buf[0..]);
        mode_s = mode_buf[0..mn];
        if (
            !std.mem.eql(u8, mode_s, "select") &&
            !std.mem.eql(u8, mode_s, "start") &&
            !std.mem.eql(u8, mode_s, "end") &&
            !std.mem.eql(u8, mode_s, "preserve")
        ) {
            return webidlThrowTypeError(ctx, "Failed to execute 'setRangeText': Invalid selection mode.");
        }
    }

    // Build newVal = val.slice(0, s) + repl + val.slice(e) using JS String slice/concat
    const prefix = callMethod2(ctx, cur_val, "slice", jsInt(0), jsInt(@as(i32, @intCast(s))));
    const suffix = callMethod1(ctx, cur_val, "slice", jsInt(@as(i32, @intCast(e))));
    const p1 = callMethod1(ctx, prefix, "concat", repl_v);
    const new_val = callMethod1(ctx, p1, "concat", suffix);
    JS_FreeValue(ctx, prefix);
    JS_FreeValue(ctx, suffix);
    JS_FreeValue(ctx, p1);
    defer JS_FreeValue(ctx, new_val);

    const new_len = getPropU32(ctx, new_val, "length");
    * = setInputValueJs(ctx, this_val, new_val);

    let new_start: i64 = @as(i64, old_start);
    let new_end: i64 = @as(i64, old_end);
    if (std.mem.eql(u8, mode_s, "select")) {
        new_start = @as(i64, s);
        new_end = @as(i64, s + repl_len);
    } else if (std.mem.eql(u8, mode_s, "start")) {
        new_start = @as(i64, s);
        new_end = @as(i64, s);
    } else if (std.mem.eql(u8, mode_s, "end")) {
        new_start = @as(i64, s + repl_len);
        new_end = @as(i64, s + repl_len);
    } else {
        const delta: i64 = @as(i64, repl_len) - (@as(i64, e) - @as(i64, s));
        if (old_start > e) new_start = @as(i64, old_start) + delta
        else if (old_start > s) new_start = @as(i64, s);
        if (old_end > e) new_end = @as(i64, old_end) + delta
        else if (old_end > s) new_end = @as(i64, s + repl_len);
        new_start = @max(0, @min(new_start, @as(i64, new_len)));
        new_end = @max(new_start, @min(new_end, @as(i64, new_len)));
    }

    const ns_u: u32 = @intCast(new_start);
    const ne_u: u32 = @intCast(new_end);
    const range_changed = (old_start != ns_u || old_end != ne_u);
    setPropStrVal(ctx, this_val, "_selectionStart", jsInt(@as(i32, @intCast(ns_u))));
    setPropStrVal(ctx, this_val, "_selectionEnd", jsInt(@as(i32, @intCast(ne_u))));
    setPropStrVal(ctx, this_val, "_selectionDirection", if (jsIsUndefined(old_dir)) jsNewString(ctx, "none") else JS_DupValue(ctx, old_dir));
    scheduleSelectEvents(ctx, this_val, range_changed);
    return jsUndefined();
}

// ============================================================================
// Constructor & Registration
// ============================================================================

@c fn qjs_html_input_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_el = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el);
    if (JS_IsFunction(ctx, html_el)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const res = unsafe { JS_CallConstructor2(ctx, html_el, new_target, 0, @ptrCast(&dummy[0])) };
        if (jsIsException(res)) return res;
        if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
            return res;
        }
        JS_FreeValue(ctx, res);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn registerHtmlInputElementImpl(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    if (g_input_realm_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_input_realm_state_class_id);
    }
    let state_def = JSClassDef {
        class_name: "__CapsurfInputRealmState",
        finalizer: qjs_input_realm_state_finalizer,
        gc_mark: qjs_input_realm_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_input_realm_state_class_id, &state_def);

    const html_el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLElement") };
    defer JS_FreeValue(ctx, html_el_ctor);
    let html_el_proto = jsUndefined();
    if (!jsIsUndefined(html_el_ctor) && !jsIsNull(html_el_ctor)) {
        html_el_proto = unsafe { JS_GetPropertyStr(ctx, html_el_ctor, "prototype") };
    } else {
        const el_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Element") };
        if (!jsIsUndefined(el_ctor) && !jsIsNull(el_ctor)) {
            html_el_proto = unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") };
        }
        JS_FreeValue(ctx, el_ctor);
    }
    defer JS_FreeValue(ctx, html_el_proto);

    const existing_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "HTMLInputElement") };
    if (isObjectOrFunction(existing_ctor)) {
        const existing_proto = unsafe { JS_GetPropertyStr(ctx, existing_ctor, "prototype") };
        if (isObjectOrFunction(existing_proto) && isObjectOrFunction(html_el_proto)) {
            * = JS_SetPrototype(ctx, existing_proto, html_el_proto);
        }
        JS_FreeValue(ctx, existing_proto);
        JS_FreeValue(ctx, existing_ctor);
        return;
    }
    JS_FreeValue(ctx, existing_ctor);

    if (g_html_input_element_class_id == 0) {
        * = JS_NewClassID(rt, &g_html_input_element_class_id);
    }
    let class_def = JSClassDef {
        class_name: "HTMLInputElement",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_html_input_element_class_id, &class_def);
    webidlRegisterDescriptor(g_html_input_element_class_id, 0, "HTMLInputElement");

    const proto = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, proto);
    if (isObjectOrFunction(html_el_proto)) {
        * = JS_SetPrototype(ctx, proto, html_el_proto);
    }
    webidlDefineToStringTag(ctx, proto, "HTMLInputElement");

    JS_SetClassProto(ctx, g_html_input_element_class_id, JS_DupValue(ctx, proto));
    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_input_ctor, "HTMLInputElement", 0, JS_CFUNC_constructor, 0) };
    if (isObjectOrFunction(html_el_ctor)) {
        * = JS_SetPrototype(ctx, ctor, html_el_ctor);
    }
    * = JS_SetConstructor(ctx, ctor, proto);

    const rs = unsafe { std.heap.c_allocator.create(InputRealmState) } catch null;
    if (state_ptr := rs) {
        const orig_set = if (isObjectOrFunction(proto)) unsafe { JS_GetPropertyStr(ctx, proto, "setAttribute") } else jsUndefined();
        const orig_rem = if (isObjectOrFunction(proto)) unsafe { JS_GetPropertyStr(ctx, proto, "removeAttribute") } else jsUndefined();
        state_ptr.* = InputRealmState{
            validity_cache: jsNewGlobalInstance0(ctx, "WeakMap"),
            orig_set_attr: orig_set,
            orig_remove_attr: orig_rem,
            ctor: JS_DupValue(ctx, ctor),
        };
        const holder = JS_NewObjectClass(ctx, g_input_realm_state_class_id);
        if (!jsIsUndefined(holder) && !jsIsException(holder)) {
            * = unsafe { JS_SetOpaque(holder, @ptrCast(state_ptr)) };
            unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_input_realm_state", holder, 0); }
        } else {
            JS_FreeValue(ctx, state_ptr.validity_cache);
            JS_FreeValue(ctx, state_ptr.orig_set_attr);
            JS_FreeValue(ctx, state_ptr.orig_remove_attr);
            JS_FreeValue(ctx, state_ptr.ctor);
            unsafe { std.heap.c_allocator.destroy(state_ptr); }
        }
    }

    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, "HTMLInputElement", ctor, JS_PROP_C_W_E); }

    // Selection mixin
    webidlDefineGetterSetter(ctx, proto, "selectionStart", qjs_input_get_sel_start, qjs_input_set_sel_start);
    webidlDefineGetterSetter(ctx, proto, "selectionEnd", qjs_input_get_sel_end, qjs_input_set_sel_end);
    webidlDefineGetterSetter(ctx, proto, "selectionDirection", qjs_input_get_sel_dir, qjs_input_set_sel_dir);
    webidlDefineMethod(ctx, proto, "setSelectionRange", qjs_input_set_selection_range, 2);
    webidlDefineMethod(ctx, proto, "select", qjs_input_select, 0);
    webidlDefineMethod(ctx, proto, "setRangeText", qjs_input_set_range_text, 1);

    // Core value / type / checked / files
    webidlDefineGetterSetter(ctx, proto, "type", qjs_input_get_type, qjs_input_set_type);
    const val_atom = JS_NewAtom(ctx, "value");
    const val_get = unsafe { JS_NewCFunction2(ctx, qjs_input_get_value, "get value", 0, JS_CFUNC_generic, 0) };
    const val_set = unsafe { JS_NewCFunction2(ctx, qjs_input_set_value, "set value", 1, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, proto, val_atom, val_get, val_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, val_atom);
    webidlDefineGetterSetter(ctx, proto, "files", qjs_input_get_files, qjs_input_set_files);
    webidlDefineGetterSetter(ctx, proto, "defaultValue", qjs_input_get_default_value, qjs_input_set_default_value);
    webidlDefineGetterSetter(ctx, proto, "checked", qjs_input_get_checked, qjs_input_set_checked);
    webidlDefineGetterSetter(ctx, proto, "defaultChecked", qjs_input_get_default_checked, qjs_input_set_default_checked);
    webidlDefineGetterSetter(ctx, proto, "indeterminate", qjs_input_get_indeterminate, qjs_input_set_indeterminate);
    webidlDefineGetterSetter(ctx, proto, "textLength", qjs_input_get_text_length, null);
    webidlDefineGetterSetter(ctx, proto, "valueAsNumber", qjs_input_get_value_as_number, qjs_input_set_value_as_number);
    webidlDefineGetterSetter(ctx, proto, "valueAsDate", qjs_input_get_value_as_date, qjs_input_set_value_as_date);
    webidlDefineMethod(ctx, proto, "stepUp", qjs_input_step_up, 0);
    webidlDefineMethod(ctx, proto, "stepDown", qjs_input_step_down, 0);

    // Reflected attributes
    webidlDefineGetterSetter(ctx, proto, "name", qjs_input_get_name, qjs_input_set_name);
    webidlDefineGetterSetter(ctx, proto, "dirName", qjs_input_get_dirname, qjs_input_set_dirname);
    webidlDefineGetterSetter(ctx, proto, "disabled", qjs_input_get_disabled, qjs_input_set_disabled);
    webidlDefineGetterSetter(ctx, proto, "formAction", qjs_input_get_form_action, qjs_input_set_form_action);
    webidlDefineGetterSetter(ctx, proto, "required", qjs_input_get_required, qjs_input_set_required);
    webidlDefineGetterSetter(ctx, proto, "readOnly", qjs_input_get_read_only, qjs_input_set_read_only);
    webidlDefineGetterSetter(ctx, proto, "multiple", qjs_input_get_multiple, qjs_input_set_multiple);
    webidlDefineGetterSetter(ctx, proto, "webkitdirectory", qjs_input_get_webkitdirectory, qjs_input_set_webkitdirectory);
    webidlDefineGetterSetter(ctx, proto, "autofocus", qjs_input_get_autofocus, qjs_input_set_autofocus);
    webidlDefineGetterSetter(ctx, proto, "placeholder", qjs_input_get_placeholder, qjs_input_set_placeholder);
    webidlDefineGetterSetter(ctx, proto, "autocomplete", qjs_input_get_autocomplete, qjs_input_set_autocomplete);
    webidlDefineGetterSetter(ctx, proto, "pattern", qjs_input_get_pattern, qjs_input_set_pattern);
    webidlDefineGetterSetter(ctx, proto, "min", qjs_input_get_min, qjs_input_set_min);
    webidlDefineGetterSetter(ctx, proto, "max", qjs_input_get_max, qjs_input_set_max);
    webidlDefineGetterSetter(ctx, proto, "step", qjs_input_get_step, qjs_input_set_step);
    webidlDefineGetterSetter(ctx, proto, "maxLength", qjs_input_get_max_length, qjs_input_set_max_length);
    webidlDefineGetterSetter(ctx, proto, "minLength", qjs_input_get_min_length, qjs_input_set_min_length);
    webidlDefineGetterSetter(ctx, proto, "size", qjs_input_get_size, qjs_input_set_size);
    webidlDefineGetterSetter(ctx, proto, "alpha", qjs_input_get_alpha, qjs_input_set_alpha);
    webidlDefineGetterSetter(ctx, proto, "switch", qjs_input_get_switch_attr, qjs_input_set_switch_attr);
    webidlDefineGetterSetter(ctx, proto, "colorSpace", qjs_input_get_color_space, qjs_input_set_color_space);
    webidlDefineGetterSetter(ctx, proto, "formEnctype", qjs_input_get_form_enctype, qjs_input_set_form_enctype);
    webidlDefineGetterSetter(ctx, proto, "formMethod", qjs_input_get_form_method, qjs_input_set_form_method);
    webidlDefineGetterSetter(ctx, proto, "formNoValidate", qjs_input_get_form_novalidate, qjs_input_set_form_novalidate);
    webidlDefineGetterSetter(ctx, proto, "formTarget", qjs_input_get_form_target, qjs_input_set_form_target);
    webidlDefineGetterSetter(ctx, proto, "accept", qjs_input_get_accept, qjs_input_set_accept);
    webidlDefineGetterSetter(ctx, proto, "alt", qjs_input_get_alt, qjs_input_set_alt);
    webidlDefineGetterSetter(ctx, proto, "align", qjs_input_get_align, qjs_input_set_align);
    webidlDefineGetterSetter(ctx, proto, "useMap", qjs_input_get_use_map, qjs_input_set_use_map);
    webidlDefineGetterSetter(ctx, proto, "src", qjs_input_get_src, qjs_input_set_src);
    webidlDefineGetterSetter(ctx, proto, "width", qjs_input_get_width, qjs_input_set_width);
    webidlDefineGetterSetter(ctx, proto, "height", qjs_input_get_height, qjs_input_set_height);

    // Attribute overrides
    webidlDefineMethod(ctx, proto, "setAttribute", qjs_input_set_attribute, 2);
    webidlDefineMethod(ctx, proto, "removeAttribute", qjs_input_remove_attribute, 1);

    // Associations & Constraint Validation & Popover
    webidlDefineGetterSetter(ctx, proto, "form", qjs_input_get_form, null);
    webidlDefineGetterSetter(ctx, proto, "list", qjs_input_get_list, null);
    const lbl_atom = JS_NewAtom(ctx, "labels");
    const lbl_get = unsafe { JS_NewCFunction2(ctx, qjs_input_get_labels, "get labels", 0, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, proto, lbl_atom, lbl_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, lbl_atom);
    webidlDefineGetterSetter(ctx, proto, "willValidate", qjs_input_get_will_validate, null);
    webidlDefineGetterSetter(ctx, proto, "validity", qjs_input_get_validity, null);
    webidlDefineGetterSetter(ctx, proto, "validationMessage", qjs_input_get_validation_message, null);
    webidlDefineMethod(ctx, proto, "setCustomValidity", qjs_input_set_custom_validity, 1);
    webidlDefineMethod(ctx, proto, "checkValidity", qjs_input_check_validity, 0);
    webidlDefineMethod(ctx, proto, "reportValidity", qjs_input_report_validity, 0);
    webidlDefineMethod(ctx, proto, "showPicker", qjs_input_show_picker, 0);
    const pte_atom = JS_NewAtom(ctx, "popoverTargetElement");
    const pte_get = unsafe { JS_NewCFunction2(ctx, qjs_input_get_popover_target, "get popoverTargetElement", 0, JS_CFUNC_generic, 0) };
    const pte_set = unsafe { JS_NewCFunction2(ctx, qjs_input_set_popover_target, "set popoverTargetElement", 1, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, proto, pte_atom, pte_get, pte_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, pte_atom);
    const pta_atom = JS_NewAtom(ctx, "popoverTargetAction");
    const pta_get = unsafe { JS_NewCFunction2(ctx, qjs_input_get_popover_target_action, "get popoverTargetAction", 0, JS_CFUNC_generic, 0) };
    const pta_set = unsafe { JS_NewCFunction2(ctx, qjs_input_set_popover_target_action, "set popoverTargetAction", 1, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, proto, pta_atom, pta_get, pta_set, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, pta_atom);
}

@c fn qjs_input_show_picker(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!hiRequireInputLabelsBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsUndefined();
}

@c fn qjs_register_html_input(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    registerHtmlInputElementImpl(ctx, rt, g);
    return jsBool(true);
}

pub fn registerHtmlInputElement(ctx: *JSContext, global: JSValue) {
    webidlDefineMethod(ctx, global, "__capsurf_register_html_input", qjs_register_html_input, 0);
}
