// src/js/impl/html_forms_extra_impl.cp
// Pure CP native implementation for:
// - src/js/shim/element/forms/validity.js
// - src/js/shim/element/forms/selection.js
// - src/js/shim/element/forms/button.js

let g_fe_empty_mut: [0]u8 = [];

import { OwnedBytes } from "cap:col";

import {
    JSRuntime,
    JS_GetRuntime,
    JSContext,
    JSClassDef,
    JSGCObjectHeader,
    JSPropertyDescriptor,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObject,
    JS_NewObjectClass,
    JS_SetClassProto,
    JS_SetPrototype,
    JS_SetConstructor,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyStr,
    JS_NewAtom,
    JS_FreeAtom,
    JS_DefinePropertyValueStr,
    JS_DefinePropertyGetSet,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_generic,
    JS_CFUNC_constructor,
    JS_Call,
    JS_CallConstructor,
    JS_ToCStringLen2,
    JS_ToInt32,
    JS_ToFloat64,
    JS_ToBool,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_MarkValue,
    JS_DupValue,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    JS_GetException,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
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
    webidlThrowTypeError,
    webidlThrowDOMException,
    webidlDefineMethod,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";

@c {
    fn JS_IsInstanceOf(ctx: *JSContext, val: JSValue, obj: JSValue): i32;
    fn JS_GetOwnProperty(ctx: *JSContext, desc: *JSPropertyDescriptor, obj: JSValue, prop: u32): i32;
    fn JS_EnqueueJob(
        ctx: *JSContext,
        job_func: (@c fn(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue),
        argc: i32,
        argv: [*]const JSValue!,
    ): i32;
}

const MS_PER_SECOND: f64 = 1000.0;
const MS_PER_MINUTE: f64 = 60.0 * MS_PER_SECOND;
const MS_PER_HOUR: f64 = 60.0 * MS_PER_MINUTE;
const MS_PER_DAY: f64 = 24.0 * MS_PER_HOUR;
const MS_PER_WEEK: f64 = 7.0 * MS_PER_DAY;
const STEP_ALIGNMENT_EPSILON: f64 = 1.0e-9;
const MONTH_VALUE_EPOCH_YEAR: i64 = 1970;

let g_forms_extra_state_class_id: u32 = 0;
let g_html_button_element_class_id: u32 = 0;

struct FormsExtraState {
    validity_control_map: JSValue,
    validity_state_cache: JSValue,
    validity_ctor: JSValue,
    validity_proto: JSValue,
    button_ctor: JSValue,
    wm_get: JSValue,
    wm_set: JSValue,
}

@c fn qjs_forms_extra_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_forms_extra_state_class_id)) {
        let st = unsafe { @as(*FormsExtraState, @ptrCast(ptr)) };
        JS_FreeValueRT(rt, st.validity_control_map);
        JS_FreeValueRT(rt, st.validity_state_cache);
        JS_FreeValueRT(rt, st.validity_ctor);
        JS_FreeValueRT(rt, st.validity_proto);
        JS_FreeValueRT(rt, st.button_ctor);
        JS_FreeValueRT(rt, st.wm_get);
        JS_FreeValueRT(rt, st.wm_set);
        // QuickJS GC finalizer owns opaque FormsExtraState.
        unsafe { std.heap.c_allocator.destroy(st); }
    }
}

@c fn qjs_forms_extra_state_gc_mark(
    rt: *JSRuntime,
    val: JSValue,
    mark_func: (@c fn(*JSRuntime, *JSGCObjectHeader))?,
) {
    if (ptr := JS_GetOpaque(val, g_forms_extra_state_class_id)) {
        const st = unsafe { @as(*FormsExtraState, @ptrCast(ptr)) };
        JS_MarkValue(rt, st.validity_control_map, mark_func);
        JS_MarkValue(rt, st.validity_state_cache, mark_func);
        JS_MarkValue(rt, st.validity_ctor, mark_func);
        JS_MarkValue(rt, st.validity_proto, mark_func);
        JS_MarkValue(rt, st.button_ctor, mark_func);
        JS_MarkValue(rt, st.wm_get, mark_func);
        JS_MarkValue(rt, st.wm_set, mark_func);
    }
}

fn getFormsExtraState(ctx: *JSContext): (*FormsExtraState)? {
    if (g_forms_extra_state_class_id == 0) return null;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const holder = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_forms_extra_state") };
    defer JS_FreeValue(ctx, holder);
    if (jsIsUndefined(holder) || jsIsNull(holder)) return null;
    if (ptr := JS_GetOpaque(holder, g_forms_extra_state_class_id)) {
        return unsafe { @as(*FormsExtraState, @ptrCast(ptr)) };
    }
    return null;
}

// ============================================================================
// JS Value & String Helpers
// ============================================================================

fn feIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn feSameObj(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    if (a.tag == JS_TAG_OBJECT) return unsafe { a.u.uint64 == b.u.uint64 };
    return false;
}

fn feClearExc(ctx: *JSContext) {
    JS_FreeValue(ctx, JS_GetException(ctx));
}

fn feCall0(ctx: *JSContext, func: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, func, this_val, 0, @ptrCast(&dummy[0])) };
}

fn feCall1(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, func, this_val, 1, @ptrCast(&args[0])) };
}

fn feCall2(ctx: *JSContext, func: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, func, this_val, 2, @ptrCast(&args[0])) };
}

fn feCallMethod0(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (!feIsObj(obj)) return jsUndefined();
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return feCall0(ctx, fn_val, obj);
}

fn feCallMethod1(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue): JSValue {
    if (!feIsObj(obj)) return jsUndefined();
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return feCall1(ctx, fn_val, obj, a0);
}

fn feCallMethod2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    if (!feIsObj(obj)) return jsUndefined();
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    return feCall2(ctx, fn_val, obj, a0, a1);
}

fn feNewGlobal1(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [1]JSValue = [a0];
    return unsafe { JS_CallConstructor(ctx, ctor, 1, @ptrCast(&args[0])) };
}

fn feNewGlobal2(ctx: *JSContext, ctor_name: [*:0]const u8, a0: JSValue, a1: JSValue): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = unsafe { JS_GetPropertyStr(ctx, g, ctor_name) };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
}

fn feWmGet(ctx: *JSContext, st: *FormsExtraState, map: JSValue, key: JSValue): JSValue {
    if (!feIsObj(map) || !feIsObj(key) || !JS_IsFunction(ctx, st.wm_get)) return jsUndefined();
    const r = feCall1(ctx, st.wm_get, map, key);
    if (jsIsException(r)) {
        feClearExc(ctx);
        return jsUndefined();
    }
    return r;
}

fn feWmSet(ctx: *JSContext, st: *FormsExtraState, map: JSValue, key: JSValue, val: JSValue) {
    if (!feIsObj(map) || !feIsObj(key) || !JS_IsFunction(ctx, st.wm_set)) return;
    const r = feCall2(ctx, st.wm_set, map, key, val);
    if (jsIsException(r)) feClearExc(ctx);
    JS_FreeValue(ctx, r);
}

fn feJsValToAlloc(ctx: *JSContext, val: JSValue): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    let buf = OwnedBytes.fromSlice(std.heap.c_allocator, unsafe { ptr.?[0..len] }) catch return null;
    return buf.toOwnedSlice() catch null;
}

fn feFreeAlloc(s: []const u8) {
    // Companion free for slices transferred out of feJsValToAlloc / feStripNewlinesAlloc.
    if (s.len > 0) unsafe { std.heap.c_allocator.free(s); }
}

fn feGetPropBool(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): bool {
    if (!feIsObj(obj)) return false;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    if (jsIsException(v)) {
        feClearExc(ctx);
        return false;
    }
    return jsToBool(ctx, v);
}

fn feGetPropU32(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): u32 {
    if (!feIsObj(obj) && obj.tag != -7) return 0;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, v);
    if (n < 0) return 0;
    return @as(u32, @intCast(n));
}

fn feGetPropI32(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, fallback: i32): i32 {
    if (!feIsObj(obj)) return fallback;
    const v = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, v);
    if (v.tag != JS_TAG_INT && v.tag != JS_TAG_FLOAT64) return fallback;
    let n: i32 = fallback;
    if (JS_ToInt32(ctx, &n, v) < 0) {
        feClearExc(ctx);
        return fallback;
    }
    return n;
}

fn feGetNodeType(ctx: *JSContext, v: JSValue): i32 {
    if (!feIsObj(v)) return 0;
    const nt = unsafe { JS_GetPropertyStr(ctx, v, "nodeType") };
    defer JS_FreeValue(ctx, nt);
    let n: i32 = 0;
    * = JS_ToInt32(ctx, &n, nt);
    return n;
}

fn feGetTagLowerLen(ctx: *JSContext, el: JSValue, buf: []u8): usize {
    if (!feIsObj(el)) return 0;
    let tv = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    if (jsIsUndefined(tv) || jsIsNull(tv)) {
        JS_FreeValue(ctx, tv);
        tv = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return 0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) return 0;
    defer JS_FreeCString(ctx, ptr);
    const n = @min(len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const ch = unsafe { ptr.?[i] };
        buf[i] = if (ch >= 'A' && ch <= 'Z') (ch + 32) else ch;
    }
    return n;
}

fn feGetAttr(ctx: *JSContext, el: JSValue, name: []const u8): JSValue {
    if (!feIsObj(el)) return jsNull();
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const name_js = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, name_js);
    const r = feCall1(ctx, fn_val, el, name_js);
    if (jsIsException(r)) {
        feClearExc(ctx);
        return jsNull();
    }
    return r;
}

fn feHasAttr(ctx: *JSContext, el: JSValue, name: []const u8): bool {
    if (!feIsObj(el)) return false;
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "hasAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        const name_js = jsNewString(ctx, name);
        defer JS_FreeValue(ctx, name_js);
        const r = feCall1(ctx, fn_val, el, name_js);
        if (jsIsException(r)) {
            feClearExc(ctx);
            return false;
        }
        const b = jsToBool(ctx, r);
        JS_FreeValue(ctx, r);
        return b;
    }
    const av = feGetAttr(ctx, el, name);
    const ok = !jsIsNull(av) && !jsIsUndefined(av);
    JS_FreeValue(ctx, av);
    return ok;
}

fn feSetAttr(ctx: *JSContext, el: JSValue, name: []const u8, val: JSValue) {
    if (!feIsObj(el)) return;
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "setAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    const name_js = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, name_js);
    const r = feCall2(ctx, fn_val, el, name_js, val);
    if (jsIsException(r)) feClearExc(ctx);
    JS_FreeValue(ctx, r);
}

fn feRemoveAttr(ctx: *JSContext, el: JSValue, name: []const u8) {
    if (!feIsObj(el)) return;
    const fn_val = unsafe { JS_GetPropertyStr(ctx, el, "removeAttribute") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    const name_js = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, name_js);
    const r = feCall1(ctx, fn_val, el, name_js);
    if (jsIsException(r)) feClearExc(ctx);
    JS_FreeValue(ctx, r);
}

fn feDispatchTrustedOrNormal(ctx: *JSContext, el: JSValue, evt: JSValue) {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const dte = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_dispatchTrustedEvent") };
    defer JS_FreeValue(ctx, dte);
    if (JS_IsFunction(ctx, dte)) {
        const r = feCall2(ctx, dte, jsUndefined(), el, evt);
        if (jsIsException(r)) feClearExc(ctx);
        JS_FreeValue(ctx, r);
        return;
    }
    const r = feCallMethod1(ctx, el, "dispatchEvent", evt);
    if (jsIsException(r)) feClearExc(ctx);
    JS_FreeValue(ctx, r);
}

fn feTrimHtmlWs(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len) : (start += 1) {
        const c = s[start];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\x0C' && c != '\r') break;
    }
    let end: usize = s.len;
    while (end > start) {
        const c = s[end - 1];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\x0C' && c != '\r') break;
        end -= 1;
    }
    return s[start..end];
}

fn feStripNewlinesAlloc(s: []const u8): ([]u8)? {
    let buf = OwnedBytes.init(std.heap.c_allocator);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] != '\n' && s[i] != '\r') {
            buf.appendByte(s[i]) catch return null;
        }
    }
    return buf.toOwnedSlice() catch null;
}

// ============================================================================
// Part 1: Validity & Input Parsing / Serialization / Stepping
// ============================================================================

fn feIsSteppableInputType(t: []const u8): bool {
    return std.mem.eql(u8, t, "number") ||
        std.mem.eql(u8, t, "range") ||
        std.mem.eql(u8, t, "date") ||
        std.mem.eql(u8, t, "month") ||
        std.mem.eql(u8, t, "week") ||
        std.mem.eql(u8, t, "time") ||
        std.mem.eql(u8, t, "datetime-local");
}

fn feAcceptsValueAsDateType(t: []const u8): bool {
    return std.mem.eql(u8, t, "date") ||
        std.mem.eql(u8, t, "month") ||
        std.mem.eql(u8, t, "week") ||
        std.mem.eql(u8, t, "time");
}

fn feStepDefaultForType(t: []const u8): f64 {
    if (std.mem.eql(u8, t, "date")) return MS_PER_DAY;
    if (std.mem.eql(u8, t, "month")) return 1.0;
    if (std.mem.eql(u8, t, "week")) return MS_PER_WEEK;
    if (std.mem.eql(u8, t, "time") || std.mem.eql(u8, t, "datetime-local")) return MS_PER_MINUTE;
    return 1.0;
}

fn feStepScaleForType(t: []const u8): f64 {
    if (std.mem.eql(u8, t, "date")) return MS_PER_DAY;
    if (std.mem.eql(u8, t, "week")) return MS_PER_WEEK;
    if (std.mem.eql(u8, t, "time") || std.mem.eql(u8, t, "datetime-local")) return MS_PER_SECOND;
    return 1.0;
}

fn feStepBaseDefaultForType(t: []const u8): f64 {
    if (std.mem.eql(u8, t, "week")) return -3.0 * MS_PER_DAY;
    return 0.0;
}

fn feIsLeapYear(y: i64): bool {
    return (@mod(y, 4) == 0 && @mod(y, 100) != 0) || @mod(y, 400) == 0;
}

fn feDaysInMonth(y: i64, m: i64): i64 {
    if (m == 2) return if (feIsLeapYear(y)) 29 else 28;
    if (m == 4 || m == 6 || m == 9 || m == 11) return 30;
    return 31;
}

fn feIsValidYMD(y: i64, m: i64, d: i64): bool {
    if (y < 1 || m < 1 || m > 12) return false;
    return d >= 1 && d <= feDaysInMonth(y, m);
}

// Civil from days since 1970-01-01 (Howard Hinnant algorithm)
fn feDaysFromCivil(y_in: i64, m_in: i64, d: i64): i64 {
    const y = y_in - (if (m_in <= 2) @as(i64, 1) else @as(i64, 0));
    const era = @divFloor(y, 400);
    const yoe = y - era * 400;
    const m_adj = m_in + (if (m_in > 2) @as(i64, -3) else @as(i64, 9));
    const doy = @divFloor(153 * m_adj + 2, 5) + d - 1;
    const doe = yoe * 365 + @divFloor(yoe, 4) - @divFloor(yoe, 100) + doy;
    return era * 146097 + doe - 719468;
}

fn feCivilFromDays(z_in: i64, out_y: *i64, out_m: *i64, out_d: *i64) {
    const z = z_in + 719468;
    const era = @divFloor(z, 146097);
    const doe = z - era * 146097;
    const yoe = @divFloor(doe - @divFloor(doe, 1460) + @divFloor(doe, 36524) - @divFloor(doe, 146096), 365);
    const y = yoe + era * 400;
    const doy = doe - (365 * yoe + @divFloor(yoe, 4) - @divFloor(yoe, 100));
    const mp = @divFloor(5 * doy + 2, 153);
    const d = doy - @divFloor(153 * mp + 2, 5) + 1;
    const m = mp + (if (mp < 10) @as(i64, 3) else @as(i64, -9));
    out_y.* = y + (if (m <= 2) @as(i64, 1) else @as(i64, 0));
    out_m.* = m;
    out_d.* = d;
}

fn feDayOfWeekFromDays(days: i64): i64 {
    // 1970-01-01 was Thursday (4); Sunday=0..Saturday=6
    return @mod(days + 4, 7);
}

fn feUtcMs(y: i64, mo0: i64, d: i64, h: i64, mi: i64, s: i64, ms: i64): f64 {
    // Normalize month overflow/underflow
    let yy = y + @divFloor(mo0, 12);
    let mm = @mod(mo0, 12) + 1;
    const days = feDaysFromCivil(yy, mm, d);
    const total_ms = days * 86400000 + h * 3600000 + mi * 60000 + s * 1000 + ms;
    return @as(f64, @floatFromInt(total_ms));
}

fn feParseUintDigits(s: []const u8): i64? {
    if (s.len == 0) return null;
    let acc: i64 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c < '0' || c > '9') return null;
        acc = acc * 10 + @as(i64, c - '0');
    }
    return acc;
}

fn feParseInputDate(s: []const u8): f64? {
    // ^(\d{4,})-(\d{2})-(\d{2})$
    const d1 = std.mem.indexOfScalar(u8, s, '-') ?? return null;
    if (d1 < 4 || d1 + 6 != s.len) return null;
    if (s[d1 + 3] != '-') return null;
    const y = feParseUintDigits(s[0..d1]) ?? return null;
    const mo = feParseUintDigits(s[d1 + 1 .. d1 + 3]) ?? return null;
    const d = feParseUintDigits(s[d1 + 4 .. d1 + 6]) ?? return null;
    if (!feIsValidYMD(y, mo, d)) return null;
    return feUtcMs(y, mo - 1, d, 0, 0, 0, 0);
}

fn feParseInputMonth(s: []const u8): f64? {
    const d1 = std.mem.indexOfScalar(u8, s, '-') ?? return null;
    if (d1 < 4 || d1 + 3 != s.len) return null;
    const y = feParseUintDigits(s[0..d1]) ?? return null;
    const mo = feParseUintDigits(s[d1 + 1 .. d1 + 3]) ?? return null;
    if (y < 1 || mo < 1 || mo > 12) return null;
    return @as(f64, @floatFromInt((y - MONTH_VALUE_EPOCH_YEAR) * 12 + (mo - 1)));
}

fn feWeeksInISOYear(y: i64): i64 {
    const jan1 = feDayOfWeekFromDays(feDaysFromCivil(y, 1, 1));
    if (jan1 == 4 || (feIsLeapYear(y) && jan1 == 3)) return 53;
    return 52;
}

fn feIsoWeekMondayUTC(y: i64, w: i64): f64 {
    const jan4_days = feDaysFromCivil(y, 1, 4);
    const jan4_dow = feDayOfWeekFromDays(jan4_days);
    const iso_day = if (jan4_dow == 0) 7 else jan4_dow;
    const week1_mon_days = jan4_days - (iso_day - 1);
    const target_days = week1_mon_days + (w - 1) * 7;
    return @as(f64, @floatFromInt(target_days)) * MS_PER_DAY;
}

fn feParseInputWeek(s: []const u8): f64? {
    const d1 = std.mem.indexOfScalar(u8, s, '-') ?? return null;
    if (d1 < 4 || d1 + 4 != s.len) return null;
    if (s[d1 + 1] != 'W') return null;
    const y = feParseUintDigits(s[0..d1]) ?? return null;
    const w = feParseUintDigits(s[d1 + 2 .. d1 + 4]) ?? return null;
    if (y < 1 || w < 1 || w > feWeeksInISOYear(y)) return null;
    return feIsoWeekMondayUTC(y, w);
}

fn feParseInputTime(s: []const u8): f64? {
    if (s.len < 5) return null;
    if (s[2] != ':') return null;
    const h = feParseUintDigits(s[0..2]) ?? return null;
    const mi = feParseUintDigits(s[3..5]) ?? return null;
    let sec: i64 = 0;
    let ms: i64 = 0;
    if (s.len > 5) {
        if (s.len < 8 || s[5] != ':') return null;
        sec = feParseUintDigits(s[6..8]) ?? return null;
        if (s.len > 8) {
            if (s[8] != '.' || s.len < 10 || s.len > 12) return null;
            const frac_str = s[9..];
            const raw_frac = feParseUintDigits(frac_str) ?? return null;
            if (frac_str.len == 1) ms = raw_frac * 100;
            else if (frac_str.len == 2) ms = raw_frac * 10;
            else ms = raw_frac;
        }
    }
    if (h > 23 || mi > 59 || sec > 59) return null;
    return @as(f64, @floatFromInt(h)) * MS_PER_HOUR +
        @as(f64, @floatFromInt(mi)) * MS_PER_MINUTE +
        @as(f64, @floatFromInt(sec)) * MS_PER_SECOND +
        @as(f64, @floatFromInt(ms));
}

fn feParseInputDateTimeLocal(s: []const u8): f64? {
    const sep = std.mem.indexOfAny(u8, s, "T ") ?? return null;
    if (sep < 10 || s.len < sep + 6) return null;
    const date_ms = feParseInputDate(s[0..sep]) ?? return null;
    const time_ms = feParseInputTime(s[sep + 1 ..]) ?? return null;
    return date_ms + time_ms;
}

fn feParseInputNumber(s: []const u8): f64? {
    // ^-?(?:\d+(?:\.\d+)?|\.\d+)(?:[eE][+-]?\d+)?$
    if (s.len == 0) return null;
    let i: usize = 0;
    if (s[i] == '-') i += 1;
    if (i >= s.len) return null;
    let has_int_digits = false;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        has_int_digits = true;
    }
    let has_frac_digits = false;
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            has_frac_digits = true;
        }
        if (!has_frac_digits) return null;
    }
    if (!has_int_digits && !has_frac_digits) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        let has_exp = false;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            has_exp = true;
        }
        if (!has_exp) return null;
    }
    if (i != s.len) return null;
    const n = std.fmt.parseFloat(f64, s) catch return null;
    if (!std.math.isFinite(n)) return null;
    return n;
}

fn feParseInputByType(t: []const u8, s: []const u8): f64? {
    if (s.len == 0) return null;
    if (std.mem.eql(u8, t, "date")) return feParseInputDate(s);
    if (std.mem.eql(u8, t, "month")) return feParseInputMonth(s);
    if (std.mem.eql(u8, t, "week")) return feParseInputWeek(s);
    if (std.mem.eql(u8, t, "time")) return feParseInputTime(s);
    if (std.mem.eql(u8, t, "datetime-local")) return feParseInputDateTimeLocal(s);
    if (std.mem.eql(u8, t, "number") || std.mem.eql(u8, t, "range")) return feParseInputNumber(s);
    return null;
}

fn feWritePadInt(out: []u8, pos: usize, val: i64, width: usize): usize {
    let p = pos;
    let v = val;
    if (v < 0) {
        if (p < out.len) out[p] = '-';
        p += 1;
        v = -v;
    }
    let digits: [24]u8 = [0; 24];
    let dc: usize = 0;
    if (v == 0) {
        digits[0] = '0';
        dc = 1;
    } else {
        while (v > 0 && dc < 24) {
            digits[dc] = @as(u8, @intCast(@mod(v, 10))) + '0';
            v = @divTrunc(v, 10);
            dc += 1;
        }
    }
    while (dc < width) : (dc += 1) {
        if (p < out.len) out[p] = '0';
        p += 1;
    }
    while (dc > 0) {
        dc -= 1;
        if (p < out.len) out[p] = digits[dc];
        p += 1;
    }
    return p;
}

fn feSerializeInputDate(ms: f64, out: []u8): usize {
    const days = @as(i64, @intFromFloat(@floor(ms / MS_PER_DAY)));
    let y: i64 = 0;
    let m: i64 = 0;
    let d: i64 = 0;
    feCivilFromDays(days, &y, &m, &d);
    let p = feWritePadInt(out, 0, y, 4);
    if (p < out.len) out[p] = '-';
    p += 1;
    p = feWritePadInt(out, p, m, 2);
    if (p < out.len) out[p] = '-';
    p += 1;
    return feWritePadInt(out, p, d, 2);
}

fn feSerializeInputMonth(n_months: f64, out: []u8): usize {
    const total = @as(i64, @intFromFloat(@floor(n_months)));
    const y = MONTH_VALUE_EPOCH_YEAR + @divFloor(total, 12);
    const m = @mod(total, 12) + 1;
    let p = feWritePadInt(out, 0, y, 4);
    if (p < out.len) out[p] = '-';
    p += 1;
    return feWritePadInt(out, p, m, 2);
}

fn feSerializeInputWeek(ms: f64, out: []u8): usize {
    const days = @as(i64, @intFromFloat(@floor(ms / MS_PER_DAY)));
    let dow = feDayOfWeekFromDays(days);
    if (dow == 0) dow = 7;
    const thu_days = days + (4 - dow);
    let y: i64 = 0;
    let m: i64 = 0;
    let d: i64 = 0;
    feCivilFromDays(thu_days, &y, &m, &d);
    const jan4_days = feDaysFromCivil(y, 1, 4);
    let jan4_dow = feDayOfWeekFromDays(jan4_days);
    if (jan4_dow == 0) jan4_dow = 7;
    const week1_mon_days = jan4_days - (jan4_dow - 1);
    const w = @divFloor(thu_days - week1_mon_days + 3, 7) + 1;
    let p = feWritePadInt(out, 0, y, 4);
    if (p + 2 <= out.len) {
        out[p] = '-';
        out[p + 1] = 'W';
    }
    p += 2;
    return feWritePadInt(out, p, w, 2);
}

fn feSerializeInputTime(ms: f64, out: []u8): usize {
    if (!std.math.isFinite(ms)) return 0;
    const ms_int = @as(i64, @intFromFloat(@trunc(ms)));
    const norm = @mod(ms_int, 86400000);
    const h = @divTrunc(norm, 3600000);
    const mi = @divTrunc(@mod(norm, 3600000), 60000);
    const s = @divTrunc(@mod(norm, 60000), 1000);
    const frac = @mod(norm, 1000);
    let p = feWritePadInt(out, 0, h, 2);
    if (p < out.len) out[p] = ':';
    p += 1;
    p = feWritePadInt(out, p, mi, 2);
    if (s != 0 || frac != 0) {
        if (p < out.len) out[p] = ':';
        p += 1;
        p = feWritePadInt(out, p, s, 2);
    }
    if (frac != 0) {
        if (p < out.len) out[p] = '.';
        p += 1;
        p = feWritePadInt(out, p, frac, 3);
    }
    return p;
}

fn feSerializeInputDateTimeLocal(ms: f64, out: []u8): usize {
    const ms_int = @as(i64, @intFromFloat(@floor(ms)));
    const days = @divFloor(ms_int, 86400000);
    const tod = @mod(ms_int, 86400000);
    let y: i64 = 0;
    let mo: i64 = 0;
    let d: i64 = 0;
    feCivilFromDays(days, &y, &mo, &d);
    const h = @divTrunc(tod, 3600000);
    const mi = @divTrunc(@mod(tod, 3600000), 60000);
    const s = @divTrunc(@mod(tod, 60000), 1000);
    const frac = @mod(tod, 1000);
    let p = feWritePadInt(out, 0, y, 4);
    if (p < out.len) out[p] = '-';
    p += 1;
    p = feWritePadInt(out, p, mo, 2);
    if (p < out.len) out[p] = '-';
    p += 1;
    p = feWritePadInt(out, p, d, 2);
    if (p < out.len) out[p] = 'T';
    p += 1;
    p = feWritePadInt(out, p, h, 2);
    if (p < out.len) out[p] = ':';
    p += 1;
    p = feWritePadInt(out, p, mi, 2);
    if (s != 0 || frac != 0) {
        if (p < out.len) out[p] = ':';
        p += 1;
        p = feWritePadInt(out, p, s, 2);
    }
    if (frac != 0) {
        if (p < out.len) out[p] = '.';
        p += 1;
        p = feWritePadInt(out, p, frac, 3);
    }
    return p;
}

fn feSerializeInputByTypeJs(ctx: *JSContext, t: []const u8, n: f64): JSValue {
    let buf: [64]u8 = [0; 64];
    if (std.mem.eql(u8, t, "date")) {
        const len = feSerializeInputDate(n, buf[0..]);
        return jsNewString(ctx, buf[0..len]);
    }
    if (std.mem.eql(u8, t, "month")) {
        const len = feSerializeInputMonth(n, buf[0..]);
        return jsNewString(ctx, buf[0..len]);
    }
    if (std.mem.eql(u8, t, "week")) {
        const len = feSerializeInputWeek(n, buf[0..]);
        return jsNewString(ctx, buf[0..len]);
    }
    if (std.mem.eql(u8, t, "time")) {
        const len = feSerializeInputTime(n, buf[0..]);
        return jsNewString(ctx, buf[0..len]);
    }
    if (std.mem.eql(u8, t, "datetime-local")) {
        const len = feSerializeInputDateTimeLocal(n, buf[0..]);
        return jsNewString(ctx, buf[0..len]);
    }
    // Use JS String(n) for number/range to match ECMAScript NumberToString exact formatting
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const str_fn = unsafe { JS_GetPropertyStr(ctx, g, "String") };
    defer JS_FreeValue(ctx, str_fn);
    if (JS_IsFunction(ctx, str_fn)) {
        return feCall1(ctx, str_fn, jsUndefined(), jsFloat(n));
    }
    const len = std.fmt.bufPrint(buf[0..], "{d}", .{n}) catch "";
    return jsNewString(ctx, len);
}

fn feResolvedInputStep(t: []const u8, step_attr: ([]const u8)?): f64? {
    if (sa := step_attr) {
        let low_buf: [16]u8 = [0; 16];
        const low = low_buf[0..feToLowerLen(sa, low_buf[0..])];
        if (sa.len == 3 && std.mem.eql(u8, low, "any")) return null;
        if (sa.len == 0) return feStepDefaultForType(t);
        const n = std.fmt.parseFloat(f64, feTrimHtmlWs(sa)) catch return feStepDefaultForType(t);
        if (!std.math.isFinite(n) || n <= 0.0) return feStepDefaultForType(t);
        return n * feStepScaleForType(t);
    }
    return feStepDefaultForType(t);
}

fn feResolvedInputStepBase(t: []const u8, min_attr: ([]const u8)?, val_attr: ([]const u8)?): f64 {
    if (ma := min_attr) {
        if (ma.len > 0) {
            if (m := feParseInputByType(t, ma)) return m;
        }
    }
    if (va := val_attr) {
        if (va.len > 0) {
            if (v := feParseInputByType(t, va)) return v;
        }
    }
    return feStepBaseDefaultForType(t);
}

fn feSanitizeInputValueAlloc(
    t: []const u8,
    raw: []const u8,
    multiple: bool,
    min_attr: ([]const u8)?,
    max_attr: ([]const u8)?,
    step_attr: ([]const u8)?,
): ([]u8)? {
    if (std.mem.eql(u8, t, "text") || std.mem.eql(u8, t, "search") ||
        std.mem.eql(u8, t, "tel") || std.mem.eql(u8, t, "password"))
    {
        return feStripNewlinesAlloc(raw);
    }
    if (std.mem.eql(u8, t, "url")) {
        const no_nl = feStripNewlinesAlloc(raw) ?? return null;
        defer feFreeAlloc(no_nl);
        const tr = feTrimHtmlWs(no_nl);
        let out = OwnedBytes.fromSlice(std.heap.c_allocator, tr) catch return null;
        return out.toOwnedSlice() catch null;
    }
    if (std.mem.eql(u8, t, "email")) {
        const no_nl = feStripNewlinesAlloc(raw) ?? return null;
        defer feFreeAlloc(no_nl);
        if (multiple) {
            let list = OwnedBytes.init(std.heap.c_allocator);
            let it = std.mem.splitScalar(u8, no_nl, ',');
            let first = true;
            while (part := it.next()) {
                if (!first) list.appendByte(',') catch {};
                first = false;
                list.appendSlice(feTrimHtmlWs(part)) catch {};
            }
            return list.toOwnedSlice() catch null;
        }
        const tr = feTrimHtmlWs(no_nl);
        let out = OwnedBytes.fromSlice(std.heap.c_allocator, tr) catch return null;
        return out.toOwnedSlice() catch null;
    }
    if (std.mem.eql(u8, t, "number")) {
        if (feParseInputNumber(raw) == null) {
            let empty_out = OwnedBytes.init(std.heap.c_allocator);
            return empty_out.toOwnedSlice() catch null;
        }
        let out = OwnedBytes.fromSlice(std.heap.c_allocator, raw) catch return null;
        return out.toOwnedSlice() catch null;
    }
    if (std.mem.eql(u8, t, "date") || std.mem.eql(u8, t, "month") ||
        std.mem.eql(u8, t, "week") || std.mem.eql(u8, t, "time") ||
        std.mem.eql(u8, t, "datetime-local"))
    {
        if (feParseInputByType(t, raw) == null) {
            let empty_out = OwnedBytes.init(std.heap.c_allocator);
            return empty_out.toOwnedSlice() catch null;
        }
        let out = OwnedBytes.fromSlice(std.heap.c_allocator, raw) catch return null;
        return out.toOwnedSlice() catch null;
    }
    if (std.mem.eql(u8, t, "range")) {
        let min_v: f64 = 0.0;
        let max_v: f64 = 100.0;
        if (ma := min_attr) {
            if (ma.len > 0) {
                if (m := feParseInputNumber(ma)) min_v = m;
            }
        }
        if (mxa := max_attr) {
            if (mxa.len > 0) {
                if (m := feParseInputNumber(mxa)) max_v = m;
            }
        }
        let n = feParseInputNumber(raw) orelse (if (max_v < min_v) min_v else min_v + (max_v - min_v) / 2.0);
        if (n > max_v) n = max_v;
        if (n < min_v) n = min_v;
        if (step := feResolvedInputStep(t, step_attr)) {
            if (max_v >= min_v) {
                const base = feResolvedInputStepBase(t, min_attr, null);
                const off = (n - base) / step;
                if (@abs(off - @round(off)) > STEP_ALIGNMENT_EPSILON) {
                    const low = base + @floor(off) * step;
                    const high = base + @ceil(off) * step;
                    let cand = if (n - low < high - n) low else high;
                    if (cand > max_v) cand = low;
                    if (cand < min_v) cand = high;
                    if (cand >= min_v && cand <= max_v) n = cand;
                }
            }
        }
        let buf: [64]u8 = [0; 64];
        const s = std.fmt.bufPrint(buf[0..], "{d}", .{n}) catch "";
        let out = OwnedBytes.fromSlice(std.heap.c_allocator, s) catch return null;
        return out.toOwnedSlice() catch null;
    }
    if (std.mem.eql(u8, t, "color")) {
        const no_nl = feStripNewlinesAlloc(raw) ?? return null;
        defer feFreeAlloc(no_nl);
        let valid_hex = no_nl.len == 7 && no_nl[0] == '#';
        if (valid_hex) {
            let i: usize = 1;
            while (i < 7) : (i += 1) {
                const c = no_nl[i];
                const is_h = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                if (!is_h) {
                    valid_hex = false;
                    break;
                }
            }
        }
        let out = OwnedBytes.init(std.heap.c_allocator);
        if (valid_hex) {
            let i: usize = 0;
            while (i < 7) : (i += 1) {
                const c = no_nl[i];
                out.appendByte(if (c >= 'A' && c <= 'Z') (c + 32) else c) catch return null;
            }
        } else {
            out.appendSlice("#000000") catch return null;
        }
        return out.toOwnedSlice() catch null;
    }
    let out = OwnedBytes.fromSlice(std.heap.c_allocator, raw) catch return null;
    return out.toOwnedSlice() catch null;
}

// ============================================================================
// Constraint Validation Core (input, textarea, select, button)
// ============================================================================

fn feIsControlDisabled(ctx: *JSContext, control: JSValue): bool {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const hook = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_isElementDisabled") };
    defer JS_FreeValue(ctx, hook);
    if (JS_IsFunction(ctx, hook)) {
        const r = feCall1(ctx, hook, jsUndefined(), control);
        defer JS_FreeValue(ctx, r);
        if (jsIsException(r)) {
            feClearExc(ctx);
            return false;
        }
        return jsToBool(ctx, r);
    }
    return feGetPropBool(ctx, control, "disabled");
}

fn feGetParentElOrNode(ctx: *JSContext, node: JSValue): JSValue {
    let p = unsafe { JS_GetPropertyStr(ctx, node, "parentNode") };
    if (jsIsNull(p) || jsIsUndefined(p)) {
        JS_FreeValue(ctx, p);
        p = unsafe { JS_GetPropertyStr(ctx, node, "parentElement") };
    }
    return p;
}

fn feIsDisabledByAncestorFieldset(ctx: *JSContext, control: JSValue): bool {
    if (!feIsObj(control)) return false;
    let prev = JS_DupValue(ctx, control);
    let p = feGetParentElOrNode(ctx, control);
    let depth: usize = 0;
    while (feIsObj(p) && depth < 512) : (depth += 1) {
        let tag_buf: [32]u8 = [0; 32];
        const tag = tag_buf[0..feGetTagLowerLen(ctx, p, tag_buf[0..])];
        if (std.mem.eql(u8, tag, "fieldset")) {
            let fs_disabled = feGetPropBool(ctx, p, "disabled");
            if (!fs_disabled) fs_disabled = feHasAttr(ctx, p, "disabled");
            if (fs_disabled) {
            let first_legend = jsNull();
            let child = unsafe { JS_GetPropertyStr(ctx, p, "firstChild") };
            let c_depth: usize = 0;
            while (feIsObj(child) && c_depth < 4096) : (c_depth += 1) {
                if (feGetNodeType(ctx, child) == 1) {
                    let ctag_buf: [32]u8 = [0; 32];
                    const ctag = ctag_buf[0..feGetTagLowerLen(ctx, child, ctag_buf[0..])];
                    if (std.mem.eql(u8, ctag, "legend")) {
                        first_legend = child;
                        break;
                    }
                }
                const next = unsafe { JS_GetPropertyStr(ctx, child, "nextSibling") };
                JS_FreeValue(ctx, child);
                child = next;
            }
            const is_in_first_legend = feIsObj(first_legend) && feSameObj(prev, first_legend);
            if (!feIsObj(first_legend)) JS_FreeValue(ctx, child);
            JS_FreeValue(ctx, first_legend);
            if (!is_in_first_legend) {
                JS_FreeValue(ctx, prev);
                JS_FreeValue(ctx, p);
                return true;
            }
            }
        }
        JS_FreeValue(ctx, prev);
        prev = p;
        p = feGetParentElOrNode(ctx, prev);
    }
    JS_FreeValue(ctx, prev);
    JS_FreeValue(ctx, p);
    return false;
}

fn feHasAncestorDatalist(ctx: *JSContext, control: JSValue): bool {
    if (!feIsObj(control)) return false;
    let p = feGetParentElOrNode(ctx, control);
    let depth: usize = 0;
    while (feIsObj(p) && depth < 512) : (depth += 1) {
        let tag_buf: [32]u8 = [0; 32];
        const tag = tag_buf[0..feGetTagLowerLen(ctx, p, tag_buf[0..])];
        if (std.mem.eql(u8, tag, "datalist")) {
            JS_FreeValue(ctx, p);
            return true;
        }
        const next = feGetParentElOrNode(ctx, p);
        JS_FreeValue(ctx, p);
        p = next;
    }
    JS_FreeValue(ctx, p);
    return false;
}

fn feToLowerLen(s: []const u8, buf: []u8): usize {
    const n = @min(s.len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        const c = s[i];
        buf[i] = if (c >= 'A' && c <= 'Z') (c + 32) else c;
    }
    return n;
}

fn feGetControlTypeLowerLen(ctx: *JSContext, control: JSValue, default_type: []const u8, buf: []u8): usize {
    const tv = unsafe { JS_GetPropertyStr(ctx, control, "type") };
    defer JS_FreeValue(ctx, tv);
    if (jsIsNull(tv) || jsIsUndefined(tv)) {
        return feToLowerLen(default_type, buf);
    }
    const s = feJsValToAlloc(ctx, tv) ?? return feToLowerLen(default_type, buf);
    defer feFreeAlloc(s);
    if (s.len == 0) return feToLowerLen(default_type, buf);
    return feToLowerLen(s, buf);
}

fn feComputeWillValidate(ctx: *JSContext, control: JSValue): bool {
    if (!feIsObj(control)) return false;
    let tag_buf: [32]u8 = [0; 32];
    const tag = tag_buf[0..feGetTagLowerLen(ctx, control, tag_buf[0..])];
    if (std.mem.eql(u8, tag, "input")) {
        let t_buf: [32]u8 = [0; 32];
        const t_len = feGetControlTypeLowerLen(ctx, control, "text", t_buf[0..]);
        const t = t_buf[0..t_len];
        if (std.mem.eql(u8, t, "hidden") || std.mem.eql(u8, t, "reset") ||
            std.mem.eql(u8, t, "submit") || std.mem.eql(u8, t, "button") ||
            std.mem.eql(u8, t, "image"))
        {
            return false;
        }
        if (feIsControlDisabled(ctx, control)) return false;
        if (feGetPropBool(ctx, control, "readOnly")) return false;
    } else if (std.mem.eql(u8, tag, "textarea")) {
        if (feIsControlDisabled(ctx, control)) return false;
        if (feGetPropBool(ctx, control, "readOnly")) return false;
    } else if (std.mem.eql(u8, tag, "select")) {
        if (feIsControlDisabled(ctx, control)) return false;
    } else if (std.mem.eql(u8, tag, "button")) {
        if (feIsControlDisabled(ctx, control)) return false;
        let t_buf: [32]u8 = [0; 32];
        const t_len = feGetControlTypeLowerLen(ctx, control, "submit", t_buf[0..]);
        const t = t_buf[0..t_len];
        if (!std.mem.eql(u8, t, "submit")) return false;
    } else {
        return false;
    }
    if (feIsDisabledByAncestorFieldset(ctx, control)) return false;
    if (feHasAncestorDatalist(ctx, control)) return false;
    return true;
}

fn feIsValidEmailAddress(s: []const u8): bool {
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

fn feIsValidUrlString(ctx: *JSContext, s: []const u8): bool {
    if (s.len == 0) return false;
    const s_js = jsNewString(ctx, s);
    defer JS_FreeValue(ctx, s_js);
    const u = feNewGlobal1(ctx, "URL", s_js);
    defer JS_FreeValue(ctx, u);
    if (jsIsException(u)) {
        feClearExc(ctx);
        return false;
    }
    return feIsObj(u);
}

fn feTestPatternRegexJs(ctx: *JSContext, pattern: []const u8, val: []const u8): bool {
    const pat_js = jsNewString(ctx, pattern);
    const flags_v = jsNewString(ctx, "v");
    defer JS_FreeValue(ctx, pat_js);
    defer JS_FreeValue(ctx, flags_v);

    const check_re = feNewGlobal2(ctx, "RegExp", pat_js, flags_v);
    if (jsIsException(check_re) || !feIsObj(check_re)) {
        if (jsIsException(check_re)) feClearExc(ctx);
        JS_FreeValue(ctx, check_re);
        return true;
    }
    JS_FreeValue(ctx, check_re);

    let wrapped = OwnedBytes.init(std.heap.c_allocator);
    wrapped.appendSlice("^(?:") catch return true;
    wrapped.appendSlice(pattern) catch return true;
    wrapped.appendSlice(")$") catch return true;
    const w_js = jsNewString(ctx, wrapped.asSlice());
    defer JS_FreeValue(ctx, w_js);
    const re = feNewGlobal2(ctx, "RegExp", w_js, flags_v);
    defer JS_FreeValue(ctx, re);
    if (jsIsException(re) || !feIsObj(re)) {
        if (jsIsException(re)) feClearExc(ctx);
        return true;
    }

    const val_js = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, val_js);
    const res = feCallMethod1(ctx, re, "test", val_js);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        feClearExc(ctx);
        return true;
    }
    return jsToBool(ctx, res);
}

struct FeValidityFlags {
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

fn feRadioGroupHasChecked(ctx: *JSContext, control: JSValue): bool {
    if (feGetPropBool(ctx, control, "checked")) return true;
    const name_v = feGetAttr(ctx, control, "name");
    defer JS_FreeValue(ctx, name_v);
    const my_name = feJsValToAlloc(ctx, name_v) ?? return false;
    defer feFreeAlloc(my_name);
    if (my_name.len == 0) return false;

    const my_form = unsafe { JS_GetPropertyStr(ctx, control, "form") };
    defer JS_FreeValue(ctx, my_form);

    let root = feCallMethod0(ctx, control, "getRootNode");
    if (!feIsObj(root)) {
        JS_FreeValue(ctx, root);
        root = JS_DupValue(ctx, control);
        while (true) {
            const p = unsafe { JS_GetPropertyStr(ctx, root, "parentNode") };
            if (!feIsObj(p)) {
                JS_FreeValue(ctx, p);
                break;
            }
            JS_FreeValue(ctx, root);
            root = p;
        }
    }
    defer JS_FreeValue(ctx, root);

    const sel = jsNewString(ctx, "input[type=\"radio\"]");
    defer JS_FreeValue(ctx, sel);
    const radios = feCallMethod1(ctx, root, "querySelectorAll", sel);
    defer JS_FreeValue(ctx, radios);
    if (!feIsObj(radios)) return false;
    const n = feGetPropU32(ctx, radios, "length");
    let i: u32 = 0;
    while (i < n) : (i += 1) {
        const r = JS_GetPropertyUint32(ctx, radios, i);
        if (!feIsObj(r)) {
            JS_FreeValue(ctx, r);
            continue;
        }
        const rn_v = feGetAttr(ctx, r, "name");
        let same_name = false;
        if (rn := feJsValToAlloc(ctx, rn_v)) {
            same_name = std.mem.eql(u8, rn, my_name);
            feFreeAlloc(rn);
        }
        JS_FreeValue(ctx, rn_v);
        if (same_name) {
            const rf = unsafe { JS_GetPropertyStr(ctx, r, "form") };
            const same_form = (jsIsNull(my_form) && jsIsNull(rf)) || feSameObj(my_form, rf);
            JS_FreeValue(ctx, rf);
            if (same_form && feGetPropBool(ctx, r, "checked")) {
                JS_FreeValue(ctx, r);
                return true;
            }
        }
        JS_FreeValue(ctx, r);
    }
    return false;
}

fn feComputeValidityFlags(ctx: *JSContext, control: JSValue): FeValidityFlags {
    let f = FeValidityFlags{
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
    if (!feIsObj(control)) return f;

    if (feGetPropBool(ctx, control, "_customValidityMessage")) {
        f.custom_error = true;
    }

    let tag_buf: [32]u8 = [0; 32];
    const tag = tag_buf[0..feGetTagLowerLen(ctx, control, tag_buf[0..])];

    if (std.mem.eql(u8, tag, "input")) {
        let t_buf: [32]u8 = [0; 32];
        const t_len = feGetControlTypeLowerLen(ctx, control, "text", t_buf[0..]);
        const t = t_buf[0..t_len];
        const val_v = unsafe { JS_GetPropertyStr(ctx, control, "value") };
        defer JS_FreeValue(ctx, val_v);
        const val_s: []u8 = if (jsIsNull(val_v) || jsIsUndefined(val_v)) g_fe_empty_mut[0..0] else (feJsValToAlloc(ctx, val_v) ?? g_fe_empty_mut[0..0]);
        defer feFreeAlloc(val_s);
        const val_js_len: u32 = if (jsIsNull(val_v) || jsIsUndefined(val_v)) 0 else feGetPropU32(ctx, val_v, "length");

        const required = feGetPropBool(ctx, control, "required");
        if (required &&
            !std.mem.eql(u8, t, "submit") && !std.mem.eql(u8, t, "reset") &&
            !std.mem.eql(u8, t, "button") && !std.mem.eql(u8, t, "image"))
        {
            if (std.mem.eql(u8, t, "checkbox")) {
                if (!feGetPropBool(ctx, control, "checked")) f.value_missing = true;
            } else if (std.mem.eql(u8, t, "radio")) {
                if (!feRadioGroupHasChecked(ctx, control)) f.value_missing = true;
            } else if (val_s.len == 0) {
                f.value_missing = true;
            }
        }

        const multiple = feGetPropBool(ctx, control, "multiple");
        if (val_s.len > 0) {
            if (std.mem.eql(u8, t, "email")) {
                if (multiple) {
                    let it = std.mem.splitScalar(u8, val_s, ',');
                    while (part := it.next()) {
                        const no_nl = feStripNewlinesAlloc(part) ?? continue;
                        const ok = feIsValidEmailAddress(feTrimHtmlWs(no_nl));
                        feFreeAlloc(no_nl);
                        if (!ok) {
                            f.type_mismatch = true;
                            break;
                        }
                    }
                } else {
                    const no_nl = feStripNewlinesAlloc(val_s) ?? "";
                    if (!feIsValidEmailAddress(feTrimHtmlWs(no_nl))) f.type_mismatch = true;
                    feFreeAlloc(no_nl);
                }
            } else if (std.mem.eql(u8, t, "url")) {
                const no_nl = feStripNewlinesAlloc(val_s) ?? "";
                if (!feIsValidUrlString(ctx, feTrimHtmlWs(no_nl))) f.type_mismatch = true;
                feFreeAlloc(no_nl);
            }
        }

        const pat_v = feGetAttr(ctx, control, "pattern");
        defer JS_FreeValue(ctx, pat_v);
        if (val_s.len > 0 && !jsIsNull(pat_v) && !jsIsUndefined(pat_v)) {
            if (pat_s := feJsValToAlloc(ctx, pat_v)) {
                defer feFreeAlloc(pat_s);
                if (pat_s.len > 0) {
                    if (std.mem.eql(u8, t, "email") && multiple) {
                        let it = std.mem.splitScalar(u8, val_s, ',');
                        while (part := it.next()) {
                            const no_nl = feStripNewlinesAlloc(part) ?? continue;
                            const ok = feTestPatternRegexJs(ctx, pat_s, feTrimHtmlWs(no_nl));
                            feFreeAlloc(no_nl);
                            if (!ok) {
                                f.pattern_mismatch = true;
                                break;
                            }
                        }
                    } else {
                        if (!feTestPatternRegexJs(ctx, pat_s, val_s)) f.pattern_mismatch = true;
                    }
                }
            }
        }

        if (feGetPropBool(ctx, control, "_userEdited")) {
            const ml = feGetPropI32(ctx, control, "maxLength", -1);
            if (ml >= 0 && val_js_len > @as(u32, @intCast(ml))) f.too_long = true;
            const mn = feGetPropI32(ctx, control, "minLength", -1);
            if (mn >= 0 && val_js_len > 0 && val_js_len < @as(u32, @intCast(mn))) f.too_short = true;
        }

        if (feIsSteppableInputType(t) && val_s.len > 0) {
            if (num := feParseInputByType(t, val_s)) {
                const min_v = feGetAttr(ctx, control, "min");
                const max_v = feGetAttr(ctx, control, "max");
                const step_v = feGetAttr(ctx, control, "step");
                defer JS_FreeValue(ctx, min_v);
                defer JS_FreeValue(ctx, max_v);
                defer JS_FreeValue(ctx, step_v);

                let min_n: f64? = null;
                if (!jsIsNull(min_v) && !jsIsUndefined(min_v)) {
                    if (ms := feJsValToAlloc(ctx, min_v)) {
                        if (ms.len > 0) min_n = feParseInputByType(t, ms);
                        feFreeAlloc(ms);
                    }
                }
                let max_n: f64? = null;
                if (!jsIsNull(max_v) && !jsIsUndefined(max_v)) {
                    if (mxs := feJsValToAlloc(ctx, max_v)) {
                        if (mxs.len > 0) max_n = feParseInputByType(t, mxs);
                        feFreeAlloc(mxs);
                    }
                }
                if (mn := min_n) {
                    if (num < mn) f.range_underflow = true;
                }
                if (mx := max_n) {
                    if (num > mx) f.range_overflow = true;
                }
                let step_s_opt: ([]const u8)? = null;
                let step_alloc: []u8 = "";
                if (!jsIsNull(step_v) && !jsIsUndefined(step_v)) {
                    if (ss := feJsValToAlloc(ctx, step_v)) {
                        step_alloc = ss;
                        step_s_opt = ss;
                    }
                }
                defer feFreeAlloc(step_alloc);
                if (step := feResolvedInputStep(t, step_s_opt)) {
                    if (step > 0.0) {
                        let base = feStepBaseDefaultForType(t);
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
    } else if (std.mem.eql(u8, tag, "textarea")) {
        const dis = feIsControlDisabled(ctx, control);
        const ro = feGetPropBool(ctx, control, "readOnly");
        if (!dis && !ro) {
            const val_v = unsafe { JS_GetPropertyStr(ctx, control, "value") };
            defer JS_FreeValue(ctx, val_v);
            const val_s: []u8 = if (jsIsNull(val_v) || jsIsUndefined(val_v)) g_fe_empty_mut[0..0] else (feJsValToAlloc(ctx, val_v) ?? g_fe_empty_mut[0..0]);
            defer feFreeAlloc(val_s);
            const val_js_len: u32 = if (jsIsNull(val_v) || jsIsUndefined(val_v)) 0 else feGetPropU32(ctx, val_v, "length");

            if (feGetPropBool(ctx, control, "required") && val_s.len == 0) {
                f.value_missing = true;
            }
            if (feGetPropBool(ctx, control, "_userEdited")) {
                const ml = feGetPropI32(ctx, control, "maxLength", -1);
                if (ml >= 0 && val_js_len > @as(u32, @intCast(ml))) f.too_long = true;
                const mn = feGetPropI32(ctx, control, "minLength", -1);
                if (mn >= 0 && val_js_len > 0 && val_js_len < @as(u32, @intCast(mn))) f.too_short = true;
            }
        }
    } else if (std.mem.eql(u8, tag, "select")) {
        if (feGetPropBool(ctx, control, "required")) {
            const val_v = unsafe { JS_GetPropertyStr(ctx, control, "value") };
            defer JS_FreeValue(ctx, val_v);
            if (jsIsNull(val_v) || jsIsUndefined(val_v)) {
                f.value_missing = true;
            } else {
                const val_s = feJsValToAlloc(ctx, val_v) ?? "";
                if (val_s.len == 0) f.value_missing = true;
                feFreeAlloc(val_s);
            }
        }
    }

    f.valid = !(f.value_missing || f.type_mismatch || f.pattern_mismatch || f.too_long ||
        f.too_short || f.range_underflow || f.range_overflow || f.step_mismatch ||
        f.bad_input || f.custom_error);
    return f;
}

fn feComputeValidationMessage(ctx: *JSContext, control: JSValue): JSValue {
    if (!feComputeWillValidate(ctx, control)) return jsNewString(ctx, "");
    const flags = feComputeValidityFlags(ctx, control);
    if (flags.valid) return jsNewString(ctx, "");
    if (flags.custom_error) {
        const cvm = unsafe { JS_GetPropertyStr(ctx, control, "_customValidityMessage") };
        if (!jsIsUndefined(cvm) && !jsIsNull(cvm) && jsToBool(ctx, cvm)) return cvm;
        JS_FreeValue(ctx, cvm);
    }
    if (flags.value_missing) {
        let tag_buf: [32]u8 = [0; 32];
        const tag = tag_buf[0..feGetTagLowerLen(ctx, control, tag_buf[0..])];
        if (std.mem.eql(u8, tag, "select")) return jsNewString(ctx, "Please select an item in the list.");
        return jsNewString(ctx, "Please fill out this field.");
    }
    if (flags.type_mismatch) return jsNewString(ctx, "Please enter a valid value.");
    if (flags.pattern_mismatch) return jsNewString(ctx, "Please match the requested format.");
    if (flags.too_long) return jsNewString(ctx, "Please shorten this text.");
    if (flags.too_short) return jsNewString(ctx, "Please lengthen this text.");
    if (flags.range_underflow) return jsNewString(ctx, "Value is below the minimum.");
    if (flags.range_overflow) return jsNewString(ctx, "Value is above the maximum.");
    if (flags.step_mismatch) return jsNewString(ctx, "Please enter a valid value.");
    if (flags.bad_input) return jsNewString(ctx, "Please enter a valid value.");
    return jsNewString(ctx, "");
}

// ============================================================================
// ValidityState Constructor & Prototype & makeValidityState
// ============================================================================

fn feCreateValidityStateObj(ctx: *JSContext, ctrl: JSValue): JSValue {
    const st = getFormsExtraState(ctx) orelse return webidlThrowTypeError(ctx, "ValidityState state missing");
    const obj = JS_NewObject(ctx);
    if (jsIsException(obj)) return obj;
    if (feIsObj(st.validity_proto)) {
        * = JS_SetPrototype(ctx, obj, st.validity_proto);
    }
    if (feIsObj(ctrl)) {
        feWmSet(ctx, st, st.validity_control_map, obj, ctrl);
    }
    return obj;
}

@c fn qjs_validity_state_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target;
    * = argc;
    * = argv;
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn feGetValidityFlag(ctx: *JSContext, this_val: JSValue, idx: i32): JSValue {
    const st = getFormsExtraState(ctx) orelse return webidlThrowTypeError(ctx, "Illegal invocation");
    const ctrl = feWmGet(ctx, st, st.validity_control_map, this_val);
    defer JS_FreeValue(ctx, ctrl);
    if (!feIsObj(ctrl)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const f = feComputeValidityFlags(ctx, ctrl);
    if (idx == 0) return jsBool(f.value_missing);
    if (idx == 1) return jsBool(f.type_mismatch);
    if (idx == 2) return jsBool(f.pattern_mismatch);
    if (idx == 3) return jsBool(f.too_long);
    if (idx == 4) return jsBool(f.too_short);
    if (idx == 5) return jsBool(f.range_underflow);
    if (idx == 6) return jsBool(f.range_overflow);
    if (idx == 7) return jsBool(f.step_mismatch);
    if (idx == 8) return jsBool(f.bad_input);
    if (idx == 9) return jsBool(f.custom_error);
    return jsBool(f.valid);
}

@c fn qjs_vs_get_value_missing(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 0);
}
@c fn qjs_vs_get_type_mismatch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 1);
}
@c fn qjs_vs_get_pattern_mismatch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 2);
}
@c fn qjs_vs_get_too_long(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 3);
}
@c fn qjs_vs_get_too_short(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 4);
}
@c fn qjs_vs_get_range_underflow(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 5);
}
@c fn qjs_vs_get_range_overflow(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 6);
}
@c fn qjs_vs_get_step_mismatch(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 7);
}
@c fn qjs_vs_get_bad_input(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 8);
}
@c fn qjs_vs_get_custom_error(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 9);
}
@c fn qjs_vs_get_valid(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv; return feGetValidityFlag(ctx, this_val, 10);
}

fn feMakeValidityState(ctx: *JSContext, control: JSValue): JSValue {
    const st = getFormsExtraState(ctx) orelse return jsNull();
    if (!feIsObj(control)) {
        return feCreateValidityStateObj(ctx, control);
    }
    const cached = feWmGet(ctx, st, st.validity_state_cache, control);
    if (!jsIsUndefined(cached) && !jsIsNull(cached)) return cached;
    JS_FreeValue(ctx, cached);

    const vs = feCreateValidityStateObj(ctx, control);
    if (!jsIsException(vs) && feIsObj(vs)) {
        feWmSet(ctx, st, st.validity_state_cache, control, vs);
    }
    return vs;
}

// ============================================================================
// JS Bridge Functions for validity.js
// ============================================================================

@c fn qjs_is_steppable_input_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const s = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? return jsBool(false);
    defer feFreeAlloc(s);
    return jsBool(feIsSteppableInputType(s));
}

@c fn qjs_accepts_value_as_date_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const s = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? return jsBool(false);
    defer feFreeAlloc(s);
    return jsBool(feAcceptsValueAsDateType(s));
}

@c fn qjs_parse_input_by_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const val = unsafe { argv[1] };
    if (jsIsNull(val) || jsIsUndefined(val)) return jsNull();
    const t = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? return jsNull();
    defer feFreeAlloc(t);
    const s = feJsValToAlloc(ctx, val) ?? return jsNull();
    defer feFreeAlloc(s);
    if (s.len == 0) return jsNull();
    if (n := feParseInputByType(t, s)) return jsFloat(n);
    return jsNull();
}

@c fn qjs_serialize_input_by_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    const t = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? return jsNewString(ctx, "");
    defer feFreeAlloc(t);
    let n: f64 = 0.0;
    * = JS_ToFloat64(ctx, &n, unsafe { argv[1] });
    return feSerializeInputByTypeJs(ctx, t, n);
}

@c fn qjs_value_as_date_from_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const t = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? return jsNull();
    defer feFreeAlloc(t);
    if (!feAcceptsValueAsDateType(t)) return jsNull();
    const val = unsafe { argv[1] };
    if (jsIsNull(val) || jsIsUndefined(val)) return jsNull();
    const s = feJsValToAlloc(ctx, val) ?? return jsNull();
    defer feFreeAlloc(s);
    const n = feParseInputByType(t, s) ?? return jsNull();
    let ms = n;
    if (std.mem.eql(u8, t, "month")) {
        ms = feUtcMs(MONTH_VALUE_EPOCH_YEAR, @as(i64, @intFromFloat(n)), 1, 0, 0, 0, 0);
    }
    return feNewGlobal1(ctx, "Date", jsFloat(ms));
}

@c fn qjs_value_as_date_to_string(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const t = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? return jsNull();
    defer feFreeAlloc(t);
    if (!feAcceptsValueAsDateType(t)) return jsNull();
    const d = unsafe { argv[1] };
    if (jsIsNull(d)) return jsNewString(ctx, "");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const date_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Date") };
    defer JS_FreeValue(ctx, date_ctor);
    if (JS_IsInstanceOf(ctx, d, date_ctor) <= 0) return jsNewString(ctx, "");
    const tm_v = feCallMethod0(ctx, d, "getTime");
    defer JS_FreeValue(ctx, tm_v);
    let tm: f64 = std.math.nan(f64);
    * = JS_ToFloat64(ctx, &tm, tm_v);
    if (!std.math.isFinite(tm)) return jsNewString(ctx, "");
    let out_js = jsUndefined();
    if (std.mem.eql(u8, t, "month")) {
        const y_v = feCallMethod0(ctx, d, "getUTCFullYear");
        const m_v = feCallMethod0(ctx, d, "getUTCMonth");
        defer JS_FreeValue(ctx, y_v);
        defer JS_FreeValue(ctx, m_v);
        let yy: i32 = 1970;
        let mm: i32 = 0;
        * = JS_ToInt32(ctx, &yy, y_v);
        * = JS_ToInt32(ctx, &mm, m_v);
        const months = @as(f64, @floatFromInt((@as(i64, yy) - MONTH_VALUE_EPOCH_YEAR) * 12 + @as(i64, mm)));
        out_js = feSerializeInputByTypeJs(ctx, t, months);
    } else {
        out_js = feSerializeInputByTypeJs(ctx, t, tm);
    }
    const out_s = feJsValToAlloc(ctx, out_js) ?? "";
    defer feFreeAlloc(out_s);
    if (feParseInputByType(t, out_s) == null) {
        JS_FreeValue(ctx, out_js);
        return jsNewString(ctx, "");
    }
    return out_js;
}

@c fn qjs_resolved_input_step(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const t = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? return jsNull();
    defer feFreeAlloc(t);
    let step_alloc: []u8 = "";
    let step_opt: ([]const u8)? = null;
    if (argc >= 2 && !jsIsNull(unsafe { argv[1] }) && !jsIsUndefined(unsafe { argv[1] })) {
        if (sa := feJsValToAlloc(ctx, unsafe { argv[1] })) {
            step_alloc = sa;
            step_opt = sa;
        }
    }
    defer feFreeAlloc(step_alloc);
    if (step := feResolvedInputStep(t, step_opt)) return jsFloat(step);
    return jsNull();
}

@c fn qjs_resolved_input_step_base(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsFloat(0.0);
    const t = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? return jsFloat(0.0);
    defer feFreeAlloc(t);
    let min_alloc: []u8 = "";
    let min_opt: ([]const u8)? = null;
    if (argc >= 2 && !jsIsNull(unsafe { argv[1] }) && !jsIsUndefined(unsafe { argv[1] })) {
        if (ma := feJsValToAlloc(ctx, unsafe { argv[1] })) {
            min_alloc = ma;
            min_opt = ma;
        }
    }
    defer feFreeAlloc(min_alloc);
    let val_alloc: []u8 = "";
    let val_opt: ([]const u8)? = null;
    if (argc >= 3 && !jsIsNull(unsafe { argv[2] }) && !jsIsUndefined(unsafe { argv[2] })) {
        if (va := feJsValToAlloc(ctx, unsafe { argv[2] })) {
            val_alloc = va;
            val_opt = va;
        }
    }
    defer feFreeAlloc(val_alloc);
    return jsFloat(feResolvedInputStepBase(t, min_opt, val_opt));
}

@c fn qjs_sanitize_input_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    const t = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? return jsNewString(ctx, "");
    defer feFreeAlloc(t);
    const raw_v = unsafe { argv[1] };
    const raw: []u8 = if (jsIsNull(raw_v) || jsIsUndefined(raw_v)) g_fe_empty_mut[0..0] else (feJsValToAlloc(ctx, raw_v) ?? g_fe_empty_mut[0..0]);
    defer feFreeAlloc(raw);

    let multiple = false;
    let min_alloc: []u8 = "";
    let min_opt: ([]const u8)? = null;
    let max_alloc: []u8 = "";
    let max_opt: ([]const u8)? = null;
    let step_alloc: []u8 = "";
    let step_opt: ([]const u8)? = null;
    if (argc >= 3 && feIsObj(unsafe { argv[2] })) {
        const opts = unsafe { argv[2] };
        multiple = feGetPropBool(ctx, opts, "multiple");
        const mv = unsafe { JS_GetPropertyStr(ctx, opts, "minAttr") };
        if (!jsIsNull(mv) && !jsIsUndefined(mv)) {
            if (ma := feJsValToAlloc(ctx, mv)) { min_alloc = ma; min_opt = ma; }
        }
        JS_FreeValue(ctx, mv);
        const mxv = unsafe { JS_GetPropertyStr(ctx, opts, "maxAttr") };
        if (!jsIsNull(mxv) && !jsIsUndefined(mxv)) {
            if (mxa := feJsValToAlloc(ctx, mxv)) { max_alloc = mxa; max_opt = mxa; }
        }
        JS_FreeValue(ctx, mxv);
        const sv = unsafe { JS_GetPropertyStr(ctx, opts, "stepAttr") };
        if (!jsIsNull(sv) && !jsIsUndefined(sv)) {
            if (sa := feJsValToAlloc(ctx, sv)) { step_alloc = sa; step_opt = sa; }
        }
        JS_FreeValue(ctx, sv);
    }
    defer feFreeAlloc(min_alloc);
    defer feFreeAlloc(max_alloc);
    defer feFreeAlloc(step_alloc);

    if (out := feSanitizeInputValueAlloc(t, raw, multiple, min_opt, max_opt, step_opt)) {
        defer feFreeAlloc(out);
        return jsNewString(ctx, out);
    }
    return jsNewString(ctx, raw);
}

@c fn qjs_compute_input_step(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const obj = JS_NewObject(ctx);
    if (argc < 6) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "error", jsNewString(ctx, "InvalidStateError")); }
        return obj;
    }
    const t = feJsValToAlloc(ctx, unsafe { argv[0] }) ?? "";
    defer feFreeAlloc(t);
    if (!feIsSteppableInputType(t)) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "error", jsNewString(ctx, "InvalidStateError")); }
        return obj;
    }
    let step_alloc: []u8 = "";
    let step_opt: ([]const u8)? = null;
    if (!jsIsNull(unsafe { argv[4] }) && !jsIsUndefined(unsafe { argv[4] })) {
        if (sa := feJsValToAlloc(ctx, unsafe { argv[4] })) { step_alloc = sa; step_opt = sa; }
    }
    defer feFreeAlloc(step_alloc);
    const step = feResolvedInputStep(t, step_opt) orelse {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "error", jsNewString(ctx, "InvalidStateError")); }
        return obj;
    };

    let min_alloc: []u8 = "";
    let min_opt: ([]const u8)? = null;
    if (!jsIsNull(unsafe { argv[2] }) && !jsIsUndefined(unsafe { argv[2] })) {
        if (ma := feJsValToAlloc(ctx, unsafe { argv[2] })) { min_alloc = ma; min_opt = ma; }
    }
    defer feFreeAlloc(min_alloc);
    let max_alloc: []u8 = "";
    let max_opt: ([]const u8)? = null;
    if (!jsIsNull(unsafe { argv[3] }) && !jsIsUndefined(unsafe { argv[3] })) {
        if (mxa := feJsValToAlloc(ctx, unsafe { argv[3] })) { max_alloc = mxa; max_opt = mxa; }
    }
    defer feFreeAlloc(max_alloc);
    let val_alloc: []u8 = "";
    let val_opt: ([]const u8)? = null;
    if (argc >= 7 && !jsIsNull(unsafe { argv[6] }) && !jsIsUndefined(unsafe { argv[6] })) {
        if (va := feJsValToAlloc(ctx, unsafe { argv[6] })) { val_alloc = va; val_opt = va; }
    }
    defer feFreeAlloc(val_alloc);

    const base = feResolvedInputStepBase(t, min_opt, val_opt);
    let min_n: f64? = null;
    if (ma := min_opt) { if (ma.len > 0) min_n = feParseInputByType(t, ma); }
    let max_n: f64? = null;
    if (mxa := max_opt) { if (mxa.len > 0) max_n = feParseInputByType(t, mxa); }
    if (std.mem.eql(u8, t, "range")) {
        if (min_n == null) min_n = 0.0;
        if (max_n == null) max_n = 100.0;
    }

    const cur_s = if (jsIsNull(unsafe { argv[1] }) || jsIsUndefined(unsafe { argv[1] })) "" else (feJsValToAlloc(ctx, unsafe { argv[1] }) ?? "");
    defer feFreeAlloc(cur_s);
    let current = feParseInputByType(t, cur_s) orelse blk: {
        let c: f64 = 0.0;
        if (mn := min_n) { if (c < mn) c = mn; }
        if (mx := max_n) { if (c > mx) c = mx; }
        break :blk c;
    };

    let n_step: f64 = 0.0;
    * = JS_ToFloat64(ctx, &n_step, unsafe { argv[5] });
    if (n_step == 0.0) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "noop", jsBool(true)); }
        return obj;
    }

    const offset = (current - base) / step;
    const step_eps = @max(STEP_ALIGNMENT_EPSILON, @abs(offset) * 1.0e-12);
    let next: f64 = 0.0;
    if (@abs(offset - @round(offset)) > step_eps) {
        if (n_step > 0.0) {
            next = base + (@ceil(offset - step_eps) + (n_step - 1.0)) * step;
        } else {
            next = base + (@floor(offset + step_eps) + (n_step + 1.0)) * step;
        }
    } else {
        next = current + n_step * step;
    }
    if (mx := max_n) {
        if (next > mx) {
            const overshoot = @ceil((next - mx) / step - step_eps);
            next = next - overshoot * step;
        }
    }
    if (mn := min_n) {
        if (next < mn) {
            const undershoot = @ceil((mn - next) / step - step_eps);
            next = next + undershoot * step;
        }
    }
    if (!std.mem.eql(u8, t, "number") && !std.mem.eql(u8, t, "range")) {
        next = @round(next);
    }
    if (mn := min_n) {
        if (next < mn) {
            unsafe { * = JS_SetPropertyStr(ctx, obj, "noop", jsBool(true)); }
            return obj;
        }
    }
    if (mx := max_n) {
        if (next > mx) {
            unsafe { * = JS_SetPropertyStr(ctx, obj, "noop", jsBool(true)); }
            return obj;
        }
    }
    if ((n_step > 0.0 && next < current) || (n_step < 0.0 && next > current)) {
        unsafe { * = JS_SetPropertyStr(ctx, obj, "noop", jsBool(true)); }
        return obj;
    }
    unsafe { * = JS_SetPropertyStr(ctx, obj, "value", feSerializeInputByTypeJs(ctx, t, next)); }
    return obj;
}

@c fn qjs_compute_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    return jsBool(feComputeWillValidate(ctx, unsafe { argv[0] }));
}

@c fn qjs_compute_validity_flags(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const ctrl = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const f = feComputeValidityFlags(ctx, ctrl);
    const obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, obj, "valueMissing", jsBool(f.value_missing));
        * = JS_SetPropertyStr(ctx, obj, "typeMismatch", jsBool(f.type_mismatch));
        * = JS_SetPropertyStr(ctx, obj, "patternMismatch", jsBool(f.pattern_mismatch));
        * = JS_SetPropertyStr(ctx, obj, "tooLong", jsBool(f.too_long));
        * = JS_SetPropertyStr(ctx, obj, "tooShort", jsBool(f.too_short));
        * = JS_SetPropertyStr(ctx, obj, "rangeUnderflow", jsBool(f.range_underflow));
        * = JS_SetPropertyStr(ctx, obj, "rangeOverflow", jsBool(f.range_overflow));
        * = JS_SetPropertyStr(ctx, obj, "stepMismatch", jsBool(f.step_mismatch));
        * = JS_SetPropertyStr(ctx, obj, "badInput", jsBool(f.bad_input));
        * = JS_SetPropertyStr(ctx, obj, "customError", jsBool(f.custom_error));
        * = JS_SetPropertyStr(ctx, obj, "valid", jsBool(f.valid));
    }
    return obj;
}

@c fn qjs_compute_validation_message(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    return feComputeValidationMessage(ctx, unsafe { argv[0] });
}

@c fn qjs_make_validity_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const ctrl = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    return feMakeValidityState(ctx, ctrl);
}

// ============================================================================
// Part 2: Selection Mixin (selection.js)
// ============================================================================

fn feSupportsSelection(ctx: *JSContext, control: JSValue): bool {
    if (!feIsObj(control)) return false;
    let tag_buf: [32]u8 = [0; 32];
    const tag = tag_buf[0..feGetTagLowerLen(ctx, control, tag_buf[0..])];
    if (std.mem.eql(u8, tag, "textarea")) return true;
    if (std.mem.eql(u8, tag, "input")) {
        const raw_type_v = feGetAttr(ctx, control, "type");
        defer JS_FreeValue(ctx, raw_type_v);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const norm_fn = unsafe { JS_GetPropertyStr(ctx, g, "normalizeInputType") };
        defer JS_FreeValue(ctx, norm_fn);
        let t_buf: [32]u8 = [0; 32];
        let t: []const u8 = "text";
        let t_alloc: []u8 = "";
        defer feFreeAlloc(t_alloc);
        if (JS_IsFunction(ctx, norm_fn)) {
            const nt = feCall1(ctx, norm_fn, jsUndefined(), raw_type_v);
            defer JS_FreeValue(ctx, nt);
            if (s := feJsValToAlloc(ctx, nt)) {
                t_alloc = s;
                t = t_buf[0..feToLowerLen(s, t_buf[0..])];
            }
        } else if (!jsIsNull(raw_type_v) && !jsIsUndefined(raw_type_v)) {
            if (s := feJsValToAlloc(ctx, raw_type_v)) {
                t_alloc = s;
                if (s.len > 0) t = t_buf[0..feToLowerLen(s, t_buf[0..])];
            }
        }
        return std.mem.eql(u8, t, "text") || std.mem.eql(u8, t, "search") ||
            std.mem.eql(u8, t, "url") || std.mem.eql(u8, t, "tel") ||
            std.mem.eql(u8, t, "password");
    }
    return false;
}

fn feGetValueRaw(ctx: *JSContext, el: JSValue): JSValue {
    if (!feIsObj(el)) return jsNewString(ctx, "");
    const underscore_val = unsafe { JS_GetPropertyStr(ctx, el, "_value") };
    if (!jsIsUndefined(underscore_val)) return underscore_val;
    JS_FreeValue(ctx, underscore_val);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Object") };
    defer JS_FreeValue(ctx, obj_ctor);
    if (feIsObj(obj_ctor) || JS_IsFunction(ctx, obj_ctor)) {
        const get_proto = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getPrototypeOf") };
        const get_desc = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
        defer JS_FreeValue(ctx, get_proto);
        defer JS_FreeValue(ctx, get_desc);
        if (JS_IsFunction(ctx, get_proto) && JS_IsFunction(ctx, get_desc)) {
            let proto = feCall1(ctx, get_proto, obj_ctor, el);
            let depth: usize = 0;
            while (feIsObj(proto) && depth < 32) : (depth += 1) {
                const key_js = jsNewString(ctx, "value");
                const desc = feCall2(ctx, get_desc, obj_ctor, proto, key_js);
                JS_FreeValue(ctx, key_js);
                if (feIsObj(desc)) {
                    const getter = unsafe { JS_GetPropertyStr(ctx, desc, "get") };
                    JS_FreeValue(ctx, desc);
                    if (JS_IsFunction(ctx, getter)) {
                        const v = feCall0(ctx, getter, el);
                        JS_FreeValue(ctx, getter);
                        JS_FreeValue(ctx, proto);
                        if (jsIsException(v)) {
                            feClearExc(ctx);
                            return jsNewString(ctx, "");
                        }
                        if (jsIsNull(v) || jsIsUndefined(v)) {
                            JS_FreeValue(ctx, v);
                            return jsNewString(ctx, "");
                        }
                        return v;
                    }
                    JS_FreeValue(ctx, getter);
                } else {
                    JS_FreeValue(ctx, desc);
                }
                const next_p = feCall1(ctx, get_proto, obj_ctor, proto);
                JS_FreeValue(ctx, proto);
                proto = next_p;
            }
            JS_FreeValue(ctx, proto);
        }
    }

    const attr_v = feGetAttr(ctx, el, "value");
    if (jsIsNull(attr_v) || jsIsUndefined(attr_v)) {
        JS_FreeValue(ctx, attr_v);
        return jsNewString(ctx, "");
    }
    return attr_v;
}

fn feSetValueRaw(ctx: *JSContext, el: JSValue, new_val: JSValue) {
    if (!feIsObj(el)) return;
    let tag_buf: [32]u8 = [0; 32];
    const tag = tag_buf[0..feGetTagLowerLen(ctx, el, tag_buf[0..])];
    if (!std.mem.eql(u8, tag, "input") && !std.mem.eql(u8, tag, "textarea")) return;
    const raw = feJsValToAlloc(ctx, new_val) ?? "";
    defer feFreeAlloc(raw);

    if (std.mem.eql(u8, tag, "input")) {
        const raw_type_v = feGetAttr(ctx, el, "type");
        defer JS_FreeValue(ctx, raw_type_v);
        let t_buf: [32]u8 = [0; 32];
        let t: []const u8 = "text";
        let t_alloc: []u8 = "";
        defer feFreeAlloc(t_alloc);
        const g = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, g);
        const norm_fn = unsafe { JS_GetPropertyStr(ctx, g, "normalizeInputType") };
        defer JS_FreeValue(ctx, norm_fn);
        if (JS_IsFunction(ctx, norm_fn)) {
            const nt = feCall1(ctx, norm_fn, jsUndefined(), raw_type_v);
            defer JS_FreeValue(ctx, nt);
            if (s := feJsValToAlloc(ctx, nt)) { t_alloc = s; t = t_buf[0..feToLowerLen(s, t_buf[0..])]; }
        } else if (!jsIsNull(raw_type_v) && !jsIsUndefined(raw_type_v)) {
            if (s := feJsValToAlloc(ctx, raw_type_v)) { t_alloc = s; if (s.len > 0) t = t_buf[0..feToLowerLen(s, t_buf[0..])]; }
        }
        const multiple = feHasAttr(ctx, el, "multiple");
        const min_v = feGetAttr(ctx, el, "min");
        const max_v = feGetAttr(ctx, el, "max");
        const step_v = feGetAttr(ctx, el, "step");
        defer JS_FreeValue(ctx, min_v);
        defer JS_FreeValue(ctx, max_v);
        defer JS_FreeValue(ctx, step_v);
        let min_alloc: []u8 = "";
        let min_opt: ([]const u8)? = null;
        if (!jsIsNull(min_v) && !jsIsUndefined(min_v)) {
            if (ma := feJsValToAlloc(ctx, min_v)) { min_alloc = ma; min_opt = ma; }
        }
        defer feFreeAlloc(min_alloc);
        let max_alloc: []u8 = "";
        let max_opt: ([]const u8)? = null;
        if (!jsIsNull(max_v) && !jsIsUndefined(max_v)) {
            if (mxa := feJsValToAlloc(ctx, max_v)) { max_alloc = mxa; max_opt = mxa; }
        }
        defer feFreeAlloc(max_alloc);
        let step_alloc: []u8 = "";
        let step_opt: ([]const u8)? = null;
        if (!jsIsNull(step_v) && !jsIsUndefined(step_v)) {
            if (sa := feJsValToAlloc(ctx, step_v)) { step_alloc = sa; step_opt = sa; }
        }
        defer feFreeAlloc(step_alloc);

        const san = feSanitizeInputValueAlloc(t, raw, multiple, min_opt, max_opt, step_opt) ?? raw;
        const san_owned = unsafe { @intFromPtr(san.ptr) != @intFromPtr(raw.ptr) };
        defer if (san_owned) feFreeAlloc(unsafe { @constCast(san) });
        unsafe {
            * = JS_SetPropertyStr(ctx, el, "_valueDirty", jsBool(true));
            * = JS_SetPropertyStr(ctx, el, "_value", jsNewString(ctx, san));
        }
        return;
    }
    unsafe {
        * = JS_SetPropertyStr(ctx, el, "_valueDirty", jsBool(true));
        * = JS_SetPropertyStr(ctx, el, "_value", jsNewString(ctx, raw));
    }
}

@c fn qjs_get_value_raw(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    return feGetValueRaw(ctx, unsafe { argv[0] });
}

@c fn qjs_set_value_raw(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 2) feSetValueRaw(ctx, unsafe { argv[0] }, unsafe { argv[1] });
    return jsUndefined();
}

@c fn qjs_notify_control_value_mutation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const control = unsafe { argv[0] };
    if (!feIsObj(control)) return jsUndefined();
    let tag_buf: [32]u8 = [0; 32];
    const tag = tag_buf[0..feGetTagLowerLen(ctx, control, tag_buf[0..])];
    if (!std.mem.eql(u8, tag, "input") && !std.mem.eql(u8, tag, "textarea")) return jsUndefined();

    const raw_v = feGetValueRaw(ctx, control);
    const len = feGetPropU32(ctx, raw_v, "length");
    JS_FreeValue(ctx, raw_v);

    let cursor: i32 = 0;
    if (argc >= 2) {
        * = JS_ToInt32(ctx, &cursor, unsafe { argv[1] });
    }
    if (cursor < 0) cursor = 0;
    let clamped = @as(u32, @intCast(cursor));
    if (clamped > len) clamped = len;

    unsafe {
        * = JS_SetPropertyStr(ctx, control, "_selectionStart", jsInt(@as(i32, @intCast(clamped))));
        * = JS_SetPropertyStr(ctx, control, "_selectionEnd", jsInt(@as(i32, @intCast(clamped))));
        * = JS_SetPropertyStr(ctx, control, "_selectionDirection", jsNewString(ctx, "none"));
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    let input_ctor = jsUndefined();
    const ne = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_nativeEvents") };
    if (feIsObj(ne)) {
        input_ctor = unsafe { JS_GetPropertyStr(ctx, ne, "InputEvent") };
    }
    if (!JS_IsFunction(ctx, input_ctor)) {
        JS_FreeValue(ctx, input_ctor);
        input_ctor = unsafe { JS_GetPropertyStr(ctx, g, "InputEvent") };
    }
    let evt_ctor = if (feIsObj(ne)) unsafe { JS_GetPropertyStr(ctx, ne, "Event") } else jsUndefined();
    if (!JS_IsFunction(ctx, evt_ctor)) {
        JS_FreeValue(ctx, evt_ctor);
        evt_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Event") };
    }
    JS_FreeValue(ctx, ne);
    defer JS_FreeValue(ctx, input_ctor);
    defer JS_FreeValue(ctx, evt_ctor);

    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
    }
    defer JS_FreeValue(ctx, init_obj);

    const type_js = jsNewString(ctx, "input");
    defer JS_FreeValue(ctx, type_js);
    let args: [2]JSValue = [type_js, init_obj];
    let evt = jsUndefined();
    if (JS_IsFunction(ctx, input_ctor)) {
        evt = unsafe { JS_CallConstructor(ctx, input_ctor, 2, @ptrCast(&args[0])) };
    } else if (JS_IsFunction(ctx, evt_ctor)) {
        evt = unsafe { JS_CallConstructor(ctx, evt_ctor, 2, @ptrCast(&args[0])) };
    }
    if (!jsIsException(evt) && feIsObj(evt)) {
        const res = feCallMethod1(ctx, control, "dispatchEvent", evt);
        if (jsIsException(res)) feClearExc(ctx);
        JS_FreeValue(ctx, res);
    } else if (jsIsException(evt)) {
        feClearExc(ctx);
    }
    JS_FreeValue(ctx, evt);
    return jsUndefined();
}

fn feIsInShadowTree(ctx: *JSContext, el: JSValue): bool {
    if (!feIsObj(el)) return false;
    let cur = JS_DupValue(ctx, el);
    let guard: usize = 0;
    while (feIsObj(cur) && guard < 1024) : (guard += 1) {
        const p = unsafe { JS_GetPropertyStr(ctx, cur, "parentNode") };
        if (!feIsObj(p)) {
            JS_FreeValue(ctx, p);
            const nt_v = unsafe { JS_GetPropertyStr(ctx, cur, "nodeType") };
            let nt: i32 = 0;
            * = JS_ToInt32(ctx, &nt, nt_v);
            JS_FreeValue(ctx, nt_v);
            let is_shadow = false;
            if (nt == 11) {
                const h = unsafe { JS_GetPropertyStr(ctx, cur, "host") };
                is_shadow = feIsObj(h);
                JS_FreeValue(ctx, h);
            }
            JS_FreeValue(ctx, cur);
            return is_shadow;
        }
        JS_FreeValue(ctx, cur);
        cur = p;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

@c fn qjs_sel_fire_selectionchange(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const el = unsafe { func_data[0] };
    if (!feIsObj(el)) return jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, el, "_selectionChangeScheduled", jsBool(false)); }
    const in_shadow = feIsInShadowTree(ctx, el);
    let dispatch_target = JS_DupValue(ctx, el);
    if (in_shadow) {
        let doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
        if (!feIsObj(doc)) {
            JS_FreeValue(ctx, doc);
            const g = JS_GetGlobalObject(ctx);
            doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
            JS_FreeValue(ctx, g);
        }
        if (feIsObj(doc)) {
            JS_FreeValue(ctx, dispatch_target);
            dispatch_target = doc;
        } else {
            JS_FreeValue(ctx, doc);
        }
    }
    defer JS_FreeValue(ctx, dispatch_target);

    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(!in_shadow));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
        * = JS_SetPropertyStr(ctx, init_obj, "composed", jsBool(!in_shadow));
    }
    const type_js = jsNewString(ctx, "selectionchange");
    const ev = feNewGlobal2(ctx, "Event", type_js, init_obj);
    JS_FreeValue(ctx, type_js);
    JS_FreeValue(ctx, init_obj);
    if (!jsIsException(ev) && feIsObj(ev)) {
        feDispatchTrustedOrNormal(ctx, dispatch_target, ev);
    } else if (jsIsException(ev)) {
        feClearExc(ctx);
    }
    JS_FreeValue(ctx, ev);
    return jsUndefined();
}

@c fn qjs_sel_fire_select(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const el = unsafe { func_data[0] };
    if (!feIsObj(el)) return jsUndefined();
    unsafe { * = JS_SetPropertyStr(ctx, el, "_selectEventScheduled", jsBool(false)); }
    const init_obj = JS_NewObject(ctx);
    unsafe {
        * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true));
        * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false));
    }
    const type_js = jsNewString(ctx, "select");
    const ev = feNewGlobal2(ctx, "Event", type_js, init_obj);
    JS_FreeValue(ctx, type_js);
    JS_FreeValue(ctx, init_obj);
    if (!jsIsException(ev) && feIsObj(ev)) {
        feDispatchTrustedOrNormal(ctx, el, ev);
    } else if (jsIsException(ev)) {
        feClearExc(ctx);
    }
    JS_FreeValue(ctx, ev);
    return jsUndefined();
}

fn feScheduleSelectEvents(ctx: *JSContext, el: JSValue, range_changed: bool) {
    if (!range_changed || !feIsObj(el)) return;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const set_to = unsafe { JS_GetPropertyStr(ctx, g, "setTimeout") };
    defer JS_FreeValue(ctx, set_to);
    if (!JS_IsFunction(ctx, set_to)) return;

    if (!feGetPropBool(ctx, el, "_selectionChangeScheduled")) {
        unsafe { * = JS_SetPropertyStr(ctx, el, "_selectionChangeScheduled", jsBool(true)); }
        let data: [1]JSValue = [el];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_sel_fire_selectionchange, "", 0, 0, 1, @ptrCast(&data[0])) };
        const res = feCall2(ctx, set_to, jsUndefined(), cb, jsInt(0));
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, cb);
    }
    if (!feGetPropBool(ctx, el, "_selectEventScheduled")) {
        unsafe { * = JS_SetPropertyStr(ctx, el, "_selectEventScheduled", jsBool(true)); }
        let data: [1]JSValue = [el];
        const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_sel_fire_select, "", 0, 0, 1, @ptrCast(&data[0])) };
        const res = feCall2(ctx, set_to, jsUndefined(), cb, jsInt(0));
        JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, cb);
    }
}

@c fn qjs_schedule_input_select_events(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc >= 1) {
        feScheduleSelectEvents(ctx, unsafe { argv[0] }, true);
    }
    return jsUndefined();
}

fn feToUint32Js(ctx: *JSContext, v: JSValue): u32 {
    let f: f64 = 0.0;
    * = JS_ToFloat64(ctx, &f, v);
    if (!std.math.isFinite(f) || f == 0.0) return 0;
    const trunc_f = @trunc(f);
    const mod_f = @mod(trunc_f, 4294967296.0);
    const non_neg = if (mod_f < 0.0) mod_f + 4294967296.0 else mod_f;
    return @as(u32, @intFromFloat(non_neg));
}

@c fn qjs_sel_get_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feSupportsSelection(ctx, this_val)) return jsNull();
    return jsInt(@as(i32, @intCast(feGetPropU32(ctx, this_val, "_selectionStart"))));
}

@c fn qjs_sel_set_start(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feSupportsSelection(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const n = if (argc >= 1) feToUint32Js(ctx, unsafe { argv[0] }) else 0;
    const cur_end = feGetPropU32(ctx, this_val, "_selectionEnd");
    const dir = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    defer JS_FreeValue(ctx, dir);
    const end_v = @max(n, cur_end);
    const res = feCallMethod3Or2(ctx, this_val, "setSelectionRange", jsInt(@as(i32, @intCast(n))), jsInt(@as(i32, @intCast(end_v))), dir);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

fn feCallMethod3Or2(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, a0: JSValue, a1: JSValue, a2: JSValue): JSValue {
    if (!feIsObj(obj)) return jsUndefined();
    const fn_val = unsafe { JS_GetPropertyStr(ctx, obj, name) };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [3]JSValue = [a0, a1, a2];
    return unsafe { JS_Call(ctx, fn_val, obj, 3, @ptrCast(&args[0])) };
}

@c fn qjs_sel_get_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feSupportsSelection(ctx, this_val)) return jsNull();
    return jsInt(@as(i32, @intCast(feGetPropU32(ctx, this_val, "_selectionEnd"))));
}

@c fn qjs_sel_set_end(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feSupportsSelection(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const n = if (argc >= 1) feToUint32Js(ctx, unsafe { argv[0] }) else 0;
    const cur_start = feGetPropU32(ctx, this_val, "_selectionStart");
    const dir = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    defer JS_FreeValue(ctx, dir);
    const res = feCallMethod3Or2(ctx, this_val, "setSelectionRange", jsInt(@as(i32, @intCast(cur_start))), jsInt(@as(i32, @intCast(n))), dir);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_sel_get_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feSupportsSelection(ctx, this_val)) return jsNull();
    const d = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    if (jsIsUndefined(d) || jsIsNull(d) || !jsToBool(ctx, d)) {
        JS_FreeValue(ctx, d);
        return jsNewString(ctx, "none");
    }
    return d;
}

@c fn qjs_sel_set_dir(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feSupportsSelection(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const cur_start = feGetPropU32(ctx, this_val, "_selectionStart");
    const cur_end = feGetPropU32(ctx, this_val, "_selectionEnd");
    const dir_s = if (argc >= 1) (feJsValToAlloc(ctx, unsafe { argv[0] }) ?? "none") else "none";
    defer if (argc >= 1) feFreeAlloc(unsafe { @constCast(dir_s) });
    const dir_js = jsNewString(ctx, dir_s);
    defer JS_FreeValue(ctx, dir_js);
    const res = feCallMethod3Or2(ctx, this_val, "setSelectionRange", jsInt(@as(i32, @intCast(cur_start))), jsInt(@as(i32, @intCast(cur_end))), dir_js);
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_sel_set_selection_range(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feSupportsSelection(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const raw_v = feGetValueRaw(ctx, this_val);
    const len = feGetPropU32(ctx, raw_v, "length");
    JS_FreeValue(ctx, raw_v);

    const raw_start: u32 = if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] })) feToUint32Js(ctx, unsafe { argv[0] }) else 0;
    const raw_end: u32 = if (argc >= 2 && !jsIsNull(unsafe { argv[1] }) && !jsIsUndefined(unsafe { argv[1] })) feToUint32Js(ctx, unsafe { argv[1] }) else 0;
    const b = @min(raw_end, len);
    const a = @min(raw_start, b);

    let dir_out: []const u8 = "none";
    if (argc >= 3 && !jsIsNull(unsafe { argv[2] }) && !jsIsUndefined(unsafe { argv[2] })) {
        if (ds := feJsValToAlloc(ctx, unsafe { argv[2] })) {
            if (std.mem.eql(u8, ds, "forward")) dir_out = "forward";
            else if (std.mem.eql(u8, ds, "backward")) dir_out = "backward";
            feFreeAlloc(ds);
        }
    }

    const prev_start = feGetPropU32(ctx, this_val, "_selectionStart");
    const prev_end = feGetPropU32(ctx, this_val, "_selectionEnd");
    const range_changed = (prev_start != a) || (prev_end != b);

    unsafe {
        * = JS_SetPropertyStr(ctx, this_val, "_selectionStart", jsInt(@as(i32, @intCast(a))));
        * = JS_SetPropertyStr(ctx, this_val, "_selectionEnd", jsInt(@as(i32, @intCast(b))));
        * = JS_SetPropertyStr(ctx, this_val, "_selectionDirection", jsNewString(ctx, dir_out));
    }
    {
        const g = JS_GetGlobalObject(ctx);
        const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
        JS_FreeValue(ctx, g);
        if (feIsObj(doc)) {
            if (b > a) {
                unsafe { * = JS_SetPropertyStr(ctx, doc, "_capsurfLastSelControl", JS_DupValue(ctx, this_val)); }
            } else {
                const cur_last = unsafe { JS_GetPropertyStr(ctx, doc, "_capsurfLastSelControl") };
                if (feSameObj(cur_last, this_val)) {
                    unsafe { * = JS_SetPropertyStr(ctx, doc, "_capsurfLastSelControl", jsNull()); }
                }
                JS_FreeValue(ctx, cur_last);
            }
        }
        JS_FreeValue(ctx, doc);
    }
    feScheduleSelectEvents(ctx, this_val, range_changed);
    return jsUndefined();
}

@c fn qjs_sel_select(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feSupportsSelection(ctx, this_val)) {
        let t_buf: [32]u8 = [0; 32];
        const t_len = feGetControlTypeLowerLen(ctx, this_val, "", t_buf[0..]);
        const t = t_buf[0..t_len];
        if (std.mem.eql(u8, t, "number")) {
            unsafe { * = JS_SetPropertyStr(ctx, this_val, "_numSelAll", jsBool(true)); }
        }
        return jsUndefined();
    }
    const g = JS_GetGlobalObject(ctx);
    const doc = unsafe { JS_GetPropertyStr(ctx, g, "document") };
    JS_FreeValue(ctx, g);
    if (feIsObj(doc)) {
        const active = unsafe { JS_GetPropertyStr(ctx, doc, "activeElement") };
        if (!feSameObj(active, this_val)) {
            const focus_opts = JS_NewObject(ctx);
            unsafe { * = JS_SetPropertyStr(ctx, focus_opts, "preventScroll", jsBool(true)); }
            const r = feCallMethod1(ctx, this_val, "focus", focus_opts);
            JS_FreeValue(ctx, focus_opts);
            if (jsIsException(r)) feClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, active);
    }
    JS_FreeValue(ctx, doc);

    const raw_v = feGetValueRaw(ctx, this_val);
    const len = feGetPropU32(ctx, raw_v, "length");
    JS_FreeValue(ctx, raw_v);

    const none_js = jsNewString(ctx, "none");
    defer JS_FreeValue(ctx, none_js);
    const res = feCallMethod3Or2(ctx, this_val, "setSelectionRange", jsInt(0), jsInt(@as(i32, @intCast(len))), none_js);
    if (jsIsException(res)) return res;
    JS_FreeValue(ctx, res);
    return jsUndefined();
}

@c fn qjs_sel_set_range_text(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) {
        return webidlThrowTypeError(ctx, "Failed to execute 'setRangeText': 1 argument required, but only 0 present.");
    }
    if (!feSupportsSelection(ctx, this_val)) {
        return webidlThrowDOMException(ctx, "The object is in an invalid state.", "InvalidStateError");
    }
    const repl_js = unsafe { argv[0] };
    const repl_s = feJsValToAlloc(ctx, repl_js) ?? "";
    defer feFreeAlloc(repl_s);
    const repl_len_js = if (repl_s.len > 0) @as(u32, @intCast(repl_s.len)) else 0;

    const val_v = unsafe { JS_GetPropertyStr(ctx, this_val, "value") };
    defer JS_FreeValue(ctx, val_v);
    const val_s: []u8 = if (jsIsNull(val_v) || jsIsUndefined(val_v)) g_fe_empty_mut[0..0] else (feJsValToAlloc(ctx, val_v) ?? g_fe_empty_mut[0..0]);
    defer feFreeAlloc(val_s);
    const len: u32 = @as(u32, @intCast(val_s.len));

    const old_start = feGetPropU32(ctx, this_val, "_selectionStart");
    const old_end = feGetPropU32(ctx, this_val, "_selectionEnd");
    const old_dir = unsafe { JS_GetPropertyStr(ctx, this_val, "_selectionDirection") };
    defer JS_FreeValue(ctx, old_dir);

    let s: u32 = old_start;
    let e: u32 = old_end;
    if (argc >= 2 && !(jsIsUndefined(unsafe { argv[1] }) && (argc < 3 || jsIsUndefined(unsafe { argv[2] })))) {
        s = feToUint32Js(ctx, unsafe { argv[1] });
        e = if (argc >= 3) feToUint32Js(ctx, unsafe { argv[2] }) else 0;
        if (s > e) {
            return webidlThrowDOMException(ctx, "Failed to execute 'setRangeText': The provided start value is greater than the end value.", "IndexSizeError");
        }
        s = @min(s, len);
        e = @min(e, len);
    }

    let mode: []const u8 = "preserve";
    let mode_alloc: []u8 = "";
    defer feFreeAlloc(mode_alloc);
    if (argc >= 4 && !jsIsUndefined(unsafe { argv[3] })) {
        if (ms := feJsValToAlloc(ctx, unsafe { argv[3] })) {
            mode_alloc = ms;
            mode = ms;
        }
    }
    if (!std.mem.eql(u8, mode, "select") && !std.mem.eql(u8, mode, "start") &&
        !std.mem.eql(u8, mode, "end") && !std.mem.eql(u8, mode, "preserve"))
    {
        let err_buf: [160]u8 = [0; 160];
        const msg = std.fmt.bufPrint(err_buf[0..], "Failed to execute 'setRangeText': Invalid selection mode '{s}'.", .{mode}) catch "Invalid selection mode.";
        return webidlThrowTypeError(ctx, msg);
    }

    let new_val_list = OwnedBytes.init(std.heap.c_allocator);
    new_val_list.appendSlice(val_s[0..@as(usize, s)]) catch {};
    new_val_list.appendSlice(repl_s) catch {};
    new_val_list.appendSlice(val_s[@as(usize, e)..]) catch {};
    const new_val_len: u32 = @as(u32, @intCast(new_val_list.len));

    unsafe { * = JS_SetPropertyStr(ctx, this_val, "value", jsNewString(ctx, new_val_list.asSlice())); }

    let new_start: i64 = @as(i64, old_start);
    let new_end: i64 = @as(i64, old_end);
    if (std.mem.eql(u8, mode, "select")) {
        new_start = @as(i64, s);
        new_end = @as(i64, s) + @as(i64, repl_len_js);
    } else if (std.mem.eql(u8, mode, "start")) {
        new_start = @as(i64, s);
        new_end = @as(i64, s);
    } else if (std.mem.eql(u8, mode, "end")) {
        new_start = @as(i64, s) + @as(i64, repl_len_js);
        new_end = @as(i64, s) + @as(i64, repl_len_js);
    } else {
        const delta: i64 = @as(i64, repl_len_js) - (@as(i64, e) - @as(i64, s));
        if (old_start > e) new_start = @as(i64, old_start) + delta
        else if (old_start > s) new_start = @as(i64, s);
        if (old_end > e) new_end = @as(i64, old_end) + delta
        else if (old_end > s) new_end = @as(i64, s) + @as(i64, repl_len_js);
        if (new_start < 0) new_start = 0;
        if (new_start > @as(i64, new_val_len)) new_start = @as(i64, new_val_len);
        if (new_end < new_start) new_end = new_start;
        if (new_end > @as(i64, new_val_len)) new_end = @as(i64, new_val_len);
    }

    const ns_u = @as(u32, @intCast(new_start));
    const ne_u = @as(u32, @intCast(new_end));
    const range_changed = (old_start != ns_u) || (old_end != ne_u);

    unsafe {
        * = JS_SetPropertyStr(ctx, this_val, "_selectionStart", jsInt(@as(i32, @intCast(ns_u))));
        * = JS_SetPropertyStr(ctx, this_val, "_selectionEnd", jsInt(@as(i32, @intCast(ne_u))));
        * = JS_SetPropertyStr(ctx, this_val, "_selectionDirection", if (jsIsUndefined(old_dir) || jsIsNull(old_dir)) jsNewString(ctx, "none") else JS_DupValue(ctx, old_dir));
    }
    feScheduleSelectEvents(ctx, this_val, range_changed);
    return jsUndefined();
}

@c fn qjs_install_selection_mixin(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1 || !feIsObj(unsafe { argv[0] })) return jsUndefined();
    const proto = unsafe { JS_GetPropertyStr(ctx, argv[0], "prototype") };
    defer JS_FreeValue(ctx, proto);
    if (!feIsObj(proto)) return jsUndefined();

    webidlDefineGetterSetter(ctx, proto, "selectionStart", qjs_sel_get_start, qjs_sel_set_start);
    webidlDefineGetterSetter(ctx, proto, "selectionEnd", qjs_sel_get_end, qjs_sel_set_end);
    webidlDefineGetterSetter(ctx, proto, "selectionDirection", qjs_sel_get_dir, qjs_sel_set_dir);
    webidlDefineMethod(ctx, proto, "setSelectionRange", qjs_sel_set_selection_range, 2);
    webidlDefineMethod(ctx, proto, "select", qjs_sel_select, 0);
    webidlDefineMethod(ctx, proto, "setRangeText", qjs_sel_set_range_text, 1);
    return jsUndefined();
}

// ============================================================================
// Part 3: HTMLButtonElement & Button Helpers (button.js)
// ============================================================================

// 0 = "submit", 1 = "button", 2 = "reset"
fn feGetButtonTypeCode(ctx: *JSContext, button: JSValue): u8 {
    if (!feIsObj(button)) return 0;
    let raw_alloc: []u8 = "";
    const attr_v = feGetAttr(ctx, button, "type");
    if (!jsIsNull(attr_v) && !jsIsUndefined(attr_v)) {
        raw_alloc = feJsValToAlloc(ctx, attr_v) ?? g_fe_empty_mut[0..0];
    }
    JS_FreeValue(ctx, attr_v);

    if (raw_alloc.len == 0) {
        feFreeAlloc(raw_alloc);
        raw_alloc = "";
        const ut = unsafe { JS_GetPropertyStr(ctx, button, "_type") };
        if (!jsIsNull(ut) && !jsIsUndefined(ut)) {
            raw_alloc = feJsValToAlloc(ctx, ut) ?? g_fe_empty_mut[0..0];
        }
        JS_FreeValue(ctx, ut);
    }
    defer feFreeAlloc(raw_alloc);

    const trimmed = feTrimHtmlWs(raw_alloc);
    let buf: [16]u8 = [0; 16];
    const low = buf[0..feToLowerLen(trimmed, buf[0..])];
    if (trimmed.len <= buf.len) {
        if (std.mem.eql(u8, low, "button")) return 1;
        if (std.mem.eql(u8, low, "reset")) return 2;
        if (std.mem.eql(u8, low, "submit")) return 0;
    }
    const has_cmd = feHasAttr(ctx, button, "command");
    const has_cmdfor = feHasAttr(ctx, button, "commandfor");
    if (has_cmd || has_cmdfor) {
        return 1;
    }
    const parent = unsafe { JS_GetPropertyStr(ctx, button, "parentNode") };
    defer JS_FreeValue(ctx, parent);
    if (feIsObj(parent) && feGetNodeType(ctx, parent) == 1) {
        let ptag_buf: [16]u8 = [0; 16];
        const ptag = ptag_buf[0..feGetTagLowerLen(ctx, parent, ptag_buf[0..])];
        if (std.mem.eql(u8, ptag, "select")) {
            return 1;
        }
    }
    return 0;
}

fn feButtonCodeToStr(code: u8): []const u8 {
    if (code == 1) return "button";
    if (code == 2) return "reset";
    return "submit";
}

@c fn qjs_get_button_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "submit");
    const code = feGetButtonTypeCode(ctx, unsafe { argv[0] });
    return jsNewString(ctx, feButtonCodeToStr(code));
}

@c fn qjs_is_submit_or_reset_button(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const el = unsafe { argv[0] };
    if (!feIsObj(el)) return jsBool(false);
    if (feGetNodeType(ctx, el) != 1) return jsBool(false);
    if (feGetPropBool(ctx, el, "disabled")) return jsBool(false);
    if (feHasAttr(ctx, el, "disabled")) return jsBool(false);
    let tag_buf: [32]u8 = [0; 32];
    const tag_len = feGetTagLowerLen(ctx, el, tag_buf[0..]);
    const tag = tag_buf[0..tag_len];
    if (std.mem.eql(u8, tag, "button")) {
        const code = feGetButtonTypeCode(ctx, el);
        return jsBool(code == 0 || code == 2);
    }
    if (std.mem.eql(u8, tag, "input")) {
        let t_buf: [32]u8 = [0; 32];
        let t_len = feGetControlTypeLowerLen(ctx, el, "", t_buf[0..]);
        if (t_len == 0) {
            const av = feGetAttr(ctx, el, "type");
            defer JS_FreeValue(ctx, av);
            if (!jsIsNull(av) && !jsIsUndefined(av)) {
                if (s := feJsValToAlloc(ctx, av)) {
                    t_len = feToLowerLen(s, t_buf[0..]);
                    feFreeAlloc(s);
                }
            }
        }
        const t = t_buf[0..t_len];
        return jsBool(std.mem.eql(u8, t, "submit") || std.mem.eql(u8, t, "reset") || std.mem.eql(u8, t, "image"));
    }
    return jsBool(false);
}

@c fn qjs_handle_button_activation(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const button = unsafe { argv[0] };
    if (!feIsObj(button)) return jsUndefined();

    let tag_buf: [32]u8 = [0; 32];
    const tag = tag_buf[0..feGetTagLowerLen(ctx, button, tag_buf[0..])];
    let t_buf: [32]u8 = [0; 32];
    let btype: []const u8 = "submit";
    if (std.mem.eql(u8, tag, "button")) {
        btype = feButtonCodeToStr(feGetButtonTypeCode(ctx, button));
    } else if (std.mem.eql(u8, tag, "input")) {
        const b_len = feGetControlTypeLowerLen(ctx, button, "submit", t_buf[0..]);
        btype = t_buf[0..b_len];
    }

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const find_fn = unsafe { JS_GetPropertyStr(ctx, g, "findAssociatedForm") };
    defer JS_FreeValue(ctx, find_fn);
    if (!JS_IsFunction(ctx, find_fn)) return jsUndefined();
    const raw_form = feCall1(ctx, find_fn, jsUndefined(), button);
    if (jsIsException(raw_form) || !feIsObj(raw_form)) {
        if (jsIsException(raw_form)) feClearExc(ctx);
        JS_FreeValue(ctx, raw_form);
        return jsUndefined();
    }

    let form = raw_form;
    const upg_fn = unsafe { JS_GetPropertyStr(ctx, g, "upgradeElement") };
    if (JS_IsFunction(ctx, upg_fn)) {
        const upg = feCall1(ctx, upg_fn, jsUndefined(), raw_form);
        if (!jsIsException(upg) && feIsObj(upg)) {
            JS_FreeValue(ctx, form);
            form = upg;
        } else {
            if (jsIsException(upg)) feClearExc(ctx);
            JS_FreeValue(ctx, upg);
        }
    }
    JS_FreeValue(ctx, upg_fn);
    defer JS_FreeValue(ctx, form);

    if (std.mem.eql(u8, btype, "submit") || std.mem.eql(u8, btype, "image")) {
        const sub_fn = unsafe { JS_GetPropertyStr(ctx, g, "submitForm") };
        defer JS_FreeValue(ctx, sub_fn);
        if (JS_IsFunction(ctx, sub_fn)) {
            const r = feCall2(ctx, sub_fn, jsUndefined(), form, button);
            if (jsIsException(r)) feClearExc(ctx);
            JS_FreeValue(ctx, r);
        }
    } else if (std.mem.eql(u8, btype, "reset")) {
        let job_args: [1]JSValue = [form];
        * = unsafe { JS_EnqueueJob(ctx, feResetFormJob, 1, @ptrCast(&job_args[0])) };
    }
    return jsUndefined();
}

@c fn feResetFormJob(ctx: *JSContext, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1) return jsUndefined();
    const form = unsafe { argv[0] };
    if (!feIsObj(form)) return jsUndefined();
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const form_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLFormElement") };
    let used_proto = false;
    if (feIsObj(form_ctor) || JS_IsFunction(ctx, form_ctor)) {
        const form_proto = unsafe { JS_GetPropertyStr(ctx, form_ctor, "prototype") };
        if (feIsObj(form_proto)) {
            const reset_fn = unsafe { JS_GetPropertyStr(ctx, form_proto, "reset") };
            if (JS_IsFunction(ctx, reset_fn)) {
                const r = feCall0(ctx, reset_fn, form);
                if (jsIsException(r)) feClearExc(ctx);
                JS_FreeValue(ctx, r);
                used_proto = true;
            }
            JS_FreeValue(ctx, reset_fn);
        }
        JS_FreeValue(ctx, form_proto);
    }
    JS_FreeValue(ctx, form_ctor);
    if (!used_proto) {
        const r = feCallMethod0(ctx, form, "reset");
        if (jsIsException(r)) feClearExc(ctx);
        JS_FreeValue(ctx, r);
    }
    return jsUndefined();
}

@c fn qjs_html_button_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = new_target; * = argc; * = argv;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const html_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_ctor);
    if (feIsObj(html_ctor) || JS_IsFunction(ctx, html_ctor)) {
        const target = unsafe { JS_GetPropertyStr(ctx, html_ctor, "_upgradeTarget") };
        if (!jsIsNull(target) && !jsIsUndefined(target) && jsToBool(ctx, target)) {
            unsafe {
                * = JS_SetPropertyStr(ctx, html_ctor, "_upgradeTarget", jsNull());
                * = JS_SetPropertyStr(ctx, target, "_customValidityMessage", jsNewString(ctx, ""));
            }
            return target;
        }
        JS_FreeValue(ctx, target);
    }
    return webidlThrowTypeError(ctx, "Illegal constructor");
}

fn feRequireButtonBrand(ctx: *JSContext, this_val: JSValue): bool {
    if (!feIsObj(this_val)) return false;
    const ctor_atom = unsafe { JS_NewAtom(ctx, "constructor") };
    let own_desc: JSPropertyDescriptor = undefined;
    const has_own_ctor = unsafe { JS_GetOwnProperty(ctx, &own_desc, this_val, ctor_atom) };
    JS_FreeAtom(ctx, ctor_atom);
    if (has_own_ctor < 0) {
        feClearExc(ctx);
        return false;
    }
    if (has_own_ctor > 0) {
        JS_FreeValue(ctx, own_desc.value);
        JS_FreeValue(ctx, own_desc.getter);
        JS_FreeValue(ctx, own_desc.setter);
        return false;
    }
    const nt_v = unsafe { JS_GetPropertyStr(ctx, this_val, "nodeType") };
    if (jsIsException(nt_v)) {
        feClearExc(ctx);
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
        feClearExc(ctx);
        return false;
    }
    if (nt != 1) return false;

    const tv = unsafe { JS_GetPropertyStr(ctx, this_val, "localName") };
    if (jsIsException(tv)) {
        feClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, tv);
    if (jsIsUndefined(tv) || jsIsNull(tv)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tv, 0);
    if (ptr == null) {
        feClearExc(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len != 6) return false;
    const s = unsafe { ptr.?[0..6] };
    return std.ascii.eqlIgnoreCase(s, "button");
}

@c fn qjs_btn_get_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const code = feGetButtonTypeCode(ctx, this_val);
    return jsNewString(ctx, feButtonCodeToStr(code));
}

@c fn qjs_btn_set_type(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, "");
    feSetAttr(ctx, this_val, "type", v);
    return jsUndefined();
}

@c fn qjs_btn_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = feGetAttr(ctx, this_val, "name");
    if (jsIsNull(av) || jsIsUndefined(av)) { JS_FreeValue(ctx, av); return jsNewString(ctx, ""); }
    return av;
}

@c fn qjs_btn_set_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    feSetAttr(ctx, this_val, "name", if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, ""));
    return jsUndefined();
}

@c fn qjs_btn_get_command(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = feGetAttr(ctx, this_val, "command");
    if (jsIsNull(av) || jsIsUndefined(av)) { JS_FreeValue(ctx, av); return jsNewString(ctx, ""); }
    const raw_opt = feJsValToAlloc(ctx, av);
    if (raw_opt == null) { JS_FreeValue(ctx, av); return jsNewString(ctx, ""); }
    const raw = raw_opt.?;
    defer feFreeAlloc(raw);
    if (raw.len == 0) { JS_FreeValue(ctx, av); return jsNewString(ctx, ""); }
    if (raw.len >= 2 && raw[0] == '-' && raw[1] == '-') {
        return av;
    }
    JS_FreeValue(ctx, av);
    if (raw.len > 32) return jsNewString(ctx, "");
    let lower: [32]u8 = [0; 32];
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        const ch = raw[i];
        lower[i] = if (ch >= 'A' && ch <= 'Z') ch + 32 else ch;
    }
    const s = lower[0..raw.len];
    if (std.mem.eql(u8, s, "show-modal") ||
        std.mem.eql(u8, s, "close") ||
        std.mem.eql(u8, s, "request-close") ||
        std.mem.eql(u8, s, "show-popover") ||
        std.mem.eql(u8, s, "hide-popover") ||
        std.mem.eql(u8, s, "toggle-popover"))
    {
        return jsNewString(ctx, s);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_btn_set_command(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    feSetAttr(ctx, this_val, "command", if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, ""));
    return jsUndefined();
}

@c fn qjs_btn_get_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = feGetAttr(ctx, this_val, "value");
    if (jsIsNull(av) || jsIsUndefined(av)) { JS_FreeValue(ctx, av); return jsNewString(ctx, ""); }
    return av;
}

@c fn qjs_btn_set_value(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    feSetAttr(ctx, this_val, "value", if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, ""));
    return jsUndefined();
}

@c fn qjs_btn_get_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(feHasAttr(ctx, this_val, "disabled"));
}

@c fn qjs_btn_set_disabled(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc >= 1 && jsToBool(ctx, unsafe { argv[0] })) {
        const empty = jsNewString(ctx, "");
        feSetAttr(ctx, this_val, "disabled", empty);
        JS_FreeValue(ctx, empty);
    } else {
        feRemoveAttr(ctx, this_val, "disabled");
    }
    return jsUndefined();
}

@c fn qjs_btn_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "findAssociatedForm") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    return feCall1(ctx, fn_val, jsUndefined(), this_val);
}

@c fn qjs_el_get_form(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    let tag_buf: [32]u8 = [0; 32];
    const tag = tag_buf[0..feGetTagLowerLen(ctx, this_val, tag_buf[0..])];
    if (std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "button") ||
        std.mem.eql(u8, tag, "select") || std.mem.eql(u8, tag, "textarea"))
    {
        return qjs_btn_get_form(ctx, this_val, 0, argv);
    }
    return jsNull();
}

@c fn qjs_btn_get_form_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_resolveFormActionUrl") };
    defer JS_FreeValue(ctx, fn_val);
    if (JS_IsFunction(ctx, fn_val)) {
        const attr_js = jsNewString(ctx, "formaction");
        const r = feCall2(ctx, fn_val, jsUndefined(), this_val, attr_js);
        JS_FreeValue(ctx, attr_js);
        return r;
    }
    const av = feGetAttr(ctx, this_val, "formaction");
    if (jsIsNull(av) || jsIsUndefined(av)) { JS_FreeValue(ctx, av); return jsNewString(ctx, ""); }
    return av;
}

@c fn qjs_btn_set_form_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    feSetAttr(ctx, this_val, "formaction", if (argc >= 1) unsafe { argv[0] } else jsNewString(ctx, ""));
    return jsUndefined();
}

fn feAsciiEqLower(s: []const u8, lower: []const u8): bool {
    if (s.len != lower.len) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        let c = s[i];
        if (c >= 'A' && c <= 'Z') c += 32;
        if (c != lower[i]) return false;
    }
    return true;
}

@c fn qjs_btn_get_form_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = feGetAttr(ctx, this_val, "formmethod");
    defer JS_FreeValue(ctx, av);
    if (jsIsNull(av) || jsIsUndefined(av)) return jsNewString(ctx, "");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, av, 0);
    if (ptr == null) return jsNewString(ctx, "get");
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (feAsciiEqLower(s, "post")) return jsNewString(ctx, "post");
    if (feAsciiEqLower(s, "dialog")) return jsNewString(ctx, "dialog");
    return jsNewString(ctx, "get");
}

@c fn qjs_btn_set_form_method(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const s_val = jsNewString(ctx, unsafe { ptr.?[0..len] });
    defer JS_FreeValue(ctx, s_val);
    feSetAttr(ctx, this_val, "formmethod", s_val);
    return jsUndefined();
}

@c fn qjs_btn_get_form_enctype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = feGetAttr(ctx, this_val, "formenctype");
    defer JS_FreeValue(ctx, av);
    if (jsIsNull(av) || jsIsUndefined(av)) return jsNewString(ctx, "");
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, av, 0);
    if (ptr == null) return jsNewString(ctx, "application/x-www-form-urlencoded");
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    if (feAsciiEqLower(s, "multipart/form-data")) return jsNewString(ctx, "multipart/form-data");
    if (feAsciiEqLower(s, "text/plain")) return jsNewString(ctx, "text/plain");
    return jsNewString(ctx, "application/x-www-form-urlencoded");
}

@c fn qjs_btn_set_form_enctype(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const s_val = jsNewString(ctx, unsafe { ptr.?[0..len] });
    defer JS_FreeValue(ctx, s_val);
    feSetAttr(ctx, this_val, "formenctype", s_val);
    return jsUndefined();
}

@c fn qjs_btn_get_form_novalidate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(feHasAttr(ctx, this_val, "formnovalidate"));
}

@c fn qjs_btn_set_form_novalidate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const b = JS_ToBool(ctx, v);
    if (b < 0) return jsException();
    if (b != 0) {
        const empty_s = jsNewString(ctx, "");
        defer JS_FreeValue(ctx, empty_s);
        feSetAttr(ctx, this_val, "formnovalidate", empty_s);
    } else {
        feRemoveAttr(ctx, this_val, "formnovalidate");
    }
    return jsUndefined();
}

@c fn qjs_btn_get_form_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = feGetAttr(ctx, this_val, "formtarget");
    if (jsIsNull(av) || jsIsUndefined(av)) { JS_FreeValue(ctx, av); return jsNewString(ctx, ""); }
    return av;
}

@c fn qjs_btn_set_form_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) return jsException();
    defer JS_FreeCString(ctx, ptr);
    const s_val = jsNewString(ctx, unsafe { ptr.?[0..len] });
    defer JS_FreeValue(ctx, s_val);
    feSetAttr(ctx, this_val, "formtarget", s_val);
    return jsUndefined();
}

@c fn qjs_btn_get_labels(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, g, "__capsurf_getLabelsForControl") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    return feCall1(ctx, fn_val, jsUndefined(), this_val);
}

@c fn qjs_btn_get_will_validate(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return jsBool(feComputeWillValidate(ctx, this_val));
}

@c fn qjs_btn_get_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return feMakeValidityState(ctx, this_val);
}

@c fn qjs_btn_get_validation_msg(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return feComputeValidationMessage(ctx, this_val);
}

@c fn qjs_btn_check_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (!feComputeWillValidate(ctx, this_val)) return jsBool(true);
    const f = feComputeValidityFlags(ctx, this_val);
    if (!f.valid) {
        const init_obj = JS_NewObject(ctx);
        unsafe {
            * = JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(false));
            * = JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(true));
        }
        const type_js = jsNewString(ctx, "invalid");
        const ev = feNewGlobal2(ctx, "Event", type_js, init_obj);
        JS_FreeValue(ctx, type_js);
        JS_FreeValue(ctx, init_obj);
        if (!jsIsException(ev) && feIsObj(ev)) {
            feDispatchTrustedOrNormal(ctx, this_val, ev);
        } else if (jsIsException(ev)) {
            feClearExc(ctx);
        }
        JS_FreeValue(ctx, ev);
        return jsBool(false);
    }
    return jsBool(true);
}

@c fn qjs_btn_report_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    return feCallMethod0(ctx, this_val, "checkValidity");
}

@c fn qjs_btn_set_custom_validity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc < 1) return webidlThrowTypeError(ctx, "Failed to execute 'setCustomValidity' on 'HTMLButtonElement': 1 argument required, but only 0 present.");
    const raw: []u8 = if (argc >= 1 && !jsIsNull(unsafe { argv[0] }) && !jsIsUndefined(unsafe { argv[0] }))
        (feJsValToAlloc(ctx, unsafe { argv[0] }) ?? g_fe_empty_mut[0..0])
    else
        g_fe_empty_mut[0..0];
    defer feFreeAlloc(raw);

    let out = OwnedBytes.init(std.heap.c_allocator);
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        if (raw[i] == '\r') {
            out.appendByte('\n') catch {};
            if (i + 1 < raw.len && raw[i + 1] == '\n') i += 1;
        } else {
            out.appendByte(raw[i]) catch {};
        }
    }
    unsafe { * = JS_SetPropertyStr(ctx, this_val, "_customValidityMessage", jsNewString(ctx, out.asSlice())); }
    return jsUndefined();
}

fn feCheckIsButtonInstance(ctx: *JSContext, val: JSValue): bool {
    const st = getFormsExtraState(ctx) orelse return false;
    if (!feIsObj(st.button_ctor) && !JS_IsFunction(ctx, st.button_ctor)) return false;
    return JS_IsInstanceOf(ctx, val, st.button_ctor) > 0;
}

fn feGetOrCreateGlobalWeakMap(ctx: *JSContext, prop_name: [*c]const u8): JSValue {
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

fn feWeakMapGet(ctx: *JSContext, prop_name: [*c]const u8, el: JSValue): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const wm = feGetOrCreateGlobalWeakMap(ctx, prop_name);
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

fn feWeakMapSet(ctx: *JSContext, prop_name: [*c]const u8, el: JSValue, val: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    const wm = feGetOrCreateGlobalWeakMap(ctx, prop_name);
    defer JS_FreeValue(ctx, wm);
    if (wm.tag != JS_TAG_OBJECT) return;
    const set_fn = unsafe { JS_GetPropertyStr(ctx, wm, "set") };
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    let args: [2]JSValue = [el, val];
    const r = unsafe { JS_Call(ctx, set_fn, wm, 2, @ptrCast(&args[0])) };
    if (jsIsException(r)) JS_FreeValue(ctx, JS_GetException(ctx)) else JS_FreeValue(ctx, r);
}

fn feDefineGetterSetter(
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
    * = JS_DefinePropertyGetSet(ctx, obj, atom, g_fn, s_fn, JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
}

@c fn qjs_btn_get_command_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const stored = unsafe { JS_GetPropertyStr(ctx, this_val, "_commandForElement") };
    if (!jsIsException(stored) && !jsIsUndefined(stored)) {
        if (jsIsNull(stored)) return stored;
        if (feIsObj(stored)) return stored;
        JS_FreeValue(ctx, stored);
        return jsNull();
    }
    if (jsIsException(stored)) feClearExc(ctx) else JS_FreeValue(ctx, stored);

    const id_v = feGetAttr(ctx, this_val, "commandfor");
    defer JS_FreeValue(ctx, id_v);
    if (jsIsNull(id_v) || jsIsUndefined(id_v) || !jsToBool(ctx, id_v)) return jsNull();

    let root = feCallMethod0(ctx, this_val, "getRootNode");
    if (jsIsUndefined(root) || jsIsNull(root)) {
        JS_FreeValue(ctx, root);
        root = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    }
    defer JS_FreeValue(ctx, root);
    if (feIsObj(root)) {
        const r = feCallMethod1(ctx, root, "getElementById", id_v);
        if (!jsIsNull(r) && !jsIsUndefined(r)) return r;
        JS_FreeValue(ctx, r);
    }
    const od = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    defer JS_FreeValue(ctx, od);
    if (feIsObj(od)) {
        const r = feCallMethod1(ctx, od, "getElementById", id_v);
        if (!jsIsNull(r) && !jsIsUndefined(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsNull();
}

@c fn qjs_btn_set_command_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (jsIsNull(v) || jsIsUndefined(v)) {
        * = JS_SetPropertyStr(ctx, this_val, "_commandForElement", jsNull());
        feRemoveAttr(ctx, this_val, "commandfor");
        return jsUndefined();
    }
    const g = JS_GetGlobalObject(ctx);
    const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    JS_FreeValue(ctx, g);
    const is_el_fn = JS_IsFunction(ctx, el_ctor);
    const is_inst = if (is_el_fn) (JS_IsInstanceOf(ctx, v, el_ctor) > 0) else true;
    JS_FreeValue(ctx, el_ctor);
    if (is_el_fn && !is_inst) {
        return webidlThrowTypeError(ctx, "Failed to set the 'commandForElement' property on 'HTMLButtonElement': parameter 1 is not of type 'Element'.");
    }
    * = JS_SetPropertyStr(ctx, this_val, "_commandForElement", JS_DupValue(ctx, v));
    const empty = jsNewString(ctx, "");
    feSetAttr(ctx, this_val, "commandfor", empty);
    JS_FreeValue(ctx, empty);
    return jsUndefined();
}

@c fn qjs_btn_get_interest_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const stored = unsafe { JS_GetPropertyStr(ctx, this_val, "_interestForElement") };
    if (!jsIsException(stored) && !jsIsUndefined(stored)) {
        if (jsIsNull(stored)) return stored;
        if (feIsObj(stored)) return stored;
        JS_FreeValue(ctx, stored);
        return jsNull();
    }
    if (jsIsException(stored)) feClearExc(ctx) else JS_FreeValue(ctx, stored);

    const id_v = feGetAttr(ctx, this_val, "interestfor");
    defer JS_FreeValue(ctx, id_v);
    if (jsIsNull(id_v) || jsIsUndefined(id_v) || !jsToBool(ctx, id_v)) return jsNull();

    let root = feCallMethod0(ctx, this_val, "getRootNode");
    if (jsIsUndefined(root) || jsIsNull(root)) {
        JS_FreeValue(ctx, root);
        root = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    }
    defer JS_FreeValue(ctx, root);
    if (feIsObj(root)) {
        const r = feCallMethod1(ctx, root, "getElementById", id_v);
        if (!jsIsNull(r) && !jsIsUndefined(r)) return r;
        JS_FreeValue(ctx, r);
    }
    const od = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    defer JS_FreeValue(ctx, od);
    if (feIsObj(od)) {
        const r = feCallMethod1(ctx, od, "getElementById", id_v);
        if (!jsIsNull(r) && !jsIsUndefined(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsNull();
}

@c fn qjs_btn_set_interest_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (jsIsNull(v) || jsIsUndefined(v)) {
        * = JS_SetPropertyStr(ctx, this_val, "_interestForElement", jsNull());
        feRemoveAttr(ctx, this_val, "interestfor");
        return jsUndefined();
    }
    const g = JS_GetGlobalObject(ctx);
    const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    JS_FreeValue(ctx, g);
    const is_el_fn = JS_IsFunction(ctx, el_ctor);
    const is_inst = if (is_el_fn) (JS_IsInstanceOf(ctx, v, el_ctor) > 0) else true;
    JS_FreeValue(ctx, el_ctor);
    if (is_el_fn && !is_inst) {
        return webidlThrowTypeError(ctx, "Failed to set the 'interestForElement' property on 'HTMLButtonElement': parameter 1 is not of type 'Element'.");
    }
    * = JS_SetPropertyStr(ctx, this_val, "_interestForElement", JS_DupValue(ctx, v));
    const empty = jsNewString(ctx, "");
    feSetAttr(ctx, this_val, "interestfor", empty);
    JS_FreeValue(ctx, empty);
    return jsUndefined();
}

@c fn qjs_btn_get_popover_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const stored = unsafe { JS_GetPropertyStr(ctx, this_val, "_popoverTargetElement") };
    if (!jsIsException(stored) && !jsIsUndefined(stored)) {
        if (jsIsNull(stored)) return stored;
        const r1 = feCallMethod0(ctx, this_val, "getRootNode");
        const r2 = feCallMethod0(ctx, stored, "getRootNode");
        const same = feIsObj(r1) && feIsObj(r2) && feSameObj(r1, r2);
        JS_FreeValue(ctx, r1);
        JS_FreeValue(ctx, r2);
        if (same) return stored;
        JS_FreeValue(ctx, stored);
        return jsNull();
    }
    if (jsIsException(stored)) feClearExc(ctx) else JS_FreeValue(ctx, stored);

    const explicit = feWeakMapGet(ctx, "__capsurf_popoverTargetExplicitMap", this_val);
    if (!jsIsUndefined(explicit) && !jsIsNull(explicit)) {
        const r1 = feCallMethod0(ctx, this_val, "getRootNode");
        const r2 = feCallMethod0(ctx, explicit, "getRootNode");
        const same = feIsObj(r1) && feIsObj(r2) && feSameObj(r1, r2);
        JS_FreeValue(ctx, r1);
        JS_FreeValue(ctx, r2);
        if (same) return explicit;
        JS_FreeValue(ctx, explicit);
        return jsNull();
    }
    JS_FreeValue(ctx, explicit);

    const id_v = feGetAttr(ctx, this_val, "popovertarget");
    defer JS_FreeValue(ctx, id_v);
    if (jsIsNull(id_v) || jsIsUndefined(id_v) || !jsToBool(ctx, id_v)) return jsNull();

    let root = feCallMethod0(ctx, this_val, "getRootNode");
    if (jsIsUndefined(root) || jsIsNull(root)) {
        JS_FreeValue(ctx, root);
        root = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    }
    defer JS_FreeValue(ctx, root);
    if (feIsObj(root)) {
        const r = feCallMethod1(ctx, root, "getElementById", id_v);
        if (!jsIsNull(r) && !jsIsUndefined(r)) return r;
        JS_FreeValue(ctx, r);
    }
    const od = unsafe { JS_GetPropertyStr(ctx, this_val, "ownerDocument") };
    defer JS_FreeValue(ctx, od);
    if (feIsObj(od)) {
        const r = feCallMethod1(ctx, od, "getElementById", id_v);
        if (!jsIsNull(r) && !jsIsUndefined(r)) return r;
        JS_FreeValue(ctx, r);
    }
    return jsNull();
}

@c fn qjs_btn_set_popover_target(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const v = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (jsIsNull(v) || jsIsUndefined(v)) {
        * = JS_SetPropertyStr(ctx, this_val, "_popoverTargetElement", jsNull());
        feWeakMapSet(ctx, "__capsurf_popoverTargetExplicitMap", this_val, jsNull());
        feWeakMapSet(ctx, "__capsurf_settingPopoverTargetMap", this_val, jsBool(true));
        feRemoveAttr(ctx, this_val, "popovertarget");
        feWeakMapSet(ctx, "__capsurf_settingPopoverTargetMap", this_val, jsBool(false));
        return jsUndefined();
    }
    const g = JS_GetGlobalObject(ctx);
    const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    JS_FreeValue(ctx, g);
    const is_el_fn = JS_IsFunction(ctx, el_ctor);
    const is_inst = if (is_el_fn) (JS_IsInstanceOf(ctx, v, el_ctor) > 0) else true;
    JS_FreeValue(ctx, el_ctor);
    if (is_el_fn && !is_inst) {
        return webidlThrowTypeError(ctx, "Failed to set the 'popoverTargetElement' property on 'HTMLButtonElement': parameter 1 is not of type 'Element'.");
    }
    * = JS_SetPropertyStr(ctx, this_val, "_popoverTargetElement", JS_DupValue(ctx, v));
    feWeakMapSet(ctx, "__capsurf_popoverTargetExplicitMap", this_val, v);
    feWeakMapSet(ctx, "__capsurf_settingPopoverTargetMap", this_val, jsBool(true));
    const empty = jsNewString(ctx, "");
    feSetAttr(ctx, this_val, "popovertarget", empty);
    JS_FreeValue(ctx, empty);
    feWeakMapSet(ctx, "__capsurf_settingPopoverTargetMap", this_val, jsBool(false));
    return jsUndefined();
}

@c fn qjs_btn_get_popover_target_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc; * = argv;
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    const av = feGetAttr(ctx, this_val, "popovertargetaction");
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
    feClearExc(ctx);
    return jsNewString(ctx, "toggle");
}

@c fn qjs_btn_set_popover_target_action(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (!feRequireButtonBrand(ctx, this_val)) return webidlThrowTypeError(ctx, "Illegal invocation");
    if (argc >= 1) {
        feSetAttr(ctx, this_val, "popovertargetaction", unsafe { argv[0] });
    } else {
        const empty = jsNewString(ctx, "");
        feSetAttr(ctx, this_val, "popovertargetaction", empty);
        JS_FreeValue(ctx, empty);
    }
    return jsUndefined();
}

@c fn qjs_install_button_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const g = if (argc >= 1 && feIsObj(unsafe { argv[0] })) JS_DupValue(ctx, unsafe { argv[0] }) else JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    const el_ctor = unsafe { JS_GetPropertyStr(ctx, g, "Element") };
    defer JS_FreeValue(ctx, el_ctor);
    const el_proto = if (feIsObj(el_ctor) || JS_IsFunction(ctx, el_ctor))
        unsafe { JS_GetPropertyStr(ctx, el_ctor, "prototype") }
    else
        JS_NewObject(ctx);
    defer JS_FreeValue(ctx, el_proto);

    const html_ctor = unsafe { JS_GetPropertyStr(ctx, g, "HTMLElement") };
    defer JS_FreeValue(ctx, html_ctor);
    const html_proto = if (feIsObj(html_ctor) || JS_IsFunction(ctx, html_ctor))
        unsafe { JS_GetPropertyStr(ctx, html_ctor, "prototype") }
    else
        JS_DupValue(ctx, el_proto);
    defer JS_FreeValue(ctx, html_proto);

    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    if (g_html_button_element_class_id == 0) * = JS_NewClassID(rt, &g_html_button_element_class_id);
    let class_def = JSClassDef{
        class_name: "HTMLButtonElement",
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_html_button_element_class_id, &class_def);
    webidlRegisterDescriptor(g_html_button_element_class_id, 0, "HTMLButtonElement");

    const proto = JS_NewObject(ctx);
    if (feIsObj(html_proto)) * = JS_SetPrototype(ctx, proto, html_proto);
    webidlDefineToStringTag(ctx, proto, "HTMLButtonElement");

    webidlDefineGetterSetter(ctx, proto, "type", qjs_btn_get_type, qjs_btn_set_type);
    webidlDefineGetterSetter(ctx, proto, "name", qjs_btn_get_name, qjs_btn_set_name);
    feDefineGetterSetter(ctx, proto, "command", qjs_btn_get_command, qjs_btn_set_command);
    feDefineGetterSetter(ctx, proto, "commandForElement", qjs_btn_get_command_for_element, qjs_btn_set_command_for_element);
    feDefineGetterSetter(ctx, proto, "interestForElement", qjs_btn_get_interest_for_element, qjs_btn_set_interest_for_element);
    webidlDefineGetterSetter(ctx, proto, "value", qjs_btn_get_value, qjs_btn_set_value);
    webidlDefineGetterSetter(ctx, proto, "disabled", qjs_btn_get_disabled, qjs_btn_set_disabled);
    webidlDefineGetterSetter(ctx, proto, "form", qjs_btn_get_form, null);
    const btn_lbl_atom = JS_NewAtom(ctx, "labels");
    const btn_lbl_get = unsafe { JS_NewCFunction2(ctx, qjs_btn_get_labels, "get labels", 0, JS_CFUNC_generic, 0) };
    * = JS_DefinePropertyGetSet(ctx, proto, btn_lbl_atom, btn_lbl_get, jsUndefined(), JS_PROP_CONFIGURABLE | JS_PROP_ENUMERABLE);
    JS_FreeAtom(ctx, btn_lbl_atom);
    webidlDefineGetterSetter(ctx, proto, "formAction", qjs_btn_get_form_action, qjs_btn_set_form_action);
    webidlDefineGetterSetter(ctx, proto, "formEnctype", qjs_btn_get_form_enctype, qjs_btn_set_form_enctype);
    webidlDefineGetterSetter(ctx, proto, "formMethod", qjs_btn_get_form_method, qjs_btn_set_form_method);
    webidlDefineGetterSetter(ctx, proto, "formNoValidate", qjs_btn_get_form_novalidate, qjs_btn_set_form_novalidate);
    webidlDefineGetterSetter(ctx, proto, "formTarget", qjs_btn_get_form_target, qjs_btn_set_form_target);
    webidlDefineGetterSetter(ctx, proto, "willValidate", qjs_btn_get_will_validate, null);
    webidlDefineGetterSetter(ctx, proto, "validity", qjs_btn_get_validity, null);
    webidlDefineGetterSetter(ctx, proto, "validationMessage", qjs_btn_get_validation_msg, null);
    webidlDefineMethod(ctx, proto, "checkValidity", qjs_btn_check_validity, 0);
    webidlDefineMethod(ctx, proto, "reportValidity", qjs_btn_report_validity, 0);
    webidlDefineMethod(ctx, proto, "setCustomValidity", qjs_btn_set_custom_validity, 1);
    feDefineGetterSetter(ctx, proto, "popoverTargetElement", qjs_btn_get_popover_target, qjs_btn_set_popover_target);
    feDefineGetterSetter(ctx, proto, "popoverTargetAction", qjs_btn_get_popover_target_action, qjs_btn_set_popover_target_action);

    if (feIsObj(el_proto)) {
        const existing_form = unsafe { JS_GetPropertyStr(ctx, el_proto, "form") };
        if (jsIsUndefined(existing_form)) {
            webidlDefineGetterSetter(ctx, el_proto, "form", qjs_el_get_form, null);
        }
        JS_FreeValue(ctx, existing_form);
    }

    JS_SetClassProto(ctx, g_html_button_element_class_id, JS_DupValue(ctx, proto));
    const ctor = unsafe { JS_NewCFunction2(ctx, qjs_html_button_ctor, "HTMLButtonElement", 0, JS_CFUNC_constructor, 0) };
    if (feIsObj(html_ctor) || JS_IsFunction(ctx, html_ctor)) {
        * = JS_SetPrototype(ctx, ctor, html_ctor);
    }
    * = JS_SetConstructor(ctx, ctor, proto);
    if (st := getFormsExtraState(ctx)) {
        JS_FreeValue(ctx, st.button_ctor);
        st.button_ctor = JS_DupValue(ctx, ctor);
    }
    unsafe { * = JS_DefinePropertyValueStr(ctx, g, "HTMLButtonElement", ctor, JS_PROP_C_W_E); }
    JS_FreeValue(ctx, proto);
    return jsBool(true);
}

// ============================================================================
// Registration Entrypoint
// ============================================================================

pub fn registerHtmlFormsExtra(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    if (g_forms_extra_state_class_id == 0) * = JS_NewClassID(rt, &g_forms_extra_state_class_id);
    let def = JSClassDef{
        class_name: "__CapsurfFormsExtraState",
        finalizer: qjs_forms_extra_state_finalizer,
        gc_mark: qjs_forms_extra_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_forms_extra_state_class_id, &def);

    const vs_proto = JS_NewObject(ctx);
    webidlDefineToStringTag(ctx, vs_proto, "ValidityState");
    webidlDefineGetterSetter(ctx, vs_proto, "valueMissing", qjs_vs_get_value_missing, null);
    webidlDefineGetterSetter(ctx, vs_proto, "typeMismatch", qjs_vs_get_type_mismatch, null);
    webidlDefineGetterSetter(ctx, vs_proto, "patternMismatch", qjs_vs_get_pattern_mismatch, null);
    webidlDefineGetterSetter(ctx, vs_proto, "tooLong", qjs_vs_get_too_long, null);
    webidlDefineGetterSetter(ctx, vs_proto, "tooShort", qjs_vs_get_too_short, null);
    webidlDefineGetterSetter(ctx, vs_proto, "rangeUnderflow", qjs_vs_get_range_underflow, null);
    webidlDefineGetterSetter(ctx, vs_proto, "rangeOverflow", qjs_vs_get_range_overflow, null);
    webidlDefineGetterSetter(ctx, vs_proto, "stepMismatch", qjs_vs_get_step_mismatch, null);
    webidlDefineGetterSetter(ctx, vs_proto, "badInput", qjs_vs_get_bad_input, null);
    webidlDefineGetterSetter(ctx, vs_proto, "customError", qjs_vs_get_custom_error, null);
    webidlDefineGetterSetter(ctx, vs_proto, "valid", qjs_vs_get_valid, null);

    const vs_ctor = unsafe { JS_NewCFunction2(ctx, qjs_validity_state_ctor, "ValidityState", 0, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, vs_ctor, vs_proto);

    const wm_ctor = unsafe { JS_GetPropertyStr(ctx, global, "WeakMap") };
    const wm_proto = unsafe { JS_GetPropertyStr(ctx, wm_ctor, "prototype") };
    let dummy: [1]JSValue = [jsUndefined()];
    // Allocate opaque FormsExtraState transferred to QuickJS GC finalizer.
    let st: (*FormsExtraState)? = null;
    unsafe { st = std.heap.c_allocator.create(FormsExtraState) catch null; }
    if (sp := st) {
        sp.* = FormsExtraState{
            validity_control_map: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            validity_state_cache: if (JS_IsFunction(ctx, wm_ctor)) unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) } else jsNull(),
            validity_ctor: JS_DupValue(ctx, vs_ctor),
            validity_proto: JS_DupValue(ctx, vs_proto),
            button_ctor: jsUndefined(),
            wm_get: unsafe { JS_GetPropertyStr(ctx, wm_proto, "get") },
            wm_set: unsafe { JS_GetPropertyStr(ctx, wm_proto, "set") },
        };
        const holder = JS_NewObjectClass(ctx, g_forms_extra_state_class_id);
        * = unsafe { JS_SetOpaque(holder, @ptrCast(sp)) };
        unsafe { * = JS_DefinePropertyValueStr(ctx, global, "__capsurf_forms_extra_state", holder, 0); }
    }
    JS_FreeValue(ctx, wm_proto);
    JS_FreeValue(ctx, wm_ctor);
    JS_FreeValue(ctx, vs_proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global, "ValidityState", vs_ctor, JS_PROP_C_W_E); }

    // Validity global helpers
    webidlDefineMethod(ctx, global, "isSteppableInputType", qjs_is_steppable_input_type, 1);
    webidlDefineMethod(ctx, global, "acceptsValueAsDateType", qjs_accepts_value_as_date_type, 1);
    webidlDefineMethod(ctx, global, "parseInputByType", qjs_parse_input_by_type, 2);
    webidlDefineMethod(ctx, global, "serializeInputByType", qjs_serialize_input_by_type, 2);
    webidlDefineMethod(ctx, global, "valueAsDateFromString", qjs_value_as_date_from_string, 2);
    webidlDefineMethod(ctx, global, "valueAsDateToString", qjs_value_as_date_to_string, 2);
    webidlDefineMethod(ctx, global, "resolvedInputStep", qjs_resolved_input_step, 2);
    webidlDefineMethod(ctx, global, "resolvedInputStepBase", qjs_resolved_input_step_base, 3);
    webidlDefineMethod(ctx, global, "sanitizeInputValue", qjs_sanitize_input_value, 3);
    webidlDefineMethod(ctx, global, "computeInputStep", qjs_compute_input_step, 7);
    webidlDefineMethod(ctx, global, "computeWillValidate", qjs_compute_will_validate, 1);
    webidlDefineMethod(ctx, global, "computeValidityFlags", qjs_compute_validity_flags, 1);
    webidlDefineMethod(ctx, global, "computeValidationMessage", qjs_compute_validation_message, 1);
    webidlDefineMethod(ctx, global, "makeValidityState", qjs_make_validity_state, 1);

    // Selection global helpers
    webidlDefineMethod(ctx, global, "installSelectionMixin", qjs_install_selection_mixin, 1);
    webidlDefineMethod(ctx, global, "__capsurf_scheduleInputSelectEvents", qjs_schedule_input_select_events, 1);
    webidlDefineMethod(ctx, global, "getValueRaw", qjs_get_value_raw, 1);
    webidlDefineMethod(ctx, global, "setValueRaw", qjs_set_value_raw, 2);
    webidlDefineMethod(ctx, global, "notifyControlValueMutation", qjs_notify_control_value_mutation, 2);

    // Button global helpers & deferred installer
    webidlDefineMethod(ctx, global, "getButtonType", qjs_get_button_type, 1);
    webidlDefineMethod(ctx, global, "isSubmitOrResetButton", qjs_is_submit_or_reset_button, 1);
    webidlDefineMethod(ctx, global, "handleButtonActivation", qjs_handle_button_activation, 1);
    webidlDefineMethod(ctx, global, "installButtonElement", qjs_install_button_element, 1);
    webidlDefineMethod(ctx, global, "__capsurf_register_forms_extra", qjs_install_button_element, 0);
}
