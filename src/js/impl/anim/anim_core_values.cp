// src/js/impl/anim/anim_core_values.cp
// Shared JS/memory/string helpers, easing (cap:css + linear()), color (cap:css),
// registered custom properties, linear length terms, math eval, viewport & random().

import { OwnedBytes, ManagedVec } from "cap:col";
import { CssColor, CssEasingFunction } from "cap:css";
import {
    JSContext,
    JSValue,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_NewStringLen,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    JS_Call,
    JS_IsFunction,
    JS_GetException,
    JS_ToFloat64,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    jsNull,
    jsUndefined,
    jsBool,
    jsToBool,
    jsIsNull,
    jsIsUndefined,
    jsIsException,
} from "../../qjs_engine.cp";

let g_empty_u8: [0]u8 = [];

pub fn emptyMutU8(): []u8 {
    return g_empty_u8[0..0];
}

pub fn freeSlice(alloc: std.mem.Allocator, s: []const u8) {
    if (s.len > 0) unsafe { alloc.free(s); }
}

pub fn dupeZStr(alloc: std.mem.Allocator, s: []const u8): ([:0]u8)? {
    let buf = unsafe { alloc.allocSentinel(u8, s.len, 0) } catch return null;
    if (s.len > 0) @memcpy(buf, s);
    return buf;
}

pub fn dupeStr(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    if (s.len == 0) return g_empty_u8[0..0];
    const copy = unsafe { alloc.alloc(u8, s.len) } catch return null;
    @memcpy(copy, s);
    return copy;
}

pub fn newJsStr(ctx: *JSContext, s: []const u8): JSValue {
    if (s.len == 0) return unsafe { JS_NewStringLen(ctx, "", 0) };
    return unsafe { JS_NewStringLen(ctx, @ptrCast(s.ptr), s.len) };
}

pub fn clearPendingException(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

pub fn jsValToDupeStr(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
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

pub fn jsValToDouble(ctx: *JSContext, val: JSValue, out: *f64): bool {
    let d: f64 = 0.0;
    if (JS_ToFloat64(ctx, &d, val) < 0) {
        clearPendingException(ctx);
        return false;
    }
    if (std.math.isNan(d)) return false;
    out.* = d;
    return true;
}

pub fn callJsZeroArg(ctx: *JSContext, fn_val: JSValue, this_val: JSValue): JSValue {
    let dummy: [1]JSValue = [jsUndefined()];
    return unsafe { JS_Call(ctx, fn_val, this_val, 0, @ptrCast(&dummy[0])) };
}

pub fn callJsOneArg(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue): JSValue {
    let args: [1]JSValue = [a0];
    return unsafe { JS_Call(ctx, fn_val, this_val, 1, @ptrCast(&args[0])) };
}

pub fn callJsTwoArg(ctx: *JSContext, fn_val: JSValue, this_val: JSValue, a0: JSValue, a1: JSValue): JSValue {
    let args: [2]JSValue = [a0, a1];
    return unsafe { JS_Call(ctx, fn_val, this_val, 2, @ptrCast(&args[0])) };
}

pub fn sameJsObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

pub fn isAsciiSpace(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0c;
}

pub fn trimAscii(s: []const u8): []const u8 {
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

pub fn eqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (toLowerChar(a[i]) != toLowerChar(b[i])) return false;
    }
    return true;
}

pub fn startsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return eqlIgnoreCase(s[0..prefix.len], prefix);
}

pub fn endsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return eqlIgnoreCase(s[s.len - suffix.len .. s.len], suffix);
}

pub fn asciiLowerAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    let out = unsafe { alloc.alloc(u8, s.len) } catch return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = toLowerChar(s[i]);
    }
    return out;
}

pub fn parseF64(s: []const u8): f64? {
    const t = trimAscii(s);
    if (t.len == 0) return null;
    const v = std.fmt.parseFloat(f64, t) catch return null;
    if (std.math.isNan(v)) return null;
    return v;
}

pub fn formatAnimNum(alloc: std.mem.Allocator, raw_v: f64): ([]u8)? {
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

pub fn kebabToCamelCase(alloc: std.mem.Allocator, prop: []const u8): ([]u8)? {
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

pub fn camelToKebabCase(alloc: std.mem.Allocator, prop: []const u8): ([]u8)? {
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

pub fn splitTopLevelCommas(alloc: std.mem.Allocator, s: []const u8): ManagedVec<[]const u8> {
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

pub fn splitTopLevelSpaces(alloc: std.mem.Allocator, s: []const u8): ManagedVec<[]const u8> {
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

pub fn evaluateAnimationEasing(easing: []const u8, t: f64): f64 {
    const s = trimAscii(easing);
    if (s.len == 0 || eqlIgnoreCase(s, "linear")) return t;

    if (ef := CssEasingFunction.parse(s) catch null) {
        return ef.sample(t);
    }

    if (startsWithIgnoreCase(s, "linear(") && s.len >= 8 && s[s.len - 1] == ')') {
        return evaluateLinearEasingStops(std.heap.c_allocator, s[7 .. s.len - 1], t);
    }
    return t;
}

pub fn parseAnimColor(s: []const u8, out: *[4]f64): bool {
    const trimmed = trimAscii(s);
    if (trimmed.len == 0) return false;
    if (c := CssColor.parse(trimmed)) {
        out[0] = @as(f64, @floatFromInt(c.r));
        out[1] = @as(f64, @floatFromInt(c.g));
        out[2] = @as(f64, @floatFromInt(c.b));
        out[3] = @as(f64, @floatFromInt(c.a)) / 255.0;
        return true;
    }
    return false;
}

struct RegisteredPropInfo {
    syntax: []u8,
    has_initial: bool,
    initial_value: []u8,
    inherits: bool,
}

pub fn freeRegisteredPropInfo(alloc: std.mem.Allocator, info: *RegisteredPropInfo) {
    freeSlice(alloc, info.syntax);
    freeSlice(alloc, info.initial_value);
}

pub fn getRegisteredAnimProp(ctx: *JSContext, alloc: std.mem.Allocator, prop_str: []const u8): RegisteredPropInfo? {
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

pub fn linearTermsEmpty(): LinearTerms {
    return LinearTerms{
        items: undefined,
        len: 0,
    };
}

pub fn linearTermsAdd(t: *LinearTerms, unit: []const u8, delta: f64) {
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

pub fn linearTermsGet(t: *const LinearTerms, unit: []const u8): f64 {
    let i: usize = 0;
    while (i < t.len) : (i += 1) {
        const u_len = @as(usize, t.items[i].unit_len);
        if (std.mem.eql(u8, t.items[i].unit[0..u_len], unit)) return t.items[i].val;
    }
    return 0.0;
}

pub fn linearTermsHas(t: *const LinearTerms, unit: []const u8): bool {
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

pub fn animViewportUnitScale(unit: []const u8): f64? {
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

pub fn parseNumberUnitPrefix(s: []const u8, num_out: *f64, unit_out: *[]const u8, consumed_out: *usize): bool {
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

pub fn parseLinearLengthTerms(val: []const u8, prop: []const u8, out: *LinearTerms): bool {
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

pub fn formatLinearLengthTerms(alloc: std.mem.Allocator, terms: *const LinearTerms, non_neg: bool, pct_first: bool): ([]u8)? {
    return formatLinearLengthTermsOpt(alloc, terms, non_neg, pct_first, false);
}

pub fn formatLinearLengthTermsOpt(alloc: std.mem.Allocator, terms: *const LinearTerms, non_neg: bool, pct_first: bool, keep_zeros: bool): ([]u8)? {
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

pub fn isMaskBorderQuadProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "mask-border-outset") ||
        std.mem.eql(u8, prop, "mask-border-slice") ||
        std.mem.eql(u8, prop, "mask-border-width");
}

pub fn expandQuadTokens(items: []const []const u8, out: *[4][]const u8): bool {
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

pub fn parseMaskBorderQuad(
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

pub fn formatCollapsedQuad(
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

pub fn clampAnimPropValue(alloc: std.mem.Allocator, prop: []const u8, val: []const u8): ([]u8)? {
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

pub fn angleToDeg(s: []const u8): f64? {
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

pub fn timeToSec(s: []const u8): f64? {
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (!parseNumberUnitPrefix(s, &num_val, &unit, &consumed) || consumed != s.len) return null;
    if (eqlIgnoreCase(unit, "s")) return num_val;
    if (eqlIgnoreCase(unit, "ms")) return num_val / 1000.0;
    return null;
}

pub fn resToDppx(s: []const u8): f64? {
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (!parseNumberUnitPrefix(s, &num_val, &unit, &consumed) || consumed != s.len) return null;
    if (eqlIgnoreCase(unit, "dppx") || eqlIgnoreCase(unit, "x")) return num_val;
    if (eqlIgnoreCase(unit, "dpi")) return num_val / 96.0;
    if (eqlIgnoreCase(unit, "dpcm")) return (num_val * 2.54) / 96.0;
    return null;
}

pub fn lengthToPx(s: []const u8, fs_px: f64): f64? {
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

pub fn parsePctOnly(s: []const u8): f64? {
    let num_val: f64 = 0.0;
    let unit: []const u8 = "";
    let consumed: usize = 0;
    if (!parseNumberUnitPrefix(s, &num_val, &unit, &consumed) || consumed != s.len) return null;
    if (std.mem.eql(u8, unit, "%")) return num_val;
    return null;
}

pub fn appendSuffix(alloc: std.mem.Allocator, prefix: []const u8, suffix: []const u8): ([]u8)? {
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

pub fn animHasViewport(): bool {
    return g_anim_has_vp;
}

pub fn restoreAnimViewport(prev: AnimViewportSnapshot) {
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

pub fn setAnimViewportForEl(ctx: *JSContext, el: JSValue): AnimViewportSnapshot {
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

pub fn resolveAnimCalcInValue(ctx: *JSContext, alloc: std.mem.Allocator, raw_val: []const u8, fs_px: f64): ([]u8)? {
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

pub fn fontStretchToPct(val: []const u8): f64? {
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

pub fn fontStyleToObliqueDeg(val: []const u8): f64? {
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

pub fn mapGetStr(ctx: *JSContext, alloc: std.mem.Allocator, map_val: JSValue, key: []const u8): ([]u8)? {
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

pub fn resolveVarString(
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

pub fn kfHasCallIgnoreCase(s: []const u8, needle: []const u8): bool {
    if (s.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= s.len) : (i += 1) {
        const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(s[i - 1]) && s[i - 1] != '_' && s[i - 1] != '-');
        if (prev_ok && startsWithIgnoreCase(s[i..], needle)) return true;
    }
    return false;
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

pub fn kfResolveRandom(alloc: std.mem.Allocator, prop: []const u8, raw: []const u8): ([]u8)? {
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

pub fn mapSetStr(ctx: *JSContext, map_val: JSValue, key: []const u8, val: []const u8) {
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

pub fn mapDeleteStr(ctx: *JSContext, map_val: JSValue, key: []const u8) {
    if (map_val.tag != JS_TAG_OBJECT) return;
    const del_fn = unsafe { JS_GetPropertyStr(ctx, map_val, "delete") };
    defer JS_FreeValue(ctx, del_fn);
    if (!JS_IsFunction(ctx, del_fn)) return;
    const k_js = newJsStr(ctx, key);
    const res = callJsOneArg(ctx, del_fn, map_val, k_js);
    JS_FreeValue(ctx, k_js);
    if (jsIsException(res)) clearPendingException(ctx) else JS_FreeValue(ctx, res);
}

pub fn containsAsciiIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    const limit = hay.len - needle.len;
    const first = toLowerChar(needle[0]);
    let i: usize = 0;
    while (i <= limit) : (i += 1) {
        if (toLowerChar(hay[i]) == first) {
            let j: usize = 1;
            while (j < needle.len && toLowerChar(hay[i + j]) == toLowerChar(needle[j])) : (j += 1) {}
            if (j == needle.len) return true;
        }
    }
    return false;
}
