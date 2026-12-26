// src/js/impl/animations_css_impl.cp
// Native CP implementation for CSS Animations & Transitions Engine:
// CSSTransition, CSSAnimation, easing/interpolation/composition,
// keyframe/transition sampling, and DOM/CSS animation hooks.

import { OwnedBytes, ManagedVec, ManagedStringMap, ManagedAutoMap } from "cap:col";
import {
    CssMathInterpOptions,
    canInterpolateCalcSize,
    interpolateCalcSize,
    interpolateCalcStringWithOptions,
    evalCssMathExpr,
} from "cap:css";
import { getHostMilliTimestamp } from "../../eval/host_clock.cp";

let empty_u8_buf: [0]u8 = [];
fn emptyMutU8(): []u8 {
    return empty_u8_buf[0..0];
}
import {
    JSRuntime,
    JSContext,
    JS_GetRuntime,
    JSGCObjectHeader,
    JSClassDef,
    JSPropertyEnum,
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
    JS_SetPropertyStr,
    JS_SetPropertyUint32,
    JS_DefinePropertyValueStr,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_CFUNC_constructor,
    JS_CFUNC_generic,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_AtomToCStringLen,
    JS_FreeCString,
    JS_FreeValue,
    JS_FreeValueRT,
    JS_DupValue,
    JS_MarkValue,
    JS_Call,
    JS_CallConstructor,
    JS_GetOpaque,
    JS_SetOpaque,
    JS_IsFunction,
    JS_GetException,
    JS_ToFloat64,
    JS_PROP_C_W_E,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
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
    defineMethod,
} from "../qjs_engine.cp";
import {
    webidlRegisterDescriptor,
    webidlThrowTypeError,
    webidlDefineGetterSetter,
    webidlDefineToStringTag,
} from "../webidl_runtime.cp";
import {
    getAnimationClassId,
} from "./animations_impl.cp";

@c {
    fn JS_CallConstructor2(ctx: *JSContext, func_obj: JSValue, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue;
    fn JS_GetOwnPropertyNames(ctx: *JSContext, ptab: *([*]JSPropertyEnum!?), plen: *u32, obj: JSValue, flags: i32): i32;
    fn JS_FreePropertyEnum(ctx: *JSContext, tab: [*]JSPropertyEnum!?, len: u32);
    fn JS_GetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): JSValue;
    fn JS_SetProperty(ctx: *JSContext, this_obj: JSValue, prop: u32, val: JSValue): i32;
}

const GPN_STRING_MASK: i32 = 1;
const GPN_ENUM_ONLY: i32 = 16;

pub let g_css_transition_class_id: u32 = 0;
pub let g_css_animation_class_id: u32 = 0;
pub let g_css_anim_engine_state_class_id: u32 = 0;
pub let g_el_css_anim_state_class_id: u32 = 0;

// ---------------------------------------------------------------------------
// Shared Memory & JS Helpers
// ---------------------------------------------------------------------------

let g_empty_u8: [0]u8 = [];

fn freeSlice(alloc: std.mem.Allocator, s: []const u8) {
    if (s.len > 0) unsafe { alloc.free(s); }
}

fn dupeZStr(alloc: std.mem.Allocator, s: []const u8): ([:0]u8)? {
    let buf = unsafe { alloc.allocSentinel(u8, s.len, 0) } catch return null;
    if (s.len > 0) @memcpy(buf, s);
    return buf;
}

fn dupeStr(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    if (s.len == 0) return g_empty_u8[0..0];
    const copy = unsafe { alloc.alloc(u8, s.len) } catch return null;
    @memcpy(copy, s);
    return copy;
}

fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return unsafe { JS_NewStringLen(ctx, "", 0) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn jsValToDupeStr(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return "";
    return dupeStr(alloc, unsafe { ptr.?[0..len] });
}

fn jsValToDouble(ctx: *JSContext, val: JSValue, out: *f64): bool {
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) {
        clearPendingException(ctx);
        return false;
    }
    if (std.math.isNan(d)) return false;
    out.* = d;
    return true;
}

fn callJsZeroArg(ctx: *JSContext, fn_val: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, fn_val, this_val, 0, @ptrCast(&dummy[0])) };
}

fn callJsOneArg(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_val, this_val, 1, @ptrCast(&args[0])) };
}

fn callJsTwoArg(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_val, this_val, 2, @ptrCast(&args[0])) };
}

fn sameJsObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn isAsciiSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0c;
}

fn trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && isAsciiSpace(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && isAsciiSpace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn toLowerChar(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn eqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (toLowerChar(a[i]) != toLowerChar(b[i])) return false;
    }
    return true;
}

fn startsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn endsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return eqlIgnoreCase(s[s.len - suffix.len .. s.len], suffix);
}

fn asciiLowerAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    let out = unsafe { alloc.alloc(u8, s.len) } catch return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = toLowerChar(s[i]);
    }
    return out;
}

fn parseF64(s: []const u8): f64? {
    const t = trimAscii(s);
    if (t.len == 0) return null;
    const v = std.fmt.parseFloat(f64, t) catch return null;
    if (std.math.isNan(v)) return null;
    return v;
}

fn formatAnimNum(alloc: std.mem.Allocator, raw_v: f64): ([]u8)? {
    if (@abs(raw_v) < 1e-7) return dupeStr(alloc, "0");
    const rounded = @round(raw_v);
    if (@abs(raw_v - rounded) < 1e-6) {
        let iv: i64 = @intFromFloat(rounded);
        if (iv == 0) iv = 0;
        let buf: [64]u8 = [0; 64];
        const s = std.fmt.bufPrint(&buf, "{d}", .{iv}) catch return null;
        return dupeStr(alloc, s);
    }
    let buf: [64]u8 = [0; 64];
    const scaled = @round(raw_v * 1000000.0) / 1000000.0;
    const s = std.fmt.bufPrint(&buf, "{d:.6}", .{scaled}) catch return null;
    // Strip trailing zeros after decimal point
    let end = s.len;
    if (std.mem.indexOfScalar(u8, s, '.') != null) {
        while (end > 0 && s[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && s[end - 1] == '.') end -= 1;
    }
    return dupeStr(alloc, s[0..end]);
}

fn kebabToCamelCase(alloc: std.mem.Allocator, prop: []const u8): ([]u8)? {
    if (std.mem.startsWith(u8, prop, "--")) return dupeStr(alloc, prop);
    let buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < prop.len) : (i += 1) {
        if (prop[i] == '-' && i + 1 < prop.len && prop[i + 1] >= 'a' && prop[i + 1] <= 'z') {
            buf.appendByte(prop[i + 1] - 32) catch {
                buf.deinit();
                return null;
            };
            i += 1;
        } else {
            buf.appendByte(prop[i]) catch {
                buf.deinit();
                return null;
            };
        }
    }
    return buf.toOwnedSlice() catch {
        buf.deinit();
        return null;
    };
}

fn camelToKebabCase(alloc: std.mem.Allocator, prop: []const u8): ([]u8)? {
    if (std.mem.startsWith(u8, prop, "--")) return dupeStr(alloc, prop);
    let buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < prop.len) : (i += 1) {
        const ch = prop[i];
        if (ch >= 'A' && ch <= 'Z') {
            buf.appendByte('-') catch {
                buf.deinit();
                return null;
            };
            buf.appendByte(ch + 32) catch {
                buf.deinit();
                return null;
            };
        } else {
            buf.appendByte(ch) catch {
                buf.deinit();
                return null;
            };
        }
    }
    return buf.toOwnedSlice() catch {
        buf.deinit();
        return null;
    };
}

fn splitTopLevelCommas(alloc: std.mem.Allocator, s: []const u8): ManagedVec<[]const u8> {
    let out = ManagedVec<[]const u8>.init(alloc);
    let depth: usize = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '(') {
            depth += 1;
        } else if (ch == ')' && depth > 0) {
            depth -= 1;
        } else if (ch == ',' && depth == 0) {
            const part = trimAscii(s[start..i]);
            if (part.len > 0) {
                * = out.push(part) catch {};
            }
            start = i + 1;
        }
    }
    const tail = trimAscii(s[start..s.len]);
    if (tail.len > 0) {
        * = out.push(tail) catch {};
    }
    return out;
}

fn splitTopLevelSpaces(alloc: std.mem.Allocator, s: []const u8): ManagedVec<[]const u8> {
    let out = ManagedVec<[]const u8>.init(alloc);
    let depth: usize = 0;
    let start: usize = 0;
    let in_tok = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '(') {
            if (!in_tok) {
                start = i;
                in_tok = true;
            }
            depth += 1;
        } else if (ch == ')') {
            if (depth > 0) depth -= 1;
        } else if (isAsciiSpace(ch) && depth == 0) {
            if (in_tok) {
                * = out.push(s[start..i]) catch {};
                in_tok = false;
            }
        } else {
            if (!in_tok) {
                start = i;
                in_tok = true;
            }
        }
    }
    if (in_tok) {
        * = out.push(s[start..s.len]) catch {};
    }
    return out;
}

// ---------------------------------------------------------------------------
// Easing Evaluation
// ---------------------------------------------------------------------------

struct LinearStop {
    y: f64,
    has_p: bool,
    p: f64,
}

fn evaluateLinearEasingStops(alloc: std.mem.Allocator, inner: []const u8, t: f64): f64 {
    let raw_stops = splitTopLevelCommas(alloc, inner);
    defer raw_stops.deinit();
    let stops = ManagedVec<LinearStop>.init(alloc);
    defer stops.deinit();

    for (raw of raw_stops.items) {
        let toks = splitTopLevelSpaces(alloc, raw);
        defer toks.deinit();
        if (toks.items.len == 0) continue;
        const y = parseF64(toks.items[0]) ?? 0.0;
        if (toks.items.len == 1) {
            * = stops.push(LinearStop{ y: y, has_p: false, p: 0.0 }) catch {};
        } else if (toks.items.len == 2) {
            const p_str = trimAscii(toks.items[1]);
            const p_num = if (p_str.len > 0 && p_str[p_str.len - 1] == '%') (parseF64(p_str[0 .. p_str.len - 1]) ?? 0.0) / 100.0 else (parseF64(p_str) ?? 0.0) / 100.0;
            * = stops.push(LinearStop{ y: y, has_p: true, p: p_num }) catch {};
        } else {
            const p1_str = trimAscii(toks.items[1]);
            const p2_str = trimAscii(toks.items[2]);
            const p1 = (if (p1_str.len > 0 && p1_str[p1_str.len - 1] == '%') parseF64(p1_str[0 .. p1_str.len - 1]) else parseF64(p1_str)) ?? 0.0;
            const p2 = (if (p2_str.len > 0 && p2_str[p2_str.len - 1] == '%') parseF64(p2_str[0 .. p2_str.len - 1]) else parseF64(p2_str)) ?? 0.0;
            * = stops.push(LinearStop{ y: y, has_p: true, p: p1 / 100.0 }) catch {};
            * = stops.push(LinearStop{ y: y, has_p: true, p: p2 / 100.0 }) catch {};
        }
    }

    if (stops.items.len < 2) return t;
    if (!stops.items[0].has_p) {
        stops.items[0].has_p = true;
        stops.items[0].p = 0.0;
    }
    const last_idx = stops.items.len - 1;
    if (!stops.items[last_idx].has_p) {
        stops.items[last_idx].has_p = true;
        stops.items[last_idx].p = 1.0;
    }

    let max_p = stops.items[0].p;
    let i: usize = 0;
    while (i < stops.items.len) : (i += 1) {
        if (stops.items[i].has_p) {
            if (stops.items[i].p < max_p) stops.items[i].p = max_p;
            max_p = stops.items[i].p;
        }
    }

    i = 0;
    while (i < stops.items.len) {
        if (!stops.items[i].has_p) {
            let j = i + 1;
            while (j < stops.items.len && !stops.items[j].has_p) : (j += 1) {}
            const p0 = stops.items[i - 1].p;
            const p1 = stops.items[j].p;
            const cnt = @as(f64, @floatFromInt(j - i + 1));
            let k = i;
            while (k < j) : (k += 1) {
                stops.items[k].p = p0 + ((p1 - p0) * @as(f64, @floatFromInt(k - i + 1))) / cnt;
                stops.items[k].has_p = true;
            }
            i = j;
        } else {
            i += 1;
        }
    }

    if (t < stops.items[0].p) {
        let j: usize = 1;
        while (j < stops.items.len && stops.items[j].p == stops.items[0].p) : (j += 1) {}
        if (j < stops.items.len && stops.items[j].p != stops.items[0].p) {
            return stops.items[0].y + ((t - stops.items[0].p) / (stops.items[j].p - stops.items[0].p)) * (stops.items[j].y - stops.items[0].y);
        }
        return stops.items[0].y;
    }
    if (t >= stops.items[last_idx].p) {
        let j: usize = last_idx;
        while (j > 0 && stops.items[j - 1].p == stops.items[last_idx].p) : (j -= 1) {}
        if (j > 0 && stops.items[last_idx].p != stops.items[j - 1].p) {
            return stops.items[last_idx].y + ((t - stops.items[last_idx].p) / (stops.items[last_idx].p - stops.items[j - 1].p)) * (stops.items[last_idx].y - stops.items[j - 1].y);
        }
        return stops.items[last_idx].y;
    }
    let k: usize = 0;
    while (k < last_idx) : (k += 1) {
        if (t >= stops.items[k].p && t < stops.items[k + 1].p) {
            const span = stops.items[k + 1].p - stops.items[k].p;
            if (span == 0.0) return stops.items[k + 1].y;
            return stops.items[k].y + ((t - stops.items[k].p) / span) * (stops.items[k + 1].y - stops.items[k].y);
        }
    }
    return stops.items[last_idx].y;
}

fn evaluateAnimationEasing(ctx: *JSContext, easing: []const u8, t: f64): f64 {
    const s = trimAscii(easing);
    if (s.len == 0 || eqlIgnoreCase(s, "linear")) return t;

    const alloc = std.heap.c_allocator;
    const low = asciiLowerAlloc(alloc, s) ?? return t;
    defer unsafe { alloc.free(low); }

    // Try native __capsurf_eval_easing hook first
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const hook = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_eval_easing") };
    if (JS_IsFunction(ctx, hook)) {
        const js_s = newJsStr(ctx, low);
        const js_t = jsFloat(t);
        const res = callJsTwoArg(ctx, hook, global, js_s, js_t);
        JS_FreeValue(ctx, js_s);
        JS_FreeValue(ctx, js_t);
        if (!jsIsException(res)) {
            defer JS_FreeValue(ctx, res);
            if (!jsIsNull(res) && !jsIsUndefined(res)) {
                let d: f64 = 0.0;
                if (jsValToDouble(ctx, res, &d)) {
                    JS_FreeValue(ctx, hook);
                    return d;
                }
            }
        } else {
            clearPendingException(ctx);
        }
    }
    JS_FreeValue(ctx, hook);

    if (std.mem.startsWith(u8, low, "linear(") && low.len >= 8 && low[low.len - 1] == ')') {
        return evaluateLinearEasingStops(alloc, low[7 .. low.len - 1], t);
    }
    return t;
}

// ---------------------------------------------------------------------------
// Color, Linear Length Terms, & Registered Custom Property Helpers
// ---------------------------------------------------------------------------

fn parseAnimColor(ctx: *JSContext, s: []const u8, out: *[4]f64): bool {
    const trimmed = trimAscii(s);
    if (trimmed.len == 0) return false;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_css_parse_rgba") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;

    const js_s = newJsStr(ctx, trimmed);
    const res = callJsOneArg(ctx, fn_val, global, js_s);
    JS_FreeValue(ctx, js_s);
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    if (jsIsNull(res) || jsIsUndefined(res)) return false;

    let i: u32 = 0;
    while (i < 4) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, res, i);
        if (jsIsException(item)) {
            clearPendingException(ctx);
            return false;
        }
        let v: f64 = 0.0;
        const ok = jsValToDouble(ctx, item, &v);
        JS_FreeValue(ctx, item);
        if (!ok) return false;
        out[i] = v;
    }
    return true;
}

struct RegisteredPropInfo {
    syntax: []u8,
    has_initial: bool,
    initial_value: []u8,
    inherits: bool,
}

fn freeRegisteredPropInfo(alloc: std.mem.Allocator, info: *RegisteredPropInfo) {
    freeSlice(alloc, info.syntax);
    freeSlice(alloc, info.initial_value);
}

fn getRegisteredAnimProp(ctx: *JSContext, alloc: std.mem.Allocator, prop_str: []const u8): RegisteredPropInfo? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const key = newJsStr(ctx, prop_str);
    defer JS_FreeValue(ctx, key);

    let idx: usize = 0;
    while (idx < 2) : (idx += 1) {
        const map_val = if (idx == 0) unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_registeredProperties") } else unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_atProperties") };
        if (jsIsException(map_val)) {
            clearPendingException(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, map_val);
        if (map_val.tag != JS_TAG_OBJECT) continue;

        const get_fn = unsafe { JS_GetPropertyStr(ctx, map_val, "get") };
        if (jsIsException(get_fn)) {
            clearPendingException(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, get_fn);
        if (!JS_IsFunction(ctx, get_fn)) continue;

        const reg = callJsOneArg(ctx, get_fn, map_val, key);
        if (jsIsException(reg)) {
            clearPendingException(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, reg);
        if (jsIsNull(reg) || jsIsUndefined(reg) || reg.tag != JS_TAG_OBJECT) continue;

        const syn_v = unsafe { JS_GetPropertyStr(ctx, reg, "syntax") };
        let syntax: []u8 = "";
        if (!jsIsException(syn_v) && !jsIsNull(syn_v) && !jsIsUndefined(syn_v)) {
            syntax = jsValToDupeStr(ctx, syn_v, alloc) ?? emptyMutU8();
        } else if (jsIsException(syn_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, syn_v);

        const init_v = unsafe { JS_GetPropertyStr(ctx, reg, "initialValue") };
        let has_init = false;
        let init_str: []u8 = "";
        if (!jsIsException(init_v) && !jsIsNull(init_v) && !jsIsUndefined(init_v)) {
            if (duped := jsValToDupeStr(ctx, init_v, alloc)) {
                has_init = true;
                init_str = duped;
            }
        } else if (jsIsException(init_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, init_v);

        const inh_v = unsafe { JS_GetPropertyStr(ctx, reg, "inherits") };
        let inherits = true;
        if (!jsIsException(inh_v) && !jsIsUndefined(inh_v)) {
            inherits = jsToBool(ctx, inh_v);
        } else if (jsIsException(inh_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, inh_v);

        return RegisteredPropInfo{
            syntax: syntax,
            has_initial: has_init,
            initial_value: init_str,
            inherits: inherits,
        };
    }
    return null;
}

const MAX_LINEAR_TERMS: usize = 16;

struct LinearTerm {
    unit: [16]u8,
    unit_len: u8,
    val: f64,
}

struct LinearTerms {
    items: [16]LinearTerm,
    len: usize,
}

fn linearTermsEmpty(): LinearTerms {
    return LinearTerms{
        items: undefined,
        len: 0,
    };
}

fn linearTermsAdd(t: *LinearTerms, unit: []const u8, delta: f64) {
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        const u_len = @as(usize, t.items[i].unit_len);
        if (std.mem.eql(u8, t.items[i].unit[0..u_len], unit)) {
            t.items[i].val += delta;
            return;
        }
    }
    if (t.len < MAX_LINEAR_TERMS && unit.len <= 16) {
        let item = LinearTerm{
            unit: [0; 16],
            unit_len: @intCast(unit.len),
            val: delta,
        };
        @memcpy(item.unit[0..unit.len], unit);
        t.items[t.len] = item;
        t.len += 1;
    }
}

fn linearTermsGet(t: *const LinearTerms, unit: []const u8): f64 {
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        const u_len = @as(usize, t.items[i].unit_len);
        if (std.mem.eql(u8, t.items[i].unit[0..u_len], unit)) return t.items[i].val;
    }
    return 0.0;
}

fn linearTermsHas(t: *const LinearTerms, unit: []const u8): bool {
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        const u_len = @as(usize, t.items[i].unit_len);
        if (std.mem.eql(u8, t.items[i].unit[0..u_len], unit)) return true;
    }
    return false;
}

fn isValidUnitChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '%';
}

fn absUnitScale(unit: []const u8): f64? {
    if (eqlIgnoreCase(unit, "px")) return 1.0;
    if (eqlIgnoreCase(unit, "in")) return 96.0;
    if (eqlIgnoreCase(unit, "cm")) return 96.0 / 2.54;
    if (eqlIgnoreCase(unit, "mm")) return 96.0 / 25.4;
    if (eqlIgnoreCase(unit, "q")) return 96.0 / 101.6;
    if (eqlIgnoreCase(unit, "pt")) return 96.0 / 72.0;
    if (eqlIgnoreCase(unit, "pc")) return 16.0;
    return null;
}

fn animViewportUnitScale(unit: []const u8): f64? {
    if (eqlIgnoreCase(unit, "vw") || eqlIgnoreCase(unit, "svw") || eqlIgnoreCase(unit, "lvw") || eqlIgnoreCase(unit, "dvw")) {
        return g_anim_vp_vw / 100.0;
    }
    if (eqlIgnoreCase(unit, "vh") || eqlIgnoreCase(unit, "svh") || eqlIgnoreCase(unit, "lvh") || eqlIgnoreCase(unit, "dvh")) {
        return g_anim_vp_vh / 100.0;
    }
    if (eqlIgnoreCase(unit, "vi") || eqlIgnoreCase(unit, "svi") || eqlIgnoreCase(unit, "lvi") || eqlIgnoreCase(unit, "dvi")) {
        return g_anim_vp_vi / 100.0;
    }
    if (eqlIgnoreCase(unit, "vb") || eqlIgnoreCase(unit, "svb") || eqlIgnoreCase(unit, "lvb") || eqlIgnoreCase(unit, "dvb")) {
        return g_anim_vp_vb / 100.0;
    }
    if (eqlIgnoreCase(unit, "vmin") || eqlIgnoreCase(unit, "svmin") || eqlIgnoreCase(unit, "lvmin") || eqlIgnoreCase(unit, "dvmin")) {
        return @min(g_anim_vp_vw, g_anim_vp_vh) / 100.0;
    }
    if (eqlIgnoreCase(unit, "vmax") || eqlIgnoreCase(unit, "svmax") || eqlIgnoreCase(unit, "lvmax") || eqlIgnoreCase(unit, "dvmax")) {
        return @max(g_anim_vp_vw, g_anim_vp_vh) / 100.0;
    }
    return null;
}

fn isSupportedLengthUnit(unit: []const u8): bool {
    if (absUnitScale(unit) != null) return true;
    if (animViewportUnitScale(unit) != null) return true;
    return eqlIgnoreCase(unit, "em") || eqlIgnoreCase(unit, "rem") ||
        eqlIgnoreCase(unit, "lh") || eqlIgnoreCase(unit, "rlh") ||
        eqlIgnoreCase(unit, "ex") || eqlIgnoreCase(unit, "ch") ||
        std.mem.eql(u8, unit, "%");
}

fn parseNumberUnitPrefix(s: []const u8, num_out: *f64, unit_out: *[]const u8, consumed_out: *usize): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digit = false;
    while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
        has_digit = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && s[i] >= '0' && s[i] <= '9') : (i += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return false;
    // Optional exponent
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        let exp_i = i + 1;
        if (exp_i < s.len && (s[exp_i] == '+' || s[exp_i] == '-')) exp_i += 1;
        let has_exp_d = false;
        while (exp_i < s.len && s[exp_i] >= '0' && s[exp_i] <= '9') : (exp_i += 1) {
            has_exp_d = true;
        }
        if (has_exp_d) i = exp_i;
    }
    const num_val = std.fmt.parseFloat(f64, s[0..i]) catch return false;
    let u_start = i;
    while (i < s.len && isValidUnitChar(s[i])) : (i += 1) {}
    num_out.* = num_val;
    unit_out.* = s[u_start..i];
    consumed_out.* = i;
    return true;
}

fn parseLinearLengthTerms(val: []const u8, prop: []const u8, out: *LinearTerms): bool {
    let s = trimAscii(val);
    if (s.len == 0) return false;
    out.* = linearTermsEmpty();

    if (endsWithIgnoreCase(prop, "width")) {
        if (eqlIgnoreCase(s, "thin")) {
            linearTermsAdd(out, "px", 1.0);
            return true;
        }
        if (eqlIgnoreCase(s, "medium")) {
            linearTermsAdd(out, "px", 3.0);
            return true;
        }
        if (eqlIgnoreCase(s, "thick")) {
            linearTermsAdd(out, "px", 5.0);
            return true;
        }
    }
    if (startsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
        s = trimAscii(s[5 .. s.len - 1]);
    }
    if (v0 := parseF64(s)) {
        if (v0 == 0.0) {
            linearTermsAdd(out, "px", 0.0);
            return true;
        }
    }

    let i: usize = 0;
    let next_sign: f64 = 1.0;
    let expect_term = true;
    while (i < s.len) {
        while (i < s.len && isAsciiSpace(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        if (!expect_term) {
            if (s[i] == '+') {
                next_sign = 1.0;
                i += 1;
                expect_term = true;
                continue;
            }
            if (s[i] == '-') {
                next_sign = -1.0;
                i += 1;
                expect_term = true;
                continue;
            }
            return false;
        }
        let num_val: f64 = 0.0;
        let unit: []const u8 = "";
        let consumed: usize = 0;
        if (!parseNumberUnitPrefix(s[i..s.len], &num_val, &unit, &consumed)) return false;
        if (unit.len == 0) {
            if (num_val != 0.0) return false;
            i += consumed;
            expect_term = false;
            continue;
        }
        if (!isSupportedLengthUnit(unit)) return false;

        let u_buf: [16]u8 = [0; 16];
        if (unit.len > 16) return false;
        let ui: usize = 0;
        while (ui < unit.len) : (ui += 1) {
            u_buf[ui] = toLowerChar(unit[ui]);
        }
        const raw_u = u_buf[0..unit.len];
        const final_num = next_sign * num_val;
        if (scale := absUnitScale(raw_u)) {
            linearTermsAdd(out, "px", final_num * scale);
        } else if (g_anim_has_vp) {
            if (vp_scale := animViewportUnitScale(raw_u)) {
                linearTermsAdd(out, "px", final_num * vp_scale);
            } else {
                linearTermsAdd(out, raw_u, final_num);
            }
        } else {
            linearTermsAdd(out, raw_u, final_num);
        }
        i += consumed;
        expect_term = false;
    }
    if (expect_term) return false;
    return true;
}

fn formatLinearLengthTerms(alloc: std.mem.Allocator, terms: *const LinearTerms, non_neg: bool, pct_first: bool): ([]u8)? {
    return formatLinearLengthTermsOpt(alloc, terms, non_neg, pct_first, false);
}

fn formatLinearLengthTermsOpt(alloc: std.mem.Allocator, terms: *const LinearTerms, non_neg: bool, pct_first: bool, keep_zeros: bool): ([]u8)? {
    let active_indices: [16]usize = [0; 16];
    let active_len: usize = 0;
    let i: usize = 0;
    while (i < terms.len) : (i += 1) {
        if (keep_zeros || @abs(terms.items[i].val) >= 1e-7) {
            active_indices[active_len] = i;
            active_len += 1;
        }
    }
    if (active_len == 0) return dupeStr(alloc, "0px");
    if (active_len == 1) {
        const item = terms.items[active_indices[0]];
        let v = item.val;
        if (non_neg && v < 0.0) v = 0.0;
        const num_s = formatAnimNum(alloc, v) ?? return null;
        defer freeSlice(alloc, num_s);
        const u_s = item.unit[0..@as(usize, item.unit_len)];
        const out = unsafe { alloc.alloc(u8, num_s.len + u_s.len) } catch return null;
        @memcpy(out[0..num_s.len], num_s);
        @memcpy(out[num_s.len .. num_s.len + u_s.len], u_s);
        return out;
    }

    // Simple insertion sort of active_indices
    let a: usize = 1;
    while (a < active_len) : (a += 1) {
        const key_idx = active_indices[a];
        const key_u = terms.items[key_idx].unit[0..@as(usize, terms.items[key_idx].unit_len)];
        let b = a;
        while (b > 0) : (b -= 1) {
            const prev_idx = active_indices[b - 1];
            const prev_u = terms.items[prev_idx].unit[0..@as(usize, terms.items[prev_idx].unit_len)];
            let key_before_prev = false;
            if (pct_first && std.mem.eql(u8, key_u, "%") && !std.mem.eql(u8, prev_u, "%")) {
                key_before_prev = true;
            } else if (pct_first && std.mem.eql(u8, prev_u, "%") && !std.mem.eql(u8, key_u, "%")) {
                key_before_prev = false;
            } else if (std.mem.eql(u8, key_u, "px") && !std.mem.eql(u8, prev_u, "px")) {
                key_before_prev = true;
            } else if (std.mem.eql(u8, prev_u, "px") && !std.mem.eql(u8, key_u, "px")) {
                key_before_prev = false;
            } else if (std.mem.lessThan(u8, key_u, prev_u)) {
                key_before_prev = true;
            }
            if (!key_before_prev) break;
            active_indices[b] = prev_idx;
        }
        active_indices[b] = key_idx;
    }

    let buf = OwnedBytes.init(alloc);
    buf.appendSlice("calc(") catch {
        buf.deinit();
        return null;
    };
    const first_item = terms.items[active_indices[0]];
    const first_num = formatAnimNum(alloc, first_item.val) ?? emptyMutU8();
    if (first_num.len == 0) {
        buf.deinit();
        return null;
    }
    defer freeSlice(alloc, first_num);
    buf.appendSlice(first_num) catch {
        buf.deinit();
        return null;
    };
    buf.appendSlice(first_item.unit[0..@as(usize, first_item.unit_len)]) catch {
        buf.deinit();
        return null;
    };

    i = 1;
    while (i < active_len) : (i += 1) {
        const item = terms.items[active_indices[i]];
        const v = item.val;
        if (v < 0.0) {
            buf.appendSlice(" - ") catch {
                buf.deinit();
                return null;
            };
            const ns = formatAnimNum(alloc, -v) ?? emptyMutU8();
            if (ns.len == 0) {
                buf.deinit();
                return null;
            }
            defer freeSlice(alloc, ns);
            buf.appendSlice(ns) catch {
                buf.deinit();
                return null;
            };
        } else {
            buf.appendSlice(" + ") catch {
                buf.deinit();
                return null;
            };
            const ns = formatAnimNum(alloc, v) ?? emptyMutU8();
            if (ns.len == 0) {
                buf.deinit();
                return null;
            }
            defer freeSlice(alloc, ns);
            buf.appendSlice(ns) catch {
                buf.deinit();
                return null;
            };
        }
        buf.appendSlice(item.unit[0..@as(usize, item.unit_len)]) catch {
            buf.deinit();
            return null;
        };
    }
    buf.appendByte(')') catch {
        buf.deinit();
        return null;
    };
    return buf.toOwnedSlice() catch {
        buf.deinit();
        return null;
    };
}

fn isMaskBorderQuadProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "mask-border-outset") ||
        std.mem.eql(u8, prop, "mask-border-slice") ||
        std.mem.eql(u8, prop, "mask-border-width");
}

fn expandQuadTokens(items: []const []const u8, out: *[4][]const u8): bool {
    if (items.len == 1) {
        out[0] = items[0];
        out[1] = items[0];
        out[2] = items[0];
        out[3] = items[0];
        return true;
    }
    if (items.len == 2) {
        out[0] = items[0];
        out[1] = items[1];
        out[2] = items[0];
        out[3] = items[1];
        return true;
    }
    if (items.len == 3) {
        out[0] = items[0];
        out[1] = items[1];
        out[2] = items[2];
        out[3] = items[1];
        return true;
    }
    if (items.len == 4) {
        out[0] = items[0];
        out[1] = items[1];
        out[2] = items[2];
        out[3] = items[3];
        return true;
    }
    return false;
}

fn quadCollapsedLen(toks: *const [4][]const u8): usize {
    let n: usize = 4;
    if (n == 4 && eqlIgnoreCase(toks[3], toks[1])) n = 3;
    if (n == 3 && eqlIgnoreCase(toks[2], toks[0])) n = 2;
    if (n == 2 && eqlIgnoreCase(toks[1], toks[0])) n = 1;
    return n;
}

fn parseMaskBorderQuad(
    alloc: std.mem.Allocator,
    prop: []const u8,
    val: []const u8,
    out_toks: *[4][]const u8,
    has_fill_out: *bool,
): bool {
    has_fill_out.* = false;
    let toks = splitTopLevelSpaces(alloc, trimAscii(val));
    defer toks.deinit();
    if (toks.items.len == 0) return false;
    let end_idx: usize = toks.items.len;
    if (std.mem.eql(u8, prop, "mask-border-slice") && eqlIgnoreCase(toks.items[end_idx - 1], "fill")) {
        has_fill_out.* = true;
        end_idx -= 1;
    }
    if (end_idx == 0 || end_idx > 4) return false;
    return expandQuadTokens(toks.items[0..end_idx], out_toks);
}

fn formatCollapsedQuad(
    alloc: std.mem.Allocator,
    toks: *const [4][]const u8,
    has_fill: bool,
): ([]u8)? {
    const n = quadCollapsedLen(toks);
    let buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        if (i > 0) * = buf.appendByte(' ') catch {};
        * = buf.appendSlice(toks[i]) catch {};
    }
    if (has_fill) {
        * = buf.appendSlice(" fill") catch {};
    }
    return buf.toOwnedSlice() catch {
        buf.deinit();
        return null;
    };
}

fn isNonNegativeAnimProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "border-top-width") ||
        std.mem.eql(u8, prop, "border-right-width") ||
        std.mem.eql(u8, prop, "border-bottom-width") ||
        std.mem.eql(u8, prop, "border-left-width") ||
        std.mem.eql(u8, prop, "border-width") ||
        std.mem.eql(u8, prop, "width") ||
        std.mem.eql(u8, prop, "height") ||
        std.mem.eql(u8, prop, "min-width") ||
        std.mem.eql(u8, prop, "min-height") ||
        std.mem.eql(u8, prop, "max-width") ||
        std.mem.eql(u8, prop, "max-height") ||
        std.mem.eql(u8, prop, "block-size") ||
        std.mem.eql(u8, prop, "inline-size") ||
        std.mem.eql(u8, prop, "min-block-size") ||
        std.mem.eql(u8, prop, "min-inline-size") ||
        std.mem.eql(u8, prop, "max-block-size") ||
        std.mem.eql(u8, prop, "max-inline-size") ||
        std.mem.eql(u8, prop, "text-size-adjust") ||
        isMaskBorderQuadProp(prop) ||
        std.mem.startsWith(u8, prop, "padding-");
}

fn clampSingleNonNegToken(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const s = trimAscii(raw);
    if (s.len >= 2 && s[0] == '-') {
        let num_val: f64 = 0.0;
        let unit: []const u8 = "";
        let consumed: usize = 0;
        if (parseNumberUnitPrefix(s, &num_val, &unit, &consumed) && consumed == s.len) {
            if (unit.len == 0) return dupeStr(alloc, "0");
            const low_u = asciiLowerAlloc(alloc, unit) ?? return dupeStr(alloc, s);
            defer freeSlice(alloc, low_u);
            let out = unsafe { alloc.alloc(u8, 1 + low_u.len) } catch return dupeStr(alloc, s);
            out[0] = '0';
            @memcpy(out[1..out.len], low_u);
            return out;
        }
    }
    return dupeStr(alloc, s);
}

fn clampAnimPropValue(alloc: std.mem.Allocator, prop: []const u8, val: []const u8): ([]u8)? {
    if (eqlIgnoreCase(prop, "font-weight")) {
        const s = trimAscii(val);
        let num_val: f64 = 0.0;
        let unit: []const u8 = "";
        let consumed: usize = 0;
        if (parseNumberUnitPrefix(s, &num_val, &unit, &consumed) && consumed == s.len && unit.len == 0) {
            if (num_val < 1.0) return dupeStr(alloc, "1");
            if (num_val > 1000.0) return dupeStr(alloc, "1000");
        }
        return dupeStr(alloc, s);
    }
    if (!isNonNegativeAnimProp(prop)) return dupeStr(alloc, val);
    if (isMaskBorderQuadProp(prop)) {
        let q: [4][]const u8 = ["", "", "", ""];
        let has_fill = false;
        if (parseMaskBorderQuad(alloc, prop, val, &q, &has_fill)) {
            let owned: [4][]u8 = ["", "", "", ""];
            let clamped: [4][]const u8 = ["", "", "", ""];
            let i: usize = 0;
            while (i < 4) : (i += 1) {
                const c_opt = clampSingleNonNegToken(alloc, q[i]);
                if (c_opt == null) {
                    let j: usize = 0;
                    while (j < i) : (j += 1) freeSlice(alloc, owned[j]);
                    return dupeStr(alloc, val);
                }
                const c = c_opt.?;
                owned[i] = c;
                clamped[i] = c;
            }
            defer {
                freeSlice(alloc, owned[0]);
                freeSlice(alloc, owned[1]);
                freeSlice(alloc, owned[2]);
                freeSlice(alloc, owned[3]);
            }
            return formatCollapsedQuad(alloc, &clamped, has_fill);
        }
    }
    return clampSingleNonNegToken(alloc, val);
}

// ---------------------------------------------------------------------------
// Interpolation & Composition
// ---------------------------------------------------------------------------

fn angleToDeg(s: []const u8): f64? {
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (!parseNumberUnitPrefix(s, &num_val, &unit, &consumed) || consumed != s.len) return null;
    if (eqlIgnoreCase(unit, "deg")) return num_val;
    if (eqlIgnoreCase(unit, "rad")) return (num_val * 180.0) / std.math.pi;
    if (eqlIgnoreCase(unit, "grad")) return num_val * 0.9;
    if (eqlIgnoreCase(unit, "turn")) return num_val * 360.0;
    return null;
}

fn timeToSec(s: []const u8): f64? {
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (!parseNumberUnitPrefix(s, &num_val, &unit, &consumed) || consumed != s.len) return null;
    if (eqlIgnoreCase(unit, "s")) return num_val;
    if (eqlIgnoreCase(unit, "ms")) return num_val / 1000.0;
    return null;
}

fn resToDppx(s: []const u8): f64? {
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (!parseNumberUnitPrefix(s, &num_val, &unit, &consumed) || consumed != s.len) return null;
    if (eqlIgnoreCase(unit, "dppx") || eqlIgnoreCase(unit, "x")) return num_val;
    if (eqlIgnoreCase(unit, "dpi")) return num_val / 96.0;
    if (eqlIgnoreCase(unit, "dpcm")) return (num_val * 2.54) / 96.0;
    return null;
}

fn lengthToPx(s: []const u8, fs_px: f64): f64? {
    if (std.mem.eql(u8, s, "0")) return 0.0;
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (!parseNumberUnitPrefix(s, &num_val, &unit, &consumed) || consumed != s.len) return null;
    if (scale := absUnitScale(unit)) return num_val * scale;
    if (eqlIgnoreCase(unit, "em")) return num_val * (if (fs_px > 0.0) fs_px else 16.0);
    if (eqlIgnoreCase(unit, "rem")) return num_val * 16.0;
    if (vp_scale := animViewportUnitScale(unit)) return num_val * vp_scale;
    return null;
}

fn parsePctOnly(s: []const u8): f64? {
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (!parseNumberUnitPrefix(s, &num_val, &unit, &consumed) || consumed != s.len) return null;
    if (std.mem.eql(u8, unit, "%")) return num_val;
    return null;
}

fn appendSuffix(alloc: std.mem.Allocator, prefix: []const u8, suffix: []const u8): ([]u8)? {
    const out = unsafe { alloc.alloc(u8, prefix.len + suffix.len) } catch return null;
    @memcpy(out[0..prefix.len], prefix);
    @memcpy(out[prefix.len .. prefix.len + suffix.len], suffix);
    return out;
}

enum AnimMathDim {
    none,
    px,
    deg,
    pct,
    sec,
}

struct AnimMathVal {
    val: f64,
    dim: AnimMathDim,
}

fn isAnimMathIdentChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

struct AnimMathParser {
    src: []const u8,
    pos: usize,
    fs_px: f64,
    root_fs_px: f64,
    vw_px: f64,
    vh_px: f64,
    vi_px: f64,
    vb_px: f64,

    fn skipWs(*_) {
        while (_.pos < _.src.len && isAsciiSpace(_.src[_.pos])) : (_.pos += 1) {}
    }

    fn peek(): u8 {
        if (_.pos < _.src.len) return _.src[_.pos];
        return 0;
    }

    fn parseExpr(*_): AnimMathVal? {
        return _.parseAddSub();
    }

    fn parseAddSub(*_): AnimMathVal? {
        let left = _.parseMulDiv() ?? return null;
        while (true) {
            _.skipWs();
            const ch = _.peek();
            if (ch != '+' && ch != '-') break;
            _.pos += 1;
            const right = _.parseMulDiv() ?? return null;
            if (left.dim != right.dim) return null;
            if (ch == '+') {
                left.val += right.val;
            } else {
                left.val -= right.val;
            }
        }
        return left;
    }

    fn parseMulDiv(*_): AnimMathVal? {
        let left = _.parseUnary() ?? return null;
        while (true) {
            _.skipWs();
            const ch = _.peek();
            if (ch != '*' && ch != '/') break;
            _.pos += 1;
            const right = _.parseUnary() ?? return null;
            if (ch == '*') {
                if (left.dim == AnimMathDim.none) {
                    left = AnimMathVal{ val: left.val * right.val, dim: right.dim };
                } else if (right.dim == AnimMathDim.none) {
                    left = AnimMathVal{ val: left.val * right.val, dim: left.dim };
                } else {
                    return null;
                }
            } else {
                if (right.val == 0.0) return null;
                if (right.dim == AnimMathDim.none) {
                    left = AnimMathVal{ val: left.val / right.val, dim: left.dim };
                } else if (left.dim == right.dim) {
                    left = AnimMathVal{ val: left.val / right.val, dim: AnimMathDim.none };
                } else {
                    return null;
                }
            }
        }
        return left;
    }

    fn parseUnary(*_): AnimMathVal? {
        _.skipWs();
        const ch = _.peek();
        if (ch == '+') {
            _.pos += 1;
            return _.parseUnary();
        }
        if (ch == '-') {
            _.pos += 1;
            const v = _.parseUnary() ?? return null;
            return AnimMathVal{ val: -v.val, dim: v.dim };
        }
        return _.parsePrimary();
    }

    fn parsePrimary(*_): AnimMathVal? {
        _.skipWs();
        if (_.pos >= _.src.len) return null;
        if (_.src[_.pos] == '(') {
            _.pos += 1;
            const v = _.parseExpr() ?? return null;
            _.skipWs();
            if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
            _.pos += 1;
            return v;
        }
        if ((_.src[_.pos] >= 'a' && _.src[_.pos] <= 'z') || (_.src[_.pos] >= 'A' && _.src[_.pos] <= 'Z')) {
            const id_start = _.pos;
            while (_.pos < _.src.len && isAnimMathIdentChar(_.src[_.pos])) : (_.pos += 1) {}
            const ident = _.src[id_start.._.pos];
            _.skipWs();
            if (_.pos < _.src.len && _.src[_.pos] == '(') {
                _.pos += 1;
                if (eqlIgnoreCase(ident, "calc")) {
                    const v = _.parseExpr() ?? return null;
                    _.skipWs();
                    if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
                    _.pos += 1;
                    return v;
                }
                if (eqlIgnoreCase(ident, "sign")) {
                    const v = _.parseExpr() ?? return null;
                    _.skipWs();
                    if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
                    _.pos += 1;
                    const s: f64 = if (v.val > 0.0) 1.0 else if (v.val < 0.0) -1.0 else 0.0;
                    return AnimMathVal{ val: s, dim: AnimMathDim.none };
                }
                if (eqlIgnoreCase(ident, "abs")) {
                    const v = _.parseExpr() ?? return null;
                    _.skipWs();
                    if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
                    _.pos += 1;
                    return AnimMathVal{ val: @abs(v.val), dim: v.dim };
                }
                if (eqlIgnoreCase(ident, "sqrt")) {
                    const v = _.parseExpr() ?? return null;
                    _.skipWs();
                    if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
                    _.pos += 1;
                    if (v.dim != AnimMathDim.none || v.val < 0.0) return null;
                    return AnimMathVal{ val: std.math.sqrt(v.val), dim: AnimMathDim.none };
                }
                if (eqlIgnoreCase(ident, "min") || eqlIgnoreCase(ident, "max")) {
                    const is_min = eqlIgnoreCase(ident, "min");
                    let acc = _.parseExpr() ?? return null;
                    while (true) {
                        _.skipWs();
                        if (_.pos < _.src.len && _.src[_.pos] == ',') {
                            _.pos += 1;
                            const nxt = _.parseExpr() ?? return null;
                            if (nxt.dim != acc.dim) return null;
                            acc.val = if (is_min) @min(acc.val, nxt.val) else @max(acc.val, nxt.val);
                        } else {
                            break;
                        }
                    }
                    _.skipWs();
                    if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
                    _.pos += 1;
                    return acc;
                }
                if (eqlIgnoreCase(ident, "clamp")) {
                    const lo = _.parseExpr() ?? return null;
                    _.skipWs();
                    if (_.pos >= _.src.len || _.src[_.pos] != ',') return null;
                    _.pos += 1;
                    const mid = _.parseExpr() ?? return null;
                    _.skipWs();
                    if (_.pos >= _.src.len || _.src[_.pos] != ',') return null;
                    _.pos += 1;
                    const hi = _.parseExpr() ?? return null;
                    _.skipWs();
                    if (_.pos >= _.src.len || _.src[_.pos] != ')') return null;
                    _.pos += 1;
                    if (lo.dim != mid.dim || mid.dim != hi.dim) return null;
                    return AnimMathVal{ val: @max(lo.val, @min(mid.val, hi.val)), dim: mid.dim };
                }
                return null;
            }
            if (eqlIgnoreCase(ident, "pi")) return AnimMathVal{ val: 3.14159265358979323846, dim: AnimMathDim.none };
            if (eqlIgnoreCase(ident, "e")) return AnimMathVal{ val: 2.71828182845904523536, dim: AnimMathDim.none };
            return null;
        }
        let num_val: f64 = 0.0;
        let unit: []const u8 = "";
        let consumed: usize = 0;
        if (!parseNumberUnitPrefix(_.src[_.pos.._.src.len], &num_val, &unit, &consumed)) return null;
        _.pos += consumed;
        if (unit.len == 0) {
            return AnimMathVal{ val: num_val, dim: AnimMathDim.none };
        }
        if (std.mem.eql(u8, unit, "%")) {
            return AnimMathVal{ val: num_val, dim: AnimMathDim.pct };
        }
        if (sc := absUnitScale(unit)) {
            return AnimMathVal{ val: num_val * sc, dim: AnimMathDim.px };
        }
        if (eqlIgnoreCase(unit, "em")) {
            const eff_fs = if (_.fs_px > 0.0) _.fs_px else 16.0;
            return AnimMathVal{ val: num_val * eff_fs, dim: AnimMathDim.px };
        }
        if (eqlIgnoreCase(unit, "rem")) {
            const eff_rfs = if (_.root_fs_px > 0.0) _.root_fs_px else 16.0;
            return AnimMathVal{ val: num_val * eff_rfs, dim: AnimMathDim.px };
        }
        if (eqlIgnoreCase(unit, "vw") || eqlIgnoreCase(unit, "svw") || eqlIgnoreCase(unit, "lvw") || eqlIgnoreCase(unit, "dvw")) {
            return AnimMathVal{ val: num_val * (_.vw_px / 100.0), dim: AnimMathDim.px };
        }
        if (eqlIgnoreCase(unit, "vh") || eqlIgnoreCase(unit, "svh") || eqlIgnoreCase(unit, "lvh") || eqlIgnoreCase(unit, "dvh")) {
            return AnimMathVal{ val: num_val * (_.vh_px / 100.0), dim: AnimMathDim.px };
        }
        if (eqlIgnoreCase(unit, "vi") || eqlIgnoreCase(unit, "svi") || eqlIgnoreCase(unit, "lvi") || eqlIgnoreCase(unit, "dvi")) {
            return AnimMathVal{ val: num_val * (_.vi_px / 100.0), dim: AnimMathDim.px };
        }
        if (eqlIgnoreCase(unit, "vb") || eqlIgnoreCase(unit, "svb") || eqlIgnoreCase(unit, "lvb") || eqlIgnoreCase(unit, "dvb")) {
            return AnimMathVal{ val: num_val * (_.vb_px / 100.0), dim: AnimMathDim.px };
        }
        if (eqlIgnoreCase(unit, "vmin") || eqlIgnoreCase(unit, "svmin") || eqlIgnoreCase(unit, "lvmin") || eqlIgnoreCase(unit, "dvmin")) {
            return AnimMathVal{ val: num_val * (@min(_.vw_px, _.vh_px) / 100.0), dim: AnimMathDim.px };
        }
        if (eqlIgnoreCase(unit, "vmax") || eqlIgnoreCase(unit, "svmax") || eqlIgnoreCase(unit, "lvmax") || eqlIgnoreCase(unit, "dvmax")) {
            return AnimMathVal{ val: num_val * (@max(_.vw_px, _.vh_px) / 100.0), dim: AnimMathDim.px };
        }
        if (eqlIgnoreCase(unit, "deg")) return AnimMathVal{ val: num_val, dim: AnimMathDim.deg };
        if (eqlIgnoreCase(unit, "rad")) return AnimMathVal{ val: num_val * (180.0 / 3.14159265358979323846), dim: AnimMathDim.deg };
        if (eqlIgnoreCase(unit, "grad")) return AnimMathVal{ val: num_val * 0.9, dim: AnimMathDim.deg };
        if (eqlIgnoreCase(unit, "turn")) return AnimMathVal{ val: num_val * 360.0, dim: AnimMathDim.deg };
        if (eqlIgnoreCase(unit, "s")) return AnimMathVal{ val: num_val, dim: AnimMathDim.sec };
        if (eqlIgnoreCase(unit, "ms")) return AnimMathVal{ val: num_val / 1000.0, dim: AnimMathDim.sec };
        return null;
    }
}

fn evalAnimMathSpan(span: []const u8, fs_px: f64, root_fs_px: f64, vw_px: f64, vh_px: f64, vi_px: f64, vb_px: f64): AnimMathVal? {
    let parser = AnimMathParser{
        src: span,
        pos: 0,
        fs_px: fs_px,
        root_fs_px: root_fs_px,
        vw_px: vw_px,
        vh_px: vh_px,
        vi_px: vi_px,
        vb_px: vb_px,
    };
    const res = parser.parseExpr() ?? return null;
    parser.skipWs();
    if (parser.pos != parser.src.len) return null;
    return res;
}

fn formatAnimMathVal(alloc: std.mem.Allocator, mv: AnimMathVal): ([]u8)? {
    const ns = formatAnimNum(alloc, mv.val) ?? return null;
    switch (mv.dim) {
        AnimMathDim.none => return ns,
        AnimMathDim.px => {
            defer freeSlice(alloc, ns);
            return appendSuffix(alloc, ns, "px");
        },
        AnimMathDim.deg => {
            defer freeSlice(alloc, ns);
            return appendSuffix(alloc, ns, "deg");
        },
        AnimMathDim.pct => {
            defer freeSlice(alloc, ns);
            return appendSuffix(alloc, ns, "%");
        },
        AnimMathDim.sec => {
            defer freeSlice(alloc, ns);
            return appendSuffix(alloc, ns, "s");
        },
    }
}

struct AnimViewportSnapshot {
    has_vp: bool,
    vw: f64,
    vh: f64,
    vi: f64,
    vb: f64,
}

@tls let g_anim_has_vp: bool = false;
@tls let g_anim_vp_vw: f64 = 1280.0;
@tls let g_anim_vp_vh: f64 = 720.0;
@tls let g_anim_vp_vi: f64 = 1280.0;
@tls let g_anim_vp_vb: f64 = 720.0;
@tls let g_in_anim_vp_lookup: bool = false;

fn restoreAnimViewport(prev: AnimViewportSnapshot) {
    g_anim_has_vp = prev.has_vp;
    g_anim_vp_vw = prev.vw;
    g_anim_vp_vh = prev.vh;
    g_anim_vp_vi = prev.vi;
    g_anim_vp_vb = prev.vb;
}

fn getAnimStrPx(ctx: *JSContext, val: JSValue, allow_unitless: bool): f64? {
    if (val.tag != JS_TAG_STRING) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return null;
    const s = trimAscii(unsafe { ptr.?[0..len] });
    if (s.len > 2 && eqlIgnoreCase(s[s.len - 2 ..], "px")) {
        const num_s = trimAscii(s[0 .. s.len - 2]);
        const v = std.fmt.parseFloat(f64, num_s) catch return null;
        if (std.math.isFinite(v) && v > 0.0) return v;
        return null;
    }
    if (allow_unitless) {
        const v = std.fmt.parseFloat(f64, s) catch return null;
        if (std.math.isFinite(v) && v > 0.0) return v;
    }
    return null;
}

fn getAnimIframeDimFromEl(ctx: *JSContext, global_obj: JSValue, fe: JSValue, prop: [*:0]const u8, prop_name: []const u8): f64? {
    // 1. Inline style (e.g. iframe.style.width = "200px")
    const st = unsafe { JS_GetPropertyStr(ctx, fe, "style") };
    if (!jsIsException(st)) {
        defer JS_FreeValue(ctx, st);
        if (st.tag == JS_TAG_OBJECT) {
            const sv = unsafe { JS_GetPropertyStr(ctx, st, prop) };
            if (!jsIsException(sv)) {
                defer JS_FreeValue(ctx, sv);
                if (px := getAnimStrPx(ctx, sv, false)) return px;
            } else {
                clearPendingException(ctx);
            }
        }
    } else {
        clearPendingException(ctx);
    }

    // 2. Native computed style prop lookup (pure DOM+CSS, zero JS re-entrancy)
    const nid_v = unsafe { JS_GetPropertyStr(ctx, fe, "_nid") };
    if (!jsIsException(nid_v)) {
        defer JS_FreeValue(ctx, nid_v);
        let nid_f: f64 = 0.0;
        if (nid_v.tag == JS_TAG_INT && jsValToDouble(ctx, nid_v, &nid_f) && nid_f > 0.0) {
            const fn_val = unsafe { JS_GetPropertyStr(ctx, global_obj, "__capsurf_get_computed_prop") };
            if (!jsIsException(fn_val)) {
                defer JS_FreeValue(ctx, fn_val);
                if (JS_IsFunction(ctx, fn_val)) {
                    const j_prop = unsafe { JS_NewStringLen(ctx, prop_name.ptr, prop_name.len) };
                    defer JS_FreeValue(ctx, j_prop);
                    let args: [2]JSValue = [JS_DupValue(ctx, nid_v), j_prop];
                    const res = unsafe { JS_Call(ctx, fn_val, global_obj, 2, @ptrCast(&args[0])) };
                    JS_FreeValue(ctx, args[0]);
                    if (!jsIsException(res)) {
                        defer JS_FreeValue(ctx, res);
                        if (px := getAnimStrPx(ctx, res, false)) return px;
                    } else {
                        clearPendingException(ctx);
                    }
                }
            } else {
                clearPendingException(ctx);
            }
        }
    } else {
        clearPendingException(ctx);
    }

    // 3. HTML width/height attribute fallback
    const get_attr = unsafe { JS_GetPropertyStr(ctx, fe, "getAttribute") };
    if (!jsIsException(get_attr)) {
        defer JS_FreeValue(ctx, get_attr);
        if (JS_IsFunction(ctx, get_attr)) {
            const j_attr = unsafe { JS_NewStringLen(ctx, prop_name.ptr, prop_name.len) };
            defer JS_FreeValue(ctx, j_attr);
            let args: [1]JSValue = [j_attr];
            const av = unsafe { JS_Call(ctx, get_attr, fe, 1, @ptrCast(&args[0])) };
            if (!jsIsException(av)) {
                defer JS_FreeValue(ctx, av);
                if (px := getAnimStrPx(ctx, av, true)) return px;
            } else {
                clearPendingException(ctx);
            }
        }
    } else {
        clearPendingException(ctx);
    }

    return null;
}

fn getAnimViewportSizeForEl(ctx: *JSContext, el: JSValue, vw_out: *f64, vh_out: *f64, vi_out: *f64, vb_out: *f64) {
    if (g_in_anim_vp_lookup) {
        vw_out.* = if (g_anim_has_vp) g_anim_vp_vw else 800.0;
        vh_out.* = if (g_anim_has_vp) g_anim_vp_vh else 600.0;
        vi_out.* = vw_out.*;
        vb_out.* = vh_out.*;
        return;
    }
    g_in_anim_vp_lookup = true;
    defer { g_in_anim_vp_lookup = false; }
    const anim_g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, anim_g);
    const prev_anim_vp_v = unsafe { JS_GetPropertyStr(ctx, anim_g, "__capsurf_in_vp_dims") };
    const prev_anim_vp = if (jsIsException(prev_anim_vp_v)) false else jsToBool(ctx, prev_anim_vp_v);
    if (jsIsException(prev_anim_vp_v)) clearPendingException(ctx) else JS_FreeValue(ctx, prev_anim_vp_v);
    unsafe { * = JS_SetPropertyStr(ctx, anim_g, "__capsurf_in_vp_dims", jsBool(true)); }
    defer { unsafe { * = JS_SetPropertyStr(ctx, anim_g, "__capsurf_in_vp_dims", jsBool(prev_anim_vp)); } }

    vw_out.* = 1280.0;
    vh_out.* = 720.0;
    let got_w = false;
    let got_h = false;

    if (el.tag == JS_TAG_OBJECT) {
        const od = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
        if (!jsIsException(od)) {
            if (od.tag == JS_TAG_OBJECT) {
                const dv = unsafe { JS_GetPropertyStr(ctx, od, "defaultView") };
                if (!jsIsException(dv)) {
                    let fe = unsafe { JS_GetPropertyStr(ctx, od, "_iframeElement") };
                    if (jsIsException(fe)) {
                        clearPendingException(ctx);
                        fe = jsNull();
                    }
                    if (fe.tag != JS_TAG_OBJECT && dv.tag == JS_TAG_OBJECT) {
                        JS_FreeValue(ctx, fe);
                        fe = unsafe { JS_GetPropertyStr(ctx, dv, "_frameElement") };
                        if (jsIsException(fe)) {
                            clearPendingException(ctx);
                            fe = jsNull();
                        }
                    }
                    if (fe.tag == JS_TAG_OBJECT) {
                        if (w := getAnimIframeDimFromEl(ctx, anim_g, fe, "width", "width")) {
                            vw_out.* = w;
                            got_w = true;
                        }
                        if (h := getAnimIframeDimFromEl(ctx, anim_g, fe, "height", "height")) {
                            vh_out.* = h;
                            got_h = true;
                        }
                    }
                    JS_FreeValue(ctx, fe);

                    if ((!got_w || !got_h) && dv.tag == JS_TAG_OBJECT) {
                        if (!got_w) {
                            const iw = unsafe { JS_GetPropertyStr(ctx, dv, "innerWidth") };
                            if (!jsIsException(iw)) {
                                let v: f64 = 0.0;
                                if (jsValToDouble(ctx, iw, &v) && v > 0.0) {
                                    vw_out.* = v;
                                    got_w = true;
                                }
                            } else {
                                clearPendingException(ctx);
                            }
                            JS_FreeValue(ctx, iw);
                        }
                        if (!got_h) {
                            const ih = unsafe { JS_GetPropertyStr(ctx, dv, "innerHeight") };
                            if (!jsIsException(ih)) {
                                let v: f64 = 0.0;
                                if (jsValToDouble(ctx, ih, &v) && v > 0.0) {
                                    vh_out.* = v;
                                    got_h = true;
                                }
                            } else {
                                clearPendingException(ctx);
                            }
                            JS_FreeValue(ctx, ih);
                        }
                    }
                    JS_FreeValue(ctx, dv);
                } else {
                    clearPendingException(ctx);
                }
            }
            JS_FreeValue(ctx, od);
        } else {
            clearPendingException(ctx);
        }
    }

    if (!got_w || !got_h) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        if (!got_w) {
            const iw = unsafe { JS_GetPropertyStr(ctx, global, "innerWidth") };
            if (!jsIsException(iw)) {
                let v: f64 = 0.0;
                if (jsValToDouble(ctx, iw, &v) && v > 0.0) vw_out.* = v;
            } else {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, iw);
        }
        if (!got_h) {
            const ih = unsafe { JS_GetPropertyStr(ctx, global, "innerHeight") };
            if (!jsIsException(ih)) {
                let v: f64 = 0.0;
                if (jsValToDouble(ctx, ih, &v) && v > 0.0) vh_out.* = v;
            } else {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, ih);
        }
    }

    vi_out.* = vw_out.*;
    vb_out.* = vh_out.*;
}

fn setAnimViewportForEl(ctx: *JSContext, el: JSValue): AnimViewportSnapshot {
    const prev = AnimViewportSnapshot{
        has_vp: g_anim_has_vp,
        vw: g_anim_vp_vw,
        vh: g_anim_vp_vh,
        vi: g_anim_vp_vi,
        vb: g_anim_vp_vb,
    };
    let vw: f64 = 1280.0;
    let vh: f64 = 720.0;
    let vi: f64 = 1280.0;
    let vb: f64 = 720.0;
    getAnimViewportSizeForEl(ctx, el, &vw, &vh, &vi, &vb);
    g_anim_has_vp = true;
    g_anim_vp_vw = vw;
    g_anim_vp_vh = vh;
    g_anim_vp_vi = vi;
    g_anim_vp_vb = vb;
    return prev;
}

fn getAnimViewportSize(ctx: *JSContext, vw_out: *f64, vh_out: *f64, vi_out: *f64, vb_out: *f64) {
    if (g_anim_has_vp) {
        vw_out.* = g_anim_vp_vw;
        vh_out.* = g_anim_vp_vh;
        vi_out.* = g_anim_vp_vi;
        vb_out.* = g_anim_vp_vb;
        return;
    }
    getAnimViewportSizeForEl(ctx, jsUndefined(), vw_out, vh_out, vi_out, vb_out);
}

fn hasAnimMathFn(s: []const u8): bool {
    if (std.mem.indexOfScalar(u8, s, '(') == null) return false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (i == 0 || !isAnimMathIdentChar(s[i - 1])) {
            if (startsWithIgnoreCase(s[i..], "calc(") ||
                startsWithIgnoreCase(s[i..], "sign(") ||
                startsWithIgnoreCase(s[i..], "abs(") ||
                startsWithIgnoreCase(s[i..], "min(") ||
                startsWithIgnoreCase(s[i..], "max(") ||
                startsWithIgnoreCase(s[i..], "clamp(") ||
                startsWithIgnoreCase(s[i..], "sqrt(")) {
                return true;
            }
        }
    }
    return false;
}

fn findMatchingParenIdx(s: []const u8, open_idx: usize): usize? {
    let depth: i32 = 0;
    let quote: u8 = 0;
    let i = open_idx;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (quote != 0) {
            if (c == '\\' && i + 1 < s.len) {
                i += 1;
            } else if (c == quote) {
                quote = 0;
            }
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
        } else if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            depth -= 1;
            if (depth == 0) return i;
        }
    }
    return null;
}

fn resolveAnimCalcInValue(ctx: *JSContext, alloc: std.mem.Allocator, raw_val: []const u8, fs_px: f64): ([]u8)? {
    if (!hasAnimMathFn(raw_val)) return null;
    let vw_px: f64 = 1280.0;
    let vh_px: f64 = 720.0;
    let vi_px: f64 = 1280.0;
    let vb_px: f64 = 720.0;
    if (std.mem.indexOfScalar(u8, raw_val, 'v') != null || std.mem.indexOfScalar(u8, raw_val, 'V') != null) {
        getAnimViewportSize(ctx, &vw_px, &vh_px, &vi_px, &vb_px);
    }
    let out = OwnedBytes.init(alloc);
    let changed = false;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < raw_val.len) {
        const c = raw_val[i];
        if (quote != 0) {
            * = out.appendByte(c) catch {};
            if (c == '\\' && i + 1 < raw_val.len) {
                i += 1;
                * = out.appendByte(raw_val[i]) catch {};
            } else if (c == quote) {
                quote = 0;
            }
            i += 1;
            continue;
        }
        if (c == '\'' || c == '"') {
            quote = c;
            * = out.appendByte(c) catch {};
            i += 1;
            continue;
        }
        if (i == 0 || !isAnimMathIdentChar(raw_val[i - 1])) {
            let fn_len: usize = 0;
            if (startsWithIgnoreCase(raw_val[i..], "calc(")) { fn_len = 4; }
            else if (startsWithIgnoreCase(raw_val[i..], "sign(")) { fn_len = 4; }
            else if (startsWithIgnoreCase(raw_val[i..], "abs(")) { fn_len = 3; }
            else if (startsWithIgnoreCase(raw_val[i..], "min(")) { fn_len = 3; }
            else if (startsWithIgnoreCase(raw_val[i..], "max(")) { fn_len = 3; }
            else if (startsWithIgnoreCase(raw_val[i..], "clamp(")) { fn_len = 5; }
            else if (startsWithIgnoreCase(raw_val[i..], "sqrt(")) { fn_len = 4; }
            if (fn_len > 0) {
                if (close_idx := findMatchingParenIdx(raw_val, i + fn_len)) {
                    const span = raw_val[i .. close_idx + 1];
                    if (mv := evalAnimMathSpan(span, fs_px, 16.0, vw_px, vh_px, vi_px, vb_px)) {
                        if (fmt_s := formatAnimMathVal(alloc, mv)) {
                            defer freeSlice(alloc, fmt_s);
                            * = out.appendSlice(fmt_s) catch {};
                            changed = true;
                            i = close_idx + 1;
                            continue;
                        }
                    }
                }
            }
        }
        * = out.appendByte(c) catch {};
        i += 1;
    }
    if (!changed) {
        out.deinit();
        return null;
    }
    return out.toOwnedSlice() catch null;
}

fn parsePaletteMixArg(alloc: std.mem.Allocator, raw_arg: []const u8, name_out: *[]const u8, pct_out: *f64, has_pct_out: *bool): bool {
    let toks = splitTopLevelSpaces(alloc, trimAscii(raw_arg));
    defer toks.deinit();
    if (toks.items.len == 1) {
        name_out.* = toks.items[0];
        has_pct_out.* = false;
        return true;
    }
    if (toks.items.len == 2) {
        if (p1 := parsePctOnly(toks.items[1])) {
            name_out.* = toks.items[0];
            pct_out.* = p1;
            has_pct_out.* = true;
            return true;
        }
        if (p0 := parsePctOnly(toks.items[0])) {
            name_out.* = toks.items[1];
            pct_out.* = p0;
            has_pct_out.* = true;
            return true;
        }
    }
    return false;
}

fn normalizePaletteMixStr(alloc: std.mem.Allocator, val: []const u8): ([]u8)? {
    const s = trimAscii(val);
    if (s.len < 13 || !startsWithIgnoreCase(s, "palette-mix(") || s[s.len - 1] != ')') {
        return dupeStr(alloc, s);
    }
    const inner = s[12 .. s.len - 1];
    let parts = splitTopLevelCommas(alloc, inner);
    defer parts.deinit();
    if (parts.items.len != 3) return dupeStr(alloc, s);
    const cs = trimAscii(parts.items[0]);
    let n1: []const u8 = "";
    let p1: f64 = 0.0;
    let has_p1: bool = false;
    let n2: []const u8 = "";
    let p2: f64 = 0.0;
    let has_p2: bool = false;
    if (!parsePaletteMixArg(alloc, parts.items[1], &n1, &p1, &has_p1) || !parsePaletteMixArg(alloc, parts.items[2], &n2, &p2, &has_p2)) {
        return dupeStr(alloc, s);
    }
    let eff_p1: f64 = 50.0;
    let eff_p2: f64 = 50.0;
    if (has_p1 && has_p2) {
        eff_p1 = p1;
        eff_p2 = p2;
    } else if (has_p1) {
        eff_p1 = p1;
        eff_p2 = 100.0 - eff_p1;
    } else if (has_p2) {
        eff_p2 = p2;
        eff_p1 = 100.0 - eff_p2;
    }
    const p1_s = formatAnimNum(alloc, eff_p1) ?? return dupeStr(alloc, s);
    defer freeSlice(alloc, p1_s);
    const p2_s = formatAnimNum(alloc, eff_p2) ?? return dupeStr(alloc, s);
    defer freeSlice(alloc, p2_s);
    let buf = OwnedBytes.init(alloc);
    * = buf.appendSlice("palette-mix(") catch {};
    * = buf.appendSlice(cs) catch {};
    * = buf.appendSlice(", ") catch {};
    * = buf.appendSlice(n1) catch {};
    * = buf.appendByte(' ') catch {};
    * = buf.appendSlice(p1_s) catch {};
    * = buf.appendSlice("%, ") catch {};
    * = buf.appendSlice(n2) catch {};
    * = buf.appendByte(' ') catch {};
    * = buf.appendSlice(p2_s) catch {};
    * = buf.appendSlice("%)") catch {};
    return buf.toOwnedSlice() catch null;
}

fn interpolateFontPalette(alloc: std.mem.Allocator, from_val: []const u8, to_val: []const u8, p: f64): ([]u8)? {
    const na = normalizePaletteMixStr(alloc, from_val) ?? return null;
    defer freeSlice(alloc, na);
    const nb = normalizePaletteMixStr(alloc, to_val) ?? return null;
    defer freeSlice(alloc, nb);
    if (p <= 0.0 || eqlIgnoreCase(na, nb)) return dupeStr(alloc, na);
    if (p >= 1.0) return dupeStr(alloc, nb);
    let buf = OwnedBytes.init(alloc);
    * = buf.appendSlice("palette-mix(in oklab, ") catch {};
    * = buf.appendSlice(na) catch {};
    if (@abs(p - 0.5) >= 1e-6) {
        const p1_s_opt = formatAnimNum(alloc, (1.0 - p) * 100.0);
        if (p1_s_opt == null) {
            buf.deinit();
            return null;
        }
        const p1_s = p1_s_opt.?;
        defer freeSlice(alloc, p1_s);
        * = buf.appendByte(' ') catch {};
        * = buf.appendSlice(p1_s) catch {};
        * = buf.appendByte('%') catch {};
    }
    * = buf.appendSlice(", ") catch {};
    * = buf.appendSlice(nb) catch {};
    if (@abs(p - 0.5) >= 1e-6) {
        const p2_s_opt = formatAnimNum(alloc, p * 100.0);
        if (p2_s_opt == null) {
            buf.deinit();
            return null;
        }
        const p2_s = p2_s_opt.?;
        defer freeSlice(alloc, p2_s);
        * = buf.appendByte(' ') catch {};
        * = buf.appendSlice(p2_s) catch {};
        * = buf.appendByte('%') catch {};
    }
    * = buf.appendByte(')') catch {};
    return buf.toOwnedSlice() catch null;
}

struct FontVarAxis {
    tag: [4]u8,
    val: f64,
}

fn parseFontVariationAxes(alloc: std.mem.Allocator, raw: []const u8): ManagedVec<FontVarAxis>? {
    const s = trimAscii(raw);
    if (s.len == 0 || eqlIgnoreCase(s, "normal")) return null;
    let parts = splitTopLevelCommas(alloc, s);
    defer parts.deinit();
    if (parts.items.len == 0) return null;
    let out = ManagedVec<FontVarAxis>.init(alloc);
    for (part of parts.items) {
        let toks = splitTopLevelSpaces(alloc, trimAscii(part));
        defer toks.deinit();
        if (toks.items.len != 2) {
            out.deinit();
            return null;
        }
        const t = toks.items[0];
        if (t.len != 6 || (t[0] != '\'' && t[0] != '"') || t[5] != t[0]) {
            out.deinit();
            return null;
        }
        const v_opt = parseF64(toks.items[1]);
        if (v_opt == null) {
            out.deinit();
            return null;
        }
        let axis = FontVarAxis{ tag: [0, 0, 0, 0], val: v_opt.? };
        axis.tag[0] = t[1];
        axis.tag[1] = t[2];
        axis.tag[2] = t[3];
        axis.tag[3] = t[4];
        out.push(axis) catch {
            out.deinit();
            return null;
        };
    }
    return out;
}

fn interpolateFontVariationSettings(alloc: std.mem.Allocator, from_val: []const u8, to_val: []const u8, p: f64): ([]u8)? {
    let a1 = parseFontVariationAxes(alloc, from_val) ?? return null;
    defer a1.deinit();
    let a2 = parseFontVariationAxes(alloc, to_val) ?? return null;
    defer a2.deinit();
    if (a1.items.len == 0 || a1.items.len != a2.items.len) return null;
    let buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < a1.items.len) : (i += 1) {
        let match_idx: usize? = null;
        let j: usize = 0;
        while (j < a2.items.len) : (j += 1) {
            if (std.mem.eql(u8, &a1.items[i].tag, &a2.items[j].tag)) {
                match_idx = j;
                break;
            }
        }
        if (match_idx == null) {
            buf.deinit();
            return null;
        }
        const v = a1.items[i].val + (a2.items[match_idx.?].val - a1.items[i].val) * p;
        const ns_opt = formatAnimNum(alloc, v);
        if (ns_opt == null) {
            buf.deinit();
            return null;
        }
        const ns = ns_opt.?;
        defer freeSlice(alloc, ns);
        if (i > 0) * = buf.appendSlice(", ") catch {};
        * = buf.appendByte('"') catch {};
        * = buf.appendSlice(&a1.items[i].tag) catch {};
        * = buf.appendSlice("\" ") catch {};
        * = buf.appendSlice(ns) catch {};
    }
    return buf.toOwnedSlice() catch null;
}

fn canonicalizeRegisteredTokenAlloc(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    ty: []const u8,
    raw: []const u8,
    fs_px: f64,
): ([]u8)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_canonicalizeRegisteredPropVal") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return null;

    const js_syn = newJsStr(ctx, ty);
    defer JS_FreeValue(ctx, js_syn);
    const js_raw = newJsStr(ctx, raw);
    defer JS_FreeValue(ctx, js_raw);
    const js_fs = jsFloat(fs_px);
    let args: [5]JSValue = [js_syn, js_raw, js_fs, jsUndefined(), jsUndefined()];
    const res = unsafe { JS_Call(ctx, fn_val, global, 5, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, res);
    if (res.tag != JS_TAG_STRING) return null;
    const out = jsValToDupeStr(ctx, res, alloc) ?? return null;
    if (out.len == 0) {
        freeSlice(alloc, out);
        return null;
    }
    return out;
}

fn interpolateCustomPropToken(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    ty: []const u8,
    from_val: []const u8,
    to_val: []const u8,
    p: f64,
    fs_px: f64,
): ([]u8)? {
    const a = trimAscii(from_val);
    const b = trimAscii(to_val);
    if (std.mem.eql(u8, ty, "<color>")) {
        if (p <= 1.0e-9 && startsWithIgnoreCase(a, "color(srgb ") && a.len >= 13 && a[a.len - 1] == ')' &&
            std.mem.indexOf(u8, a, "var(") == null &&
            std.mem.indexOf(u8, a, "from ") == null)
        {
            if (std.mem.indexOf(u8, a, "calc(") == null) {
                return dupeStr(alloc, a);
            }
            if (resolved := resolveAnimCalcInValue(ctx, alloc, a, fs_px)) {
                if (std.mem.indexOf(u8, resolved, "calc(") == null) {
                    return resolved;
                }
                freeSlice(alloc, resolved);
            }
        }
        if (p >= 1.0 - 1.0e-9 && startsWithIgnoreCase(b, "color(srgb ") && b.len >= 13 && b[b.len - 1] == ')' &&
            std.mem.indexOf(u8, b, "var(") == null &&
            std.mem.indexOf(u8, b, "from ") == null)
        {
            if (std.mem.indexOf(u8, b, "calc(") == null) {
                return dupeStr(alloc, b);
            }
            if (resolved := resolveAnimCalcInValue(ctx, alloc, b, fs_px)) {
                if (std.mem.indexOf(u8, resolved, "calc(") == null) {
                    return resolved;
                }
                freeSlice(alloc, resolved);
            }
        }
        return interpolateAnimValue(ctx, alloc, "color", a, b, p, fs_px);
    }
    if (std.mem.eql(u8, ty, "<transform-function>") || std.mem.eql(u8, ty, "<transform-list>")) {
        return interpolateAnimValue(ctx, alloc, "transform", a, b, p, fs_px);
    }
    let a_canon_opt: ([]u8)? = null;
    let b_canon_opt: ([]u8)? = null;
    defer {
        if (ac := a_canon_opt) freeSlice(alloc, ac);
        if (bc := b_canon_opt) freeSlice(alloc, bc);
    }
    if (std.mem.indexOfScalar(u8, a, '(') != null) {
        a_canon_opt = canonicalizeRegisteredTokenAlloc(ctx, alloc, ty, a, fs_px);
    }
    if (std.mem.indexOfScalar(u8, b, '(') != null) {
        b_canon_opt = canonicalizeRegisteredTokenAlloc(ctx, alloc, ty, b, fs_px);
    }
    let ca: []const u8 = a;
    if (ac := a_canon_opt) ca = ac;
    let cb: []const u8 = b;
    if (bc := b_canon_opt) cb = bc;
    if (std.mem.eql(u8, ty, "<number>") || std.mem.eql(u8, ty, "<integer>")) {
        if (n1 := parseF64(ca)) {
            if (n2 := parseF64(cb)) {
                const v = n1 + (n2 - n1) * p;
                if (std.mem.eql(u8, ty, "<integer>")) {
                    let iv: i64 = @intFromFloat(@floor(v + 0.5));
                    let buf: [64]u8 = [0; 64];
                    const s = std.fmt.bufPrint(&buf, "{d}", .{iv}) catch return null;
                    return dupeStr(alloc, s);
                }
                return formatAnimNum(alloc, v);
            }
        }
    }
    if (std.mem.eql(u8, ty, "<percentage>")) {
        if (p1 := parsePctOnly(ca)) {
            if (p2 := parsePctOnly(cb)) {
                const ns = formatAnimNum(alloc, p1 + (p2 - p1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "%");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<angle>")) {
        if (d1 := angleToDeg(ca)) {
            if (d2 := angleToDeg(cb)) {
                const ns = formatAnimNum(alloc, d1 + (d2 - d1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "deg");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<time>")) {
        if (t1 := timeToSec(ca)) {
            if (t2 := timeToSec(cb)) {
                const ns = formatAnimNum(alloc, t1 + (t2 - t1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "s");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<resolution>")) {
        if (r1 := resToDppx(ca)) {
            if (r2 := resToDppx(cb)) {
                const ns = formatAnimNum(alloc, r1 + (r2 - r1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "dppx");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<length>") || std.mem.eql(u8, ty, "<length-percentage>")) {
        if (p1 := parsePctOnly(ca)) {
            if (p2 := parsePctOnly(cb)) {
                const ns = formatAnimNum(alloc, p1 + (p2 - p1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "%");
            }
        }
        if (l1 := lengthToPx(ca, fs_px)) {
            if (l2 := lengthToPx(cb, fs_px)) {
                const ns = formatAnimNum(alloc, l1 + (l2 - l1) * p) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "px");
            }
        }
        let t_a = linearTermsEmpty();
        let t_b = linearTermsEmpty();
        if (parseLinearLengthTerms(ca, "--x", &t_a) && parseLinearLengthTerms(cb, "--x", &t_b)) {
            let mixed = linearTermsEmpty();
            let i: usize = 0;
            while (i < t_a.len) : (i += 1) {
                const u = t_a.items[i].unit[0..@as(usize, t_a.items[i].unit_len)];
                const v = t_a.items[i].val * (1.0 - p) + linearTermsGet(&t_b, u) * p;
                if (@abs(v) > 1e-9 || (t_a.len == 1 && t_b.len <= 1)) linearTermsAdd(&mixed, u, v);
            }
            i = 0;
            while (i < t_b.len) : (i += 1) {
                const u = t_b.items[i].unit[0..@as(usize, t_b.items[i].unit_len)];
                if (!linearTermsHas(&t_a, u)) {
                    const v = t_b.items[i].val * p;
                    if (@abs(v) > 1e-9) linearTermsAdd(&mixed, u, v);
                }
            }
            if (mixed.len == 0) linearTermsAdd(&mixed, "px", 0.0);
            return formatLinearLengthTerms(alloc, &mixed, false, true);
        }
    }
    return dupeStr(alloc, if (p < 0.5) ca else cb);
}

fn normTfName(alloc: std.mem.Allocator, name: []const u8): ([]u8)? {
    if (eqlIgnoreCase(name, "translatex")) return dupeStr(alloc, "translateX");
    if (eqlIgnoreCase(name, "translatey")) return dupeStr(alloc, "translateY");
    if (eqlIgnoreCase(name, "translatez")) return dupeStr(alloc, "translateZ");
    if (eqlIgnoreCase(name, "scalex")) return dupeStr(alloc, "scaleX");
    if (eqlIgnoreCase(name, "scaley")) return dupeStr(alloc, "scaleY");
    if (eqlIgnoreCase(name, "scalez")) return dupeStr(alloc, "scaleZ");
    if (eqlIgnoreCase(name, "rotatex")) return dupeStr(alloc, "rotateX");
    if (eqlIgnoreCase(name, "rotatey")) return dupeStr(alloc, "rotateY");
    if (eqlIgnoreCase(name, "rotatez")) return dupeStr(alloc, "rotateZ");
    if (eqlIgnoreCase(name, "skewx")) return dupeStr(alloc, "skewX");
    if (eqlIgnoreCase(name, "skewy")) return dupeStr(alloc, "skewY");
    return asciiLowerAlloc(alloc, name);
}

struct TfItem {
    fn_name: []u8,
    args: ManagedVec<[]u8>,
}

fn freeTfList(alloc: std.mem.Allocator, list: *ManagedVec<TfItem>) {
    for (*it of list.items) {
        freeSlice(alloc, it.fn_name);
        for (a of it.args.items) freeSlice(alloc, a);
        it.args.deinit();
    }
    list.deinit();
}

fn parseTfList(alloc: std.mem.Allocator, s: []const u8): ManagedVec<TfItem> {
    let out = ManagedVec<TfItem>.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && isAsciiSpace(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        const name_start = i;
        while (i < s.len && ((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_' || s[i] == '-')) : (i += 1) {}
        const raw_name = s[name_start..i];
        while (i < s.len && isAsciiSpace(s[i])) : (i += 1) {}
        if (i >= s.len || s[i] != '(' || raw_name.len == 0) {
            i += 1;
            continue;
        }
        i += 1; // skip '('
        const args_start = i;
        while (i < s.len && s[i] != ')') : (i += 1) {}
        if (i >= s.len) break;
        const args_body = s[args_start..i];
        i += 1; // skip ')'

        const norm_name = normTfName(alloc, raw_name) ?? continue;
        let args = ManagedVec<[]u8>.init(alloc);
        let raw_args = splitTopLevelCommas(alloc, args_body);
        defer raw_args.deinit();
        for (ra of raw_args.items) {
            if (d := dupeStr(alloc, ra)) {
                * = args.push(d) catch freeSlice(alloc, d);
            }
        }
        * = out.push(TfItem{ fn_name: norm_name, args: args }) catch {};
    }
    return out;
}

fn interpolateTransformLists(alloc: std.mem.Allocator, f1: []const u8, f2: []const u8, p: f64): ([]u8)? {
    let list1 = parseTfList(alloc, f1);
    defer freeTfList(alloc, &list1);
    let list2 = parseTfList(alloc, f2);
    defer freeTfList(alloc, &list2);

    if (list1.items.len == 0 || list2.items.len == 0) return null;

    if (list1.items.len != list2.items.len) {
        if (list1.items.len < list2.items.len) {
            let is_match = true;
            let k: usize = 0;
            while (k < list1.items.len) : (k += 1) {
                if (!std.mem.eql(u8, list1.items[k].fn_name, list2.items[k].fn_name) || list1.items[k].args.items.len != list2.items[k].args.items.len) {
                    is_match = false;
                    break;
                }
            }
            if (is_match) {
                while (k < list2.items.len) : (k += 1) {
                    const src = &list2.items[k];
                    const fn_copy = dupeStr(alloc, src.fn_name) ?? return null;
                    let id_args = ManagedVec<[]u8>.init(alloc);
                    const is_scale = std.mem.eql(u8, src.fn_name, "scale") || std.mem.eql(u8, src.fn_name, "scaleX") || std.mem.eql(u8, src.fn_name, "scaleY") || std.mem.eql(u8, src.fn_name, "scaleZ") || std.mem.eql(u8, src.fn_name, "scale3d");
                    for (sa of src.args.items) {
                        if (is_scale) {
                            * = id_args.push(dupeStr(alloc, "1") ?? emptyMutU8()) catch {};
                        } else {
                            let nv: f64 = 0.0;
                            let u: []const u8 = "";
                            let c: usize = 0;
                            if (parseNumberUnitPrefix(sa, &nv, &u, &c)) {
                                * = id_args.push(appendSuffix(alloc, "0", u) ?? emptyMutU8()) catch {};
                            } else {
                                * = id_args.push(dupeStr(alloc, "0") ?? emptyMutU8()) catch {};
                            }
                        }
                    }
                    * = list1.push(TfItem{ fn_name: fn_copy, args: id_args }) catch {};
                }
            }
        } else {
            let is_match = true;
            let k: usize = 0;
            while (k < list2.items.len) : (k += 1) {
                if (!std.mem.eql(u8, list2.items[k].fn_name, list1.items[k].fn_name) || list2.items[k].args.items.len != list1.items[k].args.items.len) {
                    is_match = false;
                    break;
                }
            }
            if (is_match) {
                while (k < list1.items.len) : (k += 1) {
                    const src = &list1.items[k];
                    const fn_copy = dupeStr(alloc, src.fn_name) ?? return null;
                    let id_args = ManagedVec<[]u8>.init(alloc);
                    const is_scale = std.mem.eql(u8, src.fn_name, "scale") || std.mem.eql(u8, src.fn_name, "scaleX") || std.mem.eql(u8, src.fn_name, "scaleY") || std.mem.eql(u8, src.fn_name, "scaleZ") || std.mem.eql(u8, src.fn_name, "scale3d");
                    for (sa of src.args.items) {
                        if (is_scale) {
                            * = id_args.push(dupeStr(alloc, "1") ?? emptyMutU8()) catch {};
                        } else {
                            let nv: f64 = 0.0;
                            let u: []const u8 = "";
                            let c: usize = 0;
                            if (parseNumberUnitPrefix(sa, &nv, &u, &c)) {
                                * = id_args.push(appendSuffix(alloc, "0", u) ?? emptyMutU8()) catch {};
                            } else {
                                * = id_args.push(dupeStr(alloc, "0") ?? emptyMutU8()) catch {};
                            }
                        }
                    }
                    * = list2.push(TfItem{ fn_name: fn_copy, args: id_args }) catch {};
                }
            }
        }
    }

    if (list1.items.len != list2.items.len) return null;

    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < list1.items.len) : (i += 1) {
        if (!std.mem.eql(u8, list1.items[i].fn_name, list2.items[i].fn_name) || list1.items[i].args.items.len != list2.items[i].args.items.len) {
            out.deinit();
            return null;
        }
        if (i > 0) {
            out.appendByte(' ') catch {
                out.deinit();
                return null;
            };
        }
        out.appendSlice(list1.items[i].fn_name) catch {
            out.deinit();
            return null;
        };
        out.appendByte('(') catch {
            out.deinit();
            return null;
        };
        let j: usize = 0;
        while (j < list1.items[i].args.items.len) : (j += 1) {
            if (j > 0) {
                out.appendSlice(", ") catch {
                    out.deinit();
                    return null;
                };
            }
            let v1: f64 = 0.0;
            let unit1: []const u8 = "";
            let c1: usize = 0;
            let v2: f64 = 0.0;
            let unit2: []const u8 = "";
            let c2: usize = 0;
            const a1 = list1.items[i].args.items[j];
            const a2 = list2.items[i].args.items[j];
            if (!parseNumberUnitPrefix(a1, &v1, &unit1, &c1) || c1 != a1.len || !parseNumberUnitPrefix(a2, &v2, &unit2, &c2) || c2 != a2.len) {
                out.deinit();
                return null;
            }
            const unit = if (unit1.len > 0) unit1 else unit2;
            const iv = v1 + (v2 - v1) * p;
            const ns = formatAnimNum(alloc, iv) ?? emptyMutU8();
            if (ns.len == 0) {
                out.deinit();
                return null;
            }
            defer freeSlice(alloc, ns);
            out.appendSlice(ns) catch {
                out.deinit();
                return null;
            };
            out.appendSlice(unit) catch {
                out.deinit();
                return null;
            };
        }
        out.appendByte(')') catch {
            out.deinit();
            return null;
        };
    }
    return out.toOwnedSlice() catch {
        out.deinit();
        return null;
    };
}

fn formatRgbaString(alloc: std.mem.Allocator, r_f: f64, g_f: f64, b_f: f64, a_f: f64): ([]u8)? {
    const r: i64 = @intFromFloat(@round(r_f));
    const g: i64 = @intFromFloat(@round(g_f));
    const b: i64 = @intFromFloat(@round(b_f));
    let buf: [128]u8 = [0; 128];
    if (a_f >= 1.0 - 1e-6) {
        const s = std.fmt.bufPrint(&buf, "rgb({d}, {d}, {d})", .{ r, g, b }) catch return null;
        return dupeStr(alloc, s);
    }
    const a_scaled = @round(a_f * 1000.0) / 1000.0;
    const s_raw = std.fmt.bufPrint(&buf, "rgba({d}, {d}, {d}, {d:.3})", .{ r, g, b, a_scaled }) catch return null;
    // Strip trailing zeros inside rgba(..., X.XXX)
    if (std.mem.lastIndexOfScalar(u8, s_raw, ',') != null) {
        let end = s_raw.len - 1; // before ')'
        if (std.mem.indexOfScalar(u8, s_raw, '.') != null) {
            while (end > 0 && s_raw[end - 1] == '0') : (end -= 1) {}
            if (end > 0 && s_raw[end - 1] == '.') end -= 1;
        }
        let out = unsafe { alloc.alloc(u8, end + 1) } catch return null;
        @memcpy(out[0..end], s_raw[0..end]);
        out[end] = ')';
        return out;
    }
    return dupeStr(alloc, s_raw);
}

fn isAlphaOrSlashTok(s: []const u8): bool {
    if (s.len == 0) return false;
    for (ch of s) {
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '/')) return false;
    }
    return true;
}

fn splitSingleFnCall(s: []const u8, name_out: *[]const u8, body_out: *[]const u8): bool {
    const t = trimAscii(s);
    if (t.len < 3 || t[t.len - 1] != ')') return false;
    const lp = std.mem.indexOfScalar(u8, t, '(') ?? return false;
    if (lp == 0) return false;
    let i: usize = 0;
    while (i < lp) : (i += 1) {
        const ch = t[i];
        if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-')) return false;
    }
    const body = t[lp + 1 .. t.len - 1];
    let depth: usize = 0;
    let bi: usize = 0;
    while (bi < body.len) : (bi += 1) {
        if (body[bi] == '(') {
            depth += 1;
        } else if (body[bi] == ')') {
            if (depth == 0) return false;
            depth -= 1;
        }
    }
    if (depth != 0) return false;
    name_out.* = t[0..lp];
    body_out.* = body;
    return true;
}

fn isClipGeometryBox(s: []const u8): bool {
    return eqlIgnoreCase(s, "margin-box") ||
        eqlIgnoreCase(s, "padding-box") ||
        eqlIgnoreCase(s, "content-box") ||
        eqlIgnoreCase(s, "border-box") ||
        eqlIgnoreCase(s, "fill-box") ||
        eqlIgnoreCase(s, "stroke-box") ||
        eqlIgnoreCase(s, "view-box");
}

fn splitTrailingGeometryBox(s: []const u8, shape_out: *[]const u8, box_out: *[]const u8) {
    const t = trimAscii(s);
    let last_sp: usize = t.len;
    let i: usize = t.len;
    while (i > 0) {
        i -= 1;
        if (isAsciiSpace(t[i])) {
            last_sp = i;
            break;
        }
    }
    if (last_sp < t.len) {
        const tail = t[last_sp + 1 .. t.len];
        if (isClipGeometryBox(tail)) {
            const head = trimAscii(t[0..last_sp]);
            if (head.len > 0 && head[head.len - 1] == ')') {
                shape_out.* = head;
                box_out.* = tail;
                return;
            }
        }
    }
    shape_out.* = t;
    box_out.* = "";
}

@tls let g_anim_allow_size_kw: bool = false;

const AnimCsVal = struct {
    ok: bool,
    basis: []const u8,
    has_pct: bool,
    pct: f64,
    has_px: bool,
    px: f64,
    has_size: bool,
    size_coeff: f64,
    is_num: bool,
    num: f64,
};

fn animCsFail(): AnimCsVal {
    return AnimCsVal{ ok: false, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
}

fn isAnimSizingProp(k: []const u8): bool {
    return std.mem.eql(u8, k, "width") || std.mem.eql(u8, k, "height") ||
        std.mem.eql(u8, k, "min-width") || std.mem.eql(u8, k, "min-height") ||
        std.mem.eql(u8, k, "max-width") || std.mem.eql(u8, k, "max-height") ||
        std.mem.eql(u8, k, "block-size") || std.mem.eql(u8, k, "inline-size") ||
        std.mem.eql(u8, k, "min-block-size") || std.mem.eql(u8, k, "min-inline-size") ||
        std.mem.eql(u8, k, "max-block-size") || std.mem.eql(u8, k, "max-inline-size") ||
        std.mem.eql(u8, k, "flex-basis");
}

fn getSizingUnderlyingFallback(ctx: *JSContext, alloc: std.mem.Allocator, style_map: JSValue, prop: []const u8): ([]u8)? {
    if (!isAnimSizingProp(prop)) return null;
    let is_vert = false;
    if (wm := mapGetStr(ctx, alloc, style_map, "writing-mode")) {
        defer freeSlice(alloc, wm);
        const wmt = trimAscii(wm);
        is_vert = startsWithIgnoreCase(wmt, "vertical-") || startsWithIgnoreCase(wmt, "sideways-");
    }
    let phys: ([]const u8)? = null;
    if (std.mem.eql(u8, prop, "block-size")) phys = if (is_vert) "width" else "height"
    else if (std.mem.eql(u8, prop, "inline-size")) phys = if (is_vert) "height" else "width"
    else if (std.mem.eql(u8, prop, "min-block-size")) phys = if (is_vert) "min-width" else "min-height"
    else if (std.mem.eql(u8, prop, "max-block-size")) phys = if (is_vert) "max-width" else "max-height"
    else if (std.mem.eql(u8, prop, "min-inline-size")) phys = if (is_vert) "min-height" else "min-width"
    else if (std.mem.eql(u8, prop, "max-inline-size")) phys = if (is_vert) "max-height" else "max-width";
    if (pk := phys) {
        if (pv := mapGetStr(ctx, alloc, style_map, pk)) {
            return pv;
        }
    }
    return dupeStr(alloc, if (std.mem.startsWith(u8, prop, "max-")) "none" else "auto");
}

fn isMinSizingProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "min-width") ||
        std.mem.eql(u8, prop, "min-height") ||
        std.mem.eql(u8, prop, "min-block-size") ||
        std.mem.eql(u8, prop, "min-inline-size");
}

fn getRawComputedMapReadonly(ctx: *JSContext, el: JSValue, pseudo_s: []const u8): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const fn_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_collectRawComputedMapReadonly") };
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    const jp = newJsStr(ctx, pseudo_s);
    defer JS_FreeValue(ctx, jp);
    let args: [2]JSValue = [el, jp];
    const res = unsafe { JS_Call(ctx, fn_val, global, 2, @ptrCast(&args[0])) };
    if (jsIsException(res)) {
        clearPendingException(ctx);
        return jsNull();
    }
    if (res.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, res);
        return jsNull();
    }
    return res;
}

fn isRawMinSizingTokenAuto(ctx: *JSContext, alloc: std.mem.Allocator, raw_val: []const u8, style_map: JSValue, raw_map: JSValue): bool {
    const tr = trimAscii(raw_val);
    if (tr.len == 0 || eqlIgnoreCase(tr, "auto") || eqlIgnoreCase(tr, "initial") || eqlIgnoreCase(tr, "unset")) {
        return true;
    }
    if (std.mem.indexOf(u8, tr, "var(") != null) {
        if (res_v := resolveVarString(ctx, alloc, tr, style_map, raw_map, 0)) {
            defer freeSlice(alloc, res_v);
            const rt = trimAscii(res_v);
            if (rt.len == 0 || eqlIgnoreCase(rt, "auto") || eqlIgnoreCase(rt, "initial") || eqlIgnoreCase(rt, "unset")) {
                return true;
            }
        }
    }
    return false;
}

fn isRawMinSizingAuto(ctx: *JSContext, alloc: std.mem.Allocator, raw_map: JSValue, style_map: JSValue, prop: []const u8): bool {
    if (raw_map.tag != JS_TAG_OBJECT) return false;
    let is_vert = false;
    if (wm := mapGetStr(ctx, alloc, style_map, "writing-mode")) {
        defer freeSlice(alloc, wm);
        const wmt = trimAscii(wm);
        is_vert = startsWithIgnoreCase(wmt, "vertical-") || startsWithIgnoreCase(wmt, "sideways-");
    }
    let counterpart: []const u8 = "";
    if (std.mem.eql(u8, prop, "min-width")) counterpart = if (is_vert) "min-block-size" else "min-inline-size"
    else if (std.mem.eql(u8, prop, "min-height")) counterpart = if (is_vert) "min-inline-size" else "min-block-size"
    else if (std.mem.eql(u8, prop, "min-block-size")) counterpart = if (is_vert) "min-width" else "min-height"
    else if (std.mem.eql(u8, prop, "min-inline-size")) counterpart = if (is_vert) "min-height" else "min-width";

    if (rv := mapGetStr(ctx, alloc, raw_map, prop)) {
        defer freeSlice(alloc, rv);
        return isRawMinSizingTokenAuto(ctx, alloc, rv, style_map, raw_map);
    }
    if (counterpart.len > 0) {
        if (cv := mapGetStr(ctx, alloc, raw_map, counterpart)) {
            defer freeSlice(alloc, cv);
            return isRawMinSizingTokenAuto(ctx, alloc, cv, style_map, raw_map);
        }
    }
    return true;
}

fn restoreAutoMinSizingInSnapshotWithRawMap(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, pseudo_s: []const u8, snapshot: JSValue, provided_raw_map: JSValue) {
    const min_props: [4][]const u8 = ["min-width", "min-height", "min-block-size", "min-inline-size"];
    let any_zero = false;
    for (mp of min_props) {
        if (v := mapGetStr(ctx, alloc, snapshot, mp)) {
            const is_z = eqlIgnoreCase(trimAscii(v), "0px");
            freeSlice(alloc, v);
            if (is_z) {
                any_zero = true;
                break;
            }
        }
    }
    if (!any_zero) return;

    let owned_raw_map = false;
    let raw_map = provided_raw_map;
    if (raw_map.tag != JS_TAG_OBJECT) {
        raw_map = getRawComputedMapReadonly(ctx, el, pseudo_s);
        if (raw_map.tag != JS_TAG_OBJECT) return;
        owned_raw_map = true;
    }
    defer if (owned_raw_map) JS_FreeValue(ctx, raw_map);

    for (mp of min_props) {
        if (v := mapGetStr(ctx, alloc, snapshot, mp)) {
            const is_z = eqlIgnoreCase(trimAscii(v), "0px");
            freeSlice(alloc, v);
            if (is_z && isRawMinSizingAuto(ctx, alloc, raw_map, snapshot, mp)) {
                mapSetStr(ctx, snapshot, mp, "auto");
            }
        }
    }
}

fn restoreAutoMinSizingInSnapshot(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, pseudo_s: []const u8, snapshot: JSValue) {
    restoreAutoMinSizingInSnapshotWithRawMap(ctx, alloc, el, pseudo_s, snapshot, jsNull());
}

fn sizingLogicalPhysicalCounterpart(prop: []const u8, is_vert: bool): []const u8 {
    if (std.mem.eql(u8, prop, "width")) return if (is_vert) "block-size" else "inline-size";
    if (std.mem.eql(u8, prop, "height")) return if (is_vert) "inline-size" else "block-size";
    if (std.mem.eql(u8, prop, "min-width")) return if (is_vert) "min-block-size" else "min-inline-size";
    if (std.mem.eql(u8, prop, "min-height")) return if (is_vert) "min-inline-size" else "min-block-size";
    if (std.mem.eql(u8, prop, "max-width")) return if (is_vert) "max-block-size" else "max-inline-size";
    if (std.mem.eql(u8, prop, "max-height")) return if (is_vert) "max-inline-size" else "max-block-size";
    if (std.mem.eql(u8, prop, "block-size")) return if (is_vert) "width" else "height";
    if (std.mem.eql(u8, prop, "inline-size")) return if (is_vert) "height" else "width";
    if (std.mem.eql(u8, prop, "min-block-size")) return if (is_vert) "min-width" else "min-height";
    if (std.mem.eql(u8, prop, "min-inline-size")) return if (is_vert) "min-height" else "min-width";
    if (std.mem.eql(u8, prop, "max-block-size")) return if (is_vert) "max-width" else "max-height";
    if (std.mem.eql(u8, prop, "max-inline-size")) return if (is_vert) "max-height" else "max-width";
    return "";
}

fn restorePreUsedCalcSizeInSnapshotWithRawMap(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, pseudo_s: []const u8, snapshot: JSValue, provided_raw_map: JSValue) {
    let owned_raw_map = false;
    let raw_map = provided_raw_map;
    if (raw_map.tag != JS_TAG_OBJECT) {
        raw_map = getRawComputedMapReadonly(ctx, el, pseudo_s);
        if (raw_map.tag != JS_TAG_OBJECT) return;
        owned_raw_map = true;
    }
    defer if (owned_raw_map) JS_FreeValue(ctx, raw_map);

    let is_vert = false;
    if (wm := mapGetStr(ctx, alloc, snapshot, "writing-mode")) {
        defer freeSlice(alloc, wm);
        const wmt = trimAscii(wm);
        is_vert = startsWithIgnoreCase(wmt, "vertical-") || startsWithIgnoreCase(wmt, "sideways-");
    }

    const sizing_props: [13][]const u8 = [
        "width", "height", "min-width", "min-height", "max-width", "max-height",
        "inline-size", "block-size", "min-inline-size", "min-block-size",
        "max-inline-size", "max-block-size", "flex-basis",
    ];
    for (sp of sizing_props) {
        const default_kw = if (std.mem.startsWith(u8, sp, "max-")) "none" else "auto";
        if (rv := mapGetStr(ctx, alloc, raw_map, sp)) {
            defer freeSlice(alloc, rv);
            const rt = trimAscii(rv);
            if (startsWithIgnoreCase(rt, "calc-size(") || isAnimIntrinsicKw(rt)) {
                mapSetStr(ctx, snapshot, sp, rt);
            } else if (eqlIgnoreCase(rt, "initial") || eqlIgnoreCase(rt, "unset")) {
                mapSetStr(ctx, snapshot, sp, default_kw);
            }
        } else {
            if (sv := mapGetStr(ctx, alloc, snapshot, sp)) {
                freeSlice(alloc, sv);
                let has_cp_val = false;
                const cp_prop = sizingLogicalPhysicalCounterpart(sp, is_vert);
                if (cp_prop.len > 0) {
                    if (cv := mapGetStr(ctx, alloc, raw_map, cp_prop)) {
                        defer freeSlice(alloc, cv);
                        const ct = trimAscii(cv);
                        if (!eqlIgnoreCase(ct, "initial") && !eqlIgnoreCase(ct, "unset")) {
                            has_cp_val = true;
                        }
                    }
                }
                if (!has_cp_val) {
                    mapSetStr(ctx, snapshot, sp, default_kw);
                }
            }
        }
    }
}

fn isAnimIntrinsicKw(s: []const u8): bool {
    return eqlIgnoreCase(s, "auto") || eqlIgnoreCase(s, "min-content") ||
        eqlIgnoreCase(s, "max-content") || eqlIgnoreCase(s, "fit-content") ||
        eqlIgnoreCase(s, "stretch") || eqlIgnoreCase(s, "contain") ||
        eqlIgnoreCase(s, "content");
}

fn animCsParseAdd(s_raw: []const u8): AnimCsVal {
    const s = trimAscii(s_raw);
    if (s.len == 0) return animCsFail();
    let depth: i32 = 0;
    let last_op_idx: usize? = null;
    let last_op_ch: u8 = '+';
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') depth += 1
        else if (c == ')' && depth > 0) depth -= 1
        else if (depth == 0 && (c == '+' || c == '-') && i > 0) {
            let p = i;
            while (p > 0 && (s[p - 1] == ' ' || s[p - 1] == '\t')) : (p -= 1) {}
            if (p > 0) {
                const prev = s[p - 1];
                if (prev != '(' && prev != '+' && prev != '-' && prev != '*' && prev != '/' && prev != 'e' && prev != 'E') {
                    last_op_idx = i;
                    last_op_ch = c;
                }
            }
        }
    }
    if (oi := last_op_idx) {
        let lhs = animCsParseAdd(s[0..oi]);
        let rhs = animCsParseMul(s[(oi + 1)..]);
        if (!lhs.ok || !rhs.ok) return animCsFail();
        if (lhs.is_num != rhs.is_num) {
            if (lhs.is_num && lhs.num == 0.0) {
                lhs = AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: true, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
            } else if (rhs.is_num && rhs.num == 0.0) {
                rhs = AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: true, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
            } else {
                return animCsFail();
            }
        }
        const sign: f64 = if (last_op_ch == '-') -1.0 else 1.0;
        if (lhs.is_num) {
            return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num + sign * rhs.num };
        }
        return AnimCsVal{
            ok: true, basis: "",
            has_pct: lhs.has_pct || rhs.has_pct, pct: lhs.pct + sign * rhs.pct,
            has_px: lhs.has_px || rhs.has_px, px: lhs.px + sign * rhs.px,
            has_size: lhs.has_size || rhs.has_size, size_coeff: lhs.size_coeff + sign * rhs.size_coeff,
            is_num: false, num: 0.0,
        };
    }
    return animCsParseMul(s);
}

fn animCsParseMul(s_raw: []const u8): AnimCsVal {
    const s = trimAscii(s_raw);
    if (s.len == 0) return animCsFail();
    let depth: i32 = 0;
    let last_op_idx: usize? = null;
    let last_op_ch: u8 = '*';
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '(') depth += 1
        else if (c == ')' && depth > 0) depth -= 1
        else if (depth == 0 && (c == '*' || c == '/')) {
            last_op_idx = i;
            last_op_ch = c;
        }
    }
    if (oi := last_op_idx) {
        const lhs = animCsParseMul(s[0..oi]);
        const rhs = animCsParseAtom(s[(oi + 1)..]);
        if (!lhs.ok || !rhs.ok) return animCsFail();
        if (last_op_ch == '/') {
            if (!rhs.is_num || rhs.num == 0.0) return animCsFail();
            if (lhs.is_num) {
                return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num / rhs.num };
            }
            return AnimCsVal{
                ok: true, basis: "",
                has_pct: lhs.has_pct, pct: lhs.pct / rhs.num,
                has_px: lhs.has_px, px: lhs.px / rhs.num,
                has_size: lhs.has_size, size_coeff: lhs.size_coeff / rhs.num,
                is_num: false, num: 0.0,
            };
        } else {
            if (lhs.is_num && rhs.is_num) {
                return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: lhs.num * rhs.num };
            }
            if (lhs.is_num && !rhs.is_num) {
                return AnimCsVal{
                    ok: true, basis: "",
                    has_pct: rhs.has_pct, pct: rhs.pct * lhs.num,
                    has_px: rhs.has_px, px: rhs.px * lhs.num,
                    has_size: rhs.has_size, size_coeff: rhs.size_coeff * lhs.num,
                    is_num: false, num: 0.0,
                };
            }
            if (!lhs.is_num && rhs.is_num) {
                return AnimCsVal{
                    ok: true, basis: "",
                    has_pct: lhs.has_pct, pct: lhs.pct * rhs.num,
                    has_px: lhs.has_px, px: lhs.px * rhs.num,
                    has_size: lhs.has_size, size_coeff: lhs.size_coeff * rhs.num,
                    is_num: false, num: 0.0,
                };
            }
            return animCsFail();
        }
    }
    return animCsParseAtom(s);
}

fn animCsParseAtom(s_raw: []const u8): AnimCsVal {
    const s = trimAscii(s_raw);
    if (s.len == 0) return animCsFail();
    if (s.len >= 6 && startsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
        return animCsParseAdd(s[5 .. s.len - 1]);
    }
    if (s[0] == '(' && s[s.len - 1] == ')') {
        let d: i32 = 0;
        let wraps = true;
        let k: usize = 0;
        while (k < s.len) : (k += 1) {
            if (s[k] == '(') d += 1
            else if (s[k] == ')') {
                d -= 1;
                if (d == 0 && k + 1 < s.len) { wraps = false; break; }
            }
        }
        if (wraps && d == 0) return animCsParseAdd(s[1 .. s.len - 1]);
    }
    if (eqlIgnoreCase(s, "size")) {
        return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: 1.0, is_num: false, num: 0.0 };
    }
    if (s.len > 1 && s[0] == '-' && eqlIgnoreCase(s[1..], "size")) {
        return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: -1.0, is_num: false, num: 0.0 };
    }
    let end: usize = 0;
    if (end < s.len && (s[end] == '+' || s[end] == '-')) end += 1;
    let has_dig = false;
    while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) has_dig = true;
    if (end < s.len && s[end] == '.') {
        end += 1;
        while (end < s.len && s[end] >= '0' && s[end] <= '9') : (end += 1) has_dig = true;
    }
    if (!has_dig) return animCsFail();
    if (end < s.len && (s[end] == 'e' || s[end] == 'E')) {
        let e_end = end + 1;
        if (e_end < s.len && (s[e_end] == '+' || s[e_end] == '-')) e_end += 1;
        let ed = false;
        while (e_end < s.len && s[e_end] >= '0' && s[e_end] <= '9') : (e_end += 1) ed = true;
        if (ed) end = e_end;
    }
    const num = std.fmt.parseFloat(f64, s[0..end]) catch return animCsFail();
    const unit = s[end..];
    if (unit.len == 0) {
        return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: true, num: num };
    }
    if (std.mem.eql(u8, unit, "%")) {
        return AnimCsVal{ ok: true, basis: "", has_pct: true, pct: num, has_px: false, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    let px_mult: f64? = null;
    if (eqlIgnoreCase(unit, "px")) px_mult = 1.0
    else if (eqlIgnoreCase(unit, "in")) px_mult = 96.0
    else if (eqlIgnoreCase(unit, "cm")) px_mult = 96.0 / 2.54
    else if (eqlIgnoreCase(unit, "mm")) px_mult = 96.0 / 25.4
    else if (eqlIgnoreCase(unit, "q")) px_mult = 96.0 / 101.6
    else if (eqlIgnoreCase(unit, "pt")) px_mult = 96.0 / 72.0
    else if (eqlIgnoreCase(unit, "pc")) px_mult = 16.0;
    if (m := px_mult) {
        return AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: true, px: num * m, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    return animCsFail();
}

fn animParseCalcSizeVal(raw: []const u8, allow_kw: bool): AnimCsVal {
    const s = trimAscii(raw);
    if (s.len == 0 || eqlIgnoreCase(s, "none")) return animCsFail();
    if (startsWithIgnoreCase(s, "calc-size(") && s.len >= 12 && s[s.len - 1] == ')') {
        const inner = trimAscii(s[10 .. s.len - 1]);
        let pd: i32 = 0;
        let comma_idx: usize? = null;
        let i: usize = 0;
        while (i < inner.len) : (i += 1) {
            if (inner[i] == '(') pd += 1
            else if (inner[i] == ')' && pd > 0) pd -= 1
            else if (inner[i] == ',' && pd == 0) {
                comma_idx = i;
                break;
            }
        }
        const ci = comma_idx orelse return animCsFail();
        const basis = trimAscii(inner[0..ci]);
        const expr = trimAscii(inner[(ci + 1)..]);
        let ev = animCsParseAdd(expr);
        if (!ev.ok) return animCsFail();
        if (ev.is_num) {
            if (ev.num != 0.0) return animCsFail();
            ev = AnimCsVal{ ok: true, basis: "", has_pct: false, pct: 0.0, has_px: true, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
        }
        if (startsWithIgnoreCase(basis, "calc-size(")) {
            const bv = animParseCalcSizeVal(basis, true);
            if (!bv.ok) return animCsFail();
            return AnimCsVal{
                ok: true,
                basis: bv.basis,
                has_pct: ev.has_pct || (ev.has_size && bv.has_pct),
                pct: ev.pct + ev.size_coeff * bv.pct,
                has_px: ev.has_px || (ev.has_size && bv.has_px),
                px: ev.px + ev.size_coeff * bv.px,
                has_size: ev.has_size && bv.has_size,
                size_coeff: ev.size_coeff * bv.size_coeff,
                is_num: false,
                num: 0.0,
            };
        }
        let res = ev;
        res.basis = basis;
        return res;
    }
    if (isAnimIntrinsicKw(s)) {
        if (!allow_kw) return animCsFail();
        return AnimCsVal{ ok: true, basis: s, has_pct: false, pct: 0.0, has_px: false, px: 0.0, has_size: true, size_coeff: 1.0, is_num: false, num: 0.0 };
    }
    const lv = animCsParseAdd(s);
    if (lv.ok && !lv.is_num && !lv.has_size) {
        let res = lv;
        res.basis = "any";
        return res;
    }
    if (lv.ok && lv.is_num && lv.num == 0.0) {
        return AnimCsVal{ ok: true, basis: "any", has_pct: false, pct: 0.0, has_px: true, px: 0.0, has_size: false, size_coeff: 0.0, is_num: false, num: 0.0 };
    }
    return animCsFail();
}

fn animFormatCalcSize(alloc: std.mem.Allocator, basis: []const u8, has_pct: bool, pct: f64, has_px: bool, px: f64, has_size: bool, size_coeff: f64): ([]u8)? {
    let buf = OwnedBytes.init(alloc);
    * = buf.appendSlice("calc-size(") catch return null;
    * = buf.appendSlice(basis) catch return null;
    * = buf.appendSlice(", ") catch return null;
    const emit_size = has_size && @abs(size_coeff) >= 1e-9;
    const emit_pct = has_pct;
    const emit_px = has_px || (!emit_pct && !emit_size);
    let count: usize = 0;
    if (emit_pct) {
        const ns = formatAnimNum(alloc, @round(pct * 1000000.0) / 1000000.0) ?? return null;
        defer freeSlice(alloc, ns);
        * = buf.appendSlice(ns) catch return null;
        * = buf.appendByte('%') catch return null;
        count += 1;
    }
    if (emit_px) {
        if (count > 0) * = buf.appendSlice(" + ") catch return null;
        const ns = formatAnimNum(alloc, @round(px * 1000000.0) / 1000000.0) ?? return null;
        defer freeSlice(alloc, ns);
        * = buf.appendSlice(ns) catch return null;
        * = buf.appendSlice("px") catch return null;
        count += 1;
    }
    if (emit_size) {
        if (count > 0) * = buf.appendSlice(" + ") catch return null;
        const sc_r = @round(size_coeff * 1000000.0) / 1000000.0;
        if (@abs(sc_r - 1.0) < 1e-6) {
            * = buf.appendSlice("size") catch return null;
        } else {
            const ns = formatAnimNum(alloc, sc_r) ?? return null;
            defer freeSlice(alloc, ns);
            if (count > 0) {
                * = buf.appendByte('(') catch return null;
                * = buf.appendSlice(ns) catch return null;
                * = buf.appendSlice(" * size)") catch return null;
            } else {
                * = buf.appendSlice(ns) catch return null;
                * = buf.appendSlice(" * size") catch return null;
            }
        }
    }
    * = buf.appendByte(')') catch return null;
    return buf.toOwnedSlice() catch null;
}

fn animCanInterpolateSizing(a_raw: []const u8, b_raw: []const u8, allow_kw: bool): bool {
    const a = trimAscii(a_raw);
    const b = trimAscii(b_raw);
    if (eqlIgnoreCase(a, "none") || eqlIgnoreCase(b, "none")) return false;
    const a_cs = startsWithIgnoreCase(a, "calc-size(");
    const b_cs = startsWithIgnoreCase(b, "calc-size(");
    const a_kw = isAnimIntrinsicKw(a);
    const b_kw = isAnimIntrinsicKw(b);
    if (!a_cs && !b_cs && !a_kw && !b_kw) return true;
    return canInterpolateCalcSize(std.heap.c_allocator, a, b, allow_kw);
}

fn interpolateAnimValue(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    prop: []const u8,
    from_val_raw: []const u8,
    to_val_raw: []const u8,
    p: f64,
    fs_px: f64,
): ([]u8)? {
    if (std.mem.startsWith(u8, prop, "--")) {
        if (reg_info := getRegisteredAnimProp(ctx, alloc, prop)) {
            let info = reg_info;
            defer freeRegisteredPropInfo(alloc, &info);
            const syn = trimAscii(info.syntax);
            if (syn.len > 0 && !std.mem.eql(u8, syn, "*")) {
                if (syn[syn.len - 1] == '#') {
                    const base_ty = trimAscii(syn[0 .. syn.len - 1]);
                    let a_list = splitTopLevelCommas(alloc, from_val_raw);
                    defer a_list.deinit();
                    let b_list = splitTopLevelCommas(alloc, to_val_raw);
                    defer b_list.deinit();
                    if (a_list.items.len == b_list.items.len && a_list.items.len > 0) {
                        let buf = OwnedBytes.init(alloc);
                        let idx: usize = 0;
                        while (idx < a_list.items.len) : (idx += 1) {
                            if (idx > 0) * = buf.appendSlice(", ") catch {};
                            const tok = interpolateCustomPropToken(ctx, alloc, base_ty, a_list.items[idx], b_list.items[idx], p, fs_px) ?? continue;
                            defer freeSlice(alloc, tok);
                            * = buf.appendSlice(tok) catch {};
                        }
                        return buf.toOwnedSlice() catch null;
                    }
                } else if (syn[syn.len - 1] == '+') {
                    const base_ty = trimAscii(syn[0 .. syn.len - 1]);
                    let a_list = splitTopLevelSpaces(alloc, trimAscii(from_val_raw));
                    defer a_list.deinit();
                    let b_list = splitTopLevelSpaces(alloc, trimAscii(to_val_raw));
                    defer b_list.deinit();
                    if (a_list.items.len == b_list.items.len && a_list.items.len > 0) {
                        let buf = OwnedBytes.init(alloc);
                        let idx: usize = 0;
                        while (idx < a_list.items.len) : (idx += 1) {
                            if (idx > 0) * = buf.appendByte(' ') catch {};
                            const tok = interpolateCustomPropToken(ctx, alloc, base_ty, a_list.items[idx], b_list.items[idx], p, fs_px) ?? continue;
                            defer freeSlice(alloc, tok);
                            * = buf.appendSlice(tok) catch {};
                        }
                        return buf.toOwnedSlice() catch null;
                    }
                } else {
                    return interpolateCustomPropToken(ctx, alloc, syn, from_val_raw, to_val_raw, p, fs_px);
                }
            }
        }
        return dupeStr(alloc, if (p < 0.5) from_val_raw else to_val_raw);
    }

    const k = asciiLowerAlloc(alloc, prop) ?? return dupeStr(alloc, if (p < 0.5) from_val_raw else to_val_raw);
    defer freeSlice(alloc, k);

    const from_resolved = resolveAnimCalcInValue(ctx, alloc, from_val_raw, fs_px);
    defer if (s := from_resolved) freeSlice(alloc, s);
    const to_resolved = resolveAnimCalcInValue(ctx, alloc, to_val_raw, fs_px);
    defer if (s := to_resolved) freeSlice(alloc, s);
    const from_val: []const u8 = from_resolved ?? from_val_raw;
    const to_val: []const u8 = to_resolved ?? to_val_raw;

    if (std.mem.eql(u8, k, "font-palette")) {
        if (fp_out := interpolateFontPalette(alloc, from_val, to_val, p)) {
            return fp_out;
        }
    }

    if (std.mem.eql(u8, k, "font-variation-settings")) {
        if (fvs_out := interpolateFontVariationSettings(alloc, from_val, to_val, p)) {
            return fvs_out;
        }
    }

    if (isAnimSizingProp(k)) {
        const ft = trimAscii(from_val);
        const tt = trimAscii(to_val);
        const f_cs = startsWithIgnoreCase(ft, "calc-size(");
        const t_cs = startsWithIgnoreCase(tt, "calc-size(");
        const f_kw = isAnimIntrinsicKw(ft);
        const t_kw = isAnimIntrinsicKw(tt);
        if (f_cs || t_cs || (g_anim_allow_size_kw && (f_kw || t_kw))) {
            const res = interpolateCalcSize(alloc, ft, tt, p, CssMathInterpOptions{
                allow_keywords: g_anim_allow_size_kw,
                font_size_px: fs_px,
            }) catch return dupeStr(alloc, if (p < 0.5) from_val else to_val);
            if (!res.discrete) {
                return dupeStr(alloc, res.serialized.asSlice());
            }
            return dupeStr(alloc, if (p < 0.5) from_val else to_val);
        }
    }

    if (std.mem.eql(u8, k, "color") || std.mem.endsWith(u8, k, "color")) {
        let c1: [4]f64 = [0.0; 4];
        let c2: [4]f64 = [0.0; 4];
        if (parseAnimColor(ctx, from_val, &c1) && parseAnimColor(ctx, to_val, &c2)) {
            const r = c1[0] + (c2[0] - c1[0]) * p;
            const g = c1[1] + (c2[1] - c1[1]) * p;
            const b = c1[2] + (c2[2] - c1[2]) * p;
            const a = c1[3] + (c2[3] - c1[3]) * p;
            return formatRgbaString(alloc, r, g, b, a);
        }
    }

    if (std.mem.eql(u8, k, "font-stretch") || std.mem.eql(u8, k, "font-width")) {
        const p1 = fontStretchToPct(from_val);
        const p2 = fontStretchToPct(to_val);
        if (p1 != null && p2 != null) {
            const v = p1.? + (p2.? - p1.?) * p;
            const rounded = @round(v * 1000.0) / 1000.0;
            const ns = formatAnimNum(alloc, rounded) ?? return null;
            defer freeSlice(alloc, ns);
            return appendSuffix(alloc, ns, "%");
        }
    }

    if (std.mem.eql(u8, k, "font-style")) {
        const a1 = fontStyleToObliqueDeg(from_val);
        const a2 = fontStyleToObliqueDeg(to_val);
        if (a1 != null && a2 != null) {
            const a = @round((a1.? + (a2.? - a1.?) * p) * 1000.0) / 1000.0;
            if (@abs(a) < 1e-6) return dupeStr(alloc, "normal");
            const ns = formatAnimNum(alloc, a) ?? return null;
            defer freeSlice(alloc, ns);
            let buf = OwnedBytes.init(alloc);
            * = buf.appendSlice("oblique ") catch {};
            * = buf.appendSlice(ns) catch {};
            * = buf.appendSlice("deg") catch {};
            return buf.toOwnedSlice() catch null;
        }
    }

    if (isMaskBorderQuadProp(k)) {
        let q1: [4][]const u8 = ["", "", "", ""];
        let q2: [4][]const u8 = ["", "", "", ""];
        let fill1 = false;
        let fill2 = false;
        if (parseMaskBorderQuad(alloc, k, from_val, &q1, &fill1) &&
            parseMaskBorderQuad(alloc, k, to_val, &q2, &fill2) &&
            fill1 == fill2) {
            let owned: [4][]u8 = ["", "", "", ""];
            let out_q: [4][]const u8 = ["", "", "", ""];
            let ok = true;
            let qi: usize = 0;
            while (qi < 4) : (qi += 1) {
                let v1: f64 = 0.0;
                let unit_a: []const u8 = "";
                let c1: usize = 0;
                let v2: f64 = 0.0;
                let unit_b: []const u8 = "";
                let c2: usize = 0;
                if (!parseNumberUnitPrefix(q1[qi], &v1, &unit_a, &c1) || c1 != q1[qi].len ||
                    !parseNumberUnitPrefix(q2[qi], &v2, &unit_b, &c2) || c2 != q2[qi].len ||
                    !std.mem.eql(u8, unit_a, unit_b)) {
                    ok = false;
                    break;
                }
                let v = v1 + (v2 - v1) * p;
                if (v < 0.0) v = 0.0;
                const ns_opt = formatAnimNum(alloc, v);
                if (ns_opt == null) {
                    ok = false;
                    break;
                }
                const ns = ns_opt.?;
                defer freeSlice(alloc, ns);
                const full_opt = appendSuffix(alloc, ns, unit_a);
                if (full_opt == null) {
                    ok = false;
                    break;
                }
                owned[qi] = full_opt.?;
                out_q[qi] = owned[qi];
            }
            if (ok) {
                defer {
                    freeSlice(alloc, owned[0]);
                    freeSlice(alloc, owned[1]);
                    freeSlice(alloc, owned[2]);
                    freeSlice(alloc, owned[3]);
                }
                return formatCollapsedQuad(alloc, &out_q, fill1);
            }
            let j: usize = 0;
            while (j < qi) : (j += 1) freeSlice(alloc, owned[j]);
            return dupeStr(alloc, if (p < 0.5) from_val else to_val);
        }
    }

    if (std.mem.eql(u8, k, "transform")) {
        if (tf_out := interpolateTransformLists(alloc, trimAscii(from_val), trimAscii(to_val), p)) {
            return tf_out;
        }
    }

    // Generic single function: fn(arg1 arg2 ...) [optional trailing clip-path <geometry-box>]
    let f_fn_src: []const u8 = from_val;
    let t_fn_src: []const u8 = to_val;
    let trailing_box: []const u8 = "";
    let can_try_fn = true;
    if (std.mem.eql(u8, k, "clip-path")) {
        let f_box: []const u8 = "";
        let t_box: []const u8 = "";
        splitTrailingGeometryBox(from_val, &f_fn_src, &f_box);
        splitTrailingGeometryBox(to_val, &t_fn_src, &t_box);
        if (f_box.len > 0 || t_box.len > 0) {
            if (eqlIgnoreCase(f_box, t_box)) {
                trailing_box = f_box;
            } else {
                can_try_fn = false;
            }
        }
    }

    let fn1_name: []const u8 = "";
    let fn1_body: []const u8 = "";
    let fn2_name: []const u8 = "";
    let fn2_body: []const u8 = "";
    if (can_try_fn && splitSingleFnCall(f_fn_src, &fn1_name, &fn1_body) && splitSingleFnCall(t_fn_src, &fn2_name, &fn2_body)) {
        if (eqlIgnoreCase(fn1_name, fn2_name)) {
            const fn_low = asciiLowerAlloc(alloc, fn1_name) ?? return null;
            defer freeSlice(alloc, fn_low);
            let s1 = splitTopLevelCommas(alloc, trimAscii(fn1_body));
            defer s1.deinit();
            let s2 = splitTopLevelCommas(alloc, trimAscii(fn2_body));
            defer s2.deinit();
            if (s1.items.len > 0 && s1.items.len == s2.items.len) {
                let buf = OwnedBytes.init(alloc);
                * = buf.appendSlice(fn_low) catch {};
                * = buf.appendByte('(') catch {};
                let all_ok = true;
                let seen_at = false;
                let seen_round = false;
                let si: usize = 0;
                while (si < s1.items.len && all_ok) : (si += 1) {
                    if (si > 0) * = buf.appendSlice(", ") catch {};
                    let a1 = splitTopLevelSpaces(alloc, trimAscii(s1.items[si]));
                    defer a1.deinit();
                    let a2 = splitTopLevelSpaces(alloc, trimAscii(s2.items[si]));
                    defer a2.deinit();
                    if (a1.items.len == 0 || a1.items.len != a2.items.len) {
                        all_ok = false;
                        break;
                    }
                    let idx: usize = 0;
                    while (idx < a1.items.len) : (idx += 1) {
                        if (idx > 0) * = buf.appendByte(' ') catch {};
                        const t1 = a1.items[idx];
                        const t2 = a2.items[idx];
                        if (eqlIgnoreCase(t1, t2) && isAlphaOrSlashTok(t1)) {
                            if (eqlIgnoreCase(t1, "at")) seen_at = true;
                            if (eqlIgnoreCase(t1, "round")) seen_round = true;
                            if ((std.mem.eql(u8, fn_low, "circle") || std.mem.eql(u8, fn_low, "ellipse")) && !seen_at &&
                                (eqlIgnoreCase(t1, "closest-side") || eqlIgnoreCase(t1, "farthest-side") ||
                                    eqlIgnoreCase(t1, "closest-corner") || eqlIgnoreCase(t1, "farthest-corner"))) {
                                all_ok = false;
                                break;
                            }
                            const tl_opt = asciiLowerAlloc(alloc, t1);
                            if (tl_opt == null) {
                                all_ok = false;
                                break;
                            }
                            const tl = tl_opt.?;
                            defer freeSlice(alloc, tl);
                            * = buf.appendSlice(tl) catch {};
                            continue;
                        }
                        let v1: f64 = 0.0;
                        let unit1: []const u8 = "";
                        let c1: usize = 0;
                        let v2: f64 = 0.0;
                        let unit2: []const u8 = "";
                        let c2: usize = 0;
                        const clamp_non_neg = ((std.mem.eql(u8, fn_low, "circle") || std.mem.eql(u8, fn_low, "ellipse")) && !seen_at) ||
                            ((std.mem.eql(u8, fn_low, "inset") || std.mem.eql(u8, fn_low, "xywh") || std.mem.eql(u8, fn_low, "rect")) && seen_round);
                        if (!parseNumberUnitPrefix(t1, &v1, &unit1, &c1) || c1 != t1.len || !parseNumberUnitPrefix(t2, &v2, &unit2, &c2) || c2 != t2.len || !std.mem.eql(u8, unit1, unit2)) {
                            let lt_a = linearTermsEmpty();
                            let lt_b = linearTermsEmpty();
                            if (parseLinearLengthTerms(t1, k, &lt_a) && parseLinearLengthTerms(t2, k, &lt_b)) {
                                let out_lt = linearTermsEmpty();
                                let li: usize = 0;
                                while (li < lt_a.len) : (li += 1) {
                                    const lu = lt_a.items[li].unit[0..@as(usize, lt_a.items[li].unit_len)];
                                    const lv = lt_a.items[li].val + (linearTermsGet(&lt_b, lu) - lt_a.items[li].val) * p;
                                    linearTermsAdd(&out_lt, lu, lv);
                                }
                                li = 0;
                                while (li < lt_b.len) : (li += 1) {
                                    const lu = lt_b.items[li].unit[0..@as(usize, lt_b.items[li].unit_len)];
                                    if (!linearTermsHas(&lt_a, lu)) {
                                        linearTermsAdd(&out_lt, lu, lt_b.items[li].val * p);
                                    }
                                }
                                const keep_zero_mixed = (out_lt.len > 1) && (p < 1.0);
                                const cs_opt = formatLinearLengthTermsOpt(alloc, &out_lt, clamp_non_neg, false, keep_zero_mixed);
                                if (cs_opt != null) {
                                    const cs = cs_opt.?;
                                    defer freeSlice(alloc, cs);
                                    * = buf.appendSlice(cs) catch {};
                                    continue;
                                }
                            }
                            all_ok = false;
                            break;
                        }
                        let v = v1 + (v2 - v1) * p;
                        if (clamp_non_neg && v < 0.0) {
                            v = 0.0;
                        }
                        const ns_opt = formatAnimNum(alloc, v);
                        if (ns_opt == null) {
                            all_ok = false;
                            break;
                        }
                        const ns = ns_opt.?;
                        defer freeSlice(alloc, ns);
                        * = buf.appendSlice(ns) catch {};
                        * = buf.appendSlice(unit1) catch {};
                    }
                }
                if (all_ok) {
                    * = buf.appendByte(')') catch {};
                    if (trailing_box.len > 0) {
                        if (tb_low := asciiLowerAlloc(alloc, trailing_box)) {
                            defer freeSlice(alloc, tb_low);
                            * = buf.appendByte(' ') catch {};
                            * = buf.appendSlice(tb_low) catch {};
                        }
                    }
                    return buf.toOwnedSlice() catch null;
                }
                buf.deinit();
            }
        }
    }

    const f_tr = trimAscii(from_val);
    const t_tr = trimAscii(to_val);
    if (std.mem.eql(u8, k, "interest-delay-start") || std.mem.eql(u8, k, "interest-delay-end")) {
        if (t1 := timeToSec(f_tr)) {
            if (t2 := timeToSec(t_tr)) {
                const v = @max(0.0, t1 + (t2 - t1) * p);
                const ns = formatAnimNum(alloc, v) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "s");
            }
        }
        return dupeStr(alloc, if (p < 0.5) from_val else to_val);
    }

    // Single numeric + unit
    let n1_v: f64 = 0.0;
    let n1_u: []const u8 = "";
    let n1_c: usize = 0;
    let n2_v: f64 = 0.0;
    let n2_u: []const u8 = "";
    let n2_c: usize = 0;
    if (parseNumberUnitPrefix(f_tr, &n1_v, &n1_u, &n1_c) && n1_c == f_tr.len && parseNumberUnitPrefix(t_tr, &n2_v, &n2_u, &n2_c) && n2_c == t_tr.len) {
        if (std.mem.eql(u8, n1_u, n2_u) || (n1_v == 0.0 && n1_u.len == 0) || (n2_v == 0.0 && n2_u.len == 0)) {
            const unit = if (n1_u.len > 0) n1_u else n2_u;
            const v = n1_v + (n2_v - n1_v) * p;
            if (unit.len == 0 && (std.mem.eql(u8, k, "order") || std.mem.eql(u8, k, "z-index") || std.mem.eql(u8, k, "column-count") || std.mem.eql(u8, k, "orphans") || std.mem.eql(u8, k, "widows"))) {
                let r: i64 = @intFromFloat(@floor(v + 0.5));
                if (r == 0) r = 0;
                let buf: [64]u8 = [0; 64];
                const s = std.fmt.bufPrint(&buf, "{d}", .{r}) catch return null;
                return dupeStr(alloc, s);
            }
            if (g_anim_has_vp) {
                if (vp_scale := animViewportUnitScale(unit)) {
                    const ns = formatAnimNum(alloc, v * vp_scale) ?? return null;
                    defer freeSlice(alloc, ns);
                    return appendSuffix(alloc, ns, "px");
                }
            }
            const ns = formatAnimNum(alloc, v) ?? return null;
            defer freeSlice(alloc, ns);
            return appendSuffix(alloc, ns, unit);
        }
    }

    // Linear length terms (calc / mixed units)
    if (calc_res := interpolateCalcStringWithOptions(alloc, from_val, to_val, p, CssMathInterpOptions{
        font_size_px: fs_px,
    }) catch null) {
        if (!calc_res.discrete) {
            return dupeStr(alloc, calc_res.serialized.asSlice());
        }
    }
    let lt1 = linearTermsEmpty();
    let lt2 = linearTermsEmpty();
    if (parseLinearLengthTerms(from_val, k, &lt1) && parseLinearLengthTerms(to_val, k, &lt2)) {
        let out_terms = linearTermsEmpty();
        let i: usize = 0;
        while (i < lt1.len) : (i += 1) {
            const u = lt1.items[i].unit[0..@as(usize, lt1.items[i].unit_len)];
            const v = lt1.items[i].val + (linearTermsGet(&lt2, u) - lt1.items[i].val) * p;
            linearTermsAdd(&out_terms, u, v);
        }
        i = 0;
        while (i < lt2.len) : (i += 1) {
            const u = lt2.items[i].unit[0..@as(usize, lt2.items[i].unit_len)];
            if (!linearTermsHas(&lt1, u)) {
                linearTermsAdd(&out_terms, u, lt2.items[i].val * p);
            }
        }
        return formatLinearLengthTerms(alloc, &out_terms, false, false);
    }

    if (std.mem.eql(u8, k, "display")) {
        if (eqlIgnoreCase(f_tr, "none") && !eqlIgnoreCase(t_tr, "none")) {
            return dupeStr(alloc, if (p > 0.0) to_val else from_val);
        }
        if (eqlIgnoreCase(t_tr, "none") && !eqlIgnoreCase(f_tr, "none")) {
            return dupeStr(alloc, if (p < 1.0) from_val else to_val);
        }
    }

    return dupeStr(alloc, if (p < 0.5) from_val else to_val);
}

fn fontStretchToPct(val: []const u8): f64? {
    const s = trimAscii(val);
    if (eqlIgnoreCase(s, "ultra-condensed")) return 50.0;
    if (eqlIgnoreCase(s, "extra-condensed")) return 62.5;
    if (eqlIgnoreCase(s, "condensed")) return 75.0;
    if (eqlIgnoreCase(s, "semi-condensed")) return 87.5;
    if (eqlIgnoreCase(s, "normal")) return 100.0;
    if (eqlIgnoreCase(s, "semi-expanded")) return 112.5;
    if (eqlIgnoreCase(s, "expanded")) return 125.0;
    if (eqlIgnoreCase(s, "extra-expanded")) return 150.0;
    if (eqlIgnoreCase(s, "ultra-expanded")) return 200.0;
    return parsePctOnly(s);
}

fn pctToFontStretchKeyword(pct: f64): ([]const u8)? {
    if (pct == 50.0) return "ultra-condensed";
    if (pct == 62.5) return "extra-condensed";
    if (pct == 75.0) return "condensed";
    if (pct == 87.5) return "semi-condensed";
    if (pct == 100.0) return "normal";
    if (pct == 112.5) return "semi-expanded";
    if (pct == 125.0) return "expanded";
    if (pct == 150.0) return "extra-expanded";
    if (pct == 200.0) return "ultra-expanded";
    return null;
}

fn fontStyleToObliqueDeg(val: []const u8): f64? {
    const s = trimAscii(val);
    if (eqlIgnoreCase(s, "normal")) return 0.0;
    if (eqlIgnoreCase(s, "oblique")) return 14.0;
    if (startsWithIgnoreCase(s, "oblique")) {
        const rest = trimAscii(s[7..s.len]);
        if (rest.len == 0) return 14.0;
        if (d := angleToDeg(rest)) return d;
        if (n := parseF64(rest)) return n;
    }
    return null;
}

fn composeCustomPropToken(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    ty: []const u8,
    u_val: []const u8,
    k_val: []const u8,
    composite: []const u8,
): ([]u8)? {
    const a = trimAscii(u_val);
    const b = trimAscii(k_val);
    if (std.mem.eql(u8, ty, "<color>")) {
        let c1: [4]f64 = [0.0; 4];
        let c2: [4]f64 = [0.0; 4];
        if (parseAnimColor(ctx, a, &c1) && parseAnimColor(ctx, b, &c2)) {
            const r = @min(255.0, @max(0.0, @round(c1[0] + c2[0])));
            const g = @min(255.0, @max(0.0, @round(c1[1] + c2[1])));
            const bl = @min(255.0, @max(0.0, @round(c1[2] + c2[2])));
            const al = @min(1.0, @max(0.0, c1[3] + c2[3]));
            return formatRgbaString(alloc, r, g, bl, al);
        }
    }
    if (std.mem.eql(u8, ty, "<angle>")) {
        if (d1 := angleToDeg(a)) {
            if (d2 := angleToDeg(b)) {
                const ns = formatAnimNum(alloc, d1 + d2) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "deg");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<time>")) {
        if (t1 := timeToSec(a)) {
            if (t2 := timeToSec(b)) {
                const ns = formatAnimNum(alloc, t1 + t2) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "s");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<resolution>")) {
        if (r1 := resToDppx(a)) {
            if (r2 := resToDppx(b)) {
                const ns = formatAnimNum(alloc, r1 + r2) ?? return null;
                defer freeSlice(alloc, ns);
                return appendSuffix(alloc, ns, "dppx");
            }
        }
    }
    if (std.mem.eql(u8, ty, "<integer>") || std.mem.eql(u8, ty, "<number>")) {
        if (n1 := parseF64(a)) {
            if (n2 := parseF64(b)) {
                if (std.mem.eql(u8, ty, "<integer>")) {
                    let iv: i64 = @intFromFloat(@floor(n1 + n2 + 0.5));
                    let buf: [64]u8 = [0; 64];
                    const s = std.fmt.bufPrint(&buf, "{d}", .{iv}) catch return null;
                    return dupeStr(alloc, s);
                }
                return formatAnimNum(alloc, n1 + n2);
            }
        }
    }
    if (std.mem.eql(u8, ty, "<length>") || std.mem.eql(u8, ty, "<length-percentage>") || std.mem.eql(u8, ty, "<percentage>")) {
        let t_u = linearTermsEmpty();
        let t_k = linearTermsEmpty();
        if (parseLinearLengthTerms(a, "--x", &t_u) && parseLinearLengthTerms(b, "--x", &t_k)) {
            let sum = linearTermsEmpty();
            let i: usize = 0;
            while (i < t_u.len) : (i += 1) {
                linearTermsAdd(&sum, t_u.items[i].unit[0..@as(usize, t_u.items[i].unit_len)], t_u.items[i].val);
            }
            i = 0;
            while (i < t_k.len) : (i += 1) {
                linearTermsAdd(&sum, t_k.items[i].unit[0..@as(usize, t_k.items[i].unit_len)], t_k.items[i].val);
            }
            return formatLinearLengthTerms(alloc, &sum, false, true);
        }
    }
    if (std.mem.eql(u8, ty, "<transform-list>")) {
        if (std.mem.eql(u8, composite, "accumulate") && !std.mem.eql(u8, a, "none") && !std.mem.eql(u8, b, "none")) {
            let l1 = parseTfList(alloc, a);
            defer freeTfList(alloc, &l1);
            let l2 = parseTfList(alloc, b);
            defer freeTfList(alloc, &l2);
            if (l1.items.len > 0 && l1.items.len == l2.items.len) {
                let buf = OwnedBytes.init(alloc);
                let ok = true;
                let i: usize = 0;
                while (i < l1.items.len) : (i += 1) {
                    if (!eqlIgnoreCase(l1.items[i].fn_name, l2.items[i].fn_name) || l1.items[i].args.items.len != l2.items[i].args.items.len) {
                        ok = false;
                        break;
                    }
                    if (i > 0) * = buf.appendByte(' ') catch {};
                    * = buf.appendSlice(l1.items[i].fn_name) catch {};
                    * = buf.appendByte('(') catch {};
                    const is_scale = startsWithIgnoreCase(l1.items[i].fn_name, "scale");
                    let j: usize = 0;
                    while (j < l1.items[i].args.items.len) : (j += 1) {
                        if (j > 0) * = buf.appendSlice(", ") catch {};
                        let v1: f64 = 0.0;
                        let unit1: []const u8 = "";
                        let c1: usize = 0;
                        let v2: f64 = 0.0;
                        let unit2: []const u8 = "";
                        let c2: usize = 0;
                        const a1 = l1.items[i].args.items[j];
                        const a2 = l2.items[i].args.items[j];
                        if (!parseNumberUnitPrefix(a1, &v1, &unit1, &c1) || c1 != a1.len || !parseNumberUnitPrefix(a2, &v2, &unit2, &c2) || c2 != a2.len || !eqlIgnoreCase(unit1, unit2)) {
                            ok = false;
                            break;
                        }
                        const sum_v = v1 + v2 - (if (is_scale) @as(f64, 1.0) else @as(f64, 0.0));
                        const ns_opt = formatAnimNum(alloc, sum_v);
                        if (ns_opt == null) {
                            ok = false;
                            break;
                        }
                        const ns = ns_opt.?;
                        defer freeSlice(alloc, ns);
                        * = buf.appendSlice(ns) catch {};
                        const low_u_opt = asciiLowerAlloc(alloc, unit1);
                        if (low_u_opt == null) {
                            ok = false;
                            break;
                        }
                        const low_u = low_u_opt.?;
                        defer freeSlice(alloc, low_u);
                        * = buf.appendSlice(low_u) catch {};
                    }
                    if (!ok) break;
                    * = buf.appendByte(')') catch {};
                }
                if (ok) return buf.toOwnedSlice() catch null;
                buf.deinit();
            }
        }
        if (!std.mem.eql(u8, a, "none") && !std.mem.eql(u8, b, "none")) {
            let buf = OwnedBytes.init(alloc);
            * = buf.appendSlice(a) catch {};
            * = buf.appendByte(' ') catch {};
            * = buf.appendSlice(b) catch {};
            return buf.toOwnedSlice() catch null;
        }
        return dupeStr(alloc, if (!std.mem.eql(u8, a, "none")) a else b);
    }
    return dupeStr(alloc, k_val);
}

fn composeLengthOrCalcToken(alloc: std.mem.Allocator, prop: []const u8, ua: []const u8, ka: []const u8): ([]u8)? {
    let vu: f64 = 0.0;
    let uu: []const u8 = "";
    let cu: usize = 0;
    let vk: f64 = 0.0;
    let uk: []const u8 = "";
    let ck: usize = 0;
    if (parseNumberUnitPrefix(ua, &vu, &uu, &cu) && cu == ua.len &&
        parseNumberUnitPrefix(ka, &vk, &uk, &ck) && ck == ka.len &&
        std.mem.eql(u8, uu, uk)) {
        const ns = formatAnimNum(alloc, vu + vk) ?? return null;
        defer freeSlice(alloc, ns);
        return appendSuffix(alloc, ns, uu);
    }
    let t_u = linearTermsEmpty();
    let t_k = linearTermsEmpty();
    if (parseLinearLengthTerms(ua, prop, &t_u) && parseLinearLengthTerms(ka, prop, &t_k)) {
        let sum = linearTermsEmpty();
        let i: usize = 0;
        while (i < t_u.len) : (i += 1) {
            linearTermsAdd(&sum, t_u.items[i].unit[0..@as(usize, t_u.items[i].unit_len)], t_u.items[i].val);
        }
        i = 0;
        while (i < t_k.len) : (i += 1) {
            linearTermsAdd(&sum, t_k.items[i].unit[0..@as(usize, t_k.items[i].unit_len)], t_k.items[i].val);
        }
        return formatLinearLengthTerms(alloc, &sum, false, false);
    }
    return null;
}

fn normPosKeywordPct(tok: []const u8): []const u8 {
    if (eqlIgnoreCase(tok, "left") || eqlIgnoreCase(tok, "top")) return "0%";
    if (eqlIgnoreCase(tok, "center")) return "50%";
    if (eqlIgnoreCase(tok, "right") || eqlIgnoreCase(tok, "bottom")) return "100%";
    return tok;
}

fn splitInsetRound(items: []const []const u8, box_out: *[]const []const u8, round_out: *[]const []const u8, has_round_out: *bool) {
    has_round_out.* = false;
    let i: usize = 0;
    while (i < items.len) : (i += 1) {
        if (eqlIgnoreCase(items[i], "round")) {
            box_out.* = items[0..i];
            round_out.* = items[i + 1 .. items.len];
            has_round_out.* = true;
            return;
        }
    }
    box_out.* = items;
    round_out.* = items[0..0];
}

fn splitRoundSlash(items: []const []const u8, h_out: *[]const []const u8, v_out: *[]const []const u8, has_v_out: *bool) {
    has_v_out.* = false;
    let i: usize = 0;
    while (i < items.len) : (i += 1) {
        if (std.mem.eql(u8, items[i], "/")) {
            h_out.* = items[0..i];
            v_out.* = items[i + 1 .. items.len];
            has_v_out.* = true;
            return;
        }
    }
    h_out.* = items;
    v_out.* = items[0..0];
}

fn composeQuadTokens(
    alloc: std.mem.Allocator,
    prop: []const u8,
    uq: *const [4][]const u8,
    kq: *const [4][]const u8,
    owned_out: *[4][]u8,
    out_q: *[4][]const u8,
): bool {
    let i: usize = 0;
    while (i < 4) : (i += 1) {
        const composed = composeLengthOrCalcToken(alloc, prop, uq[i], kq[i]);
        if (composed == null) {
            let j: usize = 0;
            while (j < i) : (j += 1) freeSlice(alloc, owned_out[j]);
            return false;
        }
        owned_out[i] = composed.?;
        out_q[i] = owned_out[i];
    }
    return true;
}

fn normalizeClipPathPosKeywords(alloc: std.mem.Allocator, val: []const u8): ([]u8)? {
    let shape: []const u8 = val;
    let box: []const u8 = "";
    splitTrailingGeometryBox(val, &shape, &box);
    let fn_name: []const u8 = "";
    let fn_body: []const u8 = "";
    if (!splitSingleFnCall(shape, &fn_name, &fn_body)) return null;
    if (eqlIgnoreCase(fn_name, "polygon")) {
        const body_trim = trimAscii(fn_body);
        if (body_trim.len > 7 && eqlIgnoreCase(body_trim[0..7], "nonzero")) {
            let rest = trimAscii(body_trim[7..]);
            if (rest.len > 0 && rest[0] == ',') {
                rest = trimAscii(rest[1..]);
                let buf = OwnedBytes.init(alloc);
                * = buf.appendSlice("polygon(") catch {};
                * = buf.appendSlice(rest) catch {};
                * = buf.appendByte(')') catch {};
                if (box.len > 0) {
                    if (bl := asciiLowerAlloc(alloc, box)) {
                        defer freeSlice(alloc, bl);
                        * = buf.appendByte(' ') catch {};
                        * = buf.appendSlice(bl) catch {};
                    }
                }
                return buf.toOwnedSlice() catch {
                    buf.deinit();
                    return null;
                };
            }
        }
        return null;
    }
    if (!eqlIgnoreCase(fn_name, "circle") && !eqlIgnoreCase(fn_name, "ellipse")) return null;
    const fn_low = asciiLowerAlloc(alloc, fn_name) ?? return null;
    defer freeSlice(alloc, fn_low);
    let args = splitTopLevelSpaces(alloc, trimAscii(fn_body));
    defer args.deinit();
    if (args.items.len == 0) return null;
    let changed = false;
    let seen_at = false;
    let buf = OwnedBytes.init(alloc);
    * = buf.appendSlice(fn_low) catch {};
    * = buf.appendByte('(') catch {};
    let i: usize = 0;
    while (i < args.items.len) : (i += 1) {
        if (i > 0) * = buf.appendByte(' ') catch {};
        const tok = args.items[i];
        if (eqlIgnoreCase(tok, "at")) {
            seen_at = true;
            * = buf.appendSlice("at") catch {};
            continue;
        }
        if (seen_at) {
            const norm = normPosKeywordPct(tok);
            if (!std.mem.eql(u8, norm, tok)) changed = true;
            * = buf.appendSlice(norm) catch {};
        } else {
            * = buf.appendSlice(tok) catch {};
        }
    }
    if (!changed) {
        buf.deinit();
        return null;
    }
    * = buf.appendByte(')') catch {};
    if (box.len > 0) {
        if (bl := asciiLowerAlloc(alloc, box)) {
            defer freeSlice(alloc, bl);
            * = buf.appendByte(' ') catch {};
            * = buf.appendSlice(bl) catch {};
        }
    }
    return buf.toOwnedSlice() catch {
        buf.deinit();
        return null;
    };
}

fn composeClipPathBasicShape(alloc: std.mem.Allocator, u_val: []const u8, k_val: []const u8): ([]u8)? {
    let u_shape: []const u8 = u_val;
    let k_shape: []const u8 = k_val;
    let u_box: []const u8 = "";
    let k_box: []const u8 = "";
    splitTrailingGeometryBox(u_val, &u_shape, &u_box);
    splitTrailingGeometryBox(k_val, &k_shape, &k_box);
    if (!eqlIgnoreCase(u_box, k_box)) return null;

    let u_fn: []const u8 = "";
    let u_body: []const u8 = "";
    let k_fn: []const u8 = "";
    let k_body: []const u8 = "";
    if (!splitSingleFnCall(u_shape, &u_fn, &u_body) || !splitSingleFnCall(k_shape, &k_fn, &k_body)) return null;
    if (!eqlIgnoreCase(u_fn, k_fn)) return null;

    const fn_low = asciiLowerAlloc(alloc, u_fn) ?? return null;
    defer freeSlice(alloc, fn_low);

    if (std.mem.eql(u8, fn_low, "circle") || std.mem.eql(u8, fn_low, "ellipse")) {
        let ua = splitTopLevelSpaces(alloc, trimAscii(u_body));
        defer ua.deinit();
        let ka = splitTopLevelSpaces(alloc, trimAscii(k_body));
        defer ka.deinit();
        if (ua.items.len == 0 || ua.items.len != ka.items.len) return null;
        let buf = OwnedBytes.init(alloc);
        * = buf.appendSlice(fn_low) catch {};
        * = buf.appendByte('(') catch {};
        let seen_at = false;
        let i: usize = 0;
        while (i < ua.items.len) : (i += 1) {
            if (i > 0) * = buf.appendByte(' ') catch {};
            let t1 = ua.items[i];
            let t2 = ka.items[i];
            if (eqlIgnoreCase(t1, "at") && eqlIgnoreCase(t2, "at")) {
                seen_at = true;
                * = buf.appendSlice("at") catch {};
                continue;
            }
            if (seen_at) {
                t1 = normPosKeywordPct(t1);
                t2 = normPosKeywordPct(t2);
            }
            const c_opt = composeLengthOrCalcToken(alloc, "clip-path", t1, t2);
            if (c_opt == null) {
                buf.deinit();
                return null;
            }
            const c = c_opt.?;
            defer freeSlice(alloc, c);
            * = buf.appendSlice(c) catch {};
        }
        * = buf.appendByte(')') catch {};
        if (u_box.len > 0) {
            if (bl := asciiLowerAlloc(alloc, u_box)) {
                defer freeSlice(alloc, bl);
                * = buf.appendByte(' ') catch {};
                * = buf.appendSlice(bl) catch {};
            }
        }
        return buf.toOwnedSlice() catch {
            buf.deinit();
            return null;
        };
    }

    if (std.mem.eql(u8, fn_low, "inset")) {
        let ua = splitTopLevelSpaces(alloc, trimAscii(u_body));
        defer ua.deinit();
        let ka = splitTopLevelSpaces(alloc, trimAscii(k_body));
        defer ka.deinit();
        let u_box_args: []const []const u8 = ua.items[0..0];
        let u_rnd_args: []const []const u8 = ua.items[0..0];
        let u_has_rnd = false;
        let k_box_args: []const []const u8 = ka.items[0..0];
        let k_rnd_args: []const []const u8 = ka.items[0..0];
        let k_has_rnd = false;
        splitInsetRound(ua.items, &u_box_args, &u_rnd_args, &u_has_rnd);
        splitInsetRound(ka.items, &k_box_args, &k_rnd_args, &k_has_rnd);
        let uq: [4][]const u8 = ["", "", "", ""];
        let kq: [4][]const u8 = ["", "", "", ""];
        if (!expandQuadTokens(u_box_args, &uq) || !expandQuadTokens(k_box_args, &kq)) return null;

        let owned_b: [4][]u8 = ["", "", "", ""];
        let out_b: [4][]const u8 = ["", "", "", ""];
        if (!composeQuadTokens(alloc, "clip-path", &uq, &kq, &owned_b, &out_b)) return null;
        defer {
            freeSlice(alloc, owned_b[0]);
            freeSlice(alloc, owned_b[1]);
            freeSlice(alloc, owned_b[2]);
            freeSlice(alloc, owned_b[3]);
        }
        const b_str = formatCollapsedQuad(alloc, &out_b, false) ?? return null;
        defer freeSlice(alloc, b_str);

        let buf = OwnedBytes.init(alloc);
        * = buf.appendSlice("inset(") catch {};
        * = buf.appendSlice(b_str) catch {};

        if (u_has_rnd || k_has_rnd) {
            const z: [1][]const u8 = ["0px"];
            let uh_args: []const []const u8 = z[0..1];
            let uv_args: []const []const u8 = z[0..1];
            let u_has_v = false;
            if (u_has_rnd && u_rnd_args.len > 0) {
                splitRoundSlash(u_rnd_args, &uh_args, &uv_args, &u_has_v);
            }
            let kh_args: []const []const u8 = z[0..1];
            let kv_args: []const []const u8 = z[0..1];
            let k_has_v = false;
            if (k_has_rnd && k_rnd_args.len > 0) {
                splitRoundSlash(k_rnd_args, &kh_args, &kv_args, &k_has_v);
            }
            let uhq: [4][]const u8 = ["0px", "0px", "0px", "0px"];
            let khq: [4][]const u8 = ["0px", "0px", "0px", "0px"];
            if (!expandQuadTokens(uh_args, &uhq) || !expandQuadTokens(kh_args, &khq)) {
                buf.deinit();
                return null;
            }
            let owned_h: [4][]u8 = ["", "", "", ""];
            let out_h: [4][]const u8 = ["", "", "", ""];
            if (!composeQuadTokens(alloc, "clip-path", &uhq, &khq, &owned_h, &out_h)) {
                buf.deinit();
                return null;
            }
            defer {
                freeSlice(alloc, owned_h[0]);
                freeSlice(alloc, owned_h[1]);
                freeSlice(alloc, owned_h[2]);
                freeSlice(alloc, owned_h[3]);
            }
            const h_str_opt = formatCollapsedQuad(alloc, &out_h, false);
            if (h_str_opt == null) {
                buf.deinit();
                return null;
            }
            const h_str = h_str_opt.?;
            defer freeSlice(alloc, h_str);
            * = buf.appendSlice(" round ") catch {};
            * = buf.appendSlice(h_str) catch {};

            if (u_has_v || k_has_v) {
                let uvq: [4][]const u8 = ["0px", "0px", "0px", "0px"];
                let kvq: [4][]const u8 = ["0px", "0px", "0px", "0px"];
                if (!expandQuadTokens(if (u_has_v) uv_args else uh_args, &uvq) ||
                    !expandQuadTokens(if (k_has_v) kv_args else kh_args, &kvq)) {
                    buf.deinit();
                    return null;
                }
                let owned_v: [4][]u8 = ["", "", "", ""];
                let out_v: [4][]const u8 = ["", "", "", ""];
                if (!composeQuadTokens(alloc, "clip-path", &uvq, &kvq, &owned_v, &out_v)) {
                    buf.deinit();
                    return null;
                }
                defer {
                    freeSlice(alloc, owned_v[0]);
                    freeSlice(alloc, owned_v[1]);
                    freeSlice(alloc, owned_v[2]);
                    freeSlice(alloc, owned_v[3]);
                }
                const v_str_opt = formatCollapsedQuad(alloc, &out_v, false);
                if (v_str_opt == null) {
                    buf.deinit();
                    return null;
                }
                const v_str = v_str_opt.?;
                defer freeSlice(alloc, v_str);
                * = buf.appendSlice(" / ") catch {};
                * = buf.appendSlice(v_str) catch {};
            }
        }
        * = buf.appendByte(')') catch {};
        if (u_box.len > 0) {
            if (bl := asciiLowerAlloc(alloc, u_box)) {
                defer freeSlice(alloc, bl);
                * = buf.appendByte(' ') catch {};
                * = buf.appendSlice(bl) catch {};
            }
        }
        return buf.toOwnedSlice() catch {
            buf.deinit();
            return null;
        };
    }

    if (std.mem.eql(u8, fn_low, "polygon")) {
        let s1 = splitTopLevelCommas(alloc, trimAscii(u_body));
        defer s1.deinit();
        let s2 = splitTopLevelCommas(alloc, trimAscii(k_body));
        defer s2.deinit();
        if (s1.items.len == 0 || s1.items.len != s2.items.len) return null;
        let buf = OwnedBytes.init(alloc);
        * = buf.appendSlice("polygon(") catch {};
        let si: usize = 0;
        while (si < s1.items.len) : (si += 1) {
            if (si > 0) * = buf.appendSlice(", ") catch {};
            let a1 = splitTopLevelSpaces(alloc, trimAscii(s1.items[si]));
            defer a1.deinit();
            let a2 = splitTopLevelSpaces(alloc, trimAscii(s2.items[si]));
            defer a2.deinit();
            if (a1.items.len == 0 || a1.items.len != a2.items.len) {
                buf.deinit();
                return null;
            }
            let idx: usize = 0;
            while (idx < a1.items.len) : (idx += 1) {
                if (idx > 0) * = buf.appendByte(' ') catch {};
                const t1 = a1.items[idx];
                const t2 = a2.items[idx];
                if (eqlIgnoreCase(t1, t2) && isAlphaOrSlashTok(t1)) {
                    const tl_opt = asciiLowerAlloc(alloc, t1);
                    if (tl_opt == null) {
                        buf.deinit();
                        return null;
                    }
                    const tl = tl_opt.?;
                    defer freeSlice(alloc, tl);
                    * = buf.appendSlice(tl) catch {};
                    continue;
                }
                const c_opt = composeLengthOrCalcToken(alloc, "clip-path", t1, t2);
                if (c_opt == null) {
                    buf.deinit();
                    return null;
                }
                const c = c_opt.?;
                defer freeSlice(alloc, c);
                * = buf.appendSlice(c) catch {};
            }
        }
        * = buf.appendByte(')') catch {};
        if (u_box.len > 0) {
            if (bl := asciiLowerAlloc(alloc, u_box)) {
                defer freeSlice(alloc, bl);
                * = buf.appendByte(' ') catch {};
                * = buf.appendSlice(bl) catch {};
            }
        }
        return buf.toOwnedSlice() catch {
            buf.deinit();
            return null;
        };
    }

    return null;
}

fn composeAnimValue(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    prop: []const u8,
    underlying_opt: ([]const u8)?,
    keyframe_opt: ([]const u8)?,
    composite: []const u8,
): ([]u8)? {
    if (keyframe_opt == null) {
        if (u := underlying_opt) return dupeStr(alloc, u);
        return null;
    }
    const k_val = keyframe_opt.?;
    if (composite.len == 0 || std.mem.eql(u8, composite, "replace")) {
        return dupeStr(alloc, k_val);
    }
    if (std.mem.eql(u8, composite, "add") || std.mem.eql(u8, composite, "accumulate")) {
        const u_val = underlying_opt ?? return dupeStr(alloc, k_val);
        if (std.mem.startsWith(u8, prop, "--")) {
            if (reg_info := getRegisteredAnimProp(ctx, alloc, prop)) {
                let info = reg_info;
                defer freeRegisteredPropInfo(alloc, &info);
                const syn = trimAscii(info.syntax);
                if (syn.len > 0 && !std.mem.eql(u8, syn, "*")) {
                    if (syn[syn.len - 1] == '#') {
                        const base_ty = trimAscii(syn[0 .. syn.len - 1]);
                        let u_list = splitTopLevelCommas(alloc, u_val);
                        defer u_list.deinit();
                        let k_list = splitTopLevelCommas(alloc, k_val);
                        defer k_list.deinit();
                        if (u_list.items.len == k_list.items.len && u_list.items.len > 0) {
                            let buf = OwnedBytes.init(alloc);
                            let idx: usize = 0;
                            while (idx < u_list.items.len) : (idx += 1) {
                                if (idx > 0) * = buf.appendSlice(", ") catch {};
                                const tok = composeCustomPropToken(ctx, alloc, base_ty, u_list.items[idx], k_list.items[idx], composite) ?? continue;
                                defer freeSlice(alloc, tok);
                                * = buf.appendSlice(tok) catch {};
                            }
                            return buf.toOwnedSlice() catch null;
                        }
                    } else if (syn[syn.len - 1] == '+') {
                        const base_ty = trimAscii(syn[0 .. syn.len - 1]);
                        let u_list = splitTopLevelSpaces(alloc, trimAscii(u_val));
                        defer u_list.deinit();
                        let k_list = splitTopLevelSpaces(alloc, trimAscii(k_val));
                        defer k_list.deinit();
                        if (u_list.items.len == k_list.items.len && u_list.items.len > 0) {
                            let buf = OwnedBytes.init(alloc);
                            let idx: usize = 0;
                            while (idx < u_list.items.len) : (idx += 1) {
                                if (idx > 0) * = buf.appendByte(' ') catch {};
                                const tok = composeCustomPropToken(ctx, alloc, base_ty, u_list.items[idx], k_list.items[idx], composite) ?? continue;
                                defer freeSlice(alloc, tok);
                                * = buf.appendSlice(tok) catch {};
                            }
                            return buf.toOwnedSlice() catch null;
                        }
                    } else {
                        return composeCustomPropToken(ctx, alloc, syn, u_val, k_val, composite);
                    }
                }
            }
        }
        if (isAnimSizingProp(prop)) {
            const ut = trimAscii(u_val);
            const kt = trimAscii(k_val);
            const u_cs = startsWithIgnoreCase(ut, "calc-size(");
            const k_cs = startsWithIgnoreCase(kt, "calc-size(");
            const u_kw = isAnimIntrinsicKw(ut);
            const k_kw = isAnimIntrinsicKw(kt);
            if (u_cs || k_cs || (g_anim_allow_size_kw && (u_kw || k_kw))) {
                const eff_kw = g_anim_allow_size_kw || u_cs || k_cs;
                const uv = animParseCalcSizeVal(ut, eff_kw);
                const kv = animParseCalcSizeVal(kt, eff_kw);
                if (uv.ok && kv.ok && (eqlIgnoreCase(uv.basis, kv.basis) || eqlIgnoreCase(uv.basis, "any") || eqlIgnoreCase(kv.basis, "any"))) {
                    const res_basis = if (eqlIgnoreCase(uv.basis, "any")) kv.basis else uv.basis;
                    return animFormatCalcSize(
                        alloc,
                        res_basis,
                        uv.has_pct || kv.has_pct,
                        uv.pct + kv.pct,
                        uv.has_px || kv.has_px,
                        uv.px + kv.px,
                        uv.has_size || kv.has_size,
                        uv.size_coeff + kv.size_coeff,
                    );
                }
                return dupeStr(alloc, k_val);
            }
        }
        if (std.mem.eql(u8, prop, "clip-path")) {
            if (cp_out := composeClipPathBasicShape(alloc, u_val, k_val)) {
                return cp_out;
            }
            if (norm_out := normalizeClipPathPosKeywords(alloc, k_val)) {
                return norm_out;
            }
            return dupeStr(alloc, k_val);
        }
        if (isMaskBorderQuadProp(prop)) {
            let uq: [4][]const u8 = ["", "", "", ""];
            let kq: [4][]const u8 = ["", "", "", ""];
            let u_fill = false;
            let k_fill = false;
            if (parseMaskBorderQuad(alloc, prop, u_val, &uq, &u_fill) &&
                parseMaskBorderQuad(alloc, prop, k_val, &kq, &k_fill) &&
                u_fill == k_fill) {
                let owned: [4][]u8 = ["", "", "", ""];
                let out_q: [4][]const u8 = ["", "", "", ""];
                let all_ok = true;
                let qi: usize = 0;
                while (qi < 4) : (qi += 1) {
                    let vu: f64 = 0.0;
                    let uu: []const u8 = "";
                    let cu: usize = 0;
                    let vk: f64 = 0.0;
                    let uk: []const u8 = "";
                    let ck: usize = 0;
                    if (!parseNumberUnitPrefix(uq[qi], &vu, &uu, &cu) || cu != uq[qi].len ||
                        !parseNumberUnitPrefix(kq[qi], &vk, &uk, &ck) || ck != kq[qi].len ||
                        !std.mem.eql(u8, uu, uk)) {
                        all_ok = false;
                        break;
                    }
                    const ns_opt = formatAnimNum(alloc, vu + vk);
                    if (ns_opt == null) {
                        all_ok = false;
                        break;
                    }
                    const ns = ns_opt.?;
                    defer freeSlice(alloc, ns);
                    const full_opt = appendSuffix(alloc, ns, uu);
                    if (full_opt == null) {
                        all_ok = false;
                        break;
                    }
                    owned[qi] = full_opt.?;
                    out_q[qi] = owned[qi];
                }
                if (all_ok) {
                    defer {
                        freeSlice(alloc, owned[0]);
                        freeSlice(alloc, owned[1]);
                        freeSlice(alloc, owned[2]);
                        freeSlice(alloc, owned[3]);
                    }
                    return formatCollapsedQuad(alloc, &out_q, u_fill);
                }
                let j: usize = 0;
                while (j < qi) : (j += 1) freeSlice(alloc, owned[j]);
            }
            return dupeStr(alloc, k_val);
        }
        let u_fn: []const u8 = "";
        let u_body: []const u8 = "";
        let k_fn: []const u8 = "";
        let k_body: []const u8 = "";
        if (std.mem.eql(u8, prop, "clip") && splitSingleFnCall(u_val, &u_fn, &u_body) && splitSingleFnCall(k_val, &k_fn, &k_body)) {
            if (eqlIgnoreCase(u_fn, "rect") && eqlIgnoreCase(k_fn, "rect")) {
                let u_args = splitTopLevelSpaces(alloc, trimAscii(u_body));
                defer u_args.deinit();
                let k_args = splitTopLevelSpaces(alloc, trimAscii(k_body));
                defer k_args.deinit();
                if (u_args.items.len == 4 && k_args.items.len == 4) {
                    let buf = OwnedBytes.init(alloc);
                    * = buf.appendSlice("rect(") catch {};
                    let all_ok = true;
                    let idx: usize = 0;
                    while (idx < 4) : (idx += 1) {
                        if (idx > 0) * = buf.appendByte(' ') catch {};
                        const ua = u_args.items[idx];
                        const ka = k_args.items[idx];
                        if (eqlIgnoreCase(ua, "auto") && eqlIgnoreCase(ka, "auto")) {
                            * = buf.appendSlice("auto") catch {};
                            continue;
                        }
                        let vu: f64 = 0.0;
                        let uu: []const u8 = "";
                        let cu: usize = 0;
                        let vk: f64 = 0.0;
                        let uk: []const u8 = "";
                        let ck: usize = 0;
                        if (!parseNumberUnitPrefix(ua, &vu, &uu, &cu) || cu != ua.len ||
                            !parseNumberUnitPrefix(ka, &vk, &uk, &ck) || ck != ka.len ||
                            !std.mem.eql(u8, uu, uk)) {
                            all_ok = false;
                            break;
                        }
                        const ns_opt = formatAnimNum(alloc, vu + vk);
                        if (ns_opt == null) {
                            all_ok = false;
                            break;
                        }
                        const ns = ns_opt.?;
                        defer freeSlice(alloc, ns);
                        * = buf.appendSlice(ns) catch {};
                        * = buf.appendSlice(uu) catch {};
                    }
                    if (all_ok) {
                        * = buf.appendByte(')') catch {};
                        return buf.toOwnedSlice() catch null;
                    }
                    buf.deinit();
                    return dupeStr(alloc, k_val);
                }
            }
        }
        let t_u = linearTermsEmpty();
        let t_k = linearTermsEmpty();
        if (parseLinearLengthTerms(u_val, prop, &t_u) && parseLinearLengthTerms(k_val, prop, &t_k)) {
            let sum = linearTermsEmpty();
            let i: usize = 0;
            while (i < t_u.len) : (i += 1) {
                linearTermsAdd(&sum, t_u.items[i].unit[0..@as(usize, t_u.items[i].unit_len)], t_u.items[i].val);
            }
            i = 0;
            while (i < t_k.len) : (i += 1) {
                linearTermsAdd(&sum, t_k.items[i].unit[0..@as(usize, t_k.items[i].unit_len)], t_k.items[i].val);
            }
            return formatLinearLengthTerms(alloc, &sum, false, false);
        }
        if (n_u := parseF64(u_val)) {
            if (n_k := parseF64(k_val)) {
                return formatAnimNum(alloc, n_u + n_k);
            }
        }
    }
    return dupeStr(alloc, k_val);
}

// ---------------------------------------------------------------------------
// Engine State & Per-Element CSS Animation / Transition State (GC-safe)
// ---------------------------------------------------------------------------

struct TransitionRecord {
    prop: []u8,
    from_val: []u8,
    to_val: []u8,
    start_time: f64,
    duration_ms: f64,
    delay_ms: f64,
    easing: []u8,
    has_start_timer: bool,
    start_timer_id: i64,
    allow_size_kw: bool,
    anim: JSValue,
}

struct CssAnimRecord {
    name: []u8,
    start_time: f64,
    duration_ms: f64,
    delay_ms: f64,
    easing: []u8,
    iterations: f64,
    direction: []u8,
    fill: []u8,
    play_state: []u8,
    css_play_state: []u8,
    finished: bool,
    anim: JSValue,
}

struct SubAnimState {
    has_last_style: bool,
    last_style: JSValue,
    last_initials: JSValue,
    transitions: ManagedVec<TransitionRecord>,
    animations: ManagedVec<CssAnimRecord>,
}

struct PseudoAnimState {
    pseudo: []u8,
    state: SubAnimState,
}

struct ElementCssAnimState {
    base: SubAnimState,
    pseudos: ManagedVec<PseudoAnimState>,
    in_finish_cb: bool = false,
}

struct CssAnimEngineState {
    state_weak_map: JSValue,
    native_transition_event_ctor: JSValue,
    native_animation_event_ctor: JSValue,
    registered_animations: ManagedVec<JSValue>,
    active_elements: ManagedVec<JSValue>,
    pending_elements: ManagedVec<JSValue>,
    pending_scheduled: bool,
    snapshots_initialized: bool,
    page_has_anim_or_trans: bool,
    checked_style_count: i64,
    has_turn_now: bool,
    turn_now: f64,
    at_prop_sync_epoch: i64,
    at_prop_sync_doc: u64,
    state_count: usize,
    has_unflagged_state: bool,
    target_anim_head: ManagedAutoMap<u64, u32>,
    target_anim_next: ManagedVec<u32>,
    target_index_dirty: bool,
}

fn subAnimStateInit(): SubAnimState {
    return SubAnimState{
        has_last_style: false,
        last_style: jsNull(),
        last_initials: jsNull(),
        transitions: ManagedVec<TransitionRecord>.init(std.heap.c_allocator),
        animations: ManagedVec<CssAnimRecord>.init(std.heap.c_allocator),
    };
}

fn freeTransitionRecord(rt: *JSRuntime, alloc: std.mem.Allocator, tr: *TransitionRecord) {
    JS_FreeValueRT(rt, tr.anim);
    freeSlice(alloc, tr.prop);
    freeSlice(alloc, tr.from_val);
    freeSlice(alloc, tr.to_val);
    freeSlice(alloc, tr.easing);
}

fn freeCssAnimRecord(rt: *JSRuntime, alloc: std.mem.Allocator, ar: *CssAnimRecord) {
    JS_FreeValueRT(rt, ar.anim);
    freeSlice(alloc, ar.name);
    freeSlice(alloc, ar.easing);
    freeSlice(alloc, ar.direction);
    freeSlice(alloc, ar.fill);
    freeSlice(alloc, ar.play_state);
    freeSlice(alloc, ar.css_play_state);
}

fn freeSubAnimState(rt: *JSRuntime, alloc: std.mem.Allocator, st: *SubAnimState) {
    JS_FreeValueRT(rt, st.last_style);
    JS_FreeValueRT(rt, st.last_initials);
    let ti: usize = 0;
    while (ti < st.transitions.items.len) : (ti += 1) {
        freeTransitionRecord(rt, alloc, &st.transitions.items[ti]);
    }
    st.transitions.deinit();
    let ai: usize = 0;
    while (ai < st.animations.items.len) : (ai += 1) {
        freeCssAnimRecord(rt, alloc, &st.animations.items[ai]);
    }
    st.animations.deinit();
}

fn markSubAnimState(rt: *JSRuntime, st: *SubAnimState, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    JS_MarkValue(rt, st.last_style, mark_func);
    JS_MarkValue(rt, st.last_initials, mark_func);
    for (tr of st.transitions.items) {
        JS_MarkValue(rt, tr.anim, mark_func);
    }
    for (ar of st.animations.items) {
        JS_MarkValue(rt, ar.anim, mark_func);
    }
}

@c fn qjs_el_css_anim_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_el_css_anim_state_class_id)) {
        const data = unsafe { @as(*ElementCssAnimState, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        freeSubAnimState(rt, alloc, &data.base);
        let pi: usize = 0;
        while (pi < data.pseudos.items.len) : (pi += 1) {
            freeSlice(alloc, data.pseudos.items[pi].pseudo);
            freeSubAnimState(rt, alloc, &data.pseudos.items[pi].state);
        }
        data.pseudos.deinit();
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_el_css_anim_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_el_css_anim_state_class_id)) {
        const data = unsafe { @as(*ElementCssAnimState, @ptrCast(ptr)) };
        markSubAnimState(rt, &data.base, mark_func);
        for (*ps of data.pseudos.items) {
            markSubAnimState(rt, &ps.state, mark_func);
        }
    }
}

@c fn qjs_css_anim_engine_state_finalizer(rt: *JSRuntime, val: JSValue) {
    if (ptr := JS_GetOpaque(val, g_css_anim_engine_state_class_id)) {
        const data = unsafe { @as(*CssAnimEngineState, @ptrCast(ptr)) };
        const alloc = std.heap.c_allocator;
        JS_FreeValueRT(rt, data.state_weak_map);
        JS_FreeValueRT(rt, data.native_transition_event_ctor);
        JS_FreeValueRT(rt, data.native_animation_event_ctor);
        for (a of data.registered_animations.items) JS_FreeValueRT(rt, a);
        data.registered_animations.deinit();
        for (e of data.active_elements.items) JS_FreeValueRT(rt, e);
        data.active_elements.deinit();
        for (p of data.pending_elements.items) JS_FreeValueRT(rt, p);
        data.pending_elements.deinit();
        data.target_anim_head.deinit();
        data.target_anim_next.deinit();
        unsafe { alloc.destroy(data); }
    }
}

@c fn qjs_css_anim_engine_state_gc_mark(rt: *JSRuntime, val: JSValue, mark_func: (@c fn(rt: *JSRuntime, gp: *JSGCObjectHeader))?) {
    if (ptr := JS_GetOpaque(val, g_css_anim_engine_state_class_id)) {
        const data = unsafe { @as(*CssAnimEngineState, @ptrCast(ptr)) };
        JS_MarkValue(rt, data.state_weak_map, mark_func);
        JS_MarkValue(rt, data.native_transition_event_ctor, mark_func);
        JS_MarkValue(rt, data.native_animation_event_ctor, mark_func);
        for (a of data.registered_animations.items) JS_MarkValue(rt, a, mark_func);
        for (e of data.active_elements.items) JS_MarkValue(rt, e, mark_func);
        for (p of data.pending_elements.items) JS_MarkValue(rt, p, mark_func);
    }
}

fn getEngineState(ctx: *JSContext): (*CssAnimEngineState)? {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const holder = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_css_anim_engine_state") };
    if (jsIsException(holder)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, holder);
    if (ptr := JS_GetOpaque(holder, g_css_anim_engine_state_class_id)) {
        return unsafe { @as(*CssAnimEngineState, @ptrCast(ptr)) };
    }
    return null;
}

const ANIM_IDX_NONE: u32 = 0xFFFF_FFFF;

fn getAnimTargetKey(ctx: *JSContext, anim: JSValue): u64 {
    if (anim.tag != JS_TAG_OBJECT) return 0;
    const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
    if (jsIsException(eff)) {
        clearPendingException(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, eff);
    if (eff.tag != JS_TAG_OBJECT) return 0;
    const target = unsafe { JS_GetPropertyStr(ctx, eff, "target") };
    if (jsIsException(target)) {
        clearPendingException(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, target);
    if (target.tag != JS_TAG_OBJECT) return 0;
    return target.u.uint64;
}

fn ensureAnimTargetIndex(ctx: *JSContext, eng: *CssAnimEngineState) {
    if (!eng.target_index_dirty && eng.target_anim_next.items.len == eng.registered_animations.items.len) return;
    eng.target_anim_head.clearRetainingCapacity();
    eng.target_anim_next.clearRetainingCapacity();
    let i: usize = 0;
    while (i < eng.registered_animations.items.len) : (i += 1) {
        const anim = eng.registered_animations.items[i];
        const key = getAnimTargetKey(ctx, anim);
        if (key != 0) {
            const prev = eng.target_anim_head.get(key) ?? ANIM_IDX_NONE;
            * = eng.target_anim_next.push(prev) catch {};
            * = eng.target_anim_head.put(key, @intCast(i)) catch {};
        } else {
            * = eng.target_anim_next.push(ANIM_IDX_NONE) catch {};
        }
    }
    eng.target_index_dirty = false;
}

fn registerAnimInEngine(ctx: *JSContext, anim: JSValue) {
    if (anim.tag != JS_TAG_OBJECT) return;
    const eng = getEngineState(ctx) ?? return;
    for (existing of eng.registered_animations.items) {
        if (sameJsObj(existing, anim)) return;
    }
    const idx: u32 = @intCast(eng.registered_animations.items.len);
    * = eng.registered_animations.push(JS_DupValue(ctx, anim)) catch return;
    if (!eng.target_index_dirty && eng.target_anim_next.items.len == idx) {
        const key = getAnimTargetKey(ctx, anim);
        if (key != 0) {
            const prev = eng.target_anim_head.get(key) ?? ANIM_IDX_NONE;
            * = eng.target_anim_next.push(prev) catch {
                eng.target_index_dirty = true;
                return;
            };
            * = eng.target_anim_head.put(key, idx) catch {
                eng.target_index_dirty = true;
                return;
            };
        } else {
            * = eng.target_anim_next.push(ANIM_IDX_NONE) catch {
                eng.target_index_dirty = true;
                return;
            };
        }
    } else {
        eng.target_index_dirty = true;
    }
}

fn unregisterAnimInEngine(ctx: *JSContext, anim: JSValue) {
    const eng = getEngineState(ctx) ?? return;
    let i: usize = 0;
    while (i < eng.registered_animations.items.len) : (i += 1) {
        if (sameJsObj(eng.registered_animations.items[i], anim)) {
            if (removed := eng.registered_animations.swapRemove(i)) {
                JS_FreeValue(ctx, removed);
            }
            eng.target_index_dirty = true;
            return;
        }
    }
}

fn addActiveElement(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    for (existing of eng.active_elements.items) {
        if (sameJsObj(existing, el)) return;
    }
    * = eng.active_elements.push(JS_DupValue(ctx, el)) catch {};
}

fn removeActiveElement(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue) {
    let i: usize = 0;
    while (i < eng.active_elements.items.len) : (i += 1) {
        if (sameJsObj(eng.active_elements.items[i], el)) {
            if (removed := eng.active_elements.swapRemove(i)) {
                JS_FreeValue(ctx, removed);
            }
            return;
        }
    }
}

fn addPendingElement(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue) {
    if (el.tag != JS_TAG_OBJECT) return;
    for (existing of eng.pending_elements.items) {
        if (sameJsObj(existing, el)) return;
    }
    * = eng.pending_elements.push(JS_DupValue(ctx, el)) catch {};
}

fn getElAnimStateObj(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue): (*ElementCssAnimState)? {
    if (el.tag != JS_TAG_OBJECT) return null;
    if (eng.state_count == 0) return null;
    const direct_val = unsafe { JS_GetPropertyStr(ctx, el, "__capsurf_elAnimState") };
    if (!jsIsException(direct_val)) {
        defer JS_FreeValue(ctx, direct_val);
        if (direct_val.tag == JS_TAG_OBJECT) {
            if (ptr := JS_GetOpaque(direct_val, g_el_css_anim_state_class_id)) {
                return unsafe { @as(*ElementCssAnimState, @ptrCast(ptr)) };
            }
        }
    } else {
        clearPendingException(ctx);
    }
    if (!eng.has_unflagged_state) return null;
    if (eng.state_weak_map.tag != JS_TAG_OBJECT) return null;
    const get_fn = unsafe { JS_GetPropertyStr(ctx, eng.state_weak_map, "get") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return null;
    const st_val = callJsOneArg(ctx, get_fn, eng.state_weak_map, el);
    if (jsIsException(st_val)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, st_val);
    if (ptr := JS_GetOpaque(st_val, g_el_css_anim_state_class_id)) {
        return unsafe { @as(*ElementCssAnimState, @ptrCast(ptr)) };
    }
    return null;
}

fn getOrCreateElAnimState(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue): (*ElementCssAnimState)? {
    if (existing := getElAnimStateObj(ctx, eng, el)) return existing;
    if (el.tag != JS_TAG_OBJECT || eng.state_weak_map.tag != JS_TAG_OBJECT) return null;

    const alloc = std.heap.c_allocator;
    let data = unsafe { alloc.create(ElementCssAnimState) } catch return null;
    data.* = ElementCssAnimState{
        base: subAnimStateInit(),
        pseudos: ManagedVec<PseudoAnimState>.init(alloc),
    };

    const st_obj = JS_NewObjectClass(ctx, g_el_css_anim_state_class_id);
    if (jsIsException(st_obj)) {
        unsafe { alloc.destroy(data); }
        return null;
    }
    * = JS_SetOpaque(st_obj, data);

    const set_fn = unsafe { JS_GetPropertyStr(ctx, eng.state_weak_map, "set") };
    defer JS_FreeValue(ctx, set_fn);
    if (JS_IsFunction(ctx, set_fn)) {
        const res = callJsTwoArg(ctx, set_fn, eng.state_weak_map, el, st_obj);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
    }
    eng.state_count += 1;
    const def_res = unsafe { JS_DefinePropertyValueStr(ctx, el, "__capsurf_elAnimState", JS_DupValue(ctx, st_obj), JS_PROP_CONFIGURABLE) };
    if (def_res < 0) {
        clearPendingException(ctx);
        eng.has_unflagged_state = true;
    }
    JS_FreeValue(ctx, st_obj);
    return data;
}

fn getSubState(el_st: *ElementCssAnimState, pseudo: []const u8): (*SubAnimState)? {
    if (pseudo.len == 0) return &el_st.base;
    let idx: usize = 0;
    while (idx < el_st.pseudos.items.len) : (idx += 1) {
        if (std.mem.eql(u8, el_st.pseudos.items[idx].pseudo, pseudo)) {
            return &el_st.pseudos.items[idx].state;
        }
    }
    return null;
}

fn getOrCreateSubState(el_st: *ElementCssAnimState, pseudo: []const u8): (*SubAnimState)? {
    if (pseudo.len == 0) return &el_st.base;
    if (existing := getSubState(el_st, pseudo)) return existing;
    const alloc = std.heap.c_allocator;
    const ps_copy = dupeStr(alloc, pseudo) ?? return null;
    * = el_st.pseudos.push(PseudoAnimState{
        pseudo: ps_copy,
        state: subAnimStateInit(),
    }) catch {
        freeSlice(alloc, ps_copy);
        return null;
    };
    return &el_st.pseudos.items[el_st.pseudos.items.len - 1].state;
}

// ---------------------------------------------------------------------------
// Clock & Event Dispatch Helpers
// ---------------------------------------------------------------------------

fn getPerfNowMs(ctx: *JSContext): f64 {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const perf = unsafe { JS_GetPropertyStr(ctx, global, "performance") };
    if (!jsIsException(perf) && !jsIsNull(perf) && !jsIsUndefined(perf)) {
        defer JS_FreeValue(ctx, perf);
        const now_fn = unsafe { JS_GetPropertyStr(ctx, perf, "now") };
        if (JS_IsFunction(ctx, now_fn)) {
            const res = callJsZeroArg(ctx, now_fn, perf);
            JS_FreeValue(ctx, now_fn);
            if (!jsIsException(res)) {
                defer JS_FreeValue(ctx, res);
                let d: f64 = 0.0;
                if (jsValToDouble(ctx, res, &d)) return d;
            } else {
                clearPendingException(ctx);
            }
        } else {
            JS_FreeValue(ctx, now_fn);
        }
    } else if (jsIsException(perf)) {
        clearPendingException(ctx);
    }
    return @as(f64, @floatFromInt(getHostMilliTimestamp()));
}

@c fn qjs_reset_turn_now(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    if (eng := getEngineState(ctx)) {
        eng.has_turn_now = false;
    }
    return jsUndefined();
}

fn scheduleMicrotask(ctx: *JSContext, cb: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const qmt = unsafe { JS_GetPropertyStr(ctx, global, "queueMicrotask") };
    if (JS_IsFunction(ctx, qmt)) {
        const res = callJsOneArg(ctx, qmt, global, cb);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, qmt);
        return;
    }
    JS_FreeValue(ctx, qmt);
    const prom = unsafe { JS_GetPropertyStr(ctx, global, "Promise") };
    defer JS_FreeValue(ctx, prom);
    if (prom.tag == JS_TAG_OBJECT) {
        const res_fn = unsafe { JS_GetPropertyStr(ctx, prom, "resolve") };
        defer JS_FreeValue(ctx, res_fn);
        if (JS_IsFunction(ctx, res_fn)) {
            const p_obj = callJsZeroArg(ctx, res_fn, prom);
            if (!jsIsException(p_obj)) {
                defer JS_FreeValue(ctx, p_obj);
                const then_fn = unsafe { JS_GetPropertyStr(ctx, p_obj, "then") };
                defer JS_FreeValue(ctx, then_fn);
                if (JS_IsFunction(ctx, then_fn)) {
                    const tres = callJsOneArg(ctx, then_fn, p_obj, cb);
                    if (jsIsException(tres)) clearPendingException(ctx) else JS_FreeValue(ctx, tres);
                }
            } else {
                clearPendingException(ctx);
            }
        }
    }
}

fn getCssAnimNow(ctx: *JSContext, eng: *CssAnimEngineState): f64 {
    if (!eng.has_turn_now) {
        eng.turn_now = getPerfNowMs(ctx);
        eng.has_turn_now = true;
        const cb = unsafe { JS_NewCFunction2(ctx, qjs_reset_turn_now, "resetTurnNow", 0, JS_CFUNC_generic, 0) };
        scheduleMicrotask(ctx, cb);
        JS_FreeValue(ctx, cb);
    }
    return eng.turn_now;
}

fn bumpDomMutationEpoch(ctx: *JSContext) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const cur = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_domMutationEpoch") };
    let v: f64 = 0.0;
    if (!jsIsException(cur) && !jsIsNull(cur) && !jsIsUndefined(cur)) {
        * = jsValToDouble(ctx, cur, &v);
    } else if (jsIsException(cur)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, cur);
    * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_domMutationEpoch", jsFloat(v + 1.0)) };
}

fn dispatchCssTrustedEvent(ctx: *JSContext, el: JSValue, ev: JSValue) {
    if (el.tag != JS_TAG_OBJECT || ev.tag != JS_TAG_OBJECT) return;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const disp_trusted = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_dispatchTrustedEvent") };
    if (JS_IsFunction(ctx, disp_trusted)) {
        const res = callJsTwoArg(ctx, disp_trusted, global, el, ev);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
        JS_FreeValue(ctx, disp_trusted);
        return;
    }
    JS_FreeValue(ctx, disp_trusted);

    const disp = unsafe { JS_GetPropertyStr(ctx, el, "dispatchEvent") };
    defer JS_FreeValue(ctx, disp);
    if (JS_IsFunction(ctx, disp)) {
        const res = callJsOneArg(ctx, disp, el, ev);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
    }
}

fn fireTransitionEvent(ctx: *JSContext, el: JSValue, ev_type: []const u8, prop_name: []const u8, elapsed_sec: f64) {
    let ctor = jsUndefined();
    let free_ctor = false;
    if (eng := getEngineState(ctx)) {
        if (JS_IsFunction(ctx, eng.native_transition_event_ctor)) {
            ctor = eng.native_transition_event_ctor;
        }
    }
    if (!JS_IsFunction(ctx, ctor)) {
        const global = JS_GetGlobalObject(ctx);
        ctor = unsafe { JS_GetPropertyStr(ctx, global, "TransitionEvent") };
        JS_FreeValue(ctx, global);
        free_ctor = true;
    }
    defer if (free_ctor) JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return;

    const init_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "propertyName", newJsStr(ctx, prop_name)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "elapsedTime", jsFloat(elapsed_sec)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "pseudoElement", newJsStr(ctx, "")) };

    const type_v = newJsStr(ctx, ev_type);
    let args: [2]JSValue = [type_v, init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, type_v);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(ev)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, ev);
    dispatchCssTrustedEvent(ctx, el, ev);
}

fn fireAnimationEvent(ctx: *JSContext, el: JSValue, ev_type: []const u8, anim_name: []const u8, elapsed_sec: f64) {
    let ctor = jsUndefined();
    let free_ctor = false;
    if (eng := getEngineState(ctx)) {
        if (JS_IsFunction(ctx, eng.native_animation_event_ctor)) {
            ctor = eng.native_animation_event_ctor;
        }
    }
    if (!JS_IsFunction(ctx, ctor)) {
        const global = JS_GetGlobalObject(ctx);
        ctor = unsafe { JS_GetPropertyStr(ctx, global, "AnimationEvent") };
        JS_FreeValue(ctx, global);
        free_ctor = true;
    }
    defer if (free_ctor) JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return;

    const init_obj = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "bubbles", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "cancelable", jsBool(false)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "animationName", newJsStr(ctx, anim_name)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "elapsedTime", jsFloat(elapsed_sec)) };
    * = unsafe { JS_SetPropertyStr(ctx, init_obj, "pseudoElement", newJsStr(ctx, "")) };

    const type_v = newJsStr(ctx, ev_type);
    let args: [2]JSValue = [type_v, init_obj];
    const ev = unsafe { JS_CallConstructor(ctx, ctor, 2, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, type_v);
    JS_FreeValue(ctx, init_obj);
    if (jsIsException(ev)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, ev);
    dispatchCssTrustedEvent(ctx, el, ev);
}

// ---------------------------------------------------------------------------
// CSSTransition & CSSAnimation Classes
// ---------------------------------------------------------------------------

@c fn qjs_css_transition_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CSSTransition': Please use the 'new' operator.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const anim_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Animation") };
    defer JS_FreeValue(ctx, anim_ctor);
    if (!JS_IsFunction(ctx, anim_ctor)) {
        return webidlThrowTypeError(ctx, "Animation constructor not available");
    }

    const eff = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const tl = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let ctor_args: [2]JSValue = [eff, tl];
    const obj = unsafe { JS_CallConstructor2(ctx, anim_ctor, new_target, 2, @ptrCast(&ctor_args[0])) };
    if (jsIsException(obj)) return jsException();

    const alloc = std.heap.c_allocator;
    let prop_s: []u8 = "";
    if (argc >= 3) {
        const tp_arg = unsafe { argv[2] };
        if (!jsIsNull(tp_arg) && !jsIsUndefined(tp_arg)) {
            prop_s = jsValToDupeStr(ctx, tp_arg, alloc) ?? emptyMutU8();
        }
    }
    defer freeSlice(alloc, prop_s);

    const tp_val = newJsStr(ctx, prop_s);
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "_transitionProperty", tp_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    registerAnimInEngine(ctx, obj);
    return obj;
}

@c fn qjs_css_transition_get_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_transitionProperty") };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return newJsStr(ctx, "");
    }
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return newJsStr(ctx, "");
    }
    return v;
}

@c fn qjs_css_animation_ctor(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (jsIsUndefined(new_target)) {
        return webidlThrowTypeError(ctx, "Failed to construct 'CSSAnimation': Please use the 'new' operator.");
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const anim_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Animation") };
    defer JS_FreeValue(ctx, anim_ctor);
    if (!JS_IsFunction(ctx, anim_ctor)) {
        return webidlThrowTypeError(ctx, "Animation constructor not available");
    }

    const eff = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const tl = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    let ctor_args: [2]JSValue = [eff, tl];
    const obj = unsafe { JS_CallConstructor2(ctx, anim_ctor, new_target, 2, @ptrCast(&ctor_args[0])) };
    if (jsIsException(obj)) return jsException();

    const alloc = std.heap.c_allocator;
    let name_s: []u8 = "";
    if (argc >= 3) {
        const an_arg = unsafe { argv[2] };
        if (!jsIsNull(an_arg) && !jsIsUndefined(an_arg)) {
            name_s = jsValToDupeStr(ctx, an_arg, alloc) ?? emptyMutU8();
        }
    }
    defer freeSlice(alloc, name_s);

    const an_val = newJsStr(ctx, name_s);
    * = unsafe { JS_DefinePropertyValueStr(ctx, obj, "_animationName", an_val, JS_PROP_CONFIGURABLE | JS_PROP_WRITABLE) };
    * = unsafe { JS_SetPropertyStr(ctx, obj, "id", newJsStr(ctx, "")) };
    registerAnimInEngine(ctx, obj);
    return obj;
}

@c fn qjs_css_animation_get_name(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = argc;
    * = argv;
    if (this_val.tag != JS_TAG_OBJECT) {
        return webidlThrowTypeError(ctx, "Illegal invocation");
    }
    const v = unsafe { JS_GetPropertyStr(ctx, this_val, "_animationName") };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return newJsStr(ctx, "");
    }
    if (jsIsUndefined(v) || jsIsNull(v)) {
        JS_FreeValue(ctx, v);
        return newJsStr(ctx, "");
    }
    return v;
}

// ---------------------------------------------------------------------------
// Web Animations: animateElement, animationsFor, computeAnimatedStylesForElement
// ---------------------------------------------------------------------------

fn getDefaultDocTimeline(ctx: *JSContext): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT) {
        const tl = unsafe { JS_GetPropertyStr(ctx, doc, "timeline") };
        JS_FreeValue(ctx, doc);
        if (!jsIsException(tl) && !jsIsNull(tl) && !jsIsUndefined(tl)) return tl;
        if (jsIsException(tl)) clearPendingException(ctx) else JS_FreeValue(ctx, tl);
    } else {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
    }
    const dt_ctor = unsafe { JS_GetPropertyStr(ctx, global, "DocumentTimeline") };
    defer JS_FreeValue(ctx, dt_ctor);
    if (JS_IsFunction(ctx, dt_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const tl = unsafe { JS_CallConstructor(ctx, dt_ctor, 0, @ptrCast(&dummy[0])) };
        if (!jsIsException(tl)) return tl;
        clearPendingException(ctx);
    }
    return jsUndefined();
}

@c fn qjs_animate_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const kf = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const opts = if (argc >= 3) unsafe { argv[2] } else jsUndefined();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const kf_ctor = unsafe { JS_GetPropertyStr(ctx, global, "KeyframeEffect") };
    defer JS_FreeValue(ctx, kf_ctor);
    if (!JS_IsFunction(ctx, kf_ctor)) return webidlThrowTypeError(ctx, "KeyframeEffect not available");

    let kf_args: [3]JSValue = [el, kf, opts];
    const effect = unsafe { JS_CallConstructor(ctx, kf_ctor, 3, @ptrCast(&kf_args[0])) };
    if (jsIsException(effect)) return jsException();
    defer JS_FreeValue(ctx, effect);

    const anim_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Animation") };
    defer JS_FreeValue(ctx, anim_ctor);
    if (!JS_IsFunction(ctx, anim_ctor)) return webidlThrowTypeError(ctx, "Animation not available");

    const tl = getDefaultDocTimeline(ctx);
    defer JS_FreeValue(ctx, tl);

    let anim_args: [2]JSValue = [effect, tl];
    const anim = unsafe { JS_CallConstructor(ctx, anim_ctor, 2, @ptrCast(&anim_args[0])) };
    if (jsIsException(anim)) return jsException();

    const play_fn = unsafe { JS_GetPropertyStr(ctx, anim, "play") };
    if (JS_IsFunction(ctx, play_fn)) {
        const p_res = callJsZeroArg(ctx, play_fn, anim);
        if (jsIsException(p_res)) {
            JS_FreeValue(ctx, play_fn);
            JS_FreeValue(ctx, anim);
            return jsException();
        }
        JS_FreeValue(ctx, p_res);
    }
    JS_FreeValue(ctx, play_fn);

    registerAnimInEngine(ctx, anim);
    bumpDomMutationEpoch(ctx);
    return anim;
}

fn isAnimationRelevant(ctx: *JSContext, anim: JSValue): bool {
    if (anim.tag != JS_TAG_OBJECT) return false;
    const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
    if (jsIsException(eff)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, eff);
    if (jsIsNull(eff) || jsIsUndefined(eff) || eff.tag != JS_TAG_OBJECT) return false;

    const target = unsafe { JS_GetPropertyStr(ctx, eff, "target") };
    if (jsIsException(target)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, target);
    if (jsIsNull(target) || jsIsUndefined(target)) return false;

    const ps = unsafe { JS_GetPropertyStr(ctx, anim, "playState") };
    if (jsIsException(ps)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, ps);

    const alloc = std.heap.c_allocator;
    const ps_s = jsValToDupeStr(ctx, ps, alloc) ?? return false;
    defer freeSlice(alloc, ps_s);

    if (std.mem.eql(u8, ps_s, "running")) {
        const ct = unsafe { JS_GetPropertyStr(ctx, anim, "currentTime") };
        if (jsIsException(ct)) clearPendingException(ctx) else JS_FreeValue(ctx, ct);
        const ps2 = unsafe { JS_GetPropertyStr(ctx, anim, "playState") };
        if (!jsIsException(ps2)) {
            defer JS_FreeValue(ctx, ps2);
            if (ps2_s := jsValToDupeStr(ctx, ps2, alloc)) {
                defer freeSlice(alloc, ps2_s);
                if (std.mem.eql(u8, ps2_s, "idle")) return false;
                if (std.mem.eql(u8, ps2_s, "finished")) {
                    const fill_v = unsafe { JS_GetPropertyStr(ctx, eff, "fill") };
                    if (jsIsException(fill_v)) {
                        clearPendingException(ctx);
                        return false;
                    }
                    defer JS_FreeValue(ctx, fill_v);
                    const fs = jsValToDupeStr(ctx, fill_v, alloc) ?? return false;
                    defer freeSlice(alloc, fs);
                    return std.mem.eql(u8, fs, "forwards") || std.mem.eql(u8, fs, "both");
                }
                return true;
            }
        } else {
            clearPendingException(ctx);
        }
    }
    if (std.mem.eql(u8, ps_s, "idle")) return false;
    if (std.mem.eql(u8, ps_s, "finished")) {
        const fill_v = unsafe { JS_GetPropertyStr(ctx, eff, "fill") };
        if (jsIsException(fill_v)) {
            clearPendingException(ctx);
            return false;
        }
        defer JS_FreeValue(ctx, fill_v);
        const fs = jsValToDupeStr(ctx, fill_v, alloc) ?? return false;
        defer freeSlice(alloc, fs);
        return std.mem.eql(u8, fs, "forwards") || std.mem.eql(u8, fs, "both");
    }
    return true;
}

@c fn qjs_animations_for(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const root = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const eng = getEngineState(ctx) ?? return JS_NewArray(ctx);

    if (!eng.snapshots_initialized) {
        initCssTransitionSnapshotsImpl(ctx, eng);
    }
    if (eng.pending_elements.items.len > 0) {
        flushPendingStyleChecksImpl(ctx, eng);
    }

    const res = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    for (anim of eng.registered_animations.items) {
        if (!isAnimationRelevant(ctx, anim)) continue;
        if (jsIsNull(root) || jsIsUndefined(root)) {
            * = JS_SetPropertyUint32(ctx, res, out_idx, JS_DupValue(ctx, anim));
            out_idx += 1;
            continue;
        }
        const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
        if (jsIsException(eff)) {
            clearPendingException(ctx);
            continue;
        }
        const target = unsafe { JS_GetPropertyStr(ctx, eff, "target") };
        JS_FreeValue(ctx, eff);
        if (jsIsException(target)) {
            clearPendingException(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, target);

        let matched = sameJsObj(root, target);
        if (!matched && root.tag == JS_TAG_OBJECT) {
            const cont_fn = unsafe { JS_GetPropertyStr(ctx, root, "contains") };
            if (JS_IsFunction(ctx, cont_fn)) {
                const c_res = callJsOneArg(ctx, cont_fn, root, target);
                if (!jsIsException(c_res)) {
                    matched = jsToBool(ctx, c_res);
                    JS_FreeValue(ctx, c_res);
                } else {
                    clearPendingException(ctx);
                }
            }
            JS_FreeValue(ctx, cont_fn);
        }
        if (matched) {
            * = JS_SetPropertyUint32(ctx, res, out_idx, JS_DupValue(ctx, anim));
            out_idx += 1;
        }
    }
    return res;
}

fn mapGetStr(ctx: *JSContext, alloc: std.mem.Allocator, map_val: JSValue, key: []const u8): ([]u8)? {
    if (map_val.tag != JS_TAG_OBJECT) return null;
    const get_fn = unsafe { JS_GetPropertyStr(ctx, map_val, "get") };
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return null;
    const k_js = newJsStr(ctx, key);
    const v = callJsOneArg(ctx, get_fn, map_val, k_js);
    JS_FreeValue(ctx, k_js);
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return null;
    return jsValToDupeStr(ctx, v, alloc);
}

fn resolveVarString(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    raw: []const u8,
    result_obj: JSValue,
    underlying_map: JSValue,
    depth: u32,
): ([]u8)? {
    if (depth > 8 || std.mem.indexOf(u8, raw, "var(") == null) return dupeStr(alloc, raw);
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < raw.len) {
        const idx_opt = std.mem.indexOfPos(u8, raw, i, "var(");
        if (idx_opt == null) {
            * = out.appendSlice(raw[i..raw.len]) catch {};
            break;
        }
        const idx = idx_opt.?;
        * = out.appendSlice(raw[i..idx]) catch {};
        let j = idx + 4;
        let d: usize = 1;
        let comma: usize? = null;
        while (j < raw.len && d > 0) : (j += 1) {
            const ch = raw[j];
            if (ch == '(') {
                d += 1;
            } else if (ch == ')') {
                d -= 1;
                if (d == 0) {
                    j += 1;
                    break;
                }
            } else if (ch == ',' && d == 1 && comma == null) {
                comma = j;
            }
        }
        if (d != 0) {
            * = out.appendSlice(raw[idx..raw.len]) catch {};
            break;
        }
        const name_end = comma ?? (j - 1);
        const var_name = trimAscii(raw[idx + 4 .. name_end]);

        let resolved: ([]u8)? = null;
        if (result_obj.tag == JS_TAG_OBJECT) {
            if (name_c := dupeZStr(alloc, var_name)) {
                defer unsafe { alloc.free(name_c); }
                const rv = unsafe { JS_GetPropertyStr(ctx, result_obj, name_c.ptr) };
                if (!jsIsException(rv) && !jsIsUndefined(rv) && !jsIsNull(rv)) {
                    resolved = jsValToDupeStr(ctx, rv, alloc);
                } else if (jsIsException(rv)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, rv);
            }
        }
        if (resolved == null && underlying_map.tag == JS_TAG_OBJECT) {
            resolved = mapGetStr(ctx, alloc, underlying_map, var_name);
        }
        if (resolved == null && std.mem.startsWith(u8, var_name, "--")) {
            if (reg_info := getRegisteredAnimProp(ctx, alloc, var_name)) {
                let info = reg_info;
                defer freeRegisteredPropInfo(alloc, &info);
                if (info.has_initial) resolved = dupeStr(alloc, info.initial_value);
            }
        }
        if (r_val := resolved) {
            defer freeSlice(alloc, r_val);
            if (r_val.len > 0) {
                if (std.mem.indexOf(u8, r_val, "var(") != null) {
                    if (sub := resolveVarString(ctx, alloc, r_val, result_obj, underlying_map, depth + 1)) {
                        defer freeSlice(alloc, sub);
                        * = out.appendSlice(sub) catch {};
                    }
                } else {
                    * = out.appendSlice(r_val) catch {};
                }
                i = j;
                continue;
            }
        }
        if (c_pos := comma) {
            const fb = trimAscii(raw[c_pos + 1 .. j - 1]);
            if (sub_fb := resolveVarString(ctx, alloc, fb, result_obj, underlying_map, depth + 1)) {
                defer freeSlice(alloc, sub_fb);
                * = out.appendSlice(sub_fb) catch {};
            }
            i = j;
            continue;
        }
        out.deinit();
        return dupeStr(alloc, raw);
    }
    return out.toOwnedSlice() catch null;
}

fn getElFontSizePx(ctx: *JSContext, result_obj: JSValue, underlying_map: JSValue): f64 {
    const alloc = std.heap.c_allocator;
    let fs_str: ([]u8)? = null;
    if (result_obj.tag == JS_TAG_OBJECT) {
        const rv = unsafe { JS_GetPropertyStr(ctx, result_obj, "font-size") };
        if (!jsIsException(rv) && !jsIsUndefined(rv) && !jsIsNull(rv)) {
            fs_str = jsValToDupeStr(ctx, rv, alloc);
        } else if (jsIsException(rv)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, rv);
    }
    if (fs_str == null && underlying_map.tag == JS_TAG_OBJECT) {
        fs_str = mapGetStr(ctx, alloc, underlying_map, "font-size");
    }
    if (fs := fs_str) {
        defer freeSlice(alloc, fs);
        const t = trimAscii(fs);
        if (endsWithIgnoreCase(t, "px") && t.len > 2) {
            if (v := parseF64(t[0 .. t.len - 2])) return v;
        }
    }
    return 16.0;
}

@tls let g_in_parent_computed_prop: bool = false;
@tls let g_in_allow_size_kw: bool = false;

struct AllowSizeKwElCacheEntry {
    ctx_ptr: usize = 0,
    el_u64: u64 = 0,
    el_nid: i32 = 0,
    dom_epoch: f64 = -1.0,
    cssom_epoch: f64 = -1.0,
    result: bool = false,
    valid: bool = false,
}

struct AllowSizeKwSheetCacheEntry {
    ctx_ptr: usize = 0,
    doc_u64: u64 = 0,
    cssom_epoch: f64 = -1.0,
    has_isz: bool = false,
    valid: bool = false,
}

const ALLOW_SIZE_KW_EL_CACHE_CAP: usize = 64;
const ALLOW_SIZE_KW_SHEET_CACHE_CAP: usize = 8;
@tls let g_allow_size_kw_cache_inited: bool = false;
@tls let g_allow_size_kw_el_cache: [64]AllowSizeKwElCacheEntry = undefined;
@tls let g_allow_size_kw_sheet_cache: [8]AllowSizeKwSheetCacheEntry = undefined;
@tls let g_allow_size_kw_sheet_next: usize = 0;

fn ensureAllowSizeKwCaches() {
    if (g_allow_size_kw_cache_inited) return;
    let i: usize = 0;
    while (i < ALLOW_SIZE_KW_EL_CACHE_CAP) : (i += 1) {
        g_allow_size_kw_el_cache[i] = AllowSizeKwElCacheEntry{};
    }
    let j: usize = 0;
    while (j < ALLOW_SIZE_KW_SHEET_CACHE_CAP) : (j += 1) {
        g_allow_size_kw_sheet_cache[j] = AllowSizeKwSheetCacheEntry{};
    }
    g_allow_size_kw_sheet_next = 0;
    g_allow_size_kw_cache_inited = true;
}

fn containsIgnoreCaseAscii(haystack: []const u8, needle_lower: []const u8): bool {
    if (needle_lower.len == 0) return true;
    if (haystack.len < needle_lower.len) return false;
    const last = haystack.len - needle_lower.len;
    const first = needle_lower[0];
    let i: usize = 0;
    while (i <= last) : (i += 1) {
        if (toLowerChar(haystack[i]) == first) {
            let j: usize = 1;
            while (j < needle_lower.len && toLowerChar(haystack[i + j]) == needle_lower[j]) : (j += 1) {}
            if (j == needle_lower.len) return true;
        }
    }
    return false;
}

fn jsValContainsInterpolateSize(ctx: *JSContext, v: JSValue): bool {
    if (v.tag != JS_TAG_STRING) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, ptr);
    if (len < 16) return false;
    const s = unsafe { ptr.?[0..len] };
    return containsIgnoreCaseAscii(s, "interpolate-size");
}

fn getGlobalEpochF64(ctx: *JSContext, global: JSValue, prop_name: [*:0]const u8): f64 {
    const v = unsafe { JS_GetPropertyStr(ctx, global, prop_name) };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return 0.0;
    }
    defer JS_FreeValue(ctx, v);
    let d: f64 = 0.0;
    if (jsValToDouble(ctx, v, &d)) return d;
    return 0.0;
}

fn getElementNidI32(ctx: *JSContext, el: JSValue): i32 {
    const v = unsafe { JS_GetPropertyStr(ctx, el, "_nid") };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return 0;
    }
    defer JS_FreeValue(ctx, v);
    let d: f64 = 0.0;
    if (v.tag == JS_TAG_INT && jsValToDouble(ctx, v, &d)) {
        return @as(i32, @intFromFloat(d));
    }
    return 0;
}

fn sheetObjContainsInterpolateSize(ctx: *JSContext, sheet: JSValue, allow_load: bool): bool {
    if (sheet.tag != JS_TAG_OBJECT) return false;
    const dis_v = unsafe { JS_GetPropertyStr(ctx, sheet, "disabled") };
    if (jsIsException(dis_v)) {
        clearPendingException(ctx);
    } else {
        const is_dis = jsToBool(ctx, dis_v);
        JS_FreeValue(ctx, dis_v);
        if (is_dis) return false;
    }

    const ct = unsafe { JS_GetPropertyStr(ctx, sheet, "_cascadeCssText") };
    if (jsIsException(ct)) {
        clearPendingException(ctx);
    } else {
        defer JS_FreeValue(ctx, ct);
        if (ct.tag == JS_TAG_STRING) {
            if (jsValContainsInterpolateSize(ctx, ct)) return true;
            let ct_len: usize = 0;
            const ct_ptr = JS_ToCStringLen2(ctx, &ct_len, ct, 0);
            if (ct_ptr != null) {
                JS_FreeCString(ctx, ct_ptr);
                if (ct_len > 0) return false;
            } else {
                clearPendingException(ctx);
            }
        }
    }

    if (allow_load) {
        const load_fn = unsafe { JS_GetPropertyStr(ctx, sheet, "_loadLinkSheet") };
        if (jsIsException(load_fn)) {
            clearPendingException(ctx);
        } else {
            defer JS_FreeValue(ctx, load_fn);
            if (JS_IsFunction(ctx, load_fn)) {
                const lr = callJsZeroArg(ctx, load_fn, sheet);
                if (jsIsException(lr)) {
                    clearPendingException(ctx);
                } else {
                    JS_FreeValue(ctx, lr);
                }
                const ct2 = unsafe { JS_GetPropertyStr(ctx, sheet, "_cascadeCssText") };
                if (jsIsException(ct2)) {
                    clearPendingException(ctx);
                } else {
                    defer JS_FreeValue(ctx, ct2);
                    if (jsValContainsInterpolateSize(ctx, ct2)) return true;
                }
            }
        }
    }
    return false;
}

fn styleNodesMayHaveInterpolateSize(ctx: *JSContext, global: JSValue, style_nodes: JSValue): bool {
    const ua_css = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_tty_ua_css_text") };
    if (jsIsException(ua_css)) {
        clearPendingException(ctx);
    } else {
        defer JS_FreeValue(ctx, ua_css);
        if (jsValContainsInterpolateSize(ctx, ua_css)) return true;
    }

    const ext_css = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_external_css_text") };
    if (jsIsException(ext_css)) {
        clearPendingException(ctx);
    } else {
        defer JS_FreeValue(ctx, ext_css);
        if (jsValContainsInterpolateSize(ctx, ext_css)) return true;
    }

    if (style_nodes.tag != JS_TAG_OBJECT) return false;
    const len_v = unsafe { JS_GetPropertyStr(ctx, style_nodes, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len || len_f <= 0.0) return false;

    const count: u32 = @as(u32, @intFromFloat(len_f));
    let i: u32 = 0;
    while (i < count) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, style_nodes, i);
        if (jsIsException(sn) || sn.tag != JS_TAG_OBJECT) {
            if (jsIsException(sn)) clearPendingException(ctx) else JS_FreeValue(ctx, sn);
            continue;
        }
        defer JS_FreeValue(ctx, sn);

        const txt_v = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
        if (jsIsException(txt_v)) {
            clearPendingException(ctx);
        } else {
            const hit_txt = jsValContainsInterpolateSize(ctx, txt_v);
            JS_FreeValue(ctx, txt_v);
            if (hit_txt) return true;
        }

        const sh1 = unsafe { JS_GetPropertyStr(ctx, sn, "_sheet") };
        if (jsIsException(sh1)) {
            clearPendingException(ctx);
        } else {
            const hit_sh1 = sheetObjContainsInterpolateSize(ctx, sh1, false);
            JS_FreeValue(ctx, sh1);
            if (hit_sh1) return true;
        }

        const sh2 = unsafe { JS_GetPropertyStr(ctx, sn, "sheet") };
        if (jsIsException(sh2)) {
            clearPendingException(ctx);
        } else {
            const hit_sh2 = sheetObjContainsInterpolateSize(ctx, sh2, true);
            JS_FreeValue(ctx, sh2);
            if (hit_sh2) return true;
        }
    }
    return false;
}

fn getParentComputedProp(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, prop: []const u8): ([]u8)? {
    if (g_in_parent_computed_prop) return null;
    g_in_parent_computed_prop = true;
    defer g_in_parent_computed_prop = false;

    if (el.tag != JS_TAG_OBJECT) return null;
    const p_el = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
    if (jsIsException(p_el)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, p_el);
    if (p_el.tag != JS_TAG_OBJECT) return null;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return null;

    const cs = callJsOneArg(ctx, gcs, global, p_el);
    if (jsIsException(cs)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag != JS_TAG_OBJECT) return null;

    const gpv = unsafe { JS_GetPropertyStr(ctx, cs, "getPropertyValue") };
    defer JS_FreeValue(ctx, gpv);
    if (!JS_IsFunction(ctx, gpv)) return null;

    const p_js = newJsStr(ctx, prop);
    const pv = callJsOneArg(ctx, gpv, cs, p_js);
    JS_FreeValue(ctx, p_js);
    if (jsIsException(pv)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, pv);
    if (jsIsNull(pv) || jsIsUndefined(pv)) return null;
    const s = jsValToDupeStr(ctx, pv, alloc) ?? return null;
    const t = trimAscii(s);
    if (t.len == 0) {
        freeSlice(alloc, s);
        return null;
    }
    const out = dupeStr(alloc, t);
    freeSlice(alloc, s);
    return out;
}

fn getOwnDeclaredInterpolateSize(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global: JSValue,
    map_ctor: JSValue,
    style_nodes: JSValue,
    use_sheets: bool,
    collect_fn: JSValue,
    parse_decl_fn: JSValue,
    style_attr_key: JSValue,
    el: JSValue,
): ([]u8)? {
    if (el.tag != JS_TAG_OBJECT || !JS_IsFunction(ctx, map_ctor)) return null;

    let inline_attr = jsUndefined();
    let has_inline_style = false;
    if (JS_IsFunction(ctx, parse_decl_fn)) {
        const get_attr = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
        if (jsIsException(get_attr)) {
            clearPendingException(ctx);
        } else {
            defer JS_FreeValue(ctx, get_attr);
            if (JS_IsFunction(ctx, get_attr)) {
                const attr_v = callJsOneArg(ctx, get_attr, el, style_attr_key);
                if (jsIsException(attr_v)) {
                    clearPendingException(ctx);
                } else if (attr_v.tag == JS_TAG_STRING) {
                    inline_attr = attr_v;
                    has_inline_style = true;
                } else {
                    JS_FreeValue(ctx, attr_v);
                }
            }
        }
    }
    defer JS_FreeValue(ctx, inline_attr);

    if (!use_sheets) {
        if (!has_inline_style || !jsValContainsInterpolateSize(ctx, inline_attr)) return null;
    }

    let dummy: [1]JSValue = [jsUndefined()];
    const own_map = unsafe { JS_CallConstructor(ctx, map_ctor, 0, @ptrCast(&dummy[0])) };
    if (jsIsException(own_map)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, own_map);
    if (own_map.tag != JS_TAG_OBJECT) return null;

    if (use_sheets && style_nodes.tag == JS_TAG_OBJECT && JS_IsFunction(ctx, collect_fn)) {
        const j_empty = newJsStr(ctx, "");
        defer JS_FreeValue(ctx, j_empty);
        let ce_args: [4]JSValue = [el, style_nodes, j_empty, own_map];
        const r = unsafe { JS_Call(ctx, collect_fn, global, 4, @ptrCast(&ce_args[0])) };
        if (jsIsException(r)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, r);
        }
    }

    if (has_inline_style && JS_IsFunction(ctx, parse_decl_fn)) {
        let pd_args: [3]JSValue = [el, inline_attr, own_map];
        const pr = unsafe { JS_Call(ctx, parse_decl_fn, global, 3, @ptrCast(&pd_args[0])) };
        if (jsIsException(pr)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, pr);
        }
    }

    return mapGetStr(ctx, alloc, own_map, "interpolate-size");
}

fn resolveAllowSizeKeywords(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, style_map: JSValue): bool {
    if (g_in_allow_size_kw) return false;
    g_in_allow_size_kw = true;
    defer g_in_allow_size_kw = false;

    // Fast path: only trust "allow-keywords" from style_map.
    // A "numeric-only" value in style_map / raw computed cache may be a
    // default-filled initial value rather than an explicit declaration, so we
    // must check each element's own declarations before stopping inheritance.
    if (isz := mapGetStr(ctx, alloc, style_map, "interpolate-size")) {
        defer freeSlice(alloc, isz);
        const t = trimAscii(isz);
        if (eqlIgnoreCase(t, "allow-keywords")) return true;
    }
    if (el.tag != JS_TAG_OBJECT) return false;

    ensureAllowSizeKwCaches();

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ctx_ptr: usize = unsafe { @intFromPtr(ctx) };
    const el_u64: u64 = el.u.uint64;
    const el_nid: i32 = getElementNidI32(ctx, el);
    const cur_dom_epoch: f64 = getGlobalEpochF64(ctx, global, "__capsurf_domMutationEpoch");
    const cur_cssom_epoch: f64 = getGlobalEpochF64(ctx, global, "__capsurf_cssom_epoch");

    // Layer 1: O(1) direct-mapped per-element cache keyed by (ctx, el, nid, domEpoch, cssomEpoch)
    const el_slot_idx: usize = @as(usize, @truncate((el_u64 >> 4) ^ @as(u64, @intCast(if (el_nid >= 0) el_nid else 0)))) & (ALLOW_SIZE_KW_EL_CACHE_CAP - 1);
    const cached_el = g_allow_size_kw_el_cache[el_slot_idx];
    if (cached_el.valid &&
        cached_el.ctx_ptr == ctx_ptr &&
        cached_el.el_u64 == el_u64 &&
        cached_el.el_nid == el_nid &&
        cached_el.dom_epoch == cur_dom_epoch &&
        cached_el.cssom_epoch == cur_cssom_epoch)
    {
        return cached_el.result;
    }

    // Layer 2: Lightweight ancestor scan for inline `interpolate-size` + main-document check
    const style_attr_key = newJsStr(ctx, "style");
    defer JS_FreeValue(ctx, style_attr_key);

    let any_inline_isz = false;
    let top_u64: u64 = el_u64;
    {
        let scan_cur = JS_DupValue(ctx, el);
        let scan_depth: usize = 0;
        while (scan_cur.tag == JS_TAG_OBJECT && scan_depth < 64) : (scan_depth += 1) {
            top_u64 = scan_cur.u.uint64;
            if (!any_inline_isz) {
                const ga = unsafe { JS_GetPropertyStr(ctx, scan_cur, "getAttribute") };
                if (jsIsException(ga)) {
                    clearPendingException(ctx);
                } else {
                    defer JS_FreeValue(ctx, ga);
                    if (JS_IsFunction(ctx, ga)) {
                        const av = callJsOneArg(ctx, ga, scan_cur, style_attr_key);
                        if (jsIsException(av)) {
                            clearPendingException(ctx);
                        } else {
                            if (jsValContainsInterpolateSize(ctx, av)) any_inline_isz = true;
                            JS_FreeValue(ctx, av);
                        }
                    }
                }
            }
            const next = unsafe { JS_GetPropertyStr(ctx, scan_cur, "parentElement") };
            JS_FreeValue(ctx, scan_cur);
            if (jsIsException(next)) {
                clearPendingException(ctx);
                scan_cur = jsNull();
                break;
            }
            scan_cur = next;
        }
        JS_FreeValue(ctx, scan_cur);
    }

    let in_main_doc = false;
    let doc_u64: u64 = 0;
    {
        let doc = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
        if (jsIsException(doc)) {
            clearPendingException(ctx);
            doc = jsNull();
        }
        if (doc.tag != JS_TAG_OBJECT) {
            JS_FreeValue(ctx, doc);
            doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
            if (jsIsException(doc)) {
                clearPendingException(ctx);
                doc = jsNull();
            }
        }
        defer JS_FreeValue(ctx, doc);
        if (doc.tag == JS_TAG_OBJECT) {
            doc_u64 = doc.u.uint64;
            const doc_el = unsafe { JS_GetPropertyStr(ctx, doc, "documentElement") };
            if (jsIsException(doc_el)) {
                clearPendingException(ctx);
            } else {
                defer JS_FreeValue(ctx, doc_el);
                if (doc_el.tag == JS_TAG_OBJECT && doc_el.u.uint64 == top_u64) {
                    in_main_doc = true;
                }
            }
        }
    }

    let sheets_have_isz = false;
    let sheet_cache_hit = false;
    if (in_main_doc) {
        let si: usize = 0;
        while (si < ALLOW_SIZE_KW_SHEET_CACHE_CAP) : (si += 1) {
            const sc = g_allow_size_kw_sheet_cache[si];
            if (sc.valid && sc.ctx_ptr == ctx_ptr && sc.doc_u64 == doc_u64 && sc.cssom_epoch == cur_cssom_epoch) {
                sheets_have_isz = sc.has_isz;
                sheet_cache_hit = true;
                break;
            }
        }
    }

    let style_nodes = jsNull();
    defer JS_FreeValue(ctx, style_nodes);

    if (!sheet_cache_hit) {
        const get_sn_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_getStyleNodesForElement") };
        defer JS_FreeValue(ctx, get_sn_fn);
        if (JS_IsFunction(ctx, get_sn_fn)) {
            const sn_res = callJsOneArg(ctx, get_sn_fn, global, el);
            if (jsIsException(sn_res)) {
                clearPendingException(ctx);
            } else {
                JS_FreeValue(ctx, style_nodes);
                style_nodes = sn_res;
            }
        }
        sheets_have_isz = styleNodesMayHaveInterpolateSize(ctx, global, style_nodes);
        if (in_main_doc) {
            let updated = false;
            let si: usize = 0;
            while (si < ALLOW_SIZE_KW_SHEET_CACHE_CAP) : (si += 1) {
                if (g_allow_size_kw_sheet_cache[si].valid &&
                    g_allow_size_kw_sheet_cache[si].ctx_ptr == ctx_ptr &&
                    g_allow_size_kw_sheet_cache[si].doc_u64 == doc_u64)
                {
                    g_allow_size_kw_sheet_cache[si].cssom_epoch = cur_cssom_epoch;
                    g_allow_size_kw_sheet_cache[si].has_isz = sheets_have_isz;
                    updated = true;
                    break;
                }
            }
            if (!updated) {
                const idx = g_allow_size_kw_sheet_next & (ALLOW_SIZE_KW_SHEET_CACHE_CAP - 1);
                g_allow_size_kw_sheet_next +%= 1;
                g_allow_size_kw_sheet_cache[idx] = AllowSizeKwSheetCacheEntry{
                    ctx_ptr: ctx_ptr,
                    doc_u64: doc_u64,
                    cssom_epoch: cur_cssom_epoch,
                    has_isz: sheets_have_isz,
                    valid: true,
                };
            }
        }
    }

    if (!sheets_have_isz && !any_inline_isz) {
        g_allow_size_kw_el_cache[el_slot_idx] = AllowSizeKwElCacheEntry{
            ctx_ptr: ctx_ptr,
            el_u64: el_u64,
            el_nid: el_nid,
            dom_epoch: cur_dom_epoch,
            cssom_epoch: cur_cssom_epoch,
            result: false,
            valid: true,
        };
        return false;
    }

    // Layer 3: Exact resolution (only when sheets or inline styles actually contain `interpolate-size`)
    if (sheets_have_isz && style_nodes.tag != JS_TAG_OBJECT) {
        const get_sn_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_getStyleNodesForElement") };
        defer JS_FreeValue(ctx, get_sn_fn);
        if (JS_IsFunction(ctx, get_sn_fn)) {
            const sn_res = callJsOneArg(ctx, get_sn_fn, global, el);
            if (jsIsException(sn_res)) {
                clearPendingException(ctx);
            } else {
                JS_FreeValue(ctx, style_nodes);
                style_nodes = sn_res;
            }
        }
    }

    const map_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Map") };
    defer JS_FreeValue(ctx, map_ctor);
    const collect_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_collectElementOwnDeclarations") };
    defer JS_FreeValue(ctx, collect_fn);
    const parse_decl_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_parseDeclarationsBlockInto") };
    defer JS_FreeValue(ctx, parse_decl_fn);

    let resolved = false;
    let cur = JS_DupValue(ctx, el);
    let depth: usize = 0;
    while (cur.tag == JS_TAG_OBJECT && depth < 64) : (depth += 1) {
        if (own_isz := getOwnDeclaredInterpolateSize(ctx, alloc, global, map_ctor, style_nodes, sheets_have_isz, collect_fn, parse_decl_fn, style_attr_key, cur)) {
            defer freeSlice(alloc, own_isz);
            const t = trimAscii(own_isz);
            if (eqlIgnoreCase(t, "allow-keywords")) {
                resolved = true;
                break;
            }
            if (eqlIgnoreCase(t, "numeric-only") || eqlIgnoreCase(t, "initial")) {
                resolved = false;
                break;
            }
            if (!eqlIgnoreCase(t, "inherit") && !eqlIgnoreCase(t, "unset") && t.len > 0) {
                const raw_map = getRawComputedMapReadonly(ctx, cur, "");
                defer JS_FreeValue(ctx, raw_map);
                if (raw_map.tag == JS_TAG_OBJECT) {
                    if (r_isz := mapGetStr(ctx, alloc, raw_map, "interpolate-size")) {
                        defer freeSlice(alloc, r_isz);
                        const rt = trimAscii(r_isz);
                        if (eqlIgnoreCase(rt, "allow-keywords")) {
                            resolved = true;
                            break;
                        }
                        if (eqlIgnoreCase(rt, "numeric-only") || eqlIgnoreCase(rt, "initial")) {
                            resolved = false;
                            break;
                        }
                    }
                }
            }
        }
        const next = unsafe { JS_GetPropertyStr(ctx, cur, "parentElement") };
        JS_FreeValue(ctx, cur);
        if (jsIsException(next)) {
            clearPendingException(ctx);
            cur = jsNull();
            break;
        }
        cur = next;
    }
    JS_FreeValue(ctx, cur);

    g_allow_size_kw_el_cache[el_slot_idx] = AllowSizeKwElCacheEntry{
        ctx_ptr: ctx_ptr,
        el_u64: el_u64,
        el_nid: el_nid,
        dom_epoch: cur_dom_epoch,
        cssom_epoch: cur_cssom_epoch,
        result: resolved,
        valid: true,
    };
    return resolved;
}

fn formatPxStr(alloc: std.mem.Allocator, v: f64): ([]u8)? {
    const num_s = formatAnimNum(alloc, v) ?? return null;
    defer freeSlice(alloc, num_s);
    let buf = OwnedBytes.init(alloc);
    buf.appendSlice(num_s) catch {
        buf.deinit();
        return null;
    };
    buf.appendSlice("px") catch {
        buf.deinit();
        return null;
    };
    return buf.toOwnedSlice() catch null;
}

fn getElTagLower(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): ([]u8)? {
    if (el.tag != JS_TAG_OBJECT) return null;
    const tv = unsafe { JS_GetPropertyStr(ctx, el, "tagName") };
    if (jsIsException(tv)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, tv);
    let s = jsValToDupeStr(ctx, tv, alloc) ?? return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] += 32;
    }
    return s;
}

fn resolveElFontSizePxForTag(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, style_map: JSValue, tag: []const u8): f64 {
    if (style_map.tag == JS_TAG_OBJECT) {
        if (fs := mapGetStr(ctx, alloc, style_map, "font-size")) {
            defer freeSlice(alloc, fs);
            const t = trimAscii(fs);
            if (endsWithIgnoreCase(t, "px") && t.len > 2) {
                if (v := parseF64(t[0 .. t.len - 2])) return v;
            }
        }
    }
    if (el.tag == JS_TAG_OBJECT) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
        defer JS_FreeValue(ctx, gcs);
        if (JS_IsFunction(ctx, gcs)) {
            const cs = callJsOneArg(ctx, gcs, global, el);
            if (jsIsException(cs)) {
                clearPendingException(ctx);
            } else {
                defer JS_FreeValue(ctx, cs);
                if (cs.tag == JS_TAG_OBJECT) {
                    const fv = unsafe { JS_GetPropertyStr(ctx, cs, "fontSize") };
                    if (jsIsException(fv)) {
                        clearPendingException(ctx);
                    } else {
                        defer JS_FreeValue(ctx, fv);
                        if (fs := jsValToDupeStr(ctx, fv, alloc)) {
                            defer freeSlice(alloc, fs);
                            const t = trimAscii(fs);
                            if (endsWithIgnoreCase(t, "px") && t.len > 2) {
                                if (v := parseF64(t[0 .. t.len - 2])) return v;
                            }
                        }
                    }
                }
            }
        }
    }
    if (std.mem.eql(u8, tag, "h1")) return 32.0;
    if (std.mem.eql(u8, tag, "h2")) return 24.0;
    if (std.mem.eql(u8, tag, "h3")) return 18.72;
    if (std.mem.eql(u8, tag, "h4")) return 16.0;
    if (std.mem.eql(u8, tag, "h5")) return 13.28;
    if (std.mem.eql(u8, tag, "h6")) return 10.72;
    return 16.0;
}

fn resolveHtml5UaDefaultProp(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    prop: []const u8,
    style_map: JSValue,
): ([]u8)? {
    const tag = getElTagLower(ctx, alloc, el) ?? return null;
    defer freeSlice(alloc, tag);

    if (eqlIgnoreCase(prop, "font-size")) {
        if (std.mem.eql(u8, tag, "h1")) return dupeStr(alloc, "32px");
        if (std.mem.eql(u8, tag, "h2")) return dupeStr(alloc, "24px");
        if (std.mem.eql(u8, tag, "h3")) return dupeStr(alloc, "18.72px");
        if (std.mem.eql(u8, tag, "h4")) return dupeStr(alloc, "16px");
        if (std.mem.eql(u8, tag, "h5")) return dupeStr(alloc, "13.28px");
        if (std.mem.eql(u8, tag, "h6")) return dupeStr(alloc, "10.72px");
        return null;
    }

    if (eqlIgnoreCase(prop, "margin-top") || eqlIgnoreCase(prop, "margin-bottom")) {
        if (std.mem.eql(u8, tag, "body") || std.mem.eql(u8, tag, "hr")) {
            return dupeStr(alloc, "8px");
        }
        const fs_px = resolveElFontSizePxForTag(ctx, alloc, el, style_map, tag);
        if (std.mem.eql(u8, tag, "h1")) return formatPxStr(alloc, 0.67 * fs_px);
        if (std.mem.eql(u8, tag, "h2")) return formatPxStr(alloc, 0.83 * fs_px);
        if (std.mem.eql(u8, tag, "h3")) return formatPxStr(alloc, 1.0 * fs_px);
        if (std.mem.eql(u8, tag, "h4")) return formatPxStr(alloc, 1.33 * fs_px);
        if (std.mem.eql(u8, tag, "h5")) return formatPxStr(alloc, 1.67 * fs_px);
        if (std.mem.eql(u8, tag, "h6")) return formatPxStr(alloc, 2.33 * fs_px);
        if (std.mem.eql(u8, tag, "p") || std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "ol") ||
            std.mem.eql(u8, tag, "blockquote") || std.mem.eql(u8, tag, "figure") ||
            std.mem.eql(u8, tag, "dl") || std.mem.eql(u8, tag, "pre"))
        {
            return formatPxStr(alloc, 1.0 * fs_px);
        }
        return null;
    }

    if (eqlIgnoreCase(prop, "margin-left") || eqlIgnoreCase(prop, "margin-right")) {
        if (std.mem.eql(u8, tag, "body")) return dupeStr(alloc, "8px");
        if (std.mem.eql(u8, tag, "blockquote") || std.mem.eql(u8, tag, "figure")) return dupeStr(alloc, "40px");
        return null;
    }

    if (eqlIgnoreCase(prop, "padding-left")) {
        if (std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "ol") || std.mem.eql(u8, tag, "menu") || std.mem.eql(u8, tag, "dir")) {
            return dupeStr(alloc, "40px");
        }
        return null;
    }

    if (eqlIgnoreCase(prop, "border-top-width")) {
        if (std.mem.eql(u8, tag, "hr")) return dupeStr(alloc, "1px");
        return null;
    }

    if (eqlIgnoreCase(prop, "font-weight")) {
        if (std.mem.eql(u8, tag, "h1") || std.mem.eql(u8, tag, "h2") || std.mem.eql(u8, tag, "h3") ||
            std.mem.eql(u8, tag, "h4") || std.mem.eql(u8, tag, "h5") || std.mem.eql(u8, tag, "h6") ||
            std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "th"))
        {
            return dupeStr(alloc, "700");
        }
        return null;
    }

    if (eqlIgnoreCase(prop, "font-style")) {
        if (std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") || std.mem.eql(u8, tag, "cite") ||
            std.mem.eql(u8, tag, "var") || std.mem.eql(u8, tag, "dfn") || std.mem.eql(u8, tag, "address"))
        {
            return dupeStr(alloc, "italic");
        }
        return null;
    }

    if (eqlIgnoreCase(prop, "display")) {
        if (std.mem.eql(u8, tag, "head") || std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "script") ||
            std.mem.eql(u8, tag, "meta") || std.mem.eql(u8, tag, "link") || std.mem.eql(u8, tag, "title") ||
            std.mem.eql(u8, tag, "template") || std.mem.eql(u8, tag, "param") || std.mem.eql(u8, tag, "track") ||
            std.mem.eql(u8, tag, "source") || std.mem.eql(u8, tag, "noscript") || std.mem.eql(u8, tag, "datalist"))
        {
            return dupeStr(alloc, "none");
        }
        if (std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "abbr") || std.mem.eql(u8, tag, "b") ||
            std.mem.eql(u8, tag, "bdi") || std.mem.eql(u8, tag, "bdo") || std.mem.eql(u8, tag, "cite") ||
            std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "data") || std.mem.eql(u8, tag, "dfn") ||
            std.mem.eql(u8, tag, "em") || std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "kbd") ||
            std.mem.eql(u8, tag, "mark") || std.mem.eql(u8, tag, "q") || std.mem.eql(u8, tag, "s") ||
            std.mem.eql(u8, tag, "samp") || std.mem.eql(u8, tag, "small") || std.mem.eql(u8, tag, "span") ||
            std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup") ||
            std.mem.eql(u8, tag, "time") || std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "var") ||
            std.mem.eql(u8, tag, "wbr") || std.mem.eql(u8, tag, "label"))
        {
            return dupeStr(alloc, "inline");
        }
        if (std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "select") ||
            std.mem.eql(u8, tag, "textarea") || std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "video") ||
            std.mem.eql(u8, tag, "audio") || std.mem.eql(u8, tag, "canvas") || std.mem.eql(u8, tag, "iframe") ||
            std.mem.eql(u8, tag, "embed") || std.mem.eql(u8, tag, "object") || std.mem.eql(u8, tag, "progress") ||
            std.mem.eql(u8, tag, "meter"))
        {
            return dupeStr(alloc, "inline-block");
        }
        if (std.mem.eql(u8, tag, "table")) return dupeStr(alloc, "table");
        if (std.mem.eql(u8, tag, "thead")) return dupeStr(alloc, "table-header-group");
        if (std.mem.eql(u8, tag, "tbody")) return dupeStr(alloc, "table-row-group");
        if (std.mem.eql(u8, tag, "tfoot")) return dupeStr(alloc, "table-footer-group");
        if (std.mem.eql(u8, tag, "tr")) return dupeStr(alloc, "table-row");
        if (std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th")) return dupeStr(alloc, "table-cell");
        if (std.mem.eql(u8, tag, "caption")) return dupeStr(alloc, "table-caption");
        if (std.mem.eql(u8, tag, "col")) return dupeStr(alloc, "table-column");
        if (std.mem.eql(u8, tag, "colgroup")) return dupeStr(alloc, "table-column-group");
        return dupeStr(alloc, "block");
    }

    return null;
}

fn resolveUaPropValue(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, prop: []const u8, style_map: JSValue): ([]u8)? {
    if (el.tag != JS_TAG_OBJECT) return null;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const ua_css_val = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_tty_ua_css_text") };
    defer JS_FreeValue(ctx, ua_css_val);
    if (ua_css_val.tag == JS_TAG_STRING) {
        const parse_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_win_parseCssRulesInto") };
        defer JS_FreeValue(ctx, parse_fn);
        const map_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Map") };
        defer JS_FreeValue(ctx, map_ctor);
        if (JS_IsFunction(ctx, parse_fn) && JS_IsFunction(ctx, map_ctor)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const ua_map = unsafe { JS_CallConstructor(ctx, map_ctor, 0, @ptrCast(&dummy[0])) };
            if (jsIsException(ua_map)) {
                clearPendingException(ctx);
            } else {
                defer JS_FreeValue(ctx, ua_map);
                const j_pseudo = newJsStr(ctx, "");
                defer JS_FreeValue(ctx, j_pseudo);
                let args: [4]JSValue = [el, ua_css_val, ua_map, j_pseudo];
                const r = unsafe { JS_Call(ctx, parse_fn, global, 4, @ptrCast(&args[0])) };
                if (jsIsException(r)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, r);

                if (val := mapGetStr(ctx, alloc, ua_map, prop)) {
                    const t = trimAscii(val);
                    if (t.len > 0 && !eqlIgnoreCase(t, "unset") && !eqlIgnoreCase(t, "revert")) {
                        if (eqlIgnoreCase(t, "inherit")) {
                            freeSlice(alloc, val);
                            return getParentComputedProp(ctx, alloc, el, prop);
                        }
                        return val;
                    }
                    freeSlice(alloc, val);
                }
            }
        }
    }

    return resolveHtml5UaDefaultProp(ctx, alloc, el, prop, style_map);
}

fn resolveWideAndVars(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    kebab: []const u8,
    raw_val: []const u8,
    u_opt: ([]const u8)?,
    result_obj: JSValue,
    underlying_map: JSValue,
): ([]u8)? {
    let r = resolveVarString(ctx, alloc, raw_val, result_obj, underlying_map, 0) ?? return null;
    if (kfHasCallIgnoreCase(r, "random(") && !kfHasCallIgnoreCase(r, "var(") && !kfHasCallIgnoreCase(r, "env(")) {
        if (rr := kfResolveRandom(alloc, kebab, r)) {
            freeSlice(alloc, r);
            r = rr;
        }
    }
    if (!std.mem.startsWith(u8, kebab, "--")) {
        const tr = trimAscii(r);
        if ((eqlIgnoreCase(tr, "initial") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "clip-path")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "none");
        }
        if (eqlIgnoreCase(tr, "inherit") && std.mem.eql(u8, kebab, "clip-path")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "none");
        }
        if ((eqlIgnoreCase(tr, "initial") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "mask-border-outset")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "0");
        }
        if (eqlIgnoreCase(tr, "inherit") && std.mem.eql(u8, kebab, "mask-border-outset")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "0");
        }
        if (eqlIgnoreCase(tr, "initial") && std.mem.eql(u8, kebab, "clip-rule")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "nonzero");
        }
        if ((eqlIgnoreCase(tr, "inherit") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "clip-rule")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "nonzero");
        }
        if (eqlIgnoreCase(tr, "initial") && std.mem.eql(u8, kebab, "color-scheme")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "normal");
        }
        if ((eqlIgnoreCase(tr, "inherit") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "color-scheme")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "normal");
        }
        if (eqlIgnoreCase(tr, "initial") && std.mem.eql(u8, kebab, "forced-color-adjust")) {
            freeSlice(alloc, r);
            return dupeStr(alloc, "auto");
        }
        if ((eqlIgnoreCase(tr, "inherit") || eqlIgnoreCase(tr, "unset")) && std.mem.eql(u8, kebab, "forced-color-adjust")) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, "auto");
        }
        if ((eqlIgnoreCase(tr, "initial") || eqlIgnoreCase(tr, "unset")) && isAnimSizingProp(kebab)) {
            freeSlice(alloc, r);
            return dupeStr(alloc, if (std.mem.startsWith(u8, kebab, "max-")) "none" else "auto");
        }
        if (eqlIgnoreCase(tr, "inherit") && isAnimSizingProp(kebab)) {
            if (inh_v := getParentComputedProp(ctx, alloc, el, kebab)) {
                freeSlice(alloc, r);
                return inh_v;
            }
            freeSlice(alloc, r);
            return dupeStr(alloc, if (std.mem.startsWith(u8, kebab, "max-")) "none" else "auto");
        }
        if (eqlIgnoreCase(tr, "revert")) {
            if (ua_v := resolveUaPropValue(ctx, alloc, el, kebab, underlying_map)) {
                freeSlice(alloc, r);
                return ua_v;
            }
        }
        return r;
    }
    const t = trimAscii(r);
    if (eqlIgnoreCase(t, "initial")) {
        if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
            let info = reg_info;
            defer freeRegisteredPropInfo(alloc, &info);
            if (info.has_initial) {
                freeSlice(alloc, r);
                return dupeStr(alloc, info.initial_value);
            }
        }
    } else if (eqlIgnoreCase(t, "inherit") || eqlIgnoreCase(t, "unset")) {
        if (eqlIgnoreCase(t, "unset")) {
            if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
                let info = reg_info;
                defer freeRegisteredPropInfo(alloc, &info);
                if (!info.inherits && info.has_initial) {
                    freeSlice(alloc, r);
                    return dupeStr(alloc, info.initial_value);
                }
            }
        }
        if (pv := getParentComputedProp(ctx, alloc, el, kebab)) {
            freeSlice(alloc, r);
            return pv;
        }
        if (u := u_opt) {
            freeSlice(alloc, r);
            return dupeStr(alloc, u);
        }
    } else if (eqlIgnoreCase(t, "currentcolor")) {
        if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
            let info = reg_info;
            defer freeRegisteredPropInfo(alloc, &info);
            if (std.mem.indexOf(u8, info.syntax, "<color>") != null) {
                let c_opt: ([]u8)? = null;
                if (result_obj.tag == JS_TAG_OBJECT) {
                    const rv = unsafe { JS_GetPropertyStr(ctx, result_obj, "color") };
                    if (!jsIsException(rv) && !jsIsUndefined(rv) && !jsIsNull(rv)) {
                        c_opt = jsValToDupeStr(ctx, rv, alloc);
                    } else if (jsIsException(rv)) {
                        clearPendingException(ctx);
                    }
                    JS_FreeValue(ctx, rv);
                }
                if (c_opt == null && underlying_map.tag == JS_TAG_OBJECT) {
                    c_opt = mapGetStr(ctx, alloc, underlying_map, "color");
                }
                if (cv := c_opt) {
                    if (!eqlIgnoreCase(trimAscii(cv), "currentcolor")) {
                        freeSlice(alloc, r);
                        return cv;
                    }
                    freeSlice(alloc, cv);
                }
                if (pc := getParentComputedProp(ctx, alloc, el, "color")) {
                    freeSlice(alloc, r);
                    return pc;
                }
                freeSlice(alloc, r);
                return dupeStr(alloc, "rgb(0, 0, 0)");
            }
        }
    }
    return r;
}

fn readObjPropStr(ctx: *JSContext, alloc: std.mem.Allocator, obj: JSValue, prop: []const u8): ([]u8)? {
    if (obj.tag != JS_TAG_OBJECT) return null;
    const prop_z = dupeZStr(alloc, prop) ?? return null;
    defer unsafe { alloc.free(prop_z); }
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop_z.ptr) };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return null;
    return jsValToDupeStr(ctx, v, alloc);
}

fn isMetaKeyframeProp(k: []const u8): bool {
    return std.mem.eql(u8, k, "offset") || std.mem.eql(u8, k, "easing") || std.mem.eql(u8, k, "composite");
}

fn setAnimatedStyleProp(ctx: *JSContext, alloc: std.mem.Allocator, result: JSValue, kebab: []const u8, val: []const u8) {
    if (std.mem.eql(u8, kebab, "mask")) {
        const global = JS_GetGlobalObject(ctx);
        defer JS_FreeValue(ctx, global);
        const exp_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_expandShorthand") };
        if (JS_IsFunction(ctx, exp_fn)) {
            const k_js = newJsStr(ctx, kebab);
            const v_js = newJsStr(ctx, val);
            const exp = callJsTwoArg(ctx, exp_fn, global, k_js, v_js);
            JS_FreeValue(ctx, k_js);
            JS_FreeValue(ctx, v_js);
            if (!jsIsException(exp)) {
                defer JS_FreeValue(ctx, exp);
                if (JS_IsArray(exp)) {
                    const len_v = unsafe { JS_GetPropertyStr(ctx, exp, "length") };
                    let len_f: f64 = 0.0;
                    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
                    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
                    if (ok_len && len_f > 0.0) {
                        const n: u32 = @intFromFloat(len_f);
                        let i: u32 = 0;
                        while (i < n) : (i += 1) {
                            const pair = JS_GetPropertyUint32(ctx, exp, i);
                            if (!jsIsException(pair) && JS_IsArray(pair)) {
                                const p0 = JS_GetPropertyUint32(ctx, pair, 0);
                                const p1 = JS_GetPropertyUint32(ctx, pair, 1);
                                if (s0 := jsValToDupeStr(ctx, p0, alloc)) {
                                    if (s1 := jsValToDupeStr(ctx, p1, alloc)) {
                                        if (kz := dupeZStr(alloc, s0)) {
                                            defer unsafe { alloc.free(kz); }
                                            * = unsafe { JS_SetPropertyStr(ctx, result, kz.ptr, newJsStr(ctx, s1)) };
                                        }
                                        freeSlice(alloc, s1);
                                    }
                                    freeSlice(alloc, s0);
                                }
                                JS_FreeValue(ctx, p0);
                                JS_FreeValue(ctx, p1);
                            } else if (jsIsException(pair)) {
                                clearPendingException(ctx);
                            }
                            JS_FreeValue(ctx, pair);
                        }
                        JS_FreeValue(ctx, exp_fn);
                        return;
                    }
                }
            } else {
                clearPendingException(ctx);
            }
        }
        JS_FreeValue(ctx, exp_fn);
    }
    if (k_z := dupeZStr(alloc, kebab)) {
        defer unsafe { alloc.free(k_z); }
        * = unsafe { JS_SetPropertyStr(ctx, result, k_z.ptr, newJsStr(ctx, val)) };
    }
}

@c fn qjs_compute_animated_styles_for_element(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    const eng = getEngineState(ctx) ?? return jsNull();
    if (eng.registered_animations.items.len == 0) return jsNull();
    ensureAnimTargetIndex(ctx, eng);
    const head_opt = eng.target_anim_head.get(el.u.uint64);
    if (head_opt == null || head_opt.? == ANIM_IDX_NONE) return jsNull();

    const pseudo_arg = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const underlying_map = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const alloc = std.heap.c_allocator;

    let want_pseudo: []u8 = "";
    if (!jsIsNull(pseudo_arg) && !jsIsUndefined(pseudo_arg)) {
        const ps_raw = jsValToDupeStr(ctx, pseudo_arg, alloc) ?? emptyMutU8();
        want_pseudo = asciiLowerAlloc(alloc, ps_raw) ?? emptyMutU8();
        freeSlice(alloc, ps_raw);
    }
    defer freeSlice(alloc, want_pseudo);

    let matching = ManagedVec<JSValue>.init(alloc);
    defer matching.deinit();

    let cur_idx = head_opt.?;
    while (cur_idx != ANIM_IDX_NONE && cur_idx < eng.registered_animations.items.len) {
        const next_idx = eng.target_anim_next.items[cur_idx];
        const anim = eng.registered_animations.items[cur_idx];
        cur_idx = next_idx;
        if (anim.tag != JS_TAG_OBJECT) continue;
        const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
        if (jsIsException(eff)) {
            clearPendingException(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, eff);
        if (eff.tag != JS_TAG_OBJECT) continue;

        const target = unsafe { JS_GetPropertyStr(ctx, eff, "target") };
        if (jsIsException(target)) {
            clearPendingException(ctx);
            continue;
        }
        const same_t = sameJsObj(target, el);
        JS_FreeValue(ctx, target);
        if (!same_t) continue;

        // Skip CSS transitions & CSS animations (handled by syncCssTransitionsAndAnimations)
        const tp = unsafe { JS_GetPropertyStr(ctx, anim, "_transitionProperty") };
        const has_tp = !jsIsException(tp) && jsToBool(ctx, tp);
        if (jsIsException(tp)) clearPendingException(ctx) else JS_FreeValue(ctx, tp);
        if (has_tp) continue;

        const an = unsafe { JS_GetPropertyStr(ctx, anim, "_animationName") };
        const has_an = !jsIsException(an) && jsToBool(ctx, an);
        if (jsIsException(an)) clearPendingException(ctx) else JS_FreeValue(ctx, an);
        if (has_an) continue;

        const ap_v = unsafe { JS_GetPropertyStr(ctx, eff, "pseudoElement") };
        let anim_pseudo: []u8 = "";
        if (!jsIsException(ap_v) && !jsIsNull(ap_v) && !jsIsUndefined(ap_v)) {
            const ap_raw = jsValToDupeStr(ctx, ap_v, alloc) ?? emptyMutU8();
            anim_pseudo = asciiLowerAlloc(alloc, ap_raw) ?? emptyMutU8();
            freeSlice(alloc, ap_raw);
        } else if (jsIsException(ap_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, ap_v);
        const pseudo_ok = std.mem.eql(u8, anim_pseudo, want_pseudo);
        freeSlice(alloc, anim_pseudo);
        if (!pseudo_ok) continue;

        const ps_v = unsafe { JS_GetPropertyStr(ctx, anim, "playState") };
        let is_idle = true;
        if (!jsIsException(ps_v)) {
            if (ps_s := jsValToDupeStr(ctx, ps_v, alloc)) {
                is_idle = std.mem.eql(u8, ps_s, "idle");
                freeSlice(alloc, ps_s);
            }
        } else {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, ps_v);
        if (is_idle) continue;

        * = matching.push(anim) catch {};
    }

    if (matching.items.len == 0) return jsNull();
    if (matching.items.len > 1) {
        let li: usize = 0;
        let ri: usize = matching.items.len - 1;
        while (li < ri) {
            const tmp = matching.items[li];
            matching.items[li] = matching.items[ri];
            matching.items[ri] = tmp;
            li += 1;
            ri -= 1;
        }
    }

    const result = JS_NewObject(ctx);
    const prev_allow_kw = g_anim_allow_size_kw;
    defer g_anim_allow_size_kw = prev_allow_kw;
    const prev_vp = setAnimViewportForEl(ctx, el);
    defer restoreAnimViewport(prev_vp);
    if (underlying_map.tag == JS_TAG_OBJECT) {
        restoreAutoMinSizingInSnapshot(ctx, alloc, el, want_pseudo, underlying_map);
    }
    g_anim_allow_size_kw = resolveAllowSizeKeywords(ctx, alloc, el, underlying_map);

    let cached_raw_map = jsNull();
    let tried_raw_map = false;
    defer if (cached_raw_map.tag == JS_TAG_OBJECT) JS_FreeValue(ctx, cached_raw_map);

    const pass_count: usize = if (matching.items.len > 1) 2 else 1;
    let pass_idx: usize = 0;
    while (pass_idx < pass_count) : (pass_idx += 1) {
        for (anim of matching.items) {
            const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
            if (jsIsException(eff)) {
                clearPendingException(ctx);
                continue;
            }
            defer JS_FreeValue(ctx, eff);

            let frames = unsafe { JS_GetPropertyStr(ctx, eff, "keyframes") };
            if (jsIsException(frames) || jsIsUndefined(frames) || jsIsNull(frames)) {
                if (jsIsException(frames)) clearPendingException(ctx) else JS_FreeValue(ctx, frames);
                const gk_fn = unsafe { JS_GetPropertyStr(ctx, eff, "getKeyframes") };
                if (JS_IsFunction(ctx, gk_fn)) {
                    frames = callJsZeroArg(ctx, gk_fn, eff);
                } else {
                    frames = jsUndefined();
                }
                JS_FreeValue(ctx, gk_fn);
            }
            if (jsIsException(frames)) {
                clearPendingException(ctx);
                continue;
            }
            defer JS_FreeValue(ctx, frames);
            if (!JS_IsArray(frames)) continue;

            const len_v = unsafe { JS_GetPropertyStr(ctx, frames, "length") };
            let f_len_f: f64 = 0.0;
            const has_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &f_len_f);
            if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
            if (!has_len || f_len_f <= 0.0) continue;
            const f_len: usize = @intFromFloat(f_len_f);

            const gct_fn = unsafe { JS_GetPropertyStr(ctx, eff, "getComputedTiming") };
            if (!JS_IsFunction(ctx, gct_fn)) {
                JS_FreeValue(ctx, gct_fn);
                continue;
            }
            const timing = callJsZeroArg(ctx, gct_fn, eff);
            JS_FreeValue(ctx, gct_fn);
            if (jsIsException(timing)) {
                clearPendingException(ctx);
                continue;
            }
            defer JS_FreeValue(ctx, timing);

            const prog_v = unsafe { JS_GetPropertyStr(ctx, timing, "progress") };
            let effect_progress: f64 = 0.0;
            let has_prog = false;
            if (!jsIsException(prog_v) && !jsIsNull(prog_v) && !jsIsUndefined(prog_v)) {
                has_prog = jsValToDouble(ctx, prog_v, &effect_progress);
            } else if (jsIsException(prog_v)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, prog_v);
            if (!has_prog) continue;

            const eff_comp = readObjPropStr(ctx, alloc, eff, "composite") ?? dupeStr(alloc, "replace") ?? emptyMutU8();
            defer freeSlice(alloc, eff_comp);
            const eff_iter_comp = readObjPropStr(ctx, alloc, eff, "iterationComposite") ?? dupeStr(alloc, "replace") ?? emptyMutU8();
            defer freeSlice(alloc, eff_iter_comp);

            let iter_accum_count: usize = 0;
            if (std.mem.eql(u8, eff_iter_comp, "accumulate")) {
                const ci_v = unsafe { JS_GetPropertyStr(ctx, timing, "currentIteration") };
                let ci_f: f64 = 0.0;
                if (!jsIsException(ci_v) && jsValToDouble(ctx, ci_v, &ci_f) && ci_f > 0.0) {
                    iter_accum_count = @intFromFloat(@floor(ci_f));
                } else if (jsIsException(ci_v)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, ci_v);
            }

            if (f_len == 1) {
                const f0 = JS_GetPropertyUint32(ctx, frames, 0);
                if (jsIsException(f0) || f0.tag != JS_TAG_OBJECT) {
                    if (jsIsException(f0)) clearPendingException(ctx) else JS_FreeValue(ctx, f0);
                    continue;
                }
                defer JS_FreeValue(ctx, f0);
                const f0_easing = readObjPropStr(ctx, alloc, f0, "easing") ?? dupeStr(alloc, "linear") ?? emptyMutU8();
                defer freeSlice(alloc, f0_easing);
                const eased_single = evaluateAnimationEasing(ctx, f0_easing, effect_progress);
                const f0_comp = readObjPropStr(ctx, alloc, f0, "composite") ?? dupeStr(alloc, eff_comp) ?? emptyMutU8();
                defer freeSlice(alloc, f0_comp);

                const off_v = unsafe { JS_GetPropertyStr(ctx, f0, "offset") };
                let off_opt: f64? = null;
                if (!jsIsException(off_v) && !jsIsNull(off_v) && !jsIsUndefined(off_v)) {
                    let od: f64 = 0.0;
                    if (jsValToDouble(ctx, off_v, &od)) off_opt = od;
                } else if (jsIsException(off_v)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, off_v);

                let ptab: [*]JSPropertyEnum!? = null;
                let plen: u32 = 0;
                if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, f0, GPN_STRING_MASK | GPN_ENUM_ONLY) == 0) {
                    defer JS_FreePropertyEnum(ctx, ptab, plen);
                    let pi: u32 = 0;
                    while (pi < plen) : (pi += 1) {
                        const atom = unsafe { ptab.?[pi].atom };
                        let pn_len: usize = 0;
                        const c_name = JS_AtomToCStringLen(ctx, &pn_len, atom);
                        if (c_name == null) continue;
                        defer JS_FreeCString(ctx, c_name);
                        const prop_name = unsafe { c_name.?[0..pn_len] };
                        if (isMetaKeyframeProp(prop_name)) continue;

                        const kebab = camelToKebabCase(alloc, prop_name) ?? continue;
                        defer freeSlice(alloc, kebab);
                        if (std.mem.eql(u8, kebab, "interpolate-size")) continue;

                        let u_opt: ([]u8)? = mapGetStr(ctx, alloc, underlying_map, kebab);
                        if (u_opt == null && std.mem.startsWith(u8, kebab, "--")) {
                            if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
                                let info = reg_info;
                                defer freeRegisteredPropInfo(alloc, &info);
                                if (info.has_initial) u_opt = dupeStr(alloc, info.initial_value);
                            }
                        } else if (u_opt == null) {
                            u_opt = getSizingUnderlyingFallback(ctx, alloc, underlying_map, kebab);
                        } else if (isMinSizingProp(kebab) && eqlIgnoreCase(trimAscii(u_opt.?), "0px")) {
                            if (!tried_raw_map) {
                                tried_raw_map = true;
                                cached_raw_map = getRawComputedMapReadonly(ctx, el, want_pseudo);
                            }
                            if (cached_raw_map.tag == JS_TAG_OBJECT && isRawMinSizingAuto(ctx, alloc, cached_raw_map, underlying_map, kebab)) {
                                freeSlice(alloc, u_opt.?);
                                u_opt = dupeStr(alloc, "auto");
                            }
                        }
                        defer if (u_s := u_opt) freeSlice(alloc, u_s);

                        const fv = JS_GetProperty(ctx, f0, atom);
                        if (jsIsException(fv)) {
                            clearPendingException(ctx);
                            continue;
                        }
                        const fv_s = jsValToDupeStr(ctx, fv, alloc);
                        JS_FreeValue(ctx, fv);
                        if (fv_s == null) continue;
                        defer freeSlice(alloc, fv_s.?);

                        const res_fv = resolveWideAndVars(ctx, alloc, el, kebab, fv_s.?, u_opt, result, underlying_map) ?? continue;
                        defer freeSlice(alloc, res_fv);

                        const target_val = composeAnimValue(ctx, alloc, kebab, u_opt, res_fv, f0_comp) ?? continue;
                        defer freeSlice(alloc, target_val);

                        let out_val: []u8 = "";
                        if (u_opt != null) {
                            const fs_px = getElFontSizePx(ctx, result, underlying_map);
                            if (off_opt == null || off_opt.? >= 1.0) {
                                out_val = interpolateAnimValue(ctx, alloc, kebab, u_opt.?, target_val, eased_single, fs_px) ?? dupeStr(alloc, target_val) ?? emptyMutU8();
                            } else if (off_opt.? <= 0.0) {
                                out_val = interpolateAnimValue(ctx, alloc, kebab, target_val, u_opt.?, eased_single, fs_px) ?? dupeStr(alloc, target_val) ?? emptyMutU8();
                            } else {
                                const mid = off_opt.?;
                                if (eased_single <= mid) {
                                    out_val = interpolateAnimValue(ctx, alloc, kebab, u_opt.?, target_val, eased_single / mid, fs_px) ?? dupeStr(alloc, target_val) ?? emptyMutU8();
                                } else {
                                    out_val = interpolateAnimValue(ctx, alloc, kebab, target_val, u_opt.?, (eased_single - mid) / (1.0 - mid), fs_px) ?? dupeStr(alloc, target_val) ?? emptyMutU8();
                                }
                            }
                        } else {
                            out_val = dupeStr(alloc, target_val) ?? emptyMutU8();
                        }
                        let ai: usize = 0;
                        while (ai < iter_accum_count) : (ai += 1) {
                            const next_out = composeAnimValue(ctx, alloc, kebab, out_val, target_val, "accumulate") ?? break;
                            freeSlice(alloc, out_val);
                            out_val = next_out;
                        }
                        const clamped = clampAnimPropValue(alloc, kebab, out_val) ?? out_val;
                        if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(out_val.ptr) }) freeSlice(alloc, out_val);
                        setAnimatedStyleProp(ctx, alloc, result, kebab, clamped);
                        freeSlice(alloc, clamped);
                    }
                }
                continue;
            }

            // Multi-keyframe
            let offsets = unsafe { alloc.alloc(f64?, f_len) } catch continue;
            defer unsafe { alloc.free(offsets); }
            let fi: usize = 0;
            while (fi < f_len) : (fi += 1) {
                offsets[fi] = null;
                const fr = JS_GetPropertyUint32(ctx, frames, @intCast(fi));
                if (!jsIsException(fr) && fr.tag == JS_TAG_OBJECT) {
                    const ov = unsafe { JS_GetPropertyStr(ctx, fr, "offset") };
                    if (!jsIsException(ov) && !jsIsNull(ov) && !jsIsUndefined(ov)) {
                        let od: f64 = 0.0;
                        if (jsValToDouble(ctx, ov, &od)) offsets[fi] = od;
                    } else if (jsIsException(ov)) {
                        clearPendingException(ctx);
                    }
                    JS_FreeValue(ctx, ov);
                } else if (jsIsException(fr)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, fr);
            }
            if (offsets[0] == null) offsets[0] = 0.0;
            if (offsets[f_len - 1] == null) offsets[f_len - 1] = 1.0;
            let last_known: usize = 0;
            fi = 1;
            while (fi < f_len) : (fi += 1) {
                if (offsets[fi] != null) {
                    const gap = fi - last_known;
                    if (gap > 1) {
                        const start_off = offsets[last_known].?;
                        const end_off = offsets[fi].?;
                        let gj: usize = 1;
                        while (gj < gap) : (gj += 1) {
                            offsets[last_known + gj] = start_off + (end_off - start_off) * (@as(f64, @floatFromInt(gj)) / @as(f64, @floatFromInt(gap)));
                        }
                    }
                    last_known = fi;
                }
            }

            let seg_idx: usize = 0;
            fi = 0;
            while (fi < f_len - 1) : (fi += 1) {
                if (effect_progress >= offsets[fi].? && effect_progress <= offsets[fi + 1].?) {
                    seg_idx = fi;
                    break;
                }
                if (effect_progress > offsets[fi + 1].?) seg_idx = fi;
            }
            const f0 = JS_GetPropertyUint32(ctx, frames, @intCast(seg_idx));
            const f1 = if (seg_idx + 1 < f_len) JS_GetPropertyUint32(ctx, frames, @intCast(seg_idx + 1)) else JS_DupValue(ctx, f0);
            defer JS_FreeValue(ctx, f0);
            defer JS_FreeValue(ctx, f1);

            const span = offsets[seg_idx + 1].? - offsets[seg_idx].?;
            const seg_t = if (span > 0.0) (effect_progress - offsets[seg_idx].?) / span else 1.0;
            const f0_easing = readObjPropStr(ctx, alloc, f0, "easing") ?? dupeStr(alloc, "linear") ?? emptyMutU8();
            defer freeSlice(alloc, f0_easing);
            const eased_p = evaluateAnimationEasing(ctx, f0_easing, seg_t);

            const f0_comp = readObjPropStr(ctx, alloc, f0, "composite") ?? dupeStr(alloc, eff_comp) ?? emptyMutU8();
            defer freeSlice(alloc, f0_comp);
            const f1_comp = readObjPropStr(ctx, alloc, f1, "composite") ?? dupeStr(alloc, eff_comp) ?? emptyMutU8();
            defer freeSlice(alloc, f1_comp);

            // Collect unique property names from f0 and f1
            let prop_names = ManagedVec<[]u8>.init(alloc);
            defer {
                for (pn of prop_names.items) freeSlice(alloc, pn);
                prop_names.deinit();
            }
            let pair_idx: usize = 0;
            while (pair_idx < 2) : (pair_idx += 1) {
                const fr = if (pair_idx == 0) f0 else f1;
                if (fr.tag != JS_TAG_OBJECT) continue;
                let ptab: [*]JSPropertyEnum!? = null;
                let plen: u32 = 0;
                if (JS_GetOwnPropertyNames(ctx, &ptab, &plen, fr, GPN_STRING_MASK | GPN_ENUM_ONLY) == 0) {
                    defer JS_FreePropertyEnum(ctx, ptab, plen);
                    let pi: u32 = 0;
                    while (pi < plen) : (pi += 1) {
                        const atom = unsafe { ptab.?[pi].atom };
                        let pn_len: usize = 0;
                        const c_name = JS_AtomToCStringLen(ctx, &pn_len, atom);
                        if (c_name == null) continue;
                        defer JS_FreeCString(ctx, c_name);
                        const pn = unsafe { c_name.?[0..pn_len] };
                        if (isMetaKeyframeProp(pn)) continue;
                        let dup = false;
                        for (ex of prop_names.items) {
                            if (std.mem.eql(u8, ex, pn)) {
                                dup = true;
                                break;
                            }
                        }
                        if (!dup) {
                            if (pcopy := dupeStr(alloc, pn)) {
                                * = prop_names.push(pcopy) catch freeSlice(alloc, pcopy);
                            }
                        }
                    }
                }
            }

            const last_f = JS_GetPropertyUint32(ctx, frames, @intCast(f_len - 1));
            defer JS_FreeValue(ctx, last_f);
            const last_comp = readObjPropStr(ctx, alloc, last_f, "composite") ?? dupeStr(alloc, eff_comp) ?? emptyMutU8();
            defer freeSlice(alloc, last_comp);

            for (prop of prop_names.items) {
                const kebab = camelToKebabCase(alloc, prop) ?? continue;
                defer freeSlice(alloc, kebab);
                if (std.mem.eql(u8, kebab, "interpolate-size")) continue;

                let u_opt: ([]u8)? = mapGetStr(ctx, alloc, underlying_map, kebab);
                if (u_opt == null && std.mem.startsWith(u8, kebab, "--")) {
                    if (reg_info := getRegisteredAnimProp(ctx, alloc, kebab)) {
                        let info = reg_info;
                        defer freeRegisteredPropInfo(alloc, &info);
                        if (info.has_initial) u_opt = dupeStr(alloc, info.initial_value);
                    }
                } else if (u_opt == null) {
                    u_opt = getSizingUnderlyingFallback(ctx, alloc, underlying_map, kebab);
                } else if (isMinSizingProp(kebab) && eqlIgnoreCase(trimAscii(u_opt.?), "0px")) {
                    if (!tried_raw_map) {
                        tried_raw_map = true;
                        cached_raw_map = getRawComputedMapReadonly(ctx, el, want_pseudo);
                    }
                    if (cached_raw_map.tag == JS_TAG_OBJECT && isRawMinSizingAuto(ctx, alloc, cached_raw_map, underlying_map, kebab)) {
                        freeSlice(alloc, u_opt.?);
                        u_opt = dupeStr(alloc, "auto");
                    }
                }
                defer if (u_s := u_opt) freeSlice(alloc, u_s);

                const raw_f0_opt = readObjPropStr(ctx, alloc, f0, prop);
                defer if (s := raw_f0_opt) freeSlice(alloc, s);
                const raw_f1_opt = readObjPropStr(ctx, alloc, f1, prop);
                defer if (s := raw_f1_opt) freeSlice(alloc, s);

                let res_f0: ([]u8)? = null;
                if (rf0 := raw_f0_opt) res_f0 = resolveWideAndVars(ctx, alloc, el, kebab, rf0, u_opt, result, underlying_map);
                defer if (s := res_f0) freeSlice(alloc, s);

                let res_f1: ([]u8)? = null;
                if (rf1 := raw_f1_opt) res_f1 = resolveWideAndVars(ctx, alloc, el, kebab, rf1, u_opt, result, underlying_map);
                defer if (s := res_f1) freeSlice(alloc, s);

                const v0 = composeAnimValue(ctx, alloc, kebab, u_opt, res_f0, f0_comp);
                defer if (s := v0) freeSlice(alloc, s);
                const v1 = composeAnimValue(ctx, alloc, kebab, u_opt, res_f1, f1_comp);
                defer if (s := v1) freeSlice(alloc, s);

                let out_opt: ([]u8)? = null;
                if (v0 != null && v1 != null) {
                    const fs_px = getElFontSizePx(ctx, result, underlying_map);
                    out_opt = interpolateAnimValue(ctx, alloc, kebab, v0.?, v1.?, eased_p, fs_px);
                } else if (v1 != null) {
                    out_opt = dupeStr(alloc, v1.?);
                } else if (v0 != null) {
                    out_opt = dupeStr(alloc, v0.?);
                }

                if (out_s := out_opt) {
                    let cur_out = out_s;
                    if (iter_accum_count > 0) {
                        const last_raw = readObjPropStr(ctx, alloc, last_f, prop);
                        defer if (s := last_raw) freeSlice(alloc, s);
                        let end_raw: ([]u8)? = null;
                        if (lr := last_raw) {
                            end_raw = composeAnimValue(ctx, alloc, kebab, u_opt, lr, last_comp);
                        } else if (v1 != null) {
                            end_raw = dupeStr(alloc, v1.?);
                        }
                        if (er := end_raw) {
                            defer freeSlice(alloc, er);
                            let ai: usize = 0;
                            while (ai < iter_accum_count) : (ai += 1) {
                                const next_out = composeAnimValue(ctx, alloc, kebab, cur_out, er, "accumulate") ?? break;
                                freeSlice(alloc, cur_out);
                                cur_out = next_out;
                            }
                        }
                    }
                    const clamped = clampAnimPropValue(alloc, kebab, cur_out) ?? cur_out;
                    if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(cur_out.ptr) }) freeSlice(alloc, cur_out);
                    setAnimatedStyleProp(ctx, alloc, result, kebab, clamped);
                    freeSlice(alloc, clamped);
                }
            }
        }
    }
    return result;
}

// ---------------------------------------------------------------------------
// CSS Transitions & @keyframes Animations Engine
// ---------------------------------------------------------------------------

struct TransitionSpec {
    prop: []u8,
    duration_ms: f64,
    delay_ms: f64,
    easing: []u8,
    behavior: []u8,
}

struct AnimationSpec {
    name: []u8,
    duration_ms: f64,
    delay_ms: f64,
    easing: []u8,
    iterations: f64,
    direction: []u8,
    fill: []u8,
    play_state: []u8,
}

fn freeTransitionSpecs(alloc: std.mem.Allocator, list: *ManagedVec<TransitionSpec>) {
    for (*sp of list.items) {
        freeSlice(alloc, sp.prop);
        freeSlice(alloc, sp.easing);
        freeSlice(alloc, sp.behavior);
    }
    list.deinit();
}

fn freeAnimationSpecs(alloc: std.mem.Allocator, list: *ManagedVec<AnimationSpec>) {
    for (*sp of list.items) {
        freeSlice(alloc, sp.name);
        freeSlice(alloc, sp.easing);
        freeSlice(alloc, sp.direction);
        freeSlice(alloc, sp.fill);
        freeSlice(alloc, sp.play_state);
    }
    list.deinit();
}

fn parseCssTimeMs(s: []const u8): f64? {
    const t = trimAscii(s);
    if (t.len == 0) return null;
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (parseNumberUnitPrefix(t, &num_val, &unit, &consumed) && consumed == t.len) {
        if (eqlIgnoreCase(unit, "ms")) return num_val;
        if (eqlIgnoreCase(unit, "s")) return num_val * 1000.0;
    }
    return null;
}

fn isTimingFunction(tok: []const u8): bool {
    if (eqlIgnoreCase(tok, "linear") || eqlIgnoreCase(tok, "ease") || eqlIgnoreCase(tok, "ease-in") ||
        eqlIgnoreCase(tok, "ease-out") || eqlIgnoreCase(tok, "ease-in-out") ||
        eqlIgnoreCase(tok, "step-start") || eqlIgnoreCase(tok, "step-end"))
    {
        return true;
    }
    return startsWithIgnoreCase(tok, "cubic-bezier(") || startsWithIgnoreCase(tok, "steps(");
}

fn parseTransitionSpecs(ctx: *JSContext, alloc: std.mem.Allocator, computed_map: JSValue): ManagedVec<TransitionSpec> {
    let specs = ManagedVec<TransitionSpec>.init(alloc);
    const lh_dur_opt = mapGetStr(ctx, alloc, computed_map, "transition-duration");
    if (lh_dur_opt == null) {
        if (sh := mapGetStr(ctx, alloc, computed_map, "transition")) {
            defer freeSlice(alloc, sh);
            const sh_tr = trimAscii(sh);
            if (!std.mem.eql(u8, sh_tr, "none")) {
                let items = splitTopLevelCommas(alloc, sh_tr);
                defer items.deinit();
                for (item of items.items) {
                    let toks = splitTopLevelSpaces(alloc, item);
                    defer toks.deinit();
                    let prop: []const u8 = "all";
                    let prop_owned: ([]u8)? = null;
                    let duration_ms: f64 = 0.0;
                    let delay_ms: f64 = 0.0;
                    let easing: []u8 = dupeStr(alloc, "ease") ?? emptyMutU8();
                    let behavior: []u8 = dupeStr(alloc, "normal") ?? emptyMutU8();
                    let time_idx: usize = 0;
                    for (tok of toks.items) {
                        if (ms := parseCssTimeMs(tok)) {
                            if (time_idx == 0) duration_ms = ms else if (time_idx == 1) delay_ms = ms;
                            time_idx += 1;
                        } else if (isTimingFunction(tok)) {
                            freeSlice(alloc, easing);
                            easing = asciiLowerAlloc(alloc, tok) ?? emptyMutU8();
                        } else if (eqlIgnoreCase(tok, "allow-discrete") || eqlIgnoreCase(tok, "normal")) {
                            freeSlice(alloc, behavior);
                            behavior = asciiLowerAlloc(alloc, tok) ?? emptyMutU8();
                        } else {
                            if (po := prop_owned) freeSlice(alloc, po);
                            if (std.mem.startsWith(u8, tok, "--")) {
                                prop_owned = dupeStr(alloc, tok);
                            } else {
                                prop_owned = asciiLowerAlloc(alloc, tok);
                            }
                            if (po := prop_owned) prop = po;
                        }
                    }
                    if (!std.mem.eql(u8, prop, "none") && duration_ms > 0.0) {
                        const final_prop = if (prop_owned != null) prop_owned.? else (dupeStr(alloc, prop) ?? g_empty_u8[0..0]);
                        * = specs.push(TransitionSpec{
                            prop: final_prop,
                            duration_ms: duration_ms,
                            delay_ms: delay_ms,
                            easing: easing,
                            behavior: behavior,
                        }) catch {};
                    } else {
                        if (po := prop_owned) freeSlice(alloc, po);
                        freeSlice(alloc, easing);
                        freeSlice(alloc, behavior);
                    }
                }
                return specs;
            }
        }
        return specs;
    }

    const dur_opt = lh_dur_opt.?;
    defer freeSlice(alloc, dur_opt);
    const prop_opt = mapGetStr(ctx, alloc, computed_map, "transition-property");
    defer if (s := prop_opt) freeSlice(alloc, s);
    const delay_opt = mapGetStr(ctx, alloc, computed_map, "transition-delay");
    defer if (s := delay_opt) freeSlice(alloc, s);
    const ease_opt = mapGetStr(ctx, alloc, computed_map, "transition-timing-function");
    defer if (s := ease_opt) freeSlice(alloc, s);
    const behav_opt = mapGetStr(ctx, alloc, computed_map, "transition-behavior");
    defer if (s := behav_opt) freeSlice(alloc, s);

    let props = if (p_s := prop_opt) splitTopLevelCommas(alloc, p_s) else splitTopLevelCommas(alloc, "all");
    defer props.deinit();
    let durs = splitTopLevelCommas(alloc, dur_opt);
    defer durs.deinit();
    let delays = if (d_s := delay_opt) splitTopLevelCommas(alloc, d_s) else splitTopLevelCommas(alloc, "0s");
    defer delays.deinit();
    let easings = if (e_s := ease_opt) splitTopLevelCommas(alloc, e_s) else splitTopLevelCommas(alloc, "ease");
    defer easings.deinit();
    let behavs = if (b_s := behav_opt) splitTopLevelCommas(alloc, b_s) else splitTopLevelCommas(alloc, "normal");
    defer behavs.deinit();

    if (durs.items.len == 0) return specs;

    let i: usize = 0;
    while (i < props.items.len) : (i += 1) {
        const raw_p = props.items[i];
        const p_owned = if (std.mem.startsWith(u8, raw_p, "--")) (dupeStr(alloc, raw_p) ?? g_empty_u8[0..0]) else (asciiLowerAlloc(alloc, raw_p) ?? g_empty_u8[0..0]);
        const d_ms = parseCssTimeMs(durs.items[i % durs.items.len]) ?? 0.0;
        const dl_ms = if (delays.items.len > 0) (parseCssTimeMs(delays.items[i % delays.items.len]) ?? 0.0) else 0.0;
        const ea = if (easings.items.len > 0) (asciiLowerAlloc(alloc, easings.items[i % easings.items.len]) ?? g_empty_u8[0..0]) else (dupeStr(alloc, "ease") ?? g_empty_u8[0..0]);
        const bh = if (behavs.items.len > 0) (asciiLowerAlloc(alloc, trimAscii(behavs.items[i % behavs.items.len])) ?? g_empty_u8[0..0]) else (dupeStr(alloc, "normal") ?? g_empty_u8[0..0]);
        if (!std.mem.eql(u8, p_owned, "none") && d_ms > 0.0) {
            * = specs.push(TransitionSpec{
                prop: p_owned,
                duration_ms: d_ms,
                delay_ms: dl_ms,
                easing: ea,
                behavior: bh,
            }) catch {};
        } else {
            freeSlice(alloc, p_owned);
            freeSlice(alloc, ea);
            freeSlice(alloc, bh);
        }
    }
    return specs;
}

fn isAnimDirection(s: []const u8): bool {
    return eqlIgnoreCase(s, "normal") || eqlIgnoreCase(s, "reverse") ||
        eqlIgnoreCase(s, "alternate") || eqlIgnoreCase(s, "alternate-reverse");
}

fn isAnimFill(s: []const u8): bool {
    return eqlIgnoreCase(s, "none") || eqlIgnoreCase(s, "forwards") ||
        eqlIgnoreCase(s, "backwards") || eqlIgnoreCase(s, "both");
}

fn isAnimPlayState(s: []const u8): bool {
    return eqlIgnoreCase(s, "running") || eqlIgnoreCase(s, "paused");
}

fn parseAnimationSpecs(ctx: *JSContext, alloc: std.mem.Allocator, computed_map: JSValue): ManagedVec<AnimationSpec> {
    let specs = ManagedVec<AnimationSpec>.init(alloc);
    const lh_name_opt = mapGetStr(ctx, alloc, computed_map, "animation-name");
    const lh_dur_opt = mapGetStr(ctx, alloc, computed_map, "animation-duration");
    if (lh_name_opt == null || lh_dur_opt == null) {
        if (s := lh_name_opt) freeSlice(alloc, s);
        if (s := lh_dur_opt) freeSlice(alloc, s);
        if (sh := mapGetStr(ctx, alloc, computed_map, "animation")) {
            defer freeSlice(alloc, sh);
            const sh_tr = trimAscii(sh);
            if (!std.mem.eql(u8, sh_tr, "none")) {
                const iter_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-iteration-count");
                defer if (s := iter_ov_opt) freeSlice(alloc, s);
                const delay_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-delay");
                defer if (s := delay_ov_opt) freeSlice(alloc, s);
                const ease_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-timing-function");
                defer if (s := ease_ov_opt) freeSlice(alloc, s);
                const dir_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-direction");
                defer if (s := dir_ov_opt) freeSlice(alloc, s);
                const fill_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-fill-mode");
                defer if (s := fill_ov_opt) freeSlice(alloc, s);
                const ps_ov_opt = mapGetStr(ctx, alloc, computed_map, "animation-play-state");
                defer if (s := ps_ov_opt) freeSlice(alloc, s);

                let items = splitTopLevelCommas(alloc, sh_tr);
                defer items.deinit();
                let sh_idx: usize = 0;
                for (item of items.items) {
                    let toks = splitTopLevelSpaces(alloc, item);
                    defer toks.deinit();
                    let name = dupeStr(alloc, "none") ?? g_empty_u8[0..0];
                    let duration_ms: f64 = 0.0;
                    let delay_ms: f64 = 0.0;
                    let easing = dupeStr(alloc, "ease") ?? g_empty_u8[0..0];
                    let iterations: f64 = 1.0;
                    let direction = dupeStr(alloc, "normal") ?? g_empty_u8[0..0];
                    let fill = dupeStr(alloc, "none") ?? g_empty_u8[0..0];
                    let play_state = dupeStr(alloc, "running") ?? g_empty_u8[0..0];
                    let time_idx: usize = 0;

                    for (tok of toks.items) {
                        if (ms := parseCssTimeMs(tok)) {
                            if (time_idx == 0) duration_ms = ms else if (time_idx == 1) delay_ms = ms;
                            time_idx += 1;
                        } else if (isTimingFunction(tok)) {
                            freeSlice(alloc, easing);
                            easing = asciiLowerAlloc(alloc, tok) ?? g_empty_u8[0..0];
                        } else if (eqlIgnoreCase(tok, "infinite")) {
                            iterations = std.math.inf(f64);
                        } else if (isAnimDirection(tok)) {
                            freeSlice(alloc, direction);
                            direction = asciiLowerAlloc(alloc, tok) ?? g_empty_u8[0..0];
                        } else if (isAnimFill(tok)) {
                            freeSlice(alloc, fill);
                            fill = asciiLowerAlloc(alloc, tok) ?? g_empty_u8[0..0];
                        } else if (isAnimPlayState(tok)) {
                            freeSlice(alloc, play_state);
                            play_state = asciiLowerAlloc(alloc, tok) ?? g_empty_u8[0..0];
                        } else if (parseF64(tok) != null) {
                            iterations = parseF64(tok).?;
                        } else {
                            freeSlice(alloc, name);
                            name = dupeStr(alloc, tok) ?? g_empty_u8[0..0];
                        }
                    }

                    if (ov := iter_ov_opt) {
                        const t = trimAscii(ov);
                        if (eqlIgnoreCase(t, "infinite")) {
                            iterations = std.math.inf(f64);
                        } else if (v := parseF64(t)) {
                            iterations = v;
                        }
                    }
                    if (ov := delay_ov_opt) {
                        if (ms := parseCssTimeMs(trimAscii(ov))) delay_ms = ms;
                    }
                    if (ov := ease_ov_opt) {
                        freeSlice(alloc, easing);
                        easing = asciiLowerAlloc(alloc, trimAscii(ov)) ?? g_empty_u8[0..0];
                    }
                    if (ov := dir_ov_opt) {
                        freeSlice(alloc, direction);
                        direction = asciiLowerAlloc(alloc, trimAscii(ov)) ?? g_empty_u8[0..0];
                    }
                    if (ov := fill_ov_opt) {
                        freeSlice(alloc, fill);
                        fill = asciiLowerAlloc(alloc, trimAscii(ov)) ?? g_empty_u8[0..0];
                    }
                    if (ov := ps_ov_opt) {
                        freeSlice(alloc, play_state);
                        play_state = asciiLowerAlloc(alloc, trimAscii(ov)) ?? g_empty_u8[0..0];
                    }

                    sh_idx += 1;
                    if (name.len > 0 && !std.mem.eql(u8, name, "none") && duration_ms > 0.0) {
                        * = specs.push(AnimationSpec{
                            name: name,
                            duration_ms: duration_ms,
                            delay_ms: delay_ms,
                            easing: easing,
                            iterations: iterations,
                            direction: direction,
                            fill: fill,
                            play_state: play_state,
                        }) catch {};
                    } else {
                        freeSlice(alloc, name);
                        freeSlice(alloc, easing);
                        freeSlice(alloc, direction);
                        freeSlice(alloc, fill);
                        freeSlice(alloc, play_state);
                    }
                }
                return specs;
            }
        }
        return specs;
    }

    const name_opt = lh_name_opt.?;
    defer freeSlice(alloc, name_opt);
    const dur_opt = lh_dur_opt.?;
    defer freeSlice(alloc, dur_opt);

    const delay_opt = mapGetStr(ctx, alloc, computed_map, "animation-delay");
    defer if (s := delay_opt) freeSlice(alloc, s);
    const ease_opt = mapGetStr(ctx, alloc, computed_map, "animation-timing-function");
    defer if (s := ease_opt) freeSlice(alloc, s);
    const iter_opt = mapGetStr(ctx, alloc, computed_map, "animation-iteration-count");
    defer if (s := iter_opt) freeSlice(alloc, s);
    const dir_opt = mapGetStr(ctx, alloc, computed_map, "animation-direction");
    defer if (s := dir_opt) freeSlice(alloc, s);
    const fill_opt = mapGetStr(ctx, alloc, computed_map, "animation-fill-mode");
    defer if (s := fill_opt) freeSlice(alloc, s);
    const ps_opt = mapGetStr(ctx, alloc, computed_map, "animation-play-state");
    defer if (s := ps_opt) freeSlice(alloc, s);

    let names = splitTopLevelCommas(alloc, name_opt);
    defer names.deinit();
    let durs = splitTopLevelCommas(alloc, dur_opt);
    defer durs.deinit();
    let delays = if (s := delay_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "0s");
    defer delays.deinit();
    let easings = if (s := ease_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "ease");
    defer easings.deinit();
    let iters = if (s := iter_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "1");
    defer iters.deinit();
    let dirs = if (s := dir_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "normal");
    defer dirs.deinit();
    let fills = if (s := fill_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "none");
    defer fills.deinit();
    let pstates = if (s := ps_opt) splitTopLevelCommas(alloc, s) else splitTopLevelCommas(alloc, "running");
    defer pstates.deinit();

    if (durs.items.len == 0) return specs;

    let i: usize = 0;
    while (i < names.items.len) : (i += 1) {
        let nm = trimAscii(names.items[i]);
        if (nm.len >= 2 && ((nm[0] == '"' && nm[nm.len - 1] == '"') || (nm[0] == '\'' && nm[nm.len - 1] == '\''))) {
            nm = nm[1 .. nm.len - 1];
        }
        const d_ms = parseCssTimeMs(durs.items[i % durs.items.len]) ?? 0.0;
        const dl_ms = if (delays.items.len > 0) (parseCssTimeMs(delays.items[i % delays.items.len]) ?? 0.0) else 0.0;
        const ea = if (easings.items.len > 0) (asciiLowerAlloc(alloc, easings.items[i % easings.items.len]) ?? g_empty_u8[0..0]) else (dupeStr(alloc, "ease") ?? g_empty_u8[0..0]);
        const it_raw = if (iters.items.len > 0) trimAscii(iters.items[i % iters.items.len]) else "1";
        const it_val: f64 = if (eqlIgnoreCase(it_raw, "infinite")) std.math.inf(f64) else (parseF64(it_raw) ?? 1.0);
        const dir = if (dirs.items.len > 0) (asciiLowerAlloc(alloc, dirs.items[i % dirs.items.len]) ?? g_empty_u8[0..0]) else (dupeStr(alloc, "normal") ?? g_empty_u8[0..0]);
        const fl = if (fills.items.len > 0) (asciiLowerAlloc(alloc, fills.items[i % fills.items.len]) ?? g_empty_u8[0..0]) else (dupeStr(alloc, "none") ?? g_empty_u8[0..0]);
        const ps = if (pstates.items.len > 0) (asciiLowerAlloc(alloc, pstates.items[i % pstates.items.len]) ?? g_empty_u8[0..0]) else (dupeStr(alloc, "running") ?? g_empty_u8[0..0]);

        if (nm.len > 0 && !std.mem.eql(u8, nm, "none") && d_ms > 0.0) {
            * = specs.push(AnimationSpec{
                name: dupeStr(alloc, nm) ?? g_empty_u8[0..0],
                duration_ms: d_ms,
                delay_ms: dl_ms,
                easing: ea,
                iterations: it_val,
                direction: dir,
                fill: fl,
                play_state: ps,
            }) catch {};
        } else {
            freeSlice(alloc, ea);
            freeSlice(alloc, dir);
            freeSlice(alloc, fl);
            freeSlice(alloc, ps);
        }
    }
    return specs;
}

fn evalTransitionValue(ctx: *JSContext, alloc: std.mem.Allocator, tr: *const TransitionRecord, now: f64): ([]u8)? {
    let active_ms: f64 = 0.0;
    if (tr.anim.tag == JS_TAG_OBJECT) {
        const ct = unsafe { JS_GetPropertyStr(ctx, tr.anim, "currentTime") };
        if (jsIsException(ct)) {
            clearPendingException(ctx);
            return dupeStr(alloc, tr.to_val);
        }
        defer JS_FreeValue(ctx, ct);
        if (jsIsNull(ct) || jsIsUndefined(ct)) return dupeStr(alloc, tr.to_val);
        let cur_time: f64 = 0.0;
        if (!jsValToDouble(ctx, ct, &cur_time)) return dupeStr(alloc, tr.to_val);
        active_ms = cur_time - tr.delay_ms;
    } else {
        active_ms = (now - tr.start_time) - tr.delay_ms;
    }
    if (active_ms < 0.0) return dupeStr(alloc, tr.from_val);
    if (active_ms >= tr.duration_ms) return dupeStr(alloc, tr.to_val);
    const raw_t = @max(0.0, active_ms / tr.duration_ms);
    const eased_t = evaluateAnimationEasing(ctx, tr.easing, raw_t);
    const prev_allow_kw = g_anim_allow_size_kw;
    g_anim_allow_size_kw = tr.allow_size_kw;
    defer g_anim_allow_size_kw = prev_allow_kw;
    const interp = interpolateAnimValue(ctx, alloc, tr.prop, tr.from_val, tr.to_val, eased_t, 16.0) ?? return null;
    const clamped = clampAnimPropValue(alloc, tr.prop, interp) ?? interp;
    if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(interp.ptr) }) freeSlice(alloc, interp);
    return clamped;
}

struct KfDecl {
    prop: []u8,
    val: []u8,
}

struct KfFrame {
    offset: f64,
    decls: ManagedVec<KfDecl>,
}

struct KfEntry {
    name: []u8,
    layer_order: f64 = 1.0e9,
    frames: ManagedVec<KfFrame>,
}

struct KfLayerState {
    layer_seq: i32 = 0,
    layer_map: ManagedStringMap<f64>,
}

fn kfGetOrAssignLayer(ls: *KfLayerState, alloc: std.mem.Allocator, name: []const u8): f64 {
    if (ord := ls.layer_map.get(name)) {
        return ord;
    }
    ls.layer_seq += 1;
    const ord = @as(f64, @floatFromInt(ls.layer_seq));
    const owned = dupeStr(alloc, name) ?? name;
    ls.layer_map.put(owned, ord) catch {};
    return ord;
}

fn freeKfMap(alloc: std.mem.Allocator, map: *ManagedVec<KfEntry>) {
    for (*e of map.items) {
        freeSlice(alloc, e.name);
        for (*fr of e.frames.items) {
            for (*d of fr.decls.items) {
                freeSlice(alloc, d.prop);
                freeSlice(alloc, d.val);
            }
            fr.decls.deinit();
        }
        e.frames.deinit();
    }
    map.deinit();
}

fn kfHasCallIgnoreCase(s: []const u8, needle: []const u8): bool {
    if (s.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= s.len) : (i += 1) {
        const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(s[i - 1]) && s[i - 1] != '_' && s[i - 1] != '-');
        if (prev_ok && startsWithIgnoreCase(s[i..], needle)) return true;
    }
    return false;
}

fn kfResolveRandomItem(alloc: std.mem.Allocator, raw: []const u8, depth: i32): ([]u8)? {
    if (depth > 8 || !kfHasCallIgnoreCase(raw, "random-item(")) return null;
    if (kfHasCallIgnoreCase(raw, "var(") || kfHasCallIgnoreCase(raw, "env(")) return null;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < raw.len) {
        const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(raw[i - 1]) && raw[i - 1] != '_' && raw[i - 1] != '-');
        if (prev_ok && i + 12 <= raw.len && startsWithIgnoreCase(raw[i..], "random-item(")) {
            let j: usize = i + 12;
            let d: i32 = 1;
            let in_q: u8 = 0;
            while (j < raw.len && d > 0) : (j += 1) {
                const ch = raw[j];
                if (in_q != 0) {
                    if (ch == '\\' && j + 1 < raw.len) j += 1
                    else if (ch == in_q) in_q = 0;
                    continue;
                }
                if (ch == '"' || ch == '\'') in_q = ch
                else if (ch == '(') d += 1
                else if (ch == ')') d -= 1;
            }
            if (d != 0) {
                out.deinit();
                return null;
            }
            const inner = raw[i + 12 .. j - 1];
            let parts = ManagedVec<[]const u8>.init(alloc);
            defer parts.deinit();
            let p_depth: i32 = 0;
            let b_depth: i32 = 0;
            let pq: u8 = 0;
            let ps: usize = 0;
            let k: usize = 0;
            while (k < inner.len) : (k += 1) {
                const c = inner[k];
                if (pq != 0) {
                    if (c == '\\' && k + 1 < inner.len) k += 1
                    else if (c == pq) pq = 0;
                    continue;
                }
                if (c == '"' || c == '\'') pq = c
                else if (c == '(') p_depth += 1
                else if (c == ')') { if (p_depth > 0) p_depth -= 1; }
                else if (c == '{') b_depth += 1
                else if (c == '}') { if (b_depth > 0) b_depth -= 1; }
                else if (c == ',' && p_depth == 0 && b_depth == 0) {
                    * = parts.push(inner[ps..k]) catch {
                        out.deinit();
                        return null;
                    };
                    ps = k + 1;
                }
            }
            * = parts.push(inner[ps..]) catch {
                out.deinit();
                return null;
            };
            if (parts.items.len < 2) {
                out.deinit();
                return null;
            }
            const opt_s = trimAscii(parts.items[0]);
            const n_items = parts.items.len - 1;
            let pick_idx: usize = 0;
            if (opt_s.len > 6 && startsWithIgnoreCase(opt_s, "fixed") && isAsciiSpace(opt_s[5])) {
                const num_s = trimAscii(opt_s[5..]);
                if (num_s.len == 0) {
                    out.deinit();
                    return null;
                }
                let f: f64 = 0.0;
                let parsed_ok = false;
                if (pv := std.fmt.parseFloat(f64, num_s) catch null) {
                    f = pv;
                    parsed_ok = true;
                } else if (startsWithIgnoreCase(num_s, "calc(")) {
                    const cv = animCsParseAtom(num_s);
                    if (cv.ok && cv.is_num) {
                        f = cv.num;
                        parsed_ok = true;
                    }
                }
                if (!parsed_ok) {
                    out.deinit();
                    return null;
                }
                if (std.math.isNan(f) || std.math.isInf(f)) {
                    out.deinit();
                    return null;
                }
                if (f <= 0.0) {
                    pick_idx = 0;
                } else if (f >= 1.0) {
                    pick_idx = n_items - 1;
                } else {
                    const raw_idx: usize = @intFromFloat(@floor(f * @as(f64, @floatFromInt(n_items))));
                    pick_idx = if (raw_idx >= n_items) (n_items - 1) else raw_idx;
                }
            }
            let chosen = trimAscii(parts.items[1 + pick_idx]);
            if (chosen.len >= 2 && chosen[0] == '{' && chosen[chosen.len - 1] == '}') {
                chosen = trimAscii(chosen[1 .. chosen.len - 1]);
            }
            if (chosen.len == 0) {
                out.deinit();
                return null;
            }
            if (kfHasCallIgnoreCase(chosen, "random-item(")) {
                const sub_opt = kfResolveRandomItem(alloc, chosen, depth + 1);
                if (sub_opt == null) {
                    out.deinit();
                    return null;
                }
                const sub = sub_opt.?;
                defer freeSlice(alloc, sub);
                * = out.appendSlice(sub) catch {
                    out.deinit();
                    return null;
                };
            } else {
                * = out.appendSlice(chosen) catch {
                    out.deinit();
                    return null;
                };
            }
            i = j;
            continue;
        }
        * = out.appendByte(raw[i]) catch {
            out.deinit();
            return null;
        };
        i += 1;
    }
    const trimmed = trimAscii(out.items);
    const res = dupeStr(alloc, trimmed);
    out.deinit();
    return res;
}

fn kfIsRandomOpt(raw: []const u8): bool {
    const t = trimAscii(raw);
    if (t.len == 0) return false;
    if (t.len >= 2 && t[0] == '-' && t[1] == '-') return true;
    if (t.len >= 3 && startsWithIgnoreCase(t, "ua-")) return true;
    if (eqlIgnoreCase(t, "auto") ||
        eqlIgnoreCase(t, "element-scoped") ||
        eqlIgnoreCase(t, "property-scoped") ||
        eqlIgnoreCase(t, "property-index-scoped")) return true;
    if (t.len > 6 && startsWithIgnoreCase(t, "fixed") && isAsciiSpace(t[5])) return true;
    return false;
}

fn kfResolveRandom(alloc: std.mem.Allocator, prop: []const u8, raw: []const u8): ([]u8)? {
    if (!kfHasCallIgnoreCase(raw, "random(")) return null;
    if (kfHasCallIgnoreCase(raw, "var(") || kfHasCallIgnoreCase(raw, "env(")) return null;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    let call_idx: u32 = 0;
    while (i < raw.len) {
        const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(raw[i - 1]) && raw[i - 1] != '_' && raw[i - 1] != '-');
        if (prev_ok && i + 7 <= raw.len && startsWithIgnoreCase(raw[i..], "random(")) {
            let j: usize = i + 7;
            let d: i32 = 1;
            let in_q: u8 = 0;
            while (j < raw.len && d > 0) : (j += 1) {
                const ch = raw[j];
                if (in_q != 0) {
                    if (ch == '\\' && j + 1 < raw.len) j += 1
                    else if (ch == in_q) in_q = 0;
                    continue;
                }
                if (ch == '"' || ch == '\'') in_q = ch
                else if (ch == '(') d += 1
                else if (ch == ')') d -= 1;
            }
            if (d != 0) {
                out.deinit();
                return null;
            }
            const inner = raw[i + 7 .. j - 1];
            let parts = ManagedVec<[]const u8>.init(alloc);
            defer parts.deinit();
            let p_depth: i32 = 0;
            let pq: u8 = 0;
            let ps: usize = 0;
            let k: usize = 0;
            while (k < inner.len) : (k += 1) {
                const c = inner[k];
                if (pq != 0) {
                    if (c == '\\' && k + 1 < inner.len) k += 1
                    else if (c == pq) pq = 0;
                    continue;
                }
                if (c == '"' || c == '\'') pq = c
                else if (c == '(') p_depth += 1
                else if (c == ')') { if (p_depth > 0) p_depth -= 1; }
                else if (c == ',' && p_depth == 0) {
                    * = parts.push(inner[ps..k]) catch {
                        out.deinit();
                        return null;
                    };
                    ps = k + 1;
                }
            }
            * = parts.push(inner[ps..]) catch {
                out.deinit();
                return null;
            };
            if (parts.items.len < 2 || parts.items.len > 4) {
                out.deinit();
                return null;
            }
            let has_opt = false;
            let opt_raw: []const u8 = "";
            let min_raw: []const u8 = "";
            let max_raw: []const u8 = "";
            let has_step = false;
            let step_raw: []const u8 = "";
            if (parts.items.len == 2) {
                min_raw = trimAscii(parts.items[0]);
                max_raw = trimAscii(parts.items[1]);
            } else if (parts.items.len == 4) {
                has_opt = true;
                opt_raw = trimAscii(parts.items[0]);
                min_raw = trimAscii(parts.items[1]);
                max_raw = trimAscii(parts.items[2]);
                has_step = true;
                step_raw = trimAscii(parts.items[3]);
            } else if (kfIsRandomOpt(parts.items[0])) {
                has_opt = true;
                opt_raw = trimAscii(parts.items[0]);
                min_raw = trimAscii(parts.items[1]);
                max_raw = trimAscii(parts.items[2]);
            } else {
                min_raw = trimAscii(parts.items[0]);
                max_raw = trimAscii(parts.items[1]);
                has_step = true;
                step_raw = trimAscii(parts.items[2]);
            }
            let min_v: f64 = 0.0;
            let min_u: []const u8 = "";
            let min_c: usize = 0;
            let max_v: f64 = 0.0;
            let max_u: []const u8 = "";
            let max_c: usize = 0;
            if (!parseNumberUnitPrefix(min_raw, &min_v, &min_u, &min_c) || min_c != min_raw.len ||
                !parseNumberUnitPrefix(max_raw, &max_v, &max_u, &max_c) || max_c != max_raw.len) {
                out.deinit();
                return null;
            }
            let step_v: f64 = 0.0;
            let step_u: []const u8 = "";
            let step_c: usize = 0;
            if (has_step) {
                if (!parseNumberUnitPrefix(step_raw, &step_v, &step_u, &step_c) || step_c != step_raw.len) {
                    out.deinit();
                    return null;
                }
            }
            let r: f64 = 0.5;
            if (has_opt && opt_raw.len > 6 && startsWithIgnoreCase(opt_raw, "fixed") && isAsciiSpace(opt_raw[5])) {
                if (pv := std.fmt.parseFloat(f64, trimAscii(opt_raw[5..])) catch null) {
                    r = pv;
                } else {
                    out.deinit();
                    return null;
                }
            } else {
                let h: u64 = 0xcbf29ce484222325;
                for (b of "random-kf:") { h ^= @as(u64, b); h *%= 0x100000001b3; }
                for (b of prop) { h ^= @as(u64, b); h *%= 0x100000001b3; }
                if (opt_raw.len > 0) {
                    for (b of opt_raw) { h ^= @as(u64, b); h *%= 0x100000001b3; }
                }
                call_idx += 1;
                h ^= @as(u64, call_idx);
                h *%= 0x100000001b3;
                h ^= h >> 30;
                h *%= ((0xbf58476d as u64) << 32) | (0x1ce4e5b9 as u64);
                h ^= h >> 27;
                h *%= ((0x94d049bb as u64) << 32) | (0x133111eb as u64);
                h ^= h >> 31;
                r = @as(f64, @floatFromInt(h >> 11)) / 9007199254740992.0;
            }
            const eff_max = if (max_v < min_v) min_v else max_v;
            let res_v: f64 = min_v;
            if (has_step && step_v > 0.0) {
                const raw_steps = @floor((eff_max - min_v) / step_v);
                const step_count = if (raw_steps < 0.0) 0.0 else raw_steps;
                res_v = if (r >= 1.0) (min_v + step_count * step_v) else (min_v + @floor(r * (step_count + 1.0)) * step_v);
            } else {
                res_v = min_v + r * (eff_max - min_v);
            }
            const unit_s = if (min_u.len > 0) min_u else max_u;
            const rounded = @round(res_v);
            const fmt_s = if (@abs(res_v - rounded) < 0.000001 && @abs(rounded) < 1000000000000.0)
                (std.fmt.allocPrint(alloc, "{d}{s}", .{ @as(i64, @intFromFloat(rounded)), unit_s }) catch null)
            else
                (std.fmt.allocPrint(alloc, "{d:.4}{s}", .{ res_v, unit_s }) catch null);
            if (fmt_s == null) {
                out.deinit();
                return null;
            }
            defer freeSlice(alloc, fmt_s.?);
            * = out.appendSlice(fmt_s.?) catch {
                out.deinit();
                return null;
            };
            i = j;
            continue;
        }
        * = out.appendByte(raw[i]) catch {
            out.deinit();
            return null;
        };
        i += 1;
    }
    const res = dupeStr(alloc, trimAscii(out.items));
    out.deinit();
    return res;
}

fn addKfDecl(ctx: *JSContext, alloc: std.mem.Allocator, decls: *ManagedVec<KfDecl>, prop: []const u8, val: []const u8) {
    if (prop.len == 0 || val.len == 0) return;
    let val_eff: []const u8 = val;
    let resolved_ri: ([]u8)? = null;
    defer if (rr := resolved_ri) freeSlice(alloc, rr);
    if (kfHasCallIgnoreCase(val, "random-item(") && !kfHasCallIgnoreCase(val, "var(") && !kfHasCallIgnoreCase(val, "env(")) {
        if (ri := kfResolveRandomItem(alloc, val, 0)) {
            resolved_ri = ri;
            val_eff = ri;
        } else {
            return;
        }
    }
    let resolved_r: ([]u8)? = null;
    defer if (rr := resolved_r) freeSlice(alloc, rr);
    if (kfHasCallIgnoreCase(val_eff, "random(") && !kfHasCallIgnoreCase(val_eff, "var(") && !kfHasCallIgnoreCase(val_eff, "env(")) {
        if (rv := kfResolveRandom(alloc, prop, val_eff)) {
            resolved_r = rv;
            val_eff = rv;
        }
    }
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const exp_fn = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_expandShorthand") };
    if (JS_IsFunction(ctx, exp_fn)) {
        const k_js = newJsStr(ctx, prop);
        const v_js = newJsStr(ctx, val_eff);
        const exp = callJsTwoArg(ctx, exp_fn, global, k_js, v_js);
        JS_FreeValue(ctx, k_js);
        JS_FreeValue(ctx, v_js);
        if (!jsIsException(exp)) {
            defer JS_FreeValue(ctx, exp);
            if (JS_IsArray(exp)) {
                const len_v = unsafe { JS_GetPropertyStr(ctx, exp, "length") };
                let len_f: f64 = 0.0;
                const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
                if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
                if (ok_len && len_f > 0.0) {
                    const n: u32 = @intFromFloat(len_f);
                    let i: u32 = 0;
                    while (i < n) : (i += 1) {
                        const pair = JS_GetPropertyUint32(ctx, exp, i);
                        if (!jsIsException(pair) && JS_IsArray(pair)) {
                            const p0 = JS_GetPropertyUint32(ctx, pair, 0);
                            const p1 = JS_GetPropertyUint32(ctx, pair, 1);
                            if (s0 := jsValToDupeStr(ctx, p0, alloc)) {
                                if (s1 := jsValToDupeStr(ctx, p1, alloc)) {
                                    * = decls.push(KfDecl{ prop: s0, val: s1 }) catch {};
                                } else {
                                    freeSlice(alloc, s0);
                                }
                            }
                            JS_FreeValue(ctx, p0);
                            JS_FreeValue(ctx, p1);
                        } else if (jsIsException(pair)) {
                            clearPendingException(ctx);
                        }
                        JS_FreeValue(ctx, pair);
                    }
                    JS_FreeValue(ctx, exp_fn);
                    return;
                }
            }
        } else {
            clearPendingException(ctx);
        }
    }
    JS_FreeValue(ctx, exp_fn);

    if (std.mem.eql(u8, prop, "clip-path") || std.mem.eql(u8, prop, "position-area")) {
        const tv = trimAscii(val_eff);
        if (!eqlIgnoreCase(tv, "initial") && !eqlIgnoreCase(tv, "unset") &&
            !eqlIgnoreCase(tv, "inherit") && !eqlIgnoreCase(tv, "revert") &&
            !eqlIgnoreCase(tv, "revert-layer")) {
            const global_n = JS_GetGlobalObject(ctx);
            defer JS_FreeValue(ctx, global_n);
            const norm_fn = unsafe { JS_GetPropertyStr(ctx, global_n, "__capsurf_normalizeCssSpecifiedValue") };
            defer JS_FreeValue(ctx, norm_fn);
            if (JS_IsFunction(ctx, norm_fn)) {
                const k_js = newJsStr(ctx, prop);
                const v_js = newJsStr(ctx, val_eff);
                const res = callJsTwoArg(ctx, norm_fn, global_n, k_js, v_js);
                JS_FreeValue(ctx, k_js);
                JS_FreeValue(ctx, v_js);
                if (!jsIsException(res)) {
                    defer JS_FreeValue(ctx, res);
                    if (nv := jsValToDupeStr(ctx, res, alloc)) {
                        if (p_copy := dupeStr(alloc, prop)) {
                            * = decls.push(KfDecl{ prop: p_copy, val: nv }) catch {};
                            return;
                        }
                        freeSlice(alloc, nv);
                    }
                } else {
                    clearPendingException(ctx);
                }
            }
        }
    }

    const p_copy = dupeStr(alloc, prop) ?? return;
    const v_copy_opt = dupeStr(alloc, val_eff);
    if (v_copy_opt == null) {
        freeSlice(alloc, p_copy);
        return;
    }
    const v_copy = v_copy_opt.?;
    * = decls.push(KfDecl{ prop: p_copy, val: v_copy }) catch {};
}

fn parseKeyframeOffset(sel: []const u8): f64? {
    const t = trimAscii(sel);
    if (eqlIgnoreCase(t, "from")) return 0.0;
    if (eqlIgnoreCase(t, "to")) return 1.0;
    if (t.len > 1 && t[t.len - 1] == '%') {
        if (v := parseF64(t[0 .. t.len - 1])) return v / 100.0;
    }
    return null;
}

fn parseKeyframesFromCssText(ctx: *JSContext, alloc: std.mem.Allocator, css: []const u8, map: *ManagedVec<KfEntry>, ls: *KfLayerState, cur_layer_order: f64) {
    let pos: usize = 0;
    while (pos < css.len) {
        const at_idx = std.mem.indexOfPos(u8, css, pos, "@") ?? break;
        let cur = at_idx + 1;
        if (startsWithIgnoreCase(css[cur..css.len], "layer") &&
            (cur + 5 == css.len || isAsciiSpace(css[cur + 5]) || css[cur + 5] == '{' || css[cur + 5] == ';'))
        {
            cur += 5;
            const hdr_start = cur;
            while (cur < css.len && css[cur] != '{' && css[cur] != ';') : (cur += 1) {}
            const hdr = trimAscii(css[hdr_start..cur]);
            if (cur < css.len && css[cur] == ';') {
                let lit = std.mem.splitScalar(u8, hdr, ',');
                while (lpart_raw := lit.next()) {
                    const lpart = trimAscii(lpart_raw);
                    if (lpart.len > 0) {
                        * = kfGetOrAssignLayer(ls, alloc, lpart);
                    }
                }
                pos = cur + 1;
                continue;
            } else if (cur < css.len && css[cur] == '{') {
                cur += 1;
                const lbody_start = cur;
                let ldepth: usize = 1;
                while (cur < css.len && ldepth > 0) : (cur += 1) {
                    if (css[cur] == '{') ldepth += 1 else if (css[cur] == '}') ldepth -= 1;
                }
                if (ldepth == 0) {
                    const lbody = css[lbody_start .. cur - 1];
                    let sub_ord: f64 = 0.0;
                    if (hdr.len > 0) {
                        sub_ord = kfGetOrAssignLayer(ls, alloc, hdr);
                    } else {
                        ls.layer_seq += 1;
                        sub_ord = @as(f64, @floatFromInt(ls.layer_seq));
                    }
                    parseKeyframesFromCssText(ctx, alloc, lbody, map, ls, sub_ord);
                    pos = cur;
                    continue;
                }
            }
            pos = cur;
            continue;
        }
        if (startsWithIgnoreCase(css[cur..css.len], "-webkit-keyframes")) {
            cur += 17;
        } else if (startsWithIgnoreCase(css[cur..css.len], "-moz-keyframes")) {
            cur += 14;
        } else if (startsWithIgnoreCase(css[cur..css.len], "keyframes")) {
            cur += 9;
        } else {
            pos = cur;
            continue;
        }
        while (cur < css.len && isAsciiSpace(css[cur])) : (cur += 1) {}
        const name_start = cur;
        while (cur < css.len && !isAsciiSpace(css[cur]) && css[cur] != '{') : (cur += 1) {}
        const kf_name = trimAscii(css[name_start..cur]);
        while (cur < css.len && isAsciiSpace(css[cur])) : (cur += 1) {}
        if (cur >= css.len || css[cur] != '{' || kf_name.len == 0) {
            pos = cur + 1;
            continue;
        }
        cur += 1;
        const body_start = cur;
        let depth: usize = 1;
        while (cur < css.len && depth > 0) : (cur += 1) {
            if (css[cur] == '{') depth += 1 else if (css[cur] == '}') depth -= 1;
        }
        if (depth != 0) break;
        const body = css[body_start .. cur - 1];
        pos = cur;

        let frames = ManagedVec<KfFrame>.init(alloc);
        let b_pos: usize = 0;
        while (b_pos < body.len) {
            const lb = std.mem.indexOfPos(u8, body, b_pos, "{") ?? break;
            const rb = std.mem.indexOfPos(u8, body, lb + 1, "}") ?? break;
            const sels_str = body[b_pos..lb];
            const decl_text = body[lb + 1 .. rb];
            b_pos = rb + 1;

            let decls = ManagedVec<KfDecl>.init(alloc);
            let d_pos: usize = 0;
            while (d_pos < decl_text.len) {
                const semi = std.mem.indexOfPos(u8, decl_text, d_pos, ";") ?? decl_text.len;
                const item = decl_text[d_pos..semi];
                d_pos = if (semi < decl_text.len) semi + 1 else decl_text.len;
                const colon = std.mem.indexOfScalar(u8, item, ':') ?? continue;
                const raw_k = trimAscii(item[0..colon]);
                let raw_v = trimAscii(item[colon + 1 .. item.len]);
                if (endsWithIgnoreCase(raw_v, "!important")) {
                    continue;
                }
                const k_owned = if (std.mem.startsWith(u8, raw_k, "--")) (dupeStr(alloc, raw_k) ?? continue) else (asciiLowerAlloc(alloc, raw_k) ?? continue);
                addKfDecl(ctx, alloc, &decls, k_owned, raw_v);
                freeSlice(alloc, k_owned);
            }

            let sels = splitTopLevelCommas(alloc, sels_str);
            defer sels.deinit();
            for (sel of sels.items) {
                if (off := parseKeyframeOffset(sel)) {
                    let f_decls = ManagedVec<KfDecl>.init(alloc);
                    for (d of decls.items) {
                        const pk = dupeStr(alloc, d.prop) ?? g_empty_u8[0..0];
                        const pv = dupeStr(alloc, d.val) ?? g_empty_u8[0..0];
                        * = f_decls.push(KfDecl{ prop: pk, val: pv }) catch {};
                    }
                    * = frames.push(KfFrame{ offset: off, decls: f_decls }) catch {};
                }
            }
            for (d of decls.items) {
                freeSlice(alloc, d.prop);
                freeSlice(alloc, d.val);
            }
            decls.deinit();
        }

        if (frames.items.len > 0) {
            // Sort by offset
            let si: usize = 1;
            while (si < frames.items.len) : (si += 1) {
                const key = frames.items[si];
                let sj = si;
                while (sj > 0 && frames.items[sj - 1].offset > key.offset) : (sj -= 1) {
                    frames.items[sj] = frames.items[sj - 1];
                }
                frames.items[sj] = key;
            }
            * = map.push(KfEntry{
                name: dupeStr(alloc, kf_name) ?? emptyMutU8(),
                layer_order: cur_layer_order,
                frames: frames,
            }) catch {};
        } else {
            frames.deinit();
        }
    }
}

fn collectStyleNodesRecursive(ctx: *JSContext, root: JSValue, out_arr: JSValue, out_idx: *u32, depth: u32) {
    if (depth > 16 || root.tag != JS_TAG_OBJECT) return;
    const qsa = unsafe { JS_GetPropertyStr(ctx, root, "querySelectorAll") };
    if (!JS_IsFunction(ctx, qsa)) {
        if (jsIsException(qsa)) clearPendingException(ctx) else JS_FreeValue(ctx, qsa);
        return;
    }
    defer JS_FreeValue(ctx, qsa);

    const style_sel = newJsStr(ctx, "style");
    const styles = callJsOneArg(ctx, qsa, root, style_sel);
    JS_FreeValue(ctx, style_sel);
    if (!jsIsException(styles) && styles.tag == JS_TAG_OBJECT) {
        const slen_v = unsafe { JS_GetPropertyStr(ctx, styles, "length") };
        let slen_f: f64 = 0.0;
        const ok_slen = !jsIsException(slen_v) && jsValToDouble(ctx, slen_v, &slen_f);
        if (jsIsException(slen_v)) clearPendingException(ctx) else JS_FreeValue(ctx, slen_v);
        if (ok_slen && slen_f > 0.0) {
            const sn_count: u32 = @intFromFloat(slen_f);
            let si: u32 = 0;
            while (si < sn_count) : (si += 1) {
                const sn = JS_GetPropertyUint32(ctx, styles, si);
                if (!jsIsException(sn) && sn.tag == JS_TAG_OBJECT) {
                    * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, sn);
                    out_idx.* += 1;
                } else if (jsIsException(sn)) {
                    clearPendingException(ctx);
                } else {
                    JS_FreeValue(ctx, sn);
                }
            }
        }
        JS_FreeValue(ctx, styles);
    } else if (jsIsException(styles)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, styles);
    }

    const all_sel = newJsStr(ctx, "*");
    const els = callJsOneArg(ctx, qsa, root, all_sel);
    JS_FreeValue(ctx, all_sel);
    if (!jsIsException(els) && els.tag == JS_TAG_OBJECT) {
        const elen_v = unsafe { JS_GetPropertyStr(ctx, els, "length") };
        let elen_f: f64 = 0.0;
        const ok_elen = !jsIsException(elen_v) && jsValToDouble(ctx, elen_v, &elen_f);
        if (jsIsException(elen_v)) clearPendingException(ctx) else JS_FreeValue(ctx, elen_v);
        if (ok_elen && elen_f > 0.0) {
            const el_count: u32 = @intFromFloat(elen_f);
            let ei: u32 = 0;
            while (ei < el_count) : (ei += 1) {
                const el = JS_GetPropertyUint32(ctx, els, ei);
                if (!jsIsException(el) && el.tag == JS_TAG_OBJECT) {
                    const sr = unsafe { JS_GetPropertyStr(ctx, el, "_shadowRoot") };
                    if (!jsIsException(sr) && sr.tag == JS_TAG_OBJECT) {
                        collectStyleNodesRecursive(ctx, sr, out_arr, out_idx, depth + 1);
                    }
                    if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
                }
                if (jsIsException(el)) clearPendingException(ctx) else JS_FreeValue(ctx, el);
            }
        }
        JS_FreeValue(ctx, els);
    } else if (jsIsException(els)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, els);
    }
}

fn collectAllStyleNodes(ctx: *JSContext, doc: JSValue): JSValue {
    const out_arr = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    collectStyleNodesRecursive(ctx, doc, out_arr, &out_idx, 0);
    return out_arr;
}

fn collectAllElementsRecursive(ctx: *JSContext, root: JSValue, out_arr: JSValue, out_idx: *u32, depth: u32) {
    if (depth > 16 || root.tag != JS_TAG_OBJECT) return;
    const qsa = unsafe { JS_GetPropertyStr(ctx, root, "querySelectorAll") };
    if (!JS_IsFunction(ctx, qsa)) {
        if (jsIsException(qsa)) clearPendingException(ctx) else JS_FreeValue(ctx, qsa);
        return;
    }
    defer JS_FreeValue(ctx, qsa);

    const all_sel = newJsStr(ctx, "*");
    const els = callJsOneArg(ctx, qsa, root, all_sel);
    JS_FreeValue(ctx, all_sel);
    if (!jsIsException(els) && els.tag == JS_TAG_OBJECT) {
        const elen_v = unsafe { JS_GetPropertyStr(ctx, els, "length") };
        let elen_f: f64 = 0.0;
        const ok_elen = !jsIsException(elen_v) && jsValToDouble(ctx, elen_v, &elen_f);
        if (jsIsException(elen_v)) clearPendingException(ctx) else JS_FreeValue(ctx, elen_v);
        if (ok_elen && elen_f > 0.0) {
            const el_count: u32 = @intFromFloat(elen_f);
            let ei: u32 = 0;
            while (ei < el_count) : (ei += 1) {
                const el = JS_GetPropertyUint32(ctx, els, ei);
                if (!jsIsException(el) && el.tag == JS_TAG_OBJECT) {
                    const sr = unsafe { JS_GetPropertyStr(ctx, el, "_shadowRoot") };
                    * = JS_SetPropertyUint32(ctx, out_arr, out_idx.*, el);
                    out_idx.* += 1;
                    if (!jsIsException(sr) && sr.tag == JS_TAG_OBJECT) {
                        collectAllElementsRecursive(ctx, sr, out_arr, out_idx, depth + 1);
                    }
                    if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
                } else if (jsIsException(el)) {
                    clearPendingException(ctx);
                } else {
                    JS_FreeValue(ctx, el);
                }
            }
        }
        JS_FreeValue(ctx, els);
    } else if (jsIsException(els)) {
        clearPendingException(ctx);
    } else {
        JS_FreeValue(ctx, els);
    }
}

fn collectAllElements(ctx: *JSContext, doc: JSValue): JSValue {
    const out_arr = JS_NewArray(ctx);
    let out_idx: u32 = 0;
    collectAllElementsRecursive(ctx, doc, out_arr, &out_idx, 0);
    return out_arr;
}

fn getShadowRootIfShadow(ctx: *JSContext, el: JSValue): JSValue {
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    const grn = unsafe { JS_GetPropertyStr(ctx, el, "getRootNode") };
    if (!JS_IsFunction(ctx, grn)) {
        if (jsIsException(grn)) clearPendingException(ctx) else JS_FreeValue(ctx, grn);
        return jsNull();
    }
    const root = callJsZeroArg(ctx, grn, el);
    JS_FreeValue(ctx, grn);
    if (jsIsException(root) || root.tag != JS_TAG_OBJECT) {
        if (jsIsException(root)) clearPendingException(ctx) else JS_FreeValue(ctx, root);
        return jsNull();
    }
    const nt_v = unsafe { JS_GetPropertyStr(ctx, root, "nodeType") };
    let nt_f: f64 = 0.0;
    const ok_nt = !jsIsException(nt_v) && jsValToDouble(ctx, nt_v, &nt_f);
    if (jsIsException(nt_v)) clearPendingException(ctx) else JS_FreeValue(ctx, nt_v);
    if (ok_nt && nt_f == 11.0) return root;
    JS_FreeValue(ctx, root);
    return jsNull();
}

const KF_CACHE_CAP: usize = 16;

struct KfCacheSlot {
    ctx_ptr: usize,
    style_count: u32,
    total_len: usize,
    combined_hash: u64,
    last_use: u64,
    map: ManagedVec<KfEntry>,
}

@tls let g_kf_cache: ManagedVec<KfCacheSlot> = ManagedVec<KfCacheSlot>.init(std.heap.c_allocator);
@tls let g_kf_cache_tick: u64 = 0;

fn cloneKfMap(alloc: std.mem.Allocator, src: *const ManagedVec<KfEntry>): ManagedVec<KfEntry> {
    let dst = ManagedVec<KfEntry>.init(alloc);
    for (entry of src.items) {
        let frames = ManagedVec<KfFrame>.init(alloc);
        for (fr of entry.frames.items) {
            let decls = ManagedVec<KfDecl>.init(alloc);
            for (d of fr.decls.items) {
                const pk = dupeStr(alloc, d.prop) ?? emptyMutU8();
                const pv = dupeStr(alloc, d.val) ?? emptyMutU8();
                * = decls.push(KfDecl{ prop: pk, val: pv }) catch {};
            }
            * = frames.push(KfFrame{ offset: fr.offset, decls: decls }) catch {};
        }
        const name_copy = dupeStr(alloc, entry.name) ?? emptyMutU8();
        * = dst.push(KfEntry{
            name: name_copy,
            layer_order: entry.layer_order,
            frames: frames,
        }) catch {};
    }
    return dst;
}

fn computeStyleNodesHash(ctx: *JSContext, style_nodes: JSValue, count: u32, out_total_len: *usize, out_hash: *u64) {
    let total_len: usize = 0;
    let h: u64 = 0x9e3779b97f4a7c15;
    let i: u32 = 0;
    while (i < count) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, style_nodes, i);
        if (jsIsException(sn) || sn.tag != JS_TAG_OBJECT) {
            if (jsIsException(sn)) clearPendingException(ctx) else JS_FreeValue(ctx, sn);
            continue;
        }
        defer JS_FreeValue(ctx, sn);
        const txt_v = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
        if (!jsIsException(txt_v) && !jsIsNull(txt_v) && !jsIsUndefined(txt_v)) {
            let len: usize = 0;
            const ptr = JS_ToCStringLen2(ctx, &len, txt_v, 0);
            if (ptr != null) {
                defer JS_FreeCString(ctx, ptr);
                const seed: u64 = h ^ (@as(u64, i) << 32) ^ @as(u64, len);
                if (len > 0) {
                    const css = unsafe { ptr.?[0..len] };
                    h = std.hash.Wyhash.hash(seed, css);
                } else {
                    h = std.hash.Wyhash.hash(seed, "");
                }
                total_len += len;
            } else {
                clearPendingException(ctx);
            }
        } else if (jsIsException(txt_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, txt_v);
    }
    out_total_len.* = total_len;
    out_hash.* = h;
}

fn extractKeyframesMap(ctx: *JSContext, alloc: std.mem.Allocator, style_nodes: JSValue): ManagedVec<KfEntry> {
    let map = ManagedVec<KfEntry>.init(alloc);
    if (style_nodes.tag != JS_TAG_OBJECT) return map;
    const len_v = unsafe { JS_GetPropertyStr(ctx, style_nodes, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len || len_f <= 0.0) return map;

    const count: u32 = @intFromFloat(len_f);
    const ctx_ptr: usize = unsafe { @intFromPtr(ctx) };
    let total_len: usize = 0;
    let combined_hash: u64 = 0;
    computeStyleNodesHash(ctx, style_nodes, count, &total_len, &combined_hash);

    g_kf_cache_tick += 1;
    for (*slot of g_kf_cache.items) {
        if (slot.ctx_ptr == ctx_ptr && slot.style_count == count && slot.total_len == total_len && slot.combined_hash == combined_hash) {
            slot.last_use = g_kf_cache_tick;
            map.deinit();
            return cloneKfMap(alloc, &slot.map);
        }
    }

    let ls = KfLayerState{ layer_map: ManagedStringMap<f64>.init(alloc) };
    defer ls.layer_map.deinit();
    let i: u32 = 0;
    while (i < count) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, style_nodes, i);
        if (jsIsException(sn) || sn.tag != JS_TAG_OBJECT) {
            if (jsIsException(sn)) clearPendingException(ctx) else JS_FreeValue(ctx, sn);
            continue;
        }
        defer JS_FreeValue(ctx, sn);
        const txt_v = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
        if (!jsIsException(txt_v) && !jsIsNull(txt_v) && !jsIsUndefined(txt_v)) {
            if (css := jsValToDupeStr(ctx, txt_v, alloc)) {
                defer freeSlice(alloc, css);
                if (std.mem.indexOf(u8, css, "keyframes") != null || std.mem.indexOf(u8, css, "@layer") != null) {
                    parseKeyframesFromCssText(ctx, alloc, css, &map, &ls, 1.0e9);
                }
            }
        } else if (jsIsException(txt_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, txt_v);
    }

    const cache_alloc = std.heap.c_allocator;
    const cached_map = cloneKfMap(cache_alloc, &map);
    const new_slot = KfCacheSlot{
        ctx_ptr: ctx_ptr,
        style_count: count,
        total_len: total_len,
        combined_hash: combined_hash,
        last_use: g_kf_cache_tick,
        map: cached_map,
    };
    if (g_kf_cache.items.len < KF_CACHE_CAP) {
        * = g_kf_cache.push(new_slot) catch {
            let tmp = new_slot.map;
            freeKfMap(cache_alloc, &tmp);
        };
    } else {
        let evict_idx: usize = 0;
        let min_use: u64 = g_kf_cache.items[0].last_use;
        let si: usize = 1;
        while (si < g_kf_cache.items.len) : (si += 1) {
            if (g_kf_cache.items[si].last_use < min_use) {
                min_use = g_kf_cache.items[si].last_use;
                evict_idx = si;
            }
        }
        freeKfMap(cache_alloc, &g_kf_cache.items[evict_idx].map);
        g_kf_cache.items[evict_idx] = new_slot;
    }
    return map;
}

fn extractShadowKeyframesMap(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): ManagedVec<KfEntry> {
    const shadow_root = getShadowRootIfShadow(ctx, el);
    defer JS_FreeValue(ctx, shadow_root);
    let shadow_kf_map = ManagedVec<KfEntry>.init(alloc);
    if (shadow_root.tag == JS_TAG_OBJECT) {
        const sqsa = unsafe { JS_GetPropertyStr(ctx, shadow_root, "querySelectorAll") };
        if (JS_IsFunction(ctx, sqsa)) {
            const ssel_js = newJsStr(ctx, "style");
            const ssnodes = callJsOneArg(ctx, sqsa, shadow_root, ssel_js);
            JS_FreeValue(ctx, ssel_js);
            if (!jsIsException(ssnodes)) {
                shadow_kf_map = extractKeyframesMap(ctx, alloc, ssnodes);
                JS_FreeValue(ctx, ssnodes);
            } else {
                clearPendingException(ctx);
            }
        }
        if (jsIsException(sqsa)) clearPendingException(ctx) else JS_FreeValue(ctx, sqsa);
    }
    return shadow_kf_map;
}

fn findKfFrames(map: *const ManagedVec<KfEntry>, name: []const u8): ([]const KfFrame)? {
    let best: ([]const KfFrame)? = null;
    let best_ord: f64 = -1.0;
    for (entry of map.items) {
        if (std.mem.eql(u8, entry.name, name)) {
            if (best == null || entry.layer_order >= best_ord) {
                best = entry.frames.items;
                best_ord = entry.layer_order;
            }
        }
    }
    return best;
}

struct PropFrame {
    offset: f64,
    val: []const u8,
    composite: []u8,
}

struct PropValPair {
    prop: []u8,
    val: []u8,
}

fn animGetIntProp(ctx: *JSContext, obj: JSValue, prop: [*:0]const u8, def: i32): i32 {
    const v = unsafe { JS_GetPropertyStr(ctx, obj, prop) };
    if (jsIsException(v)) {
        clearPendingException(ctx);
        return def;
    }
    defer JS_FreeValue(ctx, v);
    let d: f64 = 0.0;
    if (jsValToDouble(ctx, v, &d)) {
        return @as(i32, @intFromFloat(@trunc(d)));
    }
    return def;
}

fn animHasSiblingCall(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (startsWithIgnoreCase(s[i..], "sibling-index") || startsWithIgnoreCase(s[i..], "sibling-count")) {
            let j = i + 13;
            while (j < s.len && isAsciiSpace(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && isAsciiSpace(s[j])) : (j += 1) {}
                if (j < s.len && s[j] == ')') return true;
            }
        }
    }
    return false;
}

fn animResolveSiblingCalls(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    el: JSValue,
    val: []const u8,
    cached_si: *i32,
    cached_sc: *i32,
): []const u8 {
    if (!animHasSiblingCall(val)) return dupeStr(alloc, val) ?? emptyMutU8();

    if (cached_si.* <= 0 || cached_sc.* <= 0) {
        let si: i32 = 1;
        let sc: i32 = 1;
        if (el.tag == JS_TAG_OBJECT) {
            let sib_list = jsNull();
            let has_sib_list = false;
            const slot = unsafe { JS_GetPropertyStr(ctx, el, "assignedSlot") };
            if (jsIsException(slot)) {
                clearPendingException(ctx);
            } else {
                defer JS_FreeValue(ctx, slot);
                if (slot.tag == JS_TAG_OBJECT) {
                    const an_fn = unsafe { JS_GetPropertyStr(ctx, slot, "assignedNodes") };
                    if (jsIsException(an_fn)) {
                        clearPendingException(ctx);
                    } else {
                        defer JS_FreeValue(ctx, an_fn);
                        if (JS_IsFunction(ctx, an_fn)) {
                            const opts = JS_NewObject(ctx);
                            defer JS_FreeValue(ctx, opts);
                            * = unsafe { JS_SetPropertyStr(ctx, opts, "flatten", jsBool(true)) };
                            const nodes = callJsOneArg(ctx, an_fn, slot, opts);
                            if (!jsIsException(nodes)) {
                                defer JS_FreeValue(ctx, nodes);
                                const arr = JS_NewArray(ctx);
                                let out_idx: u32 = 0;
                                const n_len = animGetIntProp(ctx, nodes, "length", 0);
                                let k: i32 = 0;
                                while (k < n_len) : (k += 1) {
                                    const nd = JS_GetPropertyUint32(ctx, nodes, @as(u32, @intCast(k)));
                                    if (jsIsException(nd)) {
                                        clearPendingException(ctx);
                                        continue;
                                    }
                                    if (nd.tag == JS_TAG_OBJECT && animGetIntProp(ctx, nd, "nodeType", 0) == 1) {
                                        * = JS_SetPropertyUint32(ctx, arr, out_idx, nd);
                                        out_idx += 1;
                                    } else {
                                        JS_FreeValue(ctx, nd);
                                    }
                                }
                                sib_list = arr;
                                has_sib_list = true;
                            } else {
                                clearPendingException(ctx);
                            }
                        }
                    }
                }
            }
            if (!has_sib_list) {
                let pn = unsafe { JS_GetPropertyStr(ctx, el, "parentElement") };
                if (jsIsException(pn)) {
                    clearPendingException(ctx);
                    pn = jsNull();
                } else if (jsIsNull(pn) || jsIsUndefined(pn)) {
                    JS_FreeValue(ctx, pn);
                    pn = unsafe { JS_GetPropertyStr(ctx, el, "parentNode") };
                    if (jsIsException(pn)) {
                        clearPendingException(ctx);
                        pn = jsNull();
                    }
                }
                defer JS_FreeValue(ctx, pn);
                if (pn.tag == JS_TAG_OBJECT) {
                    const ch = unsafe { JS_GetPropertyStr(ctx, pn, "children") };
                    if (jsIsException(ch)) {
                        clearPendingException(ctx);
                    } else {
                        sib_list = ch;
                        has_sib_list = (sib_list.tag == JS_TAG_OBJECT);
                    }
                }
            }
            defer JS_FreeValue(ctx, sib_list);
            if (has_sib_list) {
                const s_len = animGetIntProp(ctx, sib_list, "length", 0);
                if (s_len > 0) {
                    sc = s_len;
                    let k: i32 = 0;
                    while (k < s_len) : (k += 1) {
                        const item = JS_GetPropertyUint32(ctx, sib_list, @as(u32, @intCast(k)));
                        if (jsIsException(item)) {
                            clearPendingException(ctx);
                            continue;
                        }
                        defer JS_FreeValue(ctx, item);
                        if (sameJsObj(item, el)) {
                            si = k + 1;
                            break;
                        }
                    }
                }
            }
        }
        cached_si.* = si;
        cached_sc.* = sc;
    }

    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < val.len) {
        if (startsWithIgnoreCase(val[i..], "sibling-index")) {
            let j = i + 13;
            while (j < val.len && isAsciiSpace(val[j])) : (j += 1) {}
            if (j < val.len && val[j] == '(') {
                j += 1;
                while (j < val.len && isAsciiSpace(val[j])) : (j += 1) {}
                if (j < val.len && val[j] == ')') {
                    let num_buf: [24]u8 = undefined;
                    const num_s = std.fmt.bufPrint(&num_buf, "{d}", .{cached_si.*}) catch "1";
                    out.appendSlice(num_s) catch {
                        out.deinit();
                        return dupeStr(alloc, val) ?? emptyMutU8();
                    };
                    i = j + 1;
                    continue;
                }
            }
        } else if (startsWithIgnoreCase(val[i..], "sibling-count")) {
            let j = i + 13;
            while (j < val.len && isAsciiSpace(val[j])) : (j += 1) {}
            if (j < val.len && val[j] == '(') {
                j += 1;
                while (j < val.len && isAsciiSpace(val[j])) : (j += 1) {}
                if (j < val.len && val[j] == ')') {
                    let num_buf: [24]u8 = undefined;
                    const num_s = std.fmt.bufPrint(&num_buf, "{d}", .{cached_sc.*}) catch "1";
                    out.appendSlice(num_s) catch {
                        out.deinit();
                        return dupeStr(alloc, val) ?? emptyMutU8();
                    };
                    i = j + 1;
                    continue;
                }
            }
        }
        out.appendByte(val[i]) catch {
            out.deinit();
            return dupeStr(alloc, val) ?? emptyMutU8();
        };
        i += 1;
    }
    return out.toOwnedSlice() catch dupeStr(alloc, val) ?? emptyMutU8();
}

fn evalCssAnimationStyles(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    anim_rec: *const CssAnimRecord,
    frames: []const KfFrame,
    now: f64,
    base_styles: JSValue,
    el: JSValue,
): ManagedVec<PropValPair> {
    let out = ManagedVec<PropValPair>.init(alloc);
    if (frames.len == 0) return out;

    let local_time: f64 = 0.0;
    let eff_delay = anim_rec.delay_ms;
    let eff_duration = anim_rec.duration_ms;
    let eff_iterations = anim_rec.iterations;
    let eff_fill = dupeStr(alloc, anim_rec.fill) ?? emptyMutU8();
    defer freeSlice(alloc, eff_fill);
    let eff_direction = dupeStr(alloc, anim_rec.direction) ?? emptyMutU8();
    defer freeSlice(alloc, eff_direction);
    let eff_easing = dupeStr(alloc, anim_rec.easing) ?? emptyMutU8();
    defer freeSlice(alloc, eff_easing);

    if (anim_rec.anim.tag == JS_TAG_OBJECT) {
        const ps = readObjPropStr(ctx, alloc, anim_rec.anim, "playState") ?? dupeStr(alloc, "") ?? emptyMutU8();
        const is_idle = std.mem.eql(u8, ps, "idle");
        freeSlice(alloc, ps);
        if (is_idle) return out;

        const ct_v = unsafe { JS_GetPropertyStr(ctx, anim_rec.anim, "currentTime") };
        if (jsIsException(ct_v) || jsIsNull(ct_v) || jsIsUndefined(ct_v)) {
            if (jsIsException(ct_v)) clearPendingException(ctx) else JS_FreeValue(ctx, ct_v);
            return out;
        }
        const ok_ct = jsValToDouble(ctx, ct_v, &local_time);
        JS_FreeValue(ctx, ct_v);
        if (!ok_ct) return out;

        const eff = unsafe { JS_GetPropertyStr(ctx, anim_rec.anim, "effect") };
        if (!jsIsException(eff) && eff.tag == JS_TAG_OBJECT) {
            const gt_fn = unsafe { JS_GetPropertyStr(ctx, eff, "getTiming") };
            if (JS_IsFunction(ctx, gt_fn)) {
                const eff_t = callJsZeroArg(ctx, gt_fn, eff);
                if (!jsIsException(eff_t) && eff_t.tag == JS_TAG_OBJECT) {
                    const dl_v = unsafe { JS_GetPropertyStr(ctx, eff_t, "delay") };
                    if (!jsIsException(dl_v)) {
                        let d: f64 = 0.0;
                        if (jsValToDouble(ctx, dl_v, &d)) eff_delay = d;
                    } else clearPendingException(ctx);
                    JS_FreeValue(ctx, dl_v);

                    const dr_v = unsafe { JS_GetPropertyStr(ctx, eff_t, "duration") };
                    if (!jsIsException(dr_v)) {
                        let d: f64 = 0.0;
                        if (jsValToDouble(ctx, dr_v, &d)) eff_duration = d;
                    } else clearPendingException(ctx);
                    JS_FreeValue(ctx, dr_v);

                    const it_v = unsafe { JS_GetPropertyStr(ctx, eff_t, "iterations") };
                    if (!jsIsException(it_v)) {
                        let d: f64 = 0.0;
                        if (jsValToDouble(ctx, it_v, &d)) eff_iterations = d;
                    } else clearPendingException(ctx);
                    JS_FreeValue(ctx, it_v);

                    if (fl := readObjPropStr(ctx, alloc, eff_t, "fill")) {
                        freeSlice(alloc, eff_fill);
                        eff_fill = fl;
                    }
                    if (dr := readObjPropStr(ctx, alloc, eff_t, "direction")) {
                        freeSlice(alloc, eff_direction);
                        eff_direction = dr;
                    }
                    if (ea := readObjPropStr(ctx, alloc, eff_t, "easing")) {
                        freeSlice(alloc, eff_easing);
                        eff_easing = ea;
                    }
                } else if (jsIsException(eff_t)) {
                    clearPendingException(ctx);
                }
                JS_FreeValue(ctx, eff_t);
            }
            JS_FreeValue(ctx, gt_fn);
        } else if (jsIsException(eff)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, eff);
    } else {
        local_time = if (std.mem.eql(u8, anim_rec.play_state, "paused")) 0.0 else (now - anim_rec.start_time);
    }

    const active_ms = local_time - eff_delay;
    const total_ms = if (std.math.isInf(eff_iterations)) std.math.inf(f64) else eff_duration * eff_iterations;
    if (active_ms < 0.0 && !std.mem.eql(u8, eff_fill, "backwards") && !std.mem.eql(u8, eff_fill, "both")) return out;
    if (active_ms >= total_ms && !std.mem.eql(u8, eff_fill, "forwards") && !std.mem.eql(u8, eff_fill, "both")) return out;

    let progress: f64 = 0.0;
    if (active_ms <= 0.0) {
        progress = if (std.mem.eql(u8, eff_direction, "reverse") || std.mem.eql(u8, eff_direction, "alternate-reverse")) 1.0 else 0.0;
    } else if (active_ms >= total_ms) {
        if (eff_iterations == 0.0) {
            progress = if (std.mem.eql(u8, eff_direction, "reverse") || std.mem.eql(u8, eff_direction, "alternate-reverse")) 1.0 else 0.0;
        } else {
            const frac = @rem(eff_iterations, 1.0);
            const base_p = if (frac == 0.0) 1.0 else frac;
            const last_iter: usize = @intFromFloat(@max(0.0, @ceil(eff_iterations) - 1.0));
            const rev = std.mem.eql(u8, eff_direction, "reverse") ||
                (std.mem.eql(u8, eff_direction, "alternate") && (last_iter % 2) == 1) ||
                (std.mem.eql(u8, eff_direction, "alternate-reverse") && (last_iter % 2) == 0);
            progress = if (rev) (1.0 - base_p) else base_p;
        }
    } else {
        const iter_idx: usize = @intFromFloat(@floor(active_ms / eff_duration));
        progress = @rem(active_ms, eff_duration) / eff_duration;
        const rev = std.mem.eql(u8, eff_direction, "reverse") ||
            (std.mem.eql(u8, eff_direction, "alternate") && (iter_idx % 2) == 1) ||
            (std.mem.eql(u8, eff_direction, "alternate-reverse") && (iter_idx % 2) == 0);
        if (rev) progress = 1.0 - progress;
    }
    const eased_p = evaluateAnimationEasing(ctx, eff_easing, progress);

    let all_props = ManagedVec<[]const u8>.init(alloc);
    defer all_props.deinit();
    for (fr of frames) {
        for (d of fr.decls.items) {
            let found = false;
            for (ap of all_props.items) {
                if (std.mem.eql(u8, ap, d.prop)) {
                    found = true;
                    break;
                }
            }
            if (!found) * = all_props.push(d.prop) catch {};
        }
    }

    // Move font-size to front
    let fs_i: usize = 0;
    while (fs_i < all_props.items.len) : (fs_i += 1) {
        if (std.mem.eql(u8, all_props.items[fs_i], "font-size") && fs_i > 0) {
            const tmp = all_props.items[fs_i];
            let k = fs_i;
            while (k > 0) : (k -= 1) {
                all_props.items[k] = all_props.items[k - 1];
            }
            all_props.items[0] = tmp;
            break;
        }
    }

    let cur_fs_px: f64 = 16.0;
    if (bs_fs := mapGetStr(ctx, alloc, base_styles, "font-size")) {
        defer freeSlice(alloc, bs_fs);
        const t = trimAscii(bs_fs);
        if (endsWithIgnoreCase(t, "px") && t.len > 2) {
            if (v := parseF64(t[0 .. t.len - 2])) cur_fs_px = v;
        }
    }

    let cached_si: i32 = 0;
    let cached_sc: i32 = 0;

    const prev_allow_kw = g_anim_allow_size_kw;
    defer g_anim_allow_size_kw = prev_allow_kw;
    const prev_vp = setAnimViewportForEl(ctx, el);
    defer restoreAnimViewport(prev_vp);
    let has_sizing_prop = false;
    for (p of all_props.items) {
        if (isAnimSizingProp(p)) {
            has_sizing_prop = true;
            break;
        }
    }
    if (has_sizing_prop) {
        if (base_styles.tag == JS_TAG_OBJECT) {
            restoreAutoMinSizingInSnapshot(ctx, alloc, el, "", base_styles);
        }
        g_anim_allow_size_kw = resolveAllowSizeKeywords(ctx, alloc, el, base_styles);
    }

    for (prop of all_props.items) {
        if (std.mem.eql(u8, prop, "text-combine-upright") || std.mem.eql(u8, prop, "unicode-bidi") ||
            std.mem.eql(u8, prop, "direction") || std.mem.eql(u8, prop, "animation-composition") ||
            std.mem.eql(u8, prop, "interpolate-size"))
        {
            continue;
        }
        let prop_frames = ManagedVec<PropFrame>.init(alloc);
        defer {
            for (pf of prop_frames.items) {
                freeSlice(alloc, pf.val);
                freeSlice(alloc, pf.composite);
            }
            prop_frames.deinit();
        }

        for (fr of frames) {
            let val_s: ([]const u8)? = null;
            let comp_s: []const u8 = "replace";
            for (d of fr.decls.items) {
                if (std.mem.eql(u8, d.prop, prop)) val_s = d.val;
                if (std.mem.eql(u8, d.prop, "animation-composition")) comp_s = d.val;
            }
            if (v := val_s) {
                const tv = trimAscii(v);
                let resolved_v: []const u8 = "";
                if ((eqlIgnoreCase(tv, "initial") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "clip-path")) {
                    resolved_v = dupeStr(alloc, "none") ?? emptyMutU8();
                } else if (eqlIgnoreCase(tv, "inherit") && std.mem.eql(u8, prop, "clip-path")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "none") ?? emptyMutU8());
                } else if ((eqlIgnoreCase(tv, "initial") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "mask-border-outset")) {
                    resolved_v = dupeStr(alloc, "0") ?? emptyMutU8();
                } else if (eqlIgnoreCase(tv, "inherit") && std.mem.eql(u8, prop, "mask-border-outset")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "0") ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "initial") && std.mem.eql(u8, prop, "clip-rule")) {
                    resolved_v = dupeStr(alloc, "nonzero") ?? emptyMutU8();
                } else if ((eqlIgnoreCase(tv, "inherit") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "clip-rule")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "nonzero") ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "initial") && std.mem.eql(u8, prop, "color-scheme")) {
                    resolved_v = dupeStr(alloc, "normal") ?? emptyMutU8();
                } else if ((eqlIgnoreCase(tv, "inherit") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "color-scheme")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "normal") ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "initial") && std.mem.eql(u8, prop, "forced-color-adjust")) {
                    resolved_v = dupeStr(alloc, "auto") ?? emptyMutU8();
                } else if ((eqlIgnoreCase(tv, "inherit") || eqlIgnoreCase(tv, "unset")) && std.mem.eql(u8, prop, "forced-color-adjust")) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, "auto") ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "revert")) {
                    resolved_v = resolveUaPropValue(ctx, alloc, el, prop, base_styles) ?? (dupeStr(alloc, v) ?? emptyMutU8());
                } else if (eqlIgnoreCase(tv, "revert-layer")) {
                    resolved_v = mapGetStr(ctx, alloc, base_styles, prop) ?? (dupeStr(alloc, v) ?? emptyMutU8());
                } else if ((eqlIgnoreCase(tv, "initial") || eqlIgnoreCase(tv, "unset")) && isAnimSizingProp(prop)) {
                    resolved_v = dupeStr(alloc, if (std.mem.startsWith(u8, prop, "max-")) "none" else "auto") ?? emptyMutU8();
                } else if (eqlIgnoreCase(tv, "inherit") && isAnimSizingProp(prop)) {
                    resolved_v = getParentComputedProp(ctx, alloc, el, prop) ?? (dupeStr(alloc, if (std.mem.startsWith(u8, prop, "max-")) "none" else "auto") ?? emptyMutU8());
                } else {
                    resolved_v = animResolveSiblingCalls(ctx, alloc, el, v, &cached_si, &cached_sc);
                }
                * = prop_frames.push(PropFrame{
                    offset: fr.offset,
                    val: resolved_v,
                    composite: dupeStr(alloc, comp_s) ?? emptyMutU8(),
                }) catch {};
            }
        }
        if (prop_frames.items.len == 0) continue;

        let base_val = mapGetStr(ctx, alloc, base_styles, prop);
        if (base_val == null && std.mem.startsWith(u8, prop, "--")) {
            if (reg_info := getRegisteredAnimProp(ctx, alloc, prop)) {
                let info = reg_info;
                defer freeRegisteredPropInfo(alloc, &info);
                if (info.has_initial) base_val = dupeStr(alloc, info.initial_value);
            }
        } else if (base_val == null) {
            base_val = getSizingUnderlyingFallback(ctx, alloc, base_styles, prop);
        }
        if (base_val == null && std.mem.eql(u8, prop, "background-color")) {
            if (bg := mapGetStr(ctx, alloc, base_styles, "background")) {
                let rgba: [4]f64 = [0.0; 4];
                if (parseAnimColor(ctx, bg, &rgba)) {
                    base_val = bg;
                } else {
                    freeSlice(alloc, bg);
                }
            }
        }
        defer if (bv := base_val) freeSlice(alloc, bv);

        if (prop_frames.items[0].offset > 0.0 && base_val != null) {
            * = prop_frames.insert(0, PropFrame{
                offset: 0.0,
                val: dupeStr(alloc, base_val.?) ?? emptyMutU8(),
                composite: dupeStr(alloc, "replace") ?? emptyMutU8(),
            }) catch {};
        }
        if (prop_frames.items[prop_frames.items.len - 1].offset < 1.0 && base_val != null) {
            * = prop_frames.push(PropFrame{
                offset: 1.0,
                val: dupeStr(alloc, base_val.?) ?? emptyMutU8(),
                composite: dupeStr(alloc, "replace") ?? emptyMutU8(),
            }) catch {};
        }

        if (prop_frames.items.len == 1) {
            const comped = composeAnimValue(ctx, alloc, prop, base_val, prop_frames.items[0].val, prop_frames.items[0].composite) ?? continue;
            const clamped = clampAnimPropValue(alloc, prop, comped) ?? comped;
            if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(comped.ptr) }) freeSlice(alloc, comped);
            if (std.mem.eql(u8, prop, "font-size") && endsWithIgnoreCase(clamped, "px") && clamped.len > 2) {
                if (v := parseF64(clamped[0 .. clamped.len - 2])) cur_fs_px = v;
            }
            * = out.push(PropValPair{ prop: dupeStr(alloc, prop) ?? emptyMutU8(), val: clamped }) catch {};
            continue;
        }

        let seg_idx: usize = 0;
        let i: usize = 0;
        while (i < prop_frames.items.len - 1) : (i += 1) {
            if (eased_p >= prop_frames.items[i].offset && eased_p <= prop_frames.items[i + 1].offset) {
                seg_idx = i;
                break;
            }
            if (eased_p > prop_frames.items[i + 1].offset) seg_idx = i;
        }
        const pf0 = prop_frames.items[seg_idx];
        const pf1 = prop_frames.items[seg_idx + 1];
        const span = pf1.offset - pf0.offset;
        const seg_t = if (span > 0.0) (eased_p - pf0.offset) / span else (if (eased_p >= pf1.offset) @as(f64, 1.0) else @as(f64, 0.0));

        const v0 = composeAnimValue(ctx, alloc, prop, base_val, pf0.val, pf0.composite) ?? continue;
        defer freeSlice(alloc, v0);
        const v1 = composeAnimValue(ctx, alloc, prop, base_val, pf1.val, pf1.composite) ?? continue;
        defer freeSlice(alloc, v1);

        const interp = interpolateAnimValue(ctx, alloc, prop, v0, v1, seg_t, cur_fs_px) ?? continue;
        const clamped = clampAnimPropValue(alloc, prop, interp) ?? interp;
        if (unsafe { @intFromPtr(clamped.ptr) != @intFromPtr(interp.ptr) }) freeSlice(alloc, interp);
        if (std.mem.eql(u8, prop, "font-size") && endsWithIgnoreCase(clamped, "px") && clamped.len > 2) {
            if (v := parseF64(clamped[0 .. clamped.len - 2])) cur_fs_px = v;
        }
        * = out.push(PropValPair{ prop: dupeStr(alloc, prop) ?? emptyMutU8(), val: clamped }) catch {};
    }
    return out;
}

fn isNonAnimatableMetaProp(prop: []const u8): bool {
    return std.mem.startsWith(u8, prop, "transition") || std.mem.startsWith(u8, prop, "animation");
}

fn isMarkerUnsupportedProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "display") || std.mem.eql(u8, prop, "position") ||
        std.mem.eql(u8, prop, "float") || std.mem.eql(u8, prop, "list-style") ||
        std.mem.eql(u8, prop, "list-style-image") || std.mem.eql(u8, prop, "list-style-position") ||
        std.mem.eql(u8, prop, "list-style-type");
}

fn cloneJsMap(ctx: *JSContext, src_map: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const map_ctor = unsafe { JS_GetPropertyStr(ctx, global, "Map") };
    defer JS_FreeValue(ctx, map_ctor);
    if (!JS_IsFunction(ctx, map_ctor)) return jsNull();
    let args: [1]JSValue = [src_map];
    const cloned = unsafe { JS_CallConstructor(ctx, map_ctor, 1, @ptrCast(&args[0])) };
    if (jsIsException(cloned)) {
        clearPendingException(ctx);
        return jsNull();
    }
    return cloned;
}

fn collectMapKeys(ctx: *JSContext, alloc: std.mem.Allocator, map_val: JSValue, keys_out: *ManagedVec<[]u8>) {
    if (map_val.tag != JS_TAG_OBJECT) return;
    const keys_fn = unsafe { JS_GetPropertyStr(ctx, map_val, "keys") };
    defer JS_FreeValue(ctx, keys_fn);
    if (!JS_IsFunction(ctx, keys_fn)) return;
    const it = callJsZeroArg(ctx, keys_fn, map_val);
    if (jsIsException(it)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, it);
    const next_fn = unsafe { JS_GetPropertyStr(ctx, it, "next") };
    defer JS_FreeValue(ctx, next_fn);
    if (!JS_IsFunction(ctx, next_fn)) return;

    while (true) {
        const step = callJsZeroArg(ctx, next_fn, it);
        if (jsIsException(step)) {
            clearPendingException(ctx);
            break;
        }
        const done_v = unsafe { JS_GetPropertyStr(ctx, step, "done") };
        const is_done = !jsIsException(done_v) && jsToBool(ctx, done_v);
        if (jsIsException(done_v)) clearPendingException(ctx) else JS_FreeValue(ctx, done_v);
        if (is_done) {
            JS_FreeValue(ctx, step);
            break;
        }
        const val_v = unsafe { JS_GetPropertyStr(ctx, step, "value") };
        JS_FreeValue(ctx, step);
        if (!jsIsException(val_v)) {
            if (ks := jsValToDupeStr(ctx, val_v, alloc)) {
                let dup = false;
                for (ex of keys_out.items) {
                    if (std.mem.eql(u8, ex, ks)) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) {
                    * = keys_out.push(ks) catch freeSlice(alloc, ks);
                } else {
                    freeSlice(alloc, ks);
                }
            }
            JS_FreeValue(ctx, val_v);
        } else {
            clearPendingException(ctx);
        }
    }
}

fn clearLazyFlagForProp(ctx: *JSContext, cmap: JSValue, prop_name: []const u8) {
    if (std.mem.eql(u8, prop_name, "width")) {
        * = unsafe { JS_SetPropertyStr(ctx, cmap, "_lazyWidth", jsBool(false)) };
    } else if (std.mem.eql(u8, prop_name, "height")) {
        * = unsafe { JS_SetPropertyStr(ctx, cmap, "_lazyHeight", jsBool(false)) };
    } else if (std.mem.eql(u8, prop_name, "block-size")) {
        * = unsafe { JS_SetPropertyStr(ctx, cmap, "_lazyBlockSize", jsBool(false)) };
    } else if (std.mem.eql(u8, prop_name, "inline-size")) {
        * = unsafe { JS_SetPropertyStr(ctx, cmap, "_lazyInlineSize", jsBool(false)) };
    }
}

fn mapSetStr(ctx: *JSContext, map_val: JSValue, key: []const u8, val: []const u8) {
    if (map_val.tag != JS_TAG_OBJECT) return;
    const set_fn = unsafe { JS_GetPropertyStr(ctx, map_val, "set") };
    defer JS_FreeValue(ctx, set_fn);
    if (!JS_IsFunction(ctx, set_fn)) return;
    const k_js = newJsStr(ctx, key);
    const v_js = newJsStr(ctx, val);
    const res = callJsTwoArg(ctx, set_fn, map_val, k_js, v_js);
    JS_FreeValue(ctx, k_js);
    JS_FreeValue(ctx, v_js);
    if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
}

fn mapDeleteStr(ctx: *JSContext, map_val: JSValue, key: []const u8) {
    if (map_val.tag != JS_TAG_OBJECT) return;
    const del_fn = unsafe { JS_GetPropertyStr(ctx, map_val, "delete") };
    defer JS_FreeValue(ctx, del_fn);
    if (!JS_IsFunction(ctx, del_fn)) return;
    const k_js = newJsStr(ctx, key);
    const res = callJsOneArg(ctx, del_fn, map_val, k_js);
    JS_FreeValue(ctx, k_js);
    if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
}

fn createJsKeyframeEffect(
    ctx: *JSContext,
    el: JSValue,
    kf_input: JSValue,
    duration_ms: f64,
    delay_ms: f64,
    easing: []const u8,
    iterations: f64,
    direction: []const u8,
    fill: []const u8,
): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const kf_ctor = unsafe { JS_GetPropertyStr(ctx, global, "KeyframeEffect") };
    defer JS_FreeValue(ctx, kf_ctor);
    if (!JS_IsFunction(ctx, kf_ctor)) return jsUndefined();

    const opts = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, opts, "duration", jsFloat(duration_ms)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "delay", jsFloat(delay_ms)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "easing", newJsStr(ctx, easing)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "iterations", jsFloat(iterations)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "direction", newJsStr(ctx, direction)) };
    * = unsafe { JS_SetPropertyStr(ctx, opts, "fill", newJsStr(ctx, fill)) };

    let args: [3]JSValue = [el, kf_input, opts];
    const eff = unsafe { JS_CallConstructor(ctx, kf_ctor, 3, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, opts);
    if (jsIsException(eff)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return eff;
}

fn createCssTransitionObj(ctx: *JSContext, eff: JSValue, prop: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "CSSTransition") };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    const tl = getDefaultDocTimeline(ctx);
    defer JS_FreeValue(ctx, tl);
    const p_js = newJsStr(ctx, prop);
    let args: [3]JSValue = [eff, tl, p_js];
    const tr_anim = unsafe { JS_CallConstructor(ctx, ctor, 3, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, p_js);
    if (jsIsException(tr_anim)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return tr_anim;
}

fn createCssAnimationObj(ctx: *JSContext, eff: JSValue, name: []const u8): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const ctor = unsafe { JS_GetPropertyStr(ctx, global, "CSSAnimation") };
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return jsUndefined();
    const tl = getDefaultDocTimeline(ctx);
    defer JS_FreeValue(ctx, tl);
    const n_js = newJsStr(ctx, name);
    let args: [3]JSValue = [eff, tl, n_js];
    const css_anim = unsafe { JS_CallConstructor(ctx, ctor, 3, @ptrCast(&args[0])) };
    JS_FreeValue(ctx, n_js);
    if (jsIsException(css_anim)) {
        clearPendingException(ctx);
        return jsUndefined();
    }
    return css_anim;
}

fn callAnimMethodZero(ctx: *JSContext, anim: JSValue, method: [*c]const u8) {
    if (anim.tag != JS_TAG_OBJECT) return;
    const f = unsafe { JS_GetPropertyStr(ctx, anim, method) };
    defer JS_FreeValue(ctx, f);
    if (JS_IsFunction(ctx, f)) {
        const res = callJsZeroArg(ctx, f, anim);
        if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
    }
}

fn checkTransitionStatus(ctx: *JSContext, tr: *const TransitionRecord, now: f64): i32 {
    if (tr.anim.tag == JS_TAG_OBJECT) {
        const ct = unsafe { JS_GetPropertyStr(ctx, tr.anim, "currentTime") };
        if (jsIsException(ct)) {
            clearPendingException(ctx);
        } else {
            JS_FreeValue(ctx, ct);
        }
        const ps = unsafe { JS_GetPropertyStr(ctx, tr.anim, "playState") };
        if (jsIsException(ps)) {
            clearPendingException(ctx);
            return 0;
        }
        defer JS_FreeValue(ctx, ps);
        const alloc = std.heap.c_allocator;
        if (ps_s := jsValToDupeStr(ctx, ps, alloc)) {
            defer freeSlice(alloc, ps_s);
            if (std.mem.eql(u8, ps_s, "finished")) return 1;
            if (std.mem.eql(u8, ps_s, "idle")) return 2;
        }
        return 0;
    }
    if ((now - tr.start_time) - tr.delay_ms >= tr.duration_ms) return 1;
    return 0;
}

fn processFinishedTransitions(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, st: *SubAnimState, now: f64) {
    if (st.transitions.items.len == 0) return;
    let done = ManagedVec<TransitionRecord>.init(alloc);
    let done_status = ManagedVec<i32>.init(alloc);
    defer done.deinit();
    defer done_status.deinit();

    let ti: usize = 0;
    while (ti < st.transitions.items.len) {
        const status = checkTransitionStatus(ctx, &st.transitions.items[ti], now);
        if (ti >= st.transitions.items.len) break;
        if (status != 0) {
            if (mut_rem := st.transitions.swapRemove(ti)) {
                let rem = mut_rem;
                * = done.push(rem) catch {
                    freeTransitionRecord(JS_GetRuntime(ctx), alloc, &rem);
                    continue;
                };
                * = done_status.push(status) catch {};
            }
        } else {
            ti += 1;
        }
    }

    let di: usize = 0;
    while (di < done.items.len) : (di += 1) {
        let rec = &done.items[di];
        const status = if (di < done_status.items.len) done_status.items[di] else 1;
        if (rec.anim.tag == JS_TAG_OBJECT) {
            unregisterAnimInEngine(ctx, rec.anim);
        }
        if (status == 1) {
            const end_elapsed = @max(0.0, rec.duration_ms) / 1000.0;
            fireTransitionEvent(ctx, el, "transitionend", rec.prop, end_elapsed);
        }
        freeTransitionRecord(JS_GetRuntime(ctx), alloc, rec);
    }
}

fn processFinishedAnimations(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue, st: *SubAnimState) {
    if (st.animations.items.len == 0) return;
    let ai: usize = 0;
    while (ai < st.animations.items.len) : (ai += 1) {
        let ar = &st.animations.items[ai];
        if (ar.finished) continue;
        if (ar.anim.tag == JS_TAG_OBJECT) {
            const ps = unsafe { JS_GetPropertyStr(ctx, ar.anim, "playState") };
            if (jsIsException(ps)) {
                clearPendingException(ctx);
                continue;
            }
            defer JS_FreeValue(ctx, ps);
            if (ps_s := jsValToDupeStr(ctx, ps, alloc)) {
                defer freeSlice(alloc, ps_s);
                if (std.mem.eql(u8, ps_s, "finished")) {
                    ar.finished = true;
                    const end_elapsed = if (std.math.isFinite(ar.iterations) && ar.iterations >= 0.0)
                        @max(0.0, ar.duration_ms * ar.iterations) / 1000.0
                    else
                        0.0;
                    fireAnimationEvent(ctx, el, "animationend", ar.name, end_elapsed);
                }
            }
        }
    }
}

@c fn qjs_css_anim_onfinish_cb(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    * = magic;
    const el = unsafe { func_data[0] };
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const eng = getEngineState(ctx) ?? return jsUndefined();
    const el_st = getElAnimStateObj(ctx, eng, el) ?? return jsUndefined();
    if (el_st.in_finish_cb) return jsUndefined();
    el_st.in_finish_cb = true;
    defer el_st.in_finish_cb = false;
    const alloc = std.heap.c_allocator;
    const now = getCssAnimNow(ctx, eng);
    processFinishedTransitions(ctx, alloc, el, &el_st.base, now);
    processFinishedAnimations(ctx, alloc, el, &el_st.base);
    for (*ps of el_st.pseudos.items) {
        processFinishedTransitions(ctx, alloc, el, &ps.state, now);
        processFinishedAnimations(ctx, alloc, el, &ps.state);
    }
    if (el_st.base.transitions.items.len == 0 && el_st.base.animations.items.len == 0 && el_st.pseudos.items.len == 0) {
        removeActiveElement(ctx, eng, el);
    }
    return jsUndefined();
}

fn attachCssAnimFinishHook(ctx: *JSContext, anim_obj: JSValue, el: JSValue) {
    if (anim_obj.tag != JS_TAG_OBJECT || el.tag != JS_TAG_OBJECT) return;
    let fdata: [1]JSValue = [el];
    const cb = unsafe { JS_NewCFunctionData2(ctx, qjs_css_anim_onfinish_cb, "onCssAnimFinish", 0, 0, 1, @ptrCast(&fdata[0])) };
    * = unsafe { JS_SetPropertyStr(ctx, anim_obj, "onfinish", cb) };
}

fn appendUniqueCandidate(alloc: std.mem.Allocator, list: *ManagedVec<[]u8>, prop: []const u8) {
    for (existing of list.items) {
        if (std.mem.eql(u8, existing, prop)) return;
    }
    if (pc := dupeStr(alloc, prop)) {
        * = list.push(pc) catch freeSlice(alloc, pc);
    }
}

fn appendExpandedTransitionProp(alloc: std.mem.Allocator, list: *ManagedVec<[]u8>, prop: []const u8) {
    if (std.mem.eql(u8, prop, "margin")) {
        appendUniqueCandidate(alloc, list, "margin-top");
        appendUniqueCandidate(alloc, list, "margin-right");
        appendUniqueCandidate(alloc, list, "margin-bottom");
        appendUniqueCandidate(alloc, list, "margin-left");
    } else if (std.mem.eql(u8, prop, "padding")) {
        appendUniqueCandidate(alloc, list, "padding-top");
        appendUniqueCandidate(alloc, list, "padding-right");
        appendUniqueCandidate(alloc, list, "padding-bottom");
        appendUniqueCandidate(alloc, list, "padding-left");
    } else if (std.mem.eql(u8, prop, "border-color")) {
        appendUniqueCandidate(alloc, list, "border-top-color");
        appendUniqueCandidate(alloc, list, "border-right-color");
        appendUniqueCandidate(alloc, list, "border-bottom-color");
        appendUniqueCandidate(alloc, list, "border-left-color");
    } else if (std.mem.eql(u8, prop, "border-width")) {
        appendUniqueCandidate(alloc, list, "border-top-width");
        appendUniqueCandidate(alloc, list, "border-right-width");
        appendUniqueCandidate(alloc, list, "border-bottom-width");
        appendUniqueCandidate(alloc, list, "border-left-width");
    } else if (std.mem.eql(u8, prop, "inset")) {
        appendUniqueCandidate(alloc, list, "top");
        appendUniqueCandidate(alloc, list, "right");
        appendUniqueCandidate(alloc, list, "bottom");
        appendUniqueCandidate(alloc, list, "left");
    } else if (std.mem.eql(u8, prop, "mask")) {
        appendUniqueCandidate(alloc, list, "mask-image");
        appendUniqueCandidate(alloc, list, "mask-position");
        appendUniqueCandidate(alloc, list, "mask-size");
        appendUniqueCandidate(alloc, list, "mask-repeat");
        appendUniqueCandidate(alloc, list, "mask-origin");
        appendUniqueCandidate(alloc, list, "mask-clip");
        appendUniqueCandidate(alloc, list, "mask-composite");
        appendUniqueCandidate(alloc, list, "mask-mode");
        appendUniqueCandidate(alloc, list, "mask-border-source");
        appendUniqueCandidate(alloc, list, "mask-border-slice");
        appendUniqueCandidate(alloc, list, "mask-border-width");
        appendUniqueCandidate(alloc, list, "mask-border-outset");
        appendUniqueCandidate(alloc, list, "mask-border-repeat");
    } else {
        appendUniqueCandidate(alloc, list, prop);
    }
}

fn transitionPropMatches(spec_prop: []const u8, longhand: []const u8): bool {
    if (std.mem.eql(u8, spec_prop, longhand)) return true;
    if (std.mem.eql(u8, spec_prop, "margin")) {
        return std.mem.eql(u8, longhand, "margin-top") ||
            std.mem.eql(u8, longhand, "margin-right") ||
            std.mem.eql(u8, longhand, "margin-bottom") ||
            std.mem.eql(u8, longhand, "margin-left");
    }
    if (std.mem.eql(u8, spec_prop, "padding")) {
        return std.mem.eql(u8, longhand, "padding-top") ||
            std.mem.eql(u8, longhand, "padding-right") ||
            std.mem.eql(u8, longhand, "padding-bottom") ||
            std.mem.eql(u8, longhand, "padding-left");
    }
    if (std.mem.eql(u8, spec_prop, "border-color")) {
        return std.mem.eql(u8, longhand, "border-top-color") ||
            std.mem.eql(u8, longhand, "border-right-color") ||
            std.mem.eql(u8, longhand, "border-bottom-color") ||
            std.mem.eql(u8, longhand, "border-left-color");
    }
    if (std.mem.eql(u8, spec_prop, "border-width")) {
        return std.mem.eql(u8, longhand, "border-top-width") ||
            std.mem.eql(u8, longhand, "border-right-width") ||
            std.mem.eql(u8, longhand, "border-bottom-width") ||
            std.mem.eql(u8, longhand, "border-left-width");
    }
    if (std.mem.eql(u8, spec_prop, "inset")) {
        return std.mem.eql(u8, longhand, "top") ||
            std.mem.eql(u8, longhand, "right") ||
            std.mem.eql(u8, longhand, "bottom") ||
            std.mem.eql(u8, longhand, "left");
    }
    if (std.mem.eql(u8, spec_prop, "mask")) {
        return std.mem.eql(u8, longhand, "mask-image") ||
            std.mem.eql(u8, longhand, "mask-position") ||
            std.mem.eql(u8, longhand, "mask-size") ||
            std.mem.eql(u8, longhand, "mask-repeat") ||
            std.mem.eql(u8, longhand, "mask-origin") ||
            std.mem.eql(u8, longhand, "mask-clip") ||
            std.mem.eql(u8, longhand, "mask-composite") ||
            std.mem.eql(u8, longhand, "mask-mode") ||
            std.mem.eql(u8, longhand, "mask-border-source") ||
            std.mem.eql(u8, longhand, "mask-border-slice") ||
            std.mem.eql(u8, longhand, "mask-border-width") ||
            std.mem.eql(u8, longhand, "mask-border-outset") ||
            std.mem.eql(u8, longhand, "mask-border-repeat");
    }
    return false;
}

@c fn qjs_sync_css_transitions_and_animations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const computed_map = if (argc >= 2) unsafe { argv[1] } else jsUndefined();
    const style_nodes = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const pseudo_arg = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    const raw_map_arg = if (argc >= 5) unsafe { argv[4] } else jsNull();

    if (el.tag != JS_TAG_OBJECT || computed_map.tag != JS_TAG_OBJECT) return jsUndefined();
    let eng = getEngineState(ctx) ?? return jsUndefined();
    let el_st = getOrCreateElAnimState(ctx, eng, el) ?? return jsUndefined();
    const alloc = std.heap.c_allocator;

    let pseudo_s: []u8 = "";
    if (!jsIsNull(pseudo_arg) && !jsIsUndefined(pseudo_arg)) {
        pseudo_s = jsValToDupeStr(ctx, pseudo_arg, alloc) ?? emptyMutU8();
    }
    defer freeSlice(alloc, pseudo_s);
    const is_marker = std.mem.eql(u8, pseudo_s, "::marker");

    let st = getOrCreateSubState(el_st, pseudo_s) ?? return jsUndefined();
    const now = getCssAnimNow(ctx, eng);
    const static_snapshot = cloneJsMap(ctx, computed_map);
    if (jsIsNull(static_snapshot)) return jsUndefined();
    restoreAutoMinSizingInSnapshotWithRawMap(ctx, alloc, el, pseudo_s, static_snapshot, raw_map_arg);
    restorePreUsedCalcSizeInSnapshotWithRawMap(ctx, alloc, el, pseudo_s, static_snapshot, raw_map_arg);

    // 1. Handle CSS Transitions
    let tr_specs = parseTransitionSpecs(ctx, alloc, static_snapshot);
    defer freeTransitionSpecs(alloc, &tr_specs);

    let all_spec: (*const TransitionSpec)? = null;
    let si_all: usize = 0;
    while (si_all < tr_specs.items.len) : (si_all += 1) {
        if (std.mem.eql(u8, tr_specs.items[si_all].prop, "all")) {
            all_spec = &tr_specs.items[si_all];
            break;
        }
    }

    // Finish completed transitions before checking removals/retargeting
    processFinishedTransitions(ctx, alloc, el, st, now);
    processFinishedAnimations(ctx, alloc, el, st);

    // Check if element is display:none
    let is_display_none = false;
    if (disp_opt := mapGetStr(ctx, alloc, static_snapshot, "display")) {
        defer freeSlice(alloc, disp_opt);
        is_display_none = eqlIgnoreCase(trimAscii(disp_opt), "none");
    }

    // Cancel removed transitions
    if (st.transitions.items.len > 0) {
        let ti: usize = 0;
        while (ti < st.transitions.items.len) {
            const prop = st.transitions.items[ti].prop;
            let matched_spec: (*const TransitionSpec)? = all_spec;
            let si_m: usize = 0;
            while (si_m < tr_specs.items.len) : (si_m += 1) {
                if (transitionPropMatches(tr_specs.items[si_m].prop, prop)) {
                    matched_spec = &tr_specs.items[si_m];
                    if (std.mem.eql(u8, tr_specs.items[si_m].prop, prop)) break;
                }
            }
            if (is_display_none || matched_spec == null || matched_spec.?.duration_ms <= 0.0) {
                if (removed_opt := st.transitions.swapRemove(ti)) {
                    let removed = removed_opt;
                    const cancel_elapsed = @max(0.0, @min(removed.duration_ms, (now - removed.start_time) - removed.delay_ms)) / 1000.0;
                    if (removed.anim.tag == JS_TAG_OBJECT) {
                        callAnimMethodZero(ctx, removed.anim, "cancel");
                        unregisterAnimInEngine(ctx, removed.anim);
                    }
                    fireTransitionEvent(ctx, el, "transitioncancel", removed.prop, cancel_elapsed);
                    freeTransitionRecord(JS_GetRuntime(ctx), alloc, &removed);
                }
            } else {
                ti += 1;
            }
        }
        if (st.transitions.items.len == 0 && st.animations.items.len == 0) {
            removeActiveElement(ctx, eng, el);
        }
    }

    // Start / retarget transitions
    if (st.has_last_style && tr_specs.items.len > 0) {
        let candidates = ManagedVec<[]u8>.init(alloc);
        defer {
            for (c of candidates.items) freeSlice(alloc, c);
            candidates.deinit();
        }
        if (all_spec != null) {
            collectMapKeys(ctx, alloc, static_snapshot, &candidates);
            collectMapKeys(ctx, alloc, st.last_style, &candidates);
        } else {
            for (sp of tr_specs.items) {
                if (!std.mem.eql(u8, sp.prop, "all")) {
                    appendExpandedTransitionProp(alloc, &candidates, sp.prop);
                }
            }
        }

        for (prop of candidates.items) {
            if (isNonAnimatableMetaProp(prop)) continue;
            if (is_marker && isMarkerUnsupportedProp(prop)) continue;

            let spec_opt: (*const TransitionSpec)? = all_spec;
            let si_c: usize = 0;
            while (si_c < tr_specs.items.len) : (si_c += 1) {
                if (transitionPropMatches(tr_specs.items[si_c].prop, prop)) {
                    spec_opt = &tr_specs.items[si_c];
                    if (std.mem.eql(u8, tr_specs.items[si_c].prop, prop)) break;
                }
            }
            const spec = spec_opt ?? continue;
            if (spec.duration_ms <= 0.0) continue;

            let prev_opt = mapGetStr(ctx, alloc, st.last_style, prop);
            if (prev_opt == null && std.mem.eql(u8, prop, "font-stretch")) {
                prev_opt = mapGetStr(ctx, alloc, st.last_style, "font-width");
            } else if (prev_opt == null && std.mem.eql(u8, prop, "font-width")) {
                prev_opt = mapGetStr(ctx, alloc, st.last_style, "font-stretch");
            } else if (prev_opt == null && isAnimSizingProp(prop)) {
                prev_opt = getSizingUnderlyingFallback(ctx, alloc, st.last_style, prop);
            }
            defer if (s := prev_opt) freeSlice(alloc, s);
            let next_opt = mapGetStr(ctx, alloc, static_snapshot, prop);
            if (next_opt == null && std.mem.eql(u8, prop, "font-stretch")) {
                next_opt = mapGetStr(ctx, alloc, static_snapshot, "font-width");
            } else if (next_opt == null && std.mem.eql(u8, prop, "font-width")) {
                next_opt = mapGetStr(ctx, alloc, static_snapshot, "font-stretch");
            } else if (next_opt == null && isAnimSizingProp(prop)) {
                next_opt = getSizingUnderlyingFallback(ctx, alloc, static_snapshot, prop);
            }
            defer if (s := next_opt) freeSlice(alloc, s);
            if (prev_opt == null || next_opt == null) continue;
            if (std.mem.eql(u8, prev_opt.?, next_opt.?)) continue;
            if (std.mem.eql(u8, prop, "interpolate-size")) continue;
            if (std.mem.eql(u8, prop, "display") || std.mem.eql(u8, prop, "interactivity") ||
                std.mem.eql(u8, prop, "color-scheme") || std.mem.eql(u8, prop, "forced-color-adjust") ||
                std.mem.eql(u8, prop, "clip-rule") || std.mem.eql(u8, prop, "mask-image") ||
                std.mem.eql(u8, prop, "anchor-name") || std.mem.eql(u8, prop, "anchor-scope") ||
                std.mem.eql(u8, prop, "position-anchor") || std.mem.eql(u8, prop, "position-area") ||
                std.mem.eql(u8, prop, "position-try-fallbacks") || std.mem.eql(u8, prop, "position-try-order") ||
                std.mem.eql(u8, prop, "position-visibility")) {
                if (!std.mem.eql(u8, spec.behavior, "allow-discrete")) continue;
                if (std.mem.eql(u8, prop, "display") && eqlIgnoreCase(trimAscii(prev_opt.?), "none")) continue;
            }
            const tr_allow_size_kw = if (isAnimSizingProp(prop)) resolveAllowSizeKeywords(ctx, alloc, el, static_snapshot) else false;
            if (isAnimSizingProp(prop) && !std.mem.eql(u8, spec.behavior, "allow-discrete")) {
                if (!animCanInterpolateSizing(prev_opt.?, next_opt.?, tr_allow_size_kw)) continue;
            }

            let start_from = dupeStr(alloc, prev_opt.?) ?? continue;
            let ex_i: usize = 0;
            while (ex_i < st.transitions.items.len) : (ex_i += 1) {
                if (std.mem.eql(u8, st.transitions.items[ex_i].prop, prop)) {
                    if (std.mem.eql(u8, st.transitions.items[ex_i].to_val, next_opt.?)) {
                        freeSlice(alloc, start_from);
                        start_from = "";
                        break;
                    }
                    const prev_vp_rt = setAnimViewportForEl(ctx, el);
                    const retargeted_opt = evalTransitionValue(ctx, alloc, &st.transitions.items[ex_i], now);
                    restoreAnimViewport(prev_vp_rt);
                    if (retargeted := retargeted_opt) {
                        freeSlice(alloc, start_from);
                        start_from = retargeted;
                    }
                    if (old_tr_val := st.transitions.swapRemove(ex_i)) {
                        let old_tr = old_tr_val;
                        const ce = @max(0.0, @min(old_tr.duration_ms, (now - old_tr.start_time) - old_tr.delay_ms)) / 1000.0;
                        if (old_tr.anim.tag == JS_TAG_OBJECT) {
                            callAnimMethodZero(ctx, old_tr.anim, "cancel");
                            unregisterAnimInEngine(ctx, old_tr.anim);
                        }
                        fireTransitionEvent(ctx, el, "transitioncancel", prop, ce);
                        freeTransitionRecord(JS_GetRuntime(ctx), alloc, &old_tr);
                    }
                    break;
                }
            }
            if (start_from.len == 0) continue;

            const kf_prop_opt = kebabToCamelCase(alloc, prop);
            if (kf_prop_opt == null) {
                freeSlice(alloc, start_from);
                continue;
            }
            const kf_prop = kf_prop_opt.?;
            defer freeSlice(alloc, kf_prop);

            const f0_obj = JS_NewObject(ctx);
            const f1_obj = JS_NewObject(ctx);
            if (kf_z := dupeZStr(alloc, kf_prop)) {
                defer unsafe { alloc.free(kf_z); }
                * = unsafe { JS_SetPropertyStr(ctx, f0_obj, kf_z.ptr, newJsStr(ctx, start_from)) };
                * = unsafe { JS_SetPropertyStr(ctx, f1_obj, kf_z.ptr, newJsStr(ctx, next_opt.?)) };
            }
            const kf_arr = JS_NewArray(ctx);
            * = JS_SetPropertyUint32(ctx, kf_arr, 0, f0_obj);
            * = JS_SetPropertyUint32(ctx, kf_arr, 1, f1_obj);

            const tr_eff = createJsKeyframeEffect(ctx, el, kf_arr, spec.duration_ms, spec.delay_ms, spec.easing, 1.0, "normal", "backwards");
            JS_FreeValue(ctx, kf_arr);
            const tr_anim = createCssTransitionObj(ctx, tr_eff, prop);
            JS_FreeValue(ctx, tr_eff);
            attachCssAnimFinishHook(ctx, tr_anim, el);
            callAnimMethodZero(ctx, tr_anim, "play");

            * = st.transitions.push(TransitionRecord{
                prop: dupeStr(alloc, prop) ?? emptyMutU8(),
                from_val: start_from,
                to_val: dupeStr(alloc, next_opt.?) ?? emptyMutU8(),
                start_time: now,
                duration_ms: spec.duration_ms,
                delay_ms: spec.delay_ms,
                easing: dupeStr(alloc, spec.easing) ?? emptyMutU8(),
                has_start_timer: false,
                start_timer_id: 0,
                allow_size_kw: tr_allow_size_kw,
                anim: tr_anim,
            }) catch {
                JS_FreeValue(ctx, tr_anim);
                freeSlice(alloc, start_from);
            };

            const init_elapsed = @max(0.0, -spec.delay_ms) / 1000.0;
            fireTransitionEvent(ctx, el, "transitionrun", prop, init_elapsed);
            if (spec.delay_ms <= 0.0) {
                fireTransitionEvent(ctx, el, "transitionstart", prop, init_elapsed);
            }
        }
    }

    // Update last_style snapshot
    JS_FreeValue(ctx, st.last_style);
    st.last_style = static_snapshot;
    st.has_last_style = true;

    // 2. Handle CSS @keyframes Animations
    let anim_specs = parseAnimationSpecs(ctx, alloc, st.last_style);
    defer freeAnimationSpecs(alloc, &anim_specs);

    let kf_map = if (anim_specs.items.len > 0 || st.animations.items.len > 0) extractKeyframesMap(ctx, alloc, style_nodes) else ManagedVec<KfEntry>.init(alloc);
    defer freeKfMap(alloc, &kf_map);
    let shadow_kf_map = if (anim_specs.items.len > 0 || st.animations.items.len > 0) extractShadowKeyframesMap(ctx, alloc, el) else ManagedVec<KfEntry>.init(alloc);
    defer freeKfMap(alloc, &shadow_kf_map);

    for (sp of anim_specs.items) {
        let found_idx: usize? = null;
        let ai: usize = 0;
        while (ai < st.animations.items.len) : (ai += 1) {
            if (std.mem.eql(u8, st.animations.items[ai].name, sp.name)) {
                found_idx = ai;
                break;
            }
        }
        if (found_idx == null) {
            const kf_arr = JS_NewArray(ctx);
            if (frames := (findKfFrames(&shadow_kf_map, sp.name) ?? findKfFrames(&kf_map, sp.name))) {
                let fi: u32 = 0;
                for (fr of frames) {
                    const o = JS_NewObject(ctx);
                    * = unsafe { JS_SetPropertyStr(ctx, o, "offset", jsFloat(fr.offset)) };
                    for (d of fr.decls.items) {
                        if (ck := kebabToCamelCase(alloc, d.prop)) {
                            defer freeSlice(alloc, ck);
                            if (ck_z := dupeZStr(alloc, ck)) {
                                defer unsafe { alloc.free(ck_z); }
                                let val_to_set: []const u8 = d.val;
                                let resolved_ua: ([]u8)? = null;
                                defer if (ru := resolved_ua) freeSlice(alloc, ru);
                                if ((eqlIgnoreCase(trimAscii(d.val), "initial") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "clip-path")) {
                                    val_to_set = "none";
                                } else if (eqlIgnoreCase(trimAscii(d.val), "inherit") && std.mem.eql(u8, d.prop, "clip-path")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "none";
                                    }
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "initial") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "mask-border-outset")) {
                                    val_to_set = "0";
                                } else if (eqlIgnoreCase(trimAscii(d.val), "inherit") && std.mem.eql(u8, d.prop, "mask-border-outset")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "0";
                                    }
                                } else if (eqlIgnoreCase(trimAscii(d.val), "initial") && std.mem.eql(u8, d.prop, "clip-rule")) {
                                    val_to_set = "nonzero";
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "inherit") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "clip-rule")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "nonzero";
                                    }
                                } else if (eqlIgnoreCase(trimAscii(d.val), "initial") && std.mem.eql(u8, d.prop, "color-scheme")) {
                                    val_to_set = "normal";
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "inherit") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "color-scheme")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "normal";
                                    }
                                } else if (eqlIgnoreCase(trimAscii(d.val), "initial") && std.mem.eql(u8, d.prop, "forced-color-adjust")) {
                                    val_to_set = "auto";
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "inherit") || eqlIgnoreCase(trimAscii(d.val), "unset")) && std.mem.eql(u8, d.prop, "forced-color-adjust")) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = "auto";
                                    }
                                } else if ((eqlIgnoreCase(trimAscii(d.val), "initial") || eqlIgnoreCase(trimAscii(d.val), "unset")) && isAnimSizingProp(d.prop)) {
                                    val_to_set = if (std.mem.startsWith(u8, d.prop, "max-")) "none" else "auto";
                                } else if (eqlIgnoreCase(trimAscii(d.val), "inherit") && isAnimSizingProp(d.prop)) {
                                    resolved_ua = getParentComputedProp(ctx, alloc, el, d.prop);
                                    if (ru := resolved_ua) {
                                        val_to_set = ru;
                                    } else {
                                        val_to_set = if (std.mem.startsWith(u8, d.prop, "max-")) "none" else "auto";
                                    }
                                } else if (eqlIgnoreCase(trimAscii(d.val), "revert")) {
                                    resolved_ua = resolveUaPropValue(ctx, alloc, el, d.prop, computed_map);
                                    if (ru := resolved_ua) val_to_set = ru;
                                }
                                * = unsafe { JS_SetPropertyStr(ctx, o, ck_z.ptr, newJsStr(ctx, val_to_set)) };
                            }
                        }
                    }
                    * = JS_SetPropertyUint32(ctx, kf_arr, fi, o);
                    fi += 1;
                }
            }
            const css_eff = createJsKeyframeEffect(ctx, el, kf_arr, sp.duration_ms, sp.delay_ms, sp.easing, sp.iterations, sp.direction, sp.fill);
            JS_FreeValue(ctx, kf_arr);
            const css_anim = createCssAnimationObj(ctx, css_eff, sp.name);
            JS_FreeValue(ctx, css_eff);
            attachCssAnimFinishHook(ctx, css_anim, el);

            if (std.mem.eql(u8, sp.play_state, "paused")) {
                callAnimMethodZero(ctx, css_anim, "pause");
            } else {
                callAnimMethodZero(ctx, css_anim, "play");
                // Align initial CSSAnimation startTime with document.timeline.currentTime
                const doc_tl = getDefaultDocTimeline(ctx);
                defer JS_FreeValue(ctx, doc_tl);
                if (doc_tl.tag == JS_TAG_OBJECT && css_anim.tag == JS_TAG_OBJECT) {
                    const tl_ct = unsafe { JS_GetPropertyStr(ctx, doc_tl, "currentTime") };
                    if (!jsIsException(tl_ct) && !jsIsNull(tl_ct) && !jsIsUndefined(tl_ct)) {
                        * = unsafe { JS_SetPropertyStr(ctx, css_anim, "startTime", tl_ct) };
                    } else if (jsIsException(tl_ct)) {
                        clearPendingException(ctx);
                    } else {
                        JS_FreeValue(ctx, tl_ct);
                    }
                }
            }

            * = st.animations.push(CssAnimRecord{
                name: dupeStr(alloc, sp.name) ?? emptyMutU8(),
                start_time: now,
                duration_ms: sp.duration_ms,
                delay_ms: sp.delay_ms,
                easing: dupeStr(alloc, sp.easing) ?? emptyMutU8(),
                iterations: sp.iterations,
                direction: dupeStr(alloc, sp.direction) ?? emptyMutU8(),
                fill: dupeStr(alloc, sp.fill) ?? emptyMutU8(),
                play_state: dupeStr(alloc, sp.play_state) ?? emptyMutU8(),
                css_play_state: dupeStr(alloc, sp.play_state) ?? emptyMutU8(),
                finished: false,
                anim: css_anim,
            }) catch {
                JS_FreeValue(ctx, css_anim);
            };

            const init_elapsed = @max(0.0, -sp.delay_ms) / 1000.0;
            fireAnimationEvent(ctx, el, "animationstart", sp.name, init_elapsed);
        } else {
            let rec = &st.animations.items[found_idx.?];
            const prev_delay_ms = rec.delay_ms;
            const prev_dur_ms = rec.duration_ms;
            const old_active_ms = (now - rec.start_time) - prev_delay_ms;
            const old_iter = if (prev_dur_ms > 0.0 && old_active_ms >= 0.0) @floor(old_active_ms / prev_dur_ms) else 0.0;
            rec.delay_ms = sp.delay_ms;
            rec.duration_ms = sp.duration_ms;
            freeSlice(alloc, rec.easing);
            rec.easing = dupeStr(alloc, sp.easing) ?? emptyMutU8();
            rec.iterations = sp.iterations;
            freeSlice(alloc, rec.direction);
            rec.direction = dupeStr(alloc, sp.direction) ?? emptyMutU8();
            freeSlice(alloc, rec.fill);
            rec.fill = dupeStr(alloc, sp.fill) ?? emptyMutU8();
            if (!std.mem.eql(u8, sp.play_state, rec.css_play_state)) {
                freeSlice(alloc, rec.css_play_state);
                rec.css_play_state = dupeStr(alloc, sp.play_state) ?? emptyMutU8();
                if (std.mem.eql(u8, sp.play_state, "paused")) {
                    callAnimMethodZero(ctx, rec.anim, "pause");
                } else {
                    callAnimMethodZero(ctx, rec.anim, "play");
                }
            }
            if (!is_display_none && !rec.finished && sp.delay_ms != prev_delay_ms && sp.duration_ms > 0.0) {
                const new_active_ms = (now - rec.start_time) - sp.delay_ms;
                if (new_active_ms > old_active_ms) {
                    const total_ms = if (std.math.isFinite(sp.iterations) && sp.iterations >= 0.0)
                        sp.duration_ms * sp.iterations
                    else
                        std.math.inf(f64);
                    if (std.math.isFinite(total_ms) && new_active_ms >= total_ms) {
                        rec.finished = true;
                        fireAnimationEvent(ctx, el, "animationend", rec.name, @max(0.0, total_ms) / 1000.0);
                    } else if (new_active_ms >= 0.0) {
                        const new_iter = @floor(new_active_ms / sp.duration_ms);
                        if (new_iter > old_iter) {
                            fireAnimationEvent(ctx, el, "animationiteration", rec.name, (new_iter * sp.duration_ms) / 1000.0);
                        }
                    }
                }
            }
        }
    }

    // Cancel removed CSS animations
    let ai: usize = 0;
    while (ai < st.animations.items.len) {
        let active = false;
        for (sp of anim_specs.items) {
            if (std.mem.eql(u8, sp.name, st.animations.items[ai].name)) {
                active = true;
                break;
            }
        }
        if (is_display_none || !active) {
            if (rem_opt := st.animations.swapRemove(ai)) {
                let rem = rem_opt;
                const ce = @max(0.0, (now - rem.start_time) - rem.delay_ms) / 1000.0;
                if (rem.anim.tag == JS_TAG_OBJECT) {
                    callAnimMethodZero(ctx, rem.anim, "cancel");
                    unregisterAnimInEngine(ctx, rem.anim);
                }
                if (!rem.finished) {
                    fireAnimationEvent(ctx, el, "animationcancel", rem.name, ce);
                }
                freeCssAnimRecord(JS_GetRuntime(ctx), alloc, &rem);
            }
        } else {
            ai += 1;
        }
    }

    // 3. Overlay active CSS transitions onto computed_map
    for (tr of st.transitions.items) {
        if (t_val := evalTransitionValue(ctx, alloc, &tr, now)) {
            defer freeSlice(alloc, t_val);
            mapSetStr(ctx, computed_map, tr.prop, t_val);
            if (std.mem.eql(u8, tr.prop, "font-stretch")) {
                mapSetStr(ctx, computed_map, "font-width", t_val);
            } else if (std.mem.eql(u8, tr.prop, "font-width")) {
                mapSetStr(ctx, computed_map, "font-stretch", t_val);
            }
            if (std.mem.startsWith(u8, tr.prop, "font-") || std.mem.eql(u8, tr.prop, "line-height")) {
                mapDeleteStr(ctx, computed_map, "font");
            }
            clearLazyFlagForProp(ctx, computed_map, tr.prop);
        }
    }

    // 4. Overlay active CSS animations onto computed_map
    if (kf_map.items.len > 0 && st.animations.items.len > 0) {
        for (ar of st.animations.items) {
            const frames = (findKfFrames(&shadow_kf_map, ar.name) ?? findKfFrames(&kf_map, ar.name)) ?? continue;
            let vals = evalCssAnimationStyles(ctx, alloc, &ar, frames, now, st.last_style, el);
            defer {
                for (pv of vals.items) {
                    freeSlice(alloc, pv.prop);
                    freeSlice(alloc, pv.val);
                }
                vals.deinit();
            }
            for (pv of vals.items) {
                if (is_marker && isMarkerUnsupportedProp(pv.prop)) continue;
                const pvt = trimAscii(pv.val);
                if (eqlIgnoreCase(pvt, "revert") || eqlIgnoreCase(pvt, "revert-layer")) continue;
                mapSetStr(ctx, computed_map, pv.prop, pv.val);
                if (std.mem.eql(u8, pv.prop, "font-stretch")) {
                    mapSetStr(ctx, computed_map, "font-width", pv.val);
                } else if (std.mem.eql(u8, pv.prop, "font-width")) {
                    mapSetStr(ctx, computed_map, "font-stretch", pv.val);
                }
                if (std.mem.startsWith(u8, pv.prop, "font-") || std.mem.eql(u8, pv.prop, "line-height")) {
                    mapDeleteStr(ctx, computed_map, "font");
                }
                clearLazyFlagForProp(ctx, computed_map, pv.prop);
            }
        }
    }

    if (st.transitions.items.len > 0 || st.animations.items.len > 0) {
        addActiveElement(ctx, eng, el);
    } else {
        removeActiveElement(ctx, eng, el);
    }
    return jsUndefined();
}

// ---------------------------------------------------------------------------
// Snapshot Initialization, Pending Checks & Active Animation Sampling
// ---------------------------------------------------------------------------

fn getOwnerDocOrGlobalDoc(ctx: *JSContext, el: JSValue): JSValue {
    if (el.tag == JS_TAG_OBJECT) {
        const od = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
        if (!jsIsException(od) && od.tag == JS_TAG_OBJECT) return od;
        if (jsIsException(od)) clearPendingException(ctx) else JS_FreeValue(ctx, od);
    }
    const global = JS_GetGlobalObject(ctx);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    JS_FreeValue(ctx, global);
    return doc;
}

fn styleNodesHaveAnimOrTrans(ctx: *JSContext, styles: JSValue, len_f: f64): bool {
    const alloc = std.heap.c_allocator;
    let i: u32 = 0;
    const n_u32: u32 = @intFromFloat(len_f);
    while (i < n_u32) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, styles, i);
        let found = false;
        if (!jsIsException(sn) && sn.tag == JS_TAG_OBJECT) {
            const tv = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
            if (!jsIsException(tv) && !jsIsNull(tv) && !jsIsUndefined(tv)) {
                if (txt := jsValToDupeStr(ctx, tv, alloc)) {
                    defer freeSlice(alloc, txt);
                    if (std.mem.indexOf(u8, txt, "transition") != null ||
                        std.mem.indexOf(u8, txt, "animation") != null ||
                        std.mem.indexOf(u8, txt, "keyframes") != null)
                    {
                        found = true;
                    }
                }
            } else if (jsIsException(tv)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, tv);
        } else if (jsIsException(sn)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, sn);
        if (found) return true;
    }
    return false;
}

@tls let g_doc_anim_cache_ctx: usize = 0;
@tls let g_doc_anim_cache_doc: u64 = 0;
@tls let g_doc_anim_cache_epoch: f64 = -1.0;
@tls let g_doc_anim_cache_val: bool = false;

fn docHasAnimOrTrans(ctx: *JSContext, doc: JSValue, eng: *CssAnimEngineState, use_count_cache: bool): bool {
    const ctx_ptr: usize = unsafe { @intFromPtr(ctx) };
    const global_chk = JS_GetGlobalObject(ctx);
    const eff_cssom_epoch: f64 = getGlobalEpochF64(ctx, global_chk, "__capsurf_cssom_epoch") -
        getGlobalEpochF64(ctx, global_chk, "__capsurf_inlineStyleEpoch");
    JS_FreeValue(ctx, global_chk);
    if (g_doc_anim_cache_ctx == ctx_ptr && g_doc_anim_cache_doc == doc.u.uint64 &&
        g_doc_anim_cache_epoch == eff_cssom_epoch)
    {
        if (g_doc_anim_cache_val) eng.page_has_anim_or_trans = true;
        return g_doc_anim_cache_val;
    }

    const styles = collectAllStyleNodes(ctx, doc);
    if (jsIsException(styles) || styles.tag != JS_TAG_OBJECT) {
        if (jsIsException(styles)) clearPendingException(ctx) else JS_FreeValue(ctx, styles);
        return false;
    }
    defer JS_FreeValue(ctx, styles);

    const len_v = unsafe { JS_GetPropertyStr(ctx, styles, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len) return false;
    const n_styles: i64 = @intFromFloat(len_f);
    if (use_count_cache) {
        if (n_styles == eng.checked_style_count) {
            g_doc_anim_cache_ctx = ctx_ptr;
            g_doc_anim_cache_doc = doc.u.uint64;
            g_doc_anim_cache_epoch = eff_cssom_epoch;
            g_doc_anim_cache_val = eng.page_has_anim_or_trans;
            return eng.page_has_anim_or_trans;
        }
        eng.checked_style_count = n_styles;
    } else if (n_styles <= 0) {
        g_doc_anim_cache_ctx = ctx_ptr;
        g_doc_anim_cache_doc = doc.u.uint64;
        g_doc_anim_cache_epoch = eff_cssom_epoch;
        g_doc_anim_cache_val = false;
        return false;
    }
    const has_anim = styleNodesHaveAnimOrTrans(ctx, styles, len_f);
    if (has_anim) {
        eng.page_has_anim_or_trans = true;
    }
    g_doc_anim_cache_ctx = ctx_ptr;
    g_doc_anim_cache_doc = doc.u.uint64;
    g_doc_anim_cache_epoch = eff_cssom_epoch;
    g_doc_anim_cache_val = has_anim;
    return has_anim;
}

fn refreshPageHasAnimOrTrans(ctx: *JSContext, eng: *CssAnimEngineState): bool {
    if (eng.page_has_anim_or_trans) return true;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (jsIsException(doc) || doc.tag != JS_TAG_OBJECT) {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
        return false;
    }
    defer JS_FreeValue(ctx, doc);
    return docHasAnimOrTrans(ctx, doc, eng, true);
}

fn refreshPageHasAnimOrTransForEl(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue): bool {
    if (eng.page_has_anim_or_trans) return true;
    if (refreshPageHasAnimOrTrans(ctx, eng)) return true;
    if (el.tag != JS_TAG_OBJECT) return false;
    const od = unsafe { JS_GetPropertyStr(ctx, el, "ownerDocument") };
    if (jsIsException(od) || od.tag != JS_TAG_OBJECT) {
        if (jsIsException(od)) clearPendingException(ctx) else JS_FreeValue(ctx, od);
        return false;
    }
    defer JS_FreeValue(ctx, od);
    const global = JS_GetGlobalObject(ctx);
    const gdoc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    JS_FreeValue(ctx, global);
    let is_same = false;
    if (!jsIsException(gdoc) && gdoc.tag == JS_TAG_OBJECT) {
        is_same = od.u.uint64 == gdoc.u.uint64;
    }
    if (jsIsException(gdoc)) clearPendingException(ctx) else JS_FreeValue(ctx, gdoc);
    if (is_same) return false;
    return docHasAnimOrTrans(ctx, od, eng, false);
}

fn containsAsciiIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    const limit = hay.len - needle.len;
    while (i <= limit) : (i += 1) {
        let j: usize = 0;
        let matched = true;
        while (j < needle.len) : (j += 1) {
            if (toLowerChar(hay[i + j]) != toLowerChar(needle[j])) {
                matched = false;
                break;
            }
        }
        if (matched) return true;
    }
    return false;
}

fn styleNodesHaveAnimOrTransDecl(ctx: *JSContext, styles: JSValue, len_f: f64): bool {
    const alloc = std.heap.c_allocator;
    let i: u32 = 0;
    const n_u32: u32 = @intFromFloat(len_f);
    while (i < n_u32) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, styles, i);
        let found = false;
        if (!jsIsException(sn) && sn.tag == JS_TAG_OBJECT) {
            const tv = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
            if (!jsIsException(tv) && !jsIsNull(tv) && !jsIsUndefined(tv)) {
                if (txt := jsValToDupeStr(ctx, tv, alloc)) {
                    defer freeSlice(alloc, txt);
                    if (containsAsciiIgnoreCase(txt, "transition") ||
                        containsAsciiIgnoreCase(txt, "animation"))
                    {
                        found = true;
                    }
                }
            } else if (jsIsException(tv)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, tv);
        } else if (jsIsException(sn)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, sn);
        if (found) return true;
    }
    return false;
}

fn docHasAnimOrTransDecl(ctx: *JSContext, doc: JSValue): bool {
    const styles = collectAllStyleNodes(ctx, doc);
    if (jsIsException(styles) || styles.tag != JS_TAG_OBJECT) {
        if (jsIsException(styles)) clearPendingException(ctx) else JS_FreeValue(ctx, styles);
        return false;
    }
    defer JS_FreeValue(ctx, styles);

    const len_v = unsafe { JS_GetPropertyStr(ctx, styles, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len) return false;
    return styleNodesHaveAnimOrTransDecl(ctx, styles, len_f);
}

fn elInlineStyleHasAnimOrTrans(ctx: *JSContext, el: JSValue): bool {
    if (el.tag != JS_TAG_OBJECT) return false;
    const get_attr = unsafe { JS_GetPropertyStr(ctx, el, "getAttribute") };
    defer JS_FreeValue(ctx, get_attr);
    if (!JS_IsFunction(ctx, get_attr)) return false;
    const s_js = newJsStr(ctx, "style");
    const attr_v = callJsOneArg(ctx, get_attr, el, s_js);
    JS_FreeValue(ctx, s_js);
    if (jsIsException(attr_v)) {
        clearPendingException(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, attr_v);
    if (jsIsNull(attr_v) || jsIsUndefined(attr_v)) return false;
    const alloc = std.heap.c_allocator;
    const s = jsValToDupeStr(ctx, attr_v, alloc) ?? return false;
    defer freeSlice(alloc, s);
    return containsAsciiIgnoreCase(s, "transition") || containsAsciiIgnoreCase(s, "animation");
}

fn elMayHaveAnimOrTrans(ctx: *JSContext, eng: *CssAnimEngineState, el: JSValue): bool {
    if (refreshPageHasAnimOrTransForEl(ctx, eng, el) || eng.active_elements.items.len > 0 || getElAnimStateObj(ctx, eng, el) != null) {
        return true;
    }
    return elInlineStyleHasAnimOrTrans(ctx, el);
}

fn touchGetComputedStyleLength(ctx: *JSContext, el: JSValue) {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const gcs = unsafe { JS_GetPropertyStr(ctx, global, "getComputedStyle") };
    defer JS_FreeValue(ctx, gcs);
    if (!JS_IsFunction(ctx, gcs)) return;
    const cs = callJsOneArg(ctx, gcs, global, el);
    if (jsIsException(cs)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, cs);
    if (cs.tag == JS_TAG_OBJECT) {
        const lv = unsafe { JS_GetPropertyStr(ctx, cs, "length") };
        if (jsIsException(lv)) clearPendingException(ctx) else JS_FreeValue(ctx, lv);
    }
}

fn flushPendingStyleChecksImpl(ctx: *JSContext, eng: *CssAnimEngineState) {
    eng.pending_scheduled = false;
    if (eng.pending_elements.items.len == 0) return;

    const alloc = std.heap.c_allocator;
    let list = ManagedVec<JSValue>.init(alloc);
    for (el of eng.pending_elements.items) {
        * = list.push(el) catch {};
    }
    eng.pending_elements.clearRetainingCapacity();
    defer {
        for (el of list.items) JS_FreeValue(ctx, el);
        list.deinit();
    }

    * = refreshPageHasAnimOrTrans(ctx, eng);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    for (el of list.items) {
        if (el.tag != JS_TAG_OBJECT) continue;
        const nt = unsafe { JS_GetPropertyStr(ctx, el, "nodeType") };
        let nt_f: f64 = 0.0;
        const is_elem = !jsIsException(nt) && jsValToDouble(ctx, nt, &nt_f) && nt_f == 1.0;
        if (jsIsException(nt)) clearPendingException(ctx) else JS_FreeValue(ctx, nt);
        if (!is_elem) continue;

        if (!eng.page_has_anim_or_trans && eng.active_elements.items.len == 0) {
            if (!refreshPageHasAnimOrTransForEl(ctx, eng, el) && !elInlineStyleHasAnimOrTrans(ctx, el)) continue;
        }
        const st = getElAnimStateObj(ctx, eng, el);
        if (!eng.snapshots_initialized && (st == null || !st.?.base.has_last_style)) continue;
        if (st != null && st.?.base.has_last_style) {
            const prev_flag = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange") };
            * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange", jsBool(true)) };
            touchGetComputedStyleLength(ctx, el);
            * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange", prev_flag) };
        } else {
            touchGetComputedStyleLength(ctx, el);
        }
    }
}

@c fn qjs_flush_pending_style_checks(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    if (eng := getEngineState(ctx)) {
        if (!eng.snapshots_initialized) initCssTransitionSnapshotsImpl(ctx, eng);
        if (eng.pending_elements.items.len > 0) flushPendingStyleChecksImpl(ctx, eng);
    }
    return jsUndefined();
}

@c fn qjs_notify_css_style_change(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const eng = getEngineState(ctx) ?? return jsUndefined();
    const nt = unsafe { JS_GetPropertyStr(ctx, el, "nodeType") };
    let nt_f: f64 = 0.0;
    const is_elem = !jsIsException(nt) && jsValToDouble(ctx, nt, &nt_f) && nt_f == 1.0;
    if (jsIsException(nt)) clearPendingException(ctx) else JS_FreeValue(ctx, nt);
    if (!is_elem) return jsUndefined();

    const conn_v = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
    let is_conn = true;
    if (!jsIsException(conn_v) && !jsIsUndefined(conn_v)) is_conn = jsToBool(ctx, conn_v) else if (jsIsException(conn_v)) clearPendingException(ctx);
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return jsUndefined();

    if (!refreshPageHasAnimOrTransForEl(ctx, eng, el) && !elInlineStyleHasAnimOrTrans(ctx, el)) {
        if (getElAnimStateObj(ctx, eng, el) == null) return jsUndefined();
    }
    addPendingElement(ctx, eng, el);
    if (!eng.pending_scheduled) {
        eng.pending_scheduled = true;
        const cb = unsafe { JS_NewCFunction2(ctx, qjs_flush_pending_style_checks, "flushPendingStyleChecks", 0, JS_CFUNC_generic, 0) };
        scheduleMicrotask(ctx, cb);
        JS_FreeValue(ctx, cb);
    }
    return jsUndefined();
}

@c fn qjs_ensure_before_change_snapshot(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsUndefined();
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsUndefined();
    const eng = getEngineState(ctx) ?? return jsUndefined();
    if (!eng.snapshots_initialized && !elInlineStyleHasAnimOrTrans(ctx, el)) return jsUndefined();
    const nt = unsafe { JS_GetPropertyStr(ctx, el, "nodeType") };
    let nt_f: f64 = 0.0;
    const is_elem = !jsIsException(nt) && jsValToDouble(ctx, nt, &nt_f) && nt_f == 1.0;
    if (jsIsException(nt)) clearPendingException(ctx) else JS_FreeValue(ctx, nt);
    if (!is_elem) return jsUndefined();

    const conn_v = unsafe { JS_GetPropertyStr(ctx, el, "isConnected") };
    let is_conn = true;
    if (!jsIsException(conn_v) && !jsIsUndefined(conn_v)) is_conn = jsToBool(ctx, conn_v) else if (jsIsException(conn_v)) clearPendingException(ctx);
    JS_FreeValue(ctx, conn_v);
    if (!is_conn) return jsUndefined();

    if (!refreshPageHasAnimOrTransForEl(ctx, eng, el) && !elInlineStyleHasAnimOrTrans(ctx, el)) {
        if (getElAnimStateObj(ctx, eng, el) == null) return jsUndefined();
    }
    if (st := getElAnimStateObj(ctx, eng, el)) {
        if (st.base.has_last_style) return jsUndefined();
    }

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const prev_flag = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange") };
    * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange", jsBool(true)) };
    touchGetComputedStyleLength(ctx, el);
    * = unsafe { JS_SetPropertyStr(ctx, global, "__capsurf_capturingBeforeChange", prev_flag) };
    return jsUndefined();
}

fn initCssTransitionSnapshotsImpl(ctx: *JSContext, eng: *CssAnimEngineState) {
    eng.snapshots_initialized = true;
    if (!refreshPageHasAnimOrTrans(ctx, eng)) return;

    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (jsIsException(doc) || doc.tag != JS_TAG_OBJECT) {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
        return;
    }
    defer JS_FreeValue(ctx, doc);
    const has_sheet_decl = docHasAnimOrTransDecl(ctx, doc);
    const all_els = collectAllElements(ctx, doc);
    if (jsIsException(all_els) || all_els.tag != JS_TAG_OBJECT) {
        if (jsIsException(all_els)) clearPendingException(ctx) else JS_FreeValue(ctx, all_els);
        return;
    }
    defer JS_FreeValue(ctx, all_els);

    const len_v = unsafe { JS_GetPropertyStr(ctx, all_els, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len) return;

    const alloc = std.heap.c_allocator;
    const n_u32: u32 = @intFromFloat(len_f);
    let i: u32 = 0;
    while (i < n_u32) : (i += 1) {
        const el = JS_GetPropertyUint32(ctx, all_els, i);
        if (jsIsException(el) || el.tag != JS_TAG_OBJECT) {
            if (jsIsException(el)) clearPendingException(ctx) else JS_FreeValue(ctx, el);
            continue;
        }
        defer JS_FreeValue(ctx, el);
        const tag_v = unsafe { JS_GetPropertyStr(ctx, el, "localName") };
        if (!jsIsException(tag_v) && !jsIsNull(tag_v) && !jsIsUndefined(tag_v)) {
            if (tag_s := jsValToDupeStr(ctx, tag_v, alloc)) {
                defer freeSlice(alloc, tag_s);
                if (eqlIgnoreCase(tag_s, "html") || eqlIgnoreCase(tag_s, "head") || eqlIgnoreCase(tag_s, "style") ||
                    eqlIgnoreCase(tag_s, "script") || eqlIgnoreCase(tag_s, "meta") || eqlIgnoreCase(tag_s, "title") ||
                    eqlIgnoreCase(tag_s, "link"))
                {
                    JS_FreeValue(ctx, tag_v);
                    continue;
                }
            }
        } else if (jsIsException(tag_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, tag_v);
        if (!has_sheet_decl && getElAnimStateObj(ctx, eng, el) == null && !elInlineStyleHasAnimOrTrans(ctx, el)) {
            continue;
        }
        touchGetComputedStyleLength(ctx, el);
    }
}

@c fn qjs_init_css_transition_snapshots(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    if (eng := getEngineState(ctx)) {
        initCssTransitionSnapshotsImpl(ctx, eng);
    }
    return jsUndefined();
}

@c fn qjs_sample_active_animations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const eng = getEngineState(ctx) ?? return newJsStr(ctx, "");
    if (!eng.snapshots_initialized) initCssTransitionSnapshotsImpl(ctx, eng);
    if (eng.active_elements.items.len == 0) return newJsStr(ctx, "");

    const alloc = std.heap.c_allocator;
    const now = getCssAnimNow(ctx, eng);
    let kf_map = ManagedVec<KfEntry>.init(alloc);
    let kf_doc_id: u64 = 0;
    let kf_loaded = false;
    defer freeKfMap(alloc, &kf_map);

    let lines = OwnedBytes.init(alloc);
    defer lines.deinit();

    let ei: usize = 0;
    while (ei < eng.active_elements.items.len) {
        const el = eng.active_elements.items[ei];
        const nid_v = unsafe { JS_GetPropertyStr(ctx, el, "_nid") };
        let nid_f: f64 = 0.0;
        const ok_nid = !jsIsException(nid_v) && jsValToDouble(ctx, nid_v, &nid_f) && nid_f > 0.0;
        if (jsIsException(nid_v)) clearPendingException(ctx) else JS_FreeValue(ctx, nid_v);
        if (!ok_nid) {
            if (rem := eng.active_elements.swapRemove(ei)) {
                JS_FreeValue(ctx, rem);
            }
            continue;
        }

        let el_st = getElAnimStateObj(ctx, eng, el);
        if (el_st == null || (el_st.?.base.transitions.items.len == 0 && el_st.?.base.animations.items.len == 0) ) {
            if (rem := eng.active_elements.swapRemove(ei)) {
                JS_FreeValue(ctx, rem);
            }
            continue;
        }
        const st_opt = getOrCreateSubState(el_st.?, "");
        if (st_opt == null) {
            ei += 1;
            continue;
        }
        let st = st_opt.?;

        let decls = OwnedBytes.init(alloc);
        defer decls.deinit();

        const prev_vp = setAnimViewportForEl(ctx, el);
        defer restoreAnimViewport(prev_vp);

        for (tr of st.transitions.items) {
            if (decls.items.len > 0) * = decls.appendByte(';') catch {};
            * = decls.appendSlice(tr.prop) catch {};
            * = decls.appendByte(':') catch {};
            if (tv := evalTransitionValue(ctx, alloc, &tr, now)) {
                defer freeSlice(alloc, tv);
                * = decls.appendSlice(tv) catch {};
            } else {
                * = decls.appendSlice(tr.to_val) catch {};
            }
        }
        processFinishedTransitions(ctx, alloc, el, st, now);

        if (st.animations.items.len > 0) {
            const doc = getOwnerDocOrGlobalDoc(ctx, el);
            const cur_doc_id: u64 = if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT) doc.u.uint64 else 0;
            if (!kf_loaded || cur_doc_id != kf_doc_id) {
                if (kf_loaded) freeKfMap(alloc, &kf_map);
                kf_map = ManagedVec<KfEntry>.init(alloc);
                kf_loaded = true;
                kf_doc_id = cur_doc_id;
                if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT) {
                    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
                    if (JS_IsFunction(ctx, qsa)) {
                        const sel_js = newJsStr(ctx, "style");
                        const snodes = callJsOneArg(ctx, qsa, doc, sel_js);
                        JS_FreeValue(ctx, sel_js);
                        if (!jsIsException(snodes)) {
                            kf_map = extractKeyframesMap(ctx, alloc, snodes);
                            JS_FreeValue(ctx, snodes);
                        } else {
                            clearPendingException(ctx);
                        }
                    }
                    JS_FreeValue(ctx, qsa);
                } else if (jsIsException(doc)) {
                    clearPendingException(ctx);
                }
            } else if (jsIsException(doc)) {
                clearPendingException(ctx);
            }
            JS_FreeValue(ctx, doc);
            const shadow_root = getShadowRootIfShadow(ctx, el);
            defer JS_FreeValue(ctx, shadow_root);
            let shadow_kf_map = ManagedVec<KfEntry>.init(alloc);
            defer freeKfMap(alloc, &shadow_kf_map);
            if (shadow_root.tag == JS_TAG_OBJECT) {
                const sqsa = unsafe { JS_GetPropertyStr(ctx, shadow_root, "querySelectorAll") };
                if (JS_IsFunction(ctx, sqsa)) {
                    const ssel_js = newJsStr(ctx, "style");
                    const ssnodes = callJsOneArg(ctx, sqsa, shadow_root, ssel_js);
                    JS_FreeValue(ctx, ssel_js);
                    if (!jsIsException(ssnodes)) {
                        shadow_kf_map = extractKeyframesMap(ctx, alloc, ssnodes);
                        JS_FreeValue(ctx, ssnodes);
                    } else {
                        clearPendingException(ctx);
                    }
                }
                if (jsIsException(sqsa)) clearPendingException(ctx) else JS_FreeValue(ctx, sqsa);
            }
            for (ar of st.animations.items) {
                const frames_opt = findKfFrames(&shadow_kf_map, ar.name) ?? findKfFrames(&kf_map, ar.name);
                const frames = frames_opt ?? continue;
                let vals = evalCssAnimationStyles(ctx, alloc, &ar, frames, now, st.last_style, el);
                defer {
                    for (pv of vals.items) {
                        freeSlice(alloc, pv.prop);
                        freeSlice(alloc, pv.val);
                    }
                    vals.deinit();
                }
                for (pv of vals.items) {
                    const pvt = trimAscii(pv.val);
                    if (eqlIgnoreCase(pvt, "revert") || eqlIgnoreCase(pvt, "revert-layer")) continue;
                    if (decls.items.len > 0) * = decls.appendByte(';') catch {};
                    * = decls.appendSlice(pv.prop) catch {};
                    * = decls.appendByte(':') catch {};
                    * = decls.appendSlice(pv.val) catch {};
                }
            }
        }

        if (decls.items.len > 0) {
            if (lines.items.len > 0) * = lines.appendByte('\n') catch {};
            const nid_i: i64 = @intFromFloat(nid_f);
            let nbuf: [32]u8 = [0; 32];
            if (ns := std.fmt.bufPrint(&nbuf, "{d}|", .{nid_i}) catch null) {
                * = lines.appendSlice(ns) catch {};
            }
            * = lines.appendSlice(decls.items) catch {};
        }
        if (ei < eng.active_elements.items.len && sameJsObj(eng.active_elements.items[ei], el) && st.transitions.items.len == 0 && st.animations.items.len == 0) {
            if (rem := eng.active_elements.swapRemove(ei)) {
                JS_FreeValue(ctx, rem);
            }
            continue;
        }
        ei += 1;
    }

    return newJsStr(ctx, lines.items);
}

@c fn qjs_get_css_anim_and_trans_styles(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsNull();
    const eng = getEngineState(ctx) ?? return jsNull();
    if (eng.state_count == 0) return jsNull();
    let el_st = getElAnimStateObj(ctx, eng, el) ?? return jsNull();
    let st = getSubState(el_st, "") ?? return jsNull();
    if (st.transitions.items.len == 0 && st.animations.items.len == 0) return jsNull();
    const out = JS_NewObject(ctx);
    const alloc = std.heap.c_allocator;
    const now = getCssAnimNow(ctx, eng);

    const prev_vp = setAnimViewportForEl(ctx, el);
    defer restoreAnimViewport(prev_vp);

    for (tr of st.transitions.items) {
        if (tv := evalTransitionValue(ctx, alloc, &tr, now)) {
            defer freeSlice(alloc, tv);
            if (p_z := dupeZStr(alloc, tr.prop)) {
                defer unsafe { alloc.free(p_z); }
                * = unsafe { JS_SetPropertyStr(ctx, out, p_z.ptr, newJsStr(ctx, tv)) };
            }
        }
    }
    processFinishedTransitions(ctx, alloc, el, st, now);
    if (st.transitions.items.len == 0 && st.animations.items.len == 0) {
        removeActiveElement(ctx, eng, el);
    }

    if (st.animations.items.len > 0) {
        const doc = getOwnerDocOrGlobalDoc(ctx, el);
        let kf_map = ManagedVec<KfEntry>.init(alloc);
        if (!jsIsException(doc) && doc.tag == JS_TAG_OBJECT) {
            const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
            if (JS_IsFunction(ctx, qsa)) {
                const sel_js = newJsStr(ctx, "style");
                const snodes = callJsOneArg(ctx, qsa, doc, sel_js);
                JS_FreeValue(ctx, sel_js);
                if (!jsIsException(snodes)) {
                    kf_map = extractKeyframesMap(ctx, alloc, snodes);
                    JS_FreeValue(ctx, snodes);
                } else {
                    clearPendingException(ctx);
                }
            }
            JS_FreeValue(ctx, qsa);
        } else if (jsIsException(doc)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, doc);
        defer freeKfMap(alloc, &kf_map);

        const shadow_root = getShadowRootIfShadow(ctx, el);
        defer JS_FreeValue(ctx, shadow_root);
        let shadow_kf_map = ManagedVec<KfEntry>.init(alloc);
        defer freeKfMap(alloc, &shadow_kf_map);
        if (shadow_root.tag == JS_TAG_OBJECT) {
            const sqsa = unsafe { JS_GetPropertyStr(ctx, shadow_root, "querySelectorAll") };
            if (JS_IsFunction(ctx, sqsa)) {
                const ssel_js = newJsStr(ctx, "style");
                const ssnodes = callJsOneArg(ctx, sqsa, shadow_root, ssel_js);
                JS_FreeValue(ctx, ssel_js);
                if (!jsIsException(ssnodes)) {
                    shadow_kf_map = extractKeyframesMap(ctx, alloc, ssnodes);
                    JS_FreeValue(ctx, ssnodes);
                } else {
                    clearPendingException(ctx);
                }
            }
            if (jsIsException(sqsa)) clearPendingException(ctx) else JS_FreeValue(ctx, sqsa);
        }

        for (ar of st.animations.items) {
            const frames_opt = findKfFrames(&shadow_kf_map, ar.name) ?? findKfFrames(&kf_map, ar.name);
            const frames = frames_opt ?? continue;
            let vals = evalCssAnimationStyles(ctx, alloc, &ar, frames, now, st.last_style, el);
            defer {
                for (pv of vals.items) {
                    freeSlice(alloc, pv.prop);
                    freeSlice(alloc, pv.val);
                }
                vals.deinit();
            }
            for (pv of vals.items) {
                const pvt = trimAscii(pv.val);
                if (eqlIgnoreCase(pvt, "revert") || eqlIgnoreCase(pvt, "revert-layer")) continue;
                if (k_z := dupeZStr(alloc, pv.prop)) {
                    defer unsafe { alloc.free(k_z); }
                    * = unsafe { JS_SetPropertyStr(ctx, out, k_z.ptr, newJsStr(ctx, pv.val)) };
                }
            }
        }
    }
    return out;
}

@c fn qjs_has_active_css_anim_or_trans(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    * = argc;
    * = argv;
    const eng = getEngineState(ctx) ?? return jsBool(false);
    if (eng.active_elements.items.len > 0 || eng.pending_elements.items.len > 0) return jsBool(true);
    for (anim of eng.registered_animations.items) {
        if (isAnimationRelevant(ctx, anim)) return jsBool(true);
    }
    return jsBool(false);
}

@c fn qjs_has_css_anim_state(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const el = unsafe { argv[0] };
    if (el.tag != JS_TAG_OBJECT) return jsBool(false);
    const eng = getEngineState(ctx) ?? return jsBool(false);
    const alloc = std.heap.c_allocator;

    let pseudo_s: []u8 = "";
    if (argc >= 2) {
        const pa = unsafe { argv[1] };
        if (!jsIsNull(pa) && !jsIsUndefined(pa)) {
            pseudo_s = jsValToDupeStr(ctx, pa, alloc) ?? emptyMutU8();
        }
    }
    defer freeSlice(alloc, pseudo_s);

    if (el_st := getElAnimStateObj(ctx, eng, el)) {
        if (sub := getSubState(el_st, pseudo_s)) {
            if (sub.transitions.items.len > 0 || sub.animations.items.len > 0) return jsBool(true);
        }
    }
    if (eng.registered_animations.items.len == 0) return jsBool(false);
    ensureAnimTargetIndex(ctx, eng);
    const head_opt = eng.target_anim_head.get(el.u.uint64);
    if (head_opt == null || head_opt.? == ANIM_IDX_NONE) return jsBool(false);

    const want_pseudo: []u8 = if (pseudo_s.len > 0) (asciiLowerAlloc(alloc, pseudo_s) ?? emptyMutU8()) else emptyMutU8();
    defer if (pseudo_s.len > 0) freeSlice(alloc, want_pseudo);

    let cur_idx = head_opt.?;
    while (cur_idx != ANIM_IDX_NONE && cur_idx < eng.registered_animations.items.len) {
        const next_idx = eng.target_anim_next.items[cur_idx];
        const anim = eng.registered_animations.items[cur_idx];
        cur_idx = next_idx;
        if (anim.tag != JS_TAG_OBJECT) continue;
        const eff = unsafe { JS_GetPropertyStr(ctx, anim, "effect") };
        if (jsIsException(eff)) {
            clearPendingException(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, eff);
        if (eff.tag != JS_TAG_OBJECT) continue;
        const target = unsafe { JS_GetPropertyStr(ctx, eff, "target") };
        const same_t = !jsIsException(target) && sameJsObj(target, el);
        if (jsIsException(target)) clearPendingException(ctx) else JS_FreeValue(ctx, target);
        if (!same_t) continue;
        const ps = readObjPropStr(ctx, alloc, anim, "playState") ?? emptyMutU8();
        const is_idle = std.mem.eql(u8, ps, "idle");
        freeSlice(alloc, ps);
        if (is_idle) continue;
        const ap_raw = readObjPropStr(ctx, alloc, eff, "pseudoElement") ?? emptyMutU8();
        const ap_low = asciiLowerAlloc(alloc, ap_raw) ?? emptyMutU8();
        freeSlice(alloc, ap_raw);
        const match_p = std.mem.eql(u8, ap_low, want_pseudo);
        freeSlice(alloc, ap_low);
        if (match_p) return jsBool(true);
    }
    return jsBool(false);
}

@c fn qjs_eval_animation_easing_js(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFloat(0.0);
    const alloc = std.heap.c_allocator;
    const ea = jsValToDupeStr(ctx, unsafe { argv[0] }, alloc) ?? emptyMutU8();
    defer freeSlice(alloc, ea);
    let t: f64 = 0.0;
    * = jsValToDouble(ctx, unsafe { argv[1] }, &t);
    return jsFloat(evaluateAnimationEasing(ctx, ea, t));
}

@c fn qjs_interpolate_anim_value_js(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const prop = jsValToDupeStr(ctx, unsafe { argv[0] }, alloc) ?? return jsUndefined();
    defer freeSlice(alloc, prop);
    const f_val = jsValToDupeStr(ctx, unsafe { argv[1] }, alloc) ?? return jsUndefined();
    defer freeSlice(alloc, f_val);
    const t_val = jsValToDupeStr(ctx, unsafe { argv[2] }, alloc) ?? return jsUndefined();
    defer freeSlice(alloc, t_val);
    let p: f64 = 0.0;
    * = jsValToDouble(ctx, unsafe { argv[3] }, &p);
    let fs_px: f64 = 16.0;
    if (argc >= 5) * = jsValToDouble(ctx, unsafe { argv[4] }, &fs_px);
    const out = interpolateAnimValue(ctx, alloc, prop, f_val, t_val, p, fs_px) ?? return jsUndefined();
    defer freeSlice(alloc, out);
    return newJsStr(ctx, out);
}

@c fn qjs_compose_anim_value_js(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 4) return jsUndefined();
    const alloc = std.heap.c_allocator;
    const prop = jsValToDupeStr(ctx, unsafe { argv[0] }, alloc) ?? return jsUndefined();
    defer freeSlice(alloc, prop);
    const u_arg = unsafe { argv[1] };
    const k_arg = unsafe { argv[2] };
    const u_opt: ([]u8)? = if (jsIsUndefined(u_arg)) null else jsValToDupeStr(ctx, u_arg, alloc);
    defer if (s := u_opt) freeSlice(alloc, s);
    const k_opt: ([]u8)? = if (jsIsUndefined(k_arg)) null else jsValToDupeStr(ctx, k_arg, alloc);
    defer if (s := k_opt) freeSlice(alloc, s);
    const comp = jsValToDupeStr(ctx, unsafe { argv[3] }, alloc) ?? emptyMutU8();
    defer freeSlice(alloc, comp);
    const out = composeAnimValue(ctx, alloc, prop, u_opt, k_opt, comp) ?? return jsUndefined();
    defer freeSlice(alloc, out);
    return newJsStr(ctx, out);
}

// ---------------------------------------------------------------------------
// Registration Entry Point
// ---------------------------------------------------------------------------

fn registerCssAnimSubclass(
    ctx: *JSContext,
    rt: *JSRuntime,
    global_obj: JSValue,
    base_proto: JSValue,
    parent_id: u32,
    class_id: *u32,
    name_c: [*c]const u8,
    name_s: []const u8,
    ctor_fn: (@c fn(ctx: *JSContext, new_target: JSValue, argc: i32, argv: [*]const JSValue!): JSValue),
    ctor_len: i32,
): JSValue {
    if (class_id.* == 0) {
        * = JS_NewClassID(rt, class_id);
    }
    let class_def = JSClassDef{
        class_name: name_c,
        finalizer: null,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, class_id.*, &class_def);
    webidlRegisterDescriptor(class_id.*, parent_id, name_s);

    const proto = JS_NewObject(ctx);
    if (!jsIsUndefined(base_proto) && !jsIsException(base_proto) && base_proto.tag == JS_TAG_OBJECT) {
        * = JS_SetPrototype(ctx, proto, base_proto);
    }
    webidlDefineToStringTag(ctx, proto, name_s);
    JS_SetClassProto(ctx, class_id.*, JS_DupValue(ctx, proto));

    const ctor = unsafe { JS_NewCFunction2(ctx, ctor_fn, name_c, ctor_len, JS_CFUNC_constructor, 0) };
    * = JS_SetConstructor(ctx, ctor, proto);
    unsafe { * = JS_DefinePropertyValueStr(ctx, global_obj, name_c, ctor, JS_PROP_C_W_E); }
    return proto;
}

fn stripAtPropQuotes(raw: []const u8): []const u8 {
    const t = trimAscii(raw);
    if (t.len >= 2 && ((t[0] == '"' && t[t.len - 1] == '"') || (t[0] == '\'' && t[t.len - 1] == '\''))) {
        return t[1 .. t.len - 1];
    }
    return t;
}

fn parseAtPropertiesFromCssText(
    ctx: *JSContext,
    css: []const u8,
    at_map: JSValue,
    set_fn: JSValue,
) {
    let i: usize = 0;
    while (i < css.len) {
        if (css[i] == '/' && i + 1 < css.len && css[i + 1] == '*') {
            i += 2;
            while (i + 1 < css.len && !(css[i] == '*' && css[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < css.len) i += 2 else i = css.len;
            continue;
        }
        if (css[i] == '@' && startsWithIgnoreCase(css[i..], "@property")) {
            const p = i + 9;
            if (p < css.len && (css[p] == ' ' || css[p] == '\t' || css[p] == '\r' || css[p] == '\n')) {
                const open_opt = std.mem.indexOfScalarPos(u8, css, p, '{');
                if (open_opt == null) break;
                const open_idx = open_opt.?;
                const prop_name = trimAscii(css[p..open_idx]);
                let depth: usize = 1;
                let j = open_idx + 1;
                let in_sq = false;
                let in_dq = false;
                while (j < css.len && depth > 0) : (j += 1) {
                    const ch = css[j];
                    if (ch == '\\' && j + 1 < css.len) {
                        j += 1;
                        continue;
                    }
                    if (ch == '\'' && !in_dq) {
                        in_sq = !in_sq;
                    } else if (ch == '"' && !in_sq) {
                        in_dq = !in_dq;
                    } else if (!in_sq && !in_dq) {
                        if (ch == '/' && j + 1 < css.len && css[j + 1] == '*') {
                            j += 2;
                            while (j + 1 < css.len && !(css[j] == '*' && css[j + 1] == '/')) : (j += 1) {}
                            if (j + 1 < css.len) j += 1;
                            continue;
                        }
                        if (ch == '{') {
                            depth += 1;
                        } else if (ch == '}') {
                            depth -= 1;
                            if (depth == 0) break;
                        }
                    }
                }
                if (depth == 0 && std.mem.startsWith(u8, prop_name, "--") && prop_name.len > 2) {
                    const body = css[open_idx + 1 .. j];
                    let has_syntax = false;
                    let syntax_val: []const u8 = "";
                    let has_inherits = false;
                    let inherits_val = false;
                    let has_initial = false;
                    let initial_val: []const u8 = "";

                    let di: usize = 0;
                    while (di < body.len) {
                        let semi = di;
                        let d_sq = false;
                        let d_dq = false;
                        while (semi < body.len) : (semi += 1) {
                            const c = body[semi];
                            if (c == '\\' && semi + 1 < body.len) {
                                semi += 1;
                                continue;
                            }
                            if (c == '\'' && !d_dq) {
                                d_sq = !d_sq;
                            } else if (c == '"' && !d_sq) {
                                d_dq = !d_dq;
                            } else if (c == ';' && !d_sq && !d_dq) {
                                break;
                            }
                        }
                        const decl = trimAscii(body[di..semi]);
                        di = if (semi < body.len) semi + 1 else body.len;
                        if (decl.len == 0) continue;
                        if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                            const dname = trimAscii(decl[0..colon]);
                            if (eqlIgnoreCase(dname, "syntax")) {
                                const unq = stripAtPropQuotes(trimAscii(decl[colon + 1 ..]));
                                if (unq.len > 0) {
                                    syntax_val = unq;
                                    has_syntax = true;
                                }
                            } else if (eqlIgnoreCase(dname, "inherits")) {
                                const dval = trimAscii(decl[colon + 1 ..]);
                                if (eqlIgnoreCase(dval, "true")) {
                                    inherits_val = true;
                                    has_inherits = true;
                                } else if (eqlIgnoreCase(dval, "false")) {
                                    inherits_val = false;
                                    has_inherits = true;
                                }
                            } else if (eqlIgnoreCase(dname, "initial-value")) {
                                initial_val = trimAscii(decl[colon + 1 ..]);
                                has_initial = true;
                            }
                        }
                    }

                    const is_univ = std.mem.eql(u8, trimAscii(syntax_val), "*");
                    const bad_random_init = has_initial &&
                        (kfHasCallIgnoreCase(initial_val, "random(") || kfHasCallIgnoreCase(initial_val, "random-item("));
                    if (has_syntax && has_inherits && (is_univ || has_initial) && !bad_random_init) {
                        const entry = JS_NewObject(ctx);
                        * = unsafe { JS_SetPropertyStr(ctx, entry, "syntax", newJsStr(ctx, syntax_val)) };
                        * = unsafe { JS_SetPropertyStr(ctx, entry, "inherits", jsBool(inherits_val)) };
                        if (has_initial) {
                            * = unsafe { JS_SetPropertyStr(ctx, entry, "initialValue", newJsStr(ctx, initial_val)) };
                        }
                        const key_js = newJsStr(ctx, prop_name);
                        const sr = callJsTwoArg(ctx, set_fn, at_map, key_js, entry);
                        if (jsIsException(sr)) clearPendingException(ctx) else JS_FreeValue(ctx, sr);
                        JS_FreeValue(ctx, key_js);
                        JS_FreeValue(ctx, entry);
                    }
                }
                i = if (j < css.len) j + 1 else css.len;
                continue;
            }
        }
        i += 1;
    }
}

@c fn qjs_sync_at_properties(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    let doc = if (argc >= 1) unsafe { JS_DupValue(ctx, argv[0]) } else unsafe { JS_GetPropertyStr(ctx, global, "document") };
    if (jsIsException(doc) || doc.tag != JS_TAG_OBJECT) {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
        doc = unsafe { JS_GetPropertyStr(ctx, global, "document") };
    }
    if (jsIsException(doc) || doc.tag != JS_TAG_OBJECT) {
        if (jsIsException(doc)) clearPendingException(ctx) else JS_FreeValue(ctx, doc);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, doc);

    let cur_cssom_epoch: i64 = 0;
    const ep_v = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_cssom_epoch") };
    if (!jsIsException(ep_v)) {
        let ep_f: f64 = 0.0;
        if (jsValToDouble(ctx, ep_v, &ep_f) && std.math.isFinite(ep_f)) {
            cur_cssom_epoch = @intFromFloat(ep_f);
        }
        JS_FreeValue(ctx, ep_v);
    } else {
        clearPendingException(ctx);
    }
    const eng_opt = getEngineState(ctx);
    if (eng := eng_opt) {
        if (eng.at_prop_sync_epoch == cur_cssom_epoch && eng.at_prop_sync_doc == doc.u.uint64) {
            return jsUndefined();
        }
    }

    const at_map = unsafe { JS_GetPropertyStr(ctx, global, "__capsurf_atProperties") };
    if (jsIsException(at_map) || at_map.tag != JS_TAG_OBJECT) {
        if (jsIsException(at_map)) clearPendingException(ctx) else JS_FreeValue(ctx, at_map);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, at_map);

    const clear_fn = unsafe { JS_GetPropertyStr(ctx, at_map, "clear") };
    if (!jsIsException(clear_fn) && JS_IsFunction(ctx, clear_fn)) {
        const cr = callJsZeroArg(ctx, clear_fn, at_map);
        if (jsIsException(cr)) clearPendingException(ctx) else JS_FreeValue(ctx, cr);
    } else if (jsIsException(clear_fn)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, clear_fn);

    const set_fn = unsafe { JS_GetPropertyStr(ctx, at_map, "set") };
    if (jsIsException(set_fn) || !JS_IsFunction(ctx, set_fn)) {
        if (jsIsException(set_fn)) clearPendingException(ctx) else JS_FreeValue(ctx, set_fn);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, set_fn);

    const qsa = unsafe { JS_GetPropertyStr(ctx, doc, "querySelectorAll") };
    if (jsIsException(qsa) || !JS_IsFunction(ctx, qsa)) {
        if (jsIsException(qsa)) clearPendingException(ctx) else JS_FreeValue(ctx, qsa);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, qsa);

    const sel_js = newJsStr(ctx, "style");
    const snodes = callJsOneArg(ctx, qsa, doc, sel_js);
    JS_FreeValue(ctx, sel_js);
    if (jsIsException(snodes) || snodes.tag != JS_TAG_OBJECT) {
        if (jsIsException(snodes)) clearPendingException(ctx) else JS_FreeValue(ctx, snodes);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, snodes);

    const len_v = unsafe { JS_GetPropertyStr(ctx, snodes, "length") };
    let len_f: f64 = 0.0;
    const ok_len = !jsIsException(len_v) && jsValToDouble(ctx, len_v, &len_f);
    if (jsIsException(len_v)) clearPendingException(ctx) else JS_FreeValue(ctx, len_v);
    if (!ok_len || len_f <= 0.0) {
        if (ok_len) {
            if (eng := eng_opt) {
                eng.at_prop_sync_epoch = cur_cssom_epoch;
                eng.at_prop_sync_doc = doc.u.uint64;
            }
        }
        return jsUndefined();
    }

    const alloc = std.heap.c_allocator;
    const count: u32 = @intFromFloat(len_f);
    let idx: u32 = 0;
    while (idx < count) : (idx += 1) {
        const sn = JS_GetPropertyUint32(ctx, snodes, idx);
        if (jsIsException(sn) || sn.tag != JS_TAG_OBJECT) {
            if (jsIsException(sn)) clearPendingException(ctx) else JS_FreeValue(ctx, sn);
            continue;
        }
        defer JS_FreeValue(ctx, sn);
        const txt_v = unsafe { JS_GetPropertyStr(ctx, sn, "textContent") };
        if (!jsIsException(txt_v) && !jsIsNull(txt_v) && !jsIsUndefined(txt_v)) {
            if (css := jsValToDupeStr(ctx, txt_v, alloc)) {
                defer freeSlice(alloc, css);
                if (std.mem.indexOfScalar(u8, css, '@') != null) {
                    parseAtPropertiesFromCssText(ctx, css, at_map, set_fn);
                }
            }
        } else if (jsIsException(txt_v)) {
            clearPendingException(ctx);
        }
        JS_FreeValue(ctx, txt_v);
    }
    if (eng := eng_opt) {
        eng.at_prop_sync_epoch = cur_cssom_epoch;
        eng.at_prop_sync_doc = doc.u.uint64;
    }
    return jsUndefined();
}

@c fn qjs_anim_dirty_setter_wrapper(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!, magic: i32, func_data: [*]JSValue!): JSValue {
    * = magic;
    const orig_set = unsafe { func_data[0] };
    const arg0 = if (argc >= 1) unsafe { argv[0] } else jsUndefined();
    const res = if (argc >= 1) callJsOneArg(ctx, orig_set, this_val, arg0) else callJsZeroArg(ctx, orig_set, this_val);
    if (jsIsException(res)) return res;
    if (eng := getEngineState(ctx)) {
        eng.target_index_dirty = true;
    }
    return res;
}

fn wrapSetterMarkAnimIndexDirty(ctx: *JSContext, global_obj: JSValue, proto: JSValue, prop_name: []const u8) {
    if (proto.tag != JS_TAG_OBJECT) return;
    const obj_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Object") };
    if (jsIsException(obj_ctor)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, obj_ctor);
    const gopd = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "getOwnPropertyDescriptor") };
    const def_prop = unsafe { JS_GetPropertyStr(ctx, obj_ctor, "defineProperty") };
    defer JS_FreeValue(ctx, gopd);
    defer JS_FreeValue(ctx, def_prop);
    if (!JS_IsFunction(ctx, gopd) || !JS_IsFunction(ctx, def_prop)) return;

    const pn_js = newJsStr(ctx, prop_name);
    defer JS_FreeValue(ctx, pn_js);
    const desc = callJsTwoArg(ctx, gopd, obj_ctor, proto, pn_js);
    if (jsIsException(desc)) {
        clearPendingException(ctx);
        return;
    }
    defer JS_FreeValue(ctx, desc);
    if (desc.tag != JS_TAG_OBJECT) return;

    const orig_get = unsafe { JS_GetPropertyStr(ctx, desc, "get") };
    const orig_set = unsafe { JS_GetPropertyStr(ctx, desc, "set") };
    defer JS_FreeValue(ctx, orig_get);
    defer JS_FreeValue(ctx, orig_set);
    if (!JS_IsFunction(ctx, orig_set)) return;

    let fdata: [1]JSValue = [orig_set];
    const wrapped_set = unsafe { JS_NewCFunctionData2(ctx, qjs_anim_dirty_setter_wrapper, "set", 1, 0, 1, @ptrCast(&fdata[0])) };
    if (jsIsException(wrapped_set)) {
        clearPendingException(ctx);
        return;
    }

    const new_desc = JS_NewObject(ctx);
    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "get", JS_DupValue(ctx, orig_get)) };
    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "set", wrapped_set) };
    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "enumerable", jsBool(true)) };
    * = unsafe { JS_SetPropertyStr(ctx, new_desc, "configurable", jsBool(true)) };
    defer JS_FreeValue(ctx, new_desc);

    let dp_args: [3]JSValue = [proto, pn_js, new_desc];
    const dp_res = JS_Call(ctx, def_prop, obj_ctor, 3, unsafe { @ptrCast(&dp_args[0]) });
    if (jsIsException(dp_res)) clearPendingException(ctx) else JS_FreeValue(ctx, dp_res);
}

pub fn registerAnimationsCssClasses(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    // 1. Internal GC-tracked state classes
    if (g_el_css_anim_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_el_css_anim_state_class_id);
    }
    let el_st_def = JSClassDef{
        class_name: "__CapsurfElCssAnimState",
        finalizer: qjs_el_css_anim_state_finalizer,
        gc_mark: qjs_el_css_anim_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_el_css_anim_state_class_id, &el_st_def);

    if (g_css_anim_engine_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_css_anim_engine_state_class_id);
    }
    let eng_def = JSClassDef{
        class_name: "__CapsurfCssAnimEngineState",
        finalizer: qjs_css_anim_engine_state_finalizer,
        gc_mark: qjs_css_anim_engine_state_gc_mark,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_css_anim_engine_state_class_id, &eng_def);

    const wm_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "WeakMap") };
    let wm_val = jsNull();
    if (JS_IsFunction(ctx, wm_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const wm = unsafe { JS_CallConstructor(ctx, wm_ctor, 0, @ptrCast(&dummy[0])) };
        if (!jsIsException(wm)) wm_val = wm else clearPendingException(ctx);
    }
    JS_FreeValue(ctx, wm_ctor);

    const alloc = std.heap.c_allocator;
    const nat_tr_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "TransitionEvent") };
    const nat_an_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "AnimationEvent") };
    if (eng_ptr := unsafe { alloc.create(CssAnimEngineState) } catch null) {
        eng_ptr.* = CssAnimEngineState{
            state_weak_map: wm_val,
            native_transition_event_ctor: nat_tr_ctor,
            native_animation_event_ctor: nat_an_ctor,
            registered_animations: ManagedVec<JSValue>.init(alloc),
            active_elements: ManagedVec<JSValue>.init(alloc),
            pending_elements: ManagedVec<JSValue>.init(alloc),
            pending_scheduled: false,
            snapshots_initialized: false,
            page_has_anim_or_trans: false,
            checked_style_count: -1,
            has_turn_now: false,
            turn_now: 0.0,
            at_prop_sync_epoch: -1,
            at_prop_sync_doc: 0,
            state_count: 0,
            has_unflagged_state: false,
            target_anim_head: ManagedAutoMap<u64, u32>.init(alloc),
            target_anim_next: ManagedVec<u32>.init(alloc),
            target_index_dirty: false,
        };
        const holder = JS_NewObjectClass(ctx, g_css_anim_engine_state_class_id);
        * = JS_SetOpaque(holder, eng_ptr);
        * = unsafe { JS_DefinePropertyValueStr(ctx, global_obj, "__capsurf_css_anim_engine_state", holder, JS_PROP_CONFIGURABLE) };
    } else {
        JS_FreeValue(ctx, nat_tr_ctor);
        JS_FreeValue(ctx, nat_an_ctor);
        JS_FreeValue(ctx, wm_val);
    }

    // 2. Resolve Animation.prototype
    const anim_ctor = unsafe { JS_GetPropertyStr(ctx, global_obj, "Animation") };
    let anim_proto = jsUndefined();
    if (!jsIsUndefined(anim_ctor) && !jsIsException(anim_ctor)) {
        anim_proto = unsafe { JS_GetPropertyStr(ctx, anim_ctor, "prototype") };
    } else if (jsIsException(anim_ctor)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, anim_ctor);
    defer JS_FreeValue(ctx, anim_proto);

    // 3. Register CSSTransition & CSSAnimation
    const anim_cid = getAnimationClassId();
    const tr_proto = registerCssAnimSubclass(ctx, rt, global_obj, anim_proto, anim_cid, &g_css_transition_class_id, "CSSTransition", "CSSTransition", qjs_css_transition_ctor, 3);
    webidlDefineGetterSetter(ctx, tr_proto, "transitionProperty", qjs_css_transition_get_prop, null);
    JS_FreeValue(ctx, tr_proto);

    const ca_proto = registerCssAnimSubclass(ctx, rt, global_obj, anim_proto, anim_cid, &g_css_animation_class_id, "CSSAnimation", "CSSAnimation", qjs_css_animation_ctor, 3);
    webidlDefineGetterSetter(ctx, ca_proto, "animationName", qjs_css_animation_get_name, null);
    JS_FreeValue(ctx, ca_proto);

    // Wrap Animation.prototype.effect and KeyframeEffect.prototype.target setters
    // so dynamic retargeting marks eng.target_index_dirty = true.
    wrapSetterMarkAnimIndexDirty(ctx, global_obj, anim_proto, "effect");
    const kf_ctor_w = unsafe { JS_GetPropertyStr(ctx, global_obj, "KeyframeEffect") };
    if (!jsIsUndefined(kf_ctor_w) && !jsIsException(kf_ctor_w)) {
        const kf_proto_w = unsafe { JS_GetPropertyStr(ctx, kf_ctor_w, "prototype") };
        if (!jsIsUndefined(kf_proto_w) && !jsIsException(kf_proto_w)) {
            wrapSetterMarkAnimIndexDirty(ctx, global_obj, kf_proto_w, "target");
            JS_FreeValue(ctx, kf_proto_w);
        } else if (jsIsException(kf_proto_w)) {
            clearPendingException(ctx);
        }
    } else if (jsIsException(kf_ctor_w)) {
        clearPendingException(ctx);
    }
    JS_FreeValue(ctx, kf_ctor_w);

    // 4. Register global_obj hooks
    defineMethod(ctx, global_obj, "__capsurf_animateElement", qjs_animate_element, 3);
    defineMethod(ctx, global_obj, "__capsurf_animationsFor", qjs_animations_for, 1);
    defineMethod(ctx, global_obj, "__capsurf_computeAnimatedStylesForElement", qjs_compute_animated_styles_for_element, 3);
    defineMethod(ctx, global_obj, "__capsurf_getAnimatedStyles", qjs_compute_animated_styles_for_element, 3);
    defineMethod(ctx, global_obj, "__capsurf_getCssAnimAndTransStyles", qjs_get_css_anim_and_trans_styles, 1);
    defineMethod(ctx, global_obj, "__capsurf_initCssTransitionSnapshots", qjs_init_css_transition_snapshots, 0);
    defineMethod(ctx, global_obj, "__capsurf_sample_active_animations", qjs_sample_active_animations, 0);
    defineMethod(ctx, global_obj, "__capsurf_hasActiveCssAnimOrTrans", qjs_has_active_css_anim_or_trans, 0);
    defineMethod(ctx, global_obj, "__capsurf_syncCssTransitionsAndAnimations", qjs_sync_css_transitions_and_animations, 4);
    defineMethod(ctx, global_obj, "__capsurf_syncAtProperties", qjs_sync_at_properties, 1);
    defineMethod(ctx, global_obj, "__capsurf_notifyCssStyleChange", qjs_notify_css_style_change, 1);
    defineMethod(ctx, global_obj, "__capsurf_ensureBeforeChangeSnapshot", qjs_ensure_before_change_snapshot, 1);
    defineMethod(ctx, global_obj, "__capsurf_flushPendingStyleChecks", qjs_flush_pending_style_checks, 0);
    defineMethod(ctx, global_obj, "__capsurf_hasCssAnimState", qjs_has_css_anim_state, 2);
    defineMethod(ctx, global_obj, "__capsurf_eval_animation_easing", qjs_eval_animation_easing_js, 2);
    defineMethod(ctx, global_obj, "__capsurf_interpolate_anim_value", qjs_interpolate_anim_value_js, 5);
    defineMethod(ctx, global_obj, "__capsurf_compose_anim_value", qjs_compose_anim_value_js, 4);
}
