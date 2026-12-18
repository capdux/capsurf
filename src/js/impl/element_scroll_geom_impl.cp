// src/js/impl/element_scroll_geom_impl.cp
// Native CP implementation for Element scroll parent, display:none checks,
// root scroll extents, and element scroll extents computation.

import {
    JSRuntime,
    JSContext,
    JSValue,
    JS_TAG_OBJECT,
    JS_TAG_STRING,
    JS_TAG_INT,
    JS_TAG_BOOL,
    JS_TAG_FLOAT64,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_NewObject,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetPropertyUint32,
    JS_IsArray,
    JS_IsFunction,
    JS_Call,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_FreeValue,
    JS_DupValue,
    JS_GetRuntime,
    JS_ToBool,
    JS_ToInt32,
    JS_ToFloat64,
    JS_GetException,
    jsInt,
    jsFloat,
    jsBool,
    jsNewString,
    jsUndefined,
    jsNull,
    jsIsUndefined,
    jsIsNull,
    jsIsException,
} from "../qjs_engine.cp";
import { webidlDefineMethod } from "../webidl_runtime.cp";

struct SgRect {
    valid: bool;
    x: f64;
    y: f64;
    width: f64;
    height: f64;
    right: f64;
    bottom: f64;
}

struct SgTransform2D {
    valid: bool;
    has_non_translate: bool;
    a: f64;
    b: f64;
    c: f64;
    d: f64;
    e: f64;
    f: f64;
}

struct SgClipMargin {
    box_kind: u8; // 0 = padding-box, 1 = content-box, 2 = border-box
    px: f64;
}

struct SgScrollContainerFlags {
    is_scroll_container: bool;
    start_x_is_right: bool;
    start_y_is_bottom: bool;
}

struct SgScrollState {
    max_right: f64;
    max_bottom: f64;
    min_left: f64;
    min_top: f64;
    client_w: f64;
    client_h: f64;
    parent_has_r: bool;
    parent_x: f64;
    parent_y: f64;
    client_left: f64;
    client_top: f64;
    scroll_left: f64;
    scroll_top: f64;
    el_is_scroll_container: bool;
    start_x_is_right: bool;
    start_y_is_bottom: bool;
}

struct SgRootScrollState {
    origin_x: f64;
    origin_y: f64;
    max_w: f64;
    max_h: f64;
    has_fixed_or_overflow_css: bool;
    is_doc_el: bool;
    el_is_scroll_container: bool;
}

// ============================================================================
// Low-level JSValue & String Helpers
// ============================================================================

fn sgClearExc(ctx: *JSContext) {
    const exc = JS_GetException(ctx);
    JS_FreeValue(ctx, exc);
}

fn sgIsObj(val: JSValue): bool {
    return val.tag == JS_TAG_OBJECT;
}

fn sgIsSameObj(a: JSValue, b: JSValue): bool {
    return a.tag == b.tag && a.u.uint64 == b.u.uint64;
}

fn sgMathRound(x: f64): f64 {
    return @floor(x + 0.5);
}

fn sgIsWs(ch: u8): bool {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == 0x0b || ch == 0x0c;
}

fn sgTrimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    let end: usize = s.len;
    while (start < end && sgIsWs(s[start])) : (start += 1) {}
    while (end > start && sgIsWs(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

fn sgAsciiEqIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (std.ascii.toLower(a[i]) != std.ascii.toLower(b[i])) return false;
    }
    return true;
}

fn sgAsciiStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return sgAsciiEqIgnoreCase(s[0..prefix.len], prefix);
}

fn sgAsciiContainsIgnoreCase(haystack: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (haystack.len < needle.len) return false;
    let i: usize = 0;
    const limit = haystack.len - needle.len;
    while (i <= limit) : (i += 1) {
        if (sgAsciiEqIgnoreCase(haystack[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn sgLowerTrimLen(src: []const u8, buf: []u8): usize {
    const trimmed = sgTrimAscii(src);
    const n = @min(trimmed.len, buf.len);
    let i: usize = 0;
    while (i < n) : (i += 1) {
        buf[i] = std.ascii.toLower(trimmed[i]);
    }
    return n;
}

fn sgLowerTrimInto(src: []const u8, buf: []u8): []const u8 {
    const n = sgLowerTrimLen(src, buf);
    return buf[0..n];
}

fn sgParseFloatPrefix(raw: []const u8): f64 {
    const s = sgTrimAscii(raw);
    if (s.len == 0) return std.math.nan(f64);
    let idx: usize = 0;
    if (s[idx] == '+' || s[idx] == '-') {
        idx += 1;
    }
    if (idx < s.len && s.len - idx >= 8 && std.mem.eql(u8, s[idx .. idx + 8], "Infinity")) {
        return if (s[0] == '-') -std.math.inf(f64) else std.math.inf(f64);
    }
    let has_digit = false;
    while (idx < s.len && s[idx] >= '0' && s[idx] <= '9') : (idx += 1) {
        has_digit = true;
    }
    if (idx < s.len && s[idx] == '.') {
        idx += 1;
        while (idx < s.len && s[idx] >= '0' && s[idx] <= '9') : (idx += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return std.math.nan(f64);
    if (idx < s.len && (s[idx] == 'e' || s[idx] == 'E')) {
        let exp_idx = idx + 1;
        if (exp_idx < s.len && (s[exp_idx] == '+' || s[exp_idx] == '-')) {
            exp_idx += 1;
        }
        let exp_digits = false;
        while (exp_idx < s.len && s[exp_idx] >= '0' && s[exp_idx] <= '9') : (exp_idx += 1) {
            exp_digits = true;
        }
        if (exp_digits) {
            idx = exp_idx;
        }
    }
    return std.fmt.parseFloat(f64, s[0..idx]) catch std.math.nan(f64);
}

fn sgParseFloatOrZero(raw: []const u8): f64 {
    const v = sgParseFloatPrefix(raw);
    if (std.math.isNan(v)) return 0.0;
    return v;
}

fn sgGetPropSafe(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): JSValue {
    if (!sgIsObj(obj)) return jsUndefined();
    const v = JS_GetPropertyStr(ctx, obj, name);
    if (jsIsException(v)) {
        sgClearExc(ctx);
        return jsUndefined();
    }
    return v;
}

fn sgGetPropF64OrZero(ctx: *JSContext, obj: JSValue, name: [*:0]const u8): f64 {
    const v = sgGetPropSafe(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v)) return 0.0;
    let f: f64 = 0.0;
    if (JS_ToFloat64(ctx, &f, v) < 0) {
        sgClearExc(ctx);
        return 0.0;
    }
    if (std.math.isNan(f)) return 0.0;
    return f;
}

fn sgJsParseFloatOrZero(ctx: *JSContext, val: JSValue): f64 {
    if (jsIsUndefined(val) || jsIsNull(val)) return 0.0;
    if (val.tag == JS_TAG_INT || val.tag == JS_TAG_FLOAT64) {
        let f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &f, val) < 0) {
            sgClearExc(ctx);
            return 0.0;
        }
        if (std.math.isNan(f)) return 0.0;
        return f;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        sgClearExc(ctx);
        return 0.0;
    }
    defer JS_FreeCString(ctx, ptr);
    return sgParseFloatOrZero(unsafe { ptr.?[0..len] });
}

fn sgJsParseFloatNaN(ctx: *JSContext, val: JSValue): f64 {
    if (jsIsUndefined(val) || jsIsNull(val)) return std.math.nan(f64);
    if (val.tag == JS_TAG_INT || val.tag == JS_TAG_FLOAT64) {
        let f: f64 = 0.0;
        if (JS_ToFloat64(ctx, &f, val) < 0) {
            sgClearExc(ctx);
            return std.math.nan(f64);
        }
        return f;
    }
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        sgClearExc(ctx);
        return std.math.nan(f64);
    }
    defer JS_FreeCString(ctx, ptr);
    return sgParseFloatPrefix(unsafe { ptr.?[0..len] });
}

fn sgGetPropLowerLen(ctx: *JSContext, obj: JSValue, name: [*:0]const u8, buf: []u8): usize {
    const v = sgGetPropSafe(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (jsIsUndefined(v) || jsIsNull(v) || v.tag == JS_TAG_BOOL) return 0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) {
        sgClearExc(ctx);
        return 0;
    }
    defer JS_FreeCString(ctx, ptr);
    return sgLowerTrimLen(unsafe { ptr.?[0..len] }, buf);
}

fn sgGetNodeType(ctx: *JSContext, node: JSValue): i32 {
    if (!sgIsObj(node)) return 0;
    const nt = sgGetPropSafe(ctx, node, "nodeType");
    defer JS_FreeValue(ctx, nt);
    if (nt.tag != JS_TAG_INT && nt.tag != JS_TAG_FLOAT64) return 0;
    let res: i32 = 0;
    if (JS_ToInt32(ctx, &res, nt) < 0) {
        sgClearExc(ctx);
        return 0;
    }
    return res;
}

fn sgGetTagLowerLen(ctx: *JSContext, el: JSValue, buf: []u8): usize {
    const ln = sgGetPropSafe(ctx, el, "localName");
    if (!jsIsUndefined(ln) && !jsIsNull(ln) && JS_ToBool(ctx, ln) > 0) {
        defer JS_FreeValue(ctx, ln);
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, ln, 0);
        if (ptr != null) {
            defer JS_FreeCString(ctx, ptr);
            return sgLowerTrimLen(unsafe { ptr.?[0..len] }, buf);
        }
        sgClearExc(ctx);
    } else {
        JS_FreeValue(ctx, ln);
    }
    const tn = sgGetPropSafe(ctx, el, "tagName");
    defer JS_FreeValue(ctx, tn);
    if (jsIsUndefined(tn) || jsIsNull(tn) || JS_ToBool(ctx, tn) <= 0) return 0;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, tn, 0);
    if (ptr == null) {
        sgClearExc(ctx);
        return 0;
    }
    defer JS_FreeCString(ctx, ptr);
    return sgLowerTrimLen(unsafe { ptr.?[0..len] }, buf);
}

fn sgHasAttribute(ctx: *JSContext, el: JSValue, attr_name: []const u8): bool {
    const fn_val = sgGetPropSafe(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    let args: [1]JSValue = [jsNewString(ctx, attr_name)];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, fn_val, el, 1, &args);
    if (jsIsException(res)) {
        sgClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn sgGetAttributeJs(ctx: *JSContext, el: JSValue, attr_name: []const u8): JSValue {
    const fn_val = sgGetPropSafe(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsNull();
    let args: [1]JSValue = [jsNewString(ctx, attr_name)];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, fn_val, el, 1, &args);
    if (jsIsException(res)) {
        sgClearExc(ctx);
        return jsNull();
    }
    return res;
}

fn sgGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!sgIsObj(arr)) return 0;
    const lv = sgGetPropSafe(ctx, arr, "length");
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) < 0) {
        sgClearExc(ctx);
        return 0;
    }
    if (n <= 0) return 0;
    return @as(u32, @intCast(n));
}

fn sgGetGcsFn(ctx: *JSContext): struct { win: JSValue, gcs: JSValue } {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const win = sgGetPropSafe(ctx, global, "window");
    if (!sgIsObj(win)) {
        JS_FreeValue(ctx, win);
        return { win: jsUndefined(), gcs: jsUndefined() };
    }
    const gcs = sgGetPropSafe(ctx, win, "getComputedStyle");
    if (!JS_IsFunction(ctx, gcs)) {
        JS_FreeValue(ctx, gcs);
        JS_FreeValue(ctx, win);
        return { win: jsUndefined(), gcs: jsUndefined() };
    }
    return { win: win, gcs: gcs };
}

fn sgCallGcs(ctx: *JSContext, gcs_fn: JSValue, win_obj: JSValue, el: JSValue): JSValue {
    if (!JS_IsFunction(ctx, gcs_fn)) return jsUndefined();
    let args: [1]JSValue = [el];
    const res = JS_Call(ctx, gcs_fn, win_obj, 1, &args);
    if (jsIsException(res)) {
        sgClearExc(ctx);
        return jsUndefined();
    }
    return res;
}

fn sgCssGetPropLowerLen(ctx: *JSContext, cs: JSValue, prop_kebab: []const u8, prop_camel: [*:0]const u8, buf: []u8): usize {
    if (!sgIsObj(cs)) return 0;
    const gpv = sgGetPropSafe(ctx, cs, "getPropertyValue");
    if (JS_IsFunction(ctx, gpv)) {
        defer JS_FreeValue(ctx, gpv);
        let args: [1]JSValue = [jsNewString(ctx, prop_kebab)];
        defer JS_FreeValue(ctx, args[0]);
        const res = JS_Call(ctx, gpv, cs, 1, &args);
        if (jsIsException(res)) {
            sgClearExc(ctx);
        } else {
            defer JS_FreeValue(ctx, res);
            if (!jsIsUndefined(res) && !jsIsNull(res) && JS_ToBool(ctx, res) > 0) {
                let len: usize = 0;
                const ptr = JS_ToCStringLen2(ctx, &len, res, 0);
                if (ptr != null) {
                    defer JS_FreeCString(ctx, ptr);
                    const n = sgLowerTrimLen(unsafe { ptr.?[0..len] }, buf);
                    if (n > 0) return n;
                } else {
                    sgClearExc(ctx);
                }
            }
        }
    } else {
        JS_FreeValue(ctx, gpv);
    }
    return sgGetPropLowerLen(ctx, cs, prop_camel, buf);
}

fn sgHasInlineDisplayNone(raw: []const u8): bool {
    let i: usize = 0;
    while (i < raw.len) {
        if (i == 0 || raw[i - 1] == ';') {
            while (i < raw.len && sgIsWs(raw[i])) : (i += 1) {}
            if (i + 7 <= raw.len && sgAsciiEqIgnoreCase(raw[i .. i + 7], "display")) {
                let j = i + 7;
                while (j < raw.len && sgIsWs(raw[j])) : (j += 1) {}
                if (j < raw.len && raw[j] == ':') {
                    j += 1;
                    while (j < raw.len && sgIsWs(raw[j])) : (j += 1) {}
                    if (j + 4 <= raw.len && sgAsciiEqIgnoreCase(raw[j .. j + 4], "none")) {
                        const after = j + 4;
                        if (after == raw.len) return true;
                        const c = raw[after];
                        const is_word = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
                        if (!is_word) return true;
                    }
                }
            }
        }
        i += 1;
    }
    return false;
}

// ============================================================================
// Core Functions
// ============================================================================

fn sgGetAssignedSlotInternal(ctx: *JSContext, node: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const find_fn = sgGetPropSafe(ctx, global, "__capsurf_findAssignedSlot");
    defer JS_FreeValue(ctx, find_fn);
    if (JS_IsFunction(ctx, find_fn)) {
        let args: [2]JSValue = [node, jsBool(true)];
        const slot = JS_Call(ctx, find_fn, global, 2, &args);
        if (!jsIsException(slot)) return slot;
        JS_FreeValue(ctx, slot);
        sgClearExc(ctx);
    }
    return sgGetPropSafe(ctx, node, "assignedSlot");
}

fn sgGetScrollParent(ctx: *JSContext, node: JSValue): JSValue {
    if (!sgIsObj(node)) return jsNull();
    const nt = sgGetNodeType(ctx, node);
    const pn = sgGetPropSafe(ctx, node, "parentNode");
    if (nt == 1 && sgIsObj(pn)) {
        const sr = sgGetPropSafe(ctx, pn, "_shadowRoot");
        const has_sr = JS_ToBool(ctx, sr) > 0;
        JS_FreeValue(ctx, sr);
        if (has_sr) {
            JS_FreeValue(ctx, pn);
            const slot = sgGetAssignedSlotInternal(ctx, node);
            if (JS_ToBool(ctx, slot) > 0) return slot;
            JS_FreeValue(ctx, slot);
            return jsNull();
        }
    }

    const pe = sgGetPropSafe(ctx, node, "parentElement");
    if (JS_ToBool(ctx, pe) > 0) {
        JS_FreeValue(ctx, pn);
        return pe;
    }
    JS_FreeValue(ctx, pe);

    if (sgIsObj(pn)) {
        const pnt = sgGetNodeType(ctx, pn);
        if (pnt == 11) {
            const phost = sgGetPropSafe(ctx, pn, "host");
            if (JS_ToBool(ctx, phost) > 0) {
                JS_FreeValue(ctx, pn);
                return phost;
            }
            JS_FreeValue(ctx, phost);
        }
        if (pnt == 1) {
            return pn;
        }
        const phost2 = sgGetPropSafe(ctx, pn, "host");
        if (JS_ToBool(ctx, phost2) > 0) {
            JS_FreeValue(ctx, pn);
            return phost2;
        }
        JS_FreeValue(ctx, phost2);
    }
    JS_FreeValue(ctx, pn);

    const nhost = sgGetPropSafe(ctx, node, "host");
    if (JS_ToBool(ctx, nhost) > 0) return nhost;
    JS_FreeValue(ctx, nhost);
    return jsNull();
}

fn sgIsHiddenInClosedDetails(ctx: *JSContext, node: JSValue): bool {
    if (!sgIsObj(node)) return false;
    let child = JS_DupValue(ctx, node);
    let p = sgGetPropSafe(ctx, child, "parentNode");
    if (!sgIsObj(p)) {
        JS_FreeValue(ctx, p);
        p = sgGetPropSafe(ctx, child, "parentElement");
    }

    let tag_buf: [64]u8 = [0; 64];
    let ktag_buf: [64]u8 = [0; 64];
    while (sgIsObj(p) && sgGetNodeType(ctx, p) == 1) {
        const ptag_len = sgGetTagLowerLen(ctx, p, tag_buf[0..]);
        const is_details = std.mem.eql(u8, tag_buf[0..ptag_len], "details");
        if (is_details && !sgHasAttribute(ctx, p, "open")) {
            let first_summary = jsNull();
            let kids = sgGetPropSafe(ctx, p, "childNodes");
            if (!sgIsObj(kids)) {
                JS_FreeValue(ctx, kids);
                kids = sgGetPropSafe(ctx, p, "_children");
            }
            const klen = sgGetArrayLen(ctx, kids);
            let i: u32 = 0;
            while (i < klen) : (i += 1) {
                const k = JS_GetPropertyUint32(ctx, kids, i);
                if (jsIsException(k)) {
                    sgClearExc(ctx);
                    continue;
                }
                if (sgIsObj(k) && sgGetNodeType(ctx, k) == 1) {
                    const ktag_len = sgGetTagLowerLen(ctx, k, ktag_buf[0..]);
                    if (std.mem.eql(u8, ktag_buf[0..ktag_len], "summary")) {
                        first_summary = k;
                        break;
                    }
                }
                JS_FreeValue(ctx, k);
            }
            JS_FreeValue(ctx, kids);
            const is_first = sgIsSameObj(child, first_summary);
            JS_FreeValue(ctx, first_summary);
            if (!is_first) {
                JS_FreeValue(ctx, p);
                JS_FreeValue(ctx, child);
                return true;
            }
        }
        JS_FreeValue(ctx, child);
        child = p;
        p = sgGetPropSafe(ctx, child, "parentNode");
        if (!sgIsObj(p)) {
            JS_FreeValue(ctx, p);
            p = sgGetPropSafe(ctx, child, "parentElement");
        }
    }
    JS_FreeValue(ctx, p);
    JS_FreeValue(ctx, child);
    return false;
}

fn sgDocHasCssSheets(ctx: *JSContext): bool {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const doc = sgGetPropSafe(ctx, global, "document");
    defer JS_FreeValue(ctx, doc);
    if (!sgIsObj(doc)) return false;
    const qsa = sgGetPropSafe(ctx, doc, "querySelectorAll");
    defer JS_FreeValue(ctx, qsa);
    if (!JS_IsFunction(ctx, qsa)) return false;
    let args: [1]JSValue = [jsNewString(ctx, "style, link")];
    defer JS_FreeValue(ctx, args[0]);
    const res = JS_Call(ctx, qsa, doc, 1, &args);
    if (jsIsException(res)) {
        sgClearExc(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return sgGetArrayLen(ctx, res) > 0;
}

fn sgIsElementInlineOrJsDisplayNone(ctx: *JSContext, el: JSValue): bool {
    if (!sgIsObj(el) || sgGetNodeType(ctx, el) != 1) return false;
    if (sgIsHiddenInClosedDetails(ctx, el)) return true;

    let cur = JS_DupValue(ctx, el);
    let disp_buf: [32]u8 = [0; 32];
    while (sgIsObj(cur) && sgGetNodeType(ctx, cur) == 1) {
        const pn = sgGetPropSafe(ctx, cur, "parentNode");
        if (sgIsObj(pn)) {
            const sr = sgGetPropSafe(ctx, pn, "_shadowRoot");
            const has_sr = JS_ToBool(ctx, sr) > 0;
            JS_FreeValue(ctx, sr);
            if (has_sr) {
                const slot = sgGetAssignedSlotInternal(ctx, cur);
                const has_slot = JS_ToBool(ctx, slot) > 0;
                JS_FreeValue(ctx, slot);
                if (!has_slot) {
                    JS_FreeValue(ctx, pn);
                    JS_FreeValue(ctx, cur);
                    return true;
                }
            }
        }
        JS_FreeValue(ctx, pn);

        const dn = sgGetPropSafe(ctx, cur, "_displayNone");
        const is_dn = dn.tag == JS_TAG_BOOL && JS_ToBool(ctx, dn) > 0;
        JS_FreeValue(ctx, dn);
        if (is_dn) {
            JS_FreeValue(ctx, cur);
            return true;
        }

        const st = sgGetPropSafe(ctx, cur, "style");
        if (sgIsObj(st)) {
            const d_len = sgCssGetPropLowerLen(ctx, st, "display", "display", disp_buf[0..]);
            if (std.mem.eql(u8, disp_buf[0..d_len], "none")) {
                JS_FreeValue(ctx, st);
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        JS_FreeValue(ctx, st);

        const raw_style = sgGetAttributeJs(ctx, cur, "style");
        if (JS_ToBool(ctx, raw_style) > 0) {
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx, &slen, raw_style, 0);
            if (sptr != null) {
                const has_none = sgHasInlineDisplayNone(unsafe { sptr.?[0..slen] });
                JS_FreeCString(ctx, sptr);
                if (has_none) {
                    JS_FreeValue(ctx, raw_style);
                    JS_FreeValue(ctx, cur);
                    return true;
                }
            } else {
                sgClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, raw_style);

        const cs_cached = sgGetPropSafe(ctx, cur, "_computedStyle");
        if (sgIsObj(cs_cached)) {
            const cd_len = sgGetPropLowerLen(ctx, cs_cached, "display", disp_buf[0..]);
            if (std.mem.eql(u8, disp_buf[0..cd_len], "none")) {
                JS_FreeValue(ctx, cs_cached);
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        JS_FreeValue(ctx, cs_cached);

        const next = sgGetScrollParent(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn sgIsElementDisplayNone(ctx: *JSContext, el: JSValue): bool {
    if (!sgIsObj(el) || sgGetNodeType(ctx, el) != 1) return false;
    if (sgIsElementInlineOrJsDisplayNone(ctx, el)) return true;
    if (!sgDocHasCssSheets(ctx)) return false;

    const gcs_pair = sgGetGcsFn(ctx);
    defer JS_FreeValue(ctx, gcs_pair.win);
    defer JS_FreeValue(ctx, gcs_pair.gcs);
    if (!JS_IsFunction(ctx, gcs_pair.gcs)) return false;

    let cur = JS_DupValue(ctx, el);
    let disp_buf: [32]u8 = [0; 32];
    while (sgIsObj(cur) && sgGetNodeType(ctx, cur) == 1) {
        const cs = sgCallGcs(ctx, gcs_pair.gcs, gcs_pair.win, cur);
        if (sgIsObj(cs)) {
            const cd_len = sgCssGetPropLowerLen(ctx, cs, "display", "display", disp_buf[0..]);
            if (std.mem.eql(u8, disp_buf[0..cd_len], "none")) {
                JS_FreeValue(ctx, cs);
                JS_FreeValue(ctx, cur);
                return true;
            }
        }
        JS_FreeValue(ctx, cs);
        const next = sgGetScrollParent(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next;
    }
    JS_FreeValue(ctx, cur);
    return false;
}

fn sgGetBorderWidthPx(ctx: *JSContext, el: JSValue, side: []const u8): f64 {
    if (!sgIsObj(el) || sgGetNodeType(ctx, el) != 1 || sgIsElementDisplayNone(ctx, el)) return 0.0;
    const gcs_pair = sgGetGcsFn(ctx);
    defer JS_FreeValue(ctx, gcs_pair.win);
    defer JS_FreeValue(ctx, gcs_pair.gcs);
    if (!JS_IsFunction(ctx, gcs_pair.gcs)) return 0.0;

    const cs = sgCallGcs(ctx, gcs_pair.gcs, gcs_pair.win, el);
    defer JS_FreeValue(ctx, cs);
    if (!sgIsObj(cs)) return 0.0;

    let disp_buf: [32]u8 = [0; 32];
    const disp_len = sgCssGetPropLowerLen(ctx, cs, "display", "display", disp_buf[0..]);
    if (std.mem.eql(u8, disp_buf[0..disp_len], "contents")) return 0.0;

    const gpv = sgGetPropSafe(ctx, cs, "getPropertyValue");
    defer JS_FreeValue(ctx, gpv);
    if (!JS_IsFunction(ctx, gpv)) return 0.0;

    let style_key_buf: [32]u8 = [0; 32];
    let width_key_buf: [32]u8 = [0; 32];
    const side_len: usize = @min(side.len, @as(usize, 10));
    @memcpy(style_key_buf[0..7], "border-");
    @memcpy(style_key_buf[7 .. 7 + side_len], side[0..side_len]);
    @memcpy(style_key_buf[7 + side_len .. 7 + side_len + 6], "-style");
    const style_key = style_key_buf[0 .. 7 + side_len + 6];

    @memcpy(width_key_buf[0..7], "border-");
    @memcpy(width_key_buf[7 .. 7 + side_len], side[0..side_len]);
    @memcpy(width_key_buf[7 + side_len .. 7 + side_len + 6], "-width");
    const width_key = width_key_buf[0 .. 7 + side_len + 6];

    let s_args: [1]JSValue = [jsNewString(ctx, style_key)];
    defer JS_FreeValue(ctx, s_args[0]);
    const bs_val = JS_Call(ctx, gpv, cs, 1, &s_args);
    if (jsIsException(bs_val)) {
        sgClearExc(ctx);
    } else {
        defer JS_FreeValue(ctx, bs_val);
        let bs_buf: [32]u8 = [0; 32];
        let bs_len: usize = 0;
        const bs_ptr = JS_ToCStringLen2(ctx, &bs_len, bs_val, 0);
        if (bs_ptr != null) {
            const bs_str = sgLowerTrimInto(unsafe { bs_ptr.?[0..bs_len] }, bs_buf[0..]);
            JS_FreeCString(ctx, bs_ptr);
            if (std.mem.eql(u8, bs_str, "none") || std.mem.eql(u8, bs_str, "hidden")) return 0.0;
        } else {
            sgClearExc(ctx);
        }
    }

    let w_args: [1]JSValue = [jsNewString(ctx, width_key)];
    defer JS_FreeValue(ctx, w_args[0]);
    const bw_val = JS_Call(ctx, gpv, cs, 1, &w_args);
    if (jsIsException(bw_val)) {
        sgClearExc(ctx);
        return 0.0;
    }
    defer JS_FreeValue(ctx, bw_val);
    let bw_buf: [64]u8 = [0; 64];
    let bw_len: usize = 0;
    const bw_ptr = JS_ToCStringLen2(ctx, &bw_len, bw_val, 0);
    if (bw_ptr == null) {
        sgClearExc(ctx);
        return 0.0;
    }
    defer JS_FreeCString(ctx, bw_ptr);
    const bw_str = sgLowerTrimInto(unsafe { bw_ptr.?[0..bw_len] }, bw_buf[0..]);
    if (std.mem.eql(u8, bw_str, "thin")) return 1.0;
    if (std.mem.eql(u8, bw_str, "medium")) return 3.0;
    if (std.mem.eql(u8, bw_str, "thick")) return 5.0;
    const n = sgParseFloatPrefix(bw_str);
    if (!std.math.isNan(n) && n > 0.0) return n;
    return 0.0;
}

fn sgGetComputedPositionBuf(ctx: *JSContext, el: JSValue, buf: []u8): []const u8 {
    if (!sgIsObj(el) || sgGetNodeType(ctx, el) != 1) return "static";
    const st = sgGetPropSafe(ctx, el, "style");
    if (sgIsObj(st)) {
        const p_len = sgCssGetPropLowerLen(ctx, st, "position", "position", buf);
        if (p_len > 0) {
            JS_FreeValue(ctx, st);
            return buf[0..p_len];
        }
    }
    JS_FreeValue(ctx, st);

    const gcs_pair = sgGetGcsFn(ctx);
    defer JS_FreeValue(ctx, gcs_pair.win);
    defer JS_FreeValue(ctx, gcs_pair.gcs);
    if (JS_IsFunction(ctx, gcs_pair.gcs)) {
        const cs = sgCallGcs(ctx, gcs_pair.gcs, gcs_pair.win, el);
        defer JS_FreeValue(ctx, cs);
        if (sgIsObj(cs)) {
            const cp_len = sgCssGetPropLowerLen(ctx, cs, "position", "position", buf);
            if (cp_len > 0) return buf[0..cp_len];
        }
    }
    return "static";
}

fn sgIsOverflowClipKeyword(s: []const u8): bool {
    return std.mem.eql(u8, s, "hidden") || std.mem.eql(u8, s, "clip") || std.mem.eql(u8, s, "scroll") || std.mem.eql(u8, s, "auto");
}

fn sgIsScrollClipKeyword(s: []const u8): bool {
    return std.mem.eql(u8, s, "hidden") || std.mem.eql(u8, s, "scroll") || std.mem.eql(u8, s, "auto");
}

fn sgIsOverflowClipped(ctx: *JSContext, el: JSValue): bool {
    if (!sgIsObj(el) || sgGetNodeType(ctx, el) != 1) return false;
    const gcs_pair = sgGetGcsFn(ctx);
    defer JS_FreeValue(ctx, gcs_pair.win);
    defer JS_FreeValue(ctx, gcs_pair.gcs);
    if (!JS_IsFunction(ctx, gcs_pair.gcs)) return false;
    const cs = sgCallGcs(ctx, gcs_pair.gcs, gcs_pair.win, el);
    defer JS_FreeValue(ctx, cs);
    if (!sgIsObj(cs)) return false;

    let ox_buf: [32]u8 = [0; 32];
    let oy_buf: [32]u8 = [0; 32];
    let ox_len = sgCssGetPropLowerLen(ctx, cs, "overflow-x", "overflowX", ox_buf[0..]);
    if (ox_len == 0) ox_len = sgCssGetPropLowerLen(ctx, cs, "overflow", "overflow", ox_buf[0..]);
    let oy_len = sgCssGetPropLowerLen(ctx, cs, "overflow-y", "overflowY", oy_buf[0..]);
    if (oy_len == 0) oy_len = sgCssGetPropLowerLen(ctx, cs, "overflow", "overflow", oy_buf[0..]);
    return sgIsOverflowClipKeyword(ox_buf[0..ox_len]) || sgIsOverflowClipKeyword(oy_buf[0..oy_len]);
}

fn sgGetOrigGbrOrFallback(ctx: *JSContext, el: JSValue, orig_gbr: JSValue): JSValue {
    if (JS_IsFunction(ctx, orig_gbr)) {
        let dummy0: [1]JSValue = [jsUndefined()];
        const res = JS_Call(ctx, orig_gbr, el, 0, unsafe { @ptrCast(&dummy0[0]) });
        if (jsIsException(res)) {
            sgClearExc(ctx);
            return jsNull();
        }
        return res;
    }
    const gbr = sgGetPropSafe(ctx, el, "getBoundingClientRect");
    defer JS_FreeValue(ctx, gbr);
    if (JS_IsFunction(ctx, gbr)) {
        let dummy1: [1]JSValue = [jsUndefined()];
        const res = JS_Call(ctx, gbr, el, 0, unsafe { @ptrCast(&dummy1[0]) });
        if (jsIsException(res)) {
            sgClearExc(ctx);
            return jsNull();
        }
        return res;
    }
    return jsNull();
}

fn sgResolveOrigGbr(ctx: *JSContext, arg_fn: JSValue): JSValue {
    if (JS_IsFunction(ctx, arg_fn)) return JS_DupValue(ctx, arg_fn);
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);
    const g = sgGetPropSafe(ctx, global, "__capsurf_origGetBoundingClientRect");
    if (JS_IsFunction(ctx, g)) return g;
    JS_FreeValue(ctx, g);
    return jsUndefined();
}

fn sgGetDocRectForScroll(ctx: *JSContext, el: JSValue, check_css: bool, orig_gbr: JSValue): SgRect {
    if (!sgIsObj(el) || sgGetNodeType(ctx, el) != 1) {
        return SgRect{ valid: false, x: 0, y: 0, width: 0, height: 0, right: 0, bottom: 0 };
    }
    const r = sgGetOrigGbrOrFallback(ctx, el, orig_gbr);
    if (sgIsObj(r)) {
        const rx = sgGetPropF64OrZero(ctx, r, "x");
        const ry = sgGetPropF64OrZero(ctx, r, "y");
        const rw = sgGetPropF64OrZero(ctx, r, "width");
        const rh = sgGetPropF64OrZero(ctx, r, "height");
        JS_FreeValue(ctx, r);
        if (rw > 0.0 || rh > 0.0 || rx != 0.0 || ry != 0.0) {
            return SgRect{ valid: true, x: rx, y: ry, width: rw, height: rh, right: rx + rw, bottom: ry + rh };
        }
    } else {
        JS_FreeValue(ctx, r);
    }

    let w: f64 = 0.0;
    let h: f64 = 0.0;
    let x: f64 = 0.0;
    let y: f64 = 0.0;
    let has_inline_left = false;
    let has_inline_top = false;

    const st = sgGetPropSafe(ctx, el, "style");
    if (sgIsObj(st)) {
        const sw = sgGetPropSafe(ctx, st, "width");
        if (JS_ToBool(ctx, sw) > 0) w = sgJsParseFloatOrZero(ctx, sw);
        JS_FreeValue(ctx, sw);

        const sh = sgGetPropSafe(ctx, st, "height");
        if (JS_ToBool(ctx, sh) > 0) h = sgJsParseFloatOrZero(ctx, sh);
        JS_FreeValue(ctx, sh);

        const sl = sgGetPropSafe(ctx, st, "left");
        if (JS_ToBool(ctx, sl) > 0) {
            has_inline_left = true;
            x = sgJsParseFloatOrZero(ctx, sl);
        }
        JS_FreeValue(ctx, sl);

        const s_top = sgGetPropSafe(ctx, st, "top");
        if (JS_ToBool(ctx, s_top) > 0) {
            has_inline_top = true;
            y = sgJsParseFloatOrZero(ctx, s_top);
        }
        JS_FreeValue(ctx, s_top);
    }
    JS_FreeValue(ctx, st);

    let has_style_attr = false;
    if (!check_css) {
        const attr_s = sgGetAttributeJs(ctx, el, "style");
        has_style_attr = JS_ToBool(ctx, attr_s) > 0;
        JS_FreeValue(ctx, attr_s);
    }

    if (check_css || has_style_attr) {
        const gcs_pair = sgGetGcsFn(ctx);
        defer JS_FreeValue(ctx, gcs_pair.win);
        defer JS_FreeValue(ctx, gcs_pair.gcs);
        if (JS_IsFunction(ctx, gcs_pair.gcs)) {
            const cs = sgCallGcs(ctx, gcs_pair.gcs, gcs_pair.win, el);
            defer JS_FreeValue(ctx, cs);
            if (sgIsObj(cs)) {
                let tmp_buf: [64]u8 = [0; 64];
                if (w == 0.0) {
                    const cw_len = sgGetPropLowerLen(ctx, cs, "width", tmp_buf[0..]);
                    if (cw_len > 0 && !std.mem.eql(u8, tmp_buf[0..cw_len], "auto")) w = sgParseFloatOrZero(tmp_buf[0..cw_len]);
                }
                if (h == 0.0) {
                    const ch_len = sgGetPropLowerLen(ctx, cs, "height", tmp_buf[0..]);
                    if (ch_len > 0 && !std.mem.eql(u8, tmp_buf[0..ch_len], "auto")) h = sgParseFloatOrZero(tmp_buf[0..ch_len]);
                }
                if (!has_inline_left) {
                    const cl_len = sgGetPropLowerLen(ctx, cs, "left", tmp_buf[0..]);
                    if (cl_len > 0 && !std.mem.eql(u8, tmp_buf[0..cl_len], "auto")) x = sgParseFloatOrZero(tmp_buf[0..cl_len]);
                }
                if (!has_inline_top) {
                    const ct_len = sgGetPropLowerLen(ctx, cs, "top", tmp_buf[0..]);
                    if (ct_len > 0 && !std.mem.eql(u8, tmp_buf[0..ct_len], "auto")) y = sgParseFloatOrZero(tmp_buf[0..ct_len]);
                }
            }
        }
    }

    if (w > 0.0 || h > 0.0) {
        return SgRect{ valid: true, x: x, y: y, width: w, height: h, right: x + w, bottom: y + h };
    }
    return SgRect{ valid: false, x: 0, y: 0, width: 0, height: 0, right: 0, bottom: 0 };
}

fn sgRectToJs(ctx: *JSContext, r: SgRect): JSValue {
    if (!r.valid) return jsNull();
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "x", jsFloat(r.x));
    * = JS_SetPropertyStr(ctx, obj, "y", jsFloat(r.y));
    * = JS_SetPropertyStr(ctx, obj, "width", jsFloat(r.width));
    * = JS_SetPropertyStr(ctx, obj, "height", jsFloat(r.height));
    * = JS_SetPropertyStr(ctx, obj, "right", jsFloat(r.right));
    * = JS_SetPropertyStr(ctx, obj, "bottom", jsFloat(r.bottom));
    return obj;
}

fn sgReadScrollContainerFlags(ctx: *JSContext, gcs_fn: JSValue, win_obj: JSValue, el: JSValue): SgScrollContainerFlags {
    let flags = SgScrollContainerFlags{
        is_scroll_container: false,
        start_x_is_right: false,
        start_y_is_bottom: false,
    };
    if (!JS_IsFunction(ctx, gcs_fn)) return flags;
    const cs = sgCallGcs(ctx, gcs_fn, win_obj, el);
    defer JS_FreeValue(ctx, cs);
    if (!sgIsObj(cs)) return flags;

    let ox_buf: [32]u8 = [0; 32];
    let oy_buf: [32]u8 = [0; 32];
    let wm_buf: [32]u8 = [0; 32];
    let dir_buf: [16]u8 = [0; 16];

    let ox_len = sgGetPropLowerLen(ctx, cs, "overflowX", ox_buf[0..]);
    if (ox_len == 0) ox_len = sgGetPropLowerLen(ctx, cs, "overflow", ox_buf[0..]);
    const ox = if (ox_len > 0) ox_buf[0..ox_len] else "visible";

    let oy_len = sgGetPropLowerLen(ctx, cs, "overflowY", oy_buf[0..]);
    if (oy_len == 0) oy_len = sgGetPropLowerLen(ctx, cs, "overflow", oy_buf[0..]);
    const oy = if (oy_len > 0) oy_buf[0..oy_len] else "visible";

    flags.is_scroll_container = sgIsOverflowClipKeyword(ox) || sgIsOverflowClipKeyword(oy);

    const wm_len = sgGetPropLowerLen(ctx, cs, "writingMode", wm_buf[0..]);
    const wm = if (wm_len > 0) wm_buf[0..wm_len] else "horizontal-tb";
    const dir_len = sgGetPropLowerLen(ctx, cs, "direction", dir_buf[0..]);
    const dir = if (dir_len > 0) dir_buf[0..dir_len] else "ltr";

    const is_vert = std.mem.startsWith(u8, wm, "vertical") || std.mem.startsWith(u8, wm, "sideways");
    flags.start_x_is_right = (std.mem.eql(u8, dir, "rtl") && !is_vert) ||
        std.mem.eql(u8, wm, "vertical-rl") ||
        std.mem.eql(u8, wm, "sideways-rl");
    flags.start_y_is_bottom = std.mem.eql(u8, dir, "rtl") && is_vert;
    return flags;
}

fn sgWalkRootScroll(ctx: *JSContext, st: *SgRootScrollState, gcs_fn: JSValue, win_obj: JSValue, orig_gbr: JSValue, parent: JSValue) {
    const kids = sgGetPropSafe(ctx, parent, "children");
    defer JS_FreeValue(ctx, kids);
    const klen = sgGetArrayLen(ctx, kids);
    let i: u32 = 0;
    let tag_buf: [64]u8 = [0; 64];
    let tmp_buf: [32]u8 = [0; 32];
    while (i < klen) : (i += 1) {
        const child = JS_GetPropertyUint32(ctx, kids, i);
        if (jsIsException(child)) {
            sgClearExc(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, child);
        if (!sgIsObj(child) || sgGetNodeType(ctx, child) != 1) continue;

        const tag_len = sgGetTagLowerLen(ctx, child, tag_buf[0..]);
        const tag = tag_buf[0..tag_len];
        if (std.mem.eql(u8, tag, "head") || std.mem.eql(u8, tag, "style") ||
            std.mem.eql(u8, tag, "script") || std.mem.eql(u8, tag, "meta") ||
            std.mem.eql(u8, tag, "link") || std.mem.eql(u8, tag, "title") ||
            std.mem.eql(u8, tag, "template"))
        {
            continue;
        }
        if (sgIsElementInlineOrJsDisplayNone(ctx, child)) continue;

        let is_fixed = false;
        let clipped = false;
        let has_inline_pos_or_overflow = false;
        const inline_style = sgGetAttributeJs(ctx, child, "style");
        if (JS_ToBool(ctx, inline_style) > 0) {
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx, &slen, inline_style, 0);
            if (sptr != null) {
                const sslice = unsafe { sptr.?[0..slen] };
                has_inline_pos_or_overflow = sgAsciiContainsIgnoreCase(sslice, "position") ||
                    sgAsciiContainsIgnoreCase(sslice, "overflow");
                JS_FreeCString(ctx, sptr);
            } else {
                sgClearExc(ctx);
            }
        }
        JS_FreeValue(ctx, inline_style);

        if ((st.has_fixed_or_overflow_css || has_inline_pos_or_overflow) && JS_IsFunction(ctx, gcs_fn)) {
            const cs = sgCallGcs(ctx, gcs_fn, win_obj, child);
            if (sgIsObj(cs)) {
                const pos_len = sgCssGetPropLowerLen(ctx, cs, "position", "position", tmp_buf[0..]);
                if (std.mem.eql(u8, tmp_buf[0..pos_len], "fixed")) is_fixed = true;
                let ox_len = sgCssGetPropLowerLen(ctx, cs, "overflow-x", "overflowX", tmp_buf[0..]);
                if (ox_len == 0) ox_len = sgCssGetPropLowerLen(ctx, cs, "overflow", "overflow", tmp_buf[0..]);
                const ox_clip = sgIsOverflowClipKeyword(tmp_buf[0..ox_len]);
                let oy_len = sgCssGetPropLowerLen(ctx, cs, "overflow-y", "overflowY", tmp_buf[0..]);
                if (oy_len == 0) oy_len = sgCssGetPropLowerLen(ctx, cs, "overflow", "overflow", tmp_buf[0..]);
                const oy_clip = sgIsOverflowClipKeyword(tmp_buf[0..oy_len]);
                if (ox_clip || oy_clip) clipped = true;
                if (st.is_doc_el && std.mem.eql(u8, tag, "body") && !st.el_is_scroll_container) {
                    clipped = false;
                }
            }
            JS_FreeValue(ctx, cs);
        }

        if (is_fixed) continue;
        if (!std.mem.eql(u8, tag, "br") && !std.mem.eql(u8, tag, "wbr")) {
            const cr = sgGetDocRectForScroll(ctx, child, st.has_fixed_or_overflow_css, orig_gbr);
            if (cr.valid) {
                const rel_right = cr.right - st.origin_x;
                const rel_bottom = cr.bottom - st.origin_y;
                if (rel_right > st.max_w) st.max_w = rel_right;
                if (rel_bottom > st.max_h) st.max_h = rel_bottom;
            }
        }
        if (!clipped) {
            sgWalkRootScroll(ctx, st, gcs_fn, win_obj, orig_gbr, child);
        }
    }
}

fn sgCollectRootScrollExtents(ctx: *JSContext, root_el: JSValue, is_doc_el: bool, orig_gbr_arg: JSValue): JSValue {
    const global = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global);

    const win = sgGetPropSafe(ctx, global, "window");
    defer JS_FreeValue(ctx, win);

    let vw: f64 = 1280.0;
    let vh: f64 = 720.0;
    if (sgIsObj(win)) {
        const w_iw = sgGetPropF64OrZero(ctx, win, "innerWidth");
        const w_ih = sgGetPropF64OrZero(ctx, win, "innerHeight");
        if (w_iw > 0.0) vw = w_iw;
        if (w_ih > 0.0) vh = w_ih;
    }

    // Native fast-path & cache check
    const native_fn = sgGetPropSafe(ctx, global, "__capsurf_get_root_scroll_size");
    defer JS_FreeValue(ctx, native_fn);
    const nid_val = sgGetPropSafe(ctx, root_el, "_nid");
    const has_nid = nid_val.tag == JS_TAG_INT || nid_val.tag == JS_TAG_FLOAT64;
    let nid_num: f64 = 0.0;
    if (has_nid) {
        * = JS_ToFloat64(ctx, &nid_num, nid_val);
    }
    JS_FreeValue(ctx, nid_val);

    if (JS_IsFunction(ctx, native_fn) && has_nid) {
        const epoch = sgGetPropF64OrZero(ctx, global, "__capsurf_domMutationEpoch");
        const root_style_attr = sgGetAttributeJs(ctx, root_el, "style");
        defer JS_FreeValue(ctx, root_style_attr);
        let rsa_len: usize = 0;
        let rsa_slice: []const u8 = "";
        let rsa_ptr: [*]const u8!? = null;
        if (JS_ToBool(ctx, root_style_attr) > 0) {
            rsa_ptr = JS_ToCStringLen2(ctx, &rsa_len, root_style_attr, 0);
            if (rsa_ptr != null) {
                rsa_slice = unsafe { rsa_ptr.?[0..rsa_len] };
            } else {
                sgClearExc(ctx);
            }
        }
        defer {
            if (rsa_ptr != null) JS_FreeCString(ctx, rsa_ptr);
        }

        const cache = sgGetPropSafe(ctx, global, "__capsurf_rootScrollCache");
        if (sgIsObj(cache)) {
            const c_epoch = sgGetPropF64OrZero(ctx, cache, "epoch");
            const c_vw = sgGetPropF64OrZero(ctx, cache, "vw");
            const c_vh = sgGetPropF64OrZero(ctx, cache, "vh");
            const c_nid = sgGetPropF64OrZero(ctx, cache, "nid");
            const c_doc_v = sgGetPropSafe(ctx, cache, "isDocEl");
            const c_doc = JS_ToBool(ctx, c_doc_v) > 0;
            JS_FreeValue(ctx, c_doc_v);
            const c_sa = sgGetPropSafe(ctx, cache, "styleAttr");
            let c_sa_match = false;
            let csa_len: usize = 0;
            const csa_ptr = JS_ToCStringLen2(ctx, &csa_len, c_sa, 0);
            if (csa_ptr != null) {
                c_sa_match = std.mem.eql(u8, unsafe { csa_ptr.?[0..csa_len] }, rsa_slice);
                JS_FreeCString(ctx, csa_ptr);
            } else {
                sgClearExc(ctx);
            }
            JS_FreeValue(ctx, c_sa);

            if (c_epoch == epoch && c_vw == vw && c_vh == vh && c_nid == nid_num && c_doc == is_doc_el && c_sa_match) {
                const cached_res = sgGetPropSafe(ctx, cache, "res");
                JS_FreeValue(ctx, cache);
                return cached_res;
            }
        }
        JS_FreeValue(ctx, cache);

        let n_args: [2]JSValue = [jsFloat(nid_num), jsInt(if (is_doc_el) 1 else 0)];
        const native_res = JS_Call(ctx, native_fn, global, 2, &n_args);
        if (jsIsException(native_res)) {
            sgClearExc(ctx);
        } else if (sgIsObj(native_res)) {
            const nw_v = sgGetPropSafe(ctx, native_res, "width");
            const nh_v = sgGetPropSafe(ctx, native_res, "height");
            const nw_ok = nw_v.tag == JS_TAG_INT || nw_v.tag == JS_TAG_FLOAT64;
            const nh_ok = nh_v.tag == JS_TAG_INT || nh_v.tag == JS_TAG_FLOAT64;
            JS_FreeValue(ctx, nw_v);
            JS_FreeValue(ctx, nh_v);
            if (nw_ok && nh_ok) {
                const new_cache = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, new_cache, "epoch", jsFloat(epoch));
                * = JS_SetPropertyStr(ctx, new_cache, "vw", jsFloat(vw));
                * = JS_SetPropertyStr(ctx, new_cache, "vh", jsFloat(vh));
                * = JS_SetPropertyStr(ctx, new_cache, "nid", jsFloat(nid_num));
                * = JS_SetPropertyStr(ctx, new_cache, "isDocEl", jsBool(is_doc_el));
                * = JS_SetPropertyStr(ctx, new_cache, "styleAttr", jsNewString(ctx, rsa_slice));
                * = JS_SetPropertyStr(ctx, new_cache, "res", JS_DupValue(ctx, native_res));
                * = JS_SetPropertyStr(ctx, global, "__capsurf_rootScrollCache", new_cache);
                return native_res;
            }
            JS_FreeValue(ctx, native_res);
        } else {
            JS_FreeValue(ctx, native_res);
        }
    }

    let origin_x: f64 = 0.0;
    let origin_y: f64 = 0.0;
    let max_w: f64 = vw;
    let max_h: f64 = vh;

    const has_doc_sheets = sgDocHasCssSheets(ctx);
    let has_fixed_or_overflow_css = false;
    if (has_doc_sheets) {
        const doc = sgGetPropSafe(ctx, global, "document");
        defer JS_FreeValue(ctx, doc);
        const qsa = sgGetPropSafe(ctx, doc, "querySelectorAll");
        defer JS_FreeValue(ctx, qsa);
        if (JS_IsFunction(ctx, qsa)) {
            let l_args: [1]JSValue = [jsNewString(ctx, "link")];
            const links = JS_Call(ctx, qsa, doc, 1, &l_args);
            JS_FreeValue(ctx, l_args[0]);
            if (jsIsException(links)) {
                sgClearExc(ctx);
            } else {
                const llen = sgGetArrayLen(ctx, links);
                let li: u32 = 0;
                while (li < llen) : (li += 1) {
                    const lk = JS_GetPropertyUint32(ctx, links, li);
                    if (jsIsException(lk)) {
                        sgClearExc(ctx);
                        continue;
                    }
                    const rel = sgGetAttributeJs(ctx, lk, "rel");
                    JS_FreeValue(ctx, lk);
                    if (JS_ToBool(ctx, rel) > 0) {
                        let rlen: usize = 0;
                        const rptr = JS_ToCStringLen2(ctx, &rlen, rel, 0);
                        if (rptr != null) {
                            const has_ss = sgAsciiContainsIgnoreCase(unsafe { rptr.?[0..rlen] }, "stylesheet");
                            JS_FreeCString(ctx, rptr);
                            if (has_ss) {
                                has_fixed_or_overflow_css = true;
                                JS_FreeValue(ctx, rel);
                                break;
                            }
                        } else {
                            sgClearExc(ctx);
                        }
                    }
                    JS_FreeValue(ctx, rel);
                }
                JS_FreeValue(ctx, links);
            }

            if (!has_fixed_or_overflow_css) {
                let s_args: [1]JSValue = [jsNewString(ctx, "style")];
                const sts = JS_Call(ctx, qsa, doc, 1, &s_args);
                JS_FreeValue(ctx, s_args[0]);
                if (jsIsException(sts)) {
                    sgClearExc(ctx);
                } else {
                    const slen = sgGetArrayLen(ctx, sts);
                    let si: u32 = 0;
                    while (si < slen) : (si += 1) {
                        const st_el = JS_GetPropertyUint32(ctx, sts, si);
                        if (jsIsException(st_el)) {
                            sgClearExc(ctx);
                            continue;
                        }
                        const tc = sgGetPropSafe(ctx, st_el, "textContent");
                        JS_FreeValue(ctx, st_el);
                        if (JS_ToBool(ctx, tc) > 0) {
                            let tlen: usize = 0;
                            const tptr = JS_ToCStringLen2(ctx, &tlen, tc, 0);
                            if (tptr != null) {
                                const tslice = unsafe { tptr.?[0..tlen] };
                                const hit = sgAsciiContainsIgnoreCase(tslice, "fixed") || sgAsciiContainsIgnoreCase(tslice, "overflow");
                                JS_FreeCString(ctx, tptr);
                                if (hit) {
                                    has_fixed_or_overflow_css = true;
                                    JS_FreeValue(ctx, tc);
                                    break;
                                }
                            } else {
                                sgClearExc(ctx);
                            }
                        }
                        JS_FreeValue(ctx, tc);
                    }
                    JS_FreeValue(ctx, sts);
                }
            }
        }
    }

    const orig_gbr = sgResolveOrigGbr(ctx, orig_gbr_arg);
    defer JS_FreeValue(ctx, orig_gbr);

    const rr = sgGetDocRectForScroll(ctx, root_el, has_doc_sheets, orig_gbr);
    if (rr.valid) {
        origin_x = rr.x;
        origin_y = rr.y;
        if (is_doc_el) {
            if (rr.width > max_w) max_w = sgMathRound(rr.width);
            if (rr.height > max_h) max_h = sgMathRound(rr.height);
        } else {
            if (rr.width > 0.0) max_w = sgMathRound(rr.width);
            if (rr.height > 0.0) max_h = sgMathRound(rr.height);
        }
    }
    if (!is_doc_el && max_w < vw && origin_x == 0.0) max_w = vw;

    const rstyle = sgGetPropSafe(ctx, root_el, "style");
    if (sgIsObj(rstyle)) {
        const sh = sgGetPropSafe(ctx, rstyle, "height");
        if (JS_ToBool(ctx, sh) > 0) {
            const ph = sgJsParseFloatNaN(ctx, sh);
            if (!std.math.isNan(ph) && ph > max_h) max_h = ph;
        }
        JS_FreeValue(ctx, sh);

        const sw = sgGetPropSafe(ctx, rstyle, "width");
        if (JS_ToBool(ctx, sw) > 0) {
            const pw = sgJsParseFloatNaN(ctx, sw);
            if (!std.math.isNan(pw) && pw > max_w) max_w = pw;
        }
        JS_FreeValue(ctx, sw);
    }
    JS_FreeValue(ctx, rstyle);

    const gcs_pair = sgGetGcsFn(ctx);
    defer JS_FreeValue(ctx, gcs_pair.win);
    defer JS_FreeValue(ctx, gcs_pair.gcs);

    const sc_flags = sgReadScrollContainerFlags(ctx, gcs_pair.gcs, gcs_pair.win, root_el);

    let st = SgRootScrollState{
        origin_x: origin_x,
        origin_y: origin_y,
        max_w: max_w,
        max_h: max_h,
        has_fixed_or_overflow_css: has_fixed_or_overflow_css,
        is_doc_el: is_doc_el,
        el_is_scroll_container: sc_flags.is_scroll_container,
    };

    sgWalkRootScroll(ctx, &st, gcs_pair.gcs, gcs_pair.win, orig_gbr, root_el);

    const res = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, res, "width", jsFloat(sgMathRound(st.max_w)));
    * = JS_SetPropertyStr(ctx, res, "height", jsFloat(sgMathRound(st.max_h)));
    return res;
}

// ============================================================================
// computeElementScrollExtents Helpers
// ============================================================================

fn sgParseClipMargin(raw: []const u8): SgClipMargin {
    let out = SgClipMargin{ box_kind: 0, px: 0.0 };
    const s = sgTrimAscii(raw);
    if (s.len == 0) return out;

    let i: usize = 0;
    while (i < s.len) {
        while (i < s.len && sgIsWs(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        while (i < s.len && !sgIsWs(s[i])) : (i += 1) {}
        const tok = s[start..i];
        if (sgAsciiEqIgnoreCase(tok, "content-box")) {
            out.box_kind = 1;
        } else if (sgAsciiEqIgnoreCase(tok, "padding-box")) {
            out.box_kind = 0;
        } else if (sgAsciiEqIgnoreCase(tok, "border-box")) {
            out.box_kind = 2;
        } else {
            const v = sgParseFloatPrefix(tok);
            if (!std.math.isNan(v)) {
                out.px = if (v > 0.0) v else 0.0;
            }
        }
    }
    return out;
}

fn sgIsIdentChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

fn sgParseCssTransform2D(raw: []const u8): SgTransform2D {
    let out = SgTransform2D{
        valid: false,
        has_non_translate: false,
        a: 1.0,
        b: 0.0,
        c: 0.0,
        d: 1.0,
        e: 0.0,
        f: 0.0,
    };
    const s = sgTrimAscii(raw);
    if (s.len == 0 || sgAsciiEqIgnoreCase(s, "none")) return out;

    let pos: usize = 0;
    let matched = false;
    let name_buf: [32]u8 = [0; 32];
    let deg_buf: [64]u8 = [0; 64];

    while (pos < s.len) {
        // Find '('
        let lparen = pos;
        while (lparen < s.len && s[lparen] != '(') : (lparen += 1) {}
        if (lparen >= s.len) break;

        // Extract identifier immediately before '(' (skipping whitespace)
        let name_end = lparen;
        while (name_end > pos && sgIsWs(s[name_end - 1])) : (name_end -= 1) {}
        let name_start = name_end;
        while (name_start > pos && sgIsIdentChar(s[name_start - 1])) : (name_start -= 1) {}

        // Find matching ')'
        let rparen = lparen + 1;
        while (rparen < s.len && s[rparen] != ')') : (rparen += 1) {}
        if (rparen >= s.len) break;

        pos = rparen + 1;
        if (name_end == name_start) continue;

        matched = true;
        const name = sgLowerTrimInto(s[name_start..name_end], name_buf[0..]);
        const args_str = s[lparen + 1 .. rparen];

        // Parse comma-separated float args (up to 6)
        let args: [6]f64 = [0.0; 6];
        let argc: usize = 0;
        let ai: usize = 0;
        while (ai <= args_str.len && argc < 6) {
            let comma = ai;
            while (comma < args_str.len && args_str[comma] != ',') : (comma += 1) {}
            args[argc] = sgParseFloatOrZero(args_str[ai..comma]);
            argc += 1;
            if (comma >= args_str.len) break;
            ai = comma + 1;
        }

        let na: f64 = 1.0;
        let nb: f64 = 0.0;
        let nc: f64 = 0.0;
        let nd: f64 = 1.0;
        let ne: f64 = 0.0;
        let nf: f64 = 0.0;

        if (std.mem.eql(u8, name, "matrix") && argc >= 6) {
            out.has_non_translate = true;
            na = args[0];
            nb = args[1];
            nc = args[2];
            nd = args[3];
            ne = args[4];
            nf = args[5];
        } else if (std.mem.eql(u8, name, "translate") || std.mem.eql(u8, name, "translate3d")) {
            ne = if (argc > 0) args[0] else 0.0;
            nf = if (argc > 1) args[1] else 0.0;
        } else if (std.mem.eql(u8, name, "translatex")) {
            ne = if (argc > 0) args[0] else 0.0;
        } else if (std.mem.eql(u8, name, "translatey")) {
            nf = if (argc > 0) args[0] else 0.0;
        } else if (std.mem.eql(u8, name, "scale")) {
            out.has_non_translate = true;
            na = if (argc > 0 && sgTrimAscii(args_str).len > 0) args[0] else 1.0;
            nd = if (argc > 1) args[1] else na;
        } else if (std.mem.eql(u8, name, "scalex")) {
            out.has_non_translate = true;
            na = if (argc > 0 && sgTrimAscii(args_str).len > 0) args[0] else 1.0;
        } else if (std.mem.eql(u8, name, "scaley")) {
            out.has_non_translate = true;
            nd = if (argc > 0 && sgTrimAscii(args_str).len > 0) args[0] else 1.0;
        } else if (std.mem.eql(u8, name, "rotate")) {
            out.has_non_translate = true;
            const astr = sgLowerTrimInto(args_str, deg_buf[0..]);
            let rad = sgParseFloatOrZero(astr);
            if (!std.mem.endsWith(u8, astr, "rad")) {
                if (std.mem.endsWith(u8, astr, "turn")) {
                    rad = rad * 2.0 * std.math.pi;
                } else if (std.mem.endsWith(u8, astr, "grad")) {
                    rad = rad * std.math.pi / 200.0;
                } else {
                    rad = rad * std.math.pi / 180.0;
                }
            }
            const cs_v = @cos(rad);
            const sn_v = @sin(rad);
            na = cs_v;
            nb = sn_v;
            nc = -sn_v;
            nd = cs_v;
        } else {
            continue;
        }

        const ra = out.a * na + out.c * nb;
        const rb = out.b * na + out.d * nb;
        const rc = out.a * nc + out.c * nd;
        const rd = out.b * nc + out.d * nd;
        const re = out.a * ne + out.c * nf + out.e;
        const rf = out.b * ne + out.d * nf + out.f;
        out.a = ra;
        out.b = rb;
        out.c = rc;
        out.d = rd;
        out.e = re;
        out.f = rf;
    }

    if (!matched) return out;
    out.valid = true;
    return out;
}

fn sgGetKidsForScrollWalk(ctx: *JSContext, parent: JSValue): JSValue {
    let shadow = sgGetPropSafe(ctx, parent, "_shadowRoot");
    if (!sgIsObj(shadow)) {
        JS_FreeValue(ctx, shadow);
        shadow = sgGetPropSafe(ctx, parent, "shadowRoot");
    }
    if (sgIsObj(shadow)) {
        let sk = sgGetPropSafe(ctx, shadow, "children");
        if (sgGetArrayLen(ctx, sk) > 0) {
            JS_FreeValue(ctx, shadow);
            return sk;
        }
        JS_FreeValue(ctx, sk);
        sk = sgGetPropSafe(ctx, shadow, "_children");
        if (sgGetArrayLen(ctx, sk) > 0) {
            JS_FreeValue(ctx, shadow);
            return sk;
        }
        JS_FreeValue(ctx, sk);
        sk = sgGetPropSafe(ctx, shadow, "childNodes");
        if (sgGetArrayLen(ctx, sk) > 0) {
            JS_FreeValue(ctx, shadow);
            return sk;
        }
        JS_FreeValue(ctx, sk);
    }
    JS_FreeValue(ctx, shadow);
    return sgGetPropSafe(ctx, parent, "children");
}

fn sgWalkElementScroll(
    ctx: *JSContext,
    st: *SgScrollState,
    gcs_fn: JSValue,
    win_obj: JSValue,
    parent: JSValue,
    has_limit_r: bool,
    limit_r: f64,
    has_limit_b: bool,
    limit_b: f64,
    is_root_level: bool,
) {
    const all = sgGetKidsForScrollWalk(ctx, parent);
    defer JS_FreeValue(ctx, all);
    const alen = sgGetArrayLen(ctx, all);

    let accum_x: f64 = 0.0;
    let accum_y: f64 = 0.0;
    let i: u32 = 0;

    let ox_buf: [32]u8 = [0; 32];
    let oy_buf: [32]u8 = [0; 32];
    let ocm_buf: [64]u8 = [0; 64];

    while (i < alen) : (i += 1) {
        const child = JS_GetPropertyUint32(ctx, all, i);
        if (jsIsException(child)) {
            sgClearExc(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, child);
        if (!sgIsObj(child) || sgGetNodeType(ctx, child) != 1) continue;
        if (sgIsElementDisplayNone(ctx, child)) continue;

        const gbr = sgGetPropSafe(ctx, child, "getBoundingClientRect");
        let cr = jsNull();
        if (JS_IsFunction(ctx, gbr)) {
            let dummy2: [1]JSValue = [jsUndefined()];
            cr = JS_Call(ctx, gbr, child, 0, unsafe { @ptrCast(&dummy2[0]) });
            if (jsIsException(cr)) {
                sgClearExc(ctx);
                cr = jsNull();
            }
        }
        JS_FreeValue(ctx, gbr);
        defer JS_FreeValue(ctx, cr);

        const cr_is_obj = sgIsObj(cr);
        let cr_x: f64 = 0.0;
        let cr_y: f64 = 0.0;
        let cr_w: f64 = 0.0;
        let cr_h: f64 = 0.0;
        let cr_r: f64 = 0.0;
        let cr_b: f64 = 0.0;
        if (cr_is_obj) {
            cr_x = sgGetPropF64OrZero(ctx, cr, "x");
            cr_y = sgGetPropF64OrZero(ctx, cr, "y");
            cr_w = sgGetPropF64OrZero(ctx, cr, "width");
            cr_h = sgGetPropF64OrZero(ctx, cr, "height");
            cr_r = sgGetPropF64OrZero(ctx, cr, "right");
            cr_b = sgGetPropF64OrZero(ctx, cr, "bottom");
        }

        let child_w = cr_w;
        let child_h = cr_h;
        if (child_w == 0.0 || child_h == 0.0) {
            const cstyle = sgGetPropSafe(ctx, child, "style");
            if (sgIsObj(cstyle)) {
                if (child_w == 0.0) {
                    const sw = sgGetPropSafe(ctx, cstyle, "width");
                    if (JS_ToBool(ctx, sw) > 0) child_w = sgJsParseFloatOrZero(ctx, sw);
                    JS_FreeValue(ctx, sw);
                }
                if (child_h == 0.0) {
                    const sh = sgGetPropSafe(ctx, cstyle, "height");
                    if (JS_ToBool(ctx, sh) > 0) child_h = sgJsParseFloatOrZero(ctx, sh);
                    JS_FreeValue(ctx, sh);
                }
            }
            JS_FreeValue(ctx, cstyle);
        }

        const has_rect = st.parent_has_r && cr_is_obj && (cr_w > 0.0 || cr_h > 0.0 || cr_x != 0.0 || cr_y != 0.0);
        const rel_x = if (has_rect && cr_w > 0.0)
            (cr_x - st.parent_x - st.client_left + st.scroll_left)
        else if (is_root_level)
            accum_x
        else if (has_rect)
            (cr_x - st.parent_x - st.client_left + st.scroll_left)
        else
            accum_x;

        const rel_y = if (has_rect && cr_h > 0.0)
            (cr_y - st.parent_y - st.client_top + st.scroll_top)
        else if (is_root_level)
            accum_y
        else if (has_rect)
            (cr_y - st.parent_y - st.client_top + st.scroll_top)
        else
            accum_y;

        accum_x += child_w;
        accum_y += child_h;
        let r = rel_x + child_w;
        let b = rel_y + child_h;

        let child_cs = jsUndefined();
        if (JS_IsFunction(ctx, gcs_fn)) {
            child_cs = sgCallGcs(ctx, gcs_fn, win_obj, child);
            if (sgIsObj(child_cs)) {
                let tf_val = sgGetPropSafe(ctx, child_cs, "transform");
                if (jsIsUndefined(tf_val) || jsIsNull(tf_val) || JS_ToBool(ctx, tf_val) <= 0) {
                    JS_FreeValue(ctx, tf_val);
                    const gpv = sgGetPropSafe(ctx, child_cs, "getPropertyValue");
                    if (JS_IsFunction(ctx, gpv)) {
                        let targs: [1]JSValue = [jsNewString(ctx, "transform")];
                        tf_val = JS_Call(ctx, gpv, child_cs, 1, &targs);
                        JS_FreeValue(ctx, targs[0]);
                        if (jsIsException(tf_val)) {
                            sgClearExc(ctx);
                            tf_val = jsUndefined();
                        }
                    } else {
                        tf_val = jsUndefined();
                    }
                    JS_FreeValue(ctx, gpv);
                }

                if (JS_ToBool(ctx, tf_val) > 0) {
                    let tlen: usize = 0;
                    const tptr = JS_ToCStringLen2(ctx, &tlen, tf_val, 0);
                    if (tptr != null) {
                        const mat = sgParseCssTransform2D(unsafe { tptr.?[0..tlen] });
                        JS_FreeCString(ctx, tptr);
                        if (mat.valid && (mat.has_non_translate || !has_rect)) {
                            const ox = child_w * 0.5;
                            const oy = child_h * 0.5;
                            const tx_off = if (has_rect) 0.0 else mat.e;
                            const ty_off = if (has_rect) 0.0 else mat.f;
                            const cxs: [4]f64 = [0.0, child_w, 0.0, child_w];
                            const cys: [4]f64 = [0.0, 0.0, child_h, child_h];
                            let max_cx = -std.math.inf(f64);
                            let max_cy = -std.math.inf(f64);
                            let ci: usize = 0;
                            while (ci < 4) : (ci += 1) {
                                const lx = cxs[ci] - ox;
                                const ly = cys[ci] - oy;
                                const px = rel_x + ox + (mat.a * lx + mat.c * ly + tx_off);
                                const py = rel_y + oy + (mat.b * lx + mat.d * ly + ty_off);
                                if (px > max_cx) max_cx = px;
                                if (py > max_cy) max_cy = py;
                            }
                            if (max_cx > -std.math.inf(f64)) r = max_cx;
                            if (max_cy > -std.math.inf(f64)) b = max_cy;
                        }
                    } else {
                        sgClearExc(ctx);
                    }
                }
                JS_FreeValue(ctx, tf_val);
            }
        }
        defer JS_FreeValue(ctx, child_cs);

        const out_x = if (st.start_x_is_right) (rel_x >= st.client_w) else (r <= 0.0);
        const out_y = if (st.start_y_is_bottom) (rel_y >= st.client_h) else (b <= 0.0);
        const outside_start = st.el_is_scroll_container && (out_x || out_y);
        if (!outside_start) {
            if (has_limit_r && r > limit_r) r = limit_r;
            if (has_limit_b && b > limit_b) b = limit_b;
            if (r > st.max_right) st.max_right = r;
            if (b > st.max_bottom) st.max_bottom = b;
            if (st.start_x_is_right && rel_x < st.min_left) st.min_left = rel_x;
            if (st.start_y_is_bottom && rel_y < st.min_top) st.min_top = rel_y;
        }

        let next_has_limit_r = has_limit_r;
        let next_limit_r = limit_r;
        let next_has_limit_b = has_limit_b;
        let next_limit_b = limit_b;
        let scroll_clips_both = false;

        if (sgIsObj(child_cs)) {
            let ox_len = sgGetPropLowerLen(ctx, child_cs, "overflowX", ox_buf[0..]);
            if (ox_len == 0) ox_len = sgGetPropLowerLen(ctx, child_cs, "overflow", ox_buf[0..]);
            const ox = if (ox_len > 0) ox_buf[0..ox_len] else "visible";

            let oy_len = sgGetPropLowerLen(ctx, child_cs, "overflowY", oy_buf[0..]);
            if (oy_len == 0) oy_len = sgGetPropLowerLen(ctx, child_cs, "overflow", oy_buf[0..]);
            const oy = if (oy_len > 0) oy_buf[0..oy_len] else "visible";

            const clip_x = sgIsScrollClipKeyword(ox);
            const clip_y = sgIsScrollClipKeyword(oy);
            if (clip_x && clip_y) scroll_clips_both = true;

            if (clip_x) {
                const lim = rel_x + child_w;
                next_limit_r = if (!next_has_limit_r) lim else @min(next_limit_r, lim);
                next_has_limit_r = true;
            } else if (std.mem.eql(u8, ox, "clip") && st.parent_has_r && cr_is_obj) {
                const ocm_len = sgGetPropLowerLen(ctx, child_cs, "overflowClipMargin", ocm_buf[0..]);
                const ocm = sgParseClipMargin(if (ocm_len > 0) ocm_buf[0..ocm_len] else "0px");
                let edge = cr_r;
                if (ocm.box_kind == 0) {
                    edge = cr_r - sgGetBorderWidthPx(ctx, child, "right");
                } else if (ocm.box_kind == 1) {
                    const pr_v = sgGetPropSafe(ctx, child_cs, "paddingRight");
                    const pr_px = sgJsParseFloatOrZero(ctx, pr_v);
                    JS_FreeValue(ctx, pr_v);
                    edge = cr_r - sgGetBorderWidthPx(ctx, child, "right") - pr_px;
                }
                const clip_r = (edge + ocm.px) - st.parent_x - st.client_left + st.scroll_left;
                next_limit_r = if (!next_has_limit_r) clip_r else @min(next_limit_r, clip_r);
                next_has_limit_r = true;
            }

            if (clip_y) {
                const lim_b = rel_y + child_h;
                next_limit_b = if (!next_has_limit_b) lim_b else @min(next_limit_b, lim_b);
                next_has_limit_b = true;
            } else if (std.mem.eql(u8, oy, "clip") && st.parent_has_r && cr_is_obj) {
                const ocm_len_b = sgGetPropLowerLen(ctx, child_cs, "overflowClipMargin", ocm_buf[0..]);
                const ocm_b = sgParseClipMargin(if (ocm_len_b > 0) ocm_buf[0..ocm_len_b] else "0px");
                let edge_b = cr_b;
                if (ocm_b.box_kind == 0) {
                    edge_b = cr_b - sgGetBorderWidthPx(ctx, child, "bottom");
                } else if (ocm_b.box_kind == 1) {
                    const pb_v = sgGetPropSafe(ctx, child_cs, "paddingBottom");
                    const pb_px = sgJsParseFloatOrZero(ctx, pb_v);
                    JS_FreeValue(ctx, pb_v);
                    edge_b = cr_b - sgGetBorderWidthPx(ctx, child, "bottom") - pb_px;
                }
                const clip_b = (edge_b + ocm_b.px) - st.parent_y - st.client_top + st.scroll_top;
                next_limit_b = if (!next_has_limit_b) clip_b else @min(next_limit_b, clip_b);
                next_has_limit_b = true;
            }
        }

        if (!scroll_clips_both) {
            sgWalkElementScroll(ctx, st, gcs_fn, win_obj, child, next_has_limit_r, next_limit_r, next_has_limit_b, next_limit_b, false);
        }
    }
}

fn sgComputeElementScrollExtents(ctx: *JSContext, el: JSValue): JSValue {
    const cw = sgGetPropF64OrZero(ctx, el, "clientWidth");
    const ch = sgGetPropF64OrZero(ctx, el, "clientHeight");

    const gbr = sgGetPropSafe(ctx, el, "getBoundingClientRect");
    let parent_r = jsNull();
    if (JS_IsFunction(ctx, gbr)) {
        let dummy3: [1]JSValue = [jsUndefined()];
        parent_r = JS_Call(ctx, gbr, el, 0, unsafe { @ptrCast(&dummy3[0]) });
        if (jsIsException(parent_r)) {
            sgClearExc(ctx);
            parent_r = jsNull();
        }
    }
    JS_FreeValue(ctx, gbr);
    const parent_has_r = sgIsObj(parent_r);
    const parent_x = if (parent_has_r) sgGetPropF64OrZero(ctx, parent_r, "x") else 0.0;
    const parent_y = if (parent_has_r) sgGetPropF64OrZero(ctx, parent_r, "y") else 0.0;
    JS_FreeValue(ctx, parent_r);

    const client_left = sgGetPropF64OrZero(ctx, el, "clientLeft");
    const client_top = sgGetPropF64OrZero(ctx, el, "clientTop");
    const scroll_left = sgGetPropF64OrZero(ctx, el, "_scrollLeft");
    const scroll_top = sgGetPropF64OrZero(ctx, el, "_scrollTop");

    const gcs_pair = sgGetGcsFn(ctx);
    defer JS_FreeValue(ctx, gcs_pair.win);
    defer JS_FreeValue(ctx, gcs_pair.gcs);

    const sc_flags = sgReadScrollContainerFlags(ctx, gcs_pair.gcs, gcs_pair.win, el);

    let st = SgScrollState{
        max_right: cw,
        max_bottom: ch,
        min_left: 0.0,
        min_top: 0.0,
        client_w: cw,
        client_h: ch,
        parent_has_r: parent_has_r,
        parent_x: parent_x,
        parent_y: parent_y,
        client_left: client_left,
        client_top: client_top,
        scroll_left: scroll_left,
        scroll_top: scroll_top,
        el_is_scroll_container: sc_flags.is_scroll_container,
        start_x_is_right: sc_flags.start_x_is_right,
        start_y_is_bottom: sc_flags.start_y_is_bottom,
    };

    sgWalkElementScroll(ctx, &st, gcs_pair.gcs, gcs_pair.win, el, false, 0.0, false, 0.0, true);

    const final_w = if (st.start_x_is_right) @max(st.max_right, cw - st.min_left) else st.max_right;
    const final_h = if (st.start_y_is_bottom) @max(st.max_bottom, ch - st.min_top) else st.max_bottom;

    const res = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, res, "width", jsFloat(@ceil(final_w)));
    * = JS_SetPropertyStr(ctx, res, "height", jsFloat(@ceil(final_h)));
    return res;
}

// ============================================================================
// QuickJS C Callbacks
// ============================================================================

@c fn qjs_get_scroll_parent(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    return sgGetScrollParent(ctx, unsafe { argv[0] });
}

@c fn qjs_is_hidden_in_closed_details(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    return jsBool(sgIsHiddenInClosedDetails(ctx, unsafe { argv[0] }));
}

@c fn qjs_is_element_inline_or_js_display_none(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    return jsBool(sgIsElementInlineOrJsDisplayNone(ctx, unsafe { argv[0] }));
}

@c fn qjs_is_element_display_none(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    return jsBool(sgIsElementDisplayNone(ctx, unsafe { argv[0] }));
}

@c fn qjs_get_border_width_px(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsFloat(0.0);
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[1] }, 0);
    if (ptr == null) {
        sgClearExc(ctx);
        return jsFloat(0.0);
    }
    defer JS_FreeCString(ctx, ptr);
    return jsFloat(sgGetBorderWidthPx(ctx, unsafe { argv[0] }, unsafe { ptr.?[0..len] }));
}

@c fn qjs_get_computed_position(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "static");
    let buf: [64]u8 = [0; 64];
    const pos = sgGetComputedPositionBuf(ctx, unsafe { argv[0] }, buf[0..]);
    return jsNewString(ctx, pos);
}

@c fn qjs_is_overflow_clipped(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    return jsBool(sgIsOverflowClipped(ctx, unsafe { argv[0] }));
}

@c fn qjs_get_doc_rect_for_scroll(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNull();
    const check_css = if (argc >= 2) (JS_ToBool(ctx, unsafe { argv[1] }) > 0) else false;
    const orig_arg = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    const orig_gbr = sgResolveOrigGbr(ctx, orig_arg);
    defer JS_FreeValue(ctx, orig_gbr);
    return sgRectToJs(ctx, sgGetDocRectForScroll(ctx, unsafe { argv[0] }, check_css, orig_gbr));
}

@c fn qjs_collect_root_scroll_extents(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        const res = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, res, "width", jsFloat(1280.0));
        * = JS_SetPropertyStr(ctx, res, "height", jsFloat(720.0));
        return res;
    }
    const is_doc_el = if (argc >= 2) (JS_ToBool(ctx, unsafe { argv[1] }) > 0) else false;
    const orig_arg = if (argc >= 3) unsafe { argv[2] } else jsUndefined();
    return sgCollectRootScrollExtents(ctx, unsafe { argv[0] }, is_doc_el, orig_arg);
}

@c fn qjs_compute_element_scroll_extents(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        const res = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, res, "width", jsFloat(0.0));
        * = JS_SetPropertyStr(ctx, res, "height", jsFloat(0.0));
        return res;
    }
    return sgComputeElementScrollExtents(ctx, unsafe { argv[0] });
}

// ============================================================================
// Registration
// ============================================================================

pub fn registerElementScrollGeomHelpers(ctx: *JSContext, global: JSValue) {
    const rt: *JSRuntime = unsafe { @ptrFromInt(@intFromPtr(JS_GetRuntime(ctx))) };
    * = rt;
    webidlDefineMethod(ctx, global, "__capsurf_getScrollParent", qjs_get_scroll_parent, 1);
    webidlDefineMethod(ctx, global, "__capsurf_isHiddenInClosedDetails", qjs_is_hidden_in_closed_details, 1);
    webidlDefineMethod(ctx, global, "__capsurf_isElementInlineOrJsDisplayNone", qjs_is_element_inline_or_js_display_none, 1);
    webidlDefineMethod(ctx, global, "__capsurf_isElementDisplayNone", qjs_is_element_display_none, 1);
    webidlDefineMethod(ctx, global, "__capsurf_getBorderWidthPx", qjs_get_border_width_px, 2);
    webidlDefineMethod(ctx, global, "__capsurf_getComputedPosition", qjs_get_computed_position, 1);
    webidlDefineMethod(ctx, global, "__capsurf_isOverflowClipped", qjs_is_overflow_clipped, 1);
    webidlDefineMethod(ctx, global, "__capsurf_getDocRectForScroll", qjs_get_doc_rect_for_scroll, 3);
    webidlDefineMethod(ctx, global, "__capsurf_collectRootScrollExtents", qjs_collect_root_scroll_extents, 3);
    webidlDefineMethod(ctx, global, "__capsurf_computeElementScrollExtents", qjs_compute_element_scroll_extents, 1);
}
