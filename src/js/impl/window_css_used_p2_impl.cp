// src/js/impl/window_css_used_p2_impl.cp
// Pure CP implementation of _applyUsedValuesToComputedMapImpl Part 2 (lines 7250-9754 of window.js).
// Exported bridge: registerWindowCssUsedP2(ctx: *JSContext, global: JSValue)
// Mounts: __capsurf_win_applyUsedValuesPart2(element, computedMap, normalizedPseudo, stateObj)

import {
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_DupValue,
    JS_FreeValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_NewObject,
    JS_NewArray,
    JS_Call,
    JS_GetException,
    JS_IsArray,
    JS_IsFunction,
    JS_ToInt32,
    JS_ToFloat64,
    JS_ToBool,
    jsUndefined,
    jsNull,
    jsBool,
    jsInt,
    jsFloat,
    jsIsException,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";

// =========================================================================
// 1. Context & Basic ASCII / String / Math Helpers
// =========================================================================

const P2Ctx = struct {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    element: JSValue,
    cmap: JSValue,
    pseudo: []const u8,
    state_obj: JSValue,
    font_size: f64,
    ch_unit: f64,
    ex_unit: f64,
    el_color: []const u8,
};

fn p2ClearEx(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn p2IsNullOrUndef(val: JSValue): bool {
    return val.tag == JS_TAG_NULL || val.tag == JS_TAG_UNDEFINED;
}

fn p2IsValidObj(val: JSValue): bool {
    return val.tag == JS_TAG_OBJECT;
}

fn p2IsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn p2Trim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn p2IsAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn p2IsDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn p2IsIdentChar(c: u8): bool {
    return p2IsAlpha(c) || p2IsDigit(c) || c == '_' || c == '-';
}

fn p2ToLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn p2ToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = alloc.alloc(u8, s.len) catch return s;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = p2ToLowerAscii(s[i]);
    }
    return out;
}

fn p2EqlIC(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (p2ToLowerAscii(a[i]) != p2ToLowerAscii(b[i])) return false;
    }
    return true;
}

fn p2StartsWith(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.mem.eql(u8, s[0..prefix.len], prefix);
}

fn p2StartsWithIC(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return p2EqlIC(s[0..prefix.len], prefix);
}

fn p2EndsWith(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.mem.eql(u8, s[s.len - suffix.len .. s.len], suffix);
}

fn p2EndsWithIC(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return p2EqlIC(s[s.len - suffix.len .. s.len], suffix);
}

fn p2IndexOfIC(haystack: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (haystack.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= haystack.len) : (i += 1) {
        if (p2EqlIC(haystack[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn p2IndexOfChar(haystack: []const u8, ch: u8): usize? {
    return std.mem.indexOfScalar(u8, haystack, ch);
}

fn p2JoinSlices(alloc: std.mem.Allocator, items: []const []const u8, sep: []const u8): []const u8 {
    if (items.len == 0) return "";
    let total: usize = 0;
    let i: usize = 0;
    while (i < items.len) : (i += 1) {
        total += items[i].len;
        if (i + 1 < items.len) total += sep.len;
    }
    let out = alloc.alloc(u8, total) catch return "";
    let pos: usize = 0;
    i = 0;
    while (i < items.len) : (i += 1) {
        if (items[i].len > 0) {
            unsafe { @memcpy(out[pos .. pos + items[i].len], items[i]); }
            pos += items[i].len;
        }
        if (i + 1 < items.len && sep.len > 0) {
            unsafe { @memcpy(out[pos .. pos + sep.len], sep); }
            pos += sep.len;
        }
    }
    return out;
}

fn p2Concat2(alloc: std.mem.Allocator, a: []const u8, b: []const u8): []const u8 {
    let out = alloc.alloc(u8, a.len + b.len) catch return a;
    if (a.len > 0) unsafe { @memcpy(out[0..a.len], a); }
    if (b.len > 0) unsafe { @memcpy(out[a.len .. a.len + b.len], b); }
    return out;
}

fn p2Concat3(alloc: std.mem.Allocator, a: []const u8, b: []const u8, c: []const u8): []const u8 {
    let out = alloc.alloc(u8, a.len + b.len + c.len) catch return a;
    let pos: usize = 0;
    if (a.len > 0) { unsafe { @memcpy(out[pos .. pos + a.len], a); } pos += a.len; }
    if (b.len > 0) { unsafe { @memcpy(out[pos .. pos + b.len], b); } pos += b.len; }
    if (c.len > 0) { unsafe { @memcpy(out[pos .. pos + c.len], c); } }
    return out;
}

fn p2FmtNum6(alloc: std.mem.Allocator, val: f64): []const u8 {
    if (!std.math.isFinite(val)) return "0";
    let rounded = @round(val * 1000000.0) / 1000000.0;
    if (rounded == 0.0) rounded = 0.0;
    const raw = std.fmt.allocPrint(alloc, "{d:.6}", .{ rounded }) catch return "0";
    if (p2IndexOfChar(raw, '.') != null) {
        let end = raw.len;
        while (end > 0 && raw[end - 1] == '0') {
            end -= 1;
        }
        if (end > 0 && raw[end - 1] == '.') {
            end -= 1;
        }
        const trimmed = raw[0..end];
        if (std.mem.eql(u8, trimmed, "-0")) return "0";
        return trimmed;
    }
    if (std.mem.eql(u8, raw, "-0")) return "0";
    return raw;
}

fn p2FmtInt(alloc: std.mem.Allocator, val: i64): []const u8 {
    return std.fmt.allocPrint(alloc, "{d}", .{ val }) catch "0";
}

fn p2ParseF64(s: []const u8): f64? {
    const t = p2Trim(s);
    if (t.len == 0) return null;
    return std.fmt.parseFloat(f64, t) catch null;
}

fn p2ParseI64(s: []const u8): i64? {
    const t = p2Trim(s);
    if (t.len == 0) return null;
    return std.fmt.parseInt(i64, t, 10) catch null;
}

fn p2IsSimpleNumber(s: []const u8): bool {
    const t = p2Trim(s);
    if (t.len == 0) return false;
    return p2ParseF64(t) != null;
}

fn p2IsZeroLiteral(s: []const u8): bool {
    const t = p2Trim(s);
    return std.mem.eql(u8, t, "0") || std.mem.eql(u8, t, "+0") || std.mem.eql(u8, t, "-0") || std.mem.eql(u8, t, "0.0") || std.mem.eql(u8, t, "+0.0") || std.mem.eql(u8, t, "-0.0");
}

fn p2IsNegPx(s: []const u8): bool {
    if (s.len < 4 || s[0] != '-' || !p2EndsWith(s, "px")) return false;
    return p2ParseF64(s[0 .. s.len - 2]) != null;
}

fn p2IsNegPct(s: []const u8): bool {
    if (s.len < 3 || s[0] != '-' || !p2EndsWith(s, "%")) return false;
    return p2ParseF64(s[0 .. s.len - 1]) != null;
}

fn p2IsMathFuncStart(s: []const u8): bool {
    const funcs: [21][]const u8 = [
        "calc(", "min(", "max(", "clamp(", "sin(", "cos(", "tan(",
        "atan(", "asin(", "acos(", "atan2(", "pow(", "sqrt(", "hypot(",
        "log(", "exp(", "abs(", "sign(", "round(", "mod(", "rem(",
    ];
    let i: usize = 0;
    while (i < funcs.len) : (i += 1) {
        if (p2StartsWithIC(s, funcs[i])) return true;
    }
    return false;
}

fn p2IsCalcMinMaxClamp(s: []const u8): bool {
    return p2StartsWithIC(s, "calc(") || p2StartsWithIC(s, "min(") || p2StartsWithIC(s, "max(") || p2StartsWithIC(s, "clamp(");
}

// =========================================================================
// 2. Simple Recursive Descent Math Evaluator (for pure arithmetic & min/max)
// =========================================================================

const P2MathParser = struct {
    src: []const u8,
    pos: usize,
};

fn p2MathSkipWs(p: *P2MathParser) {
    while (p.pos < p.src.len && p2IsWs(p.src[p.pos])) {
        p.pos += 1;
    }
}

fn p2MathParseExpr(p: *P2MathParser): f64? {
    let left = p2MathParseTerm(p) ?? return null;
    while (true) {
        p2MathSkipWs(p);
        if (p.pos >= p.src.len) break;
        const ch = p.src[p.pos];
        if (ch == '+') {
            p.pos += 1;
            const right = p2MathParseTerm(p) ?? return null;
            left += right;
        } else if (ch == '-') {
            p.pos += 1;
            const right = p2MathParseTerm(p) ?? return null;
            left -= right;
        } else {
            break;
        }
    }
    return left;
}

fn p2MathParseTerm(p: *P2MathParser): f64? {
    let left = p2MathParseUnary(p) ?? return null;
    while (true) {
        p2MathSkipWs(p);
        if (p.pos >= p.src.len) break;
        const ch = p.src[p.pos];
        if (ch == '*') {
            p.pos += 1;
            const right = p2MathParseUnary(p) ?? return null;
            left *= right;
        } else if (ch == '/') {
            p.pos += 1;
            const right = p2MathParseUnary(p) ?? return null;
            if (right == 0.0) return null;
            left /= right;
        } else {
            break;
        }
    }
    return left;
}

fn p2MathParseUnary(p: *P2MathParser): f64? {
    p2MathSkipWs(p);
    if (p.pos < p.src.len) {
        if (p.src[p.pos] == '+') {
            p.pos += 1;
            return p2MathParseUnary(p);
        }
        if (p.src[p.pos] == '-') {
            p.pos += 1;
            const v = p2MathParseUnary(p) ?? return null;
            return -v;
        }
    }
    return p2MathParsePrimary(p);
}

fn p2MathParsePrimary(p: *P2MathParser): f64? {
    p2MathSkipWs(p);
    if (p.pos >= p.src.len) return null;
    if (p.src[p.pos] == '(') {
        p.pos += 1;
        const v = p2MathParseExpr(p) ?? return null;
        p2MathSkipWs(p);
        if (p.pos < p.src.len && p.src[p.pos] == ')') p.pos += 1;
        return v;
    }
    if (p2StartsWithIC(p.src[p.pos..], "min(") || p2StartsWithIC(p.src[p.pos..], "max(")) {
        const is_min = p2ToLowerAscii(p.src[p.pos + 1]) == 'i';
        p.pos += 4;
        let acc = p2MathParseExpr(p) ?? return null;
        while (true) {
            p2MathSkipWs(p);
            if (p.pos < p.src.len && p.src[p.pos] == ',') {
                p.pos += 1;
                const nxt = p2MathParseExpr(p) ?? return null;
                if (is_min) { if (nxt < acc) acc = nxt; } else { if (nxt > acc) acc = nxt; }
            } else {
                break;
            }
        }
        p2MathSkipWs(p);
        if (p.pos < p.src.len && p.src[p.pos] == ')') p.pos += 1;
        return acc;
    }
    const start = p.pos;
    while (p.pos < p.src.len) {
        const c = p.src[p.pos];
        if (p2IsDigit(c) || c == '.') {
            p.pos += 1;
        } else if ((c == 'e' || c == 'E') && p.pos > start) {
            p.pos += 1;
            if (p.pos < p.src.len && (p.src[p.pos] == '+' || p.src[p.pos] == '-')) p.pos += 1;
        } else {
            break;
        }
    }
    if (p.pos == start) return null;
    const num = p2ParseF64(p.src[start..p.pos]) ?? return null;
    return num;
}

fn p2EvalSimpleMath(expr: []const u8): f64? {
    let parser = P2MathParser{ src: expr, pos: 0 };
    const v = p2MathParseExpr(&parser) ?? return null;
    p2MathSkipWs(&parser);
    if (parser.pos != parser.src.len) return null;
    if (!std.math.isFinite(v)) return null;
    return v;
}

// =========================================================================
// 3. Top-level CSS Tokenizers & Splitters
// =========================================================================

fn p2SplitTopLevelWs(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let i: usize = 0;
    let d: i32 = 0;
    let q: u8 = 0;
    let tok_start: usize = 0;
    let in_tok = false;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (q != 0) {
            if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
            if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            if (!in_tok) { tok_start = i; in_tok = true; }
            q = ch;
            continue;
        }
        if (ch == '(') {
            if (!in_tok) { tok_start = i; in_tok = true; }
            d += 1;
            continue;
        }
        if (ch == ')' && d > 0) {
            d -= 1;
            continue;
        }
        if (d == 0 && p2IsWs(ch)) {
            if (in_tok) {
                list.append(alloc, s[tok_start..i]) catch {};
                in_tok = false;
            }
        } else if (!in_tok) {
            tok_start = i;
            in_tok = true;
        }
    }
    if (in_tok) list.append(alloc, s[tok_start..s.len]) catch {};
    return list.items;
}

fn p2SplitTopLevelComma(alloc: std.mem.Allocator, s: []const u8, keep_empty: bool): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let i: usize = 0;
    let d: i32 = 0;
    let q: u8 = 0;
    let seg_start: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (q != 0) {
            if (ch == '\\' && i + 1 < s.len) { i += 1; continue; }
            if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') { q = ch; continue; }
        if (ch == '(') { d += 1; continue; }
        if (ch == ')' && d > 0) { d -= 1; continue; }
        if (ch == ',' && d == 0) {
            const seg = p2Trim(s[seg_start..i]);
            if (keep_empty || seg.len > 0) list.append(alloc, seg) catch {};
            seg_start = i + 1;
        }
    }
    const tail = p2Trim(s[seg_start..s.len]);
    if (keep_empty || tail.len > 0 || (keep_empty && list.items.len > 0)) {
        list.append(alloc, tail) catch {};
    }
    return list.items;
}

fn p2SplitGridWs(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let i: usize = 0;
    let p: i32 = 0;
    let b: i32 = 0;
    let tok_start: usize = 0;
    let in_tok = false;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '(') { if (!in_tok) { tok_start = i; in_tok = true; } p += 1; }
        else if (ch == ')' && p > 0) { p -= 1; }
        else if (ch == '[' && p == 0) { if (!in_tok) { tok_start = i; in_tok = true; } b += 1; }
        else if (ch == ']' && p == 0 && b > 0) { b -= 1; }
        if (p == 0 && b == 0 && p2IsWs(ch)) {
            if (in_tok) { list.append(alloc, s[tok_start..i]) catch {}; in_tok = false; }
        } else if (!in_tok) {
            tok_start = i;
            in_tok = true;
        }
    }
    if (in_tok) list.append(alloc, s[tok_start..s.len]) catch {};
    return list.items;
}

fn p2SplitGridComma(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let list: std.ArrayListUnmanaged([]const u8) = .empty;
    let i: usize = 0;
    let pd: i32 = 0;
    let bd: i32 = 0;
    let seg_start: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '(') pd += 1;
        else if (ch == ')' && pd > 0) pd -= 1;
        else if (ch == '[' && pd == 0) bd += 1;
        else if (ch == ']' && pd == 0 && bd > 0) bd -= 1;
        if (pd == 0 && bd == 0 && ch == ',') {
            list.append(alloc, p2Trim(s[seg_start..i])) catch {};
            seg_start = i + 1;
        }
    }
    const tail = p2Trim(s[seg_start..s.len]);
    if (tail.len > 0 || list.items.len > 0) list.append(alloc, tail) catch {};
    return list.items;
}

// =========================================================================
// 4. JS Interop & Bridge Helpers
// =========================================================================

fn p2JsToStr(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): []const u8 {
    if (p2IsNullOrUndef(val)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return "";
    defer JS_FreeCString(ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return alloc.dupe(u8, slice) catch "";
}

fn p2JsToF64Opt(ctx: *JSContext, val: JSValue): f64? {
    if (p2IsNullOrUndef(val)) return null;
    if (val.tag != JS_TAG_INT && val.tag != JS_TAG_FLOAT64) return null;
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, val) != 0) {
        p2ClearEx(ctx);
        return null;
    }
    if (!std.math.isFinite(out)) return null;
    return out;
}

fn p2GetPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    if (!p2IsValidObj(obj)) return jsUndefined();
    const val = JS_GetPropertyStr(ctx, obj, name);
    if (jsIsException(val)) {
        p2ClearEx(ctx);
        return jsUndefined();
    }
    return val;
}

fn p2CallGlobalHelper(ctx: *JSContext, global_obj: JSValue, primary: [*c]const u8, fallback: [*c]const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    let fn_val = p2GetPropStr(ctx, global_obj, primary);
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        fn_val = p2GetPropStr(ctx, global_obj, fallback);
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const call_res = JS_Call(ctx, fn_val, global_obj, argc, argv);
    if (jsIsException(call_res)) {
        p2ClearEx(ctx);
        return jsUndefined();
    }
    return call_res;
}

fn p2CallStateFn(p: P2Ctx, state_name: [*c]const u8, global_primary: [*c]const u8, global_fallback: [*c]const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    if (p2IsValidObj(p.state_obj)) {
        const sfn = p2GetPropStr(p.ctx, p.state_obj, state_name);
        if (JS_IsFunction(p.ctx, sfn)) {
            defer JS_FreeValue(p.ctx, sfn);
            const state_res = JS_Call(p.ctx, sfn, p.state_obj, argc, argv);
            if (jsIsException(state_res)) {
                p2ClearEx(p.ctx);
                return jsUndefined();
            }
            return state_res;
        }
        JS_FreeValue(p.ctx, sfn);
    }
    return p2CallGlobalHelper(p.ctx, p.global_obj, global_primary, global_fallback, argc, argv);
}

fn p2MapHas(p: P2Ctx, map_obj: JSValue, key: []const u8): bool {
    if (!p2IsValidObj(map_obj)) return false;
    const has_fn = p2GetPropStr(p.ctx, map_obj, "has");
    defer JS_FreeValue(p.ctx, has_fn);
    if (!JS_IsFunction(p.ctx, has_fn)) return false;
    const j_k = jsNewString(p.ctx, key);
    defer JS_FreeValue(p.ctx, j_k);
    let args: [1]JSValue = [j_k];
    const res = JS_Call(p.ctx, has_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) { p2ClearEx(p.ctx); return false; }
    defer JS_FreeValue(p.ctx, res);
    return JS_ToBool(p.ctx, res) > 0;
}

fn p2MapGet(p: P2Ctx, map_obj: JSValue, key: []const u8): []const u8 {
    if (!p2IsValidObj(map_obj)) return "";
    const get_fn = p2GetPropStr(p.ctx, map_obj, "get");
    defer JS_FreeValue(p.ctx, get_fn);
    if (!JS_IsFunction(p.ctx, get_fn)) return "";
    const j_k = jsNewString(p.ctx, key);
    defer JS_FreeValue(p.ctx, j_k);
    let args: [1]JSValue = [j_k];
    const res = JS_Call(p.ctx, get_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) { p2ClearEx(p.ctx); return ""; }
    defer JS_FreeValue(p.ctx, res);
    if (p2IsNullOrUndef(res)) return "";
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(p.ctx, &s_len, res, 0);
    if (s_ptr == null) return "";
    defer JS_FreeCString(p.ctx, s_ptr);
    const s_slice = unsafe { s_ptr.?[0..s_len] };
    return p.alloc.dupe(u8, s_slice) catch "";
}

fn p2MapSet(p: P2Ctx, map_obj: JSValue, key: []const u8, val: []const u8) {
    if (!p2IsValidObj(map_obj)) return;
    const set_fn = p2GetPropStr(p.ctx, map_obj, "set");
    defer JS_FreeValue(p.ctx, set_fn);
    if (!JS_IsFunction(p.ctx, set_fn)) return;
    const j_k = jsNewString(p.ctx, key);
    const j_v = jsNewString(p.ctx, val);
    defer JS_FreeValue(p.ctx, j_k);
    defer JS_FreeValue(p.ctx, j_v);
    let args: [2]JSValue = [j_k, j_v];
    const res = JS_Call(p.ctx, set_fn, map_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) { p2ClearEx(p.ctx); return; }
    JS_FreeValue(p.ctx, res);
}

fn p2MapDelete(p: P2Ctx, map_obj: JSValue, key: []const u8) {
    if (!p2IsValidObj(map_obj)) return;
    const del_fn = p2GetPropStr(p.ctx, map_obj, "delete");
    defer JS_FreeValue(p.ctx, del_fn);
    if (!JS_IsFunction(p.ctx, del_fn)) return;
    const j_k = jsNewString(p.ctx, key);
    defer JS_FreeValue(p.ctx, j_k);
    let args: [1]JSValue = [j_k];
    const res = JS_Call(p.ctx, del_fn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) { p2ClearEx(p.ctx); return; }
    JS_FreeValue(p.ctx, res);
}

fn p2ContainsRlhUnit(expr: []const u8): bool {
    if (expr.len < 4) return false;
    let i: usize = 0;
    while (i + 3 <= expr.len) : (i += 1) {
        if (p2EqlIC(expr[i .. i + 3], "rlh")) {
            const prev_ok = i > 0 && (p2IsDigit(expr[i - 1]) || expr[i - 1] == '.');
            const next_ok = (i + 3 == expr.len) || (!p2IsAlpha(expr[i + 3]) && !p2IsDigit(expr[i + 3]) && expr[i + 3] != '_' && expr[i + 3] != '-');
            if (prev_ok && next_ok) return true;
        }
    }
    return false;
}

fn p2GetRootLineHeightPx(p: P2Ctx, fallback_fs: f64): f64 {
    const doc = JS_GetPropertyStr(p.ctx, p.element, "ownerDocument");
    defer JS_FreeValue(p.ctx, doc);
    const doc_el = if (p2IsValidObj(doc)) JS_GetPropertyStr(p.ctx, doc, "documentElement") else jsNull();
    defer JS_FreeValue(p.ctx, doc_el);
    let lh_raw: []const u8 = "";
    let root_fs = fallback_fs;
    if (p2IsValidObj(doc_el) && p2SameJs(doc_el, p.element)) {
        lh_raw = p2Trim(p2MapGet(p, p.cmap, "line-height"));
        const rfs_raw = p2Trim(p2MapGet(p, p.cmap, "font-size"));
        if (rfs_raw.len > 0) {
            if (pr := p2ParseNumWithUnitAt(rfs_raw, 0)) {
                if (pr.end == rfs_raw.len && p2EqlIC(pr.unit, "px") && pr.num > 0.0) root_fs = pr.num;
            }
        }
    } else if (p2IsValidObj(doc_el)) {
        const rmap = p2CollectRawComputedMapReadonly(p, doc_el, "");
        defer JS_FreeValue(p.ctx, rmap);
        if (p2IsValidObj(rmap)) {
            lh_raw = p2Trim(p2MapGet(p, rmap, "line-height"));
            const rfs_raw = p2Trim(p2MapGet(p, rmap, "font-size"));
            if (rfs_raw.len > 0) {
                if (pr := p2ParseNumWithUnitAt(rfs_raw, 0)) {
                    if (pr.end == rfs_raw.len && p2EqlIC(pr.unit, "px") && pr.num > 0.0) root_fs = pr.num;
                }
            }
        }
    }
    if (lh_raw.len > 0 && !p2EqlIC(lh_raw, "normal")) {
        if (pr := p2ParseNumWithUnitAt(lh_raw, 0)) {
            if (pr.end == lh_raw.len) {
                if (p2EqlIC(pr.unit, "px")) return pr.num;
                if (pr.unit.len == 0) return pr.num * root_fs;
                if (std.mem.eql(u8, pr.unit, "%")) return (pr.num / 100.0) * root_fs;
                if (p2EqlIC(pr.unit, "em") || p2EqlIC(pr.unit, "rem")) return pr.num * root_fs;
            }
        }
    }
    return @round(root_fs * (17.0 / 16.0)) + @round(root_fs * (5.0 / 16.0));
}

fn p2ReplaceRlhUnits(p: P2Ctx, expr: []const u8, root_lh: f64): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let changed = false;
    let i: usize = 0;
    while (i < expr.len) {
        const ch = expr[i];
        const prev_ok = (i == 0) || (!p2IsAlpha(expr[i - 1]) && !p2IsDigit(expr[i - 1]) && expr[i - 1] != '.' && expr[i - 1] != '_');
        if (prev_ok && (p2IsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            if (pr := p2ParseNumWithUnitAt(expr, i)) {
                if (p2EqlIC(pr.unit, "rlh")) {
                    const px_s = std.fmt.allocPrint(p.alloc, "{s}px", .{p2FmtNum6(p.alloc, pr.num * root_lh)}) catch "";
                    if (px_s.len > 0) {
                        out.appendSlice(p.alloc, px_s) catch return expr;
                        changed = true;
                        i = pr.end;
                        continue;
                    }
                }
            }
        }
        out.append(p.alloc, ch) catch return expr;
        i += 1;
    }
    return if (changed) out.items else expr;
}

fn p2EvalCssLengthExpr(p: P2Ctx, expr: []const u8, pct_base: f64?, font_size: f64): f64? {
    let eval_expr = expr;
    if (p2ContainsRlhUnit(eval_expr)) {
        const rlh = p2GetRootLineHeightPx(p, font_size);
        eval_expr = p2ReplaceRlhUnits(p, eval_expr, rlh);
    }
    const j_expr = jsNewString(p.ctx, eval_expr);
    const j_pct = if (pb := pct_base) jsFloat(pb) else jsNull();
    const j_fs = jsFloat(font_size);
    defer JS_FreeValue(p.ctx, j_expr);
    defer JS_FreeValue(p.ctx, j_pct);
    defer JS_FreeValue(p.ctx, j_fs);
    let args: [3]JSValue = [j_expr, j_pct, j_fs];
    const res = p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 3, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, res);
    return p2JsToF64Opt(p.ctx, res);
}

fn p2FormatCssPx(p: P2Ctx, px: f64): []const u8 {
    let args: [1]JSValue = [jsFloat(px)];
    const res = p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_win_formatCssPx", "formatCssPx", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, res);
    if (!p2IsNullOrUndef(res)) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(p.ctx, &s_len, res, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(p.ctx, s_ptr);
            if (s_len > 0) return p.alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch "";
        }
    }
    return p2Concat2(p.alloc, p2FmtNum6(p.alloc, px), "px");
}

fn p2EvalCssMathGlobal(p: P2Ctx, expr: []const u8): f64? {
    const j_expr = jsNewString(p.ctx, expr);
    defer JS_FreeValue(p.ctx, j_expr);
    let args: [1]JSValue = [j_expr];
    const res = p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_eval_css_math", "__capsurf_eval_css_math", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, res);
    return p2JsToF64Opt(p.ctx, res);
}

fn p2SameJs(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn p2GetParentEl(ctx: *JSContext, el: JSValue): JSValue {
    if (!p2IsValidObj(el)) return jsNull();
    const p1 = JS_GetPropertyStr(ctx, el, "parentElement");
    if (!p2IsNullOrUndef(p1)) return p1;
    JS_FreeValue(ctx, p1);
    return JS_GetPropertyStr(ctx, el, "parentNode");
}

fn p2ParseNumWithUnitAt(s: []const u8, start: usize): (struct { num: f64, unit: []const u8, end: usize })? {
    let i = start;
    if (i >= s.len) return null;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digit = false;
    while (i < s.len && p2IsDigit(s[i])) : (i += 1) {
        has_digit = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && p2IsDigit(s[i])) : (i += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return null;
    const num = p2ParseF64(s[start..i]) ?? return null;
    const unit_start = i;
    while (i < s.len && (p2IsAlpha(s[i]) || s[i] == '%')) : (i += 1) {}
    return .{ num: num, unit: s[unit_start..i], end: i };
}

fn p2GetComputedPropNative(p: P2Ctx, el: JSValue, prop: []const u8): []const u8 {
    if (!p2IsValidObj(el)) return "";
    const nid_v = JS_GetPropertyStr(p.ctx, el, "_nid");
    defer JS_FreeValue(p.ctx, nid_v);
    let nid: i32 = 0;
    if (JS_ToInt32(p.ctx, &nid, nid_v) != 0 || nid <= 0) return "";
    const f = JS_GetPropertyStr(p.ctx, p.global_obj, "__capsurf_get_computed_prop");
    defer JS_FreeValue(p.ctx, f);
    if (!JS_IsFunction(p.ctx, f)) return "";
    const j_p = jsNewString(p.ctx, prop);
    defer JS_FreeValue(p.ctx, j_p);
    let args: [2]JSValue = [jsInt(nid), j_p];
    const js_ret = JS_Call(p.ctx, f, p.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(js_ret)) {
        p2ClearEx(p.ctx);
        return "";
    }
    defer JS_FreeValue(p.ctx, js_ret);
    if (p2IsNullOrUndef(js_ret)) return "";
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(p.ctx, &s_len, js_ret, 0);
    if (s_ptr == null) {
        p2ClearEx(p.ctx);
        return "";
    }
    defer JS_FreeCString(p.ctx, s_ptr);
    const s_slice = unsafe { s_ptr.?[0..s_len] };
    return p.alloc.dupe(u8, s_slice) catch "";
}

fn p2ResolveContainerW(p: P2Ctx, el: JSValue): f64 {
    let cur = p2GetParentEl(p.ctx, el);
    while (p2IsValidObj(cur)) {
        const p_map = p2CollectRawComputedMapReadonly(p, cur, "");
        defer JS_FreeValue(p.ctx, p_map);
        let ct = p2MapGet(p, p_map, "container-type");
        if (ct.len == 0) {
            ct = p2GetComputedPropNative(p, cur, "container-type");
        }
        const ct_low = p2ToLowerAlloc(p.alloc, ct);
        if (std.mem.indexOf(u8, ct_low, "inline-size") != null || std.mem.eql(u8, ct_low, "size")) {
            const wt = p2Trim(p2MapGet(p, p_map, "width"));
            if (p2EndsWithIC(wt, "px")) {
                if (v := p2ParseF64(wt[0 .. wt.len - 2])) {
                    JS_FreeValue(p.ctx, cur);
                    return v;
                }
            }
        }
        const next = p2GetParentEl(p.ctx, cur);
        JS_FreeValue(p.ctx, cur);
        cur = next;
    }
    JS_FreeValue(p.ctx, cur);
    return 800.0;
}

fn p2GetRootFontSize(p: P2Ctx, el: JSValue, fallback_fs: f64): f64 {
    const doc = p2GetPropStr(p.ctx, el, "ownerDocument");
    defer JS_FreeValue(p.ctx, doc);
    if (!p2IsValidObj(doc)) return fallback_fs;
    const root_el = p2GetPropStr(p.ctx, doc, "documentElement");
    defer JS_FreeValue(p.ctx, root_el);
    if (!p2IsValidObj(root_el) || p2SameJs(root_el, el)) return fallback_fs;
    const gcs = JS_GetPropertyStr(p.ctx, p.global_obj, "getComputedStyle");
    defer JS_FreeValue(p.ctx, gcs);
    if (!JS_IsFunction(p.ctx, gcs)) return fallback_fs;
    let args: [1]JSValue = [root_el];
    const cs = JS_Call(p.ctx, gcs, p.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(cs)) {
        p2ClearEx(p.ctx);
        return fallback_fs;
    }
    defer JS_FreeValue(p.ctx, cs);
    const fs_v = JS_GetPropertyStr(p.ctx, cs, "fontSize");
    defer JS_FreeValue(p.ctx, fs_v);
    const fs_str = p2JsToStr(p.ctx, p.alloc, fs_v);
    if (fs_str.len == 0) return fallback_fs;
    if (nu := p2ParseNumWithUnitAt(p2Trim(fs_str), 0)) {
        if (nu.num > 0.0) return nu.num;
    }
    return fallback_fs;
}

fn p2ReplaceSignUnitTokens(alloc: std.mem.Allocator, inner: []const u8, cw: f64, fs: f64, root_fs: f64): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < inner.len) {
        const ch = inner[i];
        const prev_ok = (i == 0) || (!p2IsAlpha(inner[i - 1]) && !p2IsDigit(inner[i - 1]) && inner[i - 1] != '.');
        if (prev_ok && (p2IsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            if (nu := p2ParseNumWithUnitAt(inner, i)) {
                if (nu.unit.len > 0) {
                    let mult: f64? = null;
                    if (p2EqlIC(nu.unit, "cqw") || p2EqlIC(nu.unit, "cqi")) mult = cw / 100.0
                    else if (p2EqlIC(nu.unit, "px")) mult = 1.0
                    else if (p2EqlIC(nu.unit, "rem")) mult = root_fs
                    else if (p2EqlIC(nu.unit, "em")) mult = fs
                    else if (p2EqlIC(nu.unit, "cm")) mult = 96.0 / 2.54
                    else if (p2EqlIC(nu.unit, "mm")) mult = 96.0 / 25.4
                    else if (p2EqlIC(nu.unit, "q")) mult = 96.0 / 101.6
                    else if (p2EqlIC(nu.unit, "in")) mult = 96.0
                    else if (p2EqlIC(nu.unit, "pt")) mult = 96.0 / 72.0
                    else if (p2EqlIC(nu.unit, "pc")) mult = 16.0
                    else if (p2EqlIC(nu.unit, "deg")) mult = 1.0
                    else if (p2EqlIC(nu.unit, "rad")) mult = 180.0 / std.math.pi
                    else if (p2EqlIC(nu.unit, "grad")) mult = 0.9
                    else if (p2EqlIC(nu.unit, "turn")) mult = 360.0;
                    if (m := mult) {
                        const val_s = std.fmt.allocPrint(alloc, "{d}", .{nu.num * m}) catch "0";
                        out.appendSlice(alloc, val_s) catch return inner;
                        i = nu.end;
                        continue;
                    }
                }
            }
        }
        out.append(alloc, ch) catch return inner;
        i += 1;
    }
    return out.items;
}

fn p2EvalProgressCalls(p: P2Ctx, raw_expr: []const u8): []const u8 {
    if (p2IndexOfIC(raw_expr, "progress(") == null) return raw_expr;
    const cw = p2ResolveContainerW(p, p.element);
    let fs: f64 = if (p.font_size > 0.0) p.font_size else 16.0;
    if (fs_nu := p2ParseNumberAndUnit(p2MapGet(p, p.cmap, "font-size"))) {
        if (fs_nu.num > 0.0) fs = fs_nu.num;
    }
    const root_fs = p2GetRootFontSize(p, p.element, fs);
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < raw_expr.len) {
        if (p2StartsWithIC(raw_expr[i..], "progress(") && (i == 0 || !p2IsIdentChar(raw_expr[i - 1]))) {
            let j = i + 9;
            let depth: i32 = 1;
            while (j < raw_expr.len && depth > 0) : (j += 1) {
                if (raw_expr[j] == '(') depth += 1 else if (raw_expr[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const args = p2SplitTopLevelComma(p.alloc, raw_expr[i + 9 .. j - 1], true);
                if (args.len == 3) {
                    let arg0 = p2Trim(args[0]);
                    let no_clamp = false;
                    if (p2StartsWithIC(arg0, "no-clamp") && arg0.len > 8 && p2IsWs(arg0[8])) {
                        no_clamp = true;
                        arg0 = p2Trim(arg0[8..]);
                    }
                    const a0 = p2ReplaceSignUnitTokens(p.alloc, p2EvalProgressCalls(p, arg0), cw, fs, root_fs);
                    const a1 = p2ReplaceSignUnitTokens(p.alloc, p2EvalProgressCalls(p, p2Trim(args[1])), cw, fs, root_fs);
                    const a2 = p2ReplaceSignUnitTokens(p.alloc, p2EvalProgressCalls(p, p2Trim(args[2])), cw, fs, root_fs);
                    if (val := p2EvalSimpleMath(a0)) {
                        if (st := p2EvalSimpleMath(a1)) {
                            if (en := p2EvalSimpleMath(a2)) {
                                if (en == st) {
                                    const s_eq: []const u8 = if (!no_clamp) "0" else if (val > st) "infinity" else if (val < st) "-infinity" else "0";
                                    out.appendSlice(p.alloc, s_eq) catch return raw_expr;
                                } else {
                                    let r = (val - st) / (en - st);
                                    if (!no_clamp) {
                                        if (r < 0.0) r = 0.0;
                                        if (r > 1.0) r = 1.0;
                                    }
                                    out.appendSlice(p.alloc, p2FmtNum6(p.alloc, r)) catch return raw_expr;
                                }
                                i = j;
                                continue;
                            }
                        }
                    }
                }
            }
        }
        out.append(p.alloc, raw_expr[i]) catch return raw_expr;
        i += 1;
    }
    return out.items;
}

fn p2EvalSignCalls(p: P2Ctx, expr_in: []const u8): []const u8 {
    let expr = p2EvalProgressCalls(p, expr_in);
    if (p2IndexOfIC(expr, "sign(") == null) return expr;
    const cw = p2ResolveContainerW(p, p.element);
    let fs: f64 = if (p.font_size > 0.0) p.font_size else 16.0;
    if (fs_nu := p2ParseNumberAndUnit(p2MapGet(p, p.cmap, "font-size"))) {
        if (fs_nu.num > 0.0) fs = fs_nu.num;
    }
    const root_fs = p2GetRootFontSize(p, p.element, fs);

    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < expr.len) {
        if (p2StartsWithIC(expr[i..], "sign(") && (i == 0 || !p2IsIdentChar(expr[i - 1]))) {
            let j = i + 5;
            let depth: i32 = 1;
            while (j < expr.len && depth > 0) : (j += 1) {
                if (expr[j] == '(') depth += 1 else if (expr[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const inner = expr[i + 5 .. j - 1];
                const rep = p2ReplaceSignUnitTokens(p.alloc, inner, cw, fs, root_fs);
                if (v := p2EvalSimpleMath(rep)) {
                    const sign_s: []const u8 = if (v > 0.0) "1" else if (v < 0.0) "-1" else if (std.math.signbit(v)) "-0" else "0";
                    out.appendSlice(p.alloc, sign_s) catch return expr;
                    i = j;
                    continue;
                }
            }
        }
        out.append(p.alloc, expr[i]) catch return expr;
        i += 1;
    }
    return out.items;
}

fn p2IsDarkColorScheme(p: P2Ctx): bool {
    if (p2IsValidObj(p.state_obj)) {
        const d_val = p2GetPropStr(p.ctx, p.state_obj, "isDarkColorScheme");
        const has_d = !p2IsNullOrUndef(d_val);
        const is_d = has_d && JS_ToBool(p.ctx, d_val) != 0;
        JS_FreeValue(p.ctx, d_val);
        if (has_d) return is_d;
    }
    const cs_raw = p2ToLowerAlloc(p.alloc, p2MapGet(p, p.cmap, "color-scheme"));
    return p2HasWordIC(cs_raw, "dark") && !p2HasWordIC(cs_raw, "light");
}

fn p2ExpandLightDarkAll(alloc: std.mem.Allocator, is_dark: bool, val: []const u8, depth_guard: u32): []const u8 {
    if (depth_guard >= 16) return val;
    const trimmed = p2Trim(val);
    if (p2IndexOfIC(trimmed, "light-dark(") == null) return val;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    let changed = false;
    while (i < trimmed.len) {
        if (i + 11 <= trimmed.len && p2StartsWithIC(trimmed[i..], "light-dark(") && (i == 0 || !p2IsIdentChar(trimmed[i - 1]))) {
            let j: usize = i + 11;
            let pdepth: i32 = 1;
            let split_idx: usize? = null;
            let comma_cnt: usize = 0;
            let close_idx: usize? = null;
            while (j < trimmed.len) : (j += 1) {
                const ch = trimmed[j];
                if (ch == '(') {
                    pdepth += 1;
                } else if (ch == ')') {
                    pdepth -= 1;
                    if (pdepth == 0) {
                        close_idx = j;
                        break;
                    }
                } else if (ch == ',' && pdepth == 1) {
                    if (comma_cnt == 0) split_idx = j;
                    comma_cnt += 1;
                }
            }
            if (cidx := close_idx) {
                if (sidx := split_idx) {
                    if (comma_cnt == 1) {
                        const light_arg = p2Trim(trimmed[i + 11 .. sidx]);
                        const dark_arg = p2Trim(trimmed[sidx + 1 .. cidx]);
                        const chosen = if (is_dark) dark_arg else light_arg;
                        const expanded = p2ExpandLightDarkAll(alloc, is_dark, chosen, depth_guard + 1);
                        out.appendSlice(alloc, expanded) catch return val;
                        changed = true;
                        i = cidx + 1;
                        continue;
                    }
                }
            }
        }
        out.append(alloc, trimmed[i]) catch return val;
        i += 1;
    }
    return if (changed) out.items else val;
}

fn p2ResolveSysColorForScheme(alloc: std.mem.Allocator, is_dark: bool, val: []const u8): []const u8 {
    const expanded = p2ExpandLightDarkAll(alloc, is_dark, val, 0);
    if (!is_dark) return expanded;
    const low = p2ToLowerAlloc(alloc, p2Trim(expanded));
    if (std.mem.eql(u8, low, "canvas")) return "rgb(18, 18, 18)";
    if (std.mem.eql(u8, low, "canvastext")) return "rgb(255, 255, 255)";
    if (std.mem.eql(u8, low, "buttontext")) return "rgb(255, 255, 255)";
    if (std.mem.eql(u8, low, "buttonface")) return "rgb(59, 59, 59)";
    if (std.mem.eql(u8, low, "field")) return "rgb(59, 59, 59)";
    if (std.mem.eql(u8, low, "fieldtext")) return "rgb(255, 255, 255)";
    if (std.mem.eql(u8, low, "marktext")) return "rgb(0, 0, 0)";
    return expanded;
}

fn p2IsCanonSrgbNone8(col: []const u8): bool {
    const t = p2Trim(col);
    if (t.len < 18 || !std.mem.startsWith(u8, t, "color(srgb ") || t[t.len - 1] != ')') return false;
    if (std.mem.indexOf(u8, t, "none") == null) return false;
    if (std.mem.indexOfScalar(u8, t, '%') != null) return false;
    if (std.mem.indexOf(u8, t, "calc(") != null || std.mem.indexOf(u8, t, "from ") != null ||
        std.mem.indexOf(u8, t, "var(") != null || std.mem.indexOf(u8, t, "currentcolor") != null) return false;
    let i: usize = 11;
    while (i < t.len - 1) : (i += 1) {
        if (t[i] == '.') {
            let j = i + 1;
            while (j < t.len - 1 && t[j] >= '0' && t[j] <= '9') : (j += 1) {}
            const frac_len = j - (i + 1);
            if ((frac_len == 7 || frac_len == 8) && t[j - 1] != '0') return true;
            i = j;
        }
    }
    return false;
}

fn p2FmtF64Trim8(alloc: std.mem.Allocator, v: f64): []const u8 {
    if (@abs(v) < 1.0e-12) return "0";
    const s = std.fmt.allocPrint(alloc, "{d:.8}", .{ v }) catch return "0";
    let end = s.len;
    while (end > 1 && s[end - 1] == '0') : (end -= 1) {}
    if (end > 1 && s[end - 1] == '.') end -= 1;
    return s[0..end];
}

fn p2TryFormatRgbNone8(alloc: std.mem.Allocator, col: []const u8): ([]const u8)? {
    const tr = p2Trim(col);
    const is_rgb = (p2StartsWithIC(tr, "rgb(") || p2StartsWithIC(tr, "rgba(")) && tr.len > 5 && tr[tr.len - 1] == ')';
    if (!is_rgb || p2IndexOfIC(tr, "none") == null || p2IndexOfIC(tr, "from") != null || p2IndexOfIC(tr, "calc(") != null) return null;
    const open = p2IndexOfChar(tr, '(') orelse return null;
    const inner = p2Trim(tr[open + 1 .. tr.len - 1]);
    const slash = p2IndexOfChar(inner, '/');
    const rgb_part = p2Trim(if (si := slash) inner[0..si] else inner);
    const chs = p2SplitTopLevelWs(alloc, rgb_part);
    if (chs.len != 3) return null;
    let out_ch: [3][]const u8 = ["0", "0", "0"];
    let ci: usize = 0;
    while (ci < 3) : (ci += 1) {
        const tok = chs[ci];
        if (p2EqlIC(tok, "none")) {
            out_ch[ci] = "none";
        } else if (tok.len > 1 && tok[tok.len - 1] == '%') {
            const pv = p2ParseF64(tok[0 .. tok.len - 1]) orelse return null;
            out_ch[ci] = p2FmtF64Trim8(alloc, @max(0.0, @min(1.0, pv / 100.0)));
        } else {
            const nv = p2ParseF64(tok) orelse return null;
            out_ch[ci] = p2FmtF64Trim8(alloc, @max(0.0, @min(1.0, nv / 255.0)));
        }
    }
    let a_part: []const u8 = "";
    if (si := slash) {
        const a_raw = p2Trim(inner[si + 1 ..]);
        if (p2EqlIC(a_raw, "none")) {
            a_part = " / none";
        } else if (a_raw.len > 1 && a_raw[a_raw.len - 1] == '%') {
            const av = @max(0.0, @min(1.0, (p2ParseF64(a_raw[0 .. a_raw.len - 1]) orelse return null) / 100.0));
            if (av < 1.0) a_part = std.fmt.allocPrint(alloc, " / {s}", .{ p2FmtF64Trim8(alloc, av) }) catch "";
        } else {
            const av = @max(0.0, @min(1.0, p2ParseF64(a_raw) orelse return null));
            if (av < 1.0) a_part = std.fmt.allocPrint(alloc, " / {s}", .{ p2FmtF64Trim8(alloc, av) }) catch "";
        }
    }
    return std.fmt.allocPrint(alloc, "color(srgb {s} {s} {s}{s})", .{ out_ch[0], out_ch[1], out_ch[2], a_part }) catch null;
}

fn p2TryClampPlainRgb(alloc: std.mem.Allocator, col: []const u8): ([]const u8)? {
    const tr = p2Trim(col);
    const is_rgb = (p2StartsWithIC(tr, "rgb(") || p2StartsWithIC(tr, "rgba(")) && tr.len > 5 && tr[tr.len - 1] == ')';
    if (!is_rgb || p2IndexOfIC(tr, "none") != null || p2IndexOfIC(tr, "from") != null || p2IndexOfIC(tr, "calc(") != null) return null;
    const open = p2IndexOfChar(tr, '(') orelse return null;
    const inner = p2Trim(tr[open + 1 .. tr.len - 1]);
    let parts: [4][]const u8 = ["", "", "", ""];
    let cnt: usize = 0;
    let it = std.mem.tokenizeAny(u8, inner, " ,\t\n\r\x0c/");
    while (tok := it.next()) {
        if (cnt >= 4) return null;
        parts[cnt] = tok;
        cnt += 1;
    }
    if (cnt != 3 && cnt != 4) return null;
    let vals: [3]f64 = [0.0, 0.0, 0.0];
    let needs_clamp = false;
    let i: usize = 0;
    while (i < 3) : (i += 1) {
        const tk = parts[i];
        let v: f64 = 0.0;
        if (tk.len > 1 && tk[tk.len - 1] == '%') {
            v = ((p2ParseF64(tk[0 .. tk.len - 1]) orelse return null) / 100.0) * 255.0;
        } else {
            v = p2ParseF64(tk) orelse return null;
        }
        if (v < 0.0 || v > 255.0) needs_clamp = true;
        vals[i] = @max(0.0, @min(255.0, v));
    }
    let a: f64 = 1.0;
    if (cnt == 4) {
        const ak = parts[3];
        if (ak.len > 1 && ak[ak.len - 1] == '%') {
            a = (p2ParseF64(ak[0 .. ak.len - 1]) orelse return null) / 100.0;
        } else {
            a = p2ParseF64(ak) orelse return null;
        }
        if (a < 0.0 || a > 1.0) needs_clamp = true;
        a = @max(0.0, @min(1.0, a));
    }
    if (!needs_clamp) return null;
    const ri: i64 = @intFromFloat(@round(vals[0]));
    const gi: i64 = @intFromFloat(@round(vals[1]));
    const bi: i64 = @intFromFloat(@round(vals[2]));
    if (a >= 1.0) return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ ri, gi, bi }) catch null;
    return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {s})", .{ ri, gi, bi, p2FmtF64Trim8(alloc, a) }) catch null;
}

fn p2EvalCalcTokensInColor(p: P2Ctx, col: []const u8): []const u8 {
    const with_sign = p2EvalSignCalls(p, col);
    if (p2IndexOfIC(with_sign, "calc(") == null) return with_sign;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    let changed = false;
    while (i < with_sign.len) {
        if (p2StartsWithIC(with_sign[i..], "calc(") && (i == 0 || !p2IsIdentChar(with_sign[i - 1]))) {
            let j = i + 5;
            let depth: i32 = 1;
            while (j < with_sign.len && depth > 0) : (j += 1) {
                if (with_sign[j] == '(') depth += 1 else if (with_sign[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                const inner = p2Trim(with_sign[i + 5 .. j - 1]);
                if (v := p2EvalSimpleMath(inner)) {
                    out.appendSlice(p.alloc, p2FmtF64Trim8(p.alloc, v)) catch return with_sign;
                    changed = true;
                    i = j;
                    continue;
                }
            }
        }
        out.append(p.alloc, with_sign[i]) catch return with_sign;
        i += 1;
    }
    return if (changed) out.items else with_sign;
}

fn p2DesugarClampInColor(alloc: std.mem.Allocator, col: []const u8): []const u8 {
    if (p2IndexOfIC(col, "clamp(") == null) return col;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    let changed = false;
    while (i < col.len) {
        const prev_ok = (i == 0) || !p2IsIdentChar(col[i - 1]);
        if (prev_ok && i + 6 <= col.len && p2StartsWithIC(col[i..], "clamp(")) {
            let d: i32 = 1;
            let j: usize = i + 6;
            while (j < col.len && d > 0) : (j += 1) {
                if (col[j] == '(') d += 1
                else if (col[j] == ')') d -= 1;
            }
            if (d == 0) {
                const inner = col[i + 6 .. j - 1];
                const parts = p2SplitGridComma(alloc, inner);
                if (parts.len == 3) {
                    const p0 = p2Trim(parts[0]);
                    const p1 = p2Trim(parts[1]);
                    const p2 = p2Trim(parts[2]);
                    const is_none0 = p2EqlIC(p0, "none");
                    const is_none2 = p2EqlIC(p2, "none");
                    const n0_opt: f64? = if (is_none0) -std.math.inf(f64) else p2ParseF64(p0);
                    const n1_opt: f64? = p2ParseF64(p1);
                    const n2_opt: f64? = if (is_none2) std.math.inf(f64) else p2ParseF64(p2);
                    if (n0_opt != null && n1_opt != null && n2_opt != null) {
                        const clamped = @max(n0_opt.?, @min(n1_opt.?, n2_opt.?));
                        out.appendSlice(alloc, p2FmtF64Trim8(alloc, clamped)) catch return col;
                        changed = true;
                        i = j;
                        continue;
                    }
                    if (is_none0 && is_none2) {
                        out.appendSlice(alloc, "calc(") catch return col;
                        out.appendSlice(alloc, p1) catch return col;
                        out.append(alloc, ')') catch return col;
                        changed = true;
                        i = j;
                        continue;
                    } else if (is_none0) {
                        out.appendSlice(alloc, "min(") catch return col;
                        out.appendSlice(alloc, p1) catch return col;
                        out.appendSlice(alloc, ", ") catch return col;
                        out.appendSlice(alloc, p2) catch return col;
                        out.append(alloc, ')') catch return col;
                        changed = true;
                        i = j;
                        continue;
                    } else if (is_none2) {
                        out.appendSlice(alloc, "max(") catch return col;
                        out.appendSlice(alloc, p0) catch return col;
                        out.appendSlice(alloc, ", ") catch return col;
                        out.appendSlice(alloc, p1) catch return col;
                        out.append(alloc, ')') catch return col;
                        changed = true;
                        i = j;
                        continue;
                    }
                }
            }
        }
        out.append(alloc, col[i]) catch return col;
        i += 1;
    }
    return if (changed) out.items else col;
}

fn p2NormCol(p: P2Ctx, col: []const u8): []const u8 {
    const is_dark = p2IsDarkColorScheme(p);
    let resolved_col = p2ResolveSysColorForScheme(p.alloc, is_dark, col);
    if (p2IsCanonSrgbNone8(resolved_col)) return p2Trim(resolved_col);
    if (srgb8 := p2TryFormatRgbNone8(p.alloc, resolved_col)) return srgb8;
    resolved_col = p2DesugarClampInColor(p.alloc, resolved_col);
    if (clamped_rgb := p2TryClampPlainRgb(p.alloc, resolved_col)) resolved_col = clamped_rgb;
    if (p2IndexOfIC(resolved_col, "sign(") != null || p2StartsWithIC(p2Trim(resolved_col), "contrast-color(")) {
        resolved_col = p2EvalCalcTokensInColor(p, resolved_col);
    }
    const j_c = jsNewString(p.ctx, resolved_col);
    defer JS_FreeValue(p.ctx, j_c);
    let args: [1]JSValue = [j_c];
    const res = p2CallStateFn(p, "normCol", "__capsurf_normalizeSingleColor", "__capsurf_normalizeSingleColor", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, res);
    if (!p2IsNullOrUndef(res)) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(p.ctx, &s_len, res, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(p.ctx, s_ptr);
            if (s_len > 0) {
                const out_s = p.alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch resolved_col;
                if (p2StartsWithIC(p2Trim(out_s), "contrast-color(")) {
                    return "rgb(0, 0, 0)";
                }
                return out_s;
            }
        }
    }
    if (p2StartsWithIC(p2Trim(resolved_col), "contrast-color(")) {
        return "rgb(0, 0, 0)";
    }
    return resolved_col;
}

fn p2EvalGradientComputed(p: P2Ctx, grad_raw: []const u8): []const u8 {
    const j_g = jsNewString(p.ctx, grad_raw);
    defer JS_FreeValue(p.ctx, j_g);
    let is_dark = false;
    if (p2IsValidObj(p.state_obj)) {
        const d_val = p2GetPropStr(p.ctx, p.state_obj, "isDarkColorScheme");
        is_dark = !p2IsNullOrUndef(d_val) && JS_ToBool(p.ctx, d_val) != 0;
        JS_FreeValue(p.ctx, d_val);
    }
    const j_fs = jsFloat(p.font_size);
    const j_dark = jsBool(is_dark);
    let args: [5]JSValue = [j_g, j_fs, j_dark, p.cmap, p.element];
    const res = p2CallStateFn(p, "evalGradientComputed", "__capsurf_win_evalGradientComputed", "evalGradientComputed", 5, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, res);
    if (!p2IsNullOrUndef(res)) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(p.ctx, &s_len, res, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(p.ctx, s_ptr);
            if (s_len > 0) return p.alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch grad_raw;
        }
    }
    return grad_raw;
}

fn p2ResolvePosComputed(p: P2Ctx, raw_pos: []const u8): []const u8 {
    const j_p = jsNewString(p.ctx, raw_pos);
    defer JS_FreeValue(p.ctx, j_p);
    let args: [1]JSValue = [j_p];
    const res = p2CallStateFn(p, "resolvePosComputed", "__capsurf_win_resolvePosComputed", "resolvePosComputed", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, res);
    if (!p2IsNullOrUndef(res)) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(p.ctx, &s_len, res, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(p.ctx, s_ptr);
            if (s_len > 0) return p.alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch raw_pos;
        }
    }
    return raw_pos;
}

fn p2ResolveComputedUrlString(p: P2Ctx, raw_url: []const u8): []const u8 {
    let out_s = raw_url;
    const j_u = jsNewString(p.ctx, raw_url);
    defer JS_FreeValue(p.ctx, j_u);
    let args: [2]JSValue = [j_u, p.element];
    const res = p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_win_resolveComputedUrlString", "resolveComputedUrlString", 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, res);
    if (!p2IsNullOrUndef(res)) {
        let s_len: usize = 0;
        const s_ptr = JS_ToCStringLen2(p.ctx, &s_len, res, 0);
        if (s_ptr != null) {
            defer JS_FreeCString(p.ctx, s_ptr);
            if (s_len > 0) out_s = p.alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch raw_url;
        }
    }
    // Fallback: if still a relative url("..."), resolve against ownerDocument.baseURI via JS URL
    const tr = p2Trim(out_s);
    if (p2StartsWithIC(tr, "url(") && tr[tr.len - 1] == ')') {
        let inn = p2Trim(tr[4 .. tr.len - 1]);
        if (inn.len >= 2 && ((inn[0] == '"' && inn[inn.len - 1] == '"') || (inn[0] == '\'' && inn[inn.len - 1] == '\''))) {
            inn = inn[1 .. inn.len - 1];
        }
        const is_abs = inn.len == 0 ||
            p2StartsWithIC(inn, "http://") || p2StartsWithIC(inn, "https://") ||
            p2StartsWithIC(inn, "data:") || p2StartsWithIC(inn, "blob:") ||
            p2StartsWithIC(inn, "about:") || p2StartsWith(inn, "//") || p2StartsWith(inn, "#");
        if (!is_abs && p2IsValidObj(p.element)) {
            const doc = p2GetPropStr(p.ctx, p.element, "ownerDocument");
            defer JS_FreeValue(p.ctx, doc);
            if (p2IsValidObj(doc)) {
                const base_v = p2GetPropStr(p.ctx, doc, "baseURI");
                defer JS_FreeValue(p.ctx, base_v);
                const base_s = p2JsToStr(p.ctx, p.alloc, base_v);
                if (base_s.len > 0 && (p2StartsWithIC(base_s, "http://") || p2StartsWithIC(base_s, "https://"))) {
                    const scheme_end = (std.mem.indexOf(u8, base_s, "://") orelse 0) + 3;
                    let origin_end = base_s.len;
                    if (sl := std.mem.indexOfScalarPos(u8, base_s, scheme_end, '/')) {
                        origin_end = sl;
                    }
                    let url_buf: std.ArrayListUnmanaged(u8) = .empty;
                    url_buf.appendSlice(p.alloc, "url(\"") catch return out_s;
                    url_buf.appendSlice(p.alloc, base_s[0..origin_end]) catch return out_s;
                    if (inn[0] == '/') {
                        url_buf.appendSlice(p.alloc, inn) catch return out_s;
                    } else {
                        let dir_end: usize = 0;
                        if (origin_end < base_s.len) {
                            let path_end = base_s.len;
                            if (q := std.mem.indexOfScalarPos(u8, base_s, origin_end, '?')) path_end = @min(path_end, q);
                            if (h := std.mem.indexOfScalarPos(u8, base_s, origin_end, '#')) path_end = @min(path_end, h);
                            if (last_sl := std.mem.lastIndexOfScalar(u8, base_s[origin_end..path_end], '/')) {
                                dir_end = origin_end + last_sl + 1;
                            }
                        }
                        if (dir_end > origin_end) {
                            url_buf.appendSlice(p.alloc, base_s[origin_end..dir_end]) catch return out_s;
                        } else {
                            url_buf.append(p.alloc, '/') catch return out_s;
                        }
                        url_buf.appendSlice(p.alloc, inn) catch return out_s;
                    }
                    url_buf.appendSlice(p.alloc, "\")") catch return out_s;
                    return url_buf.items;
                }
            }
        }
    }
    return out_s;
}

fn p2EvalCssAngleDeg(p: P2Ctx, raw_ang: []const u8): f64? {
    const j_a = jsNewString(p.ctx, raw_ang);
    defer JS_FreeValue(p.ctx, j_a);
    let args: [1]JSValue = [j_a];
    const res = p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_win_evalCssAngleDeg", "evalCssAngleDeg", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, res);
    return p2JsToF64Opt(p.ctx, res);
}

fn p2EvalLinLenPctTok(p: P2Ctx, tok: []const u8): []const u8 {
    const j_t = jsNewString(p.ctx, tok);
    defer JS_FreeValue(p.ctx, j_t);
    let args: [1]JSValue = [j_t];
    if (p2IsValidObj(p.state_obj)) {
        const fn_val = p2GetPropStr(p.ctx, p.state_obj, "evalLinLenPctTok");
        if (JS_IsFunction(p.ctx, fn_val)) {
            defer JS_FreeValue(p.ctx, fn_val);
            const res = JS_Call(p.ctx, fn_val, p.state_obj, 1, unsafe { @ptrCast(&args[0]) });
            if (!jsIsException(res)) {
                defer JS_FreeValue(p.ctx, res);
                let s_len: usize = 0;
                const s_ptr = JS_ToCStringLen2(p.ctx, &s_len, res, 0);
                if (s_ptr != null) {
                    defer JS_FreeCString(p.ctx, s_ptr);
                    if (s_len > 0) return p.alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch tok;
                }
            } else {
                p2ClearEx(p.ctx);
            }
        } else {
            JS_FreeValue(p.ctx, fn_val);
        }
    }
    let mk_args: [3]JSValue = [jsFloat(p.font_size), jsFloat(p.ch_unit), jsFloat(p.ex_unit)];
    const mk_fn = p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_win_makeEvalLinLenPctTok", "makeEvalLinLenPctTok", 3, unsafe { @ptrCast(&mk_args[0]) });
    defer JS_FreeValue(p.ctx, mk_fn);
    if (JS_IsFunction(p.ctx, mk_fn)) {
        const res = JS_Call(p.ctx, mk_fn, p.global_obj, 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(res)) {
            defer JS_FreeValue(p.ctx, res);
            let s_len: usize = 0;
            const s_ptr = JS_ToCStringLen2(p.ctx, &s_len, res, 0);
            if (s_ptr != null) {
                defer JS_FreeCString(p.ctx, s_ptr);
                if (s_len > 0) return p.alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch tok;
            }
        } else {
            p2ClearEx(p.ctx);
        }
    }
    return tok;
}

fn p2SplitCssTokens(p: P2Ctx, raw: []const u8): [][]const u8 {
    const fn_val = p2GetPropStr(p.ctx, p.global_obj, "__capsurf_splitCssTokens");
    if (JS_IsFunction(p.ctx, fn_val)) {
        defer JS_FreeValue(p.ctx, fn_val);
        const j_r = jsNewString(p.ctx, raw);
        defer JS_FreeValue(p.ctx, j_r);
        let args: [1]JSValue = [j_r];
        const arr = JS_Call(p.ctx, fn_val, p.global_obj, 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(arr)) {
            defer JS_FreeValue(p.ctx, arr);
            if (JS_IsArray(arr)) {
                const len_v = p2GetPropStr(p.ctx, arr, "length");
                defer JS_FreeValue(p.ctx, len_v);
                let len_i: i32 = 0;
                if (JS_ToInt32(p.ctx, &len_i, len_v) == 0 && len_i >= 0) {
                    let out: std.ArrayListUnmanaged([]const u8) = .empty;
                    let idx: u32 = 0;
                    const ulen: u32 = @intCast(len_i);
                    while (idx < ulen) : (idx += 1) {
                        const it = JS_GetPropertyUint32(p.ctx, arr, idx);
                        defer JS_FreeValue(p.ctx, it);
                        out.append(p.alloc, p2JsToStr(p.ctx, p.alloc, it)) catch {};
                    }
                    return out.items;
                }
            }
        } else {
            p2ClearEx(p.ctx);
        }
    } else {
        JS_FreeValue(p.ctx, fn_val);
    }
    return p2SplitTopLevelWs(p.alloc, raw);
}

fn p2IsInheritedProp(p: P2Ctx, prop: []const u8): bool {
    if (p2StartsWith(prop, "--")) return true;
    const j_k = jsNewString(p.ctx, prop);
    defer JS_FreeValue(p.ctx, j_k);
    let args: [1]JSValue = [j_k];
    const res = p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_win_isInheritedCssProp", "__capsurf_win_isInheritedCssProp", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, res);
    if (!p2IsNullOrUndef(res)) return JS_ToBool(p.ctx, res) > 0;
    return false;
}

fn p2CollectRawComputedMapReadonly(p: P2Ctx, el: JSValue, pseudo: []const u8): JSValue {
    const j_p = jsNewString(p.ctx, pseudo);
    defer JS_FreeValue(p.ctx, j_p);
    let args: [2]JSValue = [el, j_p];
    return p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_win_collectRawComputedMapReadonly", "collectRawComputedMapReadonly", 2, unsafe { @ptrCast(&args[0]) });
}

fn p2CollectRawComputedMap(p: P2Ctx, el: JSValue, pseudo: []const u8): JSValue {
    const j_p = jsNewString(p.ctx, pseudo);
    defer JS_FreeValue(p.ctx, j_p);
    let args: [2]JSValue = [el, j_p];
    return p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_win_collectRawComputedMap", "collectRawComputedMap", 2, unsafe { @ptrCast(&args[0]) });
}

// =========================================================================
// 5. Part 2 Sub-Processors (offset-rotate, offset-path, calc ints, time)
// =========================================================================

fn p2ParseNumberAndUnit(tok: []const u8): struct { num: f64, unit: []const u8 }? {
    const t = p2Trim(tok);
    if (t.len == 0) return null;
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    let has_digit = false;
    while (i < t.len && p2IsDigit(t[i])) : (i += 1) { has_digit = true; }
    if (i < t.len && t[i] == '.') {
        i += 1;
        while (i < t.len && p2IsDigit(t[i])) : (i += 1) { has_digit = true; }
    }
    if (!has_digit) return null;
    if (i < t.len && (t[i] == 'e' || t[i] == 'E')) {
        const save = i;
        i += 1;
        if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
        let exp_digits = false;
        while (i < t.len && p2IsDigit(t[i])) : (i += 1) { exp_digits = true; }
        if (!exp_digits) i = save;
    }
    const num = p2ParseF64(t[0..i]) ?? return null;
    return .{ num: num, unit: t[i..t.len] };
}

fn p2AngleToDeg(n: f64, unit_raw: []const u8): f64? {
    if (p2EqlIC(unit_raw, "deg")) return n;
    if (p2EqlIC(unit_raw, "turn")) return n * 360.0;
    if (p2EqlIC(unit_raw, "grad")) return n * 0.9;
    if (p2EqlIC(unit_raw, "rad")) return n * 180.0 / std.math.pi;
    return null;
}

fn p2NormAngleUnitsInExpr(alloc: std.mem.Allocator, expr: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < expr.len) {
        const ch = expr[i];
        const prev_ok = (i == 0) || (!p2IsIdentChar(expr[i - 1]) && expr[i - 1] != '.');
        if (prev_ok && (p2IsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            let j = i;
            if (expr[j] == '+' || expr[j] == '-') j += 1;
            let has_d = false;
            while (j < expr.len && p2IsDigit(expr[j])) : (j += 1) { has_d = true; }
            if (j < expr.len && expr[j] == '.') {
                j += 1;
                while (j < expr.len && p2IsDigit(expr[j])) : (j += 1) { has_d = true; }
            }
            if (has_d) {
                if (j < expr.len && (expr[j] == 'e' || expr[j] == 'E')) {
                    const save = j;
                    j += 1;
                    if (j < expr.len && (expr[j] == '+' || expr[j] == '-')) j += 1;
                    let ed = false;
                    while (j < expr.len && p2IsDigit(expr[j])) : (j += 1) { ed = true; }
                    if (!ed) j = save;
                }
                let k = j;
                while (k < expr.len && p2IsAlpha(expr[k])) : (k += 1) {}
                if (k > j && (k == expr.len || !p2IsIdentChar(expr[k]))) {
                    const u = expr[j..k];
                    if (num := p2ParseF64(expr[i..j])) {
                        if (deg := p2AngleToDeg(num, u)) {
                            const ds = p2FmtNum6(alloc, deg);
                            out.appendSlice(alloc, ds) catch {};
                            i = k;
                            continue;
                        }
                    }
                }
            }
        }
        out.append(alloc, ch) catch {};
        i += 1;
    }
    return out.items;
}

fn p2ProcessOffsetProps(p: P2Ctx) {
    if (p2MapHas(p, p.cmap, "offset-rotate")) {
        const orv = p2Trim(p2MapGet(p, p.cmap, "offset-rotate"));
        const or_toks = p2SplitCssTokens(p, orv);
        let kw: []const u8 = "";
        let ang_deg: f64? = null;
        let i: usize = 0;
        while (i < or_toks.len) : (i += 1) {
            const tl = p2ToLowerAlloc(p.alloc, or_toks[i]);
            if (std.mem.eql(u8, tl, "auto") || std.mem.eql(u8, tl, "reverse")) {
                kw = tl;
            } else {
                let d_opt: f64? = null;
                if (nu := p2ParseNumberAndUnit(tl)) {
                    d_opt = p2AngleToDeg(nu.num, nu.unit);
                }
                if (d_opt == null && p2IsMathFuncStart(tl)) {
                    const s1 = p2EvalSignCalls(p, tl);
                    const norm = p2NormAngleUnitsInExpr(p.alloc, s1);
                    d_opt = p2EvalCssLengthExpr(p, norm, 0.0, p.font_size);
                }
                if (d := d_opt) ang_deg = d;
            }
        }
        if (std.mem.eql(u8, kw, "reverse")) {
            kw = "auto";
            ang_deg = (ang_deg ?? 0.0) + 180.0;
        }
        if (std.mem.eql(u8, kw, "auto") && (ang_deg == null || ang_deg.? == 0.0)) {
            p2MapSet(p, p.cmap, "offset-rotate", "auto");
        } else if (d := ang_deg) {
            const d_str = p2Concat2(p.alloc, p2FmtNum6(p.alloc, d), "deg");
            if (kw.len > 0) p2MapSet(p, p.cmap, "offset-rotate", p2Concat3(p.alloc, kw, " ", d_str))
            else p2MapSet(p, p.cmap, "offset-rotate", d_str);
        }
    }

    if (p2MapHas(p, p.cmap, "offset-path")) {
        const opth = p2Trim(p2MapGet(p, p.cmap, "offset-path"));
        if (r_idx := p2IndexOfIC(opth, "ray(")) {
            const at_boundary = (r_idx == 0) || !p2IsIdentChar(opth[r_idx - 1]);
            if (at_boundary) {
                const body_start = r_idx + 4;
                if (rel_end := p2IndexOfChar(opth[body_start..], ')')) {
                    const body_end = body_start + rel_end;
                    const pre = p2Trim(opth[0..r_idx]);
                    const body = p2Trim(opth[body_start..body_end]);
                    const post = p2Trim(opth[body_end + 1 ..]);
                    const r_toks = p2SplitCssTokens(p, body);
                    let at_idx: usize? = null;
                    let ti: usize = 0;
                    while (ti < r_toks.len) : (ti += 1) {
                        if (p2EqlIC(r_toks[ti], "at")) { at_idx = ti; break; }
                    }
                    let main_list: std.ArrayListUnmanaged([]const u8) = .empty;
                    let pos_list: std.ArrayListUnmanaged([]const u8) = .empty;
                    if (ai := at_idx) {
                        let pos_end = r_toks.len;
                        while (pos_end > ai + 1) {
                            const last_l = p2ToLowerAlloc(p.alloc, r_toks[pos_end - 1]);
                            const is_sz = std.mem.eql(u8, last_l, "closest-side") || std.mem.eql(u8, last_l, "closest-corner") ||
                                std.mem.eql(u8, last_l, "farthest-side") || std.mem.eql(u8, last_l, "farthest-corner") ||
                                std.mem.eql(u8, last_l, "sides") || std.mem.eql(u8, last_l, "contain");
                            if (!is_sz) break;
                            pos_end -= 1;
                        }
                        let k: usize = 0;
                        while (k < ai) : (k += 1) main_list.append(p.alloc, r_toks[k]) catch {};
                        k = ai + 1;
                        while (k < pos_end) : (k += 1) pos_list.append(p.alloc, r_toks[k]) catch {};
                        k = pos_end;
                        while (k < r_toks.len) : (k += 1) main_list.append(p.alloc, r_toks[k]) catch {};
                    } else {
                        for (t of r_toks) main_list.append(p.alloc, t) catch {};
                    }
                    let ang_str: []const u8 = "";
                    let sz_str: []const u8 = "";
                    let cont_str: []const u8 = "";
                    for (rt of main_list.items) {
                        const rtl = p2ToLowerAlloc(p.alloc, rt);
                        if (std.mem.eql(u8, rtl, "contain")) {
                            cont_str = "contain";
                        } else if (std.mem.eql(u8, rtl, "closest-side") || std.mem.eql(u8, rtl, "closest-corner") ||
                            std.mem.eql(u8, rtl, "farthest-side") || std.mem.eql(u8, rtl, "farthest-corner") ||
                            std.mem.eql(u8, rtl, "sides")) {
                            if (!std.mem.eql(u8, rtl, "closest-side")) sz_str = rtl;
                        } else {
                            let done_ang = false;
                            if (nu := p2ParseNumberAndUnit(rtl)) {
                                if (d := p2AngleToDeg(nu.num, nu.unit)) {
                                    ang_str = p2Concat2(p.alloc, p2FmtNum6(p.alloc, d), "deg");
                                    done_ang = true;
                                }
                            }
                            if (!done_ang && p2IsCalcMinMaxClamp(rtl)) {
                                const norm = p2NormAngleUnitsInExpr(p.alloc, p2EvalSignCalls(p, rtl));
                                let v_opt = p2EvalCssMathGlobal(p, norm);
                                if (v_opt == null) v_opt = p2EvalCssLengthExpr(p, norm, 0.0, p.font_size);
                                if (v := v_opt) ang_str = p2Concat2(p.alloc, p2FmtNum6(p.alloc, v), "deg")
                                else ang_str = rt;
                            } else if (!done_ang) {
                                ang_str = rt;
                            }
                        }
                    }
                    const at_str = if (pos_list.items.len > 0) p2Concat2(p.alloc, "at ", p2ResolvePosComputed(p, p2JoinSlices(p.alloc, pos_list.items, " "))) else "";
                    let ray_parts: std.ArrayListUnmanaged([]const u8) = .empty;
                    if (ang_str.len > 0) ray_parts.append(p.alloc, ang_str) catch {};
                    if (sz_str.len > 0) ray_parts.append(p.alloc, sz_str) catch {};
                    if (cont_str.len > 0) ray_parts.append(p.alloc, cont_str) catch {};
                    if (at_str.len > 0) ray_parts.append(p.alloc, at_str) catch {};
                    const ray_out = p2Concat3(p.alloc, "ray(", p2JoinSlices(p.alloc, ray_parts.items, " "), ")");
                    let full_parts: std.ArrayListUnmanaged([]const u8) = .empty;
                    if (pre.len > 0) full_parts.append(p.alloc, pre) catch {};
                    full_parts.append(p.alloc, ray_out) catch {};
                    if (post.len > 0) full_parts.append(p.alloc, post) catch {};
                    p2MapSet(p, p.cmap, "offset-path", p2JoinSlices(p.alloc, full_parts.items, " "));
                }
            }
        }
    }
}

fn p2ProcessCalcIntAndCounterProps(p: P2Ctx) {
    const int_props: [3][]const u8 = [ "column-count", "orphans", "widows" ];
    for (ik of int_props) {
        const iv = p2MapGet(p, p.cmap, ik);
        if (iv.len > 0 && p2IsMathFuncStart(iv)) {
            const inner = p2EvalSignCalls(p, iv);
            if (num := p2EvalCssLengthExpr(p, inner, 16.0, p.font_size)) {
                let ri: i64 = @intFromFloat(@round(num));
                if (ri < 1) ri = 1;
                p2MapSet(p, p.cmap, ik, p2FmtInt(p.alloc, ri));
            }
        }
    }

    const iter_val = p2MapGet(p, p.cmap, "animation-iteration-count");
    if (iter_val.len > 0 && p2IndexOfIC(iter_val, "calc(") != null) {
        const parts = p2SplitTopLevelComma(p.alloc, iter_val, true);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (part of parts) {
            const pt = p2Trim(part);
            if (p2StartsWithIC(pt, "calc(") && pt.len > 5 && pt[pt.len - 1] == ')') {
                const inner = p2EvalSignCalls(p, pt[5 .. pt.len - 1]);
                if (v := p2EvalSimpleMath(inner)) {
                    const clamped = if (v < 0.0) 0.0 else v;
                    out.append(p.alloc, p2FmtNum6(p.alloc, clamped)) catch {};
                    continue;
                }
            }
            out.append(p.alloc, pt) catch {};
        }
        p2MapSet(p, p.cmap, "animation-iteration-count", p2JoinSlices(p.alloc, out.items, ", "));
    }

    const cnt_props: [3][]const u8 = [ "counter-reset", "counter-increment", "counter-set" ];
    for (ck of cnt_props) {
        const cv = p2MapGet(p, p.cmap, ck);
        if (cv.len > 0 && (p2IndexOfIC(cv, "calc(") != null || p2IndexOfIC(cv, "sign(") != null)) {
            const toks = p2SplitTopLevelWs(p.alloc, cv);
            let mapped: std.ArrayListUnmanaged([]const u8) = .empty;
            for (t of toks) {
                if (p2IsMathFuncStart(t)) {
                    const inner = p2EvalSignCalls(p, t);
                    if (v := p2EvalCssLengthExpr(p, inner, 16.0, p.font_size)) {
                        const ri: i64 = @intFromFloat(@round(v));
                        mapped.append(p.alloc, p2FmtInt(p.alloc, ri)) catch {};
                        continue;
                    }
                }
                mapped.append(p.alloc, t) catch {};
            }
            p2MapSet(p, p.cmap, ck, p2JoinSlices(p.alloc, mapped.items, " "));
        }
    }
}

fn p2NormTimeUnitsInExpr(alloc: std.mem.Allocator, expr: []const u8): []const u8 {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < expr.len) {
        const ch = expr[i];
        const prev_ok = (i == 0) || (!p2IsIdentChar(expr[i - 1]) && expr[i - 1] != '.');
        if (prev_ok && (p2IsDigit(ch) || ch == '.' || ch == '+' || ch == '-')) {
            let j = i;
            if (expr[j] == '+' || expr[j] == '-') j += 1;
            let has_d = false;
            while (j < expr.len && p2IsDigit(expr[j])) : (j += 1) { has_d = true; }
            if (j < expr.len && expr[j] == '.') {
                j += 1;
                while (j < expr.len && p2IsDigit(expr[j])) : (j += 1) { has_d = true; }
            }
            if (has_d) {
                if (j < expr.len && (expr[j] == 'e' || expr[j] == 'E')) {
                    const save = j;
                    j += 1;
                    if (j < expr.len && (expr[j] == '+' || expr[j] == '-')) j += 1;
                    let ed = false;
                    while (j < expr.len && p2IsDigit(expr[j])) : (j += 1) { ed = true; }
                    if (!ed) j = save;
                }
                if (j + 2 <= expr.len && p2EqlIC(expr[j .. j + 2], "ms") && (j + 2 == expr.len || !p2IsIdentChar(expr[j + 2]))) {
                    if (num := p2ParseF64(expr[i..j])) {
                        out.appendSlice(alloc, p2FmtNum6(alloc, num / 1000.0)) catch {};
                        i = j + 2;
                        continue;
                    }
                } else if (j + 1 <= expr.len && p2ToLowerAscii(expr[j]) == 's' && (j + 1 == expr.len || !p2IsIdentChar(expr[j + 1]))) {
                    if (num := p2ParseF64(expr[i..j])) {
                        out.appendSlice(alloc, p2FmtNum6(alloc, num)) catch {};
                        i = j + 1;
                        continue;
                    }
                }
            }
        }
        out.append(alloc, ch) catch {};
        i += 1;
    }
    return out.items;
}

fn p2EvalTfNum(p: P2Ctx, expr_str: []const u8): f64? {
    let s = p2Trim(expr_str);
    if (v := p2ParseF64(s)) return v;
    if (p2IsCalcMinMaxClamp(s)) {
        if (p2IndexOfIC(s, "sign(") != null) s = p2EvalSignCalls(p, s);
        if (lp := p2IndexOfChar(s, '(')) {
            if (s.len > lp + 1 && s[s.len - 1] == ')') {
                const inn = p2Trim(s[lp + 1 .. s.len - 1]);
                if (v := p2EvalSimpleMath(inn)) return v;
            }
        }
    }
    return null;
}

fn p2EvalLinPct(s_raw: []const u8): f64? {
    const s = p2Trim(s_raw);
    if (p2EndsWith(s, "%")) {
        if (v := p2ParseF64(s[0 .. s.len - 1])) return v;
    }
    if (p2IsCalcMinMaxClamp(s)) {
        if (lp := p2IndexOfChar(s, '(')) {
            if (s.len > lp + 1 && s[s.len - 1] == ')') {
                const inn = p2Trim(s[lp + 1 .. s.len - 1]);
                let buf: std.ArrayListUnmanaged(u8) = .empty;
                for (ch of inn) {
                    if (ch != '%') buf.append(std.heap.page_allocator, ch) catch {};
                }
                if (v := p2EvalSimpleMath(buf.items)) return v;
            }
        }
    }
    return p2ParseF64(s);
}

fn p2ProcessTimeAndTimingProps(p: P2Ctx) {
    const time_props: [4][]const u8 = [ "transition-delay", "transition-duration", "animation-delay", "animation-duration" ];
    for (tk of time_props) {
        const tv = p2MapGet(p, p.cmap, tk);
        if (tv.len == 0) continue;
        const is_dur = p2EndsWith(tk, "-duration");
        let has_invalid = false;
        const parts = p2SplitTopLevelComma(p.alloc, tv, true);
        let items: std.ArrayListUnmanaged([]const u8) = .empty;
        for (part of parts) {
            const pt = p2Trim(part);
            const pl = p2ToLowerAlloc(p.alloc, pt);
            if (std.mem.eql(u8, pl, "auto")) {
                if (std.mem.eql(u8, tk, "animation-duration")) {
                    const tl_raw = p2ToLowerAlloc(p.alloc, p2Trim(p2MapGet(p, p.cmap, "animation-timeline")));
                    if (tl_raw.len == 0 || std.mem.eql(u8, tl_raw, "auto")) {
                        items.append(p.alloc, "0s") catch {};
                        continue;
                    }
                }
                items.append(p.alloc, "auto") catch {};
                continue;
            }
            let sec: f64? = null;
            if (nu := p2ParseNumberAndUnit(pl)) {
                if (p2EqlIC(nu.unit, "ms")) sec = nu.num / 1000.0;
                else if (p2EqlIC(nu.unit, "s")) sec = nu.num;
            }
            if (sec == null && p2IsZeroLiteral(pl)) {
                sec = 0.0;
            } else if (sec == null && p2IsMathFuncStart(pl)) {
                let expr = p2EvalSignCalls(p, pl);
                while (expr.len > 0 && expr[expr.len - 1] == ';') expr = expr[0 .. expr.len - 1];
                expr = p2NormTimeUnitsInExpr(p.alloc, expr);
                let open: i32 = 0;
                for (ch of expr) {
                    if (ch == '(') open += 1;
                    else if (ch == ')' && open > 0) open -= 1;
                }
                if (open > 0) {
                    let ebuf: std.ArrayListUnmanaged(u8) = .empty;
                    ebuf.appendSlice(p.alloc, expr) catch {};
                    let k: i32 = 0;
                    while (k < open) : (k += 1) ebuf.append(p.alloc, ')') catch {};
                    expr = ebuf.items;
                }
                sec = p2EvalCssMathGlobal(p, expr);
            }
            if (sv := sec) {
                const final_s = if (is_dur && sv < 0.0) 0.0 else sv;
                items.append(p.alloc, p2Concat2(p.alloc, p2FmtNum6(p.alloc, final_s), "s")) catch {};
            } else {
                if (!p2IsCalcMinMaxClamp(pl) && !p2StartsWithIC(pl, "var(") && !p2StartsWithIC(pl, "env(")) {
                    has_invalid = true;
                }
                items.append(p.alloc, pt) catch {};
            }
        }
        p2MapSet(p, p.cmap, tk, if (has_invalid) "0s" else p2JoinSlices(p.alloc, items.items, ", "));
    }

    const tp_val = p2Trim(p2MapGet(p, p.cmap, "transition-property"));
    if (tp_val.len > 0 && p2IndexOfChar(tp_val, ',') != null) {
        const tp_parts = p2SplitTopLevelComma(p.alloc, tp_val, true);
        let reset_all = false;
        for (sp of tp_parts) {
            const sl = p2ToLowerAlloc(p.alloc, p2Trim(sp));
            if (sl.len == 0 || std.mem.eql(u8, sl, "none")) { reset_all = true; break; }
        }
        if (reset_all) p2MapSet(p, p.cmap, "transition-property", "all");
    }

    const tf_keys: [2][]const u8 = [ "transition-timing-function", "animation-timing-function" ];
    for (tf_key of tf_keys) {
        let tf_raw = p2MapGet(p, p.cmap, tf_key);
        if (tf_raw.len == 0) continue;
        if (p2IndexOfIC(tf_raw, "step-start") != null || p2IndexOfIC(tf_raw, "step-end") != null ||
            p2IndexOfIC(tf_raw, "steps(") != null || p2IndexOfIC(tf_raw, "cubic-bezier(") != null) {
            const tf_items = p2SplitTopLevelComma(p.alloc, tf_raw, false);
            let out_items: std.ArrayListUnmanaged([]const u8) = .empty;
            for (it of tf_items) {
                const il = p2ToLowerAlloc(p.alloc, it);
                if (std.mem.eql(u8, il, "step-start")) {
                    out_items.append(p.alloc, "steps(1, start)") catch {};
                } else if (std.mem.eql(u8, il, "step-end")) {
                    out_items.append(p.alloc, "steps(1)") catch {};
                } else if (p2StartsWith(il, "steps(") && it[it.len - 1] == ')') {
                    const inner = it[6 .. it.len - 1];
                    const comma = p2IndexOfChar(inner, ',');
                    const n_str = p2Trim(if (ci := comma) inner[0..ci] else inner);
                    const pos = if (ci := comma) p2ToLowerAlloc(p.alloc, p2Trim(inner[ci + 1 ..])) else "";
                    if (nv := p2EvalTfNum(p, n_str)) {
                        const min_n: i64 = if (std.mem.eql(u8, pos, "jump-none")) 2 else 1;
                        let n_int: i64 = @intFromFloat(@round(nv));
                        if (n_int < min_n) n_int = min_n;
                        const ns = p2FmtInt(p.alloc, n_int);
                        if (pos.len == 0 || std.mem.eql(u8, pos, "end") || std.mem.eql(u8, pos, "jump-end")) {
                            out_items.append(p.alloc, p2Concat3(p.alloc, "steps(", ns, ")")) catch {};
                        } else {
                            out_items.append(p.alloc, p2Concat3(p.alloc, "steps(", p2Concat3(p.alloc, ns, ", ", pos), ")")) catch {};
                        }
                    } else {
                        out_items.append(p.alloc, it) catch {};
                    }
                } else if (p2StartsWith(il, "cubic-bezier(") && it[it.len - 1] == ')') {
                    const inner = it[13 .. it.len - 1];
                    const c_args = p2SplitTopLevelComma(p.alloc, inner, false);
                    if (c_args.len == 4) {
                        let out_args: std.ArrayListUnmanaged([]const u8) = .empty;
                        let idx: usize = 0;
                        while (idx < 4) : (idx += 1) {
                            if (v := p2EvalTfNum(p, c_args[idx])) {
                                let fv = if (v == 0.0) 0.0 else v;
                                if (idx == 0 || idx == 2) {
                                    if (fv < 0.0) fv = 0.0;
                                    if (fv > 1.0) fv = 1.0;
                                }
                                out_args.append(p.alloc, p2FmtNum6(p.alloc, fv)) catch {};
                            } else {
                                out_args.append(p.alloc, c_args[idx]) catch {};
                            }
                        }
                        out_items.append(p.alloc, p2Concat3(p.alloc, "cubic-bezier(", p2JoinSlices(p.alloc, out_args.items, ", "), ")")) catch {};
                    } else {
                        out_items.append(p.alloc, it) catch {};
                    }
                } else {
                    out_items.append(p.alloc, it) catch {};
                }
            }
            tf_raw = p2JoinSlices(p.alloc, out_items.items, ", ");
            p2MapSet(p, p.cmap, tf_key, tf_raw);
        }

        if (p2IndexOfIC(tf_raw, "linear(") != null) {
            const tf_items2 = p2SplitTopLevelComma(p.alloc, tf_raw, false);
            let out_items2: std.ArrayListUnmanaged([]const u8) = .empty;
            for (it of tf_items2) {
                if (!p2StartsWithIC(it, "linear(") || it[it.len - 1] != ')') {
                    out_items2.append(p.alloc, it) catch {};
                    continue;
                }
                const body = it[7 .. it.len - 1];
                const raw_stops = p2SplitTopLevelComma(p.alloc, body, false);
                if (raw_stops.len == 0) {
                    out_items2.append(p.alloc, "linear()") catch {};
                    continue;
                }
                const LinStop = struct { y: []const u8, p_val: f64? };
                let stops: std.ArrayListUnmanaged(LinStop) = .empty;
                for (rs of raw_stops) {
                    const toks = p2SplitTopLevelWs(p.alloc, rs);
                    if (toks.len == 0) continue;
                    const yv = p2EvalTfNum(p, toks[0]) ?? 0.0;
                    const y_str = p2FmtNum6(p.alloc, if (yv == 0.0) 0.0 else yv);
                    if (toks.len == 1) {
                        stops.append(p.alloc, LinStop{ y: y_str, p_val: null }) catch {};
                    } else if (toks.len == 2) {
                        stops.append(p.alloc, LinStop{ y: y_str, p_val: p2EvalLinPct(toks[1]) }) catch {};
                    } else {
                        stops.append(p.alloc, LinStop{ y: y_str, p_val: p2EvalLinPct(toks[1]) }) catch {};
                        stops.append(p.alloc, LinStop{ y: y_str, p_val: p2EvalLinPct(toks[2]) }) catch {};
                    }
                }
                if (stops.items.len > 0) {
                    if (stops.items[0].p_val == null) stops.items[0].p_val = 0.0;
                    if (stops.items.len > 1 && stops.items[stops.items.len - 1].p_val == null) stops.items[stops.items.len - 1].p_val = 100.0;
                    let max_seen = stops.items[0].p_val orelse 0.0;
                    let si: usize = 0;
                    while (si < stops.items.len) : (si += 1) {
                        if (pv := stops.items[si].p_val) {
                            if (pv < max_seen) stops.items[si].p_val = max_seen;
                            else max_seen = pv;
                        }
                    }
                    si = 0;
                    while (si < stops.items.len) {
                        if (stops.items[si].p_val == null) {
                            let sj = si + 1;
                            while (sj < stops.items.len && stops.items[sj].p_val == null) : (sj += 1) {}
                            if (sj < stops.items.len && si > 0) {
                                const p0 = stops.items[si - 1].p_val orelse 0.0;
                                const p1 = stops.items[sj].p_val orelse 100.0;
                                const cnt: f64 = @floatFromInt(sj - si + 1);
                                let sk = si;
                                while (sk < sj) : (sk += 1) {
                                    const step_f: f64 = @floatFromInt(sk - si + 1);
                                    stops.items[sk].p_val = p0 + ((p1 - p0) * step_f) / cnt;
                                }
                            }
                            si = sj;
                        } else {
                            si += 1;
                        }
                    }
                }
                let stop_strs: std.ArrayListUnmanaged([]const u8) = .empty;
                for (st of stops.items) {
                    const p_str = p2Concat2(p.alloc, p2FmtNum6(p.alloc, st.p_val orelse 0.0), "%");
                    stop_strs.append(p.alloc, p2Concat3(p.alloc, st.y, " ", p_str)) catch {};
                }
                out_items2.append(p.alloc, p2Concat3(p.alloc, "linear(", p2JoinSlices(p.alloc, stop_strs.items, ", "), ")")) catch {};
            }
            p2MapSet(p, p.cmap, tf_key, p2JoinSlices(p.alloc, out_items2.items, ", "));
        }
    }

    const range_props: [2][]const u8 = [ "animation-range-start", "animation-range-end" ];
    for (rk of range_props) {
        const rv = p2MapGet(p, p.cmap, rk);
        if (rv.len == 0 || std.mem.eql(u8, rv, "initial") || std.mem.eql(u8, rv, "unset")) {
            p2MapSet(p, p.cmap, rk, "normal");
            continue;
        }
        let fs: f64 = if (p.font_size > 0.0) p.font_size else 16.0;
        if (fs_nu := p2ParseNumberAndUnit(p2MapGet(p, p.cmap, "font-size"))) {
            if (fs_nu.num > 0.0) fs = fs_nu.num;
        }
        const parts = p2SplitTopLevelComma(p.alloc, rv, true);
        let out_items: std.ArrayListUnmanaged([]const u8) = .empty;
        for (part of parts) {
            const toks = p2SplitTopLevelWs(p.alloc, p2Trim(part));
            if (toks.len == 0) {
                out_items.append(p.alloc, "normal") catch {};
                continue;
            }
            if (toks.len == 1) {
                const tl = p2ToLowerAlloc(p.alloc, toks[0]);
                if (std.mem.eql(u8, tl, "normal") || std.mem.eql(u8, tl, "cover") || std.mem.eql(u8, tl, "contain") ||
                    std.mem.eql(u8, tl, "entry") || std.mem.eql(u8, tl, "exit") || std.mem.eql(u8, tl, "entry-crossing") ||
                    std.mem.eql(u8, tl, "exit-crossing")) {
                    out_items.append(p.alloc, tl) catch {};
                } else {
                    out_items.append(p.alloc, p2ResolveRangeOff(p.alloc, toks[0], fs)) catch {};
                }
            } else {
                const name = p2ToLowerAlloc(p.alloc, toks[0]);
                const off = p2ResolveRangeOff(p.alloc, p2JoinSlices(p.alloc, toks[1..], " "), fs);
                const def_off = if (std.mem.eql(u8, rk, "animation-range-end")) "100%" else "0%";
                if (std.mem.eql(u8, off, def_off)) out_items.append(p.alloc, name) catch {}
                else out_items.append(p.alloc, p2Concat3(p.alloc, name, " ", off)) catch {};
            }
        }
        p2MapSet(p, p.cmap, rk, p2JoinSlices(p.alloc, out_items.items, ", "));
    }
}

fn p2ResolveRangeOff(alloc: std.mem.Allocator, tok: []const u8, fs: f64): []const u8 {
    const tl = p2ToLowerAlloc(alloc, p2Trim(tok));
    if (p2IsZeroLiteral(tl)) return "0px";
    if (nu := p2ParseNumberAndUnit(tl)) {
        if (std.mem.eql(u8, nu.unit, "em")) {
            return p2Concat2(alloc, p2FmtNum6(alloc, nu.num * fs), "px");
        }
    }
    if (p2StartsWith(tl, "calc(") && tl.len > 5 && tl[tl.len - 1] == ')') {
        const inner_raw = tl[5 .. tl.len - 1];
        // replace <num>em with <num*fs>px
        let inner_buf: std.ArrayListUnmanaged(u8) = .empty;
        let i: usize = 0;
        while (i < inner_raw.len) {
            const prev_ok = (i == 0) || (!p2IsIdentChar(inner_raw[i - 1]) && inner_raw[i - 1] != '.');
            if (prev_ok && (p2IsDigit(inner_raw[i]) || inner_raw[i] == '.' || inner_raw[i] == '+' || inner_raw[i] == '-')) {
                let j = i;
                if (inner_raw[j] == '+' || inner_raw[j] == '-') j += 1;
                let has_d = false;
                while (j < inner_raw.len && p2IsDigit(inner_raw[j])) : (j += 1) { has_d = true; }
                if (j < inner_raw.len && inner_raw[j] == '.') {
                    j += 1;
                    while (j < inner_raw.len && p2IsDigit(inner_raw[j])) : (j += 1) { has_d = true; }
                }
                if (has_d && j + 2 <= inner_raw.len && p2EqlIC(inner_raw[j .. j + 2], "em") && (j + 2 == inner_raw.len || !p2IsIdentChar(inner_raw[j + 2]))) {
                    if (num := p2ParseF64(inner_raw[i..j])) {
                        inner_buf.appendSlice(alloc, p2FmtNum6(alloc, num * fs)) catch {};
                        inner_buf.appendSlice(alloc, "px") catch {};
                        i = j + 2;
                        continue;
                    }
                }
            }
            inner_buf.append(alloc, inner_raw[i]) catch {};
            i += 1;
        }
        const inner = inner_buf.items;
        const has_pct = p2IndexOfChar(inner, '%') != null;
        const has_px = p2IndexOfIC(inner, "px") != null;
        if (has_pct && !has_px) {
            let clean: std.ArrayListUnmanaged(u8) = .empty;
            for (c of inner) { if (c != '%') clean.append(alloc, c) catch {}; }
            if (v := p2EvalSimpleMath(clean.items)) return p2Concat2(alloc, p2FmtNum6(alloc, v), "%");
        }
        if (has_px) {
            let clean: std.ArrayListUnmanaged(u8) = .empty;
            let ci: usize = 0;
            while (ci < inner.len) {
                if (ci + 2 <= inner.len && p2EqlIC(inner[ci .. ci + 2], "px")) { ci += 2; continue; }
                clean.append(alloc, inner[ci]) catch {};
                ci += 1;
            }
            if (v := p2EvalSimpleMath(clean.items)) return p2Concat2(alloc, p2FmtNum6(alloc, v), "px");
        }
        return std.fmt.allocPrint(alloc, "calc({s})", .{ inner }) catch "calc()";
    }
    return tl;
}

// =========================================================================
// 6. Color, Text, Border-Image & Default Longhands
// =========================================================================

fn p2ReplaceWordIC(alloc: std.mem.Allocator, s: []const u8, word: []const u8, repl: []const u8): []const u8 {
    if (s.len < word.len) return s;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    let changed = false;
    while (i < s.len) {
        const left_ok = (i == 0) || !p2IsIdentChar(s[i - 1]);
        if (left_ok && i + word.len <= s.len && p2EqlIC(s[i .. i + word.len], word)) {
            const right_ok = (i + word.len == s.len) || !p2IsIdentChar(s[i + word.len]);
            if (right_ok) {
                out.appendSlice(alloc, repl) catch {};
                i += word.len;
                changed = true;
                continue;
            }
        }
        out.append(alloc, s[i]) catch {};
        i += 1;
    }
    return if (changed) out.items else s;
}

fn p2HasWordIC(s: []const u8, word: []const u8): bool {
    if (s.len < word.len) return false;
    let i: usize = 0;
    while (i + word.len <= s.len) : (i += 1) {
        const left_ok = (i == 0) || !p2IsIdentChar(s[i - 1]);
        if (left_ok && p2EqlIC(s[i .. i + word.len], word)) {
            const right_ok = (i + word.len == s.len) || !p2IsIdentChar(s[i + word.len]);
            if (right_ok) return true;
        }
    }
    return false;
}

fn p2ProcessColorAndTextProps(p: *P2Ctx) {
    if (p2EqlIC(p2Trim(p2MapGet(p.*, p.cmap, "text-align")), "match-parent")) {
        let resolved_align: []const u8 = "start";
        const pe = p2GetPropStr(p.ctx, p.element, "parentElement");
        defer JS_FreeValue(p.ctx, pe);
        if (p2IsValidObj(pe)) {
            const p_map = p2CollectRawComputedMapReadonly(p.*, pe, "");
            defer JS_FreeValue(p.ctx, p_map);
            const p_align_raw = p2Trim(p2MapGet(p.*, p_map, "text-align"));
            const p_align = if (p_align_raw.len > 0) p2ToLowerAlloc(p.alloc, p_align_raw) else "start";
            if (std.mem.eql(u8, p_align, "start") || std.mem.eql(u8, p_align, "match-parent")) resolved_align = "left"
            else if (std.mem.eql(u8, p_align, "end")) resolved_align = "right"
            else resolved_align = p_align;
        }
        p2MapSet(p.*, p.cmap, "text-align", resolved_align);
    }

    const raw_col_get = p2Trim(p2MapGet(p.*, p.cmap, "color"));
    const raw_col = if (raw_col_get.len > 0) raw_col_get else "rgb(0, 0, 0)";
    const resolved_col = p2ResolveSysColorForScheme(p.alloc, p2IsDarkColorScheme(p.*), raw_col);
    let el_color: []const u8 = "rgb(0, 0, 0)";
    if (p2IndexOfIC(resolved_col, "currentcolor") != null) {
        let parent_color: []const u8 = "rgb(0, 0, 0)";
        let cur_p = p2GetPropStr(p.ctx, p.element, "parentElement");
        while (p2IsValidObj(cur_p)) {
            const p_map = p2CollectRawComputedMapReadonly(p.*, cur_p, "");
            const p_col = p2Trim(p2MapGet(p.*, p_map, "color"));
            const p_cs = p2Trim(p2MapGet(p.*, p_map, "color-scheme"));
            JS_FreeValue(p.ctx, p_map);
            if (p_col.len > 0) {
                const p_dark = if (p_cs.len > 0) p2HasWordIC(p_cs, "dark") && !p2HasWordIC(p_cs, "light") else p2IsDarkColorScheme(p.*);
                const p_sys = p2ResolveSysColorForScheme(p.alloc, p_dark, p_col);
                if (!p2EqlIC(p_sys, "currentcolor")) {
                    const p_norm = p2NormCol(p.*, p_sys);
                    if (!p2EqlIC(p_norm, "currentcolor")) {
                        parent_color = p.alloc.dupe(u8, p_norm) catch "rgb(0, 0, 0)";
                        break;
                    }
                }
            }
            const nxt_p = p2GetPropStr(p.ctx, cur_p, "parentElement");
            JS_FreeValue(p.ctx, cur_p);
            cur_p = nxt_p;
        }
        JS_FreeValue(p.ctx, cur_p);
        if (p2EqlIC(resolved_col, "currentcolor")) {
            el_color = parent_color;
        } else {
            el_color = p2NormCol(p.*, p2ReplaceWordIC(p.alloc, resolved_col, "currentcolor", parent_color));
        }
    } else {
        el_color = p2NormCol(p.*, resolved_col);
    }
    p.el_color = el_color;
    p2MapSet(p.*, p.cmap, "color", el_color);

    const col_props: [13][]const u8 = [
        "text-decoration-color", "text-emphasis-color", "outline-color", "background-color",
        "border-top-color", "border-right-color", "border-bottom-color", "border-left-color",
        "column-rule-color", "row-rule-color", "rule-color", "flood-color", "lighting-color",
    ];
    for (ck of col_props) {
        const cv = p2Trim(p2MapGet(p.*, p.cmap, ck));
        const cv_low = p2ToLowerAlloc(p.alloc, cv);
        if (std.mem.eql(u8, ck, "background-color") && (cv.len == 0 || std.mem.eql(u8, cv_low, "transparent"))) {
            p2MapSet(p.*, p.cmap, ck, "rgba(0, 0, 0, 0)");
        } else if (std.mem.eql(u8, ck, "flood-color") && (cv.len == 0 || std.mem.eql(u8, cv_low, "initial") || std.mem.eql(u8, cv_low, "revert") || std.mem.eql(u8, cv_low, "revert-layer"))) {
            p2MapSet(p.*, p.cmap, ck, "rgb(0, 0, 0)");
        } else if (std.mem.eql(u8, ck, "lighting-color") && (cv.len == 0 || std.mem.eql(u8, cv_low, "initial") || std.mem.eql(u8, cv_low, "revert") || std.mem.eql(u8, cv_low, "revert-layer"))) {
            p2MapSet(p.*, p.cmap, ck, "rgb(255, 255, 255)");
        } else if (std.mem.eql(u8, ck, "outline-color") && (cv.len == 0 || std.mem.eql(u8, cv_low, "auto"))) {
            const os_raw = p2Trim(p2MapGet(p.*, p.cmap, "outline-style"));
            const os = if (os_raw.len > 0) os_raw else "none";
            p2MapSet(p.*, p.cmap, ck, if (p2EqlIC(os, "auto")) "auto" else el_color);
        } else if (std.mem.eql(u8, ck, "outline-color") && std.mem.eql(u8, cv_low, "invert")) {
            p2MapSet(p.*, p.cmap, ck, "invert");
        } else if (cv.len == 0 || std.mem.eql(u8, cv_low, "currentcolor")) {
            p2MapSet(p.*, p.cmap, ck, el_color);
        } else {
            const cv_with_cur = p2ReplaceWordIC(p.alloc, cv, "currentcolor", el_color);
            p2MapSet(p.*, p.cmap, ck, p2NormCol(p.*, cv_with_cur));
        }
    }

    const cc_raw = p2Trim(p2MapGet(p.*, p.cmap, "caret-color"));
    if (cc_raw.len == 0 || p2EqlIC(cc_raw, "initial")) {
        p2MapSet(p.*, p.cmap, "caret-color", el_color);
    } else {
        let cc_toks = p2SplitTopLevelWs(p.alloc, cc_raw);
        let cc_len = cc_toks.len;
        if (cc_len == 2 && p2EqlIC(cc_toks[1], "auto")) cc_len = 1;
        let out_cc: std.ArrayListUnmanaged([]const u8) = .empty;
        let ci: usize = 0;
        while (ci < cc_len) : (ci += 1) {
            const t = cc_toks[ci];
            if (p2EqlIC(t, "auto") || p2EqlIC(t, "currentcolor")) {
                out_cc.append(p.alloc, el_color) catch {};
            } else {
                out_cc.append(p.alloc, p2NormCol(p.*, t)) catch {};
            }
        }
        p2MapSet(p.*, p.cmap, "caret-color", p2JoinSlices(p.alloc, out_cc.items, " "));
    }

    const wm_raw = p2Trim(p2MapGet(p.*, p.cmap, "writing-mode"));
    let wm = if (wm_raw.len > 0) p2ToLowerAlloc(p.alloc, wm_raw) else "horizontal-tb";
    if (std.mem.eql(u8, wm, "lr") || std.mem.eql(u8, wm, "lr-tb") || std.mem.eql(u8, wm, "rl") || std.mem.eql(u8, wm, "rl-tb")) {
        wm = "horizontal-tb";
        p2MapSet(p.*, p.cmap, "writing-mode", wm);
    } else if (std.mem.eql(u8, wm, "tb") || std.mem.eql(u8, wm, "tb-rl")) {
        wm = "vertical-rl";
        p2MapSet(p.*, p.cmap, "writing-mode", wm);
    }

    const tcu_raw = p2ToLowerAlloc(p.alloc, p2Trim(p2MapGet(p.*, p.cmap, "text-combine-upright")));
    if (std.mem.eql(u8, tcu_raw, "digits")) {
        p2MapSet(p.*, p.cmap, "text-combine-upright", "digits 2");
    } else if (p2StartsWith(tcu_raw, "digits")) {
        const rest = p2Trim(tcu_raw[6..]);
        if (rest.len == 1 && rest[0] >= '2' && rest[0] <= '4') {
            p2MapSet(p.*, p.cmap, "text-combine-upright", p2Concat2(p.alloc, "digits ", rest));
        } else if (rest.len == 2 && rest[0] == '+' && rest[1] >= '2' && rest[1] <= '4') {
            p2MapSet(p.*, p.cmap, "text-combine-upright", p2Concat2(p.alloc, "digits ", rest[1..2]));
        } else if (p2StartsWith(rest, "calc(") && rest[rest.len - 1] == ')') {
            if (v := p2EvalSimpleMath(rest[5 .. rest.len - 1])) {
                if (@floor(v) == v && v >= 2.0 && v <= 4.0) {
                    const vi: i64 = @intFromFloat(v);
                    p2MapSet(p.*, p.cmap, "text-combine-upright", p2Concat2(p.alloc, "digits ", p2FmtInt(p.alloc, vi)));
                }
            }
        }
    }

    if (p2EqlIC(p2Trim(p2MapGet(p.*, p.cmap, "text-orientation")), "sideways-right")) {
        p2MapSet(p.*, p.cmap, "text-orientation", "sideways");
    }

    const tes = p2ToLowerAlloc(p.alloc, p2Trim(p2MapGet(p.*, p.cmap, "text-emphasis-style")));
    if (p2StartsWith(wm, "vertical")) {
        if (std.mem.eql(u8, tes, "filled")) p2MapSet(p.*, p.cmap, "text-emphasis-style", "sesame")
        else if (std.mem.eql(u8, tes, "open")) p2MapSet(p.*, p.cmap, "text-emphasis-style", "open sesame");
    } else {
        if (std.mem.eql(u8, tes, "filled")) p2MapSet(p.*, p.cmap, "text-emphasis-style", "circle")
        else if (std.mem.eql(u8, tes, "open")) p2MapSet(p.*, p.cmap, "text-emphasis-style", "open circle");
    }

    if (p2EqlIC(p2Trim(p2MapGet(p.*, p.cmap, "text-justify")), "distribute")) {
        p2MapSet(p.*, p.cmap, "text-justify", "inter-character");
    }

    const is_ahem = p2MapFontIsAhem(p.ctx, p.global_obj, p.alloc, p.cmap, true);
    if (is_ahem) {
        p.ch_unit = p.font_size;
        p.ex_unit = p.font_size * 0.8;
    } else {
        const tty_v = p2GetPropStr(p.ctx, p.global_obj, "__capsurf_tty_cell_w");
        defer JS_FreeValue(p.ctx, tty_v);
        if (cw := p2JsToF64Opt(p.ctx, tty_v)) {
            p.ch_unit = if (cw > 0.0) cw else 8.0;
        } else {
            p.ch_unit = 8.0;
        }
        p.ex_unit = p.font_size * 0.5;
    }

    const tdi_raw = p2Trim(p2MapGet(p.*, p.cmap, "text-decoration-inset"));
    if (tdi_raw.len > 0 && !p2EqlIC(tdi_raw, "auto")) {
        const tdi_parts = p2SplitTopLevelWs(p.alloc, tdi_raw);
        let tdi_toks: std.ArrayListUnmanaged([]const u8) = .empty;
        for (part of tdi_parts) {
            tdi_toks.append(p.alloc, p2EvalLinLenPctTok(p.*, part)) catch {};
        }
        if (tdi_toks.items.len == 2 && std.mem.eql(u8, tdi_toks.items[0], tdi_toks.items[1])) {
            tdi_toks.items.len = 1;
        }
        p2MapSet(p.*, p.cmap, "text-decoration-inset", p2JoinSlices(p.alloc, tdi_toks.items, " "));
    }

    const tdt_raw = p2Trim(p2MapGet(p.*, p.cmap, "text-decoration-thickness"));
    if (tdt_raw.len > 0 && !p2EqlIC(tdt_raw, "auto") && !p2EqlIC(tdt_raw, "from-font")) {
        p2MapSet(p.*, p.cmap, "text-decoration-thickness", p2EvalLinLenPctTok(p.*, tdt_raw));
    }

    const tuo_raw = p2Trim(p2MapGet(p.*, p.cmap, "text-underline-offset"));
    if (tuo_raw.len > 0 && !p2EqlIC(tuo_raw, "auto")) {
        p2MapSet(p.*, p.cmap, "text-underline-offset", p2EvalLinLenPctTok(p.*, tuo_raw));
    }
}

fn p2IsGradientPrefix(s: []const u8): bool {
    const prefixes: [6][]const u8 = [
        "linear-gradient(", "radial-gradient(", "conic-gradient(",
        "repeating-linear-gradient(", "repeating-radial-gradient(", "repeating-conic-gradient(",
    ];
    for (pr of prefixes) {
        if (p2StartsWithIC(s, pr)) return true;
    }
    return false;
}

fn p2StripUnitlessMathFnArgs(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (p2IndexOfIC(s, "sign(") == null && p2IndexOfIC(s, "abs(") == null && p2IndexOfIC(s, "progress(") == null) {
        return s;
    }
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        const boundary = i == 0 || !p2IsIdentChar(s[i - 1]);
        let fn_len: usize = 0;
        if (boundary) {
            if (p2StartsWithIC(s[i..], "sign(")) fn_len = 5
            else if (p2StartsWithIC(s[i..], "abs(")) fn_len = 4
            else if (p2StartsWithIC(s[i..], "progress(")) fn_len = 9;
        }
        if (fn_len > 0) {
            let j = i + fn_len;
            let depth: i32 = 1;
            while (j < s.len && depth > 0) : (j += 1) {
                if (s[j] == '(') depth += 1
                else if (s[j] == ')') depth -= 1;
            }
            out.append(alloc, '0') catch {};
            i = j;
            continue;
        }
        out.append(alloc, s[i]) catch {};
        i += 1;
    }
    return out.items;
}

fn p2HasAnyCssLengthUnit(s: []const u8): bool {
    const units: [14][]const u8 = [ "px", "em", "rem", "pt", "pc", "in", "cm", "mm", "q", "vw", "vh", "ch", "lh", "%" ];
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (p2IsDigit(s[i]) || s[i] == '.') {
            if (i + 1 < s.len && s[i + 1] == '%') return true;
            for (u of units) {
                if (i + 1 + u.len <= s.len && p2EqlIC(s[i + 1 .. i + 1 + u.len], u)) {
                    if (std.mem.eql(u8, u, "%") || i + 1 + u.len == s.len || !p2IsIdentChar(s[i + 1 + u.len])) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

fn p2PopFourSides(items: *std.ArrayListUnmanaged([]const u8)) {
    if (items.items.len == 4 && std.mem.eql(u8, items.items[1], items.items[3])) items.items.len = 3;
    if (items.items.len == 3 && std.mem.eql(u8, items.items[0], items.items[2])) items.items.len = 2;
    if (items.items.len == 2 && std.mem.eql(u8, items.items[0], items.items[1])) items.items.len = 1;
}

fn p2ProcessBorderImageProps(p: P2Ctx) {
    const bis_keys: [2][]const u8 = [ "border-image-source", "mask-border-source" ];
    for (k of bis_keys) {
        const raw = p2Trim(p2MapGet(p, p.cmap, k));
        if (raw.len > 0 && p2IsGradientPrefix(raw)) {
            const g = p2EvalGradientComputed(p, raw);
            p2MapSet(p, p.cmap, k, p2ReplaceWordIC(p.alloc, g, "currentcolor", p.el_color));
        } else if (raw.len > 0 && p2StartsWithIC(raw, "url(")) {
            p2MapSet(p, p.cmap, k, p2ResolveComputedUrlString(p, raw));
        }
    }

    const biw_keys: [2][]const u8 = [ "border-image-width", "mask-border-width" ];
    for (k of biw_keys) {
        const raw = p2Trim(p2MapGet(p, p.cmap, k));
        if (raw.len > 0 && !std.mem.eql(u8, raw, "1") && !std.mem.eql(u8, raw, "0")) {
            const toks = p2SplitTopLevelWs(p.alloc, raw);
            let out: std.ArrayListUnmanaged([]const u8) = .empty;
            for (t of toks) {
                const tl = p2ToLowerAlloc(p.alloc, t);
                if (std.mem.eql(u8, tl, "auto") || p2IsSimpleNumber(tl)) {
                    out.append(p.alloc, tl) catch {};
                } else {
                    const ev = p2EvalLinLenPctTok(p, t);
                    out.append(p.alloc, if (p2IsNegPx(ev)) "0px" else ev) catch {};
                }
            }
            p2PopFourSides(&out);
            p2MapSet(p, p.cmap, k, p2JoinSlices(p.alloc, out.items, " "));
        }
    }

    const bio_keys: [2][]const u8 = [ "border-image-outset", "mask-border-outset" ];
    for (k of bio_keys) {
        const raw = p2Trim(p2MapGet(p, p.cmap, k));
        if (raw.len > 0 && !std.mem.eql(u8, raw, "0")) {
            const toks = p2SplitTopLevelWs(p.alloc, raw);
            let out: std.ArrayListUnmanaged([]const u8) = .empty;
            for (t of toks) {
                let tc = t;
                while (tc.len > 0 && tc[tc.len - 1] == ';') tc = tc[0 .. tc.len - 1];
                let op: i32 = 0;
                for (ch of tc) { if (ch == '(') op += 1; else if (ch == ')' && op > 0) op -= 1; }
                if (op > 0) {
                    let ebuf: std.ArrayListUnmanaged(u8) = .empty;
                    ebuf.appendSlice(p.alloc, tc) catch {};
                    let oi: i32 = 0;
                    while (oi < op) : (oi += 1) ebuf.append(p.alloc, ')') catch {};
                    tc = ebuf.items;
                }
                const tl = p2ToLowerAlloc(p.alloc, tc);
                if (p2IsSimpleNumber(tl)) {
                    out.append(p.alloc, tl) catch {};
                    continue;
                }
                const pre = p2EvalSignCalls(p, tc);
                const pre_l = p2ToLowerAlloc(p.alloc, pre);
                if (p2IsSimpleNumber(pre_l)) {
                    out.append(p.alloc, pre_l) catch {};
                    continue;
                }
                const has_outer_len = p2HasAnyCssLengthUnit(p2StripUnitlessMathFnArgs(p.alloc, pre_l));
                let handled = false;
                if (p2IsCalcMinMaxClamp(pre_l)) {
                    if (!has_outer_len) {
                        if (v := p2EvalCssLengthExpr(p, pre, 0.0, p.font_size)) {
                            out.append(p.alloc, p2FmtNum6(p.alloc, if (v < 0.0) 0.0 else v)) catch {};
                            handled = true;
                        }
                    }
                }
                if (!handled) {
                    const ev = p2EvalLinLenPctTok(p, pre);
                    if (!has_outer_len && p2EndsWith(ev, "px")) {
                        const num_part = ev[0 .. ev.len - 2];
                        if (v := p2ParseF64(num_part)) {
                            out.append(p.alloc, if (v < 0.0) "0" else num_part) catch {};
                        } else {
                            out.append(p.alloc, if (p2IsNegPx(ev)) "0" else ev) catch {};
                        }
                    } else {
                        out.append(p.alloc, if (p2IsNegPx(ev)) "0px" else ev) catch {};
                    }
                }
            }
            p2PopFourSides(&out);
            p2MapSet(p, p.cmap, k, p2JoinSlices(p.alloc, out.items, " "));
        }
    }

    const bis_slice_keys: [2][]const u8 = [ "border-image-slice", "mask-border-slice" ];
    for (k of bis_slice_keys) {
        const raw = p2Trim(p2MapGet(p, p.cmap, k));
        if (raw.len > 0 && !std.mem.eql(u8, raw, "100%") && !std.mem.eql(u8, raw, "0")) {
            const toks = p2SplitTopLevelWs(p.alloc, raw);
            let out: std.ArrayListUnmanaged([]const u8) = .empty;
            for (t of toks) {
                const tl = p2ToLowerAlloc(p.alloc, t);
                if (std.mem.eql(u8, tl, "fill") || p2IsSimpleNumber(tl) ||
                    (p2EndsWith(tl, "%") && p2IsSimpleNumber(tl[0 .. tl.len - 1]))) {
                    out.append(p.alloc, tl) catch {};
                    continue;
                }
                if (p2IsCalcMinMaxClamp(tl)) {
                    const pre = p2EvalSignCalls(p, tl);
                    if (p2IndexOfChar(pre, '%') != null) {
                        out.append(p.alloc, p2EvalLinLenPctTok(p, pre)) catch {};
                        continue;
                    }
                    if (v := p2EvalCssLengthExpr(p, pre, 0.0, p.font_size)) {
                        out.append(p.alloc, p2FmtNum6(p.alloc, if (v < 0.0) 0.0 else v)) catch {};
                        continue;
                    }
                }
                out.append(p.alloc, tl) catch {};
            }
            p2MapSet(p, p.cmap, k, p2JoinSlices(p.alloc, out.items, " "));
        }
    }
}

const P2DefaultEntry = struct {
    k: []const u8,
    v: []const u8,
};

const P2_TEXT_DECOR_DEFS: [265]P2DefaultEntry = [
    P2DefaultEntry{ k: "text-decoration-line", v: "none" },
    P2DefaultEntry{ k: "text-decoration-style", v: "solid" },
    P2DefaultEntry{ k: "text-emphasis-position", v: "auto" },
    P2DefaultEntry{ k: "text-emphasis-style", v: "none" },
    P2DefaultEntry{ k: "text-underline-position", v: "auto" },
    P2DefaultEntry{ k: "text-decoration-skip-ink", v: "auto" },
    P2DefaultEntry{ k: "border-collapse", v: "separate" },
    P2DefaultEntry{ k: "border-spacing", v: "0px" },
    P2DefaultEntry{ k: "caption-side", v: "top" },
    P2DefaultEntry{ k: "empty-cells", v: "show" },
    P2DefaultEntry{ k: "table-layout", v: "auto" },
    P2DefaultEntry{ k: "unicode-bidi", v: "normal" },
    P2DefaultEntry{ k: "writing-mode", v: "horizontal-tb" },
    P2DefaultEntry{ k: "clip", v: "auto" },
    P2DefaultEntry{ k: "mask-border-mode", v: "alpha" },
    P2DefaultEntry{ k: "border-image-outset", v: "0" },
    P2DefaultEntry{ k: "border-image-repeat", v: "stretch" },
    P2DefaultEntry{ k: "border-image-slice", v: "100%" },
    P2DefaultEntry{ k: "border-image-source", v: "none" },
    P2DefaultEntry{ k: "border-image-width", v: "1" },
    P2DefaultEntry{ k: "border-top-style", v: "none" },
    P2DefaultEntry{ k: "border-right-style", v: "none" },
    P2DefaultEntry{ k: "border-bottom-style", v: "none" },
    P2DefaultEntry{ k: "border-left-style", v: "none" },
    P2DefaultEntry{ k: "border-top-left-radius", v: "0px" },
    P2DefaultEntry{ k: "border-top-right-radius", v: "0px" },
    P2DefaultEntry{ k: "border-bottom-right-radius", v: "0px" },
    P2DefaultEntry{ k: "border-bottom-left-radius", v: "0px" },
    P2DefaultEntry{ k: "min-block-size", v: "auto" },
    P2DefaultEntry{ k: "min-inline-size", v: "auto" },
    P2DefaultEntry{ k: "max-block-size", v: "none" },
    P2DefaultEntry{ k: "max-inline-size", v: "none" },
    P2DefaultEntry{ k: "inset-block-start", v: "auto" },
    P2DefaultEntry{ k: "inset-block-end", v: "auto" },
    P2DefaultEntry{ k: "inset-inline-start", v: "auto" },
    P2DefaultEntry{ k: "inset-inline-end", v: "auto" },
    P2DefaultEntry{ k: "border-block-start-style", v: "none" },
    P2DefaultEntry{ k: "border-block-end-style", v: "none" },
    P2DefaultEntry{ k: "border-inline-start-style", v: "none" },
    P2DefaultEntry{ k: "border-inline-end-style", v: "none" },
    P2DefaultEntry{ k: "border-start-start-radius", v: "0px" },
    P2DefaultEntry{ k: "border-start-end-radius", v: "0px" },
    P2DefaultEntry{ k: "border-end-start-radius", v: "0px" },
    P2DefaultEntry{ k: "border-end-end-radius", v: "0px" },
    P2DefaultEntry{ k: "overscroll-behavior-block", v: "auto" },
    P2DefaultEntry{ k: "overscroll-behavior-inline", v: "auto" },
    P2DefaultEntry{ k: "overscroll-behavior-x", v: "auto" },
    P2DefaultEntry{ k: "overscroll-behavior-y", v: "auto" },
    P2DefaultEntry{ k: "align-items", v: "normal" },
    P2DefaultEntry{ k: "align-self", v: "auto" },
    P2DefaultEntry{ k: "justify-self", v: "auto" },
    P2DefaultEntry{ k: "justify-items", v: "legacy" },
    P2DefaultEntry{ k: "row-gap", v: "normal" },
    P2DefaultEntry{ k: "column-gap", v: "normal" },
    P2DefaultEntry{ k: "block-ellipsis", v: "no-ellipsis" },
    P2DefaultEntry{ k: "continue", v: "normal" },
    P2DefaultEntry{ k: "max-lines", v: "auto" },
    P2DefaultEntry{ k: "width", v: "auto" },
    P2DefaultEntry{ k: "height", v: "auto" },
    P2DefaultEntry{ k: "align-content", v: "normal" },
    P2DefaultEntry{ k: "justify-content", v: "normal" },
    P2DefaultEntry{ k: "order", v: "0" },
    P2DefaultEntry{ k: "font-language-override", v: "normal" },
    P2DefaultEntry{ k: "font-optical-sizing", v: "auto" },
    P2DefaultEntry{ k: "font-palette", v: "normal" },
    P2DefaultEntry{ k: "font-variant-emoji", v: "normal" },
    P2DefaultEntry{ k: "font-variant-position", v: "normal" },
    P2DefaultEntry{ k: "anchor-name", v: "none" },
    P2DefaultEntry{ k: "anchor-scope", v: "none" },
    P2DefaultEntry{ k: "position-anchor", v: "normal" },
    P2DefaultEntry{ k: "position-area", v: "none" },
    P2DefaultEntry{ k: "position-try-order", v: "normal" },
    P2DefaultEntry{ k: "position-try-fallbacks", v: "none" },
    P2DefaultEntry{ k: "position-visibility", v: "anchors-visible" },
    P2DefaultEntry{ k: "page", v: "auto" },
    P2DefaultEntry{ k: "image-orientation", v: "from-image" },
    P2DefaultEntry{ k: "image-rendering", v: "auto" },
    P2DefaultEntry{ k: "image-resolution", v: "1dppx" },
    P2DefaultEntry{ k: "object-fit", v: "fill" },
    P2DefaultEntry{ k: "object-view-box", v: "none" },
    P2DefaultEntry{ k: "overlay", v: "none" },
    P2DefaultEntry{ k: "object-position", v: "50% 50%" },
    P2DefaultEntry{ k: "shape-outside", v: "none" },
    P2DefaultEntry{ k: "border-shape", v: "none" },
    P2DefaultEntry{ k: "border-clip", v: "normal" },
    P2DefaultEntry{ k: "box-shadow-blur", v: "0px" },
    P2DefaultEntry{ k: "box-shadow-color", v: "currentcolor" },
    P2DefaultEntry{ k: "box-shadow-offset", v: "0px" },
    P2DefaultEntry{ k: "box-shadow-position", v: "outset" },
    P2DefaultEntry{ k: "box-shadow-spread", v: "0px" },
    P2DefaultEntry{ k: "shape-margin", v: "0px" },
    P2DefaultEntry{ k: "shape-image-threshold", v: "0" },
    P2DefaultEntry{ k: "accent-color", v: "auto" },
    P2DefaultEntry{ k: "cx", v: "0px" },
    P2DefaultEntry{ k: "cy", v: "0px" },
    P2DefaultEntry{ k: "x", v: "0px" },
    P2DefaultEntry{ k: "y", v: "0px" },
    P2DefaultEntry{ k: "r", v: "0px" },
    P2DefaultEntry{ k: "rx", v: "auto" },
    P2DefaultEntry{ k: "ry", v: "auto" },
    P2DefaultEntry{ k: "d", v: "none" },
    P2DefaultEntry{ k: "alignment-baseline", v: "baseline" },
    P2DefaultEntry{ k: "baseline-shift", v: "baseline" },
    P2DefaultEntry{ k: "clear", v: "none" },
    P2DefaultEntry{ k: "float", v: "none" },
    P2DefaultEntry{ k: "column-count", v: "auto" },
    P2DefaultEntry{ k: "column-fill", v: "balance" },
    P2DefaultEntry{ k: "column-rule-style", v: "none" },
    P2DefaultEntry{ k: "column-rule-width", v: "3px" },
    P2DefaultEntry{ k: "row-rule-style", v: "none" },
    P2DefaultEntry{ k: "row-rule-width", v: "3px" },
    P2DefaultEntry{ k: "rule-style", v: "none" },
    P2DefaultEntry{ k: "rule-width", v: "3px" },
    P2DefaultEntry{ k: "column-span", v: "none" },
    P2DefaultEntry{ k: "column-width", v: "auto" },
    P2DefaultEntry{ k: "column-height", v: "auto" },
    P2DefaultEntry{ k: "column-wrap", v: "auto" },
    P2DefaultEntry{ k: "caret-shape", v: "auto" },
    P2DefaultEntry{ k: "nav-down", v: "auto" },
    P2DefaultEntry{ k: "nav-left", v: "auto" },
    P2DefaultEntry{ k: "nav-right", v: "auto" },
    P2DefaultEntry{ k: "nav-up", v: "auto" },
    P2DefaultEntry{ k: "margin-trim", v: "none" },
    P2DefaultEntry{ k: "font-size-adjust", v: "none" },
    P2DefaultEntry{ k: "font-synthesis", v: "weight style small-caps position" },
    P2DefaultEntry{ k: "math-depth", v: "0" },
    P2DefaultEntry{ k: "math-style", v: "normal" },
    P2DefaultEntry{ k: "font-synthesis-weight", v: "auto" },
    P2DefaultEntry{ k: "font-synthesis-style", v: "auto" },
    P2DefaultEntry{ k: "font-synthesis-small-caps", v: "auto" },
    P2DefaultEntry{ k: "font-synthesis-position", v: "auto" },
    P2DefaultEntry{ k: "font-variant-caps", v: "normal" },
    P2DefaultEntry{ k: "font-variant-east-asian", v: "normal" },
    P2DefaultEntry{ k: "font-variant-ligatures", v: "normal" },
    P2DefaultEntry{ k: "font-variant-numeric", v: "normal" },
    P2DefaultEntry{ k: "font-variation-settings", v: "normal" },
    P2DefaultEntry{ k: "overflow-clip-margin", v: "0px" },
    P2DefaultEntry{ k: "scroll-marker-group", v: "none" },
    P2DefaultEntry{ k: "aspect-ratio", v: "auto" },
    P2DefaultEntry{ k: "box-sizing", v: "content-box" },
    P2DefaultEntry{ k: "max-height", v: "none" },
    P2DefaultEntry{ k: "max-width", v: "none" },
    P2DefaultEntry{ k: "min-height", v: "auto" },
    P2DefaultEntry{ k: "min-width", v: "auto" },
    P2DefaultEntry{ k: "ruby-align", v: "space-around" },
    P2DefaultEntry{ k: "ruby-position", v: "alternate" },
    P2DefaultEntry{ k: "ruby-merge", v: "separate" },
    P2DefaultEntry{ k: "ruby-overhang", v: "auto" },
    P2DefaultEntry{ k: "grid-auto-columns", v: "auto" },
    P2DefaultEntry{ k: "grid-auto-flow", v: "row" },
    P2DefaultEntry{ k: "grid-auto-rows", v: "auto" },
    P2DefaultEntry{ k: "flow-tolerance", v: "normal" },
    P2DefaultEntry{ k: "grid-lanes-direction", v: "normal" },
    P2DefaultEntry{ k: "grid-lanes-pack", v: "normal" },
    P2DefaultEntry{ k: "grid-column-end", v: "auto" },
    P2DefaultEntry{ k: "grid-column-start", v: "auto" },
    P2DefaultEntry{ k: "grid-row-end", v: "auto" },
    P2DefaultEntry{ k: "grid-row-start", v: "auto" },
    P2DefaultEntry{ k: "grid-template-areas", v: "none" },
    P2DefaultEntry{ k: "grid-template-columns", v: "none" },
    P2DefaultEntry{ k: "grid-template-rows", v: "none" },
    P2DefaultEntry{ k: "animation-delay", v: "0s" },
    P2DefaultEntry{ k: "animation-direction", v: "normal" },
    P2DefaultEntry{ k: "animation-duration", v: "0s" },
    P2DefaultEntry{ k: "animation-fill-mode", v: "none" },
    P2DefaultEntry{ k: "animation-iteration-count", v: "1" },
    P2DefaultEntry{ k: "animation-name", v: "none" },
    P2DefaultEntry{ k: "animation-play-state", v: "running" },
    P2DefaultEntry{ k: "animation-timing-function", v: "ease" },
    P2DefaultEntry{ k: "transition-delay", v: "0s" },
    P2DefaultEntry{ k: "transition-duration", v: "0s" },
    P2DefaultEntry{ k: "transition-property", v: "all" },
    P2DefaultEntry{ k: "transition-timing-function", v: "ease" },
    P2DefaultEntry{ k: "appearance", v: "none" },
    P2DefaultEntry{ k: "cursor", v: "auto" },
    P2DefaultEntry{ k: "outline-offset", v: "0px" },
    P2DefaultEntry{ k: "outline-style", v: "none" },
    P2DefaultEntry{ k: "outline-width", v: "3px" },
    P2DefaultEntry{ k: "resize", v: "none" },
    P2DefaultEntry{ k: "user-select", v: "auto" },
    P2DefaultEntry{ k: "overflow-block", v: "visible" },
    P2DefaultEntry{ k: "overflow-inline", v: "visible" },
    P2DefaultEntry{ k: "text-overflow", v: "clip" },
    P2DefaultEntry{ k: "scrollbar-color", v: "auto" },
    P2DefaultEntry{ k: "scrollbar-gutter", v: "auto" },
    P2DefaultEntry{ k: "scrollbar-width", v: "auto" },
    P2DefaultEntry{ k: "will-change", v: "auto" },
    P2DefaultEntry{ k: "counter-increment", v: "none" },
    P2DefaultEntry{ k: "counter-reset", v: "none" },
    P2DefaultEntry{ k: "list-style-image", v: "none" },
    P2DefaultEntry{ k: "list-style-position", v: "outside" },
    P2DefaultEntry{ k: "list-style-type", v: "disc" },
    P2DefaultEntry{ k: "font-feature-settings", v: "normal" },
    P2DefaultEntry{ k: "font-kerning", v: "auto" },
    P2DefaultEntry{ k: "font-width", v: "100%" },
    P2DefaultEntry{ k: "font-style", v: "normal" },
    P2DefaultEntry{ k: "font-variant", v: "normal" },
    P2DefaultEntry{ k: "font-weight", v: "400" },
    P2DefaultEntry{ k: "hyphens", v: "manual" },
    P2DefaultEntry{ k: "letter-spacing", v: "normal" },
    P2DefaultEntry{ k: "line-break", v: "auto" },
    P2DefaultEntry{ k: "line-height", v: "normal" },
    P2DefaultEntry{ k: "overflow-wrap", v: "normal" },
    P2DefaultEntry{ k: "tab-size", v: "8" },
    P2DefaultEntry{ k: "text-align", v: "start" },
    P2DefaultEntry{ k: "text-align-all", v: "start" },
    P2DefaultEntry{ k: "text-align-last", v: "auto" },
    P2DefaultEntry{ k: "text-indent", v: "0px" },
    P2DefaultEntry{ k: "text-justify", v: "auto" },
    P2DefaultEntry{ k: "text-transform", v: "none" },
    P2DefaultEntry{ k: "text-decoration-thickness", v: "auto" },
    P2DefaultEntry{ k: "text-underline-offset", v: "auto" },
    P2DefaultEntry{ k: "text-wrap-mode", v: "wrap" },
    P2DefaultEntry{ k: "text-wrap-style", v: "auto" },
    P2DefaultEntry{ k: "white-space-collapse", v: "collapse" },
    P2DefaultEntry{ k: "word-break", v: "normal" },
    P2DefaultEntry{ k: "word-spacing", v: "0px" },
    P2DefaultEntry{ k: "direction", v: "ltr" },
    P2DefaultEntry{ k: "clip-rule", v: "nonzero" },
    P2DefaultEntry{ k: "mask-image", v: "none" },
    P2DefaultEntry{ k: "mask-position", v: "0% 0%" },
    P2DefaultEntry{ k: "mask-origin", v: "border-box" },
    P2DefaultEntry{ k: "mask-clip", v: "border-box" },
    P2DefaultEntry{ k: "mask-mode", v: "match-source" },
    P2DefaultEntry{ k: "mask-border-source", v: "none" },
    P2DefaultEntry{ k: "mask-border-slice", v: "0" },
    P2DefaultEntry{ k: "mask-border-width", v: "auto" },
    P2DefaultEntry{ k: "mask-border-outset", v: "0" },
    P2DefaultEntry{ k: "mask-border-repeat", v: "stretch" },
    P2DefaultEntry{ k: "mask-type", v: "luminance" },
    P2DefaultEntry{ k: "mask-composite", v: "add" },
    P2DefaultEntry{ k: "mask-repeat", v: "repeat" },
    P2DefaultEntry{ k: "mask-size", v: "auto" },
    P2DefaultEntry{ k: "scroll-target-group", v: "none" },
    P2DefaultEntry{ k: "container-name", v: "none" },
    P2DefaultEntry{ k: "container-type", v: "normal" },
    P2DefaultEntry{ k: "initial-letter", v: "normal" },
    P2DefaultEntry{ k: "interpolate-size", v: "numeric-only" },
    P2DefaultEntry{ k: "box-decoration-break", v: "slice" },
    P2DefaultEntry{ k: "break-after", v: "auto" },
    P2DefaultEntry{ k: "break-before", v: "auto" },
    P2DefaultEntry{ k: "break-inside", v: "auto" },
    P2DefaultEntry{ k: "animation-composition", v: "replace" },
    P2DefaultEntry{ k: "animation-timeline", v: "auto" },
    P2DefaultEntry{ k: "orphans", v: "2" },
    P2DefaultEntry{ k: "widows", v: "2" },
    P2DefaultEntry{ k: "background-clip", v: "border-box" },
    P2DefaultEntry{ k: "background-origin", v: "padding-box" },
    P2DefaultEntry{ k: "background-attachment", v: "scroll" },
    P2DefaultEntry{ k: "background-size", v: "auto" },
    P2DefaultEntry{ k: "background-image", v: "none" },
    P2DefaultEntry{ k: "background-position-x", v: "0%" },
    P2DefaultEntry{ k: "background-position-y", v: "0%" },
    P2DefaultEntry{ k: "background-repeat", v: "repeat" },
    P2DefaultEntry{ k: "backface-visibility", v: "visible" },
    P2DefaultEntry{ k: "perspective", v: "none" },
    P2DefaultEntry{ k: "rotate", v: "none" },
    P2DefaultEntry{ k: "scale", v: "none" },
    P2DefaultEntry{ k: "transform", v: "none" },
    P2DefaultEntry{ k: "transform-box", v: "view-box" },
    P2DefaultEntry{ k: "transform-style", v: "flat" },
    P2DefaultEntry{ k: "translate", v: "none" },
    P2DefaultEntry{ k: "reading-flow", v: "normal" },
    P2DefaultEntry{ k: "reading-order", v: "0" },
    P2DefaultEntry{ k: "touch-action", v: "auto" },
];

// =========================================================================
// 7. Misc Layout, Filter & Font/Shadow Processors
// =========================================================================

fn p2EvalFilterArgNum(p: P2Ctx, raw_arg: []const u8, is_pct_clamped01: bool, is_non_neg: bool): []const u8 {
    let s = p2Trim(raw_arg);
    if (s.len == 0) return "1";
    if (p2IndexOfIC(s, "sign(") != null) s = p2EvalSignCalls(p, s);
    let is_pct = false;
    if (p2IsCalcMinMaxClamp(s)) {
        if (lp := p2IndexOfChar(s, '(')) {
            if (s.len > lp + 1 && s[s.len - 1] == ')') {
                const inner = p2Trim(s[lp + 1 .. s.len - 1]);
                if (p2IndexOfChar(inner, '%') != null) {
                    is_pct = true;
                    let rep: std.ArrayListUnmanaged(u8) = .empty;
                    for (c of inner) {
                        if (c == '%') rep.appendSlice(p.alloc, "px") catch {}
                        else rep.append(p.alloc, c) catch {};
                    }
                    const expr_px = p2Concat3(p.alloc, "calc(", rep.items, ")");
                    if (v := p2EvalCssLengthExpr(p, expr_px, 0.0, p.font_size)) {
                        let n = v / 100.0;
                        if (is_pct_clamped01) { if (n < 0.0) n = 0.0; if (n > 1.0) n = 1.0; }
                        else if (is_non_neg && n < 0.0) n = 0.0;
                        return p2FmtNum6(p.alloc, n);
                    }
                } else {
                    if (v := p2EvalCssLengthExpr(p, s, 0.0, p.font_size)) {
                        let n = v;
                        if (is_pct_clamped01) { if (n < 0.0) n = 0.0; if (n > 1.0) n = 1.0; }
                        else if (is_non_neg && n < 0.0) n = 0.0;
                        return p2FmtNum6(p.alloc, n);
                    }
                }
            }
        }
    }
    if (p2EndsWith(s, "%")) {
        is_pct = true;
        if (n0 := p2ParseF64(s[0 .. s.len - 1])) {
            let n = n0 / 100.0;
            if (is_pct_clamped01) { if (n < 0.0) n = 0.0; if (n > 1.0) n = 1.0; }
            else if (is_non_neg && n < 0.0) n = 0.0;
            return p2FmtNum6(p.alloc, n);
        }
    }
    if (n0 := p2ParseF64(s)) {
        let n = if (is_pct) (n0 / 100.0) else n0;
        if (is_pct_clamped01) { if (n < 0.0) n = 0.0; if (n > 1.0) n = 1.0; }
        else if (is_non_neg && n < 0.0) n = 0.0;
        return p2FmtNum6(p.alloc, n);
    }
    return raw_arg;
}

fn p2EvalFilterAngleDeg(p: P2Ctx, raw_arg: []const u8): []const u8 {
    const s = p2ToLowerAlloc(p.alloc, p2Trim(raw_arg));
    if (s.len == 0 || std.mem.eql(u8, s, "0")) return "0deg";
    if (nu := p2ParseNumberAndUnit(s)) {
        if (deg := p2AngleToDeg(nu.num, nu.unit)) {
            return p2Concat2(p.alloc, p2FmtNum6(p.alloc, deg), "deg");
        }
    }
    const expr = if (p2IndexOfIC(s, "sign(") != null) p2EvalSignCalls(p, raw_arg) else raw_arg;
    if (deg := p2EvalCssAngleDeg(p, expr)) {
        return p2Concat2(p.alloc, p2FmtNum6(p.alloc, deg), "deg");
    }
    return raw_arg;
}

fn p2EnsureUaUnicodeBidi(p: P2Ctx) {
    if (!p2MapHas(p, p.cmap, "unicode-bidi") && p2IsValidObj(p.element)) {
        const tag_val = p2GetPropStr(p.ctx, p.element, "localName");
        defer JS_FreeValue(p.ctx, tag_val);
        let tag_l = p2ToLowerAlloc(p.alloc, p2JsToStr(p.ctx, p.alloc, tag_val));
        if (tag_l.len == 0) {
            const tn_val = p2GetPropStr(p.ctx, p.element, "tagName");
            defer JS_FreeValue(p.ctx, tn_val);
            tag_l = p2ToLowerAlloc(p.alloc, p2JsToStr(p.ctx, p.alloc, tn_val));
        }
        let dir_l: []const u8 = "";
        const ga_fn = p2GetPropStr(p.ctx, p.element, "getAttribute");
        defer JS_FreeValue(p.ctx, ga_fn);
        if (JS_IsFunction(p.ctx, ga_fn)) {
            let dargs: [1]JSValue = [jsNewString(p.ctx, "dir")];
            defer JS_FreeValue(p.ctx, dargs[0]);
            const dv = JS_Call(p.ctx, ga_fn, p.element, 1, unsafe { @ptrCast(&dargs[0]) });
            if (jsIsException(dv)) {
                p2ClearEx(p.ctx);
            } else {
                defer JS_FreeValue(p.ctx, dv);
                if (!p2IsNullOrUndef(dv)) {
                    dir_l = p2ToLowerAlloc(p.alloc, p2JsToStr(p.ctx, p.alloc, dv));
                }
            }
        }
        let ua_bidi: []const u8 = "normal";
        if (std.mem.eql(u8, tag_l, "bdo")) {
            ua_bidi = "isolate-override";
        } else if (std.mem.eql(u8, tag_l, "input")) {
            if (std.mem.eql(u8, dir_l, "auto")) {
                let input_type_l: []const u8 = "";
                if (JS_IsFunction(p.ctx, ga_fn)) {
                    let targs: [1]JSValue = [jsNewString(p.ctx, "type")];
                    defer JS_FreeValue(p.ctx, targs[0]);
                    const tv = JS_Call(p.ctx, ga_fn, p.element, 1, unsafe { @ptrCast(&targs[0]) });
                    if (jsIsException(tv)) {
                        p2ClearEx(p.ctx);
                    } else {
                        defer JS_FreeValue(p.ctx, tv);
                        if (!p2IsNullOrUndef(tv)) {
                            input_type_l = p2ToLowerAlloc(p.alloc, p2JsToStr(p.ctx, p.alloc, tv));
                        }
                    }
                }
                if (std.mem.eql(u8, input_type_l, "search") || std.mem.eql(u8, input_type_l, "tel") ||
                    std.mem.eql(u8, input_type_l, "url") || std.mem.eql(u8, input_type_l, "email")) {
                    ua_bidi = "plaintext";
                } else {
                    ua_bidi = "isolate";
                }
            } else if (std.mem.eql(u8, dir_l, "ltr") || std.mem.eql(u8, dir_l, "rtl")) {
                ua_bidi = "isolate";
            }
        } else if (std.mem.eql(u8, tag_l, "textarea") || std.mem.eql(u8, tag_l, "pre")) {
            if (std.mem.eql(u8, dir_l, "auto")) {
                ua_bidi = "plaintext";
            } else if (std.mem.eql(u8, dir_l, "ltr") || std.mem.eql(u8, dir_l, "rtl")) {
                ua_bidi = "isolate";
            } else if (std.mem.eql(u8, tag_l, "pre")) {
                ua_bidi = "isolate";
            }
        } else if (std.mem.eql(u8, dir_l, "ltr") || std.mem.eql(u8, dir_l, "rtl") || std.mem.eql(u8, dir_l, "auto")) {
            ua_bidi = "isolate";
        } else if (std.mem.eql(u8, tag_l, "address") || std.mem.eql(u8, tag_l, "blockquote") ||
            std.mem.eql(u8, tag_l, "center") || std.mem.eql(u8, tag_l, "div") ||
            std.mem.eql(u8, tag_l, "figure") || std.mem.eql(u8, tag_l, "figcaption") ||
            std.mem.eql(u8, tag_l, "footer") || std.mem.eql(u8, tag_l, "form") ||
            std.mem.eql(u8, tag_l, "header") || std.mem.eql(u8, tag_l, "hr") ||
            std.mem.eql(u8, tag_l, "legend") || std.mem.eql(u8, tag_l, "listing") ||
            std.mem.eql(u8, tag_l, "main") || std.mem.eql(u8, tag_l, "p") ||
            std.mem.eql(u8, tag_l, "plaintext") || std.mem.eql(u8, tag_l, "summary") ||
            std.mem.eql(u8, tag_l, "xmp") || std.mem.eql(u8, tag_l, "article") ||
            std.mem.eql(u8, tag_l, "aside") || std.mem.eql(u8, tag_l, "h1") ||
            std.mem.eql(u8, tag_l, "h2") || std.mem.eql(u8, tag_l, "h3") ||
            std.mem.eql(u8, tag_l, "h4") || std.mem.eql(u8, tag_l, "h5") ||
            std.mem.eql(u8, tag_l, "h6") || std.mem.eql(u8, tag_l, "hgroup") ||
            std.mem.eql(u8, tag_l, "nav") || std.mem.eql(u8, tag_l, "section") ||
            std.mem.eql(u8, tag_l, "search") || std.mem.eql(u8, tag_l, "table") ||
            std.mem.eql(u8, tag_l, "caption") || std.mem.eql(u8, tag_l, "colgroup") ||
            std.mem.eql(u8, tag_l, "col") || std.mem.eql(u8, tag_l, "thead") ||
            std.mem.eql(u8, tag_l, "tbody") || std.mem.eql(u8, tag_l, "tfoot") ||
            std.mem.eql(u8, tag_l, "tr") || std.mem.eql(u8, tag_l, "td") ||
            std.mem.eql(u8, tag_l, "th") || std.mem.eql(u8, tag_l, "dir") ||
            std.mem.eql(u8, tag_l, "dd") || std.mem.eql(u8, tag_l, "dl") ||
            std.mem.eql(u8, tag_l, "dt") || std.mem.eql(u8, tag_l, "menu") ||
            std.mem.eql(u8, tag_l, "ol") || std.mem.eql(u8, tag_l, "ul") ||
            std.mem.eql(u8, tag_l, "li") || std.mem.eql(u8, tag_l, "bdi") ||
            std.mem.eql(u8, tag_l, "output")) {
            ua_bidi = "isolate";
        }
        p2MapSet(p, p.cmap, "unicode-bidi", ua_bidi);
    }
}

fn p2ProcessMiscLayoutAndFilterProps(p: P2Ctx) {
    const ro_raw = p2Trim(p2MapGet(p, p.cmap, "reading-order"));
    if (ro_raw.len > 0 && p2IsCalcMinMaxClamp(ro_raw)) {
        if (rv := p2EvalCssLengthExpr(p, ro_raw, 0.0, p.font_size)) {
            p2MapSet(p, p.cmap, "reading-order", p2FmtInt(p.alloc, @intFromFloat(@round(rv))));
        }
    }

    const ord_raw = p2Trim(p2MapGet(p, p.cmap, "order"));
    if (ord_raw.len > 0 && p2IsCalcMinMaxClamp(ord_raw)) {
        if (ov := p2EvalCssLengthExpr(p, ord_raw, 0.0, p.font_size)) {
            p2MapSet(p, p.cmap, "order", p2FmtInt(p.alloc, @intFromFloat(@floor(ov + 0.5))));
        }
    }

    const ac_raw = p2Trim(p2MapGet(p, p.cmap, "accent-color"));
    if (ac_raw.len > 0) {
        const acl = p2ToLowerAlloc(p.alloc, ac_raw);
        if (std.mem.eql(u8, acl, "initial") || std.mem.eql(u8, acl, "revert") || std.mem.eql(u8, acl, "revert-layer")) {
            p2MapSet(p, p.cmap, "accent-color", "auto");
        } else if (!std.mem.eql(u8, acl, "auto")) {
            p2MapSet(p, p.cmap, "accent-color", if (std.mem.eql(u8, acl, "currentcolor")) p.el_color else p2NormCol(p, ac_raw));
        }
    }

    const sb_col_raw = p2Trim(p2MapGet(p, p.cmap, "scrollbar-color"));
    if (sb_col_raw.len > 0) {
        const sb_l = p2ToLowerAlloc(p.alloc, sb_col_raw);
        if (std.mem.eql(u8, sb_l, "auto") || std.mem.eql(u8, sb_l, "initial") || std.mem.eql(u8, sb_l, "revert") || std.mem.eql(u8, sb_l, "revert-layer")) {
            p2MapSet(p, p.cmap, "scrollbar-color", "auto");
        } else {
            const sb_toks = p2SplitTopLevelWs(p.alloc, sb_col_raw);
            if (sb_toks.len == 2) {
                const c0 = if (p2EqlIC(sb_toks[0], "currentcolor")) p.el_color else p2NormCol(p, sb_toks[0]);
                const c1 = if (p2EqlIC(sb_toks[1], "currentcolor")) p.el_color else p2NormCol(p, sb_toks[1]);
                p2MapSet(p, p.cmap, "scrollbar-color", p2Concat3(p.alloc, c0, " ", c1));
            }
        }
    }

    const sm_raw = p2Trim(p2MapGet(p, p.cmap, "shape-margin"));
    if (sm_raw.len > 0) {
        const ev = p2EvalLinLenPctTok(p, sm_raw);
        if (p2IsNegPx(ev)) p2MapSet(p, p.cmap, "shape-margin", "0px")
        else if (p2IsNegPct(ev)) p2MapSet(p, p.cmap, "shape-margin", "0%")
        else p2MapSet(p, p.cmap, "shape-margin", ev);
    }

    const svg_props: [7][]const u8 = [ "cx", "cy", "x", "y", "r", "rx", "ry" ];
    for (sp of svg_props) {
        const sv_raw = p2Trim(p2MapGet(p, p.cmap, sp));
        if (sv_raw.len > 0 && !p2EqlIC(sv_raw, "auto")) {
            const ev = p2EvalLinLenPctTok(p, sv_raw);
            const is_r = std.mem.eql(u8, sp, "r") || std.mem.eql(u8, sp, "rx") || std.mem.eql(u8, sp, "ry");
            if (is_r && (p2IsNegPx(ev) || p2IsNegPct(ev))) {
                p2MapSet(p, p.cmap, sp, if (p2EndsWith(ev, "%")) "0%" else "0px");
            } else {
                p2MapSet(p, p.cmap, sp, ev);
            }
        }
    }

    if (!p2MapHas(p, p.cmap, "direction")) {
        let args: [1]JSValue = [p.element];
        const res = p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_getComputedDirection", "__capsurf_getComputedDirection", 1, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(p.ctx, res);
        const cd = p2JsToStr(p.ctx, p.alloc, res);
        if (std.mem.eql(u8, cd, "ltr") || std.mem.eql(u8, cd, "rtl")) {
            p2MapSet(p, p.cmap, "direction", cd);
        }
    }

    p2EnsureUaUnicodeBidi(p);

    const bsft_raw = p2Trim(p2MapGet(p, p.cmap, "baseline-shift"));
    if (bsft_raw.len > 0 && !p2EqlIC(bsft_raw, "baseline") && !p2EqlIC(bsft_raw, "sub") && !p2EqlIC(bsft_raw, "super") &&
        !p2EqlIC(bsft_raw, "top") && !p2EqlIC(bsft_raw, "center") && !p2EqlIC(bsft_raw, "bottom")) {
        p2MapSet(p, p.cmap, "baseline-shift", p2EvalLinLenPctTok(p, bsft_raw));
    }

    const va_raw = p2Trim(p2MapGet(p, p.cmap, "vertical-align"));
    if (va_raw.len > 0) {
        const va_toks = p2SplitCssTokens(p, va_raw);
        let bs: []const u8 = "";
        let ab: []const u8 = "";
        let bsh: []const u8 = "";
        for (tk of va_toks) {
            const tl = p2ToLowerAlloc(p.alloc, tk);
            if (p2IsZeroLiteral(tl) || std.mem.eql(u8, tl, "0px") || std.mem.eql(u8, tl, "baseline")) continue;
            if (std.mem.eql(u8, tl, "first") || std.mem.eql(u8, tl, "last")) bs = tl
            else if (std.mem.eql(u8, tl, "sub") || std.mem.eql(u8, tl, "super")) bsh = tl
            else {
                let all_ident = tl.len > 0;
                for (c of tl) { if (!p2IsAlpha(c) && c != '-') { all_ident = false; break; } }
                if (all_ident) ab = tl
                else {
                    const ev = p2EvalLinLenPctTok(p, tk);
                    if (!std.mem.eql(u8, ev, "0px")) bsh = ev;
                }
            }
        }
        let va_out: std.ArrayListUnmanaged([]const u8) = .empty;
        if (bs.len > 0) va_out.append(p.alloc, bs) catch {};
        if (ab.len > 0) va_out.append(p.alloc, ab) catch {};
        if (bsh.len > 0) va_out.append(p.alloc, bsh) catch {};
        p2MapSet(p, p.cmap, "vertical-align", if (va_out.items.len > 0) p2JoinSlices(p.alloc, va_out.items, " ") else "baseline");
    }

    let is_top_layer = false;
    if (p2IsValidObj(p.element)) {
        const modal_v = p2GetPropStr(p.ctx, p.element, "_isModalDialog");
        defer JS_FreeValue(p.ctx, modal_v);
        if (JS_ToBool(p.ctx, modal_v) > 0) is_top_layer = true;
        if (!is_top_layer) {
            const matches_fn = p2GetPropStr(p.ctx, p.element, "matches");
            defer JS_FreeValue(p.ctx, matches_fn);
            if (JS_IsFunction(p.ctx, matches_fn)) {
                const j_pop = jsNewString(p.ctx, ":popover-open");
                defer JS_FreeValue(p.ctx, j_pop);
                let args: [1]JSValue = [j_pop];
                const mres = JS_Call(p.ctx, matches_fn, p.element, 1, unsafe { @ptrCast(&args[0]) });
                if (jsIsException(mres)) {
                    p2ClearEx(p.ctx);
                } else {
                    if (JS_ToBool(p.ctx, mres) > 0) is_top_layer = true;
                    JS_FreeValue(p.ctx, mres);
                }
            }
        }
    }
    if (!is_top_layer) {
        p2MapSet(p, p.cmap, "overlay", "none");
    } else if (p2EqlIC(p2Trim(p2MapGet(p, p.cmap, "position")), "sticky")) {
        p2MapSet(p, p.cmap, "position", "absolute");
    }

    const flt_props: [2][]const u8 = [ "filter", "backdrop-filter" ];
    for (flt_prop of flt_props) {
        const flt_raw = p2Trim(p2MapGet(p, p.cmap, flt_prop));
        if (flt_raw.len == 0 || p2EqlIC(flt_raw, "none")) continue;
        const flt_toks = p2SplitTopLevelWs(p.alloc, flt_raw);
        let flt_out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (tok of flt_toks) {
            const lp_opt = p2IndexOfChar(tok, '(');
            if (lp_opt == null || tok[tok.len - 1] != ')') {
                flt_out.append(p.alloc, tok) catch {};
                continue;
            }
            const lp = lp_opt.?;
            const fn_name = p2ToLowerAlloc(p.alloc, tok[0..lp]);
            const body = p2Trim(tok[lp + 1 .. tok.len - 1]);
            if (std.mem.eql(u8, fn_name, "blur")) {
                if (body.len == 0) {
                    flt_out.append(p.alloc, "blur(0px)") catch {};
                } else {
                    const b_expr = if (p2IndexOfIC(body, "sign(") != null) p2EvalSignCalls(p, body) else body;
                    const ev = p2EvalLinLenPctTok(p, b_expr);
                    flt_out.append(p.alloc, p2Concat3(p.alloc, "blur(", if (p2IsNegPx(ev)) "0px" else ev, ")")) catch {};
                }
            } else if (std.mem.eql(u8, fn_name, "brightness") || std.mem.eql(u8, fn_name, "contrast") || std.mem.eql(u8, fn_name, "saturate")) {
                const v = p2EvalFilterArgNum(p, body, false, true);
                flt_out.append(p.alloc, p2Concat3(p.alloc, p2Concat2(p.alloc, fn_name, "("), v, ")")) catch {};
            } else if (std.mem.eql(u8, fn_name, "grayscale") || std.mem.eql(u8, fn_name, "invert") || std.mem.eql(u8, fn_name, "opacity") || std.mem.eql(u8, fn_name, "sepia")) {
                const v = p2EvalFilterArgNum(p, body, true, true);
                flt_out.append(p.alloc, p2Concat3(p.alloc, p2Concat2(p.alloc, fn_name, "("), v, ")")) catch {};
            } else if (std.mem.eql(u8, fn_name, "hue-rotate")) {
                flt_out.append(p.alloc, p2Concat3(p.alloc, "hue-rotate(", p2EvalFilterAngleDeg(p, body), ")")) catch {};
            } else if (std.mem.eql(u8, fn_name, "drop-shadow")) {
                const ds_toks = p2SplitTopLevelWs(p.alloc, body);
                let col = p.el_color;
                let lens: std.ArrayListUnmanaged([]const u8) = .empty;
                for (dt of ds_toks) {
                    const dtl = p2ToLowerAlloc(p.alloc, dt);
                    const is_len = std.mem.eql(u8, dtl, "0") || p2IsCalcMinMaxClamp(dtl) || p2HasAnyCssLengthUnit(dtl);
                    if (is_len) {
                        const d_expr = if (p2IndexOfIC(dt, "sign(") != null) p2EvalSignCalls(p, dt) else dt;
                        lens.append(p.alloc, p2EvalLinLenPctTok(p, d_expr)) catch {};
                    } else {
                        col = if (std.mem.eql(u8, dtl, "currentcolor")) p.el_color else p2NormCol(p, dt);
                    }
                }
                if (lens.items.len >= 2) {
                    const blur = if (lens.items.len >= 3) (if (p2IsNegPx(lens.items[2])) "0px" else lens.items[2]) else "0px";
                    const parts_ds: [4][]const u8 = [ col, lens.items[0], lens.items[1], blur ];
                    flt_out.append(p.alloc, p2Concat3(p.alloc, "drop-shadow(", p2JoinSlices(p.alloc, &parts_ds, " "), ")")) catch {};
                } else {
                    flt_out.append(p.alloc, tok) catch {};
                }
            } else {
                flt_out.append(p.alloc, tok) catch {};
            }
        }
        p2MapSet(p, p.cmap, flt_prop, p2JoinSlices(p.alloc, flt_out.items, " "));
    }
}

fn p2ProcessFontAndShadowProps(p: P2Ctx) {
    const ffs_raw = p2Trim(p2MapGet(p, p.cmap, "font-feature-settings"));
    if (ffs_raw.len > 0 && !p2EqlIC(ffs_raw, "normal")) {
        const ffs_items = p2SplitTopLevelComma(p.alloc, ffs_raw, false);
        const FfsEntry = struct { tag: []const u8, val: []const u8 };
        let entries: std.ArrayListUnmanaged(FfsEntry) = .empty;
        let ffs_ok = ffs_items.len > 0;
        for (it_raw of ffs_items) {
            const it = p2Trim(it_raw);
            if (it.len < 2 || (it[0] != '"' && it[0] != '\'')) { ffs_ok = false; break; }
            const q = it[0];
            let qi: usize = 1;
            let closed = false;
            while (qi < it.len) : (qi += 1) {
                if (it[qi] == '\\' && qi + 1 < it.len) { qi += 1; continue; }
                if (it[qi] == q) { closed = true; break; }
            }
            if (!closed) { ffs_ok = false; break; }
            const inner_tag = it[1..qi];
            let tag_buf: std.ArrayListUnmanaged(u8) = .empty;
            tag_buf.append(p.alloc, '"') catch {};
            let ti: usize = 0;
            while (ti < inner_tag.len) : (ti += 1) {
                if (q == '\'' && inner_tag[ti] == '\\' && ti + 1 < inner_tag.len && inner_tag[ti + 1] == '\'') {
                    tag_buf.append(p.alloc, '\'') catch {};
                    ti += 1;
                } else if (q == '\'' && inner_tag[ti] == '"') {
                    tag_buf.appendSlice(p.alloc, "\\\"") catch {};
                } else {
                    tag_buf.append(p.alloc, inner_tag[ti]) catch {};
                }
            }
            tag_buf.append(p.alloc, '"') catch {};
            const tag = tag_buf.items;
            let val_str = p2Trim(it[qi + 1 ..]);
            if (val_str.len > 0 && p2IsCalcMinMaxClamp(val_str)) {
                if (v := p2EvalCssLengthExpr(p, val_str, 0.0, p.font_size)) {
                    val_str = p2FmtInt(p.alloc, @intFromFloat(@round(v)));
                }
            }
            if (std.mem.eql(u8, val_str, "1") || p2EqlIC(val_str, "on")) val_str = ""
            else if (p2EqlIC(val_str, "off")) val_str = "0";
            let replaced = false;
            for (*e of entries.items) {
                if (std.mem.eql(u8, e.tag, tag)) { e.val = val_str; replaced = true; break; }
            }
            if (!replaced) entries.append(p.alloc, FfsEntry{ tag: tag, val: val_str }) catch {};
        }
        if (ffs_ok && entries.items.len > 0) {
            // bubble/insertion sort by tag
            let si: usize = 1;
            while (si < entries.items.len) : (si += 1) {
                let sj = si;
                while (sj > 0 && std.mem.order(u8, entries.items[sj - 1].tag, entries.items[sj].tag) == .gt) : (sj -= 1) {
                    const tmp = entries.items[sj - 1];
                    entries.items[sj - 1] = entries.items[sj];
                    entries.items[sj] = tmp;
                }
            }
            let out_ffs: std.ArrayListUnmanaged([]const u8) = .empty;
            for (e of entries.items) {
                if (e.val.len == 0) out_ffs.append(p.alloc, e.tag) catch {}
                else out_ffs.append(p.alloc, p2Concat3(p.alloc, e.tag, " ", e.val)) catch {};
            }
            p2MapSet(p, p.cmap, "font-feature-settings", p2JoinSlices(p.alloc, out_ffs.items, ", "));
        }
    }

    const fsa_raw = p2Trim(p2MapGet(p, p.cmap, "font-size-adjust"));
    if (fsa_raw.len > 0 && !p2EqlIC(fsa_raw, "none")) {
        const fsa_toks = p2SplitTopLevelWs(p.alloc, fsa_raw);
        if (fsa_toks.len > 0) {
            let metric: []const u8 = "ex-height";
            let val_tok = fsa_toks[0];
            if (fsa_toks.len >= 2) {
                metric = p2ToLowerAlloc(p.alloc, fsa_toks[0]);
                val_tok = fsa_toks[1];
            }
            let num_str = val_tok;
            if (p2EqlIC(val_tok, "from-font")) {
                num_str = if (std.mem.eql(u8, metric, "ch-width") || std.mem.eql(u8, metric, "ic-width") || std.mem.eql(u8, metric, "ic-height")) "1" else "0.5";
            } else {
                const expr = if (p2IndexOfIC(val_tok, "sign(") != null) p2EvalSignCalls(p, val_tok) else val_tok;
                if (n := p2EvalCssLengthExpr(p, expr, 0.0, p.font_size)) {
                    num_str = p2FmtNum6(p.alloc, if (n < 0.0) 0.0 else n);
                }
            }
            const prefix = if (std.mem.eql(u8, metric, "ex-height")) "" else p2Concat2(p.alloc, metric, " ");
            p2MapSet(p, p.cmap, "font-size-adjust", p2Concat2(p.alloc, prefix, num_str));
        }
    }

    const ff_raw = p2Trim(p2MapGet(p, p.cmap, "font-family"));
    if (ff_raw.len > 0) {
        const parts = p2SplitTopLevelComma(p.alloc, ff_raw, false);
        let norm_parts: std.ArrayListUnmanaged([]const u8) = .empty;
        for (part_raw of parts) {
            const pt = p2Trim(part_raw);
            if (pt.len >= 2 && ((pt[0] == '"' && pt[pt.len - 1] == '"') || (pt[0] == '\'' && pt[pt.len - 1] == '\''))) {
                const inner = p2Trim(pt[1 .. pt.len - 1]);
                const words = p2SplitTopLevelWs(p.alloc, inner);
                let is_kw = false;
                if (words.len == 1) {
                    const wl = p2ToLowerAlloc(p.alloc, words[0]);
                    const kws: [19][]const u8 = [
                        "inherit", "initial", "unset", "revert", "revert-layer", "default",
                        "serif", "sans-serif", "cursive", "fantasy", "monospace", "system-ui",
                        "ui-serif", "ui-sans-serif", "ui-monospace", "ui-rounded", "emoji", "math", "fangsong",
                    ];
                    for (kw of kws) { if (std.mem.eql(u8, wl, kw)) { is_kw = true; break; } }
                }
                let all_ident_words = words.len > 0;
                for (w of words) {
                    if (w.len == 0) { all_ident_words = false; break; }
                    const c0 = w[0];
                    if (!(p2IsAlpha(c0) || c0 == '_' || c0 == '-')) { all_ident_words = false; break; }
                    for (ch of w) {
                        if (!p2IsIdentChar(ch)) { all_ident_words = false; break; }
                    }
                    if (!all_ident_words) break;
                }
                if (words.len > 0 && !is_kw && all_ident_words) {
                    norm_parts.append(p.alloc, p2JoinSlices(p.alloc, words, " ")) catch {};
                } else {
                    const raw_in = pt[1 .. pt.len - 1];
                    let qbuf: std.ArrayListUnmanaged(u8) = .empty;
                    qbuf.append(p.alloc, '"') catch {};
                    let qi: usize = 0;
                    while (qi < raw_in.len) : (qi += 1) {
                        if (raw_in[qi] == '\\' && qi + 1 < raw_in.len && raw_in[qi + 1] == '"') {
                            qbuf.appendSlice(p.alloc, "\\\"") catch {};
                            qi += 1;
                        } else if (raw_in[qi] == '"') {
                            qbuf.appendSlice(p.alloc, "\\\"") catch {};
                        } else {
                            qbuf.append(p.alloc, raw_in[qi]) catch {};
                        }
                    }
                    qbuf.append(p.alloc, '"') catch {};
                    norm_parts.append(p.alloc, qbuf.items) catch {};
                }
            } else {
                norm_parts.append(p.alloc, pt) catch {};
            }
        }
        p2MapSet(p, p.cmap, "font-family", p2JoinSlices(p.alloc, norm_parts.items, ", "));
    }

    for (def of P2_TEXT_DECOR_DEFS) {
        const cur = p2ToLowerAlloc(p.alloc, p2Trim(p2MapGet(p, p.cmap, def.k)));
        if (cur.len == 0 || std.mem.eql(u8, cur, "initial") ||
            (!p2IsInheritedProp(p, def.k) && std.mem.eql(u8, cur, "unset")) ||
            std.mem.eql(u8, cur, "revert") || std.mem.eql(u8, cur, "revert-layer")) {
            p2MapSet(p, p.cmap, def.k, def.v);
        }
    }

    const tsh_raw = p2Trim(p2MapGet(p, p.cmap, "text-shadow"));
    if (tsh_raw.len == 0 || p2EqlIC(tsh_raw, "none") || p2EqlIC(tsh_raw, "initial") || p2EqlIC(tsh_raw, "revert") || p2EqlIC(tsh_raw, "revert-layer")) {
        p2MapSet(p, p.cmap, "text-shadow", "none");
    } else {
        const layers = p2SplitTopLevelComma(p.alloc, tsh_raw, false);
        let out_layers: std.ArrayListUnmanaged([]const u8) = .empty;
        for (layer of layers) {
            const toks = p2SplitTopLevelWs(p.alloc, layer);
            let col = p.el_color;
            let lens: std.ArrayListUnmanaged([]const u8) = .empty;
            for (t of toks) {
                const is_len_start = (t.len > 0 && (p2IsDigit(t[0]) || t[0] == '.' || t[0] == '+' || t[0] == '-')) || p2StartsWithIC(t, "calc(");
                if (is_len_start) lens.append(p.alloc, p2EvalLinLenPctTok(p, t)) catch {}
                else col = if (p2EqlIC(t, "currentcolor")) p.el_color else p2NormCol(p, t);
            }
            if (lens.items.len == 2) lens.append(p.alloc, "0px") catch {};
            if (lens.items.len >= 3 && p2IsNegPx(lens.items[2])) lens.items[2] = "0px";
            let lout: std.ArrayListUnmanaged([]const u8) = .empty;
            lout.append(p.alloc, col) catch {};
            for (lv of lens.items) lout.append(p.alloc, lv) catch {};
            out_layers.append(p.alloc, p2JoinSlices(p.alloc, lout.items, " ")) catch {};
        }
        p2MapSet(p, p.cmap, "text-shadow", p2JoinSlices(p.alloc, out_layers.items, ", "));
    }

    const clip_raw = p2Trim(p2MapGet(p, p.cmap, "clip"));
    if (p2StartsWithIC(clip_raw, "rect(") && clip_raw.len > 5 && clip_raw[clip_raw.len - 1] == ')') {
        const c_args = p2SplitTopLevelComma(p.alloc, p2Trim(clip_raw[5 .. clip_raw.len - 1]), false);
        if (c_args.len == 4) {
            let out_c: std.ArrayListUnmanaged([]const u8) = .empty;
            for (a of c_args) {
                if (p2EqlIC(a, "auto")) out_c.append(p.alloc, "auto") catch {}
                else out_c.append(p.alloc, p2EvalLinLenPctTok(p, a)) catch {};
            }
            p2MapSet(p, p.cmap, "clip", p2Concat3(p.alloc, "rect(", p2JoinSlices(p.alloc, out_c.items, ", "), ")"));
        }
    }

    const bs_raw = p2Trim(p2MapGet(p, p.cmap, "box-shadow"));
    if (bs_raw.len == 0 || p2EqlIC(bs_raw, "none") || p2EqlIC(bs_raw, "initial") || p2EqlIC(bs_raw, "revert") || p2EqlIC(bs_raw, "revert-layer")) {
        p2MapSet(p, p.cmap, "box-shadow", "none");
    } else {
        const layers = p2SplitTopLevelComma(p.alloc, bs_raw, false);
        let out_layers: std.ArrayListUnmanaged([]const u8) = .empty;
        for (layer of layers) {
            const toks = p2SplitTopLevelWs(p.alloc, layer);
            let col = p.el_color;
            let is_inset = false;
            let lens: std.ArrayListUnmanaged([]const u8) = .empty;
            for (t of toks) {
                if (p2EqlIC(t, "inset")) { is_inset = true; }
                else if ((t.len > 0 && (p2IsDigit(t[0]) || t[0] == '.' || t[0] == '+' || t[0] == '-')) || p2StartsWithIC(t, "calc(")) {
                    lens.append(p.alloc, p2EvalLinLenPctTok(p, t)) catch {};
                } else {
                    col = if (p2EqlIC(t, "currentcolor")) p.el_color else p2NormCol(p, t);
                }
            }
            while (lens.items.len < 4) lens.append(p.alloc, "0px") catch {};
            let lout: std.ArrayListUnmanaged([]const u8) = .empty;
            lout.append(p.alloc, col) catch {};
            for (lv of lens.items) lout.append(p.alloc, lv) catch {};
            if (is_inset) lout.append(p.alloc, "inset") catch {};
            out_layers.append(p.alloc, p2JoinSlices(p.alloc, lout.items, " ")) catch {};
        }
        p2MapSet(p, p.cmap, "box-shadow", p2JoinSlices(p.alloc, out_layers.items, ", "));
    }

    const bsb_raw = p2Trim(p2MapGet(p, p.cmap, "box-shadow-blur"));
    if (bsb_raw.len == 0 || p2EqlIC(bsb_raw, "initial") || p2EqlIC(bsb_raw, "revert") || p2EqlIC(bsb_raw, "revert-layer")) {
        p2MapSet(p, p.cmap, "box-shadow-blur", "0px");
    } else {
        const items = p2SplitTopLevelComma(p.alloc, bsb_raw, false);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of items) {
            const v = p2EvalLinLenPctTok(p, t);
            out.append(p.alloc, if (v.len > 0 && v[0] == '-') "0px" else v) catch {};
        }
        p2MapSet(p, p.cmap, "box-shadow-blur", p2JoinSlices(p.alloc, out.items, ", "));
    }

    const bss_raw = p2Trim(p2MapGet(p, p.cmap, "box-shadow-spread"));
    if (bss_raw.len == 0 || p2EqlIC(bss_raw, "initial") || p2EqlIC(bss_raw, "revert") || p2EqlIC(bss_raw, "revert-layer")) {
        p2MapSet(p, p.cmap, "box-shadow-spread", "0px");
    } else {
        const items = p2SplitTopLevelComma(p.alloc, bss_raw, false);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of items) out.append(p.alloc, p2EvalLinLenPctTok(p, t)) catch {};
        p2MapSet(p, p.cmap, "box-shadow-spread", p2JoinSlices(p.alloc, out.items, ", "));
    }

    const bsc_raw = p2Trim(p2MapGet(p, p.cmap, "box-shadow-color"));
    if (bsc_raw.len == 0 || p2EqlIC(bsc_raw, "initial") || p2EqlIC(bsc_raw, "revert") || p2EqlIC(bsc_raw, "revert-layer")) {
        p2MapSet(p, p.cmap, "box-shadow-color", p.el_color);
    } else {
        const items = p2SplitTopLevelComma(p.alloc, bsc_raw, false);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of items) out.append(p.alloc, if (p2EqlIC(t, "currentcolor")) p.el_color else p2NormCol(p, t)) catch {};
        p2MapSet(p, p.cmap, "box-shadow-color", p2JoinSlices(p.alloc, out.items, ", "));
    }

    const bso_raw = p2Trim(p2MapGet(p, p.cmap, "box-shadow-offset"));
    if (bso_raw.len == 0 || p2EqlIC(bso_raw, "initial") || p2EqlIC(bso_raw, "revert") || p2EqlIC(bso_raw, "revert-layer")) {
        p2MapSet(p, p.cmap, "box-shadow-offset", "0px");
    } else {
        const layers = p2SplitTopLevelComma(p.alloc, bso_raw, false);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (layer of layers) {
            const toks = p2SplitTopLevelWs(p.alloc, layer);
            let ev: std.ArrayListUnmanaged([]const u8) = .empty;
            for (t of toks) ev.append(p.alloc, p2EvalLinLenPctTok(p, t)) catch {};
            if (ev.items.len == 2 && std.mem.eql(u8, ev.items[0], ev.items[1])) {
                out.append(p.alloc, ev.items[0]) catch {};
            } else {
                let mapped: std.ArrayListUnmanaged([]const u8) = .empty;
                let idx: usize = 0;
                while (idx < ev.items.len) : (idx += 1) {
                    if (std.mem.eql(u8, p2Trim(toks[idx]), "0")) mapped.append(p.alloc, "0") catch {}
                    else mapped.append(p.alloc, ev.items[idx]) catch {};
                }
                out.append(p.alloc, p2JoinSlices(p.alloc, mapped.items, " ")) catch {};
            }
        }
        p2MapSet(p, p.cmap, "box-shadow-offset", p2JoinSlices(p.alloc, out.items, ", "));
    }

    const bsp_raw = p2Trim(p2MapGet(p, p.cmap, "box-shadow-position"));
    if (bsp_raw.len == 0 || p2EqlIC(bsp_raw, "initial") || p2EqlIC(bsp_raw, "revert") || p2EqlIC(bsp_raw, "revert-layer")) {
        p2MapSet(p, p.cmap, "box-shadow-position", "outset");
    } else {
        const items = p2SplitTopLevelComma(p.alloc, bsp_raw, false);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of items) out.append(p.alloc, p2ToLowerAlloc(p.alloc, t)) catch {};
        p2MapSet(p, p.cmap, "box-shadow-position", p2JoinSlices(p.alloc, out.items, ", "));
    }

    const bclip_raw = p2Trim(p2MapGet(p, p.cmap, "border-clip"));
    if (bclip_raw.len == 0 || p2EqlIC(bclip_raw, "normal") || p2EqlIC(bclip_raw, "initial") || p2EqlIC(bclip_raw, "revert") || p2EqlIC(bclip_raw, "revert-layer")) {
        p2MapSet(p, p.cmap, "border-clip", "normal");
    } else {
        const toks = p2SplitTopLevelWs(p.alloc, bclip_raw);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of toks) {
            if (std.mem.eql(u8, t, "0")) out.append(p.alloc, "0") catch {}
            else if (p2EndsWithIC(t, "fr")) out.append(p.alloc, p2ToLowerAlloc(p.alloc, t)) catch {}
            else if (p2EndsWith(t, "%")) out.append(p.alloc, t) catch {}
            else out.append(p.alloc, p2EvalLinLenPctTok(p, t)) catch {};
        }
        p2MapSet(p, p.cmap, "border-clip", p2JoinSlices(p.alloc, out.items, " "));
    }
}

// =========================================================================
// 8. Images, Background, Grid-Auto, Cursor, Basic Shapes & Misc Tail
// =========================================================================

fn p2IsNonRepeatingGradientPrefix(s: []const u8): bool {
    return p2StartsWithIC(s, "linear-gradient(") || p2StartsWithIC(s, "radial-gradient(") || p2StartsWithIC(s, "conic-gradient(");
}

fn p2ResToDppx(v: f64, u: []const u8): f64? {
    if (p2EqlIC(u, "x") || p2EqlIC(u, "dppx")) return v;
    if (p2EqlIC(u, "dpi")) return v / 96.0;
    if (p2EqlIC(u, "dpcm")) return (v * 2.54) / 96.0;
    return null;
}

fn p2EvalResTok(p: P2Ctx, tok: []const u8): ([]const u8)? {
    const tl = p2ToLowerAlloc(p.alloc, p2Trim(tok));
    if (nu := p2ParseNumberAndUnit(tl)) {
        if (d := p2ResToDppx(nu.num, nu.unit)) {
            const clamped = if (d < 0.0) 0.0 else d;
            return p2Concat2(p.alloc, p2FmtNum6(p.alloc, clamped), "dppx");
        }
    }
    if (p2StartsWith(tl, "calc(") && tl.len > 5 && tl[tl.len - 1] == ')') {
        const raw_in = tl[5 .. tl.len - 1];
        let buf: std.ArrayListUnmanaged(u8) = .empty;
        let i: usize = 0;
        while (i < raw_in.len) {
            const prev_ok = (i == 0) || (!p2IsIdentChar(raw_in[i - 1]) && raw_in[i - 1] != '.');
            if (prev_ok && (p2IsDigit(raw_in[i]) || raw_in[i] == '.' || raw_in[i] == '+' || raw_in[i] == '-')) {
                let j = i;
                if (raw_in[j] == '+' || raw_in[j] == '-') j += 1;
                let has_d = false;
                while (j < raw_in.len && p2IsDigit(raw_in[j])) : (j += 1) { has_d = true; }
                if (j < raw_in.len && raw_in[j] == '.') {
                    j += 1;
                    while (j < raw_in.len && p2IsDigit(raw_in[j])) : (j += 1) { has_d = true; }
                }
                if (has_d) {
                    if (j < raw_in.len && (raw_in[j] == 'e' || raw_in[j] == 'E')) {
                        const save = j;
                        j += 1;
                        if (j < raw_in.len && (raw_in[j] == '+' || raw_in[j] == '-')) j += 1;
                        let ed = false;
                        while (j < raw_in.len && p2IsDigit(raw_in[j])) : (j += 1) { ed = true; }
                        if (!ed) j = save;
                    }
                    let k = j;
                    while (k < raw_in.len && p2IsAlpha(raw_in[k])) : (k += 1) {}
                    if (k > j && (k == raw_in.len || !p2IsIdentChar(raw_in[k]))) {
                        if (num := p2ParseF64(raw_in[i..j])) {
                            if (d := p2ResToDppx(num, raw_in[j..k])) {
                                buf.appendSlice(p.alloc, p2FmtNum6(p.alloc, d)) catch {};
                                i = k;
                                continue;
                            }
                        }
                    }
                }
            }
            buf.append(p.alloc, raw_in[i]) catch {};
            i += 1;
        }
        if (val := p2EvalSimpleMath(buf.items)) {
            const clamped = if (val < 0.0) 0.0 else val;
            return p2Concat2(p.alloc, p2FmtNum6(p.alloc, clamped), "dppx");
        }
    }
    return null;
}

fn p2NormalizeImageSetComputed(p: P2Ctx, raw: []const u8): []const u8 {
    let body_start: usize = 0;
    if (p2StartsWithIC(raw, "image-set(")) body_start = 10
    else if (p2StartsWithIC(raw, "-webkit-image-set(")) body_start = 18
    else return raw;
    if (raw.len <= body_start || raw[raw.len - 1] != ')') return raw;
    const body = p2Trim(raw[body_start .. raw.len - 1]);
    const items = p2SplitTopLevelComma(p.alloc, body, false);
    let norm_items: std.ArrayListUnmanaged([]const u8) = .empty;
    for (item of items) {
        const toks = p2SplitTopLevelWs(p.alloc, item);
        let img: []const u8 = "";
        let res: []const u8 = "";
        let typ: []const u8 = "";
        for (tk of toks) {
            if (tk.len >= 2 && ((tk[0] == '"' && tk[tk.len - 1] == '"') || (tk[0] == '\'' && tk[tk.len - 1] == '\''))) {
                img = p2Concat3(p.alloc, "url(\"", tk[1 .. tk.len - 1], "\")");
            } else if (p2StartsWithIC(tk, "url(") && tk[tk.len - 1] == ')') {
                let u_in = p2Trim(tk[4 .. tk.len - 1]);
                if (u_in.len >= 2 && ((u_in[0] == '"' && u_in[u_in.len - 1] == '"') || (u_in[0] == '\'' && u_in[u_in.len - 1] == '\''))) {
                    u_in = u_in[1 .. u_in.len - 1];
                }
                img = p2Concat3(p.alloc, "url(\"", p2Trim(u_in), "\")");
            } else if (p2IsNonRepeatingGradientPrefix(tk)) {
                img = p2EvalGradientComputed(p, tk);
            } else if (p2StartsWithIC(tk, "type(") && tk[tk.len - 1] == ')') {
                const t_in = p2Trim(tk[5 .. tk.len - 1]);
                if (t_in.len >= 2 && t_in[0] == '\'' && t_in[t_in.len - 1] == '\'') {
                    typ = p2Concat3(p.alloc, "type(\"", t_in[1 .. t_in.len - 1], "\")");
                } else {
                    typ = tk;
                }
            } else {
                if (r := p2EvalResTok(p, tk)) res = r;
            }
        }
        if (res.len == 0) res = "1dppx";
        let parts: std.ArrayListUnmanaged([]const u8) = .empty;
        if (img.len > 0) parts.append(p.alloc, img) catch {};
        parts.append(p.alloc, res) catch {};
        if (typ.len > 0) parts.append(p.alloc, typ) catch {};
        norm_items.append(p.alloc, p2JoinSlices(p.alloc, parts.items, " ")) catch {};
    }
    return p2Concat3(p.alloc, "image-set(", p2JoinSlices(p.alloc, norm_items.items, ", "), ")");
}

fn p2ParseRgb01(p: P2Ctx, s: []const u8): ([4]f64)? {
    const nc = p2NormCol(p, p2Trim(s));
    if (!p2StartsWithIC(nc, "rgb")) return null;
    const lp = p2IndexOfChar(nc, '(') ?? return null;
    if (nc[nc.len - 1] != ')') return null;
    const parts = p2SplitTopLevelComma(p.alloc, nc[lp + 1 .. nc.len - 1], false);
    if (parts.len < 3 || parts.len > 4) return null;
    const r = p2ParseF64(parts[0]) ?? return null;
    const g = p2ParseF64(parts[1]) ?? return null;
    const b = p2ParseF64(parts[2]) ?? return null;
    const a = if (parts.len == 4) (p2ParseF64(parts[3]) ?? return null) else 1.0;
    let out: [4]f64 = [r / 255.0, g / 255.0, b / 255.0, a]; return out;
}

fn p2EvalTrackTok(p: P2Ctx, tok: []const u8): []const u8 {
    const tl = p2ToLowerAlloc(p.alloc, tok);
    if (std.mem.eql(u8, tl, "auto") || std.mem.eql(u8, tl, "min-content") || std.mem.eql(u8, tl, "max-content")) return tl;
    if (p2EndsWith(tl, "fr") && p2IsSimpleNumber(tl[0 .. tl.len - 2])) return tl;
    if ((p2StartsWithIC(tok, "minmax(") || p2StartsWithIC(tok, "fit-content(")) && tok[tok.len - 1] == ')') {
        const lp = p2IndexOfChar(tok, '(').?;
        const fn_name = p2ToLowerAlloc(p.alloc, tok[0..lp]);
        const args = p2SplitTopLevelComma(p.alloc, tok[lp + 1 .. tok.len - 1], false);
        let mapped: std.ArrayListUnmanaged([]const u8) = .empty;
        for (a of args) mapped.append(p.alloc, p2EvalTrackTok(p, a)) catch {};
        return p2Concat3(p.alloc, p2Concat2(p.alloc, fn_name, "("), p2JoinSlices(p.alloc, mapped.items, ", "), ")");
    }
    const ev = p2EvalLinLenPctTok(p, tok);
    if (p2IsNegPx(ev)) return "0px";
    if (p2IsNegPct(ev)) return "0%";
    return ev;
}

fn p2ProcessImagesAndBgProps(p: P2Ctx) {
    const lsi_raw = p2Trim(p2MapGet(p, p.cmap, "list-style-image"));
    if (lsi_raw.len > 0 && p2IsNonRepeatingGradientPrefix(lsi_raw)) {
        p2MapSet(p, p.cmap, "list-style-image", p2EvalGradientComputed(p, lsi_raw));
    }

    const img_props: [2][]const u8 = [ "background-image", "mask-image" ];
    for (img_prop of img_props) {
        const img_raw = p2Trim(p2MapGet(p, p.cmap, img_prop));
        if (img_raw.len == 0) continue;
        const img_layers = p2SplitTopLevelComma(p.alloc, img_raw, false);
        let norm_layers: std.ArrayListUnmanaged([]const u8) = .empty;
        for (layer_in of img_layers) {
            let layer = layer_in;
            if (p2StartsWithIC(layer, "url(") && layer[layer.len - 1] == ')' && p2Trim(layer[4 .. layer.len - 1]).len == 0) {
                norm_layers.append(p.alloc, "url(\"\")") catch {};
                continue;
            }
            if (p2StartsWithIC(layer, "light-dark(") && layer[layer.len - 1] == ')') {
                const inn = layer[11 .. layer.len - 1];
                const ld_parts = p2SplitTopLevelComma(p.alloc, inn, true);
                if (ld_parts.len >= 2) {
                    const cs_raw = p2ToLowerAlloc(p.alloc, p2MapGet(p, p.cmap, "color-scheme"));
                    const is_dark = p2HasWordIC(cs_raw, "dark") && !p2HasWordIC(cs_raw, "light");
                    layer = if (is_dark) p2Trim(inn[ld_parts[0].len + 1 ..]) else ld_parts[0];
                    if (p2EqlIC(layer, "none")) {
                        norm_layers.append(p.alloc, "image(rgba(0, 0, 0, 0))") catch {};
                        continue;
                    }
                }
            }
            if (p2StartsWithIC(layer, "image(") && layer[layer.len - 1] == ')') {
                const inn = p2Trim(layer[6 .. layer.len - 1]);
                if (inn.len > 0) norm_layers.append(p.alloc, p2Concat3(p.alloc, "image(", p2NormCol(p, inn), ")")) catch {}
                else norm_layers.append(p.alloc, layer) catch {};
                continue;
            }
            if (p2StartsWithIC(layer, "image-set(") || p2StartsWithIC(layer, "-webkit-image-set(")) {
                norm_layers.append(p.alloc, p2NormalizeImageSetComputed(p, layer)) catch {};
                continue;
            }
            if (p2StartsWithIC(layer, "cross-fade(") && layer[layer.len - 1] == ')') {
                const cfm = p2Trim(layer[11 .. layer.len - 1]);
                const cf_args = p2SplitTopLevelComma(p.alloc, cfm, false);
                let out_cf: std.ArrayListUnmanaged([]const u8) = .empty;
                for (item of cf_args) {
                    const toks = p2SplitTopLevelWs(p.alloc, item);
                    let img_tok: []const u8 = "";
                    let pct_tok: []const u8 = "";
                    if (toks.len == 1) {
                        img_tok = toks[0];
                    } else if (toks.len >= 2) {
                        const t0_is_pct = (p2EndsWith(toks[0], "%") && p2IsSimpleNumber(toks[0][0 .. toks[0].len - 1])) || (p2IsCalcMinMaxClamp(toks[0]) && p2IndexOfChar(toks[0], '%') != null);
                        const tl_is_pct = (p2EndsWith(toks[toks.len - 1], "%") && p2IsSimpleNumber(toks[toks.len - 1][0 .. toks[toks.len - 1].len - 1])) || (p2IsCalcMinMaxClamp(toks[toks.len - 1]) && p2IndexOfChar(toks[toks.len - 1], '%') != null);
                        if (t0_is_pct) {
                            pct_tok = p2EvalCfPct(p, toks[0]);
                            img_tok = p2JoinSlices(p.alloc, toks[1..], " ");
                        } else if (tl_is_pct) {
                            pct_tok = p2EvalCfPct(p, toks[toks.len - 1]);
                            img_tok = p2JoinSlices(p.alloc, toks[0 .. toks.len - 1], " ");
                        } else {
                            img_tok = item;
                        }
                    }
                    let final_img = img_tok;
                    if (img_tok.len > 0 && p2IsGradientPrefix(img_tok)) {
                        final_img = p2EvalGradientComputed(p, img_tok);
                    } else if (img_tok.len > 0 && !p2StartsWithIC(img_tok, "url(") && !p2StartsWithIC(img_tok, "image(") &&
                        !p2StartsWithIC(img_tok, "image-set(") && !p2StartsWithIC(img_tok, "-webkit-image-set(") &&
                        !p2StartsWithIC(img_tok, "cross-fade(") && !p2IsGradientPrefix(img_tok)) {
                        let col_val = p2ReplaceWordIC(p.alloc, img_tok, "currentcolor", p.el_color);
                        if (p2StartsWithIC(col_val, "color-mix(") && col_val[col_val.len - 1] == ')') {
                            const cm_in = p2Trim(col_val[10 .. col_val.len - 1]);
                            if (p2StartsWithIC(cm_in, "in")) {
                                const rest_in = p2Trim(cm_in[2..]);
                                if (p2StartsWithIC(rest_in, "srgb")) {
                                    const after_srgb = p2Trim(rest_in[4..]);
                                    if (p2StartsWith(after_srgb, ",")) {
                                        const cm_parts = p2SplitTopLevelComma(p.alloc, p2Trim(after_srgb[1..]), false);
                                        if (cm_parts.len == 2) {
                                            if (a := p2ParseRgb01(p, cm_parts[0])) {
                                                if (b := p2ParseRgb01(p, cm_parts[1])) {
                                                    const r_s = p2FmtNum6(p.alloc, (a[0] + b[0]) * 0.5);
                                                    const g_s = p2FmtNum6(p.alloc, (a[1] + b[1]) * 0.5);
                                                    const b_s = p2FmtNum6(p.alloc, (a[2] + b[2]) * 0.5);
                                                    col_val = p2Concat3(p.alloc, "color(srgb ", p2Concat3(p.alloc, r_s, " ", p2Concat3(p.alloc, g_s, " ", b_s)), ")");
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        } else {
                            col_val = p2NormCol(p, col_val);
                        }
                        final_img = p.alloc.dupe(u8, col_val) catch col_val;
                    }
                    if (pct_tok.len > 0) out_cf.append(p.alloc, p2Concat3(p.alloc, final_img, " ", pct_tok)) catch {}
                    else out_cf.append(p.alloc, final_img) catch {};
                }
                norm_layers.append(p.alloc, p2Concat3(p.alloc, "cross-fade(", p2JoinSlices(p.alloc, out_cf.items, ", "), ")")) catch {};
                continue;
            }
            if (p2IsGradientPrefix(layer)) {
                norm_layers.append(p.alloc, p2EvalGradientComputed(p, layer)) catch {};
                continue;
            }
            if (p2StartsWithIC(layer, "url(")) {
                norm_layers.append(p.alloc, p2ResolveComputedUrlString(p, layer)) catch {};
                continue;
            }
            norm_layers.append(p.alloc, layer) catch {};
        }
        p2MapSet(p, p.cmap, img_prop, p2JoinSlices(p.alloc, norm_layers.items, ", "));
    }

    const content_raw = p2Trim(p2MapGet(p, p.cmap, "content"));
    if (content_raw.len > 0 && (p2StartsWithIC(content_raw, "image-set(") || p2StartsWithIC(content_raw, "-webkit-image-set("))) {
        p2MapSet(p, p.cmap, "content", p2NormalizeImageSetComputed(p, content_raw));
    }

    const bp_keys: [3][]const u8 = [ "background-position", "background-position-x", "background-position-y" ];
    for (bp_key of bp_keys) {
        const bp_raw = p2Trim(p2MapGet(p, p.cmap, bp_key));
        if (bp_raw.len == 0) continue;
        const bp_layers = p2SplitTopLevelComma(p.alloc, bp_raw, false);
        let out_bp: std.ArrayListUnmanaged([]const u8) = .empty;
        for (layer of bp_layers) {
            const toks = p2SplitTopLevelWs(p.alloc, layer);
            const is_2d = std.mem.eql(u8, bp_key, "background-position") || std.mem.eql(u8, bp_key, "mask-position");
            if (is_2d) {
                if (toks.len == 1) {
                    const tl = p2ToLowerAlloc(p.alloc, toks[0]);
                    if (std.mem.eql(u8, tl, "left")) out_bp.append(p.alloc, "0% 50%") catch {}
                    else if (std.mem.eql(u8, tl, "right")) out_bp.append(p.alloc, "100% 50%") catch {}
                    else if (std.mem.eql(u8, tl, "top")) out_bp.append(p.alloc, "50% 0%") catch {}
                    else if (std.mem.eql(u8, tl, "bottom")) out_bp.append(p.alloc, "50% 100%") catch {}
                    else if (std.mem.eql(u8, tl, "center")) out_bp.append(p.alloc, "50% 50%") catch {}
                    else out_bp.append(p.alloc, p2Concat2(p.alloc, p2NormBp1(p, toks[0], true), " 50%")) catch {};
                } else if (toks.len == 2) {
                    const t0 = p2ToLowerAlloc(p.alloc, toks[0]);
                    const t1 = p2ToLowerAlloc(p.alloc, toks[1]);
                    if ((std.mem.eql(u8, t0, "top") || std.mem.eql(u8, t0, "bottom")) && (std.mem.eql(u8, t1, "left") || std.mem.eql(u8, t1, "right") || std.mem.eql(u8, t1, "center"))) {
                        out_bp.append(p.alloc, p2Concat3(p.alloc, p2NormBp1(p, toks[1], true), " ", p2NormBp1(p, toks[0], true))) catch {};
                    } else {
                        out_bp.append(p.alloc, p2Concat3(p.alloc, p2NormBp1(p, toks[0], true), " ", p2NormBp1(p, toks[1], true))) catch {};
                    }
                } else if (toks.len == 3) {
                    const t0 = p2ToLowerAlloc(p.alloc, toks[0]);
                    const t1 = p2ToLowerAlloc(p.alloc, toks[1]);
                    const t2 = p2ToLowerAlloc(p.alloc, toks[2]);
                    if (std.mem.eql(u8, t0, "left") || std.mem.eql(u8, t0, "right")) {
                        if (std.mem.eql(u8, t1, "top") || std.mem.eql(u8, t1, "bottom")) {
                            out_bp.append(p.alloc, p2Concat3(p.alloc, p2NormBp1(p, t0, true), " ", p2ResolveBpEdge(p, t1, t2))) catch {};
                        } else {
                            out_bp.append(p.alloc, p2Concat3(p.alloc, p2ResolveBpEdge(p, t0, t1), " ", p2NormBp1(p, t2, true))) catch {};
                        }
                    } else if (std.mem.eql(u8, t0, "top") || std.mem.eql(u8, t0, "bottom")) {
                        if (std.mem.eql(u8, t1, "left") || std.mem.eql(u8, t1, "right")) {
                            out_bp.append(p.alloc, p2Concat3(p.alloc, p2ResolveBpEdge(p, t1, t2), " ", p2NormBp1(p, t0, true))) catch {};
                        } else {
                            out_bp.append(p.alloc, p2Concat3(p.alloc, p2NormBp1(p, t2, true), " ", p2ResolveBpEdge(p, t0, t1))) catch {};
                        }
                    } else if (std.mem.eql(u8, t1, "top") || std.mem.eql(u8, t1, "bottom")) {
                        out_bp.append(p.alloc, p2Concat3(p.alloc, p2NormBp1(p, t0, true), " ", p2ResolveBpEdge(p, t1, t2))) catch {};
                    } else {
                        out_bp.append(p.alloc, p2Concat3(p.alloc, p2ResolveBpEdge(p, t1, t2), " ", p2NormBp1(p, t0, true))) catch {};
                    }
                } else if (toks.len == 4) {
                    const t0 = p2ToLowerAlloc(p.alloc, toks[0]);
                    const t2 = p2ToLowerAlloc(p.alloc, toks[2]);
                    if (std.mem.eql(u8, t0, "left") || std.mem.eql(u8, t0, "right")) {
                        out_bp.append(p.alloc, p2Concat3(p.alloc, p2ResolveBpEdge(p, t0, toks[1]), " ", p2ResolveBpEdge(p, t2, toks[3]))) catch {};
                    } else {
                        out_bp.append(p.alloc, p2Concat3(p.alloc, p2ResolveBpEdge(p, t2, toks[3]), " ", p2ResolveBpEdge(p, t0, toks[1]))) catch {};
                    }
                } else {
                    out_bp.append(p.alloc, layer) catch {};
                }
            } else {
                const allow_logical_map = bp_layers.len > 1;
                if (toks.len == 1) {
                    out_bp.append(p.alloc, p2NormBp1(p, toks[0], allow_logical_map)) catch {};
                } else if (toks.len == 2) {
                    const edge = p2ToLowerAlloc(p.alloc, toks[0]);
                    const off = p2EvalLinLenPctTok(p, toks[1]);
                    if (std.mem.eql(u8, edge, "x-start") || std.mem.eql(u8, edge, "x-end") || std.mem.eql(u8, edge, "y-start") || std.mem.eql(u8, edge, "y-end")) {
                        out_bp.append(p.alloc, p2Concat3(p.alloc, edge, " ", off)) catch {};
                    } else {
                        out_bp.append(p.alloc, p2ResolveBpEdge(p, edge, toks[1])) catch {};
                    }
                } else {
                    out_bp.append(p.alloc, layer) catch {};
                }
            }
        }
        p2MapSet(p, p.cmap, bp_key, p2JoinSlices(p.alloc, out_bp.items, ", "));
    }

    const sz_keys: [2][]const u8 = [ "background-size", "mask-size" ];
    for (sz_key of sz_keys) {
        const raw = p2Trim(p2MapGet(p, p.cmap, sz_key));
        if (raw.len == 0 || p2EqlIC(raw, "auto")) continue;
        const layers = p2SplitTopLevelComma(p.alloc, raw, false);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (layer of layers) {
            const toks = p2SplitTopLevelWs(p.alloc, layer);
            let mapped: std.ArrayListUnmanaged([]const u8) = .empty;
            for (tk of toks) {
                const tl = p2ToLowerAlloc(p.alloc, tk);
                if (std.mem.eql(u8, tl, "auto") || std.mem.eql(u8, tl, "cover") || std.mem.eql(u8, tl, "contain")) {
                    mapped.append(p.alloc, tl) catch {};
                } else {
                    const ev = p2EvalLinLenPctTok(p, tk);
                    mapped.append(p.alloc, if (p2IsNegPx(ev)) "0px" else ev) catch {};
                }
            }
            if (std.mem.eql(u8, sz_key, "background-size") && mapped.items.len == 1 &&
                !std.mem.eql(u8, mapped.items[0], "auto") && !std.mem.eql(u8, mapped.items[0], "cover") && !std.mem.eql(u8, mapped.items[0], "contain")) {
                mapped.append(p.alloc, "auto") catch {};
            }
            out.append(p.alloc, p2JoinSlices(p.alloc, mapped.items, " ")) catch {};
        }
        p2MapSet(p, p.cmap, sz_key, p2JoinSlices(p.alloc, out.items, ", "));
    }

    const g_keys: [2][]const u8 = [ "grid-auto-columns", "grid-auto-rows" ];
    for (gk of g_keys) {
        const g_raw = p2Trim(p2MapGet(p, p.cmap, gk));
        if (g_raw.len == 0 || std.mem.eql(u8, g_raw, "auto")) continue;
        const toks = p2SplitTopLevelWs(p.alloc, g_raw);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (tk of toks) out.append(p.alloc, p2EvalTrackTok(p, tk)) catch {};
        p2MapSet(p, p.cmap, gk, p2JoinSlices(p.alloc, out.items, " "));
    }

    let cur_raw = p2Trim(p2MapGet(p, p.cmap, "cursor"));
    if (cur_raw.len > 0 && p2IndexOfIC(cur_raw, "url(") != null) {
        // normalize empty url( ) -> url("")
        let ubuf: std.ArrayListUnmanaged(u8) = .empty;
        let ui: usize = 0;
        while (ui < cur_raw.len) {
            if (ui + 4 <= cur_raw.len && p2EqlIC(cur_raw[ui .. ui + 4], "url(")) {
                let uj = ui + 4;
                while (uj < cur_raw.len && p2IsWs(cur_raw[uj])) : (uj += 1) {}
                if (uj < cur_raw.len && cur_raw[uj] == ')') {
                    ubuf.appendSlice(p.alloc, "url(\"\")") catch {};
                    ui = uj + 1;
                    continue;
                }
            }
            ubuf.append(p.alloc, cur_raw[ui]) catch {};
            ui += 1;
        }
        cur_raw = p2ResolveComputedUrlString(p, ubuf.items);
        p2MapSet(p, p.cmap, "cursor", cur_raw);
    }
    const cur_after = p2Trim(p2MapGet(p, p.cmap, "cursor"));
    if (cur_after.len > 0 && (p2IndexOfIC(cur_after, "linear-gradient(") != null || p2IndexOfIC(cur_after, "radial-gradient(") != null || p2IndexOfIC(cur_after, "conic-gradient(") != null)) {
        const c_parts = p2SplitTopLevelComma(p.alloc, cur_after, false);
        let out_c: std.ArrayListUnmanaged([]const u8) = .empty;
        for (cp of c_parts) {
            if (p2IsNonRepeatingGradientPrefix(cp)) out_c.append(p.alloc, p2EvalGradientComputed(p, cp)) catch {}
            else out_c.append(p.alloc, cp) catch {};
        }
        p2MapSet(p, p.cmap, "cursor", p2JoinSlices(p.alloc, out_c.items, ", "));
    }

    let is_dark_rcg = false;
    if (p2IsValidObj(p.state_obj)) {
        const d_val = p2GetPropStr(p.ctx, p.state_obj, "isDarkColorScheme");
        is_dark_rcg = !p2IsNullOrUndef(d_val) && JS_ToBool(p.ctx, d_val) != 0;
        JS_FreeValue(p.ctx, d_val);
    }
    let rcg_args: [4]JSValue = [p.element, p.cmap, jsFloat(p.font_size), jsBool(is_dark_rcg)];
    const rcg = p2CallStateFn(p, "resolveContentGradients", "__capsurf_win_resolveContentGradients", "resolveContentGradients", 4, unsafe { @ptrCast(&rcg_args[0]) });
    JS_FreeValue(p.ctx, rcg);
}

fn p2EvalCfPct(p: P2Ctx, pt: []const u8): []const u8 {
    const s = p2Trim(pt);
    if (p2EndsWith(s, "%")) {
        if (n0 := p2ParseF64(s[0 .. s.len - 1])) {
            let n = n0;
            if (n < 0.0) n = 0.0;
            if (n > 100.0) n = 100.0;
            return p2Concat2(p.alloc, p2FmtNum6(p.alloc, n), "%");
        }
    }
    if (p2IsCalcMinMaxClamp(s)) {
        const pre = p2EvalSignCalls(p, s);
        let rep: std.ArrayListUnmanaged(u8) = .empty;
        for (c of pre) {
            if (c == '%') rep.appendSlice(p.alloc, "px") catch {}
            else rep.append(p.alloc, c) catch {};
        }
        if (v := p2EvalCssLengthExpr(p, rep.items, 0.0, p.font_size)) {
            let n = v;
            if (n < 0.0) n = 0.0;
            if (n > 100.0) n = 100.0;
            return p2Concat2(p.alloc, p2FmtNum6(p.alloc, n), "%");
        }
    }
    return s;
}

fn p2NormBp1(p: P2Ctx, t: []const u8, allow_logical: bool): []const u8 {
    const tl = p2ToLowerAlloc(p.alloc, t);
    if (std.mem.eql(u8, tl, "left") || std.mem.eql(u8, tl, "top")) return "0%";
    if (std.mem.eql(u8, tl, "center")) return "50%";
    if (std.mem.eql(u8, tl, "right") || std.mem.eql(u8, tl, "bottom")) return "100%";
    if (std.mem.eql(u8, tl, "x-start") || std.mem.eql(u8, tl, "x-end") || std.mem.eql(u8, tl, "y-start") || std.mem.eql(u8, tl, "y-end")) {
        if (allow_logical) return if (std.mem.eql(u8, tl, "x-start") || std.mem.eql(u8, tl, "y-start")) "0%" else "100%";
        return tl;
    }
    return p2EvalLinLenPctTok(p, t);
}

fn p2ResolveBpEdge(p: P2Ctx, edge: []const u8, raw_off: []const u8): []const u8 {
    const off = p2EvalLinLenPctTok(p, raw_off);
    if (std.mem.eql(u8, edge, "right") || std.mem.eql(u8, edge, "bottom")) {
        if (p2EndsWith(off, "%")) {
            if (pv := p2ParseF64(off[0 .. off.len - 1])) {
                return p2Concat2(p.alloc, p2FmtNum6(p.alloc, 100.0 - pv), "%");
            }
        }
        if (px := p2EvalCssLengthExpr(p, off, 0.0, p.font_size)) {
            if (px == 0.0) return "100%";
            if (px > 0.0) return p2Concat3(p.alloc, "calc(100% - ", p2FormatCssPx(p, px), ")");
            return p2Concat3(p.alloc, "calc(100% + ", p2FormatCssPx(p, -px), ")");
        }
    }
    return off;
}

const P2ShapeRes = struct {
    res: []const u8,
    tail: []const u8,
};

fn p2EvalBasicShapeComputed(p: P2Ctx, shape_input: []const u8): P2ShapeRes {
    const j_in = jsNewString(p.ctx, shape_input);
    defer JS_FreeValue(p.ctx, j_in);
    let eval_fn = jsUndefined();
    if (p2IsValidObj(p.state_obj)) {
        eval_fn = p2GetPropStr(p.ctx, p.state_obj, "evalLinLenPctTok");
    }
    let sign_fn = jsUndefined();
    if (p2IsValidObj(p.state_obj)) {
        sign_fn = p2GetPropStr(p.ctx, p.state_obj, "evalSignCalls");
    }
    defer JS_FreeValue(p.ctx, eval_fn);
    defer JS_FreeValue(p.ctx, sign_fn);
    let args: [7]JSValue = [j_in, p.element, jsFloat(p.font_size), jsFloat(p.ch_unit), jsFloat(p.ex_unit), eval_fn, sign_fn];
    const r = p2CallGlobalHelper(p.ctx, p.global_obj, "__capsurf_win_evalBasicShapeComputedWithCtx", "evalBasicShapeComputedWithCtx", 7, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(p.ctx, r);
    if (p2IsValidObj(r)) {
        const rv = p2GetPropStr(p.ctx, r, "res");
        const tv = p2GetPropStr(p.ctx, r, "tail");
        defer JS_FreeValue(p.ctx, rv);
        defer JS_FreeValue(p.ctx, tv);
        return P2ShapeRes{
            res: p2JsToStr(p.ctx, p.alloc, rv),
            tail: p2JsToStr(p.ctx, p.alloc, tv),
        };
    }
    return P2ShapeRes{ res: shape_input, tail: "" };
}

fn p2IsBorderBoxKw(s: []const u8): bool {
    return std.mem.eql(u8, s, "content-box") || std.mem.eql(u8, s, "padding-box") ||
        std.mem.eql(u8, s, "border-box") || std.mem.eql(u8, s, "margin-box") ||
        std.mem.eql(u8, s, "fill-box") || std.mem.eql(u8, s, "stroke-box") ||
        std.mem.eql(u8, s, "view-box") || std.mem.eql(u8, s, "half-border-box");
}

fn p2ProcessShapesAndMiscTail(p: P2Ctx) {
    const app_raw = p2ToLowerAlloc(p.alloc, p2Trim(p2MapGet(p, p.cmap, "appearance")));
    if (std.mem.eql(u8, app_raw, "button") || std.mem.eql(u8, app_raw, "checkbox") || std.mem.eql(u8, app_raw, "listbox") ||
        std.mem.eql(u8, app_raw, "menulist") || std.mem.eql(u8, app_raw, "meter") || std.mem.eql(u8, app_raw, "progress-bar") ||
        std.mem.eql(u8, app_raw, "radio") || std.mem.eql(u8, app_raw, "searchfield") || std.mem.eql(u8, app_raw, "textarea")) {
        p2MapSet(p, p.cmap, "appearance", "auto");
    }

    const shape_keys: [2][]const u8 = [ "shape-outside", "clip-path" ];
    for (sk of shape_keys) {
        const sv = p2Trim(p2MapGet(p, p.cmap, sk));
        if (sv.len == 0 || std.mem.eql(u8, sv, "initial") || std.mem.eql(u8, sv, "unset") || std.mem.eql(u8, sv, "revert") || std.mem.eql(u8, sv, "revert-layer")) {
            p2MapSet(p, p.cmap, sk, "none");
            continue;
        }
        const ev = p2EvalBasicShapeComputed(p, sv);
        let tail_out = p2Trim(ev.tail);
        const tail_low = p2ToLowerAlloc(p.alloc, tail_out);
        if ((std.mem.eql(u8, sk, "clip-path") && std.mem.eql(u8, tail_low, "border-box")) ||
            (std.mem.eql(u8, sk, "shape-outside") && std.mem.eql(u8, tail_low, "margin-box"))) {
            tail_out = "";
        }
        if (tail_out.len > 0) p2MapSet(p, p.cmap, sk, p2Concat3(p.alloc, ev.res, " ", tail_out))
        else p2MapSet(p, p.cmap, sk, ev.res);
    }

    const bshape_raw = p2Trim(p2MapGet(p, p.cmap, "border-shape"));
    if (bshape_raw.len == 0 || std.mem.eql(u8, bshape_raw, "none") || std.mem.eql(u8, bshape_raw, "initial") ||
        std.mem.eql(u8, bshape_raw, "unset") || std.mem.eql(u8, bshape_raw, "revert") || std.mem.eql(u8, bshape_raw, "revert-layer")) {
        p2MapSet(p, p.cmap, "border-shape", "none");
    } else {
        const BsPair = struct { s: []const u8, b: []const u8 };
        let pairs: std.ArrayListUnmanaged(BsPair) = .empty;
        let rem = bshape_raw;
        while (rem.len > 0 && pairs.items.len < 2) {
            const ev = p2EvalBasicShapeComputed(p, rem);
            let box: []const u8 = "";
            rem = p2Trim(ev.tail);
            if (rem.len > 0) {
                let sp_i: usize = 0;
                while (sp_i < rem.len && !p2IsWs(rem[sp_i])) : (sp_i += 1) {}
                const first_tok = p2ToLowerAlloc(p.alloc, rem[0..sp_i]);
                if (p2IsBorderBoxKw(first_tok)) {
                    box = first_tok;
                    rem = p2Trim(rem[sp_i..]);
                }
            }
            pairs.append(p.alloc, BsPair{ s: ev.res, b: box }) catch {};
        }
        if (pairs.items.len == 1) {
            const eb1 = if (pairs.items[0].b.len > 0) pairs.items[0].b else "half-border-box";
            if (std.mem.eql(u8, eb1, "half-border-box")) p2MapSet(p, p.cmap, "border-shape", pairs.items[0].s)
            else p2MapSet(p, p.cmap, "border-shape", p2Concat3(p.alloc, pairs.items[0].s, " ", eb1));
        } else if (pairs.items.len == 2) {
            const eb1 = if (pairs.items[0].b.len > 0) pairs.items[0].b else "border-box";
            const eb2 = if (pairs.items[1].b.len > 0) pairs.items[1].b else "padding-box";
            if (std.mem.eql(u8, pairs.items[0].s, pairs.items[1].s) && std.mem.eql(u8, eb1, eb2)) {
                if (std.mem.eql(u8, eb1, "half-border-box")) p2MapSet(p, p.cmap, "border-shape", pairs.items[0].s)
                else p2MapSet(p, p.cmap, "border-shape", p2Concat3(p.alloc, pairs.items[0].s, " ", eb1));
            } else {
                const p1 = if (std.mem.eql(u8, eb1, "border-box")) pairs.items[0].s else p2Concat3(p.alloc, pairs.items[0].s, " ", eb1);
                const p2s = if (std.mem.eql(u8, eb2, "padding-box")) pairs.items[1].s else p2Concat3(p.alloc, pairs.items[1].s, " ", eb2);
                p2MapSet(p, p.cmap, "border-shape", p2Concat3(p.alloc, p1, " ", p2s));
            }
        }
    }

    const hc = p2MapGet(p, p.cmap, "hyphenate-character");
    if (hc.len == 0 || std.mem.eql(u8, hc, "initial")) p2MapSet(p, p.cmap, "hyphenate-character", "auto");

    const vt_name = p2MapGet(p, p.cmap, "view-transition-name");
    if (vt_name.len == 0 || std.mem.eql(u8, vt_name, "initial") || std.mem.eql(u8, vt_name, "revert") || std.mem.eql(u8, vt_name, "revert-layer")) {
        p2MapSet(p, p.cmap, "view-transition-name", "none");
    } else if (p2EqlIC(vt_name, "match-element")) {
        p2MapSet(p, p.cmap, "view-transition-name", "match-element");
    } else if (vt_name[0] >= '0' && vt_name[0] <= '9') {
        const esc = std.fmt.allocPrint(p.alloc, "\\3{c} {s}", .{ vt_name[0], vt_name[1..] }) catch vt_name;
        p2MapSet(p, p.cmap, "view-transition-name", esc);
    }

    const vt_cls = p2MapGet(p, p.cmap, "view-transition-class");
    if (vt_cls.len == 0 || std.mem.eql(u8, vt_cls, "initial") || std.mem.eql(u8, vt_cls, "revert") || std.mem.eql(u8, vt_cls, "revert-layer")) {
        p2MapSet(p, p.cmap, "view-transition-class", "none");
    }

    const vt_grp = p2MapGet(p, p.cmap, "view-transition-group");
    if (vt_grp.len == 0 || std.mem.eql(u8, vt_grp, "initial") || std.mem.eql(u8, vt_grp, "revert") || std.mem.eql(u8, vt_grp, "revert-layer")) {
        p2MapSet(p, p.cmap, "view-transition-group", "normal");
    }

    const cs_val = p2MapGet(p, p.cmap, "color-scheme");
    if (cs_val.len == 0 || std.mem.eql(u8, cs_val, "initial") || std.mem.eql(u8, cs_val, "revert") || std.mem.eql(u8, cs_val, "revert-layer")) {
        p2MapSet(p, p.cmap, "color-scheme", "normal");
    }

    const cif_val = p2MapGet(p, p.cmap, "color-interpolation-filters");
    if (cif_val.len == 0 || std.mem.eql(u8, cif_val, "initial") || std.mem.eql(u8, cif_val, "revert") || std.mem.eql(u8, cif_val, "revert-layer")) {
        p2MapSet(p, p.cmap, "color-interpolation-filters", "linearrgb");
    } else {
        p2MapSet(p, p.cmap, "color-interpolation-filters", p2ToLowerAlloc(p.alloc, cif_val));
    }

    const wm_ob_raw = p2MapGet(p, p.cmap, "writing-mode");
    const wm_ob = if (wm_ob_raw.len > 0) p2ToLowerAlloc(p.alloc, wm_ob_raw) else "horizontal-tb";
    const is_vert_ob = p2StartsWith(wm_ob, "vertical") || p2StartsWith(wm_ob, "sideways");
    const ob_blk = p2MapGet(p, p.cmap, "overscroll-behavior-block");
    const ob_inl = p2MapGet(p, p.cmap, "overscroll-behavior-inline");
    if (ob_blk.len > 0 && !std.mem.eql(u8, ob_blk, "auto")) {
        const phy_b = if (is_vert_ob) "overscroll-behavior-x" else "overscroll-behavior-y";
        const cur_b = p2MapGet(p, p.cmap, phy_b);
        if (!p2MapHas(p, p.cmap, phy_b) || std.mem.eql(u8, cur_b, "auto")) p2MapSet(p, p.cmap, phy_b, ob_blk);
    }
    if (ob_inl.len > 0 && !std.mem.eql(u8, ob_inl, "auto")) {
        const phy_i = if (is_vert_ob) "overscroll-behavior-y" else "overscroll-behavior-x";
        const cur_i = p2MapGet(p, p.cmap, phy_i);
        if (!p2MapHas(p, p.cmap, phy_i) || std.mem.eql(u8, cur_i, "auto")) p2MapSet(p, p.cmap, phy_i, ob_inl);
    }
}

// =========================================================================
// 9. Grid Template Columns / Rows Track Sizing
// =========================================================================

const P2GridChildInfo = struct {
    el: JSValue,
    map: JSValue,
    fs: f64,
};

const P2GridPlacement = struct {
    t_idx: usize,
    s_raw: []const u8,
    e_raw: []const u8,
    min: f64,
    max: f64,
};

const P2GridSpanItem = struct {
    start: usize,
    end: usize,
    min: f64,
    max: f64,
};

const P2GridTrackItem = struct {
    kind: u8, // 0 = line, 1 = track, 2 = raw
    val: []const u8,
    is_auto_fit: bool,
    track_idx: usize,
    track_has_child: bool,
    base: f64,
    limit: f64,
    intrinsic_limit: f64?,
    used: f64,
    flex: f64,
    is_auto_max: bool,
    pct_val: f64?,
    min_type: []const u8,
    max_type: []const u8,
};

fn p2IsGridLenOrCalc(t: []const u8): bool {
    if (p2IsZeroLiteral(t)) return true;
    if (p2IsCalcMinMaxClamp(t)) return true;
    if (nu := p2ParseNumberAndUnit(t)) {
        const u = nu.unit;
        if (u.len > 0 && !p2EqlIC(u, "fr")) return true;
    }
    return false;
}

fn p2ParseRepeatExpr(tk: []const u8): struct { cnt_raw: []const u8, body: []const u8 }? {
    if (!p2StartsWithIC(tk, "repeat(") || tk[tk.len - 1] != ')') return null;
    const inner = tk[7 .. tk.len - 1];
    const comma = p2IndexOfChar(inner, ',') ?? return null;
    return .{ cnt_raw: p2Trim(inner[0..comma]), body: p2Trim(inner[comma + 1 ..]) };
}

fn p2IsGridFixedTrack(p: P2Ctx, bt: []const u8): bool {
    const t = p2Trim(bt);
    if (p2IsZeroLiteral(t) || p2IsGridLenOrCalc(t)) return true;
    if (p2StartsWithIC(t, "minmax(") && t[t.len - 1] == ')') {
        const parts = p2SplitGridComma(p.alloc, t[7 .. t.len - 1]);
        if (parts.len == 2) {
            const p0 = p2Trim(parts[0]);
            const p1 = p2Trim(parts[1]);
            if (p2IsZeroLiteral(p0) || p2IsGridLenOrCalc(p0) || p2IsZeroLiteral(p1) || p2IsGridLenOrCalc(p1)) return true;
        }
    }
    return false;
}

fn p2HasIntrinsicAutoRepeat(p: P2Ctx, toks: []const []const u8): bool {
    for (tk of toks) {
        if (p2StartsWithIC(tk, "repeat(")) {
            if (rep := p2ParseRepeatExpr(tk)) {
                const cnt_raw = p2ToLowerAlloc(p.alloc, rep.cnt_raw);
                if (std.mem.eql(u8, cnt_raw, "auto-fill") || std.mem.eql(u8, cnt_raw, "auto-fit")) {
                    const body_toks = p2SplitGridWs(p.alloc, rep.body);
                    for (bt of body_toks) {
                        if (p2StartsWith(bt, "[")) continue;
                        if (!p2IsGridFixedTrack(p, bt)) return true;
                    }
                }
            }
        }
    }
    return false;
}

fn p2GetSiblingIndex(p: P2Ctx): i64 {
    if (!p2IsValidObj(p.element)) return 1;
    const par = p2GetPropStr(p.ctx, p.element, "parentNode");
    defer JS_FreeValue(p.ctx, par);
    if (!p2IsValidObj(par)) return 1;
    const par_nt_v = p2GetPropStr(p.ctx, par, "nodeType");
    defer JS_FreeValue(p.ctx, par_nt_v);
    let par_nt: i32 = 0;
    * = JS_ToInt32(p.ctx, &par_nt, par_nt_v);
    if (par_nt != 11) {
        const chs = p2GetPropStr(p.ctx, par, "children");
        defer JS_FreeValue(p.ctx, chs);
        if (p2IsValidObj(chs)) {
            const len_v = p2GetPropStr(p.ctx, chs, "length");
            defer JS_FreeValue(p.ctx, len_v);
            let len_i: i32 = 0;
            if (JS_ToInt32(p.ctx, &len_i, len_v) == 0 && len_i > 0) {
                let i: u32 = 0;
                const ulen: u32 = @intCast(len_i);
                while (i < ulen) : (i += 1) {
                    const ch = JS_GetPropertyUint32(p.ctx, chs, i);
                    defer JS_FreeValue(p.ctx, ch);
                    if (ch.tag == p.element.tag && ch.u.uint64 == p.element.u.uint64) return @as(i64, @intCast(i)) + 1;
                }
                return 1;
            }
        }
    }
    const cns = p2GetPropStr(p.ctx, par, "childNodes");
    defer JS_FreeValue(p.ctx, cns);
    if (!p2IsValidObj(cns)) return 1;
    const clen_v = p2GetPropStr(p.ctx, cns, "length");
    defer JS_FreeValue(p.ctx, clen_v);
    let clen_i: i32 = 0;
    if (JS_ToInt32(p.ctx, &clen_i, clen_v) != 0 || clen_i <= 0) return 1;
    let elem_idx: i64 = 0;
    let ci: u32 = 0;
    const uclen: u32 = @intCast(clen_i);
    while (ci < uclen) : (ci += 1) {
        const cn = JS_GetPropertyUint32(p.ctx, cns, ci);
        defer JS_FreeValue(p.ctx, cn);
        if (!p2IsValidObj(cn)) continue;
        const nt_v = p2GetPropStr(p.ctx, cn, "nodeType");
        defer JS_FreeValue(p.ctx, nt_v);
        let nt: i32 = 0;
        if (JS_ToInt32(p.ctx, &nt, nt_v) == 0 && nt == 1) {
            elem_idx += 1;
            if (cn.tag == p.element.tag && cn.u.uint64 == p.element.u.uint64) return elem_idx;
        }
    }
    return 1;
}

fn p2EvalGridLineComputed(p: P2Ctx, raw: []const u8): []const u8 {
    if (p2IndexOfIC(raw, "(") == null) return raw;
    const toks = p2SplitTopLevelWs(p.alloc, raw);
    if (toks.len == 0) return raw;
    let is_span = false;
    let num_val: i64? = null;
    let ident: ([]const u8)? = null;
    let changed = false;
    for (tk of toks) {
        if (p2EqlIC(tk, "span")) {
            is_span = true;
            continue;
        }
        if (p2IndexOfChar(tk, '(') != null && tk[tk.len - 1] == ')') {
            if (lp := p2IndexOfChar(tk, '(')) {
                let inner = p2Trim(tk[lp + 1 .. tk.len - 1]);
                if (p2IndexOfIC(inner, "sibling-index()") != null) {
                    inner = p2ReplaceAllIC(p.alloc, inner, "sibling-index()", p2FmtInt(p.alloc, p2GetSiblingIndex(p)));
                }
                const with_sign = p2EvalSignCalls(p, inner);
                if (v := p2EvalSimpleMath(with_sign)) {
                    let ri: i64 = @intFromFloat(@round(v));
                    if (is_span && ri < 1) ri = 1;
                    num_val = ri;
                    changed = true;
                    continue;
                }
            }
        }
        if (n := p2ParseI64(tk)) {
            num_val = n;
            continue;
        }
        ident = tk;
    }
    if (!changed) return raw;
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    if (is_span) out.append(p.alloc, "span") catch {};
    if (nv := num_val) {
        if (!(is_span && nv == 1 && ident != null)) {
            out.append(p.alloc, p2FmtInt(p.alloc, nv)) catch {};
        }
    }
    if (id := ident) out.append(p.alloc, id) catch {};
    return p2JoinSlices(p.alloc, out.items, " ");
}

fn p2ReplaceAllIC(alloc: std.mem.Allocator, hay: []const u8, needle: []const u8, rep: []const u8): []const u8 {
    if (needle.len == 0 || hay.len < needle.len) return hay;
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < hay.len) {
        if (i + needle.len <= hay.len && std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) {
            out.appendSlice(alloc, rep) catch return hay;
            i += needle.len;
        } else {
            out.append(alloc, hay[i]) catch return hay;
            i += 1;
        }
    }
    return out.items;
}

fn p2EvalRepeatCount(p: P2Ctx, cnt_raw_in: []const u8): usize {
    const cnt_raw = p2ToLowerAlloc(p.alloc, p2Trim(cnt_raw_in));
    if (n_i := p2ParseI64(cnt_raw)) {
        return if (n_i > 0) @intCast(n_i) else 0;
    }
    if (p2IsCalcMinMaxClamp(cnt_raw)) {
        if (lp := p2IndexOfChar(cnt_raw, '(')) {
            if (cnt_raw[cnt_raw.len - 1] == ')') {
                const expr = p2Trim(p2EvalSignCalls(p, cnt_raw[lp + 1 .. cnt_raw.len - 1]));
                if (v := p2EvalSimpleMath(expr)) {
                    let ri: i64 = @intFromFloat(@round(v));
                    if (ri < 1) ri = 1;
                    return @intCast(ri);
                }
            }
        }
    }
    return 0;
}

fn p2FixedTrackContrib(p: P2Ctx, bt: []const u8, pct_base: f64, fs_g: f64): f64 {
    if (p2IsZeroLiteral(bt)) return 0.0;
    if (p2IsGridLenOrCalc(bt)) {
        const v = p2EvalCssLengthExpr(p, bt, pct_base, fs_g) ?? 0.0;
        return if (v < 0.0) 0.0 else v;
    }
    if (p2StartsWithIC(bt, "minmax(") && bt[bt.len - 1] == ')') {
        const inner = bt[7 .. bt.len - 1];
        const parts = p2SplitGridComma(p.alloc, inner);
        if (parts.len == 2) {
            const p0 = p2Trim(parts[0]);
            const p1 = p2Trim(parts[1]);
            if (p2IsGridLenOrCalc(p0)) {
                const v = p2EvalCssLengthExpr(p, p0, pct_base, fs_g) ?? 0.0;
                return if (v < 0.0) 0.0 else v;
            }
            if (p2IsGridLenOrCalc(p1)) {
                const v = p2EvalCssLengthExpr(p, p1, pct_base, fs_g) ?? 0.0;
                return if (v < 0.0) 0.0 else v;
            }
        }
    }
    return 0.0;
}

fn p2DistributeSpan(p: P2Ctx, tracks: []P2GridTrackItem, span_indices: []const usize, target_size: f64, pass_kind: u8, is_base_pass: bool) {
    let cur_sum: f64 = 0.0;
    for (ti of span_indices) {
        const tr = tracks[ti];
        cur_sum += if (is_base_pass) tr.base else (if (std.math.isFinite(tr.limit)) tr.limit else (tr.intrinsic_limit ?? tr.base));
    }
    let rem = target_size - cur_sum;
    if (rem <= 0.001) return;
    let initial_active: std.ArrayListUnmanaged(usize) = .empty;
    let initial_caps: std.ArrayListUnmanaged(f64) = .empty;
    let span_has_flex = false;
    for (ti of span_indices) {
        if (std.mem.eql(u8, tracks[ti].max_type, "flex")) {
            span_has_flex = true;
            break;
        }
    }
    for (ti of span_indices) {
        const tr = tracks[ti];
        if (span_has_flex && !std.mem.eql(u8, tr.max_type, "flex")) continue;
        const ok = switch (pass_kind) {
            0 => std.mem.eql(u8, tr.min_type, "min-content") || std.mem.eql(u8, tr.min_type, "max-content") || std.mem.eql(u8, tr.min_type, "auto"),
            1 => std.mem.eql(u8, tr.min_type, "max-content"),
            2 => std.mem.eql(u8, tr.max_type, "min-content") || std.mem.eql(u8, tr.max_type, "max-content") || std.mem.eql(u8, tr.max_type, "auto"),
            else => std.mem.eql(u8, tr.max_type, "max-content") || std.mem.eql(u8, tr.max_type, "auto"),
        };
        if (ok) {
            let cap_lim: f64 = std.math.inf(f64);
            if (std.mem.eql(u8, tr.max_type, "fixed")) {
                cap_lim = tr.limit;
            } else if (il := tr.intrinsic_limit) {
                cap_lim = il;
            }
            initial_active.append(p.alloc, ti) catch {};
            initial_caps.append(p.alloc, cap_lim) catch {};
        }
    }
    let active = initial_active;
    let active_caps = initial_caps;
    while (rem > 0.001 && active.items.len > 0) {
        let sum_fr: f64 = 0.0;
        for (ai_ti of active.items) {
            if (std.mem.eql(u8, tracks[ai_ti].max_type, "flex")) {
                sum_fr += tracks[ai_ti].flex;
            }
        }
        const cnt_f: f64 = @floatFromInt(active.items.len);
        let next_active: std.ArrayListUnmanaged(usize) = .empty;
        let next_caps: std.ArrayListUnmanaged(f64) = .empty;
        let consumed: f64 = 0.0;
        let ai_idx: usize = 0;
        while (ai_idx < active.items.len) : (ai_idx += 1) {
            const ti = active.items[ai_idx];
            const cap_lim = active_caps.items[ai_idx];
            let tr = tracks[ti];
            const cur_val = if (is_base_pass) tr.base else (if (std.math.isFinite(tr.limit)) tr.limit else (tr.intrinsic_limit ?? tr.base));
            const max_add = if (std.math.isFinite(cap_lim)) @max(0.0, cap_lim - cur_val) else std.math.inf(f64);
            const share = if (sum_fr > 0.0)
                (if (std.mem.eql(u8, tr.max_type, "flex")) rem * (tr.flex / sum_fr) else 0.0)
            else
                rem / cnt_f;
            const add = @min(share, max_add);
            if (is_base_pass) {
                tr.base += add;
                if (tr.base > tr.used) tr.used = tr.base;
                if (tr.limit < tr.base) tr.limit = tr.base;
                if (il := tr.intrinsic_limit) {
                    if (il < tr.base) tr.intrinsic_limit = tr.base;
                }
            } else {
                if (!std.math.isFinite(tr.limit)) {
                    tr.limit = (tr.intrinsic_limit ?? tr.base) + add;
                } else {
                    tr.limit += add;
                }
                if (il := tr.intrinsic_limit) {
                    if (tr.limit > il) tr.intrinsic_limit = tr.limit;
                } else {
                    tr.intrinsic_limit = tr.limit;
                }
            }
            tracks[ti] = tr;
            consumed += add;
            if (max_add > share + 0.001) {
                next_active.append(p.alloc, ti) catch {};
                next_caps.append(p.alloc, cap_lim) catch {};
            }
        }
        if (consumed <= 0.001) break;
        rem -= consumed;
        active = next_active;
        active_caps = next_caps;
    }
    if (rem > 0.001 && initial_active.items.len > 0) {
        let flex_active: std.ArrayListUnmanaged(usize) = .empty;
        let fallback_active: std.ArrayListUnmanaged(usize) = .empty;
        for (ti of initial_active.items) {
            const tr = tracks[ti];
            if (std.mem.eql(u8, tr.max_type, "flex")) {
                flex_active.append(p.alloc, ti) catch {};
            }
            const is_intrinsic_max = std.mem.eql(u8, tr.max_type, "min-content") || std.mem.eql(u8, tr.max_type, "max-content") || std.mem.eql(u8, tr.max_type, "auto");
            if (is_intrinsic_max) fallback_active.append(p.alloc, ti) catch {};
        }
        const targets = if (flex_active.items.len > 0) flex_active.items else (if (fallback_active.items.len > 0) fallback_active.items else initial_active.items);
        let fb_sum_fr: f64 = 0.0;
        for (ti of targets) {
            if (std.mem.eql(u8, tracks[ti].max_type, "flex")) {
                fb_sum_fr += tracks[ti].flex;
            }
        }
        const cnt_f: f64 = @floatFromInt(targets.len);
        for (ti of targets) {
            let tr = tracks[ti];
            const share = if (fb_sum_fr > 0.0)
                (if (std.mem.eql(u8, tr.max_type, "flex")) rem * (tr.flex / fb_sum_fr) else 0.0)
            else
                rem / cnt_f;
            if (is_base_pass) {
                tr.base += share;
                if (tr.base > tr.used) tr.used = tr.base;
                if (tr.limit < tr.base) tr.limit = tr.base;
                if (il := tr.intrinsic_limit) {
                    if (il < tr.base) tr.intrinsic_limit = tr.base;
                }
            } else {
                if (!std.math.isFinite(tr.limit)) {
                    tr.limit = (tr.intrinsic_limit ?? tr.base) + share;
                } else {
                    tr.limit += share;
                }
                if (il := tr.intrinsic_limit) {
                    if (tr.limit > il) tr.intrinsic_limit = tr.limit;
                } else {
                    tr.intrinsic_limit = tr.limit;
                }
            }
            tracks[ti] = tr;
        }
    }
}

fn p2ProcessGridTemplateTracks(p: P2Ctx) {
    const disp_raw = p2MapGet(p, p.cmap, "display");
    const gl_props: [4][]const u8 = [ "grid-row-start", "grid-row-end", "grid-column-start", "grid-column-end" ];
    for (glp of gl_props) {
        const glv = p2Trim(p2MapGet(p, p.cmap, glp));
        if (glv.len > 0 && p2IndexOfChar(glv, '(') != null) {
            p2MapSet(p, p.cmap, glp, p2EvalGridLineComputed(p, glv));
        }
    }

    const disp_g = if (disp_raw.len > 0) p2ToLowerAlloc(p.alloc, disp_raw) else "block";
    const is_grid_lanes = std.mem.eql(u8, disp_g, "grid-lanes") || std.mem.eql(u8, disp_g, "inline-grid-lanes") || std.mem.eql(u8, disp_g, "inline grid-lanes");
    const is_grid = std.mem.eql(u8, disp_g, "grid") || std.mem.eql(u8, disp_g, "inline-grid") || is_grid_lanes;
    const fs_raw = p2MapGet(p, p.cmap, "font-size");
    const fs_g = p2EvalCssLengthExpr(p, if (fs_raw.len > 0) fs_raw else "16px", 16.0, 16.0) ?? 16.0;

    let child_infos: std.ArrayListUnmanaged(P2GridChildInfo) = .empty;
    if (is_grid && p2IsValidObj(p.element)) {
        const children = p2GetPropStr(p.ctx, p.element, "children");
        defer JS_FreeValue(p.ctx, children);
        if (p2IsValidObj(children)) {
            const len_v = p2GetPropStr(p.ctx, children, "length");
            defer JS_FreeValue(p.ctx, len_v);
            let len_i: i32 = 0;
            if (JS_ToInt32(p.ctx, &len_i, len_v) == 0 && len_i > 0) {
                let ci: u32 = 0;
                const ulen: u32 = @intCast(len_i);
                while (ci < ulen) : (ci += 1) {
                    const ch = JS_GetPropertyUint32(p.ctx, children, ci);
                    if (p2IsValidObj(ch)) {
                        const nt_v = p2GetPropStr(p.ctx, ch, "nodeType");
                        let nt: i32 = 0;
                        * = JS_ToInt32(p.ctx, &nt, nt_v);
                        JS_FreeValue(p.ctx, nt_v);
                        if (nt == 1) {
                            const c_map = p2CollectRawComputedMap(p, ch, "");
                            const cfs_raw = p2MapGet(p, c_map, "font-size");
                            const c_fs = p2EvalCssLengthExpr(p, if (cfs_raw.len > 0) cfs_raw else "16px", fs_g, fs_g) ?? fs_g;
                            child_infos.append(p.alloc, P2GridChildInfo{ el: ch, map: c_map, fs: c_fs }) catch {};
                            continue;
                        }
                    }
                    JS_FreeValue(p.ctx, ch);
                }
            }
        }
    }
    defer {
        for (ci of child_infos.items) {
            JS_FreeValue(p.ctx, ci.map);
            JS_FreeValue(p.ctx, ci.el);
        }
    }

    const has_child = child_infos.items.len > 0;
    let gi: usize = 0;
    while (gi < 2) : (gi += 1) {
        const g_prop = if (gi == 0) "grid-template-columns" else "grid-template-rows";
        const g_raw = p2MapGet(p, p.cmap, g_prop);
        const pct_base_raw = p2MapGet(p, p.cmap, if (gi == 0) "width" else "height");
        let pct_base = if (pct_base_raw.len > 0 && !std.mem.eql(u8, pct_base_raw, "auto"))
            @max(0.0, p2EvalCssLengthExpr(p, pct_base_raw, 0.0, fs_g) ?? 0.0) else 0.0;
        if (pct_base <= 0.0 && (pct_base_raw.len == 0 || std.mem.eql(u8, pct_base_raw, "auto")) && p2IsValidObj(p.element)) {
            const pos_v = p2ToLowerAlloc(p.alloc, p2Trim(p2MapGet(p, p.cmap, "position")));
            if (std.mem.eql(u8, pos_v, "absolute")) {
                const in1_k = if (gi == 0) "left" else "top";
                const in2_k = if (gi == 0) "right" else "bottom";
                const in1_raw = p2Trim(p2MapGet(p, p.cmap, in1_k));
                const in2_raw = p2Trim(p2MapGet(p, p.cmap, in2_k));
                if (in1_raw.len > 0 && !p2EqlIC(in1_raw, "auto") && in2_raw.len > 0 && !p2EqlIC(in2_raw, "auto")) {
                    const cb_dim_k = if (gi == 0) "width" else "height";
                    let cur_cb = p2GetPropStr(p.ctx, p.element, "parentElement");
                    let cb_depth: usize = 0;
                    while (p2IsValidObj(cur_cb) && cb_depth < 32) : (cb_depth += 1) {
                        const cb_map = p2CollectRawComputedMap(p, cur_cb, "");
                        const cb_pos = p2ToLowerAlloc(p.alloc, p2Trim(p2MapGet(p, cb_map, "position")));
                        const is_cb = cb_pos.len > 0 && !std.mem.eql(u8, cb_pos, "static");
                        if (is_cb) {
                            const cb_dim_raw = p2Trim(p2MapGet(p, cb_map, cb_dim_k));
                            if (cb_dim_raw.len > 0 && !p2EqlIC(cb_dim_raw, "auto")) {
                                const cb_fs_raw = p2MapGet(p, cb_map, "font-size");
                                const cb_fs = p2EvalCssLengthExpr(p, if (cb_fs_raw.len > 0) cb_fs_raw else "16px", 16.0, 16.0) ?? 16.0;
                                if (cb_dim := p2EvalCssLengthExpr(p, cb_dim_raw, 0.0, cb_fs)) {
                                    const in1_px = p2EvalCssLengthExpr(p, in1_raw, cb_dim, fs_g) ?? 0.0;
                                    const in2_px = p2EvalCssLengthExpr(p, in2_raw, cb_dim, fs_g) ?? 0.0;
                                    const p1_k = if (gi == 0) "padding-left" else "padding-top";
                                    const p2_k = if (gi == 0) "padding-right" else "padding-bottom";
                                    const b1_k = if (gi == 0) "border-left-width" else "border-top-width";
                                    const b2_k = if (gi == 0) "border-right-width" else "border-bottom-width";
                                    const m1_k = if (gi == 0) "margin-left" else "margin-top";
                                    const m2_k = if (gi == 0) "margin-right" else "margin-bottom";
                                    const sub_px = (p2EvalCssLengthExpr(p, p2MapGet(p, p.cmap, p1_k), cb_dim, fs_g) ?? 0.0)
                                        + (p2EvalCssLengthExpr(p, p2MapGet(p, p.cmap, p2_k), cb_dim, fs_g) ?? 0.0)
                                        + (p2EvalCssLengthExpr(p, p2MapGet(p, p.cmap, b1_k), cb_dim, fs_g) ?? 0.0)
                                        + (p2EvalCssLengthExpr(p, p2MapGet(p, p.cmap, b2_k), cb_dim, fs_g) ?? 0.0)
                                        + (p2EvalCssLengthExpr(p, p2MapGet(p, p.cmap, m1_k), cb_dim, fs_g) ?? 0.0)
                                        + (p2EvalCssLengthExpr(p, p2MapGet(p, p.cmap, m2_k), cb_dim, fs_g) ?? 0.0);
                                    pct_base = @max(0.0, cb_dim - in1_px - in2_px - sub_px);
                                }
                            }
                            JS_FreeValue(p.ctx, cb_map);
                            break;
                        }
                        JS_FreeValue(p.ctx, cb_map);
                        const nxt_cb = p2GetPropStr(p.ctx, cur_cb, "parentElement");
                        JS_FreeValue(p.ctx, cur_cb);
                        cur_cb = nxt_cb;
                    }
                    if (p2IsValidObj(cur_cb)) JS_FreeValue(p.ctx, cur_cb);
                }
            }
        }

        let child_size: f64 = 0.0;
        let track_child_min_sizes: std.AutoHashMapUnmanaged(usize, f64) = .empty;
        let track_child_max_sizes: std.AutoHashMapUnmanaged(usize, f64) = .empty;
        let span1_tracks: std.AutoHashMapUnmanaged(usize, bool) = .empty;
        let raw_placements: std.ArrayListUnmanaged(P2GridPlacement) = .empty;
        let leading_implicit: f64? = null;

        if (is_grid && has_child) {
            const s_prop = if (gi == 0) "grid-column-start" else "grid-row-start";
            const e_prop = if (gi == 0) "grid-column-end" else "grid-row-end";
            const gf_raw = p2MapGet(p, p.cmap, "grid-auto-flow");
            const g_flow = if (gf_raw.len > 0) p2ToLowerAlloc(p.alloc, gf_raw) else "row";
            const is_col_flow = p2IndexOfIC(g_flow, "column") != null;
            let auto_cursor: usize = 0;

            for (c_info of child_infos.items) {
                let sz_min: f64 = 0.0;
                let sz_max: f64 = 0.0;
                const sz_prop = if (gi == 0) "width" else "height";
                const min_prop = if (gi == 0) "min-width" else "min-height";
                const max_prop = if (gi == 0) "max-width" else "max-height";
                const c_sz_raw = p2MapGet(p, c_info.map, sz_prop);
                if (c_sz_raw.len > 0 && !std.mem.eql(u8, c_sz_raw, "auto")) {
                    const px = @max(0.0, p2EvalCssLengthExpr(p, c_sz_raw, pct_base, c_info.fs) ?? 0.0);
                    sz_min = px; sz_max = px;
                } else {
                    const txt_v = p2GetPropStr(p.ctx, c_info.el, "textContent");
                    defer JS_FreeValue(p.ctx, txt_v);
                    const txt = p2Trim(p2JsToStr(p.ctx, p.alloc, txt_v));
                    if (txt.len > 0) {
                        if (gi == 0) {
                            const tlen_f: f64 = @floatFromInt(txt.len);
                            sz_max = tlen_f * c_info.fs;
                            const words = p2SplitTopLevelWs(p.alloc, txt);
                            let max_w: usize = 0;
                            for (w of words) { if (w.len > max_w) max_w = w.len; }
                            const mw_f: f64 = @floatFromInt(max_w);
                            sz_min = mw_f * c_info.fs;
                        } else {
                            const lh_r = p2MapGet(p, c_info.map, "line-height");
                            const lh_v = if (lh_r.len > 0 && !std.mem.eql(u8, lh_r, "normal"))
                                (p2EvalCssLengthExpr(p, lh_r, c_info.fs, c_info.fs) ?? c_info.fs) else c_info.fs;
                            sz_min = lh_v; sz_max = lh_v;
                        }
                    }
                }
                const c_min_raw = p2MapGet(p, c_info.map, min_prop);
                if (c_min_raw.len > 0 && !std.mem.eql(u8, c_min_raw, "auto")) {
                    const c_min = @max(0.0, p2EvalCssLengthExpr(p, c_min_raw, pct_base, c_info.fs) ?? 0.0);
                    if (c_min > sz_min) sz_min = c_min;
                    if (c_min > sz_max) sz_max = c_min;
                }
                const c_max_raw = p2MapGet(p, c_info.map, max_prop);
                if (c_max_raw.len > 0 && !std.mem.eql(u8, c_max_raw, "none")) {
                    const c_max = @max(0.0, p2EvalCssLengthExpr(p, c_max_raw, pct_base, c_info.fs) ?? 0.0);
                    if (c_max < sz_min) sz_min = c_max;
                    if (c_max < sz_max) sz_max = c_max;
                }
                if (sz_max > child_size) child_size = sz_max;

                const sr_get = p2Trim(p2MapGet(p, c_info.map, s_prop));
                const s_raw = if (sr_get.len > 0) sr_get else "auto";
                const er_get = p2Trim(p2MapGet(p, c_info.map, e_prop));
                const e_raw = if (er_get.len > 0) er_get else "auto";

                let t_idx: i64 = -1;
                if (s_num := p2ParseI64(s_raw)) {
                    if (s_num >= 1) {
                        t_idx = s_num - 1;
                        if ((gi == 0 && !is_col_flow) || (gi == 1 && is_col_flow)) {
                            const next_c: usize = @intCast(t_idx + 1);
                            if (next_c > auto_cursor) auto_cursor = next_c;
                        }
                    } else if (s_num < 0) {
                        leading_implicit = @max(leading_implicit ?? 0.0, sz_max);
                        continue;
                    }
                } else if (std.mem.eql(u8, s_raw, "auto")) {
                    if (e_num := p2ParseI64(e_raw)) {
                        if (e_num <= 1) {
                            leading_implicit = @max(leading_implicit ?? 0.0, sz_max);
                            continue;
                        } else {
                            t_idx = @max(@as(i64, 0), e_num - 2);
                            if ((gi == 0 && !is_col_flow) || (gi == 1 && is_col_flow)) {
                                const next_c: usize = @intCast(t_idx + 1);
                                if (next_c > auto_cursor) auto_cursor = next_c;
                            }
                        }
                    } else {
                        if ((gi == 0 && !is_col_flow) || (gi == 1 && is_col_flow)) {
                            t_idx = @intCast(auto_cursor);
                            auto_cursor += 1;
                        } else {
                            t_idx = 0;
                        }
                    }
                } else {
                    if ((gi == 0 && !is_col_flow) || (gi == 1 && is_col_flow)) {
                        t_idx = @intCast(auto_cursor);
                        auto_cursor += 1;
                    } else {
                        t_idx = 0;
                    }
                }
                if (t_idx >= 0) {
                    raw_placements.append(p.alloc, P2GridPlacement{
                        t_idx: @intCast(t_idx), s_raw: s_raw, e_raw: e_raw, min: sz_min, max: sz_max,
                    }) catch {};
                }
            }
        }

        if (g_raw.len == 0 || std.mem.eql(u8, g_raw, "none")) {
            if (is_grid && has_child) {
                let res_sz: f64 = if (pct_base > 0.0) pct_base else child_size;
                if (li := leading_implicit) { res_sz = li; }
                p2MapSet(p, p.cmap, g_prop, p2FormatCssPx(p, res_sz));
            }
            continue;
        }

        const toks = p2SplitGridWs(p.alloc, g_raw);
        const has_intrinsic_auto_rep = p2HasIntrinsicAutoRepeat(p, toks);
        if (has_intrinsic_auto_rep && !is_grid_lanes) {
            p2MapSet(p, p.cmap, g_prop, "none");
            continue;
        }
        if (!is_grid) {
            let raw_out: std.ArrayListUnmanaged([]const u8) = .empty;
            for (tk of toks) {
                if (rep := p2ParseRepeatExpr(tk)) {
                    const cnt_raw = p2ToLowerAlloc(p.alloc, rep.cnt_raw);
                    const body_toks = p2SplitGridWs(p.alloc, rep.body);
                    let res_body: std.ArrayListUnmanaged([]const u8) = .empty;
                    for (bt of body_toks) {
                        if (p2StartsWith(bt, "[")) res_body.append(p.alloc, bt) catch {}
                        else res_body.append(p.alloc, p2ResolveNoGridTrack(p, bt, pct_base, fs_g)) catch {};
                    }
                    raw_out.append(p.alloc, p2Concat3(p.alloc, "repeat(", p2Concat3(p.alloc, cnt_raw, ", ", p2JoinSlices(p.alloc, res_body.items, " ")), ")")) catch {};
                } else if (p2StartsWith(tk, "[")) {
                    raw_out.append(p.alloc, tk) catch {};
                } else {
                    raw_out.append(p.alloc, p2ResolveNoGridTrack(p, tk, pct_base, fs_g)) catch {};
                }
            }
            p2MapSet(p, p.cmap, g_prop, p2JoinSlices(p.alloc, raw_out.items, " "));
            continue;
        }

        let other_fixed_px: f64 = 0.0;
        for (tk of toks) {
            if (p2StartsWith(tk, "[")) continue;
            if (p2StartsWithIC(tk, "repeat(")) {
                if (rep := p2ParseRepeatExpr(tk)) {
                    const cnt_raw = p2ToLowerAlloc(p.alloc, rep.cnt_raw);
                    if (std.mem.eql(u8, cnt_raw, "auto-fill") || std.mem.eql(u8, cnt_raw, "auto-fit")) continue;
                    const n = p2EvalRepeatCount(p, cnt_raw);
                    if (n > 0) {
                        const body_toks = p2SplitGridWs(p.alloc, rep.body);
                        let b_sum: f64 = 0.0;
                        for (bt of body_toks) {
                            if (!p2StartsWith(bt, "[")) b_sum += p2FixedTrackContrib(p, bt, pct_base, fs_g);
                        }
                        const nf: f64 = @floatFromInt(n);
                        other_fixed_px += nf * b_sum;
                    }
                }
            } else {
                other_fixed_px += p2FixedTrackContrib(p, tk, pct_base, fs_g);
            }
        }

        const has_explicit_child = raw_placements.items.len > 0;
        let items: std.ArrayListUnmanaged(P2GridTrackItem) = .empty;
        let auto_fit_reps: usize = 0;
        for (tk of toks) {
            if (p2StartsWithIC(tk, "repeat(")) {
                if (rep := p2ParseRepeatExpr(tk)) {
                    const cnt_raw = p2ToLowerAlloc(p.alloc, rep.cnt_raw);
                    const body_toks = p2SplitGridWs(p.alloc, rep.body);
                    if (std.mem.eql(u8, cnt_raw, "auto-fill") || std.mem.eql(u8, cnt_raw, "auto-fit")) {
                        let sum_track_px: f64 = 0.0;
                        for (bt of body_toks) {
                            if (p2StartsWith(bt, "[")) continue;
                            const fx = p2FixedTrackContrib(p, bt, pct_base, fs_g);
                            if (fx > 0.0 || p2IsGridFixedTrack(p, bt)) {
                                sum_track_px += fx;
                            } else if (is_grid_lanes && has_explicit_child && child_size > 0.0) {
                                const bt_low = p2ToLowerAlloc(p.alloc, bt);
                                if (p2StartsWithIC(bt_low, "fit-content(") && bt_low[bt_low.len - 1] == ')') {
                                    const arg_px = @max(0.0, p2EvalCssLengthExpr(p, p2Trim(bt_low[12 .. bt_low.len - 1]), pct_base, fs_g) ?? 0.0);
                                    sum_track_px += @min(child_size, arg_px);
                                } else {
                                    sum_track_px += child_size;
                                }
                            }
                        }
                        const avail_px = @max(0.0, pct_base - other_fixed_px);
                        const reps: usize = if (avail_px > 0.0 && sum_track_px > 0.0)
                            @max(@as(usize, 1), @as(usize, @intFromFloat(@floor(avail_px / sum_track_px)))) else 1;
                        if (std.mem.eql(u8, cnt_raw, "auto-fit")) auto_fit_reps = reps;
                        let r_i: usize = 0;
                        while (r_i < reps) : (r_i += 1) {
                            for (bt of body_toks) {
                                items.append(p.alloc, p2MakeGridItem(if (p2StartsWith(bt, "[")) 0 else 1, bt, std.mem.eql(u8, cnt_raw, "auto-fit"))) catch {};
                            }
                        }
                    } else {
                        const n = p2EvalRepeatCount(p, cnt_raw);
                        if (n > 0) {
                            let r_i: usize = 0;
                            while (r_i < n) : (r_i += 1) {
                                for (bt of body_toks) {
                                    items.append(p.alloc, p2MakeGridItem(if (p2StartsWith(bt, "[")) 0 else 1, bt, false)) catch {};
                                }
                            }
                        } else {
                            items.append(p.alloc, p2MakeGridItem(2, tk, false)) catch {};
                        }
                    }
                } else {
                    items.append(p.alloc, p2MakeGridItem(2, tk, false)) catch {};
                }
            } else if (p2StartsWith(tk, "[")) {
                items.append(p.alloc, p2MakeGridItem(0, tk, false)) catch {};
            } else {
                items.append(p.alloc, p2MakeGridItem(1, tk, false)) catch {};
            }
        }

        let track_item_indices: std.ArrayListUnmanaged(usize) = .empty;
        let ii: usize = 0;
        while (ii < items.items.len) : (ii += 1) {
            if (items.items[ii].kind == 1) {
                items.items[ii].track_idx = track_item_indices.items.len;
                track_item_indices.append(p.alloc, ii) catch {};
            }
        }
        const num_tracks = track_item_indices.items.len;

        let spanned_items: std.ArrayListUnmanaged(P2GridSpanItem) = .empty;
        for (pl of raw_placements.items) {
            let span_count: usize = 1;
            if (p2StartsWithIC(pl.e_raw, "span")) {
                const sp_rest = p2Trim(pl.e_raw[4..]);
                if (sp_n := p2ParseI64(sp_rest)) {
                    if (sp_n > 1) span_count = @intCast(sp_n);
                }
            } else if (p2StartsWithIC(pl.s_raw, "span")) {
                const sp_rest = p2Trim(pl.s_raw[4..]);
                if (sp_n := p2ParseI64(sp_rest)) {
                    if (sp_n > 1) span_count = @intCast(sp_n);
                }
            } else if (e_num := p2ParseI64(pl.e_raw)) {
                if (e_num < 0) {
                    const end_t: i64 = @as(i64, @intCast(num_tracks)) + 1 + e_num;
                    const pl_i: i64 = @intCast(pl.t_idx);
                    if (end_t > pl_i) span_count = @intCast(end_t - pl_i);
                } else {
                    const pl_i: i64 = @intCast(pl.t_idx);
                    if (e_num - 1 > pl_i) span_count = @intCast((e_num - 1) - pl_i);
                }
            }
            if (span_count > 1) {
                let sp: usize = 0;
                while (sp < span_count) : (sp += 1) {
                    const k_idx = pl.t_idx + sp;
                    if (!track_child_min_sizes.contains(k_idx)) track_child_min_sizes.put(p.alloc, k_idx, 0.0) catch {};
                    if (!track_child_max_sizes.contains(k_idx)) track_child_max_sizes.put(p.alloc, k_idx, 0.0) catch {};
                }
                spanned_items.append(p.alloc, P2GridSpanItem{ start: pl.t_idx, end: pl.t_idx + span_count, min: pl.min, max: pl.max }) catch {};
            } else {
                span1_tracks.put(p.alloc, pl.t_idx, true) catch {};
                const prev_min = track_child_min_sizes.get(pl.t_idx) ?? 0.0;
                track_child_min_sizes.put(p.alloc, pl.t_idx, @max(prev_min, pl.min)) catch {};
                const prev_max = track_child_max_sizes.get(pl.t_idx) ?? 0.0;
                track_child_max_sizes.put(p.alloc, pl.t_idx, @max(prev_max, pl.max)) catch {};
            }
        }

        let tracks: std.ArrayListUnmanaged(P2GridTrackItem) = .empty;
        for (item_idx of track_item_indices.items) {
            tracks.append(p.alloc, items.items[item_idx]) catch {};
        }

        let any_auto_fit_has_child = false;
        let check_ti: usize = 0;
        while (check_ti < tracks.items.len) : (check_ti += 1) {
            if (tracks.items[check_ti].is_auto_fit && track_child_max_sizes.contains(check_ti)) {
                any_auto_fit_has_child = true;
                break;
            }
        }

        let tr_idx: usize = 0;
        while (tr_idx < tracks.items.len) : (tr_idx += 1) {
            let tr = tracks.items[tr_idx];
            const t = p2Trim(tr.val);
            const t_low = p2ToLowerAlloc(p.alloc, t);
            const virtual_auto_fit = tr.is_auto_fit && !any_auto_fit_has_child && auto_fit_reps > 0 && tr_idx + auto_fit_reps >= tracks.items.len;
            const use_virtual_lanes = is_grid_lanes && has_intrinsic_auto_rep && has_explicit_child && child_size > 0.0 && (!tr.is_auto_fit || virtual_auto_fit);
            const track_has_child = track_child_max_sizes.contains(tr_idx) || use_virtual_lanes;
            const c_min = if (use_virtual_lanes) @max(track_child_min_sizes.get(tr_idx) ?? 0.0, child_size) else (track_child_min_sizes.get(tr_idx) ?? 0.0);
            const c_max = if (use_virtual_lanes) @max(track_child_max_sizes.get(tr_idx) ?? 0.0, child_size) else (track_child_max_sizes.get(tr_idx) ?? 0.0);
            tr.track_has_child = track_has_child;
            if (p2IsZeroLiteral(t_low)) {
                tr.base = 0.0; tr.limit = 0.0;
            } else if (pct_base == 0.0 && p2EndsWith(t_low, "%") && p2IsSimpleNumber(t_low[0 .. t_low.len - 1])) {
                tr.pct_val = p2ParseF64(t_low[0 .. t_low.len - 1]);
                tr.base = c_max; tr.limit = c_max;
            } else if (p2IsGridLenOrCalc(t)) {
                const px = @max(0.0, p2EvalCssLengthExpr(p, t, pct_base, fs_g) ?? 0.0);
                tr.base = px; tr.limit = px;
            } else if (p2EndsWith(t_low, "fr") && p2IsSimpleNumber(t_low[0 .. t_low.len - 2])) {
                tr.flex = p2ParseF64(t_low[0 .. t_low.len - 2]) ?? 0.0;
                tr.base = c_min;
                tr.limit = std.math.inf(f64);
                tr.intrinsic_limit = c_max;
                tr.min_type = "auto"; tr.max_type = "flex";
            } else if (std.mem.eql(u8, t_low, "min-content")) {
                tr.base = c_min; tr.limit = c_min;
                tr.intrinsic_limit = if (span1_tracks.contains(tr_idx)) c_min else null;
                tr.min_type = "min-content"; tr.max_type = "min-content";
            } else if (std.mem.eql(u8, t_low, "max-content")) {
                tr.base = c_max; tr.limit = c_max;
                tr.intrinsic_limit = if (span1_tracks.contains(tr_idx)) c_max else null;
                tr.min_type = "max-content"; tr.max_type = "max-content";
            } else if (std.mem.eql(u8, t_low, "auto")) {
                tr.base = c_min; tr.limit = std.math.inf(f64); tr.is_auto_max = true;
                tr.intrinsic_limit = if (span1_tracks.contains(tr_idx)) c_max else null;
                tr.min_type = "auto"; tr.max_type = "auto";
            } else if (p2StartsWithIC(t, "fit-content(") && t[t.len - 1] == ')') {
                const arg = p2Trim(t[12 .. t.len - 1]);
                const arg_px = @max(0.0, p2EvalCssLengthExpr(p, arg, pct_base, fs_g) ?? 0.0);
                const sz = if (track_has_child) @min(c_max, @max(c_min, arg_px)) else 0.0;
                tr.base = sz; tr.limit = sz;
                tr.min_type = "auto"; tr.max_type = "auto";
            } else if (p2StartsWithIC(t, "minmax(") && t[t.len - 1] == ')') {
                const inner = t[7 .. t.len - 1];
                const parts = p2SplitGridComma(p.alloc, inner);
                if (parts.len == 2) {
                    const p0 = p2Trim(parts[0]);
                    const p0l = p2ToLowerAlloc(p.alloc, p0);
                    const p1 = p2Trim(parts[1]);
                    const p1l = p2ToLowerAlloc(p.alloc, p1);
                    let min_v: f64 = 0.0;
                    if (std.mem.eql(u8, p0l, "auto") || std.mem.eql(u8, p0l, "min-content")) {
                        min_v = c_min;
                        tr.min_type = p0l;
                    } else if (std.mem.eql(u8, p0l, "max-content")) {
                        min_v = c_max;
                        tr.min_type = p0l;
                    } else {
                        min_v = @max(0.0, p2EvalCssLengthExpr(p, p0, pct_base, fs_g) ?? 0.0);
                    }
                    let max_v: f64 = 0.0;
                    if (std.mem.eql(u8, p1l, "auto")) {
                        max_v = std.math.inf(f64); tr.is_auto_max = true; tr.max_type = "auto";
                    } else if (std.mem.eql(u8, p1l, "min-content")) {
                        max_v = c_min; tr.max_type = p1l;
                    } else if (std.mem.eql(u8, p1l, "max-content")) {
                        max_v = c_max; tr.max_type = p1l;
                    } else if (p2EndsWith(p1l, "fr") && p2IsSimpleNumber(p1l[0 .. p1l.len - 2])) {
                        tr.flex = p2ParseF64(p1l[0 .. p1l.len - 2]) ?? 0.0;
                        max_v = std.math.inf(f64);
                        tr.max_type = "flex";
                    } else {
                        max_v = @max(0.0, p2EvalCssLengthExpr(p, p1, pct_base, fs_g) ?? 0.0);
                    }
                    tr.base = min_v;
                    tr.limit = @max(min_v, max_v);
                    tr.intrinsic_limit = tr.limit;
                    if (track_has_child) {
                        if (std.mem.eql(u8, p0l, "auto") || std.mem.eql(u8, p0l, "min-content")) {
                            tr.base = @min(tr.limit, @max(tr.base, c_min));
                        } else if (std.mem.eql(u8, p0l, "max-content")) {
                            tr.base = @min(tr.limit, @max(tr.base, c_max));
                        }
                        if (std.mem.eql(u8, p1l, "auto") || std.mem.eql(u8, p1l, "max-content")) {
                            tr.intrinsic_limit = @min(tr.limit, @max(tr.base, c_max));
                        } else if (std.mem.eql(u8, p1l, "min-content")) {
                            tr.intrinsic_limit = @min(tr.limit, @max(tr.base, c_min));
                        }
                    }
                }
            }
            tr.used = tr.base;
            tracks.items[tr_idx] = tr;
        }

        if (spanned_items.items.len > 0) {
            let si: usize = 1;
            while (si < spanned_items.items.len) : (si += 1) {
                let sj = si;
                while (sj > 0 && (spanned_items.items[sj - 1].end - spanned_items.items[sj - 1].start) > (spanned_items.items[sj].end - spanned_items.items[sj].start)) : (sj -= 1) {
                    const tmp = spanned_items.items[sj - 1];
                    spanned_items.items[sj - 1] = spanned_items.items[sj];
                    spanned_items.items[sj] = tmp;
                }
            }
            let batch_start: usize = 0;
            while (batch_start < spanned_items.items.len) {
                const cur_span = spanned_items.items[batch_start].end - spanned_items.items[batch_start].start;
                let batch_end = batch_start + 1;
                while (batch_end < spanned_items.items.len &&
                    (spanned_items.items[batch_end].end - spanned_items.items[batch_end].start) == cur_span) : (batch_end += 1) {}
                let pass_kind: u8 = 0;
                while (pass_kind < 4) : (pass_kind += 1) {
                    const is_base = (pass_kind < 2);
                    let bi = batch_start;
                    while (bi < batch_end) : (bi += 1) {
                        const sp = spanned_items.items[bi];
                        let span_indices: std.ArrayListUnmanaged(usize) = .empty;
                        let ti2 = sp.start;
                        while (ti2 < sp.end && ti2 < tracks.items.len) : (ti2 += 1) {
                            span_indices.append(p.alloc, ti2) catch {};
                        }
                        if (span_indices.items.len == 0) continue;
                        const size_val = if (pass_kind == 0 || pass_kind == 2) sp.min else sp.max;
                        p2DistributeSpan(p, tracks.items, span_indices.items, size_val, pass_kind, is_base);
                    }
                }
                batch_start = batch_end;
            }
        }

        let total_base: f64 = 0.0;
        let total_flex: f64 = 0.0;
        let non_flex_base: f64 = 0.0;
        const GrowTrack = struct { idx: usize, cap: f64 };
        let growable: std.ArrayListUnmanaged(GrowTrack) = .empty;
        let auto_tracks: std.ArrayListUnmanaged(usize) = .empty;
        tr_idx = 0;
        while (tr_idx < tracks.items.len) : (tr_idx += 1) {
            const tr = tracks.items[tr_idx];
            if (tr.is_auto_fit && !tr.track_has_child) continue;
            total_base += tr.base;
            const is_flex = std.mem.eql(u8, tr.max_type, "flex");
            if (tr.flex > 0.0) total_flex += tr.flex else non_flex_base += tr.base;
            const cap_lim = tr.intrinsic_limit ?? tr.limit;
            if (!is_flex && std.math.isFinite(cap_lim) && cap_lim > tr.base) {
                growable.append(p.alloc, GrowTrack{ idx: tr_idx, cap: cap_lim }) catch {};
            }
            if (tr.is_auto_max && !is_flex) auto_tracks.append(p.alloc, tr_idx) catch {};
        }

        let avail_space: f64 = pct_base;
        if (pct_base == 0.0) {
            avail_space = std.math.inf(f64);
            const self_max_raw = p2Trim(p2MapGet(p, p.cmap, if (gi == 0) "max-width" else "max-height"));
            if (self_max_raw.len > 0 && !p2EqlIC(self_max_raw, "none") && p2IndexOfIC(self_max_raw, "%") == null) {
                if (m_px := p2EvalCssLengthExpr(p, self_max_raw, 0.0, fs_g)) {
                    avail_space = @min(avail_space, @max(0.0, m_px));
                }
            }
            if (gi == 0 && p2IsValidObj(p.element)) {
                let cur_p = p2GetPropStr(p.ctx, p.element, "parentElement");
                while (p2IsValidObj(cur_p)) {
                    const p_map = p2CollectRawComputedMapReadonly(p, cur_p, "");
                    const p_fs_raw = p2MapGet(p, p_map, "font-size");
                    const p_fs = p2EvalCssLengthExpr(p, if (p_fs_raw.len > 0) p_fs_raw else "16px", 16.0, 16.0) ?? 16.0;
                    const p_w_raw = p2Trim(p2MapGet(p, p_map, "width"));
                    if (p_w_raw.len > 0 && !p2EqlIC(p_w_raw, "auto") && p2IndexOfIC(p_w_raw, "%") == null) {
                        if (pw := p2EvalCssLengthExpr(p, p_w_raw, 0.0, p_fs)) {
                            avail_space = @min(avail_space, @max(0.0, pw));
                        }
                    }
                    const p_mw_raw = p2Trim(p2MapGet(p, p_map, "max-width"));
                    if (p_mw_raw.len > 0 && !p2EqlIC(p_mw_raw, "none") && p2IndexOfIC(p_mw_raw, "%") == null) {
                        if (pmw := p2EvalCssLengthExpr(p, p_mw_raw, 0.0, p_fs)) {
                            avail_space = @min(avail_space, @max(0.0, pmw));
                        }
                    }
                    JS_FreeValue(p.ctx, p_map);
                    const nxt_p = p2GetPropStr(p.ctx, cur_p, "parentElement");
                    JS_FreeValue(p.ctx, cur_p);
                    cur_p = nxt_p;
                }
                JS_FreeValue(p.ctx, cur_p);
            }
        }

        if (growable.items.len > 0) {
            if (!std.math.isFinite(avail_space)) {
                for (g of growable.items) {
                    let tr = tracks.items[g.idx];
                    const add = @max(0.0, g.cap - tr.base);
                    if (tr.used < g.cap) tr.used = g.cap;
                    tracks.items[g.idx] = tr;
                    total_base += add;
                    non_flex_base += add;
                }
            } else if (avail_space > total_base) {
                const rem = avail_space - total_base;
                const gf_len: f64 = @floatFromInt(growable.items.len);
                const share = rem / gf_len;
                for (g of growable.items) {
                    let tr = tracks.items[g.idx];
                    const add = @min(g.cap - tr.base, share);
                    tr.used += add;
                    tracks.items[g.idx] = tr;
                    total_base += add;
                    non_flex_base += add;
                }
            }
        }

        const jc_ac_raw = p2Trim(p2MapGet(p, p.cmap, if (gi == 0) "justify-content" else "align-content"));
        const jc_ac = p2ToLowerAlloc(p.alloc, jc_ac_raw);
        const can_stretch = jc_ac.len == 0 || std.mem.eql(u8, jc_ac, "normal") || std.mem.eql(u8, jc_ac, "stretch");
        if (total_flex > 0.0 && pct_base > non_flex_base) {
            let frozen: std.ArrayListUnmanaged(bool) = .empty;
            let fi: usize = 0;
            while (fi < tracks.items.len) : (fi += 1) {
                frozen.append(p.alloc, (tracks.items[fi].is_auto_fit && !tracks.items[fi].track_has_child) || tracks.items[fi].flex <= 0.0) catch {};
            }
            let fr_px: f64 = 0.0;
            let loop_guard: usize = 0;
            while (loop_guard <= tracks.items.len) : (loop_guard += 1) {
                let rem_space = pct_base - non_flex_base;
                let rem_flex: f64 = 0.0;
                let ti_f: usize = 0;
                while (ti_f < tracks.items.len) : (ti_f += 1) {
                    const tr = tracks.items[ti_f];
                    if (tr.flex > 0.0 && !frozen.items[ti_f]) {
                        rem_flex += tr.flex;
                    } else if (tr.flex > 0.0 && frozen.items[ti_f]) {
                        rem_space -= tr.base;
                    }
                }
                if (rem_flex <= 0.0 || rem_space <= 0.0) {
                    fr_px = 0.0;
                    break;
                }
                fr_px = rem_space / @max(1.0, rem_flex);
                let any_frozen = false;
                ti_f = 0;
                while (ti_f < tracks.items.len) : (ti_f += 1) {
                    const tr = tracks.items[ti_f];
                    if (tr.flex > 0.0 && !frozen.items[ti_f] && tr.base > tr.flex * fr_px) {
                        frozen.items[ti_f] = true;
                        any_frozen = true;
                    }
                }
                if (!any_frozen) break;
            }
            let ti_apply: usize = 0;
            while (ti_apply < tracks.items.len) : (ti_apply += 1) {
                if (tracks.items[ti_apply].flex > 0.0 && !frozen.items[ti_apply]) {
                    tracks.items[ti_apply].used = @max(tracks.items[ti_apply].base, tracks.items[ti_apply].flex * fr_px);
                }
            }
        } else if (can_stretch && auto_tracks.items.len > 0 && pct_base > total_base) {
            const af_len: f64 = @floatFromInt(auto_tracks.items.len);
            const extra = (pct_base - total_base) / af_len;
            for (ai of auto_tracks.items) tracks.items[ai].used += extra;
        }

        if (pct_base == 0.0) {
            let sum_intrinsic: f64 = 0.0;
            let has_pct_track = false;
            for (tr of tracks.items) {
                sum_intrinsic += tr.used;
                if (tr.pct_val != null) has_pct_track = true;
            }
            if (has_pct_track && sum_intrinsic > 0.0) {
                for (*tr of tracks.items) {
                    if (pv := tr.pct_val) tr.used = sum_intrinsic * (pv / 100.0);
                }
            }
        }

        for (*tr of tracks.items) {
            if (tr.is_auto_fit && !tr.track_has_child) tr.used = 0.0;
        }

        let raw_out: std.ArrayListUnmanaged([]const u8) = .empty;
        if (li := leading_implicit) raw_out.append(p.alloc, p2FormatCssPx(p, li)) catch {};
        for (it of items.items) {
            if (it.kind == 0) raw_out.append(p.alloc, it.val) catch {}
            else if (it.kind == 1) raw_out.append(p.alloc, p2FormatCssPx(p, tracks.items[it.track_idx].used)) catch {}
            else raw_out.append(p.alloc, it.val) catch {};
        }

        let max_child_idx: i64 = @as(i64, @intCast(tracks.items.len)) - 1;
        let it_map = track_child_max_sizes.keyIterator();
        while (k_ptr := it_map.next()) {
            const k_i: i64 = @intCast(k_ptr.*);
            if (k_i > max_child_idx) max_child_idx = k_i;
        }
        let ex_idx: i64 = @intCast(tracks.items.len);
        while (ex_idx <= max_child_idx) : (ex_idx += 1) {
            const u_idx: usize = @intCast(ex_idx);
            raw_out.append(p.alloc, p2FormatCssPx(p, track_child_max_sizes.get(u_idx) ?? 0.0)) catch {};
        }

        let merged: std.ArrayListUnmanaged([]const u8) = .empty;
        for (cur_t of raw_out.items) {
            if (cur_t.len >= 2 && cur_t[0] == '[' && cur_t[cur_t.len - 1] == ']' && merged.items.len > 0) {
                const prev = merged.items[merged.items.len - 1];
                if (prev.len >= 2 && prev[0] == '[' && prev[prev.len - 1] == ']') {
                    const prev_names = p2Trim(prev[1 .. prev.len - 1]);
                    const cur_names = p2Trim(cur_t[1 .. cur_t.len - 1]);
                    const combined = p2Trim(p2Concat3(p.alloc, prev_names, " ", cur_names));
                    if (combined.len > 0) {
                        merged.items[merged.items.len - 1] = p2Concat3(p.alloc, "[", combined, "]");
                    }
                    continue;
                }
            }
            merged.append(p.alloc, cur_t) catch {};
        }
        p2MapSet(p, p.cmap, g_prop, p2JoinSlices(p.alloc, merged.items, " "));
    }
}

fn p2MakeGridItem(kind: u8, val: []const u8, is_auto_fit: bool): P2GridTrackItem {
    return P2GridTrackItem{
        kind: kind,
        val: val,
        is_auto_fit: is_auto_fit,
        track_idx: 0,
        track_has_child: false,
        base: 0.0,
        limit: 0.0,
        intrinsic_limit: null,
        used: 0.0,
        flex: 0.0,
        is_auto_max: false,
        pct_val: null,
        min_type: "fixed",
        max_type: "fixed",
    };
}

fn p2ResolveNoGridTrack(p: P2Ctx, t: []const u8, pct_base: f64, fs_g: f64): []const u8 {
    if (p2IsZeroLiteral(t)) return "0px";
    if (p2IsMathFuncStart(t) && p2IndexOfIC(t, "fr") != null) {
        const s_eval = p2EvalSignCalls(p, t);
        let buf: std.ArrayListUnmanaged(u8) = .empty;
        let i: usize = 0;
        let has_fr = false;
        while (i < s_eval.len) {
            const left_ok = i == 0 || (!p2IsAlpha(s_eval[i - 1]) && !p2IsDigit(s_eval[i - 1]));
            if (left_ok) {
                if (nu := p2ParseNumWithUnitAt(s_eval, i)) {
                    if (p2EqlIC(nu.unit, "fr")) {
                        has_fr = true;
                        buf.appendSlice(p.alloc, s_eval[i .. nu.end - 2]) catch {};
                        i = nu.end;
                        continue;
                    }
                }
            }
            buf.append(p.alloc, s_eval[i]) catch {};
            i += 1;
        }
        if (has_fr) {
            if (fv := p2EvalCssMathGlobal(p, buf.items)) {
                if (!std.math.isNan(fv) && !std.math.isInf(fv)) {
                    return std.fmt.allocPrint(p.alloc, "{s}fr", .{p2FmtNum6(p.alloc, fv)}) catch t;
                }
            }
        }
    }
    if (p2IsGridLenOrCalc(t)) {
        if (p2EndsWith(t, "%")) return t;
        if (px := p2EvalCssLengthExpr(p, t, pct_base, fs_g)) {
            return p2FormatCssPx(p, if (px < 0.0) 0.0 else px);
        }
    }
    return t;
}

fn p2ProcessImageResolution(p: P2Ctx) {
    const raw = p2Trim(p2MapGet(p, p.cmap, "image-resolution"));
    if (raw.len == 0) return;
    if (!p2IsMathFuncStart(raw) && p2IndexOfIC(raw, "calc(") == null) return;
    const toks = p2SplitTopLevelWs(p.alloc, raw);
    if (toks.len == 0) return;
    let out_toks: std.ArrayListUnmanaged([]const u8) = .empty;
    let changed = false;
    for (tk of toks) {
        if (p2IsMathFuncStart(tk)) {
            const s_eval = p2EvalSignCalls(p, tk);
            let buf: std.ArrayListUnmanaged(u8) = .empty;
            let i: usize = 0;
            let out_unit: []const u8 = "dppx";
            let has_res_unit = false;
            while (i < s_eval.len) {
                const left_ok = i == 0 || (!p2IsAlpha(s_eval[i - 1]) && !p2IsDigit(s_eval[i - 1]));
                if (left_ok) {
                    if (nu := p2ParseNumWithUnitAt(s_eval, i)) {
                        if (p2EqlIC(nu.unit, "dpi")) {
                            has_res_unit = true;
                            out_unit = "dpi";
                            const vs = std.fmt.allocPrint(p.alloc, "{d}", .{nu.num}) catch "";
                            buf.appendSlice(p.alloc, vs) catch {};
                            i = nu.end;
                            continue;
                        } else if (p2EqlIC(nu.unit, "dpcm")) {
                            has_res_unit = true;
                            out_unit = "dpi";
                            const vs = std.fmt.allocPrint(p.alloc, "{d}", .{nu.num * 2.54}) catch "";
                            buf.appendSlice(p.alloc, vs) catch {};
                            i = nu.end;
                            continue;
                        } else if (p2EqlIC(nu.unit, "dppx") || p2EqlIC(nu.unit, "x")) {
                            has_res_unit = true;
                            const vs = std.fmt.allocPrint(p.alloc, "{d}", .{nu.num * 96.0}) catch "";
                            buf.appendSlice(p.alloc, vs) catch {};
                            i = nu.end;
                            continue;
                        }
                    }
                }
                buf.append(p.alloc, s_eval[i]) catch {};
                i += 1;
            }
            if (has_res_unit) {
                if (rv := p2EvalCssMathGlobal(p, buf.items)) {
                    if (!std.math.isNan(rv) && !std.math.isInf(rv)) {
                        const final_v = if (std.mem.eql(u8, out_unit, "dppx")) rv / 96.0 else rv;
                        const s_res = std.fmt.allocPrint(p.alloc, "{s}{s}", .{ p2FmtNum6(p.alloc, final_v), out_unit }) catch tk;
                        out_toks.append(p.alloc, s_res) catch {};
                        changed = true;
                        continue;
                    }
                }
            }
        }
        out_toks.append(p.alloc, tk) catch {};
    }
    if (changed) {
        p2MapSet(p, p.cmap, "image-resolution", p2JoinSlices(p.alloc, out_toks.items, " "));
    }
}

// =========================================================================
// 10. Final Normalization & Font-Variation / Font-Width
// =========================================================================

fn p2FontWidthKeyword(low: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, low, "ultra-condensed")) return "50%";
    if (std.mem.eql(u8, low, "extra-condensed")) return "62.5%";
    if (std.mem.eql(u8, low, "condensed")) return "75%";
    if (std.mem.eql(u8, low, "semi-condensed")) return "87.5%";
    if (std.mem.eql(u8, low, "normal")) return "100%";
    if (std.mem.eql(u8, low, "semi-expanded")) return "112.5%";
    if (std.mem.eql(u8, low, "expanded")) return "125%";
    if (std.mem.eql(u8, low, "extra-expanded")) return "150%";
    if (std.mem.eql(u8, low, "ultra-expanded")) return "200%";
    return null;
}

fn p2ProcessFinalProps(p: P2Ctx) {
    const fca_val = p2MapGet(p, p.cmap, "forced-color-adjust");
    if (fca_val.len == 0 || std.mem.eql(u8, fca_val, "initial") || std.mem.eql(u8, fca_val, "revert") || std.mem.eql(u8, fca_val, "revert-layer")) {
        p2MapSet(p, p.cmap, "forced-color-adjust", "auto");
    } else {
        p2MapSet(p, p.cmap, "forced-color-adjust", p2ToLowerAlloc(p.alloc, fca_val));
    }

    const ca_val = p2MapGet(p, p.cmap, "color-adjust");
    if (ca_val.len == 0 || std.mem.eql(u8, ca_val, "initial") || std.mem.eql(u8, ca_val, "revert") || std.mem.eql(u8, ca_val, "revert-layer")) {
        p2MapSet(p, p.cmap, "color-adjust", "economy");
    } else {
        p2MapSet(p, p.cmap, "color-adjust", p2ToLowerAlloc(p.alloc, ca_val));
    }

    const pca_val = p2MapGet(p, p.cmap, "print-color-adjust");
    if (pca_val.len == 0 || std.mem.eql(u8, pca_val, "initial") || std.mem.eql(u8, pca_val, "revert") || std.mem.eql(u8, pca_val, "revert-layer")) {
        p2MapSet(p, p.cmap, "print-color-adjust", "economy");
    } else {
        p2MapSet(p, p.cmap, "print-color-adjust", p2ToLowerAlloc(p.alloc, pca_val));
    }

    const hlc_val = p2MapGet(p, p.cmap, "hyphenate-limit-chars");
    if (hlc_val.len == 0 || std.mem.eql(u8, hlc_val, "initial")) {
        p2MapSet(p, p.cmap, "hyphenate-limit-chars", "auto");
    } else if (p2IndexOfIC(hlc_val, "calc(") != null) {
        const parts = p2SplitTopLevelWs(p.alloc, hlc_val);
        let out: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of parts) {
            if (p2StartsWithIC(t, "calc(") && t.len > 5 && t[t.len - 1] == ')') {
                if (v := p2EvalSimpleMath(p2Trim(t[5 .. t.len - 1]))) {
                    let ri: i64 = @intFromFloat(@round(v));
                    if (ri < 0) ri = 0;
                    out.append(p.alloc, p2FmtInt(p.alloc, ri)) catch {};
                    continue;
                }
            }
            out.append(p.alloc, t) catch {};
        }
        p2MapSet(p, p.cmap, "hyphenate-limit-chars", p2JoinSlices(p.alloc, out.items, " "));
    }

    const norm_keys: [4][]const u8 = [ "text-autospace", "text-spacing-trim", "background-blend-mode", "mix-blend-mode" ];
    for (nk of norm_keys) {
        const nv = p2MapGet(p, p.cmap, nk);
        if (nv.len == 0 || std.mem.eql(u8, nv, "initial") || std.mem.eql(u8, nv, "revert") || std.mem.eql(u8, nv, "revert-layer")) {
            p2MapSet(p, p.cmap, nk, "normal");
        }
    }

    const iso_val = p2MapGet(p, p.cmap, "isolation");
    if (iso_val.len == 0 || std.mem.eql(u8, iso_val, "initial") || std.mem.eql(u8, iso_val, "revert") || std.mem.eql(u8, iso_val, "revert-layer")) {
        p2MapSet(p, p.cmap, "isolation", "auto");
    }

    const none_keys: [3][]const u8 = [ "text-fit", "text-group-align", "word-space-transform" ];
    for (nk of none_keys) {
        const nv = p2MapGet(p, p.cmap, nk);
        if (nv.len == 0 || std.mem.eql(u8, nv, "initial")) p2MapSet(p, p.cmap, nk, "none");
    }

    const tfv = p2MapGet(p, p.cmap, "text-fit");
    if (tfv.len > 0 && p2IndexOfIC(tfv, "consistent") != null) {
        const toks = p2SplitTopLevelWs(p.alloc, tfv);
        let kept: std.ArrayListUnmanaged([]const u8) = .empty;
        for (t of toks) {
            if (!std.mem.eql(u8, t, "consistent")) kept.append(p.alloc, t) catch {};
        }
        const joined = p2JoinSlices(p.alloc, kept.items, " ");
        p2MapSet(p, p.cmap, "text-fit", if (joined.len > 0) joined else "none");
    }

    const inter_v = p2MapGet(p, p.cmap, "interactivity");
    if (inter_v.len == 0 || std.mem.eql(u8, inter_v, "initial")) p2MapSet(p, p.cmap, "interactivity", "auto");

    const hp_v = p2MapGet(p, p.cmap, "hanging-punctuation");
    if (hp_v.len == 0 || std.mem.eql(u8, hp_v, "initial")) p2MapSet(p, p.cmap, "hanging-punctuation", "none");

    const norm_fn = p2GetPropStr(p.ctx, p.global_obj, "__capsurf_normalizeCssValue");
    defer JS_FreeValue(p.ctx, norm_fn);
    if (JS_IsFunction(p.ctx, norm_fn)) {
        const canon_props: [23][]const u8 = [
            "counter-reset", "counter-increment", "counter-set", "animation-name", "text-transform",
            "grid-auto-flow", "scrollbar-gutter", "text-decoration-line", "text-decoration-skip-spaces", "text-decoration-inset",
            "aspect-ratio", "text-emphasis-position", "text-emphasis-style", "text-underline-position",
            "font-synthesis", "font-variant-numeric", "font-variant-east-asian", "font-variant-ligatures",
            "hyphenate-character", "hyphenate-limit-chars", "hanging-punctuation", "position-area", "container-type",
        ];
        for (ck of canon_props) {
            const cv = p2MapGet(p, p.cmap, ck);
            if (cv.len > 0) {
                const jk = jsNewString(p.ctx, ck);
                const jv = jsNewString(p.ctx, cv);
                let args: [2]JSValue = [jk, jv];
                const res = JS_Call(p.ctx, norm_fn, p.global_obj, 2, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(p.ctx, jk);
                JS_FreeValue(p.ctx, jv);
                if (jsIsException(res)) {
                    p2ClearEx(p.ctx);
                } else {
                    const ns = p2JsToStr(p.ctx, p.alloc, res);
                    JS_FreeValue(p.ctx, res);
                    if (ns.len > 0) p2MapSet(p, p.cmap, ck, ns);
                }
            }
        }
        const pa_cv = p2Trim(p2MapGet(p, p.cmap, "position-area"));
        if (pa_cv.len > 0 && !std.mem.eql(u8, pa_cv, "none")) {
            const pa_norm = p2ComputePositionArea(p.alloc, pa_cv);
            if (!std.mem.eql(u8, pa_norm, pa_cv)) p2MapSet(p, p.cmap, "position-area", pa_norm);
        }
        const cs_props: [8][]const u8 = [
            "min-width", "min-height", "max-width", "max-height",
            "min-block-size", "min-inline-size", "max-block-size", "max-inline-size",
        ];
        for (ck of cs_props) {
            const cv = p2Trim(p2MapGet(p, p.cmap, ck));
            if (cv.len >= 12 && p2StartsWithIC(cv, "calc-size(")) {
                const jk = jsNewString(p.ctx, ck);
                const jv = jsNewString(p.ctx, cv);
                let args: [2]JSValue = [jk, jv];
                const res = JS_Call(p.ctx, norm_fn, p.global_obj, 2, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(p.ctx, jk);
                JS_FreeValue(p.ctx, jv);
                if (jsIsException(res)) {
                    p2ClearEx(p.ctx);
                } else {
                    const ns = p2JsToStr(p.ctx, p.alloc, res);
                    JS_FreeValue(p.ctx, res);
                    if (ns.len > 0) p2MapSet(p, p.cmap, ck, ns);
                }
            }
        }
    }

    const fvs_raw = p2Trim(p2MapGet(p, p.cmap, "font-variation-settings"));
    if (fvs_raw.len > 0 && !p2EqlIC(fvs_raw, "normal")) {
        const fvs_items = p2SplitTopLevelComma(p.alloc, fvs_raw, true);
        const FvsEntry = struct { tag: []const u8, v: []const u8 };
        let entries: std.ArrayListUnmanaged(FvsEntry) = .empty;
        let fvs_ok = fvs_items.len > 0;
        for (item_raw of fvs_items) {
            const it = p2Trim(item_raw);
            if (it.len < 6 || (it[0] != '"' && it[0] != '\'')) { fvs_ok = false; break; }
            const q = it[0];
            if (it[5] != q) { fvs_ok = false; break; }
            const tag = it[1..5];
            let v = p2Trim(it[6..]);
            if (v.len == 0) { fvs_ok = false; break; }
            if (p2StartsWithIC(v, "calc(") && v.len > 5 && v[v.len - 1] == ')') {
                if (nv := p2EvalSimpleMath(p2Trim(v[5 .. v.len - 1]))) {
                    v = p2FmtNum6(p.alloc, nv);
                }
            } else if (nv := p2ParseF64(v)) {
                v = p2FmtNum6(p.alloc, nv);
            }
            let replaced = false;
            for (*e of entries.items) {
                if (std.mem.eql(u8, e.tag, tag)) { e.v = v; replaced = true; break; }
            }
            if (!replaced) entries.append(p.alloc, FvsEntry{ tag: tag, v: v }) catch {};
        }
        if (fvs_ok && entries.items.len > 0) {
            let si: usize = 1;
            while (si < entries.items.len) : (si += 1) {
                let sj = si;
                while (sj > 0 && std.mem.order(u8, entries.items[sj - 1].tag, entries.items[sj].tag) == .gt) : (sj -= 1) {
                    const tmp = entries.items[sj - 1];
                    entries.items[sj - 1] = entries.items[sj];
                    entries.items[sj] = tmp;
                }
            }
            let out_fvs: std.ArrayListUnmanaged([]const u8) = .empty;
            for (e of entries.items) {
                out_fvs.append(p.alloc, p2Concat3(p.alloc, "\"", p2Concat3(p.alloc, e.tag, "\" ", e.v), "")) catch {};
            }
            p2MapSet(p, p.cmap, "font-variation-settings", p2JoinSlices(p.alloc, out_fvs.items, ", "));
        }
    }

    const f_stretch_raw = p2Trim(p2MapGet(p, p.cmap, "font-stretch"));
    const fw_get = p2Trim(p2MapGet(p, p.cmap, "font-width"));
    let f_width_raw = if (fw_get.len > 0) fw_get else "100%";
    if (f_stretch_raw.len > 0 && !p2EqlIC(f_stretch_raw, "normal") && std.mem.eql(u8, f_width_raw, "100%")) {
        f_width_raw = f_stretch_raw;
        p2MapSet(p, p.cmap, "font-width", f_stretch_raw);
    }
    const f_width_low = p2ToLowerAlloc(p.alloc, f_width_raw);
    if (kw := p2FontWidthKeyword(f_width_low)) {
        p2MapSet(p, p.cmap, "font-width", kw);
    } else if (p2IsMathFuncStart(f_width_raw)) {
        let fw_parent_fs: f64 = 16.0;
        let p_el = p2GetPropStr(p.ctx, p.element, "parentElement");
        if (!p2IsValidObj(p_el)) {
            JS_FreeValue(p.ctx, p_el);
            p_el = p2GetPropStr(p.ctx, p.element, "parentNode");
        }
        defer JS_FreeValue(p.ctx, p_el);
        if (p2IsValidObj(p_el)) {
            const nt_v = p2GetPropStr(p.ctx, p_el, "nodeType");
            let nt: i32 = 0;
            * = JS_ToInt32(p.ctx, &nt, nt_v);
            JS_FreeValue(p.ctx, nt_v);
            if (nt == 1) {
                const pm = p2CollectRawComputedMapReadonly(p, p_el, "");
                defer JS_FreeValue(p.ctx, pm);
                const pfs = p2Trim(p2MapGet(p, pm, "font-size"));
                if (ppx := p2EvalCssLengthExpr(p, if (pfs.len > 0) pfs else "16px", 16.0, 16.0)) {
                    if (ppx > 0.0) fw_parent_fs = ppx;
                }
            }
        }
        if (nv := p2EvalCssLengthExpr(p, p2EvalSignCalls(p, f_width_raw), 100.0, fw_parent_fs)) {
            const clamped = if (nv < 0.0) 0.0 else nv;
            p2MapSet(p, p.cmap, "font-width", p2Concat2(p.alloc, p2FmtNum6(p.alloc, clamped), "%"));
        }
    }
    let synced_fw = p2MapGet(p, p.cmap, "font-width");
    if (synced_fw.len == 0) synced_fw = p2MapGet(p, p.cmap, "font-stretch");
    if (synced_fw.len == 0) synced_fw = "100%";
    p2MapSet(p, p.cmap, "font-width", synced_fw);
    p2MapDelete(p, p.cmap, "font-stretch");
}

// =========================================================================
// 11. QJS Entry Point & Registration
// =========================================================================

@c fn qjs_win_applyUsedValuesPart2(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsUndefined();
    const element = unsafe { argv[0] };
    const cmap = unsafe { argv[1] };
    if (!p2IsValidObj(cmap)) return jsUndefined();

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    const pseudo = if (argc >= 3 && !p2IsNullOrUndef(unsafe { argv[2] })) p2JsToStr(ctx, alloc, unsafe { argv[2] }) else "";
    const state_obj = if (argc >= 4) unsafe { argv[3] } else jsUndefined();

    let p = P2Ctx{
        ctx: ctx,
        global_obj: global_obj,
        alloc: alloc,
        element: element,
        cmap: cmap,
        pseudo: pseudo,
        state_obj: state_obj,
        font_size: 16.0,
        ch_unit: 8.0,
        ex_unit: 8.0,
        el_color: "rgb(0, 0, 0)",
    };

    if (p2IsValidObj(state_obj)) {
        const fs_v = p2GetPropStr(ctx, state_obj, "fontSize");
        defer JS_FreeValue(ctx, fs_v);
        if (fs_n := p2JsToF64Opt(ctx, fs_v)) {
            if (fs_n > 0.0) p.font_size = fs_n;
        }
    }
    if (p.font_size == 16.0) {
        const fs_s = p2MapGet(p, cmap, "font-size");
        if (fs_s.len > 0) {
            if (fs_n := p2EvalCssLengthExpr(p, fs_s, 16.0, 16.0)) {
                if (fs_n > 0.0) p.font_size = fs_n;
            }
        }
    }

    p2ProcessOffsetProps(p);
    p2ProcessCalcIntAndCounterProps(p);
    p2ProcessTimeAndTimingProps(p);
    p2ProcessImageResolution(p);
    p2ProcessColorAndTextProps(&p);
    p2ProcessBorderImageProps(p);
    p2ProcessMiscLayoutAndFilterProps(p);
    p2ProcessFontAndShadowProps(p);
    p2ProcessImagesAndBgProps(p);
    p2ProcessShapesAndMiscTail(p);
    p2ProcessGridTemplateTracks(p);
    p2ProcessFinalProps(p);

    {
        const sc_v = p2Trim(p2MapGet(p, cmap, "scale"));
        if (sc_v.len > 0 && p2EqlIC(sc_v, "calc(nan)")) {
            p2MapSet(p, cmap, "scale", "0");
        }
    }

    return jsUndefined();
}

fn p2MapFontIsAhem(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, map_obj: JSValue, check_literal_ahem: bool): bool {
    if (!p2IsValidObj(map_obj)) return false;
    let ff_raw: []const u8 = "";
    const gfn = p2GetPropStr(ctx, map_obj, "get");
    if (JS_IsFunction(ctx, gfn)) {
        const jk1 = jsNewString(ctx, "font-family");
        let a1: [1]JSValue = [jk1];
        const rv1 = JS_Call(ctx, gfn, map_obj, 1, unsafe { @ptrCast(&a1[0]) });
        JS_FreeValue(ctx, jk1);
        if (jsIsException(rv1)) {
            p2ClearEx(ctx);
        } else {
            if (!p2IsNullOrUndef(rv1)) {
                let s_len: usize = 0;
                const s_ptr = JS_ToCStringLen2(ctx, &s_len, rv1, 0);
                if (s_ptr != null) {
                    if (s_len > 0) ff_raw = alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch "";
                    JS_FreeCString(ctx, s_ptr);
                }
            }
            JS_FreeValue(ctx, rv1);
        }
        if (ff_raw.len == 0) {
            const jk2 = jsNewString(ctx, "font");
            let a2: [1]JSValue = [jk2];
            const rv2 = JS_Call(ctx, gfn, map_obj, 1, unsafe { @ptrCast(&a2[0]) });
            JS_FreeValue(ctx, jk2);
            if (jsIsException(rv2)) {
                p2ClearEx(ctx);
            } else {
                if (!p2IsNullOrUndef(rv2)) {
                    let s_len: usize = 0;
                    const s_ptr = JS_ToCStringLen2(ctx, &s_len, rv2, 0);
                    if (s_ptr != null) {
                        if (s_len > 0) {
                            const full_f = alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch "";
                            let fi: usize = 0;
                            let found_px = false;
                            while (fi < full_f.len) : (fi += 1) {
                                if (fi + 2 <= full_f.len && p2EqlIC(full_f[fi .. fi + 2], "px")) {
                                    fi += 2;
                                    found_px = true;
                                    break;
                                }
                            }
                            if (found_px) {
                                if (fi < full_f.len && full_f[fi] == '/') {
                                    fi += 1;
                                    while (fi < full_f.len && full_f[fi] != ' ' && full_f[fi] != '\t') : (fi += 1) {}
                                }
                                ff_raw = p2Trim(full_f[fi..]);
                            } else {
                                ff_raw = full_f;
                            }
                        }
                        JS_FreeCString(ctx, s_ptr);
                    }
                }
                JS_FreeValue(ctx, rv2);
            }
        }
    }
    JS_FreeValue(ctx, gfn);
    if (ff_raw.len == 0) return false;
    if (check_literal_ahem && p2IndexOfIC(ff_raw, "ahem") != null) return true;

    const tbl = p2GetPropStr(ctx, global_obj, "__capsurf_loaded_ahem_families");
    if (!p2IsValidObj(tbl)) {
        JS_FreeValue(ctx, tbl);
        return false;
    }
    let matched = false;
    const parts = p2SplitTopLevelComma(alloc, ff_raw, false);
    for (part of parts) {
        let fam = p2Trim(part);
        if (fam.len >= 2 && ((fam[0] == '"' && fam[fam.len - 1] == '"') || (fam[0] == '\'' && fam[fam.len - 1] == '\''))) {
            fam = fam[1 .. fam.len - 1];
        }
        fam = p2Trim(fam);
        if (fam.len == 0) continue;
        const low = p2ToLowerAlloc(alloc, fam);
        let z = alloc.allocSentinel(u8, low.len, 0) catch continue;
        unsafe { @memcpy(z[0..low.len], low); }
        const v = unsafe { JS_GetPropertyStr(ctx, tbl, @ptrCast(z.ptr)) };
        const is_hit = JS_ToBool(ctx, v) != 0;
        JS_FreeValue(ctx, v);
        if (is_hit) {
            matched = true;
            break;
        }
    }
    JS_FreeValue(ctx, tbl);
    return matched;
}

fn p2ExtractFontSizeFromShorthand(font_raw: []const u8): f64? {
    const s = p2Trim(font_raw);
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] >= '0' && s[i] <= '9') {
            const start = i;
            while (i < s.len && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.')) : (i += 1) {}
            const num_s = s[start..i];
            if (i + 2 <= s.len && p2EqlIC(s[i .. i + 2], "px")) {
                const f = std.fmt.parseFloat(f64, num_s) catch continue;
                if (std.math.isFinite(f) && f > 0.0) return f;
            }
            continue;
        }
        i += 1;
    }
    return null;
}

fn p2RewriteChTokenToPx(alloc: std.mem.Allocator, tok: []const u8, ch_px: f64): ([]const u8)? {
    const t = p2Trim(tok);
    if (t.len < 3) return null;
    if (nu := p2ParseNumberAndUnit(t)) {
        if (p2EqlIC(nu.unit, "ch")) {
            const px = nu.num * ch_px;
            const num_s = p2FmtNum6(alloc, px);
            return std.fmt.allocPrint(alloc, "{s}px", .{ num_s }) catch null;
        }
    }
    return null;
}

fn p2GetMapStrSimple(ctx: *JSContext, alloc: std.mem.Allocator, map_obj: JSValue, key: []const u8): []const u8 {
    if (!p2IsValidObj(map_obj)) return "";
    const gfn = p2GetPropStr(ctx, map_obj, "get");
    defer JS_FreeValue(ctx, gfn);
    if (!JS_IsFunction(ctx, gfn)) return "";
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    let args: [1]JSValue = [jk];
    const rv = JS_Call(ctx, gfn, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(rv)) {
        p2ClearEx(ctx);
        return "";
    }
    defer JS_FreeValue(ctx, rv);
    if (p2IsNullOrUndef(rv)) return "";
    let s_len: usize = 0;
    const s_ptr = JS_ToCStringLen2(ctx, &s_len, rv, 0);
    if (s_ptr != null) {
        defer JS_FreeCString(ctx, s_ptr);
        if (s_len > 0) return alloc.dupe(u8, unsafe { s_ptr.?[0..s_len] }) catch "";
    }
    return "";
}

fn p2SetMapStrSimple(ctx: *JSContext, map_obj: JSValue, key: []const u8, val: []const u8) {
    if (!p2IsValidObj(map_obj)) return;
    const sfn = p2GetPropStr(ctx, map_obj, "set");
    defer JS_FreeValue(ctx, sfn);
    if (!JS_IsFunction(ctx, sfn)) return;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    const jv = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, jv);
    let args: [2]JSValue = [jk, jv];
    const rv = JS_Call(ctx, sfn, map_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(rv)) {
        p2ClearEx(ctx);
    } else {
        JS_FreeValue(ctx, rv);
    }
}

fn p2ResolveChInBgSize(ctx: *JSContext, alloc: std.mem.Allocator, cmap: JSValue, ch_px: f64) {
    const raw = p2Trim(p2GetMapStrSimple(ctx, alloc, cmap, "background-size"));
    if (raw.len == 0 || p2IndexOfIC(raw, "ch") == null) return;
    const layers = p2SplitTopLevelComma(alloc, raw, false);
    let out_layers: std.ArrayListUnmanaged([]const u8) = .empty;
    let changed = false;
    for (layer of layers) {
        const toks = p2SplitTopLevelWs(alloc, layer);
        let mapped: std.ArrayListUnmanaged([]const u8) = .empty;
        for (tk of toks) {
            if (rep := p2RewriteChTokenToPx(alloc, tk, ch_px)) {
                mapped.append(alloc, rep) catch {};
                changed = true;
            } else {
                mapped.append(alloc, tk) catch {};
            }
        }
        out_layers.append(alloc, p2JoinSlices(alloc, mapped.items, " ")) catch {};
    }
    if (changed) {
        p2SetMapStrSimple(ctx, cmap, "background-size", p2JoinSlices(alloc, out_layers.items, ", "));
    }
}

fn p2GetFontPxFromMap(ctx: *JSContext, alloc: std.mem.Allocator, map_obj: JSValue): f64 {
    const fs_s = p2GetMapStrSimple(ctx, alloc, map_obj, "font-size");
    if (fs_s.len > 0) {
        if (nu := p2ParseNumberAndUnit(fs_s)) {
            if (p2EqlIC(nu.unit, "px") && nu.num > 0.0) return nu.num;
        }
    }
    const f_sh = p2GetMapStrSimple(ctx, alloc, map_obj, "font");
    if (f_sh.len > 0) {
        if (fpx := p2ExtractFontSizeFromShorthand(f_sh)) return fpx;
    }
    return 16.0;
}

fn p2ApplyLoadedAhemChRewrite(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    element: JSValue,
    cmap: JSValue,
    norm_pseudo_s: []const u8,
) {
    const tbl = p2GetPropStr(ctx, global_obj, "__capsurf_loaded_ahem_families");
    const has_tbl = p2IsValidObj(tbl);
    JS_FreeValue(ctx, tbl);

    if (has_tbl) {
        const self_is_ahem = p2MapFontIsAhem(ctx, global_obj, alloc, cmap, false);
        const self_fs = p2GetFontPxFromMap(ctx, alloc, cmap);

        if (self_is_ahem) {
            const len_props: [6][]const u8 = ["width", "height", "min-width", "max-width", "min-height", "max-height"];
            for (kp of len_props) {
                let ch_count: f64 = -1.0;
                {
                    const raw = p2GetMapStrSimple(ctx, alloc, cmap, kp);
                    if (raw.len > 0) {
                        if (nu := p2ParseNumberAndUnit(p2Trim(raw))) {
                            if (p2EqlIC(nu.unit, "ch")) ch_count = nu.num;
                        }
                    }
                }
                if (ch_count >= 0.0) {
                    const num_s = p2FmtNum6(alloc, ch_count * self_fs);
                    const rep = std.fmt.allocPrint(alloc, "{s}px", .{ num_s }) catch "";
                    if (rep.len > 0) p2SetMapStrSimple(ctx, cmap, kp, rep);
                }
            }
            p2ResolveChInBgSize(ctx, alloc, cmap, self_fs);
        }
    }

    if (norm_pseudo_s.len > 0) {
        let fs_ch_count: f64 = -1.0;
        {
            const raw_fs = p2GetMapStrSimple(ctx, alloc, cmap, "font-size");
            if (raw_fs.len > 0) {
                if (nu := p2ParseNumberAndUnit(p2Trim(raw_fs))) {
                    if (p2EqlIC(nu.unit, "ch")) fs_ch_count = nu.num;
                }
            }
        }
        if (fs_ch_count >= 0.0) {
            const rc_fn = p2GetPropStr(ctx, global_obj, "__capsurf_win_collectRawComputedMapReadonly");
            if (JS_IsFunction(ctx, rc_fn)) {
                const j_empty = jsNewString(ctx, "");
                let rc_args: [2]JSValue = [element, j_empty];
                const orig_map = JS_Call(ctx, rc_fn, global_obj, 2, unsafe { @ptrCast(&rc_args[0]) });
                JS_FreeValue(ctx, j_empty);
                if (jsIsException(orig_map)) {
                    p2ClearEx(ctx);
                } else {
                    const orig_is_ahem = if (has_tbl) p2MapFontIsAhem(ctx, global_obj, alloc, orig_map, false) else false;
                    const orig_fs = p2GetFontPxFromMap(ctx, alloc, orig_map);
                    const ch_factor: f64 = if (orig_is_ahem) 1.0 else 0.5;
                    const num_s = p2FmtNum6(alloc, fs_ch_count * orig_fs * ch_factor);
                    const rep = std.fmt.allocPrint(alloc, "{s}px", .{ num_s }) catch "";
                    if (rep.len > 0) p2SetMapStrSimple(ctx, cmap, "font-size", rep);
                    JS_FreeValue(ctx, orig_map);
                }
            }
            JS_FreeValue(ctx, rc_fn);
        }
    }
}

@c fn qjs_win_applyUsedValuesToComputedMap(
    ctx: *JSContext,
    _: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    if (argc < 2) return jsUndefined();
    const element = unsafe { argv[0] };
    const cmap = unsafe { argv[1] };
    const norm_pseudo = if (argc >= 3) unsafe { argv[2] } else jsNewString(ctx, "");
    defer if (argc < 3) JS_FreeValue(ctx, norm_pseudo);
    if (!p2IsValidObj(element) || !p2IsValidObj(cmap)) return jsUndefined();

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    let rw_arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer rw_arena.deinit();
    const rw_alloc = rw_arena.allocator();
    const norm_pseudo_s = if (!p2IsNullOrUndef(norm_pseudo)) p2JsToStr(ctx, rw_alloc, norm_pseudo) else "";
    p2ApplyLoadedAhemChRewrite(ctx, global_obj, rw_alloc, element, cmap, norm_pseudo_s);

    const prev_active = JS_GetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl");
    * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl", JS_DupValue(ctx, element));

    const state_obj = JS_NewObject(ctx);
    let args: [4]JSValue = [element, cmap, norm_pseudo, state_obj];

    const f1 = JS_GetPropertyStr(ctx, global_obj, "__capsurf_win_applyUsedValuesPart1");
    let done = false;
    if (JS_IsFunction(ctx, f1)) {
        const r1 = JS_Call(ctx, f1, global_obj, 4, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(r1)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        } else {
            done = JS_ToBool(ctx, r1) != 0;
        }
        JS_FreeValue(ctx, r1);
    }
    JS_FreeValue(ctx, f1);

    if (!done) {
        const fmid = JS_GetPropertyStr(ctx, global_obj, "__capsurf_win_applyUsedValuesMid");
        if (JS_IsFunction(ctx, fmid)) {
            const rmid = JS_Call(ctx, fmid, global_obj, 4, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(rmid)) {
                const ex = JS_GetException(ctx);
                JS_FreeValue(ctx, ex);
            }
            JS_FreeValue(ctx, rmid);
        }
        JS_FreeValue(ctx, fmid);

        const r2 = qjs_win_applyUsedValuesPart2(ctx, global_obj, 4, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(r2)) {
            const ex = JS_GetException(ctx);
            JS_FreeValue(ctx, ex);
        }
        JS_FreeValue(ctx, r2);
    } else {
        const fs_after = p2GetFontPxFromMap(ctx, rw_alloc, cmap);
        const after_is_ahem = p2MapFontIsAhem(ctx, global_obj, rw_alloc, cmap, true);
        const ch_after = if (after_is_ahem) fs_after else (fs_after * 0.5);
        p2ResolveChInBgSize(ctx, rw_alloc, cmap, ch_after);
        const p_bidi = P2Ctx{
            ctx: ctx,
            global_obj: global_obj,
            alloc: rw_alloc,
            element: element,
            cmap: cmap,
            pseudo: norm_pseudo_s,
            state_obj: state_obj,
            font_size: fs_after,
            ch_unit: ch_after,
            ex_unit: fs_after * 0.5,
            el_color: "rgb(0, 0, 0)",
        };
        p2EnsureUaUnicodeBidi(p_bidi);
    }

    JS_FreeValue(ctx, state_obj);
    * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl", prev_active);
    return jsUndefined();
}

fn p2PosAreaShortBlock(k: []const u8): []const u8 {
    if (std.mem.eql(u8, k, "block-start")) return "start";
    if (std.mem.eql(u8, k, "block-end")) return "end";
    if (std.mem.eql(u8, k, "span-block-start")) return "span-start";
    if (std.mem.eql(u8, k, "span-block-end")) return "span-end";
    return "";
}

fn p2PosAreaShortInline(k: []const u8): []const u8 {
    if (std.mem.eql(u8, k, "inline-start")) return "start";
    if (std.mem.eql(u8, k, "inline-end")) return "end";
    if (std.mem.eql(u8, k, "span-inline-start")) return "span-start";
    if (std.mem.eql(u8, k, "span-inline-end")) return "span-end";
    return "";
}

fn p2PosAreaShortSelfBlock(k: []const u8): []const u8 {
    if (std.mem.eql(u8, k, "self-block-start")) return "self-start";
    if (std.mem.eql(u8, k, "self-block-end")) return "self-end";
    if (std.mem.eql(u8, k, "span-self-block-start")) return "span-self-start";
    if (std.mem.eql(u8, k, "span-self-block-end")) return "span-self-end";
    return "";
}

fn p2PosAreaShortSelfInline(k: []const u8): []const u8 {
    if (std.mem.eql(u8, k, "self-inline-start")) return "self-start";
    if (std.mem.eql(u8, k, "self-inline-end")) return "self-end";
    if (std.mem.eql(u8, k, "span-self-inline-start")) return "span-self-start";
    if (std.mem.eql(u8, k, "span-self-inline-end")) return "span-self-end";
    return "";
}

fn p2PosAreaAmbToBlock(k: []const u8): []const u8 {
    if (std.mem.eql(u8, k, "start")) return "block-start";
    if (std.mem.eql(u8, k, "end")) return "block-end";
    if (std.mem.eql(u8, k, "span-start")) return "span-block-start";
    if (std.mem.eql(u8, k, "span-end")) return "span-block-end";
    if (std.mem.eql(u8, k, "self-start")) return "self-block-start";
    if (std.mem.eql(u8, k, "self-end")) return "self-block-end";
    if (std.mem.eql(u8, k, "span-self-start")) return "span-self-block-start";
    if (std.mem.eql(u8, k, "span-self-end")) return "span-self-block-end";
    return "";
}

fn p2PosAreaAmbToInline(k: []const u8): []const u8 {
    if (std.mem.eql(u8, k, "start")) return "inline-start";
    if (std.mem.eql(u8, k, "end")) return "inline-end";
    if (std.mem.eql(u8, k, "span-start")) return "span-inline-start";
    if (std.mem.eql(u8, k, "span-end")) return "span-inline-end";
    if (std.mem.eql(u8, k, "self-start")) return "self-inline-start";
    if (std.mem.eql(u8, k, "self-end")) return "self-inline-end";
    if (std.mem.eql(u8, k, "span-self-start")) return "span-self-inline-start";
    if (std.mem.eql(u8, k, "span-self-end")) return "span-self-inline-end";
    return "";
}

fn p2ComputePositionArea(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const low = p2ToLowerAlloc(alloc, raw);
    const toks = p2SplitTopLevelWs(alloc, low);
    if (toks.len != 2) return low;
    // Ambiguous logical keyword paired with span-all
    if (std.mem.eql(u8, toks[1], "span-all")) {
        const blk = p2PosAreaAmbToBlock(toks[0]);
        if (blk.len > 0) return blk;
    }
    if (std.mem.eql(u8, toks[0], "span-all")) {
        const inl = p2PosAreaAmbToInline(toks[1]);
        if (inl.len > 0) return inl;
    }
    // Unambiguous block + inline (normalized order: block first)
    const blk1 = p2PosAreaShortBlock(toks[0]);
    const inl2 = p2PosAreaShortInline(toks[1]);
    if (blk1.len > 0 && inl2.len > 0) {
        if (std.mem.eql(u8, blk1, inl2)) return blk1;
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ blk1, inl2 }) catch low;
    }
    // Unambiguous self-block + self-inline (normalized order: self-block first)
    const sb1 = p2PosAreaShortSelfBlock(toks[0]);
    const si2 = p2PosAreaShortSelfInline(toks[1]);
    if (sb1.len > 0 && si2.len > 0) {
        if (std.mem.eql(u8, sb1, si2)) return sb1;
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ sb1, si2 }) catch low;
    }
    // Unambiguous block/self-block + center
    if (std.mem.eql(u8, toks[1], "center")) {
        if (blk1.len > 0) return std.fmt.allocPrint(alloc, "{s} center", .{ blk1 }) catch low;
        if (sb1.len > 0) return std.fmt.allocPrint(alloc, "{s} center", .{ sb1 }) catch low;
    }
    // center + unambiguous inline/self-inline
    if (std.mem.eql(u8, toks[0], "center")) {
        if (inl2.len > 0) return std.fmt.allocPrint(alloc, "center {s}", .{ inl2 }) catch low;
        if (si2.len > 0) return std.fmt.allocPrint(alloc, "center {s}", .{ si2 }) catch low;
    }
    // Also handle reversed inputs in case norm_fn wasn't invoked
    const inl1 = p2PosAreaShortInline(toks[0]);
    const blk2 = p2PosAreaShortBlock(toks[1]);
    if (inl1.len > 0 && blk2.len > 0) {
        if (std.mem.eql(u8, blk2, inl1)) return blk2;
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ blk2, inl1 }) catch low;
    }
    const si1 = p2PosAreaShortSelfInline(toks[0]);
    const sb2 = p2PosAreaShortSelfBlock(toks[1]);
    if (si1.len > 0 && sb2.len > 0) {
        if (std.mem.eql(u8, sb2, si1)) return sb2;
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ sb2, si1 }) catch low;
    }
    if (std.mem.eql(u8, toks[0], "center")) {
        if (blk2.len > 0) return std.fmt.allocPrint(alloc, "{s} center", .{ blk2 }) catch low;
        if (sb2.len > 0) return std.fmt.allocPrint(alloc, "{s} center", .{ sb2 }) catch low;
    }
    if (std.mem.eql(u8, toks[1], "center")) {
        if (inl1.len > 0) return std.fmt.allocPrint(alloc, "center {s}", .{ inl1 }) catch low;
        if (si1.len > 0) return std.fmt.allocPrint(alloc, "center {s}", .{ si1 }) catch low;
    }
    return low;
}

pub fn registerWindowCssUsedP2(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_win_applyUsedValuesPart2", qjs_win_applyUsedValuesPart2, 4);
    defineMethod(ctx, global, "__capsurf_win_applyUsedValuesToComputedMap", qjs_win_applyUsedValuesToComputedMap, 3);
}
