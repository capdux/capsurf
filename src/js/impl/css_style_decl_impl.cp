// src/js/impl/css_style_decl_impl.cp
// Native CP implementation for CSSStyleDeclaration inline style engine (Phase 1319A)

import { OwnedBytes, ManagedVec } from "cap:col";

import {
    JSContext,
    JSValue,
    JS_GetGlobalObject,
    JS_IsArray,
    JS_IsFunction,
    JS_NewObject,
    JS_NewArray,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToInt32,
    JS_FreeValue,
    jsInt,
    jsBool,
    jsToBool,
    jsNull,
    jsUndefined,
    jsNewString,
    jsIsException,
    jsIsUndefined,
    jsIsNull,
    defineMethod,
} from "../qjs_engine.cp";

struct StyleEntry {
    key: []const u8,
    name: []const u8,
    value: []const u8,
    priority: []const u8,
    pending_var: []const u8,
    pending_owner: []const u8,
}

fn csdDupe(alloc: std.mem.Allocator, s: []const u8): ([]u8)! {
    let ob = OwnedBytes.fromSlice(alloc, s)?;
    defer ob.deinit();
    return ob.toOwnedSlice()?;
}

struct StyleMap {
    entries: ManagedVec<StyleEntry>,

    static fn init(alloc: std.mem.Allocator): StyleMap {
        return StyleMap{
            entries: ManagedVec<StyleEntry>.init(alloc),
        };
    }

    fn findIdx(key: []const u8): usize? {
        let i: usize = 0;
        while (i < _.entries.items.len) : (i += 1) {
            if (std.mem.eql(u8, _.entries.items[i].key, key)) return i;
        }
        return null;
    }

    fn get(key: []const u8): StyleEntry? {
        if (idx := _.findIdx(key)) {
            return _.entries.items[idx];
        }
        return null;
    }

    fn delete(*_, key: []const u8): bool {
        if (idx := _.findIdx(key)) {
            * = _.entries.orderedRemove(idx);
            return true;
        }
        return false;
    }

    fn set(*_, alloc: std.mem.Allocator, key: []const u8, name: []const u8, value: []const u8, priority: []const u8, pending_var: []const u8, pending_owner: []const u8) {
        * = alloc;
        * = _.delete(key);
        _.entries.push(StyleEntry{
            key: key,
            name: name,
            value: value,
            priority: priority,
            pending_var: pending_var,
            pending_owner: pending_owner,
        }) catch {};
    }
}

fn isWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c';
}

fn containsIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn hasVarCall(s: []const u8): bool {
    return containsIgnoreCase(s, "var(");
}

fn hasAttrCall(s: []const u8): bool {
    return containsIgnoreCase(s, "attr(");
}

fn hasEnvCall(s: []const u8): bool {
    return containsIgnoreCase(s, "env(");
}

fn hasRandomItemCall(s: []const u8): bool {
    return containsIgnoreCase(s, "random-item(");
}

fn hasRandomCall(s: []const u8): bool {
    return containsIgnoreCase(s, "random(");
}

fn isCssWideKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "initial") ||
        std.ascii.eqlIgnoreCase(s, "inherit") ||
        std.ascii.eqlIgnoreCase(s, "unset") ||
        std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer") ||
        std.ascii.eqlIgnoreCase(s, "revert-rule");
}

fn lookupStyleAlias(lower: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, lower, "cssfloat")) return "float";
    if (std.mem.eql(u8, lower, "css-float")) return "float";
    if (std.mem.eql(u8, lower, "grid-row-gap")) return "row-gap";
    if (std.mem.eql(u8, lower, "grid-column-gap")) return "column-gap";
    if (std.mem.eql(u8, lower, "grid-gap")) return "gap";
    if (std.mem.eql(u8, lower, "word-wrap")) return "overflow-wrap";
    if (std.mem.eql(u8, lower, "-webkit-border-radius")) return "border-radius";
    if (std.mem.eql(u8, lower, "-webkit-border-top-left-radius")) return "border-top-left-radius";
    if (std.mem.eql(u8, lower, "-webkit-border-top-right-radius")) return "border-top-right-radius";
    if (std.mem.eql(u8, lower, "-webkit-border-bottom-right-radius")) return "border-bottom-right-radius";
    if (std.mem.eql(u8, lower, "-webkit-border-bottom-left-radius")) return "border-bottom-left-radius";
    if (std.mem.eql(u8, lower, "-webkit-appearance")) return "appearance";
    if (std.mem.eql(u8, lower, "-webkit-align-content")) return "align-content";
    if (std.mem.eql(u8, lower, "-webkit-align-items")) return "align-items";
    if (std.mem.eql(u8, lower, "-webkit-align-self")) return "align-self";
    if (std.mem.eql(u8, lower, "-webkit-flex")) return "flex";
    if (std.mem.eql(u8, lower, "-webkit-flex-basis")) return "flex-basis";
    if (std.mem.eql(u8, lower, "-webkit-flex-direction")) return "flex-direction";
    if (std.mem.eql(u8, lower, "-webkit-flex-flow")) return "flex-flow";
    if (std.mem.eql(u8, lower, "-webkit-flex-grow")) return "flex-grow";
    if (std.mem.eql(u8, lower, "-webkit-flex-shrink")) return "flex-shrink";
    if (std.mem.eql(u8, lower, "-webkit-flex-wrap")) return "flex-wrap";
    if (std.mem.eql(u8, lower, "-webkit-justify-content")) return "justify-content";
    if (std.mem.eql(u8, lower, "-webkit-order")) return "order";
    if (std.mem.eql(u8, lower, "-webkit-animation-delay")) return "animation-delay";
    if (std.mem.eql(u8, lower, "-webkit-filter")) return "filter";
    return null;
}

fn lookupLegacyAlias(k: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, k, "font-stretch")) return "font-width";
    return lookupStyleAlias(k);
}

fn normalizeStylePropKey(alloc: std.mem.Allocator, p: []const u8): []const u8 {
    const trimmed = std.mem.trim(u8, p, " \t\n\r\x0c");
    if (std.mem.startsWith(u8, trimmed, "--")) return trimmed;
    const lower = std.ascii.allocLowerString(alloc, trimmed) catch return trimmed;
    if (alias := lookupStyleAlias(lower)) return csdDupe(alloc, alias) catch lower;
    return lower;
}

fn propToKebab(alloc: std.mem.Allocator, p: []const u8): []const u8 {
    if (std.mem.startsWith(u8, p, "--")) return p;
    if (std.mem.eql(u8, p, "cssFloat")) return "float";
    let body = p;
    let prefix: []const u8 = "";
    if (std.mem.startsWith(u8, p, "webkit") || std.mem.startsWith(u8, p, "Webkit")) {
        prefix = "-webkit-";
        body = p[6..];
    } else if (std.mem.startsWith(u8, p, "Moz")) {
        prefix = "-moz-";
        body = p[3..];
    }
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    out.appendSlice(prefix) catch {};
    let i: usize = 0;
    while (i < body.len) : (i += 1) {
        const ch = body[i];
        if (i == 0) {
            out.appendByte(std.ascii.toLower(ch)) catch {};
        } else if (ch >= 'A' && ch <= 'Z') {
            out.appendByte('-') catch {};
            out.appendByte(ch + 32) catch {};
        } else {
            out.appendByte(ch) catch {};
        }
    }
    return out.toOwnedSlice() catch "";
}

fn kebabToCamel(alloc: std.mem.Allocator, raw_name: []const u8): []const u8 {
    if (std.mem.startsWith(u8, raw_name, "--")) return raw_name;
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let i: usize = 0;
    while (i < raw_name.len) : (i += 1) {
        const ch = raw_name[i];
        if (ch == '-' && i + 1 < raw_name.len && raw_name[i + 1] >= 'a' && raw_name[i + 1] <= 'z') {
            out.appendByte(raw_name[i + 1] - 32) catch {};
            i += 1;
        } else {
            out.appendByte(ch) catch {};
        }
    }
    return out.toOwnedSlice() catch "";
}

fn splitCssWhitespaceTokens(alloc: std.mem.Allocator, val: []const u8): [][]const u8 {
    let tokens = ManagedVec<[]const u8>.init(alloc);
    defer tokens.deinit();
    let cur = OwnedBytes.init(alloc);
    defer cur.deinit();
    let depth: usize = 0;
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        const ch = val[i];
        if (quote != 0) {
            cur.appendByte(ch) catch {};
            if (ch == quote && (i == 0 || val[i - 1] != '\\')) quote = 0;
        } else if (ch == '"' || ch == '\'') {
            quote = ch;
            cur.appendByte(ch) catch {};
        } else if (ch == '(') {
            depth += 1;
            cur.appendByte(ch) catch {};
        } else if (ch == ')') {
            if (depth > 0) depth -= 1;
            cur.appendByte(ch) catch {};
        } else if (depth == 0 && isWs(ch)) {
            if (cur.items.len > 0) {
                if (tok := cur.toOwnedSlice() catch null) {
                    tokens.push(tok) catch {};
                }
            }
        } else {
            cur.appendByte(ch) catch {};
        }
    }
    if (cur.items.len > 0) {
        if (tok := cur.toOwnedSlice() catch null) {
            tokens.push(tok) catch {};
        }
    }
    return tokens.toOwnedSlice() catch [];
}

fn collapseFourSideValues(alloc: std.mem.Allocator, v0: []const u8, v1: []const u8, v2: []const u8, v3: []const u8): []const u8 {
    if (std.mem.eql(u8, v0, v1) && std.mem.eql(u8, v1, v2) && std.mem.eql(u8, v2, v3)) return v0;
    if (std.mem.eql(u8, v0, v2) && std.mem.eql(u8, v1, v3)) {
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ v0, v1 }) catch v0;
    }
    if (std.mem.eql(u8, v1, v3)) {
        return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ v0, v1, v2 }) catch v0;
    }
    return std.fmt.allocPrint(alloc, "{s} {s} {s} {s}", .{ v0, v1, v2, v3 }) catch v0;
}

fn jsValToStr(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue, out: *([]const u8)): bool {
    if (jsIsUndefined(val) || jsIsNull(val) || jsIsException(val)) return false;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return false;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    out.* = csdDupe(alloc, s) catch return false;
    return true;
}

fn jsValToAllocStr(ctx: *JSContext, alloc: std.mem.Allocator, val: JSValue): ([]const u8)? {
    if (jsIsUndefined(val) || jsIsNull(val) || jsIsException(val)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return csdDupe(alloc, s) catch null;
}

fn callGlobalBool1(ctx: *JSContext, global_obj: JSValue, fn_name: [*:0]const u8, a0: []const u8, default_val: bool): bool {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return default_val;
    let args: [1]JSValue = [jsNewString(ctx, a0)];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, global_obj, 1, &args);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return default_val;
    return jsToBool(ctx, res);
}

fn callGlobalBool2(ctx: *JSContext, global_obj: JSValue, fn_name: [*:0]const u8, a0: []const u8, a1: []const u8, default_val: bool): bool {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return default_val;
    let args: [2]JSValue = [jsNewString(ctx, a0), jsNewString(ctx, a1)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, &args);
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return default_val;
    return jsToBool(ctx, res);
}

fn callGlobalStr1(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, fn_name: [*:0]const u8, a0: []const u8): ([]const u8)? {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    let args: [1]JSValue = [jsNewString(ctx, a0)];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, global_obj, 1, &args);
    defer JS_FreeValue(ctx, res);
    return jsValToAllocStr(ctx, alloc, res);
}

fn callGlobalStr2(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, fn_name: [*:0]const u8, a0: []const u8, a1: []const u8): ([]const u8)? {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    let args: [2]JSValue = [jsNewString(ctx, a0), jsNewString(ctx, a1)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, &args);
    defer JS_FreeValue(ctx, res);
    return jsValToAllocStr(ctx, alloc, res);
}

fn isCssPropSupported(ctx: *JSContext, global_obj: JSValue, prop: []const u8): bool {
    return callGlobalBool1(ctx, global_obj, "__isCssPropertySupported", prop, true);
}

fn isValidInlinePropValue(ctx: *JSContext, global_obj: JSValue, key: []const u8, val: []const u8): bool {
    const v = std.mem.trim(u8, val, " \t\n\r\x0c");
    if (v.len == 0) return false;
    if (std.mem.eql(u8, key, "size") || std.mem.eql(u8, key, "page-orientation")) return false;
    if (std.mem.startsWith(u8, key, "--")) return key.len > 2;
    if (v[0] == ':') return false;
    if (isCssWideKeyword(v)) return true;
    if (!callGlobalBool2(ctx, global_obj, "__capsurf_isValidCssValue", key, v, true)) return false;
    if (std.mem.eql(u8, key, "z-index")) {
        if (std.ascii.eqlIgnoreCase(v, "auto")) return true;
        let idx: usize = 0;
        if (v[0] == '+' || v[0] == '-') idx = 1;
        if (idx < v.len) {
            let all_digits = true;
            let k = idx;
            while (k < v.len) : (k += 1) {
                if (v[k] < '0' || v[k] > '9') {
                    all_digits = false;
                    break;
                }
            }
            if (all_digits) return true;
        }
        if (containsIgnoreCase(v, "(")) return true;
        return false;
    }
    return true;
}

struct CmMixItem {
    val_expr: []const u8,
    has_weight: bool,
    weight: f64,
}

struct CmNumUnit {
    ok: bool,
    num: f64,
    unit: []const u8,
}

fn cmTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c");
}

fn cmIsIdentCh(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
}

fn cmSplitComma(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let out = ManagedVec<[]const u8>.init(alloc);
    defer out.deinit();
    let depth: i32 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') depth += 1
        else if (s[i] == ')' && depth > 0) depth -= 1
        else if (s[i] == ',' && depth == 0) {
            out.push(cmTrim(s[start..i])) catch {};
            start = i + 1;
        }
    }
    out.push(cmTrim(s[start..])) catch {};
    return out.toOwnedSlice() catch [];
}

fn cmParseSimpleNumUnit(alloc: std.mem.Allocator, raw: []const u8): CmNumUnit {
    const s = cmTrim(raw);
    if (s.len == 0) return CmNumUnit{ ok: false, num: 0.0, unit: "" };
    for (ch of s) {
        if (isWs(ch) || ch == '(' || ch == ')' || ch == '*' || ch == '/') {
            return CmNumUnit{ ok: false, num: 0.0, unit: "" };
        }
    }
    let idx: usize = 0;
    if (s[idx] == '+' || s[idx] == '-') idx += 1;
    let has_digit = false;
    while (idx < s.len && s[idx] >= '0' && s[idx] <= '9') : (idx += 1) { has_digit = true; }
    if (idx < s.len && s[idx] == '.') {
        idx += 1;
        while (idx < s.len && s[idx] >= '0' && s[idx] <= '9') : (idx += 1) { has_digit = true; }
    }
    if (idx < s.len && (s[idx] == 'e' || s[idx] == 'E') && idx + 1 < s.len) {
        let ep = idx + 1;
        if (s[ep] == '+' || s[ep] == '-') ep += 1;
        if (ep < s.len && s[ep] >= '0' && s[ep] <= '9') {
            while (ep < s.len && s[ep] >= '0' && s[ep] <= '9') : (ep += 1) {}
            idx = ep;
        }
    }
    if (!has_digit || idx == 0) return CmNumUnit{ ok: false, num: 0.0, unit: "" };
    const n = std.fmt.parseFloat(f64, s[0..idx]) catch return CmNumUnit{ ok: false, num: 0.0, unit: "" };
    if (!std.math.isFinite(n)) return CmNumUnit{ ok: false, num: 0.0, unit: "" };
    const raw_u = s[idx..];
    for (uc of raw_u) {
        if (!((uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z') || uc == '%')) {
            return CmNumUnit{ ok: false, num: 0.0, unit: "" };
        }
    }
    const low_u = std.ascii.allocLowerString(alloc, raw_u) catch raw_u;
    return CmNumUnit{ ok: true, num: n, unit: low_u };
}

fn cmInferZeroUnit(s: []const u8): []const u8 {
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] >= '0' && s[i] <= '9') {
            let j = i;
            while (j < s.len && ((s[j] >= '0' && s[j] <= '9') || s[j] == '.')) : (j += 1) {}
            if (j < s.len) {
                if (s[j] == '%') return "%";
                if ((s[j] >= 'a' && s[j] <= 'z') || (s[j] >= 'A' && s[j] <= 'Z')) return "px";
            }
            i = j;
        }
    }
    return "";
}

struct CmValWeight {
    val_expr: []const u8,
    weight_expr: ([]const u8)?,
}

fn cmSplitItemValWeight(item: []const u8): CmValWeight {
    let depth: i32 = 0;
    let last_split: usize? = null;
    let last_after: usize = 0;
    let i: usize = 0;
    while (i < item.len) : (i += 1) {
        const c = item[i];
        if (c == '(') { depth += 1; continue; }
        if (c == ')' && depth > 0) { depth -= 1; continue; }
        if (depth == 0 && isWs(c)) {
            let l = i;
            while (l > 0 && isWs(item[l - 1])) : (l -= 1) {}
            let r = i + 1;
            while (r < item.len && isWs(item[r])) : (r += 1) {}
            if (l > 0 && r < item.len) {
                const lc = item[l - 1];
                const rc = item[r];
                const left_op = (lc == '+' || lc == '-' || lc == '*' || lc == '/');
                const right_op = (rc == '+' || rc == '-' || rc == '*' || rc == '/');
                if (!left_op && !right_op) {
                    last_split = l;
                    last_after = r;
                }
            }
            i = if (r > i) r - 1 else i;
        }
    }
    if (sp := last_split) {
        return CmValWeight{ val_expr: cmTrim(item[0..sp]), weight_expr: cmTrim(item[last_after..]) };
    }
    return CmValWeight{ val_expr: item, weight_expr: null };
}

fn cmSimplifySingle(alloc: std.mem.Allocator, slice: []const u8, in_math_ctx: bool): []const u8 {
    if (slice.len < 10 || !std.ascii.eqlIgnoreCase(slice[0..9], "calc-mix(") || slice[slice.len - 1] != ')') return slice;
    const inner = cmTrim(slice[9 .. slice.len - 1]);
    if (inner.len == 0) return slice;
    const raw_items = cmSplitComma(alloc, inner);
    if (raw_items.len == 0) return slice;

    let items = ManagedVec<CmMixItem>.init(alloc);
    defer items.deinit();
    let all_w_ok = true;
    let sum_given: f64 = 0.0;
    let missing_cnt: usize = 0;

    for (ri of raw_items) {
        if (ri.len == 0) return slice;
        const parts = cmSplitItemValWeight(ri);
        if (w_raw := parts.weight_expr) {
            if (std.mem.indexOfScalar(u8, w_raw, '(') != null || !std.mem.endsWith(u8, w_raw, "%")) {
                all_w_ok = false;
                items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: false, weight: 0.0 }) catch return slice;
            } else {
                const pv = std.fmt.parseFloat(f64, w_raw[0 .. w_raw.len - 1]) catch {
                    all_w_ok = false;
                    items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: false, weight: 0.0 }) catch return slice;
                    continue;
                };
                if (!std.math.isFinite(pv)) {
                    all_w_ok = false;
                    items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: false, weight: 0.0 }) catch return slice;
                } else {
                    sum_given += pv;
                    items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: true, weight: pv }) catch return slice;
                }
            }
        } else {
            missing_cnt += 1;
            items.push(CmMixItem{ val_expr: parts.val_expr, has_weight: false, weight: 0.0 }) catch return slice;
        }
    }

    if (!all_w_ok) return slice;

    if (missing_cnt > 0) {
        const fill_w = if (sum_given >= 100.0) 0.0 else (100.0 - sum_given) / @as(f64, @floatFromInt(missing_cnt));
        for (*it of items.items) {
            if (!it.has_weight) it.weight = fill_w;
        }
    }

    let total_w: f64 = 0.0;
    for (it of items.items) total_w += it.weight;
    if (total_w == 0.0) {
        const zu = cmInferZeroUnit(items.items[0].val_expr);
        return if (in_math_ctx)
            (std.fmt.allocPrint(alloc, "0{s}", .{ zu }) catch slice)
        else
            (std.fmt.allocPrint(alloc, "calc(0{s})", .{ zu }) catch slice);
    }

    if (total_w > 100.0) {
        for (*it of items.items) it.weight = (it.weight * 100.0) / total_w;
    }

    let kept = ManagedVec<CmMixItem>.init(alloc);
    defer kept.deinit();
    for (it of items.items) {
        if (it.weight > 0.0) kept.push(it) catch return slice;
    }
    if (kept.items.len == 0) return slice;

    let all_simple = true;
    let common_unit: []const u8 = "";
    let acc_val: f64 = 0.0;
    let idx: usize = 0;
    while (idx < kept.items.len) : (idx += 1) {
        const parsed = cmParseSimpleNumUnit(alloc, kept.items[idx].val_expr);
        if (!parsed.ok) {
            all_simple = false;
            break;
        }
        if (idx == 0) {
            common_unit = parsed.unit;
        } else if (!std.mem.eql(u8, common_unit, parsed.unit)) {
            all_simple = false;
            break;
        }
        acc_val += parsed.num * (kept.items[idx].weight / 100.0);
    }

    if (all_simple) {
        const v_str = std.fmt.allocPrint(alloc, "{d}{s}", .{ acc_val, common_unit }) catch return slice;
        return if (in_math_ctx) v_str else (std.fmt.allocPrint(alloc, "calc({s})", .{ v_str }) catch slice);
    }

    if (kept.items.len == 1 && @abs(kept.items[0].weight - 100.0) < 1.0e-9) {
        return if (in_math_ctx) kept.items[0].val_expr else (std.fmt.allocPrint(alloc, "calc({s})", .{ kept.items[0].val_expr }) catch slice);
    }

    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    out.appendSlice("calc-mix(") catch return slice;
    let k: usize = 0;
    while (k < kept.items.len) : (k += 1) {
        if (k > 0) out.appendSlice(", ") catch return slice;
        const item_s = std.fmt.allocPrint(alloc, "{s} {d}%", .{ kept.items[k].val_expr, kept.items[k].weight }) catch return slice;
        out.appendSlice(item_s) catch return slice;
    }
    out.appendByte(')') catch return slice;
    const owned = out.toOwnedSlice() catch return slice;
    return owned;
}

fn cmSimplifyAll(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    if (!containsIgnoreCase(raw, "calc-mix(")) return raw;
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let depth: i32 = 0;
    let i: usize = 0;
    while (i < raw.len) {
        if (i + 9 <= raw.len && std.ascii.eqlIgnoreCase(raw[i .. i + 9], "calc-mix(") &&
            (i == 0 || !cmIsIdentCh(raw[i - 1]))) {
            let pd: i32 = 1;
            let j: usize = i + 9;
            while (j < raw.len && pd > 0) : (j += 1) {
                if (raw[j] == '(') pd += 1
                else if (raw[j] == ')') pd -= 1;
            }
            if (pd == 0) {
                const inner_simp = cmSimplifyAll(alloc, raw[i + 9 .. j - 1]);
                const rebuilt = std.fmt.allocPrint(alloc, "calc-mix({s})", .{ inner_simp }) catch raw[i..j];
                const simp = cmSimplifySingle(alloc, rebuilt, depth > 0);
                out.appendSlice(simp) catch return raw;
                i = j;
                continue;
            }
        }
        if (raw[i] == '(') depth += 1
        else if (raw[i] == ')' && depth > 0) depth -= 1;
        out.appendByte(raw[i]) catch return raw;
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return raw;
    return owned;
}

struct PgVal {
    val: f64,
    kind: u8,
    unit: []const u8,
}

struct PgUnitInfo {
    kind: u8,
    factor: f64,
}

fn pgLookupUnit(u: []const u8): PgUnitInfo {
    if (u.len == 0) return PgUnitInfo{ kind: 0, factor: 1.0 };
    if (std.ascii.eqlIgnoreCase(u, "px")) return PgUnitInfo{ kind: 1, factor: 1.0 };
    if (std.ascii.eqlIgnoreCase(u, "cm")) return PgUnitInfo{ kind: 1, factor: 96.0 / 2.54 };
    if (std.ascii.eqlIgnoreCase(u, "mm")) return PgUnitInfo{ kind: 1, factor: 96.0 / 25.4 };
    if (std.ascii.eqlIgnoreCase(u, "q")) return PgUnitInfo{ kind: 1, factor: 96.0 / 101.6 };
    if (std.ascii.eqlIgnoreCase(u, "in")) return PgUnitInfo{ kind: 1, factor: 96.0 };
    if (std.ascii.eqlIgnoreCase(u, "pc")) return PgUnitInfo{ kind: 1, factor: 16.0 };
    if (std.ascii.eqlIgnoreCase(u, "pt")) return PgUnitInfo{ kind: 1, factor: 96.0 / 72.0 };
    if (std.ascii.eqlIgnoreCase(u, "deg")) return PgUnitInfo{ kind: 2, factor: 1.0 };
    if (std.ascii.eqlIgnoreCase(u, "rad")) return PgUnitInfo{ kind: 2, factor: 180.0 / std.math.pi };
    if (std.ascii.eqlIgnoreCase(u, "grad")) return PgUnitInfo{ kind: 2, factor: 0.9 };
    if (std.ascii.eqlIgnoreCase(u, "turn")) return PgUnitInfo{ kind: 2, factor: 360.0 };
    if (std.ascii.eqlIgnoreCase(u, "s")) return PgUnitInfo{ kind: 3, factor: 1.0 };
    if (std.ascii.eqlIgnoreCase(u, "ms")) return PgUnitInfo{ kind: 3, factor: 0.001 };
    if (std.ascii.eqlIgnoreCase(u, "hz")) return PgUnitInfo{ kind: 4, factor: 1.0 };
    if (std.ascii.eqlIgnoreCase(u, "khz")) return PgUnitInfo{ kind: 4, factor: 1000.0 };
    if (std.mem.eql(u8, u, "%")) return PgUnitInfo{ kind: 5, factor: 1.0 };
    return PgUnitInfo{ kind: 6, factor: 1.0 };
}

fn pgSameUnit(a: PgVal, b: PgVal): bool {
    if (a.kind != b.kind) return false;
    if (a.kind == 6) return std.ascii.eqlIgnoreCase(a.unit, b.unit);
    return true;
}

struct PgParser {
    s: []const u8,
    pos: usize,

    fn skipWs(*_) {
        while (_.pos < _.s.len && isWs(_.s[_.pos])) : (_.pos += 1) {}
    }

    fn parseExpr(*_): PgVal? {
        let left = _.parseTerm() ?? return null;
        while (true) {
            _.skipWs();
            if (_.pos >= _.s.len) break;
            const op = _.s[_.pos];
            if (op != '+' && op != '-') break;
            _.pos += 1;
            const right = _.parseTerm() ?? return null;
            if (!pgSameUnit(left, right)) return null;
            left.val = if (op == '+') left.val + right.val else left.val - right.val;
        }
        return left;
    }

    fn parseTerm(*_): PgVal? {
        let left = _.parseUnary() ?? return null;
        while (true) {
            _.skipWs();
            if (_.pos >= _.s.len) break;
            const op = _.s[_.pos];
            if (op != '*' && op != '/') break;
            _.pos += 1;
            const right = _.parseUnary() ?? return null;
            if (op == '*') {
                if (left.kind == 0) {
                    left = PgVal{ val: left.val * right.val, kind: right.kind, unit: right.unit };
                } else if (right.kind == 0) {
                    left.val = left.val * right.val;
                } else {
                    return null;
                }
            } else {
                if (right.kind == 0) {
                    left.val = left.val / right.val;
                } else if (pgSameUnit(left, right)) {
                    left = PgVal{ val: left.val / right.val, kind: 0, unit: "" };
                } else {
                    return null;
                }
            }
        }
        return left;
    }

    fn parseUnary(*_): PgVal? {
        _.skipWs();
        if (_.pos >= _.s.len) return null;
        if (_.s[_.pos] == '+') {
            _.pos += 1;
            return _.parseUnary();
        }
        if (_.s[_.pos] == '-') {
            _.pos += 1;
            if (v := _.parseUnary()) {
                return PgVal{ val: -v.val, kind: v.kind, unit: v.unit };
            }
            return null;
        }
        return _.parsePrimary();
    }

    fn parsePrimary(*_): PgVal? {
        _.skipWs();
        if (_.pos >= _.s.len) return null;
        if (_.s[_.pos] == '(') {
            _.pos += 1;
            const v = _.parseExpr() ?? return null;
            _.skipWs();
            if (_.pos >= _.s.len || _.s[_.pos] != ')') return null;
            _.pos += 1;
            return v;
        }
        if (_.pos + 8 <= _.s.len && std.ascii.eqlIgnoreCase(_.s[_.pos .. _.pos + 8], "infinity") &&
            (_.pos + 8 == _.s.len || !cmIsIdentCh(_.s[_.pos + 8]))) {
            _.pos += 8;
            return PgVal{ val: std.math.inf(f64), kind: 0, unit: "" };
        }
        if (_.pos + 3 <= _.s.len && std.ascii.eqlIgnoreCase(_.s[_.pos .. _.pos + 3], "nan") &&
            (_.pos + 3 == _.s.len || !cmIsIdentCh(_.s[_.pos + 3]))) {
            _.pos += 3;
            return PgVal{ val: std.math.nan(f64), kind: 0, unit: "" };
        }
        const start = _.pos;
        let has_digit = false;
        while (_.pos < _.s.len && _.s[_.pos] >= '0' && _.s[_.pos] <= '9') : (_.pos += 1) has_digit = true;
        if (_.pos < _.s.len && _.s[_.pos] == '.') {
            _.pos += 1;
            while (_.pos < _.s.len && _.s[_.pos] >= '0' && _.s[_.pos] <= '9') : (_.pos += 1) has_digit = true;
        }
        if (!has_digit) return null;
        if (_.pos < _.s.len && (_.s[_.pos] == 'e' || _.s[_.pos] == 'E')) {
            let ep = _.pos + 1;
            if (ep < _.s.len && (_.s[ep] == '+' || _.s[ep] == '-')) ep += 1;
            let ed = false;
            while (ep < _.s.len && _.s[ep] >= '0' && _.s[ep] <= '9') : (ep += 1) ed = true;
            if (ed) _.pos = ep;
        }
        const num = std.fmt.parseFloat(f64, _.s[start.._.pos]) catch return null;
        const u_start = _.pos;
        if (_.pos < _.s.len && _.s[_.pos] == '%') {
            _.pos += 1;
        } else {
            while (_.pos < _.s.len && cmIsIdentCh(_.s[_.pos])) : (_.pos += 1) {}
        }
        const unit = _.s[u_start.._.pos];
        const info = pgLookupUnit(unit);
        return PgVal{ val: num * info.factor, kind: info.kind, unit: unit };
    }
}

fn pgEvalArg(raw: []const u8): PgVal? {
    let p = PgParser{ s: cmTrim(raw), pos: 0 };
    const v = p.parseExpr() ?? return null;
    p.skipWs();
    if (p.pos != p.s.len) return null;
    return v;
}

fn pgFmtNum(alloc: std.mem.Allocator, v_in: f64): []const u8 {
    if (std.math.isNan(v_in)) return "NaN";
    if (std.math.isPositiveInf(v_in)) return "infinity";
    if (std.math.isNegativeInf(v_in)) return "-infinity";
    let v = v_in;
    if (v == 0.0 || @abs(v) < 1.0e-12) return "0";
    const buf = std.fmt.allocPrint(alloc, "{d:.6}", .{ v }) catch return "0";
    let end = buf.len;
    if (std.mem.indexOfScalar(u8, buf, '.') != null) {
        while (end > 0 && buf[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && buf[end - 1] == '.') end -= 1;
    }
    const res = buf[0..end];
    if (std.mem.eql(u8, res, "-0")) return "0";
    return res;
}

fn pgIsMathFnPrefix(s: []const u8, end_paren: usize): bool {
    let start = end_paren;
    while (start > 0 && cmIsIdentCh(s[start - 1])) : (start -= 1) {}
    const name = s[start..end_paren];
    const m: [23][]const u8 = [
        "calc", "min", "max", "clamp", "round", "mod", "rem",
        "sin", "cos", "tan", "asin", "acos", "atan", "atan2",
        "pow", "sqrt", "hypot", "log", "exp", "abs", "sign",
        "progress", "calc-mix",
    ];
    for (kw of m) {
        if (std.ascii.eqlIgnoreCase(name, kw)) return true;
    }
    return false;
}

fn pgSimplifySingle(alloc: std.mem.Allocator, inner: []const u8, in_math_ctx: bool): ([]const u8)? {
    const args = cmSplitComma(alloc, inner);
    if (args.len != 3) return null;
    let arg0 = cmTrim(args[0]);
    let no_clamp = false;
    if (arg0.len > 8 && std.ascii.eqlIgnoreCase(arg0[0..8], "no-clamp") && isWs(arg0[8])) {
        no_clamp = true;
        arg0 = cmTrim(arg0[8..]);
    }
    const v = pgEvalArg(arg0) ?? return null;
    const st = pgEvalArg(args[1]) ?? return null;
    const en = pgEvalArg(args[2]) ?? return null;
    if (!pgSameUnit(v, st) || !pgSameUnit(st, en)) return null;
    let r: f64 = 0.0;
    if (en.val == st.val) {
        if (!no_clamp) {
            r = 0.0;
        } else if (v.val > st.val) {
            r = std.math.inf(f64);
        } else if (v.val < st.val) {
            r = -std.math.inf(f64);
        } else {
            r = 0.0;
        }
    } else {
        r = (v.val - st.val) / (en.val - st.val);
        if (!no_clamp) {
            if (r < 0.0) r = 0.0;
            if (r > 1.0) r = 1.0;
        }
    }
    const num_str = pgFmtNum(alloc, r);
    if (in_math_ctx) return num_str;
    return std.fmt.allocPrint(alloc, "calc({s})", .{ num_str }) catch null;
}

fn pgSimplifyAll(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    if (!containsIgnoreCase(raw, "progress(")) return raw;
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let math_stack: [64]bool = [false; 64];
    let sp: usize = 0;
    let math_depth: i32 = 0;
    let i: usize = 0;
    while (i < raw.len) {
        if (i + 9 <= raw.len && std.ascii.eqlIgnoreCase(raw[i .. i + 9], "progress(") &&
            (i == 0 || !cmIsIdentCh(raw[i - 1]))) {
            let pd: i32 = 1;
            let j: usize = i + 9;
            while (j < raw.len && pd > 0) : (j += 1) {
                if (raw[j] == '(') pd += 1
                else if (raw[j] == ')') pd -= 1;
            }
            if (pd == 0) {
                const inner_simp = pgSimplifyAll(alloc, raw[i + 9 .. j - 1]);
                if (simp := pgSimplifySingle(alloc, inner_simp, math_depth > 0)) {
                    out.appendSlice(simp) catch return raw;
                    i = j;
                    continue;
                }
            }
        }
        if (raw[i] == '(') {
            const is_m = pgIsMathFnPrefix(raw, i);
            if (sp < 64) math_stack[sp] = is_m;
            sp += 1;
            if (is_m) math_depth += 1;
        } else if (raw[i] == ')' && sp > 0) {
            sp -= 1;
            if (sp < 64 && math_stack[sp] && math_depth > 0) math_depth -= 1;
        }
        out.appendByte(raw[i]) catch return raw;
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return raw;
    return owned;
}

fn normalizeCssVal(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8, v: []const u8, out: *([]const u8)) {
    if (std.mem.startsWith(u8, key, "--") || hasVarCall(v) || hasAttrCall(v) || hasRandomItemCall(v)) {
        out.* = csdDupe(alloc, v) catch "";
        return;
    }
    let pre = if (containsIgnoreCase(v, "calc-mix(")) cmSimplifyAll(alloc, v) else v;
    if (containsIgnoreCase(pre, "progress(")) pre = pgSimplifyAll(alloc, pre);
    if (res := callGlobalStr2(ctx, alloc, global_obj, "__capsurf_normalizeCssValue", key, pre)) {
        if (containsIgnoreCase(res, "url(\"\"") || containsIgnoreCase(res, "url(\"'")) {
            if (unwrapped := callGlobalStr1(ctx, alloc, global_obj, "__capsurf_normalizeCssUrlCalls", res)) {
                out.* = unwrapped;
                return;
            }
        }
        out.* = res;
        return;
    }
    out.* = csdDupe(alloc, pre) catch "";
}

fn parseLegacyNoneNum(s: []const u8): f64? {
    if (std.ascii.eqlIgnoreCase(s, "none")) return 0.0;
    let t = s;
    if (t.len > 0 && t[t.len - 1] == '%') t = t[0 .. t.len - 1];
    return std.fmt.parseFloat(f64, t) catch null;
}

fn parseLegacyNoneHue(s: []const u8): f64? {
    if (std.ascii.eqlIgnoreCase(s, "none")) return 0.0;
    let t = s;
    let mult: f64 = 1.0;
    if (t.len > 4 && std.ascii.eqlIgnoreCase(t[t.len - 4 ..], "turn")) {
        t = t[0 .. t.len - 4];
        mult = 360.0;
    } else if (t.len > 4 && std.ascii.eqlIgnoreCase(t[t.len - 4 ..], "grad")) {
        t = t[0 .. t.len - 4];
        mult = 0.9;
    } else if (t.len > 3 && std.ascii.eqlIgnoreCase(t[t.len - 3 ..], "deg")) {
        t = t[0 .. t.len - 3];
    } else if (t.len > 3 && std.ascii.eqlIgnoreCase(t[t.len - 3 ..], "rad")) {
        t = t[0 .. t.len - 3];
        mult = 180.0 / std.math.pi;
    }
    const v = std.fmt.parseFloat(f64, t) catch return null;
    return @mod(@mod(v * mult, 360.0) + 360.0, 360.0);
}

fn parseLegacyNoneAlpha(s: []const u8): f64? {
    if (s.len == 0) return 1.0;
    if (std.ascii.eqlIgnoreCase(s, "none")) return 0.0;
    if (s[s.len - 1] == '%') {
        const v = std.fmt.parseFloat(f64, s[0 .. s.len - 1]) catch return null;
        return @max(0.0, @min(1.0, v / 100.0));
    }
    const v = std.fmt.parseFloat(f64, s) catch return null;
    return @max(0.0, @min(1.0, v));
}

fn fmtLegacyAlpha(alloc: std.mem.Allocator, a: f64): []const u8 {
    if (a <= 0.0) return "0";
    if (a >= 1.0) return "1";
    const s = std.fmt.allocPrint(alloc, "{d:.6}", .{ a }) catch return "0";
    let end = s.len;
    while (end > 1 && s[end - 1] == '0') : (end -= 1) {}
    if (end > 1 && s[end - 1] == '.') end -= 1;
    return s[0..end];
}

fn fmtLegacyRgb255(alloc: std.mem.Allocator, r_in: f64, g_in: f64, b_in: f64, a: f64): []const u8 {
    const r: i64 = @intFromFloat(@round(@max(0.0, @min(255.0, r_in))));
    const g: i64 = @intFromFloat(@round(@max(0.0, @min(255.0, g_in))));
    const b: i64 = @intFromFloat(@round(@max(0.0, @min(255.0, b_in))));
    if (a >= 1.0) {
        return std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ r, g, b }) catch "";
    }
    return std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {s})", .{ r, g, b, fmtLegacyAlpha(alloc, a) }) catch "";
}

fn convertSingleLegacyNoneColor(alloc: std.mem.Allocator, fn_name: []const u8, inner: []const u8): ([]const u8)? {
    if (!containsIgnoreCase(inner, "none") || containsIgnoreCase(inner, "from") || containsIgnoreCase(inner, "calc(")) return null;
    const is_rgb = std.ascii.eqlIgnoreCase(fn_name, "rgb") || std.ascii.eqlIgnoreCase(fn_name, "rgba");
    const is_hsl = std.ascii.eqlIgnoreCase(fn_name, "hsl") || std.ascii.eqlIgnoreCase(fn_name, "hsla");
    const is_hwb = std.ascii.eqlIgnoreCase(fn_name, "hwb");
    if (!is_rgb && !is_hsl && !is_hwb) return null;

    const slash_idx = std.mem.indexOfScalar(u8, inner, '/');
    const rgb_raw = if (si := slash_idx) inner[0..si] else inner;
    const rgb_part = std.mem.trim(u8, rgb_raw, " \t\n\r\x0c");
    let parts: [3][]const u8 = ["0", "0", "0"];
    let count: usize = 0;
    let it = std.mem.tokenizeAny(u8, rgb_part, " \t\n\r\x0c");
    while (tok := it.next()) {
        if (count >= 3) return null;
        parts[count] = tok;
        count += 1;
    }
    if (count != 3) return null;
    const a_raw = if (si := slash_idx) std.mem.trim(u8, inner[si + 1 ..], " \t\n\r\x0c") else "";
    const a = parseLegacyNoneAlpha(a_raw) ?? return null;

    if (is_rgb) {
        const r_raw = parseLegacyNoneNum(parts[0]) ?? return null;
        const g_raw = parseLegacyNoneNum(parts[1]) ?? return null;
        const b_raw = parseLegacyNoneNum(parts[2]) ?? return null;
        const r = if (parts[0].len > 0 && parts[0][parts[0].len - 1] == '%') (r_raw / 100.0) * 255.0 else r_raw;
        const g = if (parts[1].len > 0 && parts[1][parts[1].len - 1] == '%') (g_raw / 100.0) * 255.0 else g_raw;
        const b = if (parts[2].len > 0 && parts[2][parts[2].len - 1] == '%') (b_raw / 100.0) * 255.0 else b_raw;
        return fmtLegacyRgb255(alloc, r, g, b, a);
    }
    if (is_hsl) {
        const h = parseLegacyNoneHue(parts[0]) ?? return null;
        const s_p = parseLegacyNoneNum(parts[1]) ?? return null;
        const l_p = parseLegacyNoneNum(parts[2]) ?? return null;
        const s = @max(0.0, @min(1.0, s_p / 100.0));
        const l = @max(0.0, @min(1.0, l_p / 100.0));
        const c = (1.0 - @abs(2.0 * l - 1.0)) * s;
        const hp = h / 60.0;
        const x = c * (1.0 - @abs(@mod(hp, 2.0) - 1.0));
        let r1: f64 = 0.0;
        let g1: f64 = 0.0;
        let b1: f64 = 0.0;
        if (hp < 1.0) { r1 = c; g1 = x; }
        else if (hp < 2.0) { r1 = x; g1 = c; }
        else if (hp < 3.0) { g1 = c; b1 = x; }
        else if (hp < 4.0) { g1 = x; b1 = c; }
        else if (hp < 5.0) { r1 = x; b1 = c; }
        else { r1 = c; b1 = x; }
        const m = l - c / 2.0;
        return fmtLegacyRgb255(alloc, (r1 + m) * 255.0, (g1 + m) * 255.0, (b1 + m) * 255.0, a);
    }
    // hwb
    const h = parseLegacyNoneHue(parts[0]) ?? return null;
    const w_p = parseLegacyNoneNum(parts[1]) ?? return null;
    const bk_p = parseLegacyNoneNum(parts[2]) ?? return null;
    const w = @max(0.0, w_p / 100.0);
    const bk = @max(0.0, bk_p / 100.0);
    if (w + bk >= 1.0) {
        const gv = (w / (w + bk)) * 255.0;
        return fmtLegacyRgb255(alloc, gv, gv, gv, a);
    }
    const x = 1.0 - @abs(@mod(h / 60.0, 2.0) - 1.0);
    let r1: f64 = 0.0;
    let g1: f64 = 0.0;
    let b1: f64 = 0.0;
    if (h < 60.0) { r1 = 1.0; g1 = x; }
    else if (h < 120.0) { r1 = x; g1 = 1.0; }
    else if (h < 180.0) { g1 = 1.0; b1 = x; }
    else if (h < 240.0) { g1 = x; b1 = 1.0; }
    else if (h < 300.0) { r1 = x; b1 = 1.0; }
    else { r1 = 1.0; b1 = x; }
    const f = 1.0 - w - bk;
    return fmtLegacyRgb255(alloc, (r1 * f + w) * 255.0, (g1 * f + w) * 255.0, (b1 * f + w) * 255.0, a);
}

fn rewriteLegacyNoneColors(alloc: std.mem.Allocator, v: []const u8): []const u8 {
    if (!containsIgnoreCase(v, "none")) return v;
    const trimmed = std.mem.trim(u8, v, " \t\n\r\x0c");
    if (containsIgnoreCase(trimmed, "color-mix(")) {
        return v;
    }
    const is_top_hsl_hwb = (trimmed.len >= 4 && (std.ascii.eqlIgnoreCase(trimmed[0..4], "hsl(") || std.ascii.eqlIgnoreCase(trimmed[0..4], "hwb("))) ||
        (trimmed.len >= 5 && std.ascii.eqlIgnoreCase(trimmed[0..5], "hsla("));
    if (is_top_hsl_hwb && !containsIgnoreCase(trimmed, "color-mix(") && !containsIgnoreCase(trimmed, "from ")) {
        return v;
    }
    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let changed = false;
    let i: usize = 0;
    while (i < v.len) {
        const at_boundary = (i == 0) || !((v[i - 1] >= 'a' && v[i - 1] <= 'z') || (v[i - 1] >= 'A' && v[i - 1] <= 'Z') || v[i - 1] == '-' || v[i - 1] == '_');
        if (at_boundary) {
            let fn_len: usize = 0;
            if (i + 5 <= v.len && (std.ascii.eqlIgnoreCase(v[i .. i + 5], "rgba(") || std.ascii.eqlIgnoreCase(v[i .. i + 5], "hsla("))) {
                fn_len = 4;
            } else if (i + 4 <= v.len && (std.ascii.eqlIgnoreCase(v[i .. i + 4], "rgb(") || std.ascii.eqlIgnoreCase(v[i .. i + 4], "hsl(") || std.ascii.eqlIgnoreCase(v[i .. i + 4], "hwb("))) {
                fn_len = 3;
            }
            if (fn_len > 0) {
                let j = i + fn_len + 1;
                let depth: i32 = 1;
                while (j < v.len && depth > 0) : (j += 1) {
                    if (v[j] == '(') depth += 1 else if (v[j] == ')') depth -= 1;
                }
                if (depth == 0) {
                    const inner = v[i + fn_len + 1 .. j - 1];
                    if (rep := convertSingleLegacyNoneColor(alloc, v[i .. i + fn_len], inner)) {
                        out.appendSlice(rep) catch return v;
                        changed = true;
                        i = j;
                        continue;
                    }
                }
            }
        }
        out.appendByte(v[i]) catch return v;
        i += 1;
    }
    if (!changed) return v;
    const owned = out.toOwnedSlice() catch return v;
    return owned;
}

fn serializeInlineSpecifiedValue(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8, val: []const u8): []const u8 {
    if (val.len == 0) return "";
    if (std.mem.startsWith(u8, key, "--")) return val;
    const v = std.mem.trim(u8, val, " \t\n\r\x0c");
    if (v.len >= 4 && std.ascii.eqlIgnoreCase(v[0..4], "url(") && std.mem.indexOfScalar(u8, v[4..], ')') == null) {
        return std.fmt.allocPrint(alloc, "{s})", .{v}) catch std.mem.trim(u8, val, " \t\n\r\x0c");
    }
    if (std.mem.eql(u8, key, "flow-tolerance") && (std.mem.eql(u8, v, "0") || std.mem.eql(u8, v, "+0") || std.mem.eql(u8, v, "-0"))) {
        return "0px";
    }
    if (std.mem.eql(u8, key, "grid") || std.mem.eql(u8, key, "grid-template") || std.mem.eql(u8, key, "grid-lanes") || std.mem.eql(u8, key, "grid-template-areas")) {
        let norm: []const u8 = "";
        normalizeCssVal(ctx, alloc, global_obj, key, std.mem.trim(u8, val, " \t\n\r\x0c"), &norm);
        return csdDupe(alloc, norm) catch "";
    }
    if (containsIgnoreCase(v, "none") &&
        (containsIgnoreCase(v, "rgb(") || containsIgnoreCase(v, "rgba(") || containsIgnoreCase(v, "hsl(") || containsIgnoreCase(v, "hsla(") || containsIgnoreCase(v, "hwb(")))
    {
        const owned = csdDupe(alloc, rewriteLegacyNoneColors(alloc, v)) catch return v;
        return owned;
    }
    if (containsIgnoreCase(v, "calc-mix(")) {
        let simp = cmSimplifyAll(alloc, v);
        if (containsIgnoreCase(simp, "progress(")) simp = pgSimplifyAll(alloc, simp);
        return csdDupe(alloc, simp) catch "";
    }
    if (containsIgnoreCase(v, "progress(")) {
        const simp = pgSimplifyAll(alloc, v);
        return csdDupe(alloc, simp) catch "";
    }
    return std.mem.trim(u8, val, " \t\n\r\x0c");
}

struct ExpandedPair {
    lh: []const u8,
    lv: []const u8,
}

fn callExpandShorthand(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8, val: []const u8): ([]ExpandedPair)? {
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_expandShorthand");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    let args: [2]JSValue = [jsNewString(ctx, key), jsNewString(ctx, val)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, &args);
    defer JS_FreeValue(ctx, res);
    if (!JS_IsArray(res)) return null;
    const len_v = JS_GetPropertyStr(ctx, res, "length");
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = 0;
    if (JS_ToInt32(ctx, &len_i, len_v) != 0 || len_i <= 0) return null;

    let out = ManagedVec<ExpandedPair>.init(alloc);
    defer out.deinit();
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const pair = JS_GetPropertyUint32(ctx, res, i);
        defer JS_FreeValue(ctx, pair);
        const lh_v = JS_GetPropertyUint32(ctx, pair, 0);
        const lv_v = JS_GetPropertyUint32(ctx, pair, 1);
        defer {
            JS_FreeValue(ctx, lh_v);
            JS_FreeValue(ctx, lv_v);
        }
        const lh = jsValToAllocStr(ctx, alloc, lh_v) ?? continue;
        const lv = jsValToAllocStr(ctx, alloc, lv_v) ?? "";
        out.push(ExpandedPair{ lh: lh, lv: lv }) catch {};
    }
    return out.toOwnedSlice() catch null;
}

fn getStringArrayProp(ctx: *JSContext, alloc: std.mem.Allocator, obj: JSValue, prop_name: [*:0]const u8): ([][]const u8)? {
    const arr = JS_GetPropertyStr(ctx, obj, prop_name);
    defer JS_FreeValue(ctx, arr);
    if (!JS_IsArray(arr)) return null;
    const len_v = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, len_v);
    let len_i: i32 = 0;
    if (JS_ToInt32(ctx, &len_i, len_v) != 0 || len_i <= 0) return null;
    let out = ManagedVec<[]const u8>.init(alloc);
    defer out.deinit();
    let i: u32 = 0;
    while (i < @as(u32, @intCast(len_i))) : (i += 1) {
        const item = JS_GetPropertyUint32(ctx, arr, i);
        defer JS_FreeValue(ctx, item);
        if (s := jsValToAllocStr(ctx, alloc, item)) {
            out.push(s) catch {};
        }
    }
    return out.toOwnedSlice() catch null;
}

fn dupeZ(alloc: std.mem.Allocator, s: []const u8): ([:0]u8)? {
    const buf = alloc.allocSentinel(u8, s.len, 0) catch return null;
    @memcpy(buf, s);
    return buf;
}

fn getShorthandLonghands(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, key: []const u8): ([][]const u8)? {
    const sh_map = JS_GetPropertyStr(ctx, global_obj, "__capsurf_shorthandLonghands");
    defer JS_FreeValue(ctx, sh_map);
    if (jsIsUndefined(sh_map) || jsIsNull(sh_map)) return null;
    const key_z = dupeZ(alloc, key) ?? return null;
    return getStringArrayProp(ctx, alloc, sh_map, key_z.ptr);
}

fn getAllExpandLonghands(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue): ([][]const u8)? {
    return getStringArrayProp(ctx, alloc, global_obj, "__capsurf_allExpandLonghands");
}

fn callSerializeShorthandMap(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, sh_name: []const u8, lhs: []const []const u8, map: *const StyleMap): ([]const u8)? {
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_serializeShorthandMap");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    const obj = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, obj);
    for (lh of lhs) {
        if (entry := map.get(lh)) {
            const lh_z = dupeZ(alloc, lh) ?? continue;
            * = JS_SetPropertyStr(ctx, obj, lh_z.ptr, jsNewString(ctx, entry.value));
        }
    }
    if (std.mem.eql(u8, sh_name, "font")) {
        const fv_extra: [6][]const u8 = [
            "font-variant-ligatures",
            "font-variant-alternates",
            "font-variant-numeric",
            "font-variant-east-asian",
            "font-variant-position",
            "font-variant-emoji",
        ];
        for (fvl of fv_extra) {
            const v = if (fe := map.get(fvl)) fe.value else "normal";
            const fvl_z = dupeZ(alloc, fvl) ?? continue;
            * = JS_SetPropertyStr(ctx, obj, fvl_z.ptr, jsNewString(ctx, v));
        }
    }
    let args: [2]JSValue = [jsNewString(ctx, sh_name), obj];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, f, global_obj, 2, &args);
    defer JS_FreeValue(ctx, res);
    return jsValToAllocStr(ctx, alloc, res);
}

fn setEntryInStyleMap(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, map: *StyleMap, key: []const u8, raw_name: []const u8, val_in: []const u8, pri: []const u8) {
    if (std.mem.eql(u8, key, "margin") || std.mem.eql(u8, key, "padding")) {
        const parts = splitCssWhitespaceTokens(alloc, val_in);
        if (parts.len >= 1 && parts.len <= 4) {
            const s0 = parts[0];
            const s1 = if (parts.len >= 2) parts[1] else parts[0];
            const s2 = if (parts.len >= 3) parts[2] else parts[0];
            const s3 = if (parts.len == 4) parts[3] else s1;
            const sides: [4][]const u8 = [s0, s1, s2, s3];
            const suffixes: [4][]const u8 = ["-top", "-right", "-bottom", "-left"];
            * = map.delete(key);
            let i: usize = 0;
            while (i < 4) : (i += 1) {
                const lh = std.fmt.allocPrint(alloc, "{s}{s}", .{ key, suffixes[i] }) catch continue;
                map.set(alloc, lh, lh, sides[i], pri, "", "");
            }
            return;
        }
    }
    if (std.mem.eql(u8, key, "gap")) {
        const parts = splitCssWhitespaceTokens(alloc, val_in);
        if (parts.len == 1 || parts.len == 2) {
            * = map.delete("gap");
            * = map.delete("grid-gap");
            const v1 = if (parts.len == 2) parts[1] else parts[0];
            map.set(alloc, "row-gap", "row-gap", parts[0], pri, "", "");
            map.set(alloc, "column-gap", "column-gap", v1, pri, "", "");
            return;
        }
    }
    if (!std.mem.eql(u8, key, "background") && !std.mem.startsWith(u8, key, "--")) {
        if (getShorthandLonghands(ctx, alloc, global_obj, key) != null) {
            if (expanded := callExpandShorthand(ctx, alloc, global_obj, key, val_in)) {
                * = map.delete(key);
                for (pair of expanded) {
                    if (cur := map.get(pair.lh)) {
                        if (std.mem.eql(u8, cur.priority, "important") && !std.mem.eql(u8, pri, "important")) continue;
                    }
                    map.set(alloc, pair.lh, pair.lh, pair.lv, pri, "", "");
                }
                return;
            }
        }
    }
    if (std.mem.eql(u8, key, "background")) {
        * = map.delete("background");
        * = map.delete("background-position-x");
        * = map.delete("background-position-y");
        if (expanded := callExpandShorthand(ctx, alloc, global_obj, "background", val_in)) {
            for (pair of expanded) {
                map.set(alloc, pair.lh, pair.lh, pair.lv, pri, "", "");
            }
            return;
        }
        const trimmed = std.mem.trim(u8, val_in, " \t\n\r\x0c");
        let bg_img: []const u8 = "none";
        let bg_col: []const u8 = "transparent";
        if (!std.ascii.eqlIgnoreCase(trimmed, "none") &&
            !std.ascii.eqlIgnoreCase(trimmed, "initial") &&
            !std.ascii.eqlIgnoreCase(trimmed, "transparent"))
        {
            if (containsIgnoreCase(trimmed, "url(") || containsIgnoreCase(trimmed, "gradient(")) {
                bg_img = val_in;
            } else {
                bg_col = val_in;
            }
        }
        map.set(alloc, "background-image", "background-image", bg_img, pri, "", "");
        map.set(alloc, "background-position", "background-position", "0% 0%", pri, "", "");
        map.set(alloc, "background-size", "background-size", "auto", pri, "", "");
        map.set(alloc, "background-repeat", "background-repeat", "repeat", pri, "", "");
        map.set(alloc, "background-attachment", "background-attachment", "scroll", pri, "", "");
        map.set(alloc, "background-origin", "background-origin", "padding-box", pri, "", "");
        map.set(alloc, "background-clip", "background-clip", "border-box", pri, "", "");
        map.set(alloc, "background-color", "background-color", bg_col, pri, "", "");
        return;
    }
    let final_v: []const u8 = "";
    normalizeCssVal(ctx, alloc, global_obj, key, val_in, &final_v);
    const stored_name = if (std.mem.startsWith(u8, key, "--")) raw_name else key;
    map.set(alloc, key, stored_name, final_v, pri, "", "");
}

fn setEntryWithShorthand(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, map: *StyleMap, key: []const u8, raw_name: []const u8, norm_v: []const u8, pri: []const u8) {
    if (alias := lookupLegacyAlias(key)) {
        setEntryWithShorthand(ctx, alloc, global_obj, map, alias, alias, norm_v, pri);
        return;
    }
    if (!std.mem.startsWith(u8, key, "--")) {
        let expanded_opt = callExpandShorthand(ctx, alloc, global_obj, key, norm_v);
        const is_pending_var = hasVarCall(norm_v) || hasAttrCall(norm_v) || hasRandomItemCall(norm_v) || hasRandomCall(norm_v);
        if (expanded_opt == null && is_pending_var) {
            if (lhs := getShorthandLonghands(ctx, alloc, global_obj, key)) {
                let tmp = ManagedVec<ExpandedPair>.init(alloc);
                defer tmp.deinit();
                for (lh of lhs) {
                    tmp.push(ExpandedPair{ lh: lh, lv: "" }) catch {};
                }
                expanded_opt = tmp.toOwnedSlice() catch null;
            }
        }
        if (expanded := expanded_opt) {
            * = map.delete(key);
            for (pair of expanded) {
                if (cur := map.get(pair.lh)) {
                    if (std.mem.eql(u8, cur.priority, "important") && !std.mem.eql(u8, pri, "important")) continue;
                }
                if (is_pending_var) {
                    map.set(alloc, pair.lh, pair.lh, "", pri, norm_v, key);
                } else {
                    setEntryInStyleMap(ctx, alloc, global_obj, map, pair.lh, pair.lh, pair.lv, pri);
                }
            }
            if (std.mem.eql(u8, key, "font")) {
                const fv_val: []const u8 = if (isCssWideKeyword(norm_v)) norm_v else "normal";
                if (fv_lhs := getShorthandLonghands(ctx, alloc, global_obj, "font-variant")) {
                    for (lh of fv_lhs) {
                        if (std.mem.eql(u8, lh, "font-variant-caps")) continue;
                        if (cur := map.get(lh)) {
                            if (std.mem.eql(u8, cur.priority, "important") && !std.mem.eql(u8, pri, "important")) continue;
                        }
                        if (is_pending_var) {
                            map.set(alloc, lh, lh, "", pri, norm_v, key);
                        } else {
                            setEntryInStyleMap(ctx, alloc, global_obj, map, lh, lh, fv_val, pri);
                        }
                    }
                }
            }
            return;
        }
    }
    setEntryInStyleMap(ctx, alloc, global_obj, map, key, raw_name, norm_v, pri);
    if (std.mem.eql(u8, key, "font") && !hasVarCall(norm_v)) {
        const fv_val: []const u8 = if (isCssWideKeyword(norm_v)) norm_v else "normal";
        if (fv_lhs := getShorthandLonghands(ctx, alloc, global_obj, "font-variant")) {
            for (lh of fv_lhs) {
                setEntryInStyleMap(ctx, alloc, global_obj, map, lh, lh, fv_val, pri);
            }
        }
    }
}

fn removeKeyFromStyleMap(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, map: *StyleMap, key: []const u8, out_prev: *([]const u8)) {
    let old_val: []const u8 = "";
    if (std.mem.eql(u8, key, "margin") || std.mem.eql(u8, key, "padding")) {
        if (e := map.get(key)) { old_val = e.value; * = map.delete(key); }
        const suffixes: [4][]const u8 = ["-top", "-right", "-bottom", "-left"];
        for (suf of suffixes) {
            const lh = std.fmt.allocPrint(alloc, "{s}{s}", .{ key, suf }) catch continue;
            if (e := map.get(lh)) {
                if (old_val.len == 0) old_val = e.value;
                * = map.delete(lh);
            }
        }
        if (out_prev.*.len == 0 && old_val.len > 0) out_prev.* = old_val;
        return;
    }
    if (std.mem.eql(u8, key, "gap")) {
        const keys: [3][]const u8 = ["gap", "row-gap", "column-gap"];
        for (k of keys) {
            if (e := map.get(k)) {
                if (old_val.len == 0) old_val = e.value;
                * = map.delete(k);
            }
        }
        if (out_prev.*.len == 0 && old_val.len > 0) out_prev.* = old_val;
        return;
    }
    if (std.mem.eql(u8, key, "grid") || std.mem.eql(u8, key, "grid-template") || std.mem.eql(u8, key, "grid-lanes") || std.mem.eql(u8, key, "overscroll-behavior") || std.mem.eql(u8, key, "overflow")) {
        if (lhs := getShorthandLonghands(ctx, alloc, global_obj, key)) {
            if (e := map.get(key)) { old_val = e.value; * = map.delete(key); }
            for (lh of lhs) {
                if (e := map.get(lh)) {
                    if (old_val.len == 0) old_val = e.value;
                    * = map.delete(lh);
                }
            }
            if (out_prev.*.len == 0 && old_val.len > 0) out_prev.* = old_val;
            return;
        }
    }
    if (std.mem.eql(u8, key, "background")) {
        const bg_keys: [9][]const u8 = [
            "background", "background-image", "background-position", "background-size",
            "background-repeat", "background-attachment", "background-origin", "background-clip", "background-color"
        ];
        for (k of bg_keys) {
            if (e := map.get(k)) {
                if (old_val.len == 0) old_val = e.value;
                * = map.delete(k);
            }
        }
        * = map.delete("background-position-x");
        * = map.delete("background-position-y");
        if (out_prev.*.len == 0 && old_val.len > 0) out_prev.* = old_val;
        return;
    }
    if (std.mem.eql(u8, key, "background-position")) {
        * = map.delete("background-position-x");
        * = map.delete("background-position-y");
    }
    if (e := map.get(key)) old_val = e.value;
    * = map.delete(key);
    if (std.mem.eql(u8, key, "float")) * = map.delete("css-float");
    if (std.mem.eql(u8, key, "transform") || std.mem.eql(u8, key, "-webkit-transform") || std.mem.eql(u8, key, "-moz-transform")) {
        * = map.delete("transform");
        * = map.delete("-webkit-transform");
        * = map.delete("-moz-transform");
    }
    if (out_prev.*.len == 0 && old_val.len > 0) out_prev.* = old_val;
}

fn removeKeyWithShorthand(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, map: *StyleMap, key: []const u8, out_prev: *([]const u8)) {
    let target_key = key;
    if (alias := lookupLegacyAlias(key)) target_key = alias;
    removeKeyFromStyleMap(ctx, alloc, global_obj, map, target_key, out_prev);
    if (std.mem.eql(u8, target_key, "all")) {
        let to_del = ManagedVec<[]const u8>.init(alloc);
        defer to_del.deinit();
        for (entry of map.entries.items) {
            if (!std.mem.startsWith(u8, entry.key, "--") &&
                !std.mem.eql(u8, entry.key, "direction") &&
                !std.mem.eql(u8, entry.key, "unicode-bidi"))
            {
                to_del.push(entry.key) catch {};
            }
        }
        for (dk of to_del.items) {
            removeKeyFromStyleMap(ctx, alloc, global_obj, map, dk, out_prev);
        }
        return;
    }
    if (!std.mem.startsWith(u8, target_key, "--")) {
        if (lhs := getShorthandLonghands(ctx, alloc, global_obj, target_key)) {
            for (lh of lhs) {
                removeKeyFromStyleMap(ctx, alloc, global_obj, map, lh, out_prev);
            }
        }
    }
}

fn stripLeadingTrailingComments(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    let s = std.mem.trim(u8, raw, " \t\n\r\x0c");
    while (std.mem.startsWith(u8, s, "/*")) {
        if (end := std.mem.indexOf(u8, s[2..], "*/")) {
            s = std.mem.trim(u8, s[2 + end + 2 ..], " \t\n\r\x0c");
        } else {
            break;
        }
    }
    while (std.mem.endsWith(u8, s, "*/")) {
        if (start := std.mem.lastIndexOf(u8, s[0 .. s.len - 2], "/*")) {
            s = std.mem.trim(u8, s[0..start], " \t\n\r\x0c");
        } else {
            break;
        }
    }
    * = alloc;
    return s;
}

fn csdIsCommentSepChar(c: u8): bool {
    return c == '+' || c == '-' || c == '.' || c == '%' || c == '#' || c == '\\' ||
        c == '_' || std.ascii.isAlphanumeric(c);
}

fn csdStripCssComments(alloc: std.mem.Allocator, txt: []const u8): []const u8 {
    if (std.mem.indexOf(u8, txt, "/*") == null) return txt;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    let in_quote: u8 = 0;
    while (i < txt.len) {
        const ch = txt[i];
        if (in_quote != 0) {
            out.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < txt.len) {
                i += 1;
                out.appendByte(txt[i]) catch {};
            } else if (ch == in_quote) {
                in_quote = 0;
            }
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_quote = ch;
            out.appendByte(ch) catch {};
            i += 1;
            continue;
        }
        if (i + 1 < txt.len && ch == '/' && txt[i + 1] == '*') {
            i += 2;
            while (i + 1 < txt.len && !(txt[i] == '*' && txt[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < txt.len) i += 2 else i = txt.len;
            if (out.items.len > 0 && i < txt.len &&
                csdIsCommentSepChar(out.items[out.items.len - 1]) && csdIsCommentSepChar(txt[i]))
            {
                out.appendByte(' ') catch {};
            }
        } else {
            out.appendByte(ch) catch {};
            i += 1;
        }
    }
    return out.toOwnedSlice() catch "";
}

fn parseStyleMap(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, raw: []const u8): StyleMap {
    let map = StyleMap.init(alloc);
    if (raw.len == 0) return map;
    const src = csdStripCssComments(alloc, raw);
    if (src.len == 0) return map;
    let start: usize = 0;
    let idx: usize = 0;
    let p_depth: i32 = 0;
    let b_depth: i32 = 0;
    let c_depth: i32 = 0;
    let in_q: u8 = 0;
    while (idx <= src.len) : (idx += 1) {
        let is_split = (idx == src.len);
        if (!is_split) {
            const ch = src[idx];
            if (in_q != 0) {
                if (ch == '\\' && idx + 1 < src.len) {
                    idx += 1;
                } else if (ch == in_q) {
                    in_q = 0;
                }
            } else {
                if (ch == '\\' && idx + 1 < src.len) {
                    idx += 1;
                } else if (ch == '"' || ch == '\'') {
                    in_q = ch;
                } else if (ch == '(') {
                    p_depth += 1;
                } else if (ch == ')' && p_depth > 0) {
                    p_depth -= 1;
                } else if (ch == '[') {
                    b_depth += 1;
                } else if (ch == ']' && b_depth > 0) {
                    b_depth -= 1;
                } else if (ch == '{') {
                    c_depth += 1;
                } else if (ch == '}' && c_depth > 0) {
                    c_depth -= 1;
                } else if (ch == ';' && p_depth == 0 && b_depth == 0 && c_depth == 0) {
                    is_split = true;
                }
            }
        }
        if (!is_split) continue;
        const part = src[start..idx];
        start = idx + 1;
        let p = std.mem.trim(u8, part, " \t\n\r\x0c");
        if (idx == src.len && in_q == 0 && p.len > 0 && p[p.len - 1] == ';') {
            p = std.mem.trim(u8, p[0 .. p.len - 1], " \t\n\r\x0c");
        }
        if (p.len == 0) continue;
        const colon = std.mem.indexOfScalar(u8, p, ':') ?? continue;
        const raw_key = std.mem.trim(u8, p[0..colon], " \t\n\r\x0c");
        const k = normalizeStylePropKey(alloc, raw_key);
        if (std.mem.eql(u8, k, "--")) continue;
        let v_raw = std.mem.trim(u8, p[colon + 1 ..], " \t\n\r\x0c");
        let pri: []const u8 = "";
        if (v_raw.len >= 10 && std.ascii.endsWithIgnoreCase(v_raw, "important")) {
            if (bang := std.mem.lastIndexOfScalar(u8, v_raw, '!')) {
                const after = std.mem.trim(u8, v_raw[bang + 1 ..], " \t\n\r\x0c");
                if (std.ascii.eqlIgnoreCase(after, "important")) {
                    pri = "important";
                    v_raw = std.mem.trim(u8, v_raw[0..bang], " \t\n\r\x0c");
                }
            }
        }
        let v = stripLeadingTrailingComments(alloc, v_raw);
        if (std.mem.startsWith(u8, k, "--")) {
            if (v.len == 0) v = " ";
            if (cur := map.get(k)) {
                if (std.mem.eql(u8, cur.priority, "important") && !std.mem.eql(u8, pri, "important")) continue;
            }
            setEntryInStyleMap(ctx, alloc, global_obj, &map, k, raw_key, v, pri);
            continue;
        }
        if (v.len == 0) continue;
        if (v[0] == ':') continue;
        if (!isCssPropSupported(ctx, global_obj, k) && lookupLegacyAlias(k) == null) continue;
        if ((hasVarCall(v) || hasAttrCall(v) || hasRandomItemCall(v) || hasRandomCall(v)) && !isValidInlinePropValue(ctx, global_obj, k, v)) continue;
        if (std.mem.eql(u8, k, "all") || std.mem.eql(u8, k, "place-self") ||
            std.mem.eql(u8, k, "place-items") || std.mem.eql(u8, k, "place-content"))
        {
            if (isValidInlinePropValue(ctx, global_obj, k, v)) {
                setEntryWithShorthand(ctx, alloc, global_obj, &map, k, raw_key, v, pri);
            }
        } else if (std.mem.eql(u8, k, "font") || std.mem.eql(u8, k, "border-radius") || std.mem.eql(u8, k, "column-rule") ||
            std.mem.eql(u8, k, "columns") || std.mem.eql(u8, k, "border-color") ||
            std.mem.eql(u8, k, "border-style") || std.mem.eql(u8, k, "border-width") ||
            std.mem.eql(u8, k, "overscroll-behavior") || std.mem.eql(u8, k, "overflow") ||
            ((hasVarCall(v) || hasAttrCall(v) || hasRandomItemCall(v) || hasRandomCall(v)) && (std.mem.eql(u8, k, "margin") || std.mem.eql(u8, k, "padding") || getShorthandLonghands(ctx, alloc, global_obj, k) != null)))
        {
            setEntryWithShorthand(ctx, alloc, global_obj, &map, k, raw_key, v, pri);
        } else {
            if (hasEnvCall(v) && !isValidInlinePropValue(ctx, global_obj, k, v)) continue;
            if (cur := map.get(k)) {
                if (std.mem.eql(u8, cur.priority, "important") && !std.mem.eql(u8, pri, "important")) continue;
            }
            const stored_raw = if (std.mem.eql(u8, k, "appearance")) "appearance" else raw_key;
            setEntryInStyleMap(ctx, alloc, global_obj, &map, k, stored_raw, v, pri);
        }
    }
    return map;
}

fn lookupPropertyValue(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, map: *const StyleMap, key: []const u8): []const u8 {
    if (entry := map.get(key)) {
        if (!std.mem.eql(u8, key, "font")) {
            return serializeInlineSpecifiedValue(ctx, alloc, global_obj, key, entry.value);
        }
    }
    if (std.mem.eql(u8, key, "margin") || std.mem.eql(u8, key, "padding")) {
        const suffixes: [4][]const u8 = ["-top", "-right", "-bottom", "-left"];
        let vals: [4][]const u8 = ["", "", "", ""];
        let pri: ([]const u8)? = null;
        let p_var: ([]const u8)? = null;
        let has_p_var = false;
        let all_p_var = true;
        let i: usize = 0;
        while (i < 4) : (i += 1) {
            const lh = std.fmt.allocPrint(alloc, "{s}{s}", .{ key, suffixes[i] }) catch return "";
            const e = map.get(lh) ?? return "";
            if (p := pri) {
                if (!std.mem.eql(u8, p, e.priority)) return "";
            } else {
                pri = e.priority;
            }
            if (e.pending_var.len > 0) {
                has_p_var = true;
                if (pv := p_var) {
                    if (!std.mem.eql(u8, pv, e.pending_var) || !std.mem.eql(u8, e.pending_owner, key)) return "";
                } else {
                    p_var = e.pending_var;
                }
            } else {
                all_p_var = false;
                if (hasVarCall(e.value)) return "";
            }
            vals[i] = e.value;
        }
        if (has_p_var) return if (all_p_var) (p_var ?? "") else "";
        return collapseFourSideValues(alloc, vals[0], vals[1], vals[2], vals[3]);
    }
    if (std.mem.eql(u8, key, "gap")) {
        if (rg := map.get("row-gap")) {
            if (cg := map.get("column-gap")) {
                if (std.mem.eql(u8, rg.priority, cg.priority)) {
                    if (rg.pending_var.len > 0 && cg.pending_var.len > 0 && std.mem.eql(u8, rg.pending_var, cg.pending_var)) {
                        return rg.pending_var;
                    }
                    if ((rg.pending_var.len == 0 && hasVarCall(rg.value)) || (cg.pending_var.len == 0 && hasVarCall(cg.value))) return "";
                    if (std.mem.eql(u8, rg.value, cg.value)) return rg.value;
                    return std.fmt.allocPrint(alloc, "{s} {s}", .{ rg.value, cg.value }) catch "";
                }
            }
        }
        return "";
    }
    if (std.mem.eql(u8, key, "all")) {
        if (all_lhs := getAllExpandLonghands(ctx, alloc, global_obj)) {
            let kw: ([]const u8)? = null;
            let pri: ([]const u8)? = null;
            for (lh of all_lhs) {
                const le = map.get(lh) ?? return "";
                const v = std.ascii.allocLowerString(alloc, std.mem.trim(u8, le.value, " \t\n\r\x0c")) catch return "";
                if (k0 := kw) {
                    if (!std.mem.eql(u8, v, k0) || !std.mem.eql(u8, le.priority, pri ?? "")) return "";
                } else {
                    if (!isCssWideKeyword(v)) return "";
                    kw = v;
                    pri = le.priority;
                }
            }
            return csdDupe(alloc, kw ?? "") catch "";
        }
    }
    if (lhs := getShorthandLonghands(ctx, alloc, global_obj, key)) {
        let pri: ([]const u8)? = null;
        let p_var: ([]const u8)? = null;
        let has_p_var = false;
        let all_p_var = true;
        for (lh of lhs) {
            const e = map.get(lh) ?? return "";
            if (p := pri) {
                if (!std.mem.eql(u8, p, e.priority)) return "";
            } else {
                pri = e.priority;
            }
            if (e.pending_var.len > 0) {
                has_p_var = true;
                if (pv := p_var) {
                    if (!std.mem.eql(u8, pv, e.pending_var) || !std.mem.eql(u8, e.pending_owner, key)) return "";
                } else {
                    p_var = e.pending_var;
                }
            } else {
                all_p_var = false;
                if (hasVarCall(e.value)) return "";
            }
        }
        if (has_p_var) return if (all_p_var) (p_var ?? "") else "";
        if (std.mem.eql(u8, key, "font")) {
            const first_v = if (e0 := map.get(lhs[0])) e0.value else "";
            const expected_fv: []const u8 = if (isCssWideKeyword(first_v)) first_v else "normal";
            if (fv_lhs := getShorthandLonghands(ctx, alloc, global_obj, "font-variant")) {
                for (lh of fv_lhs) {
                    if (std.mem.eql(u8, lh, "font-variant-caps")) continue;
                    if (fe := map.get(lh)) {
                        if (!std.ascii.eqlIgnoreCase(fe.value, expected_fv) || !std.mem.eql(u8, fe.priority, pri ?? "")) return "";
                    }
                }
            }
        }
        return callSerializeShorthandMap(ctx, alloc, global_obj, key, lhs, map) ?? "";
    }
    if (alias := lookupLegacyAlias(key)) {
        const res = lookupPropertyValue(ctx, alloc, global_obj, map, alias);
        return csdDupe(alloc, res) catch "";
    }
    if (std.mem.eql(u8, key, "float")) {
        if (e := map.get("css-float")) return e.value;
    } else if (std.mem.eql(u8, key, "-webkit-transform")) {
        if (e := map.get("transform")) return e.value;
    } else if (std.mem.eql(u8, key, "transform")) {
        if (e := map.get("-webkit-transform")) return e.value;
    } else if (std.mem.eql(u8, key, "font-stretch")) {
        if (e := map.get("font-width")) return e.value;
    } else if (std.mem.eql(u8, key, "font-width")) {
        if (e := map.get("font-stretch")) return e.value;
    } else if (std.mem.eql(u8, key, "-webkit-align-content")) {
        if (e := map.get("align-content")) return e.value;
    } else if (std.mem.eql(u8, key, "align-content")) {
        if (e := map.get("-webkit-align-content")) return e.value;
    } else if (std.mem.eql(u8, key, "-webkit-appearance")) {
        if (e := map.get("appearance")) return e.value;
    } else if (std.mem.eql(u8, key, "appearance")) {
        if (e := map.get("-webkit-appearance")) return e.value;
    }
    return "";
}

fn lookupPropertyValueOut(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, map: *const StyleMap, key: []const u8, out_val: *([]const u8)) {
    out_val.* = csdDupe(alloc, lookupPropertyValue(ctx, alloc, global_obj, map, key)) catch "";
}

fn tryFoldShorthand(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    map: *const StyleMap,
    skip: *ManagedVec<[]const u8>,
    folded_keys: *ManagedVec<[]const u8>,
    folded_entries: *ManagedVec<StyleEntry>,
    sh_name: []const u8,
    lhs: []const []const u8,
    require_contiguous: bool,
): bool {
    let pri: ([]const u8)? = null;
    let first_wide: ([]const u8)? = null;
    let has_non_wide = false;
    for (lh of lhs) {
        const e = map.get(lh) ?? return false;
        if (e.pending_var.len > 0 || hasVarCall(e.value)) return false;
        if (isCssWideKeyword(e.value)) {
            if (fw := first_wide) {
                if (!std.ascii.eqlIgnoreCase(fw, e.value)) return false;
            } else {
                first_wide = e.value;
            }
        } else {
            has_non_wide = true;
        }
        if (p := pri) {
            if (!std.mem.eql(u8, p, e.priority)) return false;
        } else {
            pri = e.priority;
        }
    }
    if (first_wide != null && has_non_wide) return false;
    const val = callSerializeShorthandMap(ctx, alloc, global_obj, sh_name, lhs, map) ?? return false;
    if (val.len == 0) return false;
    let first_key = lhs[0];
    let min_idx: isize = -1;
    let max_idx: isize = -1;
    let idx: isize = 0;
    for (entry of map.entries.items) {
        let matched = false;
        for (lh of lhs) {
            if (std.mem.eql(u8, entry.key, lh)) { matched = true; break; }
        }
        if (matched) {
            if (min_idx == -1) { min_idx = idx; first_key = entry.key; }
            max_idx = idx;
        }
        idx += 1;
    }
    if (require_contiguous && (min_idx == -1 || (max_idx - min_idx + 1) != @as(isize, @intCast(lhs.len)))) {
        return false;
    }
    for (lh of lhs) {
        skip.push(lh) catch {};
    }
    folded_keys.push(first_key) catch {};
    folded_entries.push(StyleEntry{
        key: first_key,
        name: sh_name,
        value: val,
        priority: pri ?? "",
        pending_var: "",
        pending_owner: "",
    }) catch {};
    return true;
}

fn containsSlice(list: []const []const u8, target: []const u8): bool {
    for (s of list) {
        if (std.mem.eql(u8, s, target)) return true;
    }
    return false;
}

fn formatStyleMap(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, map: *const StyleMap, out_str: *([]const u8)) {
    formatStyleMapImpl(ctx, alloc, global_obj, map, out_str, false);
}

fn formatStyleMapImpl(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, map: *const StyleMap, out_str: *([]const u8), for_cascade: bool) {
    if (map.entries.items.len == 0) { out_str.* = ""; return; }
    if (map.entries.items.len == 1) {
        const e = map.entries.items[0];
        if (e.pending_var.len == 0) {
            if (e.priority.len > 0) {
                out_str.* = std.fmt.allocPrint(alloc, "{s}: {s} !{s};", .{ e.name, e.value, e.priority }) catch "";
                return;
            }
            out_str.* = std.fmt.allocPrint(alloc, "{s}: {s};", .{ e.name, e.value }) catch "";
            return;
        }
    }

    let skip = ManagedVec<[]const u8>.init(alloc);
    defer skip.deinit();
    let folded_keys = ManagedVec<[]const u8>.init(alloc);
    defer folded_keys.deinit();
    let folded_entries = ManagedVec<StyleEntry>.init(alloc);
    defer folded_entries.deinit();

    const flex_lhs: [3][]const u8 = ["flex-grow", "flex-shrink", "flex-basis"];
    const flex_flow_lhs: [2][]const u8 = ["flex-direction", "flex-wrap"];
    const gap_lhs: [2][]const u8 = ["row-gap", "column-gap"];

    const wide_groups: [3][]const []const u8 = [flex_lhs[0..], flex_flow_lhs[0..], gap_lhs[0..]];
    const wide_names: [3][]const u8 = ["flex", "flex-flow", "gap"];
    let gi: usize = 0;
    while (gi < 3) : (gi += 1) {
        const lhs = wide_groups[gi];
        let all_same_wide = true;
        let first_val: []const u8 = "";
        let first_pri: []const u8 = "";
        let li: usize = 0;
        while (li < lhs.len) : (li += 1) {
            if (e := map.get(lhs[li])) {
                if (!isCssWideKeyword(e.value)) { all_same_wide = false; break; }
                if (li == 0) {
                    first_val = std.ascii.allocLowerString(alloc, e.value) catch e.value;
                    first_pri = e.priority;
                } else {
                    const lv = std.ascii.allocLowerString(alloc, e.value) catch e.value;
                    if (!std.mem.eql(u8, lv, first_val) || !std.mem.eql(u8, e.priority, first_pri)) {
                        all_same_wide = false;
                        break;
                    }
                }
            } else {
                all_same_wide = false;
                break;
            }
        }
        if (all_same_wide) {
            for (lh of lhs) skip.push(lh) catch {};
            folded_keys.push(lhs[0]) catch {};
            folded_entries.push(StyleEntry{
                key: lhs[0],
                name: wide_names[gi],
                value: first_val,
                priority: first_pri,
                pending_var: "",
                pending_owner: "",
            }) catch {};
        }
    }

    const br_lhs: [4][]const u8 = ["border-top-left-radius", "border-top-right-radius", "border-bottom-right-radius", "border-bottom-left-radius"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "border-radius", br_lhs[0..], false);

    const border_lhs: [17][]const u8 = [
        "border-top-width", "border-top-style", "border-top-color",
        "border-right-width", "border-right-style", "border-right-color",
        "border-bottom-width", "border-bottom-style", "border-bottom-color",
        "border-left-width", "border-left-style", "border-left-color",
        "border-image-source", "border-image-slice", "border-image-width", "border-image-outset", "border-image-repeat",
    ];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "border", border_lhs[0..], false);

    // grid-lanes is a lossy shorthand (drops inactive-axis tracks depending on grid-lanes-direction),
    // so keep longhands intact when grid-lanes-direction is present instead of folding them.
    if (map.get("grid-lanes-direction") == null) {
        const grid_lhs: [6][]const u8 = ["grid-template-rows", "grid-template-columns", "grid-template-areas", "grid-auto-flow", "grid-auto-rows", "grid-auto-columns"];
        if (!tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "grid", grid_lhs[0..], false)) {
            const gt_lhs: [3][]const u8 = ["grid-template-rows", "grid-template-columns", "grid-template-areas"];
            * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "grid-template", gt_lhs[0..], false);
        }
    }

    const bg_lhs: [8][]const u8 = [
        "background-image", "background-position", "background-size", "background-repeat",
        "background-attachment", "background-origin", "background-clip", "background-color",
    ];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "background", bg_lhs[0..], false);

    const fv_extra_lhs: [6][]const u8 = [
        "font-variant-ligatures", "font-variant-alternates", "font-variant-numeric",
        "font-variant-east-asian", "font-variant-position", "font-variant-emoji",
    ];
    if (font_e := map.get("font")) {
        if (font_e.pending_var.len == 0 && !hasVarCall(font_e.value)) {
            let fv_ok = true;
            if (fv_caps := map.get("font-variant-caps")) {
                if (!std.mem.eql(u8, fv_caps.value, "normal") || !std.mem.eql(u8, fv_caps.priority, font_e.priority) || fv_caps.pending_var.len > 0) {
                    fv_ok = false;
                }
            }
            if (fv_ok) {
                for (fvl of fv_extra_lhs) {
                    if (fe := map.get(fvl)) {
                        if (!std.mem.eql(u8, fe.value, "normal") || !std.mem.eql(u8, fe.priority, font_e.priority) || fe.pending_var.len > 0) {
                            fv_ok = false;
                            break;
                        }
                    }
                }
            }
            if (fv_ok) {
                if (map.get("font-variant-caps") != null) {
                    skip.push("font-variant-caps") catch {};
                }
                for (fvl of fv_extra_lhs) {
                    if (map.get(fvl) != null) {
                        skip.push(fvl) catch {};
                    }
                }
            }
        }
    } else {
        const font_lhs: [7][]const u8 = [
            "font-style", "font-variant-caps", "font-weight", "font-stretch",
            "font-size", "line-height", "font-family",
        ];
        let fv_ok = true;
        if (fs_e := map.get("font-style")) {
            for (fvl of fv_extra_lhs) {
                if (fe := map.get(fvl)) {
                    if (!std.mem.eql(u8, fe.value, "normal") || !std.mem.eql(u8, fe.priority, fs_e.priority) || fe.pending_var.len > 0) {
                        fv_ok = false;
                        break;
                    }
                }
            }
        } else {
            fv_ok = false;
        }
        if (fv_ok) {
            if (tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "font", font_lhs[0..], false)) {
                for (fvl of fv_extra_lhs) {
                    if (map.get(fvl) != null) {
                        skip.push(fvl) catch {};
                    }
                }
            }
        }
    }

    const ob_lhs: [2][]const u8 = ["overscroll-behavior-x", "overscroll-behavior-y"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "overscroll-behavior", ob_lhs[0..], false);
    const ov_lhs: [2][]const u8 = ["overflow-x", "overflow-y"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "overflow", ov_lhs[0..], false);
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "gap", gap_lhs[0..], false);

    const margin_lhs: [4][]const u8 = ["margin-top", "margin-right", "margin-bottom", "margin-left"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "margin", margin_lhs[0..], true);
    const padding_lhs: [4][]const u8 = ["padding-top", "padding-right", "padding-bottom", "padding-left"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "padding", padding_lhs[0..], true);
    const bw_lhs: [4][]const u8 = ["border-top-width", "border-right-width", "border-bottom-width", "border-left-width"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "border-width", bw_lhs[0..], true);

    const mi_lhs: [2][]const u8 = ["margin-inline-start", "margin-inline-end"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "margin-inline", mi_lhs[0..], true);
    const mb_lhs: [2][]const u8 = ["margin-block-start", "margin-block-end"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "margin-block", mb_lhs[0..], true);
    const pi_lhs: [2][]const u8 = ["padding-inline-start", "padding-inline-end"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "padding-inline", pi_lhs[0..], true);
    const pb_lhs: [2][]const u8 = ["padding-block-start", "padding-block-end"];
    * = tryFoldShorthand(ctx, alloc, global_obj, map, &skip, &folded_keys, &folded_entries, "padding-block", pb_lhs[0..], true);

    let out = OwnedBytes.init(alloc);
    defer out.deinit();
    let first_out = true;
    for (entry of map.entries.items) {
        let fi: usize = 0;
        let found_fold: StyleEntry? = null;
        while (fi < folded_keys.items.len) : (fi += 1) {
            if (std.mem.eql(u8, folded_keys.items[fi], entry.key)) {
                found_fold = folded_entries.items[fi];
                break;
            }
        }
        if (fe := found_fold) {
            if (!first_out) out.appendByte(' ') catch {};
            first_out = false;
            out.appendSlice(fe.name) catch {};
            out.appendSlice(": ") catch {};
            out.appendSlice(fe.value) catch {};
            if (fe.priority.len > 0) {
                out.appendSlice(" !") catch {};
                out.appendSlice(fe.priority) catch {};
            }
            out.appendByte(';') catch {};
            continue;
        }
        if (containsSlice(skip.items, entry.key)) continue;
        if (entry.pending_var.len > 0 && entry.pending_owner.len > 0) {
            let can_fold_pending = false;
            if (owner_lhs := getShorthandLonghands(ctx, alloc, global_obj, entry.pending_owner)) {
                can_fold_pending = owner_lhs.len > 0;
                for (lh of owner_lhs) {
                    if (le := map.get(lh)) {
                        if (!for_cascade &&
                            (!std.mem.eql(u8, le.pending_owner, entry.pending_owner) ||
                             !std.mem.eql(u8, le.pending_var, entry.pending_var) ||
                             !std.mem.eql(u8, le.priority, entry.priority)))
                        {
                            can_fold_pending = false;
                            break;
                        }
                    } else {
                        can_fold_pending = false;
                        break;
                    }
                }
            }
            if (can_fold_pending) {
                for (oe of map.entries.items) {
                    if (std.mem.eql(u8, oe.pending_owner, entry.pending_owner) &&
                        std.mem.eql(u8, oe.pending_var, entry.pending_var) &&
                        std.mem.eql(u8, oe.priority, entry.priority))
                    {
                        skip.push(oe.key) catch {};
                    }
                }
                if (!first_out) out.appendByte(' ') catch {};
                first_out = false;
                out.appendSlice(entry.pending_owner) catch {};
                out.appendSlice(": ") catch {};
                out.appendSlice(entry.pending_var) catch {};
                if (entry.priority.len > 0) {
                    out.appendSlice(" !") catch {};
                    out.appendSlice(entry.priority) catch {};
                }
                out.appendByte(';') catch {};
                continue;
            }
        }
        if (!first_out) out.appendByte(' ') catch {};
        first_out = false;
        out.appendSlice(entry.name) catch {};
        out.appendSlice(": ") catch {};
        out.appendSlice(entry.value) catch {};
        if (entry.priority.len > 0) {
            out.appendSlice(" !") catch {};
            out.appendSlice(entry.priority) catch {};
        }
        out.appendByte(';') catch {};
    }
    out_str.* = out.toOwnedSlice() catch "";
}

@c fn qjs_style_format(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const raw = jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "";
    const map = parseStyleMap(ctx, alloc, global_obj, raw);
    let fmt: []const u8 = "";
    formatStyleMap(ctx, alloc, global_obj, &map, &fmt);
    return jsNewString(ctx, fmt);
}

@c fn qjs_style_length(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsInt(0);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const raw = jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "";
    const map = parseStyleMap(ctx, alloc, global_obj, raw);
    return jsInt(@as(i32, @intCast(map.entries.items.len)));
}

@c fn qjs_style_item(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    let idx: i32 = 0;
    if (JS_ToInt32(ctx, &idx, unsafe { argv[1] }) != 0 || idx < 0) return jsNewString(ctx, "");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const raw = jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "";
    const map = parseStyleMap(ctx, alloc, global_obj, raw);
    const u_idx = @as(usize, @intCast(idx));
    if (u_idx >= map.entries.items.len) return jsNewString(ctx, "");
    return jsNewString(ctx, map.entries.items[u_idx].name);
}

@c fn qjs_style_get_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    let raw: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[0] }, &raw);
    let prop: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[1] }, &prop);
    const is_proxy = argc >= 3 && jsToBool(ctx, unsafe { argv[2] });
    if (!is_proxy && std.mem.startsWith(u8, prop, "--")) {
        for (ch of prop) {
            if (isWs(ch)) return jsNewString(ctx, "");
        }
    }
    const map = parseStyleMap(ctx, alloc, global_obj, raw);
    if (is_proxy) {
        if (std.mem.eql(u8, prop, "cssFloat") || std.mem.eql(u8, prop, "float")) {
            if (e := map.get("float")) return jsNewString(ctx, e.value);
            if (e := map.get("css-float")) return jsNewString(ctx, e.value);
            return jsNewString(ctx, "");
        }
        if (std.mem.eql(u8, prop, "webkitTransform")) {
            if (e := map.get("-webkit-transform")) return jsNewString(ctx, e.value);
            if (e := map.get("transform")) return jsNewString(ctx, e.value);
            return jsNewString(ctx, "");
        }
        if (std.mem.eql(u8, prop, "transform")) {
            if (e := map.get("transform")) return jsNewString(ctx, e.value);
            if (e := map.get("-webkit-transform")) return jsNewString(ctx, e.value);
            return jsNewString(ctx, "");
        }
        const raw_kebab = propToKebab(alloc, prop);
        if (!std.mem.startsWith(u8, prop, "--") && !isCssPropSupported(ctx, global_obj, raw_kebab)) {
            return jsUndefined();
        }
        if (!std.mem.eql(u8, prop, "font")) {
            if (e := map.get(prop)) {
                return jsNewString(ctx, serializeInlineSpecifiedValue(ctx, alloc, global_obj, prop, e.value));
            }
        }
        const key = normalizeStylePropKey(alloc, raw_kebab);
        return jsNewString(ctx, lookupPropertyValue(ctx, alloc, global_obj, &map, key));
    }
    const key = normalizeStylePropKey(alloc, prop);
    return jsNewString(ctx, lookupPropertyValue(ctx, alloc, global_obj, &map, key));
}

@c fn qjs_style_get_priority(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNewString(ctx, "");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    let raw: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[0] }, &raw);
    let prop: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[1] }, &prop);
    const map = parseStyleMap(ctx, alloc, global_obj, raw);
    const key = normalizeStylePropKey(alloc, prop);
    if (e := map.get(key)) return jsNewString(ctx, e.priority);
    if (std.mem.eql(u8, key, "all")) {
        if (all_lhs := getAllExpandLonghands(ctx, alloc, global_obj)) {
            let kw: ([]const u8)? = null;
            let pri: ([]const u8)? = null;
            for (lh of all_lhs) {
                const le = map.get(lh) ?? return jsNewString(ctx, "");
                const v = std.ascii.allocLowerString(alloc, std.mem.trim(u8, le.value, " \t\n\r\x0c")) catch return jsNewString(ctx, "");
                if (k0 := kw) {
                    if (!std.mem.eql(u8, v, k0) || !std.mem.eql(u8, le.priority, pri ?? "")) return jsNewString(ctx, "");
                } else {
                    if (!isCssWideKeyword(v)) return jsNewString(ctx, "");
                    kw = v;
                    pri = le.priority;
                }
            }
            return jsNewString(ctx, pri ?? "");
        }
    }
    if (lhs := getShorthandLonghands(ctx, alloc, global_obj, key)) {
        let pri: ([]const u8)? = null;
        for (lh of lhs) {
            const le = map.get(lh) ?? return jsNewString(ctx, "");
            if (p := pri) {
                if (!std.mem.eql(u8, p, le.priority)) return jsNewString(ctx, "");
            } else {
                pri = le.priority;
            }
        }
        return jsNewString(ctx, pri ?? "");
    }
    return jsNewString(ctx, "");
}

@c fn qjs_style_set_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const out = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, out, 0, jsBool(false));
    const empty0 = jsNewString(ctx, "");
    * = JS_SetPropertyUint32(ctx, out, 1, empty0);
    * = JS_SetPropertyUint32(ctx, out, 2, jsInt(-1));
    const empty3 = jsNewString(ctx, "");
    * = JS_SetPropertyUint32(ctx, out, 3, empty3);
    if (argc < 3) return out;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    let raw: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[0] }, &raw);
    let p_raw: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[1] }, &p_raw);
    let val_raw: []const u8 = "";
    if (!jsIsNull(unsafe { argv[2] }) && !jsIsUndefined(unsafe { argv[2] })) {
        * = jsValToStr(ctx, alloc, unsafe { argv[2] }, &val_raw);
    }
    let pri_raw: []const u8 = "";
    if (argc >= 4 && !jsIsNull(unsafe { argv[3] }) && !jsIsUndefined(unsafe { argv[3] })) {
        * = jsValToStr(ctx, alloc, unsafe { argv[3] }, &pri_raw);
    }
    const is_proxy = argc >= 5 && jsToBool(ctx, unsafe { argv[4] });

    if (pri_raw.len > 0 && !std.mem.eql(u8, pri_raw, "important") && !std.mem.eql(u8, pri_raw, "!important")) {
        return out;
    }
    const p_pri: []const u8 = if (pri_raw.len > 0) "important" else "";

    if (!is_proxy && std.mem.startsWith(u8, p_raw, "--")) {
        if (std.mem.eql(u8, p_raw, "--")) return out;
        for (ch of p_raw) {
            if (isWs(ch)) return out;
        }
    }

    let map = parseStyleMap(ctx, alloc, global_obj, raw);
    if (is_proxy && (std.mem.eql(u8, p_raw, "cssFloat") || std.mem.eql(u8, p_raw, "float"))) {
        const had_css_float = map.delete("css-float");
        const v_str = std.mem.trim(u8, val_raw, " \t\n\r\x0c");
        if (v_str.len == 0) {
            const had_float = map.delete("float");
            if (had_float || had_css_float) {
                * = JS_SetPropertyUint32(ctx, out, 0, jsBool(true));
                let fmt_s: []const u8 = "";
    formatStyleMap(ctx, alloc, global_obj, &map, &fmt_s);
    const js_s = jsNewString(ctx, fmt_s);
    * = JS_SetPropertyUint32(ctx, out, 1, js_s);
            }
            return out;
        }
        if (!isValidInlinePropValue(ctx, global_obj, "float", v_str)) return out;
        if (ef := map.get("float")) {
            if (std.mem.eql(u8, ef.value, v_str) && ef.priority.len == 0 && !had_css_float) return out;
        }
        map.set(alloc, "float", "float", v_str, "", "", "");
        * = JS_SetPropertyUint32(ctx, out, 0, jsBool(true));
        let fmt_s: []const u8 = "";
    formatStyleMap(ctx, alloc, global_obj, &map, &fmt_s);
    const js_s = jsNewString(ctx, fmt_s);
    * = JS_SetPropertyUint32(ctx, out, 1, js_s);
        return out;
    }

    const raw_key = if (is_proxy) propToKebab(alloc, p_raw) else std.mem.trim(u8, p_raw, " \t\n\r\x0c");
    const key = normalizeStylePropKey(alloc, raw_key);
    if (is_proxy && !std.mem.startsWith(u8, p_raw, "--")) {
        const rk_low = std.ascii.allocLowerString(alloc, raw_key) catch raw_key;
        if (lookupStyleAlias(rk_low) == null && !isCssPropSupported(ctx, global_obj, raw_key)) {
            return out;
        }
    }

    let v_str = std.mem.trim(u8, val_raw, " \t\n\r\x0c");
    if (std.mem.startsWith(u8, key, "--") && val_raw.len > 0 && v_str.len == 0) {
        v_str = " ";
    }
    if (v_str.len == 0) {
        const size_before = map.entries.items.len;
        let prev: []const u8 = "";
    removeKeyWithShorthand(ctx, alloc, global_obj, &map, key, &prev);
        if (std.mem.eql(u8, key, "display")) {
            * = JS_SetPropertyUint32(ctx, out, 2, jsInt(0));
        }
        if (prev.len > 0 || map.entries.items.len != size_before) {
            * = JS_SetPropertyUint32(ctx, out, 0, jsBool(true));
            let fmt_s: []const u8 = "";
            formatStyleMap(ctx, alloc, global_obj, &map, &fmt_s);
            const js_s = jsNewString(ctx, fmt_s);
            * = JS_SetPropertyUint32(ctx, out, 1, js_s);
            let fmt_c: []const u8 = "";
            formatStyleMapImpl(ctx, alloc, global_obj, &map, &fmt_c, true);
            if (!std.mem.eql(u8, fmt_c, fmt_s)) {
                * = JS_SetPropertyUint32(ctx, out, 3, jsNewString(ctx, fmt_c));
            }
        }
        return out;
    }
    if (!isValidInlinePropValue(ctx, global_obj, key, v_str)) return out;
    let norm_v: []const u8 = "";
    normalizeCssVal(ctx, alloc, global_obj, key, v_str, &norm_v);
    if (existing := map.get(key)) {
        if (std.mem.eql(u8, existing.value, norm_v) &&
            std.mem.eql(u8, existing.priority, p_pri) &&
            existing.pending_var.len == 0)
        {
            return out;
        }
    }
    setEntryWithShorthand(ctx, alloc, global_obj, &map, key, raw_key, norm_v, p_pri);
    if (std.mem.eql(u8, key, "display")) {
        const is_none = std.ascii.eqlIgnoreCase(v_str, "none");
        * = JS_SetPropertyUint32(ctx, out, 2, jsInt(if (is_none) 1 else 0));
    }
    * = JS_SetPropertyUint32(ctx, out, 0, jsBool(true));
    let fmt_s: []const u8 = "";
    formatStyleMap(ctx, alloc, global_obj, &map, &fmt_s);
    const js_s = jsNewString(ctx, fmt_s);
    * = JS_SetPropertyUint32(ctx, out, 1, js_s);
    let fmt_c: []const u8 = "";
    formatStyleMapImpl(ctx, alloc, global_obj, &map, &fmt_c, true);
    if (!std.mem.eql(u8, fmt_c, fmt_s)) {
        * = JS_SetPropertyUint32(ctx, out, 3, jsNewString(ctx, fmt_c));
    }
    return out;
}

@c fn qjs_style_remove_prop(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const out = JS_NewArray(ctx);
    * = JS_SetPropertyUint32(ctx, out, 0, jsBool(false));
    const empty0 = jsNewString(ctx, "");
    * = JS_SetPropertyUint32(ctx, out, 1, empty0);
    const empty2 = jsNewString(ctx, "");
    * = JS_SetPropertyUint32(ctx, out, 2, empty2);
    * = JS_SetPropertyUint32(ctx, out, 3, jsBool(false));
    const empty4 = jsNewString(ctx, "");
    * = JS_SetPropertyUint32(ctx, out, 4, empty4);
    if (argc < 2) return out;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    let raw: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[0] }, &raw);
    let prop: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[1] }, &prop);
    let map = parseStyleMap(ctx, alloc, global_obj, raw);
    const key = normalizeStylePropKey(alloc, prop);
    const size_before = map.entries.items.len;
    let prev_lookup: []const u8 = "";
    lookupPropertyValueOut(ctx, alloc, global_obj, &map, key, &prev_lookup);
    let prev: []const u8 = "";
    removeKeyWithShorthand(ctx, alloc, global_obj, &map, key, &prev);
    if (std.mem.eql(u8, key, "display") || std.mem.eql(u8, key, "all")) {
        * = JS_SetPropertyUint32(ctx, out, 3, jsBool(true));
    }
    const changed = prev.len > 0 || map.entries.items.len != size_before;
    if (changed) {
        * = JS_SetPropertyUint32(ctx, out, 0, jsBool(true));
        let fmt4: []const u8 = "";
        formatStyleMap(ctx, alloc, global_obj, &map, &fmt4);
        const js4 = jsNewString(ctx, fmt4);
        * = JS_SetPropertyUint32(ctx, out, 2, js4);
        let fmt_c: []const u8 = "";
        formatStyleMapImpl(ctx, alloc, global_obj, &map, &fmt_c, true);
        if (!std.mem.eql(u8, fmt_c, fmt4)) {
            * = JS_SetPropertyUint32(ctx, out, 4, jsNewString(ctx, fmt_c));
        }
    }
    const prev_js = jsNewString(ctx, if (prev_lookup.len > 0) prev_lookup else prev);
    * = JS_SetPropertyUint32(ctx, out, 1, prev_js);
    return out;
}

@c fn qjs_style_keys(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const out = JS_NewArray(ctx);
    if (argc < 1) return out;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const raw = jsValToAllocStr(ctx, alloc, unsafe { argv[0] }) ?? "";
    const map = parseStyleMap(ctx, alloc, global_obj, raw);
    let seen = ManagedVec<[]const u8>.init(alloc);
    defer seen.deinit();
    let idx: u32 = 0;
    for (entry of map.entries.items) {
        const raw_name = if (entry.name.len > 0) entry.name else entry.key;
        const camel = kebabToCamel(alloc, raw_name);
        if (!containsSlice(seen.items, camel)) {
            seen.push(camel) catch {};
            * = JS_SetPropertyUint32(ctx, out, idx, jsNewString(ctx, camel));
            idx += 1;
        }
    }
    return out;
}

@c fn qjs_style_get_desc(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    let raw: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[0] }, &raw);
    let prop: []const u8 = "";
    * = jsValToStr(ctx, alloc, unsafe { argv[1] }, &prop);
    const map = parseStyleMap(ctx, alloc, global_obj, raw);
    if (e := map.get(prop)) return jsNewString(ctx, e.value);
    const kebab = propToKebab(alloc, prop);
    if (e := map.get(kebab)) return jsNewString(ctx, e.value);
    const lower = if (std.mem.startsWith(u8, prop, "--")) prop else (std.ascii.allocLowerString(alloc, prop) catch prop);
    if (e := map.get(lower)) return jsNewString(ctx, e.value);
    return jsNull();
}

pub fn registerCssStyleDeclHelpers(ctx: *JSContext, global_obj: JSValue) {
    defineMethod(ctx, global_obj, "__capsurf_style_format", qjs_style_format, 1);
    defineMethod(ctx, global_obj, "__capsurf_style_length", qjs_style_length, 1);
    defineMethod(ctx, global_obj, "__capsurf_style_item", qjs_style_item, 2);
    defineMethod(ctx, global_obj, "__capsurf_style_get_prop", qjs_style_get_prop, 3);
    defineMethod(ctx, global_obj, "__capsurf_style_get_priority", qjs_style_get_priority, 2);
    defineMethod(ctx, global_obj, "__capsurf_style_set_prop", qjs_style_set_prop, 5);
    defineMethod(ctx, global_obj, "__capsurf_style_remove_prop", qjs_style_remove_prop, 2);
    defineMethod(ctx, global_obj, "__capsurf_style_keys", qjs_style_keys, 1);
    defineMethod(ctx, global_obj, "__capsurf_style_get_desc", qjs_style_get_desc, 2);
}
