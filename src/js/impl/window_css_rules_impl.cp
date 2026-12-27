// src/js/impl/window_css_rules_impl.cp
// Pure CP CSS declaration parsing, selector matching, specificity & rule cascade engine.
// Sunk from src/js/shim/window.js (lines 1097-2436):
// splitCssDeclarations, evaluateAttr, resolveAttrExpressions, splitCssTopLevelWhitespace,
// expandFourSides, parseDeclarationsBlockInto, matchesSingleSelector, resolveScrollButtonDir,
// matchesSelector, calcSingleSelectorSpecificity, calcMatchedSelectorSpecificity,
// parseCssRulesInto, BLOCK_LEVEL_TAGS, HIDDEN_BY_DEFAULT_TAGS, INHERITED_CSS_PROPS,
// getDefaultDisplayForElement.

import { OwnedBytes, ManagedVec, ManagedStringMap } from "cap:col";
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
    JS_Eval,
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
    jsIsException,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";

// =========================================================================
// 1. Context & Basic ASCII / String Helpers
// =========================================================================

const WcrCtx = struct {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
};

fn wcrIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn wcrTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn wcrIsAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn wcrIsDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn wcrIsIdentChar(c: u8): bool {
    return wcrIsAlpha(c) || wcrIsDigit(c) || c == '_' || c == '-';
}

fn wcrToLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn wcrToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (s.len == 0) return "";
    let out = unsafe { alloc.alloc(u8, s.len) } catch return "";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = wcrToLowerAscii(s[i]);
    }
    return out;
}

fn wcrEql(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

fn wcrEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    return std.ascii.eqlIgnoreCase(a, b);
}

fn wcrStartsWith(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.mem.eql(u8, s[0..prefix.len], prefix);
}

fn wcrStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn wcrEndsWith(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.mem.eql(u8, s[s.len - suffix.len ..], suffix);
}

fn wcrEndsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.ascii.eqlIgnoreCase(s[s.len - suffix.len ..], suffix);
}

fn wcrIndexOf(hay: []const u8, needle: []const u8): usize? {
    return std.mem.indexOf(u8, hay, needle);
}

fn wcrIndexOfFrom(hay: []const u8, needle: []const u8, start: usize): usize? {
    if (start >= hay.len) return null;
    if (idx := std.mem.indexOf(u8, hay[start..], needle)) {
        return start + idx;
    }
    return null;
}

fn wcrIndexOfIgnoreCase(hay: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (hay.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn wcrIndexOfByte(hay: []const u8, b: u8): usize? {
    return std.mem.indexOfScalar(u8, hay, b);
}

fn wcrJoin2(alloc: std.mem.Allocator, a: []const u8, b: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, a.len + b.len) } catch return "";
    if (a.len > 0) unsafe { @memcpy(out[0..a.len], a); }
    if (b.len > 0) unsafe { @memcpy(out[a.len .. a.len + b.len], b); }
    return out;
}

fn wcrJoin3(alloc: std.mem.Allocator, a: []const u8, b: []const u8, c: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, a.len + b.len + c.len) } catch return "";
    let pos: usize = 0;
    if (a.len > 0) {
        unsafe { @memcpy(out[pos .. pos + a.len], a); }
        pos += a.len;
    }
    if (b.len > 0) {
        unsafe { @memcpy(out[pos .. pos + b.len], b); }
        pos += b.len;
    }
    if (c.len > 0) {
        unsafe { @memcpy(out[pos .. pos + c.len], c); }
    }
    return out;
}

fn wcrDupeZ(alloc: std.mem.Allocator, s: []const u8): [:0]const u8 {
    const buf = unsafe { alloc.allocSentinel(u8, s.len, 0) } catch return "";
    if (s.len > 0) unsafe { @memcpy(buf[0..s.len], s); }
    return buf;
}

// =========================================================================
// 2. QuickJS Helpers
// =========================================================================

fn wcrDummyPtr(): [*]const JSValue {
    let d: [1]JSValue = [jsUndefined()];
    return unsafe { @ptrCast(&d[0]) };
}

fn wcrIsNullOrUndef(v: JSValue): bool {
    return v.tag == JS_TAG_NULL || v.tag == JS_TAG_UNDEFINED;
}

fn wcrIsValidObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn wcrSameJsValue(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn wcrSameNode(ctx: *JSContext, a: JSValue, b: JSValue): bool {
    if (!wcrIsValidObj(a) || !wcrIsValidObj(b)) return false;
    if (wcrSameJsValue(a, b)) return true;
    const na = wcrGetIntProp(ctx, a, "_nid", 0);
    if (na <= 0) return false;
    const nb = wcrGetIntProp(ctx, b, "_nid", 0);
    return na == nb;
}

fn wcrClearException(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn wcrJsToOptStr(ctx: *JSContext, alloc: std.mem.Allocator, v: JSValue): ([]const u8)? {
    if (wcrIsNullOrUndef(v)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) {
        wcrClearException(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, s) } catch null;
}

fn wcrJsToStr(ctx: *JSContext, alloc: std.mem.Allocator, v: JSValue): []const u8 {
    return wcrJsToOptStr(ctx, alloc, v) ?? "";
}

fn wcrGetStrProp(ctx: *JSContext, alloc: std.mem.Allocator, obj: JSValue, name: [*c]const u8): ([]const u8)? {
    if (!wcrIsValidObj(obj)) return null;
    const val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (jsIsException(val)) {
        wcrClearException(ctx);
        return null;
    }
    return wcrJsToOptStr(ctx, alloc, val);
}

fn wcrGetIntProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: i32): i32 {
    if (!wcrIsValidObj(obj)) return fallback;
    const val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (jsIsException(val) || wcrIsNullOrUndef(val)) {
        if (jsIsException(val)) wcrClearException(ctx);
        return fallback;
    }
    let res: i32 = fallback;
    if (JS_ToInt32(ctx, &res, val) != 0) {
        wcrClearException(ctx);
        return fallback;
    }
    return res;
}

fn wcrCallMethod0(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8): JSValue {
    if (!wcrIsValidObj(obj)) return jsUndefined();
    const fn_val = JS_GetPropertyStr(ctx, obj, method_name);
    if (jsIsException(fn_val)) {
        wcrClearException(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const res = JS_Call(ctx, fn_val, obj, 0, wcrDummyPtr());
    if (jsIsException(res)) {
        wcrClearException(ctx);
        return jsUndefined();
    }
    return res;
}

fn wcrCallMethod1(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8, arg0: JSValue): JSValue {
    if (!wcrIsValidObj(obj)) return jsUndefined();
    const fn_val = JS_GetPropertyStr(ctx, obj, method_name);
    if (jsIsException(fn_val)) {
        wcrClearException(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [arg0];
    const res = JS_Call(ctx, fn_val, obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wcrClearException(ctx);
        return jsUndefined();
    }
    return res;
}

fn wcrCallMethod2(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8, arg0: JSValue, arg1: JSValue): JSValue {
    if (!wcrIsValidObj(obj)) return jsUndefined();
    const fn_val = JS_GetPropertyStr(ctx, obj, method_name);
    if (jsIsException(fn_val)) {
        wcrClearException(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [arg0, arg1];
    const res = JS_Call(ctx, fn_val, obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wcrClearException(ctx);
        return jsUndefined();
    }
    return res;
}

fn wcrCallGlobal1(wctx: WcrCtx, fn_name: [*c]const u8, arg0: JSValue): JSValue {
    const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, fn_name);
    if (jsIsException(f)) {
        wcrClearException(wctx.ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(wctx.ctx, f);
    if (!JS_IsFunction(wctx.ctx, f)) return jsUndefined();
    let args: [1]JSValue = [arg0];
    const res = JS_Call(wctx.ctx, f, wctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wcrClearException(wctx.ctx);
        return jsUndefined();
    }
    return res;
}

fn wcrCallGlobal2(wctx: WcrCtx, fn_name: [*c]const u8, arg0: JSValue, arg1: JSValue): JSValue {
    const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, fn_name);
    if (jsIsException(f)) {
        wcrClearException(wctx.ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(wctx.ctx, f);
    if (!JS_IsFunction(wctx.ctx, f)) return jsUndefined();
    let args: [2]JSValue = [arg0, arg1];
    const res = JS_Call(wctx.ctx, f, wctx.global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        wcrClearException(wctx.ctx);
        return jsUndefined();
    }
    return res;
}

fn wcrHasGlobalFn(wctx: WcrCtx, fn_name: [*c]const u8): bool {
    const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, fn_name);
    defer JS_FreeValue(wctx.ctx, f);
    if (jsIsException(f)) {
        wcrClearException(wctx.ctx);
        return false;
    }
    return JS_IsFunction(wctx.ctx, f);
}

fn wcrGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!wcrIsValidObj(arr)) return 0;
    const len_v = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, len_v);
    if (jsIsException(len_v)) {
        wcrClearException(ctx);
        return 0;
    }
    let len: i32 = 0;
    if (JS_ToInt32(ctx, &len, len_v) != 0 || len <= 0) {
        if (jsIsException(len_v)) wcrClearException(ctx);
        return 0;
    }
    return @as(u32, @intCast(len));
}

// JS Map / Set helpers
fn wcrMapHas(ctx: *JSContext, map_obj: JSValue, key: []const u8): bool {
    if (!wcrIsValidObj(map_obj)) return false;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    const res = wcrCallMethod1(ctx, map_obj, "has", jk);
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) != 0;
}

fn wcrMapGet(ctx: *JSContext, map_obj: JSValue, key: []const u8): JSValue {
    if (!wcrIsValidObj(map_obj)) return jsUndefined();
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    return wcrCallMethod1(ctx, map_obj, "get", jk);
}

fn wcrMapSetVal(ctx: *JSContext, map_obj: JSValue, key: []const u8, val: JSValue) {
    if (!wcrIsValidObj(map_obj)) return;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    const res = wcrCallMethod2(ctx, map_obj, "set", jk, val);
    JS_FreeValue(ctx, res);
}

fn wcrMapSetStr(ctx: *JSContext, map_obj: JSValue, key: []const u8, val: []const u8) {
    if (!wcrIsValidObj(map_obj)) return;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    const jv = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, jv);
    const res = wcrCallMethod2(ctx, map_obj, "set", jk, jv);
    JS_FreeValue(ctx, res);
}

fn wcrMapDelete(ctx: *JSContext, map_obj: JSValue, key: []const u8) {
    if (!wcrIsValidObj(map_obj)) return;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    const res = wcrCallMethod1(ctx, map_obj, "delete", jk);
    JS_FreeValue(ctx, res);
}

fn wcrMapKeysArray(wctx: WcrCtx, map_obj: JSValue): JSValue {
    if (!wcrIsValidObj(map_obj)) return JS_NewArray(wctx.ctx);
    const iter = wcrCallMethod0(wctx.ctx, map_obj, "keys");
    defer JS_FreeValue(wctx.ctx, iter);
    if (!wcrIsValidObj(iter)) return JS_NewArray(wctx.ctx);
    const arr_ctor = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "Array");
    defer JS_FreeValue(wctx.ctx, arr_ctor);
    if (!wcrIsValidObj(arr_ctor)) return JS_NewArray(wctx.ctx);
    const res = wcrCallMethod1(wctx.ctx, arr_ctor, "from", iter);
    if (!wcrIsValidObj(res)) {
        JS_FreeValue(wctx.ctx, res);
        return JS_NewArray(wctx.ctx);
    }
    return res;
}

fn wcrCloneMap(wctx: WcrCtx, map_obj: JSValue): JSValue {
    const new_map = JS_Eval(wctx.ctx, "new Map()", 9, "<wcr_map>", 0);
    if (!wcrIsValidObj(map_obj) || !wcrIsValidObj(new_map)) return new_map;
    const keys = wcrMapKeysArray(wctx, map_obj);
    defer JS_FreeValue(wctx.ctx, keys);
    const len = wcrGetArrayLen(wctx.ctx, keys);
    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const k_js = JS_GetPropertyUint32(wctx.ctx, keys, i);
        defer JS_FreeValue(wctx.ctx, k_js);
        const v_js = wcrCallMethod1(wctx.ctx, map_obj, "get", k_js);
        defer JS_FreeValue(wctx.ctx, v_js);
        const r = wcrCallMethod2(wctx.ctx, new_map, "set", k_js, v_js);
        JS_FreeValue(wctx.ctx, r);
    }
    return new_map;
}

fn wcrSetHas(ctx: *JSContext, set_obj: JSValue, key: []const u8): bool {
    if (!wcrIsValidObj(set_obj)) return false;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    const res = wcrCallMethod1(ctx, set_obj, "has", jk);
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) != 0;
}

fn wcrSetAdd(ctx: *JSContext, set_obj: JSValue, key: []const u8) {
    if (!wcrIsValidObj(set_obj)) return;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    const res = wcrCallMethod1(ctx, set_obj, "add", jk);
    JS_FreeValue(ctx, res);
}

// =========================================================================
// 3. Tag & Inherited CSS Property Sets + Default Display
// =========================================================================

fn wcrInTagList(tag: []const u8, list: []const []const u8): bool {
    for (item of list) {
        if (wcrEql(tag, item)) return true;
    }
    return false;
}

const WCR_BLOCK_LEVEL_TAGS: [35][]const u8 = [
    "html", "body", "div", "p", "h1", "h2", "h3", "h4", "h5", "h6",
    "ul", "ol", "li", "dl", "dt", "dd", "section", "article", "nav",
    "aside", "header", "footer", "main", "form", "fieldset", "blockquote",
    "pre", "hr", "figure", "figcaption", "address", "details", "summary", "dialog",
    "center",
];

const WCR_HIDDEN_BY_DEFAULT_TAGS: [10][]const u8 = [
    "head", "style", "script", "meta", "link", "title", "template", "datalist", "base", "noscript",
];

const WCR_INHERITED_CSS_PROPS: [98][]const u8 = [
    "color", "font-size", "font-family", "font-weight", "font-style",
    "line-height", "text-align", "visibility", "direction", "white-space",
    "white-space-collapse", "text-wrap-mode", "text-wrap-style", "text-wrap",
    "letter-spacing", "word-spacing", "cursor", "hyphenate-character", "hyphenate-limit-chars",
    "interactivity", "caret-color", "caret-shape",
    "text-combine-upright", "text-orientation", "writing-mode",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-shadow",
    "text-underline-position", "text-decoration-skip-ink",
    "border-collapse", "border-spacing", "caption-side", "empty-cells",
    "image-orientation", "image-rendering", "image-resolution", "accent-color",
    "color-scheme", "color-adjust", "color-interpolation-filters", "forced-color-adjust", "print-color-adjust", "scrollbar-color",
    "ruby-align", "ruby-position", "ruby-merge", "ruby-overhang",
    "list-style-image", "list-style-position", "list-style-type",
    "font-feature-settings", "font-kerning", "font-stretch", "font-width", "font-variant",
    "font-variant-alternates", "font-variant-caps", "font-variant-east-asian",
    "font-variant-ligatures", "font-variant-numeric",
    "font-size-adjust", "font-synthesis", "font-synthesis-weight", "font-synthesis-style",
    "font-synthesis-small-caps", "font-synthesis-position", "math-depth", "math-style",
    "font-language-override", "font-optical-sizing", "font-palette",
    "font-variant-emoji", "font-variant-position", "font-variation-settings",
    "hanging-punctuation", "hyphens", "line-break", "overflow-wrap", "tab-size",
    "text-align-all", "text-align-last", "text-fit", "text-indent", "text-justify",
    "text-transform", "word-break", "word-wrap", "clip-rule", "orphans", "widows",
    "quotes", "block-ellipsis", "pointer-events", "text-size-adjust", "dynamic-range-limit",
    "interpolate-size",
];

fn wcrIsInheritedCssProp(prop: []const u8): bool {
    for (p of WCR_INHERITED_CSS_PROPS) {
        if (wcrEql(prop, p)) return true;
    }
    return false;
}

fn wcrIsBlockLevelTag(tag: []const u8): bool {
    // Note: original BLOCK_LEVEL_TAGS has 34 items (without "center")
    let i: usize = 0;
    while (i < 34) : (i += 1) {
        if (wcrEql(tag, WCR_BLOCK_LEVEL_TAGS[i])) return true;
    }
    return false;
}

fn wcrGetStrPropLower(ctx: *JSContext, alloc: std.mem.Allocator, obj: JSValue, name: [*c]const u8): []const u8 {
    if (!wcrIsValidObj(obj)) return "";
    const val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (jsIsException(val)) {
        wcrClearException(ctx);
        return "";
    }
    if (wcrIsNullOrUndef(val)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        wcrClearException(ctx);
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    if (len == 0) return "";
    const s = unsafe { ptr.?[0..len] };
    let out = unsafe { alloc.alloc(u8, len) } catch return "";
    let i: usize = 0;
    while (i < len) : (i += 1) {
        out[i] = wcrToLowerAscii(s[i]);
    }
    return out;
}

fn wcrGetElementTagLower(wctx: WcrCtx, el: JSValue): []const u8 {
    if (!wcrIsValidObj(el)) return "";
    const l1 = wcrGetStrPropLower(wctx.ctx, wctx.alloc, el, "localName");
    if (l1.len > 0) return l1;
    return wcrGetStrPropLower(wctx.ctx, wctx.alloc, el, "tagName");
}

fn wcrGetDefaultDisplayForElement(wctx: WcrCtx, el: JSValue): []const u8 {
    const tag = wcrGetElementTagLower(wctx, el);
    if (wcrInTagList(tag, WCR_HIDDEN_BY_DEFAULT_TAGS[0..])) return "none";
    if (wcrIsValidObj(el)) {
        const j_hidden = jsNewString(wctx.ctx, "hidden");
        defer JS_FreeValue(wctx.ctx, j_hidden);
        const has_res = wcrCallMethod1(wctx.ctx, el, "hasAttribute", j_hidden);
        defer JS_FreeValue(wctx.ctx, has_res);
        if (JS_ToBool(wctx.ctx, has_res) != 0) {
            const attr_res = wcrCallMethod1(wctx.ctx, el, "getAttribute", j_hidden);
            defer JS_FreeValue(wctx.ctx, attr_res);
            const hv = wcrToLowerAlloc(wctx.alloc, wcrTrim(wcrJsToStr(wctx.ctx, wctx.alloc, attr_res)));
            if (!wcrEql(hv, "until-found")) return "none";
        }
    }
    if (wcrIsBlockLevelTag(tag)) return "block";
    if (wcrEql(tag, "table")) return "table";
    if (wcrEql(tag, "textarea") || wcrEql(tag, "button")) return "inline-block";
    if (wcrEql(tag, "tr")) return "table-row";
    if (wcrEql(tag, "td") || wcrEql(tag, "th")) return "table-cell";
    if (wcrEql(tag, "tbody")) return "table-row-group";
    if (wcrEql(tag, "thead")) return "table-header-group";
    if (wcrEql(tag, "tfoot")) return "table-footer-group";
    return "inline";
}

// =========================================================================
// 4. Declaration Splitting, attr() Evaluation & Whitespace Splitting
// =========================================================================

fn wcrSplitCssDeclarations(alloc: std.mem.Allocator, block: []const u8): ManagedVec<[]const u8> {
    const clean_block = wcrStripCssComments(alloc, block);
    let parts = ManagedVec<[]const u8>.init(alloc);
    let paren_depth: i32 = 0;
    let brace_depth: i32 = 0;
    let bracket_depth: i32 = 0;
    let in_quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < clean_block.len) : (i += 1) {
        const c = clean_block[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < clean_block.len) {
                i += 1;
                continue;
            }
            if (c == in_quote) in_quote = 0;
        } else if (c == '\\' && i + 1 < clean_block.len) {
            i += 1;
        } else if (c == '"' || c == '\'') {
            in_quote = c;
        } else if (c == '(') {
            paren_depth += 1;
        } else if (c == ')') {
            if (paren_depth > 0) paren_depth -= 1;
        } else if (c == '{') {
            brace_depth += 1;
        } else if (c == '}') {
            if (brace_depth > 0) brace_depth -= 1;
        } else if (c == '[') {
            bracket_depth += 1;
        } else if (c == ']') {
            if (bracket_depth > 0) bracket_depth -= 1;
        } else if (c == ';' && paren_depth == 0 && brace_depth == 0 && bracket_depth == 0) {
            parts.push(clean_block[start..i]) catch {};
            start = i + 1;
        }
    }
    if (start < clean_block.len) {
        parts.push(clean_block[start..]) catch {};
    }
    return parts;
}

fn wcrIsNumericStr(s: []const u8): bool {
    const t = wcrTrim(s);
    if (t.len == 0) return false;
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    if (i >= t.len) return false;
    let has_digits = false;
    while (i < t.len && wcrIsDigit(t[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < t.len && t[i] == '.') {
        i += 1;
        while (i < t.len && wcrIsDigit(t[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return false;
    if (i < t.len && (t[i] == 'e' || t[i] == 'E')) {
        i += 1;
        if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
        let has_exp = false;
        while (i < t.len && wcrIsDigit(t[i])) : (i += 1) {
            has_exp = true;
        }
        if (!has_exp) return false;
    }
    return i == t.len;
}

fn wcrParseNumAndUnit(s: []const u8): struct { num: []const u8, unit: []const u8 }? {
    if (s.len == 0) return null;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digits = false;
    while (i < s.len && wcrIsDigit(s[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && wcrIsDigit(s[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        const saved = i;
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        let has_exp = false;
        while (i < s.len && wcrIsDigit(s[i])) : (i += 1) {
            has_exp = true;
        }
        if (!has_exp) i = saved;
    }
    const num_part = s[0..i];
    const unit_part = s[i..];
    if (unit_part.len == 0) return null;
    for (c of unit_part) {
        if (!wcrIsAlpha(c) && c != '%') return null;
    }
    return .{ num: num_part, unit: unit_part };
}

fn wcrIsAttrUnitType(t: []const u8): bool {
    const units: [49][]const u8 = [
        "em", "ex", "ch", "cap", "ic", "rem", "lh", "rlh", "rcap", "rch", "rex", "ric",
        "px", "cm", "mm", "q", "in", "pt", "pc", "vw", "vh", "vi", "vb", "vmin", "vmax",
        "svw", "svh", "svi", "svb", "svmin", "svmax", "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax", "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
    ];
    for (u of units) {
        if (wcrEql(t, u)) return true;
    }
    const extra: [10][]const u8 = [
        "%", "deg", "rad", "grad", "turn", "s", "ms", "hz", "khz", "dpi",
    ];
    for (u of extra) {
        if (wcrEql(t, u)) return true;
    }
    return wcrEql(t, "dpcm") || wcrEql(t, "dppx");
}

fn wcrEvaluateAttr(wctx: WcrCtx, element: JSValue, inside: []const u8): []const u8 {
    let depth: i32 = 0;
    let in_quote: u8 = 0;
    let comma_idx: usize? = null;
    let i: usize = 0;
    while (i < inside.len) : (i += 1) {
        const c = inside[i];
        if (in_quote != 0) {
            if (c == in_quote && i > 0 && inside[i - 1] != '\\') in_quote = 0;
        } else if (c == '"' || c == '\'') {
            in_quote = c;
        } else if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth > 0) depth -= 1;
        } else if (c == ',' && depth == 0) {
            comma_idx = i;
            break;
        }
    }

    let main_part = inside;
    let fallback: ([]const u8)? = null;
    if (cidx := comma_idx) {
        main_part = wcrTrim(inside[0..cidx]);
        let fb = wcrTrim(inside[cidx + 1 ..]);
        if (fb.len >= 2 && ((fb[0] == '"' && fb[fb.len - 1] == '"') || (fb[0] == '\'' && fb[fb.len - 1] == '\''))) {
            fb = fb[1 .. fb.len - 1];
        }
        fallback = fb;
    }

    const fb_val = fallback ?? "";
    let tokens = ManagedVec<[]const u8>.init(wctx.alloc);
    let ti: usize = 0;
    while (ti < main_part.len) {
        while (ti < main_part.len && wcrIsWs(main_part[ti])) : (ti += 1) {}
        if (ti >= main_part.len) break;
        const ts = ti;
        while (ti < main_part.len && !wcrIsWs(main_part[ti])) : (ti += 1) {}
        tokens.push(main_part[ts..ti]) catch {};
    }
    if (tokens.items.len == 0) return fb_val;

    const attr_name = tokens.items[0];
    let type_buf = OwnedBytes.init(wctx.alloc);
    let k: usize = 1;
    while (k < tokens.items.len) : (k += 1) {
        if (k > 1) type_buf.appendByte(' ') catch {};
        const tok_low = wcrToLowerAlloc(wctx.alloc, tokens.items[k]);
        type_buf.appendSlice(tok_low) catch {};
    }
    const type_part = type_buf.items;

    if (wcrIndexOf(type_part, "url") != null) return fb_val;

    let attr_val: ([]const u8)? = null;
    if (wcrIsValidObj(element)) {
        const j_an = jsNewString(wctx.ctx, attr_name);
        defer JS_FreeValue(wctx.ctx, j_an);
        const attr_js = wcrCallMethod1(wctx.ctx, element, "getAttribute", j_an);
        defer JS_FreeValue(wctx.ctx, attr_js);
        attr_val = wcrJsToOptStr(wctx.ctx, wctx.alloc, attr_js);
    }

    let out = OwnedBytes.init(wctx.alloc);
    if (wcrIndexOf(type_part, "number") != null || wcrIndexOf(type_part, "integer") != null) {
        if (attr_val != null) {
            const trimmed = wcrTrim(attr_val.?);
            if (trimmed.len > 0 && wcrIsNumericStr(trimmed)) {
                out.appendSlice(trimmed) catch {};
                return out.toOwnedSlice() catch "";
            }
        }
        return fb_val;
    }

    if (wcrIndexOf(type_part, "length") != null || wcrIndexOf(type_part, "angle") != null || wcrIndexOf(type_part, "time") != null || wcrIndexOf(type_part, "percentage") != null) {
        if (attr_val != null) {
            const trimmed = wcrTrim(attr_val.?);
            if (trimmed.len > 0) {
                if (nu := wcrParseNumAndUnit(trimmed)) {
                    out.appendSlice(nu.num) catch {};
                    out.appendSlice(wcrToLowerAlloc(wctx.alloc, nu.unit)) catch {};
                    return out.toOwnedSlice() catch "";
                }
                if (wcrEql(trimmed, "0") && wcrIndexOf(type_part, "length") != null) return "0px";
                if (wcrIsNumericStr(trimmed)) {
                    out.appendSlice(trimmed) catch {};
                    return out.toOwnedSlice() catch "";
                }
            }
        }
        return fb_val;
    }

    if (wcrIsAttrUnitType(type_part)) {
        if (attr_val != null) {
            const trimmed = wcrTrim(attr_val.?);
            if (trimmed.len > 0 && wcrIsNumericStr(trimmed)) {
                const suffix = if (wcrEql(type_part, "q")) "Q" else type_part;
                out.appendSlice(trimmed) catch {};
                out.appendSlice(suffix) catch {};
                return out.toOwnedSlice() catch "";
            }
        }
        return fb_val;
    }

    if (type_part.len == 0 || wcrIndexOf(type_part, "string") != null) {
        if (attr_val != null) {
            out.appendByte('"') catch {};
            for (ch of attr_val.?) {
                if (ch == '"' || ch == '\\') {
                    out.appendByte('\\') catch {};
                }
                out.appendByte(ch) catch {};
            }
            out.appendByte('"') catch {};
            return out.toOwnedSlice() catch "";
        }
        return fb_val;
    }

    if (attr_val != null) {
        out.appendSlice(attr_val.?) catch {};
        return out.toOwnedSlice() catch "";
    }
    return fb_val;
}

fn wcrResolveAttrExpressions(wctx: WcrCtx, element: JSValue, val: []const u8): []const u8 {
    if (wcrIndexOfIgnoreCase(val, "attr(") == null) return val;
    let out = OwnedBytes.init(wctx.alloc);
    let i: usize = 0;
    while (i < val.len) {
        const rel_opt = wcrIndexOfIgnoreCase(val[i..], "attr(");
        if (rel_opt == null) {
            out.appendSlice(val[i..]) catch {};
            break;
        }
        const idx = i + rel_opt.?;
        out.appendSlice(val[i..idx]) catch {};
        let depth: i32 = 1;
        let j: usize = idx + 5;
        let in_quote: u8 = 0;
        while (j < val.len && depth > 0) {
            const c = val[j];
            if (in_quote != 0) {
                if (c == in_quote && j > 0 && val[j - 1] != '\\') in_quote = 0;
            } else if (c == '"' || c == '\'') {
                in_quote = c;
            } else if (c == '(') {
                depth += 1;
            } else if (c == ')') {
                depth -= 1;
            }
            j += 1;
        }
        const inside = if (j > idx + 5) wcrTrim(val[idx + 5 .. j - 1]) else "";
        const evaluated = wcrEvaluateAttr(wctx, element, inside);
        out.appendSlice(evaluated) catch {};
        i = j;
    }
    return out.toOwnedSlice() catch "";
}

fn wcrSplitCssTopLevelWhitespace(alloc: std.mem.Allocator, str: []const u8): ManagedVec<[]const u8> {
    let tokens = ManagedVec<[]const u8>.init(alloc);
    let depth: i32 = 0;
    let in_quote: u8 = 0;
    let cur = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const c = str[i];
        if (in_quote != 0) {
            cur.appendByte(c) catch {};
            if (c == in_quote && i > 0 && str[i - 1] != '\\') in_quote = 0;
        } else if (c == '"' || c == '\'') {
            in_quote = c;
            cur.appendByte(c) catch {};
        } else if (c == '(') {
            depth += 1;
            cur.appendByte(c) catch {};
        } else if (c == ')') {
            if (depth > 0) depth -= 1;
            cur.appendByte(c) catch {};
        } else if (c == '\\') {
            // CSS Syntax §4.3.7: keep escaped char (or up to 6 hex digits + optional single whitespace) in the same token.
            cur.appendByte(c) catch {};
            if (i + 1 < str.len) {
                i += 1;
                cur.appendByte(str[i]) catch {};
                if (wcrIsAsciiHex(str[i])) {
                    let hcount: usize = 1;
                    while (hcount < 6 && i + 1 < str.len && wcrIsAsciiHex(str[i + 1])) : (hcount += 1) {
                        i += 1;
                        cur.appendByte(str[i]) catch {};
                    }
                    if (i + 1 < str.len && wcrIsWs(str[i + 1])) {
                        i += 1;
                        cur.appendByte(str[i]) catch {};
                    }
                }
            }
        } else if (depth == 0 && wcrIsWs(c)) {
            if (cur.items.len > 0) {
                tokens.push(cur.toOwnedSlice() catch "") catch {};
                cur = OwnedBytes.init(alloc);
            }
        } else {
            cur.appendByte(c) catch {};
        }
    }
    if (cur.items.len > 0) {
        tokens.push(cur.toOwnedSlice() catch "") catch {};
    }
    return tokens;
}

fn wcrExpandFourSides(tokens: []const []const u8): ([4][]const u8)? {
    if (tokens.len == 1) { let o: [4][]const u8 = [ tokens[0], tokens[0], tokens[0], tokens[0] ]; return o; }
    if (tokens.len == 2) { let o: [4][]const u8 = [ tokens[0], tokens[1], tokens[0], tokens[1] ]; return o; }
    if (tokens.len == 3) { let o: [4][]const u8 = [ tokens[0], tokens[1], tokens[2], tokens[1] ]; return o; }
    if (tokens.len >= 4) { let o: [4][]const u8 = [ tokens[0], tokens[1], tokens[2], tokens[3] ]; return o; }
    return null;
}

// =========================================================================
// 5. parseDeclarationsBlockInto
// =========================================================================

fn wcrIsCssWideKeyword(vl: []const u8): bool {
    return wcrEqlIgnoreCase(vl, "inherit") ||
        wcrEqlIgnoreCase(vl, "initial") ||
        wcrEqlIgnoreCase(vl, "unset") ||
        wcrEqlIgnoreCase(vl, "revert") ||
        wcrEqlIgnoreCase(vl, "revert-layer");
}

fn wcrHasIfCall(s: []const u8): bool {
    let i: usize = 0;
    while (i + 3 <= s.len) : (i += 1) {
        if (wcrEqlIgnoreCase(s[i .. i + 3], "if(") && (i == 0 || !wcrIsIdentChar(s[i - 1]))) {
            return true;
        }
    }
    return false;
}

fn wcrHasRandomCall(s: []const u8): bool {
    let i: usize = 0;
    while (i + 7 <= s.len) : (i += 1) {
        if (i == 0 || !wcrIsIdentChar(s[i - 1])) {
            if (wcrEqlIgnoreCase(s[i .. i + 7], "random(")) return true;
            if (i + 12 <= s.len && wcrEqlIgnoreCase(s[i .. i + 12], "random-item(")) return true;
        }
    }
    return false;
}

fn wcrHasDashedFuncCall(s: []const u8): bool {
    let i: usize = 0;
    let in_q: u8 = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
            } else if (ch == in_q) {
                in_q = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_q = ch;
            continue;
        }
        if (i + 3 < s.len && ch == '-' && s[i + 1] == '-') {
            if (i == 0 || !wcrIsIdentChar(s[i - 1])) {
                let k: usize = i + 2;
                while (k < s.len && wcrIsIdentChar(s[k])) : (k += 1) {}
                if (k > i + 2 && k < s.len && s[k] == '(') {
                    return true;
                }
            }
        }
    }
    return false;
}

fn wcrHasVarOrEnvCall(s: []const u8): bool {
    return wcrIndexOfIgnoreCase(s, "var(") != null ||
        wcrIndexOfIgnoreCase(s, "env(") != null ||
        wcrIndexOfIgnoreCase(s, "attr(") != null ||
        wcrHasIfCall(s) ||
        wcrHasRandomCall(s) ||
        wcrIndexOfIgnoreCase(s, "ident(") != null ||
        wcrHasDashedFuncCall(s);
}

fn wcrIsValidCustomPropValue(raw: []const u8): bool {
    let stack: [64]u8 = undefined;
    let sp: usize = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        const c = raw[i];
        if (in_q != 0) {
            if (c == '\\' && i + 1 < raw.len) {
                i += 1;
                continue;
            }
            if (c == in_q) in_q = 0;
            continue;
        }
        if (c == '\\' && i + 1 < raw.len) {
            i += 1;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_q = c;
            continue;
        }
        if (c == '(' || c == '[' || c == '{') {
            if (sp >= 64) return false;
            stack[sp] = c;
            sp += 1;
            continue;
        }
        if (c == ')' || c == ']' || c == '}') {
            if (sp == 0) return false;
            const open = stack[sp - 1];
            if ((c == ')' && open != '(') || (c == ']' && open != '[') || (c == '}' && open != '{')) return false;
            sp -= 1;
            continue;
        }
    }
    return in_q == 0 && sp == 0;
}

fn wcrHasInvalidVarCall(hay: []const u8): bool {
    let i: usize = 0;
    let quote: u8 = 0;
    while (i < hay.len) : (i += 1) {
        const ch = hay[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < hay.len) {
                i += 1;
                continue;
            }
            if (ch == quote) quote = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            continue;
        }
        if (i + 4 <= hay.len && std.ascii.eqlIgnoreCase(hay[i .. i + 4], "var(")) {
            let valid_prev = true;
            if (i > 0) {
                const prev = hay[i - 1];
                if (wcrIsIdentChar(prev) || prev >= 0x80) valid_prev = false;
            }
            if (valid_prev) {
                let j = i + 4;
                while (j < hay.len && wcrIsWs(hay[j])) : (j += 1) {}
                if (j + 6 <= hay.len && std.ascii.eqlIgnoreCase(hay[j .. j + 6], "ident(")) {
                    let pd: i32 = 1;
                    j += 6;
                    while (j < hay.len && pd > 0) : (j += 1) {
                        if (hay[j] == '(') pd += 1 else if (hay[j] == ')') pd -= 1;
                    }
                    while (j < hay.len && wcrIsWs(hay[j])) : (j += 1) {}
                    if (j < hay.len && hay[j] != ',' && hay[j] != ')') return true;
                    continue;
                }
                if (j + 2 >= hay.len || hay[j] != '-' || hay[j + 1] != '-') return true;
                j += 2;
                let name_len: usize = 0;
                while (j < hay.len) {
                    const c = hay[j];
                    if (wcrIsWs(c) || c == ',' || c == ')') break;
                    if (c == '\\') {
                        if (j + 1 >= hay.len || hay[j + 1] == '\n' || hay[j + 1] == '\r') return true;
                        j += 2;
                        name_len += 1;
                        continue;
                    }
                    if (!wcrIsIdentChar(c) && c < 0x80) return true;
                    j += 1;
                    name_len += 1;
                }
                if (name_len == 0) return true;
                while (j < hay.len && wcrIsWs(hay[j])) : (j += 1) {}
                if (j < hay.len && hay[j] != ',' && hay[j] != ')') return true;
            }
        }
    }
    return false;
}

fn wcrIsFlexNum(alloc: std.mem.Allocator, s: []const u8): bool {
    let t = s;
    if (t.len > 0 && t[0] == '+') t = t[1..];
    if (t.len > 0 && wcrIsDigit(t[0]) || (t.len >= 2 && t[0] == '.' && wcrIsDigit(t[1]))) {
        // Check pure non-negative number
        let i: usize = 0;
        let has_d = false;
        while (i < t.len && wcrIsDigit(t[i])) : (i += 1) {
            has_d = true;
        }
        if (i < t.len && t[i] == '.') {
            i += 1;
            while (i < t.len && wcrIsDigit(t[i])) : (i += 1) {
                has_d = true;
            }
        }
        if (has_d) {
            if (i < t.len && (t[i] == 'e' || t[i] == 'E')) {
                i += 1;
                if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
                let he = false;
                while (i < t.len && wcrIsDigit(t[i])) : (i += 1) {
                    he = true;
                }
                if (he && i == t.len) return true;
            } else if (i == t.len) {
                return true;
            }
        }
    }
    if (wcrStartsWithIgnoreCase(s, "calc(") || wcrStartsWithIgnoreCase(s, "min(") || wcrStartsWithIgnoreCase(s, "max(") || wcrStartsWithIgnoreCase(s, "clamp(")) {
        // Strip sign(...) before checking length/percentage units
        let buf = OwnedBytes.init(alloc);
        let i: usize = 0;
        while (i < s.len) {
            if (i + 5 <= s.len && wcrEqlIgnoreCase(s[i .. i + 5], "sign(")) {
                let j = i + 5;
                while (j < s.len && s[j] != ')') : (j += 1) {}
                if (j < s.len && s[j] == ')') {
                    i = j + 1;
                    continue;
                }
            }
            buf.appendByte(s[i]) catch {};
            i += 1;
        }
        const cleaned = buf.items;
        const unit_words: [30][]const u8 = [
            "px", "em", "rem", "ex", "rex", "cap", "rcap", "ch", "rch", "ic", "ric",
            "lh", "rlh", "vw", "vh", "vi", "vb", "svw", "svh", "svi", "svb", "svmin", "svmax",
            "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax", "dvw",
        ];
        for (uw of unit_words) {
            if (wcrIndexOfIgnoreCase(cleaned, uw) != null) return false;
        }
        const unit_words2: [15][]const u8 = [
            "dvh", "dvi", "dvb", "dvmin", "dvmax", "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
            "vmin", "vmax", "cm", "mm",
        ];
        for (uw of unit_words2) {
            if (wcrIndexOfIgnoreCase(cleaned, uw) != null) return false;
        }
        if (wcrIndexOfIgnoreCase(cleaned, "in") != null || wcrIndexOfIgnoreCase(cleaned, "pt") != null || wcrIndexOfIgnoreCase(cleaned, "pc") != null || wcrIndexOfByte(cleaned, '%') != null) {
            return false;
        }
        return true;
    }
    return false;
}

fn wcrIsBorderWidthToken(tok: []const u8): bool {
    if (wcrEql(tok, "thin") || wcrEql(tok, "medium") || wcrEql(tok, "thick") || wcrEql(tok, "0")) return true;
    if (wcrIsNumericStr(tok)) return true;
    if (nu := wcrParseNumAndUnit(tok)) {
        const units: [8][]const u8 = [ "px", "em", "rem", "pt", "cm", "mm", "in", "pc" ];
        for (u of units) {
            if (wcrEqlIgnoreCase(nu.unit, u)) return true;
        }
    }
    return false;
}

fn wcrIsBorderStyleWord(tok: []const u8): bool {
    const words: [10][]const u8 = [
        "none", "hidden", "dotted", "dashed", "solid", "double", "groove", "ridge", "inset", "outset",
    ];
    for (w of words) {
        if (wcrEql(tok, w)) return true;
    }
    return false;
}

fn wcrSetDecl(wctx: WcrCtx, computed_map: JSValue, imp_set: JSValue, k: []const u8, v: []const u8, is_imp: bool) {
    if (std.mem.eql(u8, k, "--")) return;
    if (!wcrStartsWith(k, "--") && wcrHasGlobalFn(wctx, "__isCssPropertySupported")) {
        const jk = jsNewString(wctx.ctx, k);
        defer JS_FreeValue(wctx.ctx, jk);
        const sup = wcrCallGlobal1(wctx, "__isCssPropertySupported", jk);
        defer JS_FreeValue(wctx.ctx, sup);
        if (JS_ToBool(wctx.ctx, sup) == 0) return;
    }
    if (wcrEql(k, "display") && wcrHasGlobalFn(wctx, "__capsurf_canonicalizeDisplay")) {
        const vl = wcrToLowerAlloc(wctx.alloc, wcrTrim(v));
        if (!wcrIsCssWideKeyword(vl) && wcrIndexOf(vl, "var(") == null) {
            const jv = jsNewString(wctx.ctx, v);
            defer JS_FreeValue(wctx.ctx, jv);
            const can = wcrCallGlobal1(wctx, "__capsurf_canonicalizeDisplay", jv);
            defer JS_FreeValue(wctx.ctx, can);
            if (JS_ToBool(wctx.ctx, can) == 0) return;
        }
    }
    if (!is_imp && wcrSetHas(wctx.ctx, imp_set, k)) return;
    wcrMapSetStr(wctx.ctx, computed_map, k, v);
    if (is_imp) wcrSetAdd(wctx.ctx, imp_set, k);
    if (!wcrStartsWith(k, "--")) {
        wcrBumpVarDeclSeq(wctx, computed_map, k, false);
    }
    if (wcrEql(k, "overflow-x") || wcrEql(k, "overflow-y") || wcrEql(k, "overflow-block") || wcrEql(k, "overflow-inline")) {
        let seq_map = JS_GetPropertyStr(wctx.ctx, computed_map, "_ovSeq");
        if (!wcrIsValidObj(seq_map)) {
            JS_FreeValue(wctx.ctx, seq_map);
            seq_map = JS_Eval(wctx.ctx, "Object.create(null)", 18, "<ovseq>", 0);
            * = JS_SetPropertyStr(wctx.ctx, computed_map, "_ovSeq", JS_DupValue(wctx.ctx, seq_map));
        }
        defer JS_FreeValue(wctx.ctx, seq_map);
        const cnt = wcrGetIntProp(wctx.ctx, computed_map, "_ovSeqCounter", 0) + 1;
        * = JS_SetPropertyStr(wctx.ctx, computed_map, "_ovSeqCounter", jsInt(cnt));
        const kz = wcrDupeZ(wctx.alloc, k);
        * = JS_SetPropertyStr(wctx.ctx, seq_map, kz.ptr, jsInt(cnt));
    }
}

fn wcrBumpVarDeclSeq(wctx: WcrCtx, computed_map: JSValue, k: []const u8, create_if_missing: bool) {
    let seq_map = JS_GetPropertyStr(wctx.ctx, computed_map, "_varDeclSeq");
    if (!wcrIsValidObj(seq_map)) {
        JS_FreeValue(wctx.ctx, seq_map);
        if (!create_if_missing) return;
        seq_map = JS_Eval(wctx.ctx, "Object.create(null)", 18, "<vseq>", 0);
        * = JS_SetPropertyStr(wctx.ctx, computed_map, "_varDeclSeq", JS_DupValue(wctx.ctx, seq_map));
    }
    defer JS_FreeValue(wctx.ctx, seq_map);
    const cnt = wcrGetIntProp(wctx.ctx, computed_map, "_varDeclSeqCounter", 0) + 1;
    * = JS_SetPropertyStr(wctx.ctx, computed_map, "_varDeclSeqCounter", jsInt(cnt));
    const kz = wcrDupeZ(wctx.alloc, k);
    * = JS_SetPropertyStr(wctx.ctx, seq_map, kz.ptr, jsInt(cnt));
}

fn wcrRecordPrevSnapProp(wctx: WcrCtx, computed_map: JSValue, snap_prop: [*:0]const u8, imp_set: JSValue, prev_snap: JSValue, key: []const u8, val: []const u8, is_imp: bool) {
    if (!wcrIsValidObj(prev_snap) || !wcrHasVarOrEnvCall(val)) return;
    if (std.mem.eql(u8, key, "--")) return;
    if (!is_imp && wcrSetHas(wctx.ctx, imp_set, key)) return;
    let pls = JS_GetPropertyStr(wctx.ctx, computed_map, snap_prop);
    if (!wcrIsValidObj(pls)) {
        JS_FreeValue(wctx.ctx, pls);
        pls = JS_Eval(wctx.ctx, "new Map()", 9, "<prevsnap>", 0);
        * = JS_SetPropertyStr(wctx.ctx, computed_map, snap_prop, JS_DupValue(wctx.ctx, pls));
    }
    defer JS_FreeValue(wctx.ctx, pls);
    if (wcrMapHas(wctx.ctx, prev_snap, key)) {
        const pv = wcrMapGet(wctx.ctx, prev_snap, key);
        defer JS_FreeValue(wctx.ctx, pv);
        wcrMapSetVal(wctx.ctx, pls, key, pv);
    } else {
        wcrMapDelete(wctx.ctx, pls, key);
    }
}

fn wcrSetDeclWithSnaps(
    wctx: WcrCtx,
    computed_map: JSValue,
    imp_set: JSValue,
    prev_layer_snap: JSValue,
    prev_rule_snap: JSValue,
    k: []const u8,
    v: []const u8,
    is_imp: bool,
) {
    wcrSetDecl(wctx, computed_map, imp_set, k, v, is_imp);
    wcrRecordPrevSnapProp(wctx, computed_map, "_prevLayerSnap", imp_set, prev_layer_snap, k, v, is_imp);
    wcrRecordPrevSnapProp(wctx, computed_map, "_prevRuleSnap", imp_set, prev_rule_snap, k, v, is_imp);
}

fn wcrNormAlignPart(alloc: std.mem.Allocator, parts: []const []const u8): []const u8 {
    if (parts.len == 2) {
        const p0 = wcrToLowerAlloc(alloc, parts[0]);
        const p1 = wcrToLowerAlloc(alloc, parts[1]);
        if (wcrEql(p0, "first") && wcrEql(p1, "baseline")) return "baseline";
        if (wcrEql(p1, "legacy")) return wcrJoin2(alloc, "legacy ", p0);
        return wcrJoin3(alloc, p0, " ", p1);
    }
    let buf = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < parts.len) : (i += 1) {
        if (i > 0) buf.appendByte(' ') catch {};
        buf.appendSlice(wcrToLowerAlloc(alloc, parts[i])) catch {};
    }
    return buf.toOwnedSlice() catch "";
}

fn wcrJoinSlice(alloc: std.mem.Allocator, parts: []const []const u8, sep: []const u8): []const u8 {
    return std.mem.join(alloc, sep, parts) catch "";
}

fn wcrGetDocIsQuirks(wctx: WcrCtx, element: JSValue): bool {
    if (!wcrIsValidObj(element)) return false;
    const doc = JS_GetPropertyStr(wctx.ctx, element, "ownerDocument");
    defer JS_FreeValue(wctx.ctx, doc);
    if (!wcrIsValidObj(doc)) return false;
    const cm = JS_GetPropertyStr(wctx.ctx, doc, "compatMode");
    defer JS_FreeValue(wctx.ctx, cm);
    const cm_s = wcrJsToStr(wctx.ctx, wctx.alloc, cm);
    return wcrEql(cm_s, "BackCompat");
}

fn wcrIsUnitlessQuirkProp(key: []const u8): bool {
    return wcrEql(key, "background-position") ||
        wcrEql(key, "border-spacing") ||
        wcrEql(key, "border-top-width") ||
        wcrEql(key, "border-right-width") ||
        wcrEql(key, "border-bottom-width") ||
        wcrEql(key, "border-left-width") ||
        wcrEql(key, "border-width") ||
        wcrEql(key, "bottom") ||
        wcrEql(key, "clip") ||
        wcrEql(key, "font-size") ||
        wcrEql(key, "height") ||
        wcrEql(key, "left") ||
        wcrEql(key, "letter-spacing") ||
        wcrEql(key, "margin-right") ||
        wcrEql(key, "margin-left") ||
        wcrEql(key, "margin-top") ||
        wcrEql(key, "margin-bottom") ||
        wcrEql(key, "margin") ||
        wcrEql(key, "max-height") ||
        wcrEql(key, "max-width") ||
        wcrEql(key, "min-height") ||
        wcrEql(key, "min-width") ||
        wcrEql(key, "padding-top") ||
        wcrEql(key, "padding-right") ||
        wcrEql(key, "padding-bottom") ||
        wcrEql(key, "padding-left") ||
        wcrEql(key, "padding") ||
        wcrEql(key, "right") ||
        wcrEql(key, "text-indent") ||
        wcrEql(key, "top") ||
        wcrEql(key, "vertical-align") ||
        wcrEql(key, "width") ||
        wcrEql(key, "word-spacing");
}

fn wcrIsExcludedQuirkShorthand(key: []const u8): bool {
    return wcrEql(key, "border") ||
        wcrEql(key, "border-top") ||
        wcrEql(key, "border-right") ||
        wcrEql(key, "border-bottom") ||
        wcrEql(key, "border-left") ||
        wcrEql(key, "outline");
}

fn wcrIsHashlessHexQuirkProp(key: []const u8): bool {
    return wcrEql(key, "background-color") ||
        wcrEql(key, "border-color") ||
        wcrEql(key, "border-top-color") ||
        wcrEql(key, "border-right-color") ||
        wcrEql(key, "border-bottom-color") ||
        wcrEql(key, "border-left-color") ||
        wcrEql(key, "color");
}

fn wcrIsCssWideKeywordVal(val_low: []const u8): bool {
    return wcrEql(val_low, "initial") ||
        wcrEql(val_low, "inherit") ||
        wcrEql(val_low, "unset") ||
        wcrEql(val_low, "revert") ||
        wcrEql(val_low, "revert-layer") ||
        wcrEql(val_low, "revert-rule");
}

fn wcrIsAsciiHex(c: u8): bool {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

fn wcrHexDigitVal(c: u8): u32 {
    if (c >= '0' && c <= '9') return @as(u32, c - '0');
    if (c >= 'a' && c <= 'f') return @as(u32, c - 'a' + 10);
    return @as(u32, c - 'A' + 10);
}

fn wcrUnescapeIdentHex(alloc: std.mem.Allocator, s: []const u8): ([]const u8)? {
    if (s.len == 0) return null;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (ch == '\\') {
            if (i + 1 >= s.len) return null;
            if (!wcrIsAsciiHex(s[i + 1])) return null;
            i += 1;
            let cp: u32 = 0;
            let count: usize = 0;
            while (i < s.len && count < 6 && wcrIsAsciiHex(s[i])) : (count += 1) {
                cp = (cp << 4) | wcrHexDigitVal(s[i]);
                i += 1;
            }
            if (i < s.len) {
                if (s[i] == '\r' && i + 1 < s.len && s[i + 1] == '\n') {
                    i += 2;
                } else if (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r' || s[i] == '\x0c') {
                    i += 1;
                }
            }
            if (cp > 0x7F) return null;
            const c8 = @as(u8, @intCast(cp));
            if (!wcrIsAsciiHex(c8)) return null;
            out.appendByte(c8) catch return null;
        } else {
            if (!wcrIsAsciiHex(ch)) return null;
            out.appendByte(ch) catch return null;
            i += 1;
        }
    }
    return out.toOwnedSlice() catch "";
}

fn wcrTryParseQuirkyColor(alloc: std.mem.Allocator, raw_tok: []const u8): ([]const u8)? {
    const tok = wcrTrim(raw_tok);
    if (tok.len == 0) return null;
    if (wcrIsDigit(tok[0]) || (tok[0] == '+' && tok.len >= 2 && wcrIsDigit(tok[1]))) {
        let pos: usize = if (tok[0] == '+') 1 else 0;
        const dig_start = pos;
        while (pos < tok.len && wcrIsDigit(tok[pos])) : (pos += 1) {}
        const digits = tok[dig_start..pos];
        if (digits.len == 0 || digits.len > 6) return null;
        if (pos < tok.len) {
            if (tok[pos] == '.') return null;
            if (tok[pos] == 'e' || tok[pos] == 'E') {
                if (pos + 1 < tok.len && wcrIsDigit(tok[pos + 1])) return null;
                if (pos + 2 < tok.len && (tok[pos + 1] == '+' || tok[pos + 1] == '-') && wcrIsDigit(tok[pos + 2])) return null;
            }
            const uch = tok[pos];
            if (!((uch >= 'a' && uch <= 'f') || (uch >= 'A' && uch <= 'F') || uch == '\\')) return null;
            const unit_hex = wcrUnescapeIdentHex(alloc, tok[pos..]) orelse return null;
            const total_len = digits.len + unit_hex.len;
            if (total_len == 0 || total_len > 6) return null;
            let buf = unsafe { alloc.alloc(u8, 7) } catch return null;
            buf[0] = '#';
            const pad = 6 - total_len;
            let k: usize = 0;
            while (k < pad) : (k += 1) buf[1 + k] = '0';
            unsafe { @memcpy(buf[1 + pad .. 1 + pad + digits.len], digits); }
            unsafe { @memcpy(buf[1 + pad + digits.len .. 7], unit_hex); }
            return buf;
        } else {
            let buf = unsafe { alloc.alloc(u8, 7) } catch return null;
            buf[0] = '#';
            const pad = 6 - digits.len;
            let k: usize = 0;
            while (k < pad) : (k += 1) buf[1 + k] = '0';
            unsafe { @memcpy(buf[1 + pad .. 7], digits); }
            return buf;
        }
    }
    if ((tok[0] >= 'a' && tok[0] <= 'f') || (tok[0] >= 'A' && tok[0] <= 'F') || tok[0] == '\\') {
        const ident_hex = wcrUnescapeIdentHex(alloc, tok) orelse return null;
        if (ident_hex.len != 3 && ident_hex.len != 6) return null;
        let buf = unsafe { alloc.alloc(u8, 1 + ident_hex.len) } catch return null;
        buf[0] = '#';
        unsafe { @memcpy(buf[1 .. 1 + ident_hex.len], ident_hex); }
        return buf;
    }
    return null;
}

fn wcrRewriteClampInColorForValidation(alloc: std.mem.Allocator, raw: []const u8): ([]const u8)? {
    if (wcrIndexOfIgnoreCase(raw, "clamp(") == null) return null;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    let changed = false;
    while (i < raw.len) {
        if (i + 6 <= raw.len && wcrStartsWithIgnoreCase(raw[i..], "clamp(") && (i == 0 || !wcrIsIdentChar(raw[i - 1]))) {
            let d: i32 = 1;
            let j: usize = i + 6;
            while (j < raw.len && d > 0) : (j += 1) {
                if (raw[j] == '(') d += 1
                else if (raw[j] == ')') d -= 1;
            }
            if (d != 0) return null;
            const inner = raw[i + 6 .. j - 1];
            const parts = wcrSplitTopLevelComma(alloc, inner);
            if (parts.items.len != 3) return null;
            const p0 = wcrTrim(parts.items[0]);
            const p1 = wcrTrim(parts.items[1]);
            const p2 = wcrTrim(parts.items[2]);
            if (p0.len == 0 || p1.len == 0 || p2.len == 0) return null;
            if (wcrEqlIgnoreCase(p1, "none")) return null;
            let pi: usize = 0;
            while (pi < 3) : (pi += 1) {
                const pt = wcrTrim(parts.items[pi]);
                if (wcrIndexOfIgnoreCase(pt, "px") != null || wcrIndexOfIgnoreCase(pt, "em") != null ||
                    wcrIndexOfIgnoreCase(pt, "rem") != null || wcrIndexOfIgnoreCase(pt, "vh") != null ||
                    wcrIndexOfIgnoreCase(pt, "vw") != null || wcrIndexOfIgnoreCase(pt, "ms") != null) {
                    return null;
                }
            }
            out.appendSlice("calc(") catch return null;
            out.appendSlice(p1) catch return null;
            out.appendByte(')') catch return null;
            changed = true;
            i = j;
            continue;
        }
        out.appendByte(raw[i]) catch return null;
        i += 1;
    }
    return if (changed) (out.toOwnedSlice() catch null) else null;
}

fn wcrIsValidStandardColor(wctx: WcrCtx, tok: []const u8): bool {
    if (tok.len == 0) return false;
    // Fast-reject inputs that can never be valid standard CSS colors
    if (tok[0] >= '0' && tok[0] <= '9') return false;
    if (tok.len > 200 && std.mem.indexOfScalar(u8, tok, '(') == null) return false;
    if (!wcrHasGlobalFn(wctx, "__capsurf_isValidColor")) return true;
    const jv = jsNewString(wctx.ctx, tok);
    defer JS_FreeValue(wctx.ctx, jv);
    const ok = wcrCallGlobal1(wctx, "__capsurf_isValidColor", jv);
    defer JS_FreeValue(wctx.ctx, ok);
    if (JS_ToBool(wctx.ctx, ok) != 0) return true;
    if (rewritten := wcrRewriteClampInColorForValidation(wctx.alloc, tok)) {
        const jv2 = jsNewString(wctx.ctx, rewritten);
        defer JS_FreeValue(wctx.ctx, jv2);
        const ok2 = wcrCallGlobal1(wctx, "__capsurf_isValidColor", jv2);
        defer JS_FreeValue(wctx.ctx, ok2);
        return JS_ToBool(wctx.ctx, ok2) != 0;
    }
    return false;
}

fn wcrValidateAndNormQuirkColorValue(
    wctx: WcrCtx,
    key: []const u8,
    val: []const u8,
    val_low: []const u8,
    is_quirks: bool,
): ([]const u8)? {
    if (wcrIsCssWideKeywordVal(val_low) || wcrHasVarOrEnvCall(val_low)) return val;
    if (wcrEql(key, "border-color")) {
        const toks = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
        if (toks.items.len == 0 || toks.items.len > 4) return null;
        let norm_parts = ManagedVec<[]const u8>.init(wctx.alloc);
        for (tk of toks.items) {
            if (wcrIsValidStandardColor(wctx, tk)) {
                norm_parts.push(tk) catch return null;
            } else if (is_quirks) {
                const q = wcrTryParseQuirkyColor(wctx.alloc, tk) orelse return null;
                norm_parts.push(q) catch return null;
            } else {
                return null;
            }
        }
        return wcrJoinSlice(wctx.alloc, norm_parts.items, " ");
    }
    if (wcrIsValidStandardColor(wctx, val)) return val;
    if (is_quirks && wcrIsHashlessHexQuirkProp(key)) {
        return wcrTryParseQuirkyColor(wctx.alloc, val);
    }
    return null;
}

fn wcrParseStrictCssNumber(tok: []const u8): f64? {
    if (tok.len == 0) return null;
    let i: usize = 0;
    if (tok[i] == '+' || tok[i] == '-') i += 1;
    let has_digits = false;
    while (i < tok.len && wcrIsDigit(tok[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < tok.len && tok[i] == '.') {
        i += 1;
        while (i < tok.len && wcrIsDigit(tok[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return null;
    if (i < tok.len && (tok[i] == 'e' || tok[i] == 'E')) {
        i += 1;
        if (i < tok.len && (tok[i] == '+' || tok[i] == '-')) i += 1;
        let has_exp = false;
        while (i < tok.len && wcrIsDigit(tok[i])) : (i += 1) {
            has_exp = true;
        }
        if (!has_exp) return null;
    }
    if (i != tok.len) return null;
    const v = std.fmt.parseFloat(f64, tok) catch return null;
    if (!std.math.isFinite(v)) return null;
    return v;
}

fn wcrIsValidLengthUnitLower(unit: []const u8): bool {
    if (unit.len == 0) return false;
    if (wcrEql(unit, "%")) return true;
    return wcrEql(unit, "px") || wcrEql(unit, "em") || wcrEql(unit, "rem") ||
        wcrEql(unit, "ex") || wcrEql(unit, "rex") || wcrEql(unit, "cap") || wcrEql(unit, "rcap") ||
        wcrEql(unit, "ch") || wcrEql(unit, "rch") || wcrEql(unit, "ic") || wcrEql(unit, "ric") ||
        wcrEql(unit, "lh") || wcrEql(unit, "rlh") ||
        wcrEql(unit, "vw") || wcrEql(unit, "vh") || wcrEql(unit, "vi") || wcrEql(unit, "vb") ||
        wcrEql(unit, "vmin") || wcrEql(unit, "vmax") ||
        wcrEql(unit, "svw") || wcrEql(unit, "svh") || wcrEql(unit, "svi") || wcrEql(unit, "svb") ||
        wcrEql(unit, "svmin") || wcrEql(unit, "svmax") ||
        wcrEql(unit, "lvw") || wcrEql(unit, "lvh") || wcrEql(unit, "lvi") || wcrEql(unit, "lvb") ||
        wcrEql(unit, "lvmin") || wcrEql(unit, "lvmax") ||
        wcrEql(unit, "dvw") || wcrEql(unit, "dvh") || wcrEql(unit, "dvi") || wcrEql(unit, "dvb") ||
        wcrEql(unit, "dvmin") || wcrEql(unit, "dvmax") ||
        wcrEql(unit, "cqw") || wcrEql(unit, "cqh") || wcrEql(unit, "cqi") || wcrEql(unit, "cqb") ||
        wcrEql(unit, "cqmin") || wcrEql(unit, "cqmax") ||
        wcrEql(unit, "cm") || wcrEql(unit, "mm") || wcrEql(unit, "q") ||
        wcrEql(unit, "in") || wcrEql(unit, "pc") || wcrEql(unit, "pt");
}

fn wcrIsMathFuncToken(tl: []const u8): bool {
    if (tl.len < 6 || tl[tl.len - 1] != ')') return false;
    return wcrStartsWith(tl, "calc(") || wcrStartsWith(tl, "min(") || wcrStartsWith(tl, "max(") ||
        wcrStartsWith(tl, "clamp(") || wcrStartsWith(tl, "abs(") || wcrStartsWith(tl, "sign(") ||
        wcrStartsWith(tl, "round(") || wcrStartsWith(tl, "mod(") || wcrStartsWith(tl, "rem(") ||
        wcrStartsWith(tl, "calc-size(") || wcrStartsWith(tl, "anchor(") || wcrStartsWith(tl, "anchor-size(") ||
        wcrStartsWith(tl, "fit-content(") || wcrStartsWith(tl, "attr(");
}

fn wcrHasLengthUnitInExpr(tl: []const u8): bool {
    if (wcrStartsWith(tl, "calc-size(") || wcrStartsWith(tl, "anchor(") || wcrStartsWith(tl, "anchor-size(") ||
        wcrStartsWith(tl, "fit-content(") || wcrStartsWith(tl, "attr("))
    {
        return true;
    }
    let i: usize = 0;
    while (i < tl.len) {
        if (wcrIsDigit(tl[i]) || (tl[i] == '.' && i + 1 < tl.len && wcrIsDigit(tl[i + 1]))) {
            while (i < tl.len && (wcrIsDigit(tl[i]) || tl[i] == '.')) : (i += 1) {}
            if (i < tl.len && tl[i] == '%') return true;
            const u_start = i;
            while (i < tl.len && wcrIsAlpha(tl[i])) : (i += 1) {}
            if (i > u_start && wcrIsValidLengthUnitLower(tl[u_start..i])) return true;
            continue;
        }
        i += 1;
    }
    return false;
}

fn wcrIsQuirkPropKeyword(key: []const u8, tl: []const u8): bool {
    if (wcrEql(key, "background-position")) {
        return wcrEql(tl, "left") || wcrEql(tl, "right") || wcrEql(tl, "top") || wcrEql(tl, "bottom") || wcrEql(tl, "center");
    }
    if (wcrEql(key, "border-width") || wcrEql(key, "border-top-width") || wcrEql(key, "border-right-width") ||
        wcrEql(key, "border-bottom-width") || wcrEql(key, "border-left-width") || wcrEql(key, "outline-width"))
    {
        return wcrEql(tl, "thin") || wcrEql(tl, "medium") || wcrEql(tl, "thick") || wcrEql(tl, "hairline");
    }
    if (wcrEql(key, "font-size")) {
        return wcrEql(tl, "xx-small") || wcrEql(tl, "x-small") || wcrEql(tl, "small") || wcrEql(tl, "medium") ||
            wcrEql(tl, "large") || wcrEql(tl, "x-large") || wcrEql(tl, "xx-large") || wcrEql(tl, "xxx-large") ||
            wcrEql(tl, "smaller") || wcrEql(tl, "larger") || wcrEql(tl, "math");
    }
    if (wcrEql(key, "letter-spacing") || wcrEql(key, "word-spacing")) {
        return wcrEql(tl, "normal");
    }
    if (wcrEql(key, "vertical-align")) {
        return wcrEql(tl, "baseline") || wcrEql(tl, "sub") || wcrEql(tl, "super") || wcrEql(tl, "text-top") ||
            wcrEql(tl, "text-bottom") || wcrEql(tl, "middle") || wcrEql(tl, "top") || wcrEql(tl, "bottom");
    }
    if (wcrEql(key, "top") || wcrEql(key, "right") || wcrEql(key, "bottom") || wcrEql(key, "left") ||
        wcrEql(key, "margin") || wcrEql(key, "margin-top") || wcrEql(key, "margin-right") ||
        wcrEql(key, "margin-bottom") || wcrEql(key, "margin-left"))
    {
        return wcrEql(tl, "auto");
    }
    if (wcrEql(key, "width") || wcrEql(key, "height") || wcrEql(key, "min-width") || wcrEql(key, "min-height")) {
        return wcrEql(tl, "auto") || wcrEql(tl, "max-content") || wcrEql(tl, "min-content") ||
            wcrEql(tl, "fit-content") || wcrEql(tl, "stretch") || wcrEql(tl, "available") ||
            wcrEql(tl, "-webkit-fill-available") || wcrEql(tl, "normal");
    }
    if (wcrEql(key, "max-width") || wcrEql(key, "max-height")) {
        return wcrEql(tl, "none") || wcrEql(tl, "auto") || wcrEql(tl, "max-content") || wcrEql(tl, "min-content") ||
            wcrEql(tl, "fit-content") || wcrEql(tl, "stretch") || wcrEql(tl, "available") ||
            wcrEql(tl, "-webkit-fill-available");
    }
    return false;
}

fn wcrValidateAndNormSingleLenTok(alloc: std.mem.Allocator, key: []const u8, tok: []const u8, allow_quirk: bool, changed: *bool): ([]const u8)? {
    const t = wcrTrim(tok);
    if (t.len == 0) return null;
    if (wcrIndexOfByte(t, '\\') != null) return null;
    const tl = wcrToLowerAlloc(alloc, t);
    if (wcrIsQuirkPropKeyword(key, tl)) return t;
    if (wcrIsMathFuncToken(tl)) {
        if (!wcrHasLengthUnitInExpr(tl)) return null;
        return t;
    }
    if (num := wcrParseStrictCssNumber(t)) {
        if (num == 0.0) return t;
        if (!allow_quirk) return null;
        changed.* = true;
        const stripped = if (t[0] == '+') t[1..] else t;
        return std.fmt.allocPrint(alloc, "{s}px", .{stripped}) catch return null;
    }
    if (nu := wcrParseNumAndUnit(tl)) {
        if (nu.unit.len > 0 && wcrIsValidLengthUnitLower(nu.unit) && wcrParseStrictCssNumber(nu.num) != null) {
            return t;
        }
    }
    return null;
}

fn wcrValidateAndNormQuirkLengthValue(alloc: std.mem.Allocator, key: []const u8, val: []const u8, val_low: []const u8, allow_quirk: bool): ([]const u8)? {
    if (wcrIsCssWideKeyword(val_low)) return val;
    if (wcrHasVarOrEnvCall(val_low)) return val;

    if (wcrEql(key, "clip")) {
        if (wcrEql(val_low, "auto")) return val;
        if (!wcrStartsWith(val_low, "rect(") || val_low[val_low.len - 1] != ')') return null;
        const inner = val[5 .. val.len - 1];
        let args: [4][]const u8 = ["", "", "", ""];
        let ai: usize = 0;
        let start: usize = 0;
        let depth: i32 = 0;
        let i: usize = 0;
        while (i <= inner.len) : (i += 1) {
            if (i < inner.len) {
                if (inner[i] == '(') depth += 1
                else if (inner[i] == ')' && depth > 0) depth -= 1;
            }
            if (i == inner.len || (depth == 0 && inner[i] == ',')) {
                if (ai >= 4) return null;
                args[ai] = wcrTrim(inner[start..i]);
                ai += 1;
                start = i + 1;
            }
        }
        if (ai != 4) return null;
        let changed = false;
        let out_args: [4][]const u8 = ["", "", "", ""];
        let k: usize = 0;
        while (k < 4) : (k += 1) {
            if (wcrEqlIgnoreCase(args[k], "auto")) {
                out_args[k] = args[k];
            } else {
                const norm_opt = wcrValidateAndNormSingleLenTok(alloc, key, args[k], allow_quirk, &changed);
                if (norm_opt == null) return null;
                out_args[k] = norm_opt.?;
            }
        }
        if (!changed) return val;
        return std.fmt.allocPrint(alloc, "rect({s}, {s}, {s}, {s})", .{ out_args[0], out_args[1], out_args[2], out_args[3] }) catch return null;
    }

    if (wcrEql(key, "background-position")) {
        let changed = false;
        let out_layers = ManagedVec<[]const u8>.init(alloc);
        let start: usize = 0;
        let depth: i32 = 0;
        let i: usize = 0;
        while (i <= val.len) : (i += 1) {
            if (i < val.len) {
                if (val[i] == '(') depth += 1
                else if (val[i] == ')' && depth > 0) depth -= 1;
            }
            if (i == val.len || (depth == 0 && val[i] == ',')) {
                const layer = wcrTrim(val[start..i]);
                if (layer.len == 0) return null;
                const toks = wcrSplitCssTopLevelWhitespace(alloc, layer);
                if (toks.items.len < 1 || toks.items.len > 4) return null;
                let out_toks = ManagedVec<[]const u8>.init(alloc);
                for (tk of toks.items) {
                    const n_opt = wcrValidateAndNormSingleLenTok(alloc, key, tk, allow_quirk, &changed);
                    if (n_opt == null) return null;
                    out_toks.push(n_opt.?) catch return null;
                }
                out_layers.push(wcrJoinSlice(alloc, out_toks.items, " ")) catch return null;
                start = i + 1;
            }
        }
        if (!changed) return val;
        return wcrJoinSlice(alloc, out_layers.items, ", ");
    }

    if (wcrEql(key, "text-indent")) {
        const toks = wcrSplitCssTopLevelWhitespace(alloc, val);
        if (toks.items.len < 1 || toks.items.len > 3) return null;
        let changed = false;
        let len_count: usize = 0;
        let out_toks = ManagedVec<[]const u8>.init(alloc);
        for (tk of toks.items) {
            if (wcrEqlIgnoreCase(tk, "hanging") || wcrEqlIgnoreCase(tk, "each-line")) {
                out_toks.push(tk) catch return null;
            } else {
                const n_opt = wcrValidateAndNormSingleLenTok(alloc, key, tk, allow_quirk, &changed);
                if (n_opt == null) return null;
                len_count += 1;
                out_toks.push(n_opt.?) catch return null;
            }
        }
        if (len_count != 1) return null;
        if (!changed) return val;
        return wcrJoinSlice(alloc, out_toks.items, " ");
    }

    const max_toks: usize = if (wcrEql(key, "margin") || wcrEql(key, "padding") || wcrEql(key, "border-width"))
        4
    else if (wcrEql(key, "border-spacing"))
        2
    else
        1;
    const toks = wcrSplitCssTopLevelWhitespace(alloc, val);
    if (toks.items.len < 1 || toks.items.len > max_toks) return null;
    let changed = false;
    let out_toks = ManagedVec<[]const u8>.init(alloc);
    for (tk of toks.items) {
        const n_opt = wcrValidateAndNormSingleLenTok(alloc, key, tk, allow_quirk, &changed);
        if (n_opt == null) return null;
        out_toks.push(n_opt.?) catch return null;
    }
    if (!changed) return val;
    return wcrJoinSlice(alloc, out_toks.items, " ");
}

fn wcrHasNonZeroBareNumberToken(alloc: std.mem.Allocator, val: []const u8): bool {
    const toks = wcrSplitCssTopLevelWhitespace(alloc, val);
    for (tk of toks.items) {
        if (num := wcrParseStrictCssNumber(tk)) {
            if (num != 0.0) return true;
        }
    }
    return false;
}

fn wcrParseDeclarationsBlockInto(
    wctx: WcrCtx,
    element: JSValue,
    decl_block: []const u8,
    computed_map: JSValue,
    imp_filter: []const u8,
    prev_layer_snap: JSValue,
    prev_rule_snap: JSValue,
) {
    if (!wcrIsValidObj(computed_map)) return;
    let imp_set = JS_GetPropertyStr(wctx.ctx, computed_map, "_importantKeys");
    if (!wcrIsValidObj(imp_set)) {
        JS_FreeValue(wctx.ctx, imp_set);
        imp_set = JS_Eval(wctx.ctx, "new Set()", 9, "<impset>", 0);
        * = JS_SetPropertyStr(wctx.ctx, computed_map, "_importantKeys", JS_DupValue(wctx.ctx, imp_set));
    }
    defer JS_FreeValue(wctx.ctx, imp_set);

    const has_is_valid = wcrHasGlobalFn(wctx, "__capsurf_isValidCssValue");
    const has_expand_sh = wcrHasGlobalFn(wctx, "__capsurf_expandShorthand");

    let has_quirks_cached = false;
    let is_quirks_doc = false;

    const decls = wcrSplitCssDeclarations(wctx.alloc, decl_block);
    for (raw_d of decls.items) {
        const d = wcrTrim(raw_d);
        if (d.len == 0) continue;
        const colon_opt = wcrIndexOfByte(d, ':');
        if (colon_opt == null) continue;
        const colon = colon_opt.?;
        const prop = wcrTrim(d[0..colon]);
        if (prop.len == 0) continue;
        let val = wcrTrim(d[colon + 1 ..]);
        let is_imp = false;
        if (wcrEndsWithIgnoreCase(val, "!important")) {
            is_imp = true;
            val = wcrTrim(val[0 .. val.len - 10]);
        }
        if (wcrEql(imp_filter, "normal") && is_imp) continue;
        if (wcrEql(imp_filter, "important") && !is_imp) continue;

        const p_low = wcrToLowerAlloc(wctx.alloc, prop);
        const key = if (wcrStartsWith(prop, "--")) prop else if (wcrEql(p_low, "-webkit-border-radius")) "border-radius" else if (wcrEql(p_low, "word-wrap")) "overflow-wrap" else p_low;
        if (!wcrStartsWith(key, "--") && wcrHasInvalidVarCall(val)) continue;
        if (wcrStartsWith(key, "--") && !wcrIsValidCustomPropValue(val)) continue;
        const val_low = wcrToLowerAlloc(wctx.alloc, wcrTrim(val));

        if (wcrIsExcludedQuirkShorthand(key)) {
            if (!wcrHasVarOrEnvCall(val_low)) {
                if (wcrHasNonZeroBareNumberToken(wctx.alloc, val)) continue;
                if (has_is_valid) {
                    const jk_v = jsNewString(wctx.ctx, key);
                    defer JS_FreeValue(wctx.ctx, jk_v);
                    const jv_v = jsNewString(wctx.ctx, val);
                    defer JS_FreeValue(wctx.ctx, jv_v);
                    const ok_v = wcrCallGlobal2(wctx, "__capsurf_isValidCssValue", jk_v, jv_v);
                    defer JS_FreeValue(wctx.ctx, ok_v);
                    if (JS_ToBool(wctx.ctx, ok_v) == 0) continue;
                }
            }
        } else if (wcrEql(key, "outline-width")) {
            if (wcrValidateAndNormQuirkLengthValue(wctx.alloc, key, val, val_low, false) == null) continue;
        } else if (wcrIsUnitlessQuirkProp(key)) {
            if (!has_quirks_cached) {
                is_quirks_doc = wcrGetDocIsQuirks(wctx, element);
                has_quirks_cached = true;
            }
            const q_norm = wcrValidateAndNormQuirkLengthValue(wctx.alloc, key, val, val_low, is_quirks_doc);
            if (q_norm == null) continue;
            val = q_norm.?;
        } else if (wcrIsHashlessHexQuirkProp(key)) {
            if (!has_quirks_cached) {
                is_quirks_doc = wcrGetDocIsQuirks(wctx, element);
                has_quirks_cached = true;
            }
            const c_norm = wcrValidateAndNormQuirkColorValue(wctx, key, val, val_low, is_quirks_doc);
            if (c_norm == null) continue;
            val = c_norm.?;
        } else if (wcrEql(key, "outline-color")) {
            if (!wcrEql(val_low, "invert")) {
                const c_norm = wcrValidateAndNormQuirkColorValue(wctx, key, val, val_low, false);
                if (c_norm == null) continue;
                val = c_norm.?;
            }
        }

        if (wcrEql(key, "all")) {
            if (wcrEql(val_low, "revert-layer") || wcrEql(val_low, "revert-rule")) {
                const snap = if (wcrEql(val_low, "revert-rule")) prev_rule_snap else prev_layer_snap;
                const keys_arr = wcrMapKeysArray(wctx, computed_map);
                defer JS_FreeValue(wctx.ctx, keys_arr);
                const klen = wcrGetArrayLen(wctx.ctx, keys_arr);
                let ki: u32 = 0;
                while (ki < klen) : (ki += 1) {
                    const k_js = JS_GetPropertyUint32(wctx.ctx, keys_arr, ki);
                    defer JS_FreeValue(wctx.ctx, k_js);
                    const ck = wcrJsToStr(wctx.ctx, wctx.alloc, k_js);
                    if (wcrStartsWith(ck, "--")) continue;
                    if (!is_imp && wcrSetHas(wctx.ctx, imp_set, ck)) continue;
                    if (wcrIsValidObj(snap) && wcrMapHas(wctx.ctx, snap, ck)) {
                        const sv = wcrMapGet(wctx.ctx, snap, ck);
                        defer JS_FreeValue(wctx.ctx, sv);
                        wcrMapSetVal(wctx.ctx, computed_map, ck, sv);
                    } else {
                        wcrMapDelete(wctx.ctx, computed_map, ck);
                    }
                }
                if (wcrIsValidObj(snap)) {
                    const skeys = wcrMapKeysArray(wctx, snap);
                    defer JS_FreeValue(wctx.ctx, skeys);
                    const slen = wcrGetArrayLen(wctx.ctx, skeys);
                    let si: u32 = 0;
                    while (si < slen) : (si += 1) {
                        const pk_js = JS_GetPropertyUint32(wctx.ctx, skeys, si);
                        defer JS_FreeValue(wctx.ctx, pk_js);
                        const pk = wcrJsToStr(wctx.ctx, wctx.alloc, pk_js);
                        if (!wcrStartsWith(pk, "--") && (is_imp || !wcrSetHas(wctx.ctx, imp_set, pk))) {
                            const pv = wcrMapGet(wctx.ctx, snap, pk);
                            defer JS_FreeValue(wctx.ctx, pv);
                            wcrMapSetVal(wctx.ctx, computed_map, pk, pv);
                        }
                    }
                }
            } else if (wcrEql(val_low, "initial")) {
                const keys_arr = wcrMapKeysArray(wctx, computed_map);
                defer JS_FreeValue(wctx.ctx, keys_arr);
                const klen = wcrGetArrayLen(wctx.ctx, keys_arr);
                let ki: u32 = 0;
                while (ki < klen) : (ki += 1) {
                    const k_js = JS_GetPropertyUint32(wctx.ctx, keys_arr, ki);
                    defer JS_FreeValue(wctx.ctx, k_js);
                    const ck = wcrJsToStr(wctx.ctx, wctx.alloc, k_js);
                    if (!wcrStartsWith(ck, "--") && (is_imp || !wcrSetHas(wctx.ctx, imp_set, ck))) {
                        wcrMapDelete(wctx.ctx, computed_map, ck);
                    }
                }
            } else if (wcrEql(val_low, "unset")) {
                const keys_arr = wcrMapKeysArray(wctx, computed_map);
                defer JS_FreeValue(wctx.ctx, keys_arr);
                const klen = wcrGetArrayLen(wctx.ctx, keys_arr);
                let ki: u32 = 0;
                while (ki < klen) : (ki += 1) {
                    const k_js = JS_GetPropertyUint32(wctx.ctx, keys_arr, ki);
                    defer JS_FreeValue(wctx.ctx, k_js);
                    const ck = wcrJsToStr(wctx.ctx, wctx.alloc, k_js);
                    if (wcrStartsWith(ck, "--") || (!is_imp && wcrSetHas(wctx.ctx, imp_set, ck))) continue;
                    if (wcrIsInheritedCssProp(ck)) {
                        wcrMapSetStr(wctx.ctx, computed_map, ck, "inherit");
                    } else {
                        wcrMapDelete(wctx.ctx, computed_map, ck);
                    }
                }
            } else if (wcrEql(val_low, "inherit")) {
                const keys_arr = wcrMapKeysArray(wctx, computed_map);
                defer JS_FreeValue(wctx.ctx, keys_arr);
                const klen = wcrGetArrayLen(wctx.ctx, keys_arr);
                let ki: u32 = 0;
                while (ki < klen) : (ki += 1) {
                    const k_js = JS_GetPropertyUint32(wctx.ctx, keys_arr, ki);
                    defer JS_FreeValue(wctx.ctx, k_js);
                    const ck = wcrJsToStr(wctx.ctx, wctx.alloc, k_js);
                    if (!wcrStartsWith(ck, "--") && (is_imp || !wcrSetHas(wctx.ctx, imp_set, ck))) {
                        wcrMapSetStr(wctx.ctx, computed_map, ck, "inherit");
                    }
                }
            } else if (wcrEql(val_low, "revert")) {
                const keys_arr = wcrMapKeysArray(wctx, computed_map);
                defer JS_FreeValue(wctx.ctx, keys_arr);
                const klen = wcrGetArrayLen(wctx.ctx, keys_arr);
                let ki: u32 = 0;
                while (ki < klen) : (ki += 1) {
                    const k_js = JS_GetPropertyUint32(wctx.ctx, keys_arr, ki);
                    defer JS_FreeValue(wctx.ctx, k_js);
                    const ck = wcrJsToStr(wctx.ctx, wctx.alloc, k_js);
                    if (!wcrStartsWith(ck, "--") && !wcrEql(ck, "direction") && !wcrEql(ck, "unicode-bidi") && (is_imp || !wcrSetHas(wctx.ctx, imp_set, ck))) {
                        wcrMapSetStr(wctx.ctx, computed_map, ck, "revert");
                    }
                }
            }
            continue;
        }

        if (wcrEql(val_low, "revert-layer") || wcrEql(val_low, "revert-rule")) {
            if (!is_imp && wcrSetHas(wctx.ctx, imp_set, key)) continue;
            const snap = if (wcrEql(val_low, "revert-rule")) prev_rule_snap else prev_layer_snap;
            if (wcrIsValidObj(snap) && wcrMapHas(wctx.ctx, snap, key)) {
                const sv = wcrMapGet(wctx.ctx, snap, key);
                defer JS_FreeValue(wctx.ctx, sv);
                const sv_str = wcrJsToStr(wctx.ctx, wctx.alloc, sv);
                wcrSetDecl(wctx, computed_map, imp_set, key, sv_str, is_imp);
            } else {
                wcrMapDelete(wctx.ctx, computed_map, key);
            }
            continue;
        }

        if (wcrEql(key, "font") && !wcrHasVarOrEnvCall(val_low) && has_is_valid) {
            const jf = jsNewString(wctx.ctx, "font");
            defer JS_FreeValue(wctx.ctx, jf);
            const jv = jsNewString(wctx.ctx, val);
            defer JS_FreeValue(wctx.ctx, jv);
            const ok = wcrCallGlobal2(wctx, "__capsurf_isValidCssValue", jf, jv);
            defer JS_FreeValue(wctx.ctx, ok);
            if (JS_ToBool(wctx.ctx, ok) == 0) continue;
        }

        wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, key, val, is_imp);

        if (!wcrStartsWith(key, "--") && wcrHasVarOrEnvCall(val)) {
            const sh_map = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_shorthandLonghands");
            defer JS_FreeValue(wctx.ctx, sh_map);
            if (wcrIsValidObj(sh_map)) {
                const kz = wcrDupeZ(wctx.alloc, key);
                const lhs_js = JS_GetPropertyStr(wctx.ctx, sh_map, kz.ptr);
                defer JS_FreeValue(wctx.ctx, lhs_js);
                if (JS_IsArray(lhs_js)) {
                    wcrBumpVarDeclSeq(wctx, computed_map, key, true);
                    const llen = wcrGetArrayLen(wctx.ctx, lhs_js);
                    let li: u32 = 0;
                    while (li < llen) : (li += 1) {
                        const l_js = JS_GetPropertyUint32(wctx.ctx, lhs_js, li);
                        defer JS_FreeValue(wctx.ctx, l_js);
                        const lh = wcrJsToStr(wctx.ctx, wctx.alloc, l_js);
                        if (lh.len == 0) continue;
                        if (is_imp || !wcrSetHas(wctx.ctx, imp_set, lh)) {
                            wcrMapDelete(wctx.ctx, computed_map, lh);
                            if (is_imp) wcrSetAdd(wctx.ctx, imp_set, lh);
                        }
                    }
                    continue;
                }
            }
        }

        if (has_expand_sh) {
            const jk = jsNewString(wctx.ctx, key);
            defer JS_FreeValue(wctx.ctx, jk);
            const jv = jsNewString(wctx.ctx, val);
            defer JS_FreeValue(wctx.ctx, jv);
            const exp = wcrCallGlobal2(wctx, "__capsurf_expandShorthand", jk, jv);
            defer JS_FreeValue(wctx.ctx, exp);
            if (JS_IsArray(exp)) {
                const elen = wcrGetArrayLen(wctx.ctx, exp);
                let ei: u32 = 0;
                while (ei < elen) : (ei += 1) {
                    const pair = JS_GetPropertyUint32(wctx.ctx, exp, ei);
                    defer JS_FreeValue(wctx.ctx, pair);
                    if (wcrIsValidObj(pair)) {
                        const p0 = JS_GetPropertyUint32(wctx.ctx, pair, 0);
                        defer JS_FreeValue(wctx.ctx, p0);
                        const p1 = JS_GetPropertyUint32(wctx.ctx, pair, 1);
                        defer JS_FreeValue(wctx.ctx, p1);
                        wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, wcrJsToStr(wctx.ctx, wctx.alloc, p0), wcrJsToStr(wctx.ctx, wctx.alloc, p1), is_imp);
                    }
                }
            }
        }

        if (wcrEql(key, "inset")) {
            const toks = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (sides := wcrExpandFourSides(toks.items)) {
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "top", sides[0], is_imp);
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "right", sides[1], is_imp);
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "bottom", sides[2], is_imp);
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "left", sides[3], is_imp);
            }
        } else if (wcrEql(key, "margin")) {
            const toks = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (sides := wcrExpandFourSides(toks.items)) {
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "margin-top", sides[0], is_imp);
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "margin-right", sides[1], is_imp);
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "margin-bottom", sides[2], is_imp);
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "margin-left", sides[3], is_imp);
            }
        } else if (wcrEql(key, "padding")) {
            const toks = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (sides := wcrExpandFourSides(toks.items)) {
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "padding-top", sides[0], is_imp);
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "padding-right", sides[1], is_imp);
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "padding-bottom", sides[2], is_imp);
                wcrSetDeclWithSnaps(wctx, computed_map, imp_set, prev_layer_snap, prev_rule_snap, "padding-left", sides[3], is_imp);
            }
        } else if (wcrEql(key, "padding-inline-start")) {
            wcrSetDecl(wctx, computed_map, imp_set, "padding-inline-start", val, is_imp);
            wcrSetDecl(wctx, computed_map, imp_set, "padding-left", val, is_imp);
        } else if (wcrEql(key, "padding-inline-end")) {
            wcrSetDecl(wctx, computed_map, imp_set, "padding-inline-end", val, is_imp);
            wcrSetDecl(wctx, computed_map, imp_set, "padding-right", val, is_imp);
        } else if (wcrEql(key, "padding-block-start")) {
            wcrSetDecl(wctx, computed_map, imp_set, "padding-block-start", val, is_imp);
            wcrSetDecl(wctx, computed_map, imp_set, "padding-top", val, is_imp);
        } else if (wcrEql(key, "padding-block-end")) {
            wcrSetDecl(wctx, computed_map, imp_set, "padding-block-end", val, is_imp);
            wcrSetDecl(wctx, computed_map, imp_set, "padding-bottom", val, is_imp);
        } else if (wcrEql(key, "padding-inline")) {
            const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (parts.items.len == 1) {
                wcrSetDecl(wctx, computed_map, imp_set, "padding-inline-start", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-inline-end", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-left", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-right", parts.items[0], is_imp);
            } else if (parts.items.len >= 2) {
                wcrSetDecl(wctx, computed_map, imp_set, "padding-inline-start", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-inline-end", parts.items[1], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-left", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-right", parts.items[1], is_imp);
            }
        } else if (wcrEql(key, "padding-block")) {
            const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (parts.items.len == 1) {
                wcrSetDecl(wctx, computed_map, imp_set, "padding-block-start", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-block-end", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-top", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-bottom", parts.items[0], is_imp);
            } else if (parts.items.len >= 2) {
                wcrSetDecl(wctx, computed_map, imp_set, "padding-block-start", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-block-end", parts.items[1], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-top", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "padding-bottom", parts.items[1], is_imp);
            }
        } else if (wcrEql(key, "margin-inline-start")) {
            wcrSetDecl(wctx, computed_map, imp_set, "margin-inline-start", val, is_imp);
            wcrSetDecl(wctx, computed_map, imp_set, "margin-left", val, is_imp);
        } else if (wcrEql(key, "margin-inline-end")) {
            wcrSetDecl(wctx, computed_map, imp_set, "margin-inline-end", val, is_imp);
            wcrSetDecl(wctx, computed_map, imp_set, "margin-right", val, is_imp);
        } else if (wcrEql(key, "margin-block-start")) {
            wcrSetDecl(wctx, computed_map, imp_set, "margin-block-start", val, is_imp);
            wcrSetDecl(wctx, computed_map, imp_set, "margin-top", val, is_imp);
        } else if (wcrEql(key, "margin-block-end")) {
            wcrSetDecl(wctx, computed_map, imp_set, "margin-block-end", val, is_imp);
            wcrSetDecl(wctx, computed_map, imp_set, "margin-bottom", val, is_imp);
        } else if (wcrEql(key, "margin-inline")) {
            const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (parts.items.len == 1) {
                wcrSetDecl(wctx, computed_map, imp_set, "margin-inline-start", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-inline-end", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-left", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-right", parts.items[0], is_imp);
            } else if (parts.items.len >= 2) {
                wcrSetDecl(wctx, computed_map, imp_set, "margin-inline-start", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-inline-end", parts.items[1], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-left", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-right", parts.items[1], is_imp);
            }
        } else if (wcrEql(key, "margin-block")) {
            const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (parts.items.len == 1) {
                wcrSetDecl(wctx, computed_map, imp_set, "margin-block-start", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-block-end", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-top", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-bottom", parts.items[0], is_imp);
            } else if (parts.items.len >= 2) {
                wcrSetDecl(wctx, computed_map, imp_set, "margin-block-start", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-block-end", parts.items[1], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-top", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "margin-bottom", parts.items[1], is_imp);
            }
        } else if (wcrEql(key, "border-width")) {
            const toks = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (sides := wcrExpandFourSides(toks.items)) {
                wcrSetDecl(wctx, computed_map, imp_set, "border-top-width", sides[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "border-right-width", sides[1], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "border-bottom-width", sides[2], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "border-left-width", sides[3], is_imp);
            }
        } else if (wcrEql(key, "gap") || wcrEql(key, "grid-gap")) {
            let gap_ok = true;
            if (has_is_valid && !wcrHasVarOrEnvCall(val)) {
                const jg = jsNewString(wctx.ctx, "gap");
                defer JS_FreeValue(wctx.ctx, jg);
                const jv = jsNewString(wctx.ctx, val);
                defer JS_FreeValue(wctx.ctx, jv);
                const r = wcrCallGlobal2(wctx, "__capsurf_isValidCssValue", jg, jv);
                defer JS_FreeValue(wctx.ctx, r);
                gap_ok = JS_ToBool(wctx.ctx, r) != 0;
            }
            if (gap_ok) {
                const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
                if (parts.items.len == 1) {
                    wcrSetDecl(wctx, computed_map, imp_set, "row-gap", parts.items[0], is_imp);
                    wcrSetDecl(wctx, computed_map, imp_set, "column-gap", parts.items[0], is_imp);
                } else if (parts.items.len == 2) {
                    wcrSetDecl(wctx, computed_map, imp_set, "row-gap", parts.items[0], is_imp);
                    wcrSetDecl(wctx, computed_map, imp_set, "column-gap", parts.items[1], is_imp);
                }
            }
        } else if (wcrEql(key, "grid-row-gap")) {
            wcrSetDecl(wctx, computed_map, imp_set, "row-gap", val, is_imp);
        } else if (wcrEql(key, "grid-column-gap")) {
            wcrSetDecl(wctx, computed_map, imp_set, "column-gap", val, is_imp);
        } else if (wcrEql(key, "place-content") || wcrEql(key, "place-items") || wcrEql(key, "place-self")) {
            const kind = key[6..];
            const align_k = wcrJoin2(wctx.alloc, "align-", kind);
            const justify_k = wcrJoin2(wctx.alloc, "justify-", kind);
            const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (parts.items.len == 1) {
                const single = wcrToLowerAlloc(wctx.alloc, parts.items[0]);
                const j_val = if (wcrEql(key, "place-content") && wcrEql(single, "baseline")) "start" else single;
                wcrSetDecl(wctx, computed_map, imp_set, align_k, single, is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, justify_k, j_val, is_imp);
            } else if (parts.items.len >= 2) {
                const p0 = wcrToLowerAlloc(wctx.alloc, parts.items[0]);
                const split_at: usize = if (wcrEql(p0, "first") || wcrEql(p0, "last") || wcrEql(p0, "safe") || wcrEql(p0, "unsafe") || wcrEql(p0, "legacy")) 2 else 1;
                if (split_at < parts.items.len) {
                    wcrSetDecl(wctx, computed_map, imp_set, align_k, wcrNormAlignPart(wctx.alloc, parts.items[0..split_at]), is_imp);
                    wcrSetDecl(wctx, computed_map, imp_set, justify_k, wcrNormAlignPart(wctx.alloc, parts.items[split_at..]), is_imp);
                } else {
                    const single = wcrNormAlignPart(wctx.alloc, parts.items);
                    const j_val = if (wcrEql(key, "place-content") && (wcrEql(single, "baseline") || wcrEql(single, "last baseline"))) "start" else single;
                    wcrSetDecl(wctx, computed_map, imp_set, align_k, single, is_imp);
                    wcrSetDecl(wctx, computed_map, imp_set, justify_k, j_val, is_imp);
                }
            }
        } else if (wcrEql(key, "flex-flow")) {
            const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            for (pt_raw of parts.items) {
                const pt = wcrToLowerAlloc(wctx.alloc, pt_raw);
                if (wcrEql(pt, "row") || wcrEql(pt, "row-reverse") || wcrEql(pt, "column") || wcrEql(pt, "column-reverse")) {
                    wcrSetDecl(wctx, computed_map, imp_set, "flex-direction", pt, is_imp);
                } else if (wcrEql(pt, "nowrap") || wcrEql(pt, "wrap") || wcrEql(pt, "wrap-reverse")) {
                    wcrSetDecl(wctx, computed_map, imp_set, "flex-wrap", pt, is_imp);
                }
            }
        } else if (wcrEql(key, "flex")) {
            if (wcrIsCssWideKeyword(val_low)) {
                wcrSetDecl(wctx, computed_map, imp_set, "flex-grow", val_low, is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "flex-shrink", val_low, is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "flex-basis", val_low, is_imp);
            } else {
                let flex_ok = true;
                if (has_is_valid) {
                    const jf = jsNewString(wctx.ctx, "flex");
                    defer JS_FreeValue(wctx.ctx, jf);
                    const jv = jsNewString(wctx.ctx, val);
                    defer JS_FreeValue(wctx.ctx, jv);
                    const r = wcrCallGlobal2(wctx, "__capsurf_isValidCssValue", jf, jv);
                    defer JS_FreeValue(wctx.ctx, r);
                    flex_ok = JS_ToBool(wctx.ctx, r) != 0;
                }
                if (flex_ok) {
                    const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
                    if (parts.items.len == 1 && wcrEqlIgnoreCase(parts.items[0], "none")) {
                        wcrSetDecl(wctx, computed_map, imp_set, "flex-grow", "0", is_imp);
                        wcrSetDecl(wctx, computed_map, imp_set, "flex-shrink", "0", is_imp);
                        wcrSetDecl(wctx, computed_map, imp_set, "flex-basis", "auto", is_imp);
                    } else if (parts.items.len == 1 && wcrEqlIgnoreCase(parts.items[0], "auto")) {
                        wcrSetDecl(wctx, computed_map, imp_set, "flex-grow", "1", is_imp);
                        wcrSetDecl(wctx, computed_map, imp_set, "flex-shrink", "1", is_imp);
                        wcrSetDecl(wctx, computed_map, imp_set, "flex-basis", "auto", is_imp);
                    } else if (parts.items.len >= 1 && parts.items.len <= 3) {
                        let grow: []const u8 = "1";
                        let shrink: []const u8 = "1";
                        let basis: []const u8 = "0%";
                        let nums = ManagedVec<[]const u8>.init(wctx.alloc);
                        let found_basis: []const u8 = "";
                        for (p of parts.items) {
                            if (wcrIsFlexNum(wctx.alloc, p) && !(nums.items.len == 2 && wcrEql(p, "0"))) {
                                nums.push(p) catch {};
                            } else {
                                found_basis = p;
                            }
                        }
                        if (nums.items.len >= 1) grow = nums.items[0];
                        if (nums.items.len >= 2) shrink = nums.items[1];
                        if (found_basis.len > 0) basis = found_basis;
                        wcrSetDecl(wctx, computed_map, imp_set, "flex-grow", grow, is_imp);
                        wcrSetDecl(wctx, computed_map, imp_set, "flex-shrink", shrink, is_imp);
                        wcrSetDecl(wctx, computed_map, imp_set, "flex-basis", basis, is_imp);
                    }
                }
            }
        } else if (wcrEql(key, "overflow")) {
            const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (parts.items.len == 1) {
                wcrSetDecl(wctx, computed_map, imp_set, "overflow-x", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "overflow-y", parts.items[0], is_imp);
            } else if (parts.items.len >= 2) {
                wcrSetDecl(wctx, computed_map, imp_set, "overflow-x", parts.items[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "overflow-y", parts.items[1], is_imp);
            }
        } else if (wcrEql(key, "border-style")) {
            const toks = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (sides := wcrExpandFourSides(toks.items)) {
                wcrSetDecl(wctx, computed_map, imp_set, "border-top-style", sides[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "border-right-style", sides[1], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "border-bottom-style", sides[2], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "border-left-style", sides[3], is_imp);
            }
        } else if (wcrEql(key, "border-color")) {
            const toks = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            if (sides := wcrExpandFourSides(toks.items)) {
                wcrSetDecl(wctx, computed_map, imp_set, "border-top-color", sides[0], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "border-right-color", sides[1], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "border-bottom-color", sides[2], is_imp);
                wcrSetDecl(wctx, computed_map, imp_set, "border-left-color", sides[3], is_imp);
            }
        } else if (wcrEql(key, "border-radius")) {
            const slash_opt = wcrIndexOfByte(val, '/');
            let h_part = val;
            let v_part: []const u8 = "";
            if (si := slash_opt) {
                h_part = val[0..si];
                v_part = val[si + 1 ..];
            }
            const h_toks = wcrSplitCssTopLevelWhitespace(wctx.alloc, h_part);
            const hx_opt = wcrExpandFourSides(h_toks.items);
            let hy_opt: ([4][]const u8)? = null;
            if (v_part.len > 0) {
                const v_toks = wcrSplitCssTopLevelWhitespace(wctx.alloc, v_part);
                hy_opt = wcrExpandFourSides(v_toks.items);
            }
            if (hx := hx_opt) {
                const corners: [4][]const u8 = [
                    "border-top-left-radius",
                    "border-top-right-radius",
                    "border-bottom-right-radius",
                    "border-bottom-left-radius",
                ];
                let ci: usize = 0;
                while (ci < 4) : (ci += 1) {
                    let cv = hx[ci];
                    if (hy := hy_opt) {
                        if (!wcrEql(hy[ci], hx[ci])) {
                            cv = wcrJoin3(wctx.alloc, hx[ci], " ", hy[ci]);
                        }
                    }
                    wcrSetDecl(wctx, computed_map, imp_set, corners[ci], cv, is_imp);
                }
            }
        } else if (wcrEql(key, "border") || wcrEql(key, "border-top") || wcrEql(key, "border-right") || wcrEql(key, "border-bottom") || wcrEql(key, "border-left")) {
            const parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, val);
            let b_width: []const u8 = "";
            let b_style: []const u8 = "";
            for (pt_raw of parts.items) {
                const tok = wcrToLowerAlloc(wctx.alloc, pt_raw);
                if (wcrIsBorderStyleWord(tok)) {
                    b_style = tok;
                } else if (wcrIsBorderWidthToken(tok)) {
                    b_width = tok;
                }
            }
            if (wcrEql(key, "border")) {
                const target_sides: [4][]const u8 = [ "top", "right", "bottom", "left" ];
                for (side of target_sides) {
                    if (b_style.len > 0) wcrSetDecl(wctx, computed_map, imp_set, wcrJoin3(wctx.alloc, "border-", side, "-style"), b_style, is_imp);
                    if (wcrEql(b_style, "none") || wcrEql(b_style, "hidden")) {
                        wcrSetDecl(wctx, computed_map, imp_set, wcrJoin3(wctx.alloc, "border-", side, "-width"), "0px", is_imp);
                    } else if (b_width.len > 0) {
                        wcrSetDecl(wctx, computed_map, imp_set, wcrJoin3(wctx.alloc, "border-", side, "-width"), b_width, is_imp);
                    }
                }
            } else {
                const side = key[7..];
                if (b_style.len > 0) wcrSetDecl(wctx, computed_map, imp_set, wcrJoin3(wctx.alloc, "border-", side, "-style"), b_style, is_imp);
                if (wcrEql(b_style, "none") || wcrEql(b_style, "hidden")) {
                    wcrSetDecl(wctx, computed_map, imp_set, wcrJoin3(wctx.alloc, "border-", side, "-width"), "0px", is_imp);
                } else if (b_width.len > 0) {
                    wcrSetDecl(wctx, computed_map, imp_set, wcrJoin3(wctx.alloc, "border-", side, "-width"), b_width, is_imp);
                }
            }
        }
    }
}

// =========================================================================
// 6. Selector Matching & Specificity
// =========================================================================

fn wcrIsSimpleTagStr(s: []const u8): bool {
    if (s.len == 0) return false;
    for (c of s) {
        if (!wcrIsIdentChar(c)) return false;
    }
    return true;
}

fn wcrIsSimpleClassOrId(s: []const u8, prefix: u8): bool {
    if (s.len < 2 || s[0] != prefix) return false;
    const c1 = s[1];
    if (!wcrIsAlpha(c1) && c1 != '_' && c1 != '-') return false;
    let i: usize = 2;
    while (i < s.len) : (i += 1) {
        if (!wcrIsIdentChar(s[i])) return false;
    }
    return true;
}

fn wcrHasAny(s: []const u8, chars: []const u8): bool {
    for (c of s) {
        for (t of chars) {
            if (c == t) return true;
        }
    }
    return false;
}

fn wcrIsElementHovered(wctx: WcrCtx, node: JSValue): bool {
    const hn_v = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_hovered_nid");
    defer JS_FreeValue(wctx.ctx, hn_v);
    let hn: i32 = 0;
    if (JS_ToInt32(wctx.ctx, &hn, hn_v) != 0) {
        wcrClearException(wctx.ctx);
        return false;
    }
    if (!wcrIsValidObj(node) || hn <= 0) return false;
    const node_nid = wcrGetIntProp(wctx.ctx, node, "_nid", 0);
    if (node_nid == hn) return true;
    if (!wcrHasGlobalFn(wctx, "__capsurf_find_node_by_id")) return false;
    let cur = wcrCallGlobal1(wctx, "__capsurf_find_node_by_id", jsInt(hn));
    let guard: i32 = 0;
    while (wcrIsValidObj(cur) && guard < 128) {
        guard += 1;
        if (wcrSameJsValue(cur, node)) {
            JS_FreeValue(wctx.ctx, cur);
            return true;
        }
        const cur_nid = wcrGetIntProp(wctx.ctx, cur, "_nid", 0);
        if (cur_nid > 0 && node_nid > 0 && cur_nid == node_nid) {
            JS_FreeValue(wctx.ctx, cur);
            return true;
        }
        let next = JS_GetPropertyStr(wctx.ctx, cur, "parentElement");
        if (!wcrIsValidObj(next)) {
            JS_FreeValue(wctx.ctx, next);
            const pn = JS_GetPropertyStr(wctx.ctx, cur, "parentNode");
            if (wcrIsValidObj(pn)) {
                const nt = wcrGetIntProp(wctx.ctx, pn, "nodeType", 0);
                if (nt == 1) {
                    next = pn;
                } else {
                    const host = JS_GetPropertyStr(wctx.ctx, pn, "host");
                    JS_FreeValue(wctx.ctx, pn);
                    next = host;
                }
            } else {
                JS_FreeValue(wctx.ctx, pn);
                next = jsNull();
            }
        }
        JS_FreeValue(wctx.ctx, cur);
        cur = next;
    }
    JS_FreeValue(wctx.ctx, cur);
    return false;
}

fn wcrGetDocForEl(wctx: WcrCtx, el: JSValue): JSValue {
    const od = JS_GetPropertyStr(wctx.ctx, el, "ownerDocument");
    if (wcrIsValidObj(od) && wcrGetIntProp(wctx.ctx, od, "nodeType", 0) == 9) return od;
    JS_FreeValue(wctx.ctx, od);
    return JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "document");
}

fn wcrIsElementFocused(wctx: WcrCtx, el: JSValue): bool {
    const doc = wcrGetDocForEl(wctx, el);
    defer JS_FreeValue(wctx.ctx, doc);
    if (!wcrIsValidObj(doc)) return false;
    const ae1 = JS_GetPropertyStr(wctx.ctx, doc, "_activeElement");
    defer JS_FreeValue(wctx.ctx, ae1);
    if (wcrSameNode(wctx.ctx, ae1, el)) return true;
    const ae2 = JS_GetPropertyStr(wctx.ctx, doc, "activeElement");
    defer JS_FreeValue(wctx.ctx, ae2);
    return wcrSameNode(wctx.ctx, ae2, el);
}

fn wcrHasWsToken(hay: []const u8, tok: []const u8): bool {
    if (hay.len == 0) return false;
    let i: usize = 0;
    while (i < hay.len) {
        while (i < hay.len && wcrIsWs(hay[i])) : (i += 1) {}
        if (i >= hay.len) break;
        const ts = i;
        while (i < hay.len && !wcrIsWs(hay[i])) : (i += 1) {}
        if (wcrEql(hay[ts..i], tok)) return true;
    }
    return false;
}

fn wcrElementHasClass(wctx: WcrCtx, el: JSValue, cls: []const u8): bool {
    const cl = JS_GetPropertyStr(wctx.ctx, el, "classList");
    defer JS_FreeValue(wctx.ctx, cl);
    if (wcrIsValidObj(cl)) {
        const j_cls = jsNewString(wctx.ctx, cls);
        defer JS_FreeValue(wctx.ctx, j_cls);
        const res = wcrCallMethod1(wctx.ctx, cl, "contains", j_cls);
        defer JS_FreeValue(wctx.ctx, res);
        if (JS_ToBool(wctx.ctx, res) != 0) return true;
    }
    const cn = JS_GetPropertyStr(wctx.ctx, el, "className");
    defer JS_FreeValue(wctx.ctx, cn);
    if (cn.tag == JS_TAG_STRING) {
        return wcrHasWsToken(wcrJsToStr(wctx.ctx, wctx.alloc, cn), cls);
    } else if (wcrIsValidObj(cn)) {
        if (bv := wcrGetStrProp(wctx.ctx, wctx.alloc, cn, "baseVal")) {
            return wcrHasWsToken(bv, cls);
        }
    }
    const j_class = jsNewString(wctx.ctx, "class");
    defer JS_FreeValue(wctx.ctx, j_class);
    const ga = wcrCallMethod1(wctx.ctx, el, "getAttribute", j_class);
    defer JS_FreeValue(wctx.ctx, ga);
    return wcrHasWsToken(wcrJsToStr(wctx.ctx, wctx.alloc, ga), cls);
}

fn wcrMatchesSingleSelector(wctx: WcrCtx, el: JSValue, sel: []const u8, scope_el: JSValue, ns_map: JSValue): bool {
    if (!wcrIsValidObj(el) || sel.len == 0) return false;
    const s = wcrTrim(sel);
    if (s.len == 0) return false;

    let has_ns_map = false;
    if (wcrIsValidObj(ns_map)) {
        const dn = JS_GetPropertyStr(wctx.ctx, ns_map, "defaultNs");
        defer JS_FreeValue(wctx.ctx, dn);
        if (dn.tag != JS_TAG_NULL && dn.tag != JS_TAG_UNDEFINED) {
            has_ns_map = true;
        } else {
            const pf = JS_GetPropertyStr(wctx.ctx, ns_map, "prefixes");
            defer JS_FreeValue(wctx.ctx, pf);
            if (wcrIsValidObj(pf) && wcrGetIntProp(wctx.ctx, pf, "size", 0) > 0) {
                has_ns_map = true;
            }
        }
    }

    if ((has_ns_map || wcrIndexOfByte(s, '|') != null) && wcrHasGlobalFn(wctx, "matchesElementSelector")) {
        const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "matchesElementSelector");
        defer JS_FreeValue(wctx.ctx, f);
        const js_s = jsNewString(wctx.ctx, s);
        defer JS_FreeValue(wctx.ctx, js_s);
        let args: [5]JSValue = [ el, js_s, scope_el, jsBool(true), ns_map ];
        const res = JS_Call(wctx.ctx, f, wctx.global_obj, 5, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(res)) {
            wcrClearException(wctx.ctx);
            return false;
        }
        defer JS_FreeValue(wctx.ctx, res);
        return JS_ToBool(wctx.ctx, res) != 0;
    }

    if (wcrEql(s, "*")) return true;

    if (wcrIsValidObj(scope_el) && wcrIndexOf(s, ":scope") != null && wcrHasGlobalFn(wctx, "matchesElementSelector")) {
        const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "matchesElementSelector");
        defer JS_FreeValue(wctx.ctx, f);
        const js_s = jsNewString(wctx.ctx, s);
        defer JS_FreeValue(wctx.ctx, js_s);
        let args: [4]JSValue = [ el, js_s, scope_el, jsBool(true) ];
        const res = JS_Call(wctx.ctx, f, wctx.global_obj, 4, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(res)) {
            wcrClearException(wctx.ctx);
            return false;
        }
        defer JS_FreeValue(wctx.ctx, res);
        return JS_ToBool(wctx.ctx, res) != 0;
    }

    // Per CSS privacy rules, getComputedStyle() must evaluate links as unvisited
    // (:link matches a[href]/area[href], :visited never matches). Delegate to
    // matchesElementSelector (selector_impl.cp) instead of el.matches (which uses
    // native Matcher.isVisitedLink for paint/reftest visited styling).
    if ((wcrIndexOfIgnoreCase(s, ":visited") != null || wcrIndexOfIgnoreCase(s, ":link") != null || wcrIndexOfIgnoreCase(s, ":any-link") != null || wcrIndexOfIgnoreCase(s, ":state(") != null) && wcrHasGlobalFn(wctx, "matchesElementSelector")) {
        const f = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "matchesElementSelector");
        defer JS_FreeValue(wctx.ctx, f);
        const js_s = jsNewString(wctx.ctx, s);
        defer JS_FreeValue(wctx.ctx, js_s);
        let args: [4]JSValue = [ el, js_s, scope_el, jsBool(true) ];
        const res = JS_Call(wctx.ctx, f, wctx.global_obj, 4, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(res)) {
            wcrClearException(wctx.ctx);
            return false;
        }
        defer JS_FreeValue(wctx.ctx, res);
        return JS_ToBool(wctx.ctx, res) != 0;
    }

    if (wcrEql(s, ":focus")) return wcrIsElementFocused(wctx, el);
    if (wcrEndsWith(s, ":focus")) {
        if (!wcrIsElementFocused(wctx, el)) return false;
        const base = wcrTrim(s[0 .. s.len - 6]);
        if (base.len == 0 || wcrEql(base, "*")) return true;
        return wcrMatchesSingleSelector(wctx, el, base, jsUndefined(), jsUndefined());
    }

    if (wcrEql(s, ":hover")) return wcrIsElementHovered(wctx, el);
    if (wcrEndsWith(s, ":hover")) {
        if (!wcrIsElementHovered(wctx, el)) return false;
        const base = wcrTrim(s[0 .. s.len - 6]);
        if (base.len == 0 || wcrEql(base, "*")) return true;
        return wcrMatchesSingleSelector(wctx, el, base, jsUndefined(), jsUndefined());
    }

    if (wcrStartsWith(s, "#") && !wcrHasAny(s, " .>:[")) {
        const id = s[1..];
        if (eid := wcrGetStrProp(wctx.ctx, wctx.alloc, el, "id")) {
            if (wcrEql(eid, id)) return true;
        }
        const j_id = jsNewString(wctx.ctx, "id");
        defer JS_FreeValue(wctx.ctx, j_id);
        const ga = wcrCallMethod1(wctx.ctx, el, "getAttribute", j_id);
        defer JS_FreeValue(wctx.ctx, ga);
        if (ga_s := wcrJsToOptStr(wctx.ctx, wctx.alloc, ga)) {
            return wcrEql(ga_s, id);
        }
        return false;
    }

    if (wcrStartsWith(s, ".") && !wcrHasAny(s, " #>:[")) {
        return wcrElementHasClass(wctx, el, s[1..]);
    }

    if (wcrIsSimpleTagStr(s)) {
        const tag = wcrToLowerAlloc(wctx.alloc, s);
        const el_tag = wcrGetElementTagLower(wctx, el);
        return wcrEql(el_tag, tag);
    }

    // el.matches(s)
    const m_fn = JS_GetPropertyStr(wctx.ctx, el, "matches");
    defer JS_FreeValue(wctx.ctx, m_fn);
    if (JS_IsFunction(wctx.ctx, m_fn)) {
        const js_s = jsNewString(wctx.ctx, s);
        defer JS_FreeValue(wctx.ctx, js_s);
        let args: [1]JSValue = [js_s];
        const res = JS_Call(wctx.ctx, m_fn, el, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(res)) {
            wcrClearException(wctx.ctx);
        } else {
            defer JS_FreeValue(wctx.ctx, res);
            return JS_ToBool(wctx.ctx, res) != 0;
        }
    }

    // querySelectorAll fallback (only when el.matches is missing or threw)
    let el_root = wcrCallMethod0(wctx.ctx, el, "getRootNode");
    let doc = jsUndefined();
    if (wcrIsValidObj(el_root)) {
        const qsa = JS_GetPropertyStr(wctx.ctx, el_root, "querySelectorAll");
        defer JS_FreeValue(wctx.ctx, qsa);
        if (JS_IsFunction(wctx.ctx, qsa)) {
            doc = el_root;
        } else {
            JS_FreeValue(wctx.ctx, el_root);
            doc = wcrGetDocForEl(wctx, el);
        }
    } else {
        JS_FreeValue(wctx.ctx, el_root);
        doc = wcrGetDocForEl(wctx, el);
    }
    defer JS_FreeValue(wctx.ctx, doc);

    if (wcrIsValidObj(doc)) {
        const qsa_fn = JS_GetPropertyStr(wctx.ctx, doc, "querySelectorAll");
        defer JS_FreeValue(wctx.ctx, qsa_fn);
        if (JS_IsFunction(wctx.ctx, qsa_fn)) {
            const js_s = jsNewString(wctx.ctx, s);
            defer JS_FreeValue(wctx.ctx, js_s);
            let args: [1]JSValue = [js_s];
            const list = JS_Call(wctx.ctx, qsa_fn, doc, 1, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(list)) {
                wcrClearException(wctx.ctx);
            } else {
                defer JS_FreeValue(wctx.ctx, list);
                const len = wcrGetArrayLen(wctx.ctx, list);
                let j: u32 = 0;
                while (j < len) : (j += 1) {
                    const item = JS_GetPropertyUint32(wctx.ctx, list, j);
                    defer JS_FreeValue(wctx.ctx, item);
                    if (wcrSameNode(wctx.ctx, item, el)) return true;
                }
            }
        }
    }

    return false;
}

fn wcrGetWmAndDir(wctx: WcrCtx, el: JSValue): struct { wm: []const u8, dir: []const u8 } {
    let wm: []const u8 = "horizontal-tb";
    let dir: []const u8 = "ltr";
    if (!wcrIsValidObj(el)) return .{ wm: wm, dir: dir };

    const nid = wcrGetIntProp(wctx.ctx, el, "_nid", 0);
    let wm_buf = OwnedBytes.init(wctx.alloc);
    let dir_buf = OwnedBytes.init(wctx.alloc);

    if (nid > 0 && wcrHasGlobalFn(wctx, "__capsurf_get_computed_prop")) {
        const j_wm = jsNewString(wctx.ctx, "writing-mode");
        defer JS_FreeValue(wctx.ctx, j_wm);
        const wv = wcrCallGlobal2(wctx, "__capsurf_get_computed_prop", jsInt(nid), j_wm);
        defer JS_FreeValue(wctx.ctx, wv);
        if (ws := wcrJsToOptStr(wctx.ctx, wctx.alloc, wv)) {
            const w_t = wcrToLowerAlloc(wctx.alloc, wcrTrim(ws));
            if (w_t.len > 0) {
                wm_buf.clearRetainingCapacity();
                wm_buf.appendSlice(w_t) catch {};
            }
        }
        const j_dir = jsNewString(wctx.ctx, "direction");
        defer JS_FreeValue(wctx.ctx, j_dir);
        const dv = wcrCallGlobal2(wctx, "__capsurf_get_computed_prop", jsInt(nid), j_dir);
        defer JS_FreeValue(wctx.ctx, dv);
        if (ds := wcrJsToOptStr(wctx.ctx, wctx.alloc, dv)) {
            const d_t = wcrToLowerAlloc(wctx.alloc, wcrTrim(ds));
            if (d_t.len > 0) {
                dir_buf.clearRetainingCapacity();
                dir_buf.appendSlice(d_t) catch {};
            }
        }
    }
    const j_style = jsNewString(wctx.ctx, "style");
    defer JS_FreeValue(wctx.ctx, j_style);
    const st_v = wcrCallMethod1(wctx.ctx, el, "getAttribute", j_style);
    defer JS_FreeValue(wctx.ctx, st_v);
    const st = wcrToLowerAlloc(wctx.alloc, wcrJsToStr(wctx.ctx, wctx.alloc, st_v));
    if (st.len > 0) {
        const decls = wcrSplitCssDeclarations(wctx.alloc, st);
        for (d of decls.items) {
            const td = wcrTrim(d);
            if (cidx := wcrIndexOfByte(td, ':')) {
                const dk = wcrTrim(td[0..cidx]);
                const dv = wcrTrim(td[cidx + 1 ..]);
                if (wcrEql(dk, "writing-mode") && dv.len > 0) {
                    wm_buf.clearRetainingCapacity();
                    wm_buf.appendSlice(dv) catch {};
                }
                if (wcrEql(dk, "direction") && (wcrEql(dv, "ltr") || wcrEql(dv, "rtl"))) {
                    dir_buf.clearRetainingCapacity();
                    dir_buf.appendSlice(dv) catch {};
                }
            }
        }
    }
    const j_da = jsNewString(wctx.ctx, "dir");
    defer JS_FreeValue(wctx.ctx, j_da);
    const da_v = wcrCallMethod1(wctx.ctx, el, "getAttribute", j_da);
    defer JS_FreeValue(wctx.ctx, da_v);
    const da = wcrToLowerAlloc(wctx.alloc, wcrJsToStr(wctx.ctx, wctx.alloc, da_v));
    if (wcrEql(da, "ltr") || wcrEql(da, "rtl")) {
        dir_buf.clearRetainingCapacity();
        dir_buf.appendSlice(da) catch {};
    }
    if (wm_buf.items.len > 0) wm = wm_buf.items;
    if (dir_buf.items.len > 0) dir = dir_buf.items;
    return .{ wm: wm, dir: dir };
}

fn wcrResolveScrollButtonDir(wctx: WcrCtx, p_str: []const u8, el: JSValue): ([]const u8)? {
    const t = wcrTrim(p_str);
    if (!wcrStartsWithIgnoreCase(t, "::scroll-button(") || !wcrEndsWith(t, ")")) return null;
    const arg = wcrToLowerAlloc(wctx.alloc, wcrTrim(t[16 .. t.len - 1]));
    if (arg.len == 0) return null;
    for (c of arg) {
        if (!wcrIsAlpha(c) && c != '*' && c != '-') return null;
    }
    if (wcrEql(arg, "*") || wcrEql(arg, "up") || wcrEql(arg, "down") || wcrEql(arg, "left") || wcrEql(arg, "right")) {
        return arg;
    }
    if (!wcrEql(arg, "block-start") && !wcrEql(arg, "block-end") && !wcrEql(arg, "inline-start") && !wcrEql(arg, "inline-end")) {
        return null;
    }

    const wd = wcrGetWmAndDir(wctx, el);
    const wm = wd.wm;
    const dir = wd.dir;

    const is_rtl = wcrEql(dir, "rtl");
    if (wcrEql(wm, "vertical-rl") || wcrEql(wm, "sideways-rl")) {
        if (wcrEql(arg, "block-start")) return "right";
        if (wcrEql(arg, "block-end")) return "left";
        if (wcrEql(arg, "inline-start")) return if (is_rtl) "down" else "up";
        return if (is_rtl) "up" else "down";
    }
    if (wcrEql(wm, "vertical-lr")) {
        if (wcrEql(arg, "block-start")) return "left";
        if (wcrEql(arg, "block-end")) return "right";
        if (wcrEql(arg, "inline-start")) return if (is_rtl) "down" else "up";
        return if (is_rtl) "up" else "down";
    }
    if (wcrEql(wm, "sideways-lr")) {
        if (wcrEql(arg, "block-start")) return "left";
        if (wcrEql(arg, "block-end")) return "right";
        if (wcrEql(arg, "inline-start")) return if (is_rtl) "up" else "down";
        return if (is_rtl) "down" else "up";
    }
    if (wcrEql(arg, "block-start")) return "up";
    if (wcrEql(arg, "block-end")) return "down";
    if (wcrEql(arg, "inline-start")) return if (is_rtl) "right" else "left";
    return if (is_rtl) "left" else "right";
}

fn wcrSplitTopLevelComma(alloc: std.mem.Allocator, sel_str: []const u8): ManagedVec<[]const u8> {
    let out = ManagedVec<[]const u8>.init(alloc);
    let cur = OwnedBytes.init(alloc);
    let sd: i32 = 0;
    let sq: u8 = 0;
    let si: usize = 0;
    while (si < sel_str.len) : (si += 1) {
        const ch = sel_str[si];
        if (sq != 0) {
            cur.appendByte(ch) catch {};
            if (ch == '\\' && si + 1 < sel_str.len) {
                si += 1;
                cur.appendByte(sel_str[si]) catch {};
            } else if (ch == sq) {
                sq = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            sq = ch;
            cur.appendByte(ch) catch {};
        } else if (ch == '(' || ch == '[') {
            sd += 1;
            cur.appendByte(ch) catch {};
        } else if ((ch == ')' || ch == ']') && sd > 0) {
            sd -= 1;
            cur.appendByte(ch) catch {};
        } else if (ch == ',' && sd == 0) {
            out.push(cur.toOwnedSlice() catch "") catch {};
            cur = OwnedBytes.init(alloc);
        } else {
            cur.appendByte(ch) catch {};
        }
    }
    if (cur.items.len > 0) out.push(cur.toOwnedSlice() catch "") catch {};
    return out;
}

fn wcrExtractTrailingPseudoEl(raw: []const u8): struct { raw_pseudo: []const u8, start: usize }? {
    if (raw.len < 2) return null;
    let end = raw.len;
    let scan_from = raw.len;
    if (raw[end - 1] == ')') {
        let idx = end - 1;
        while (idx > 0 && raw[idx] != '(') : (idx -= 1) {}
        if (raw[idx] != '(') return null;
        scan_from = idx;
    }
    let i = scan_from;
    while (i > 0 && (wcrIsAlpha(raw[i - 1]) || raw[i - 1] == '_' || raw[i - 1] == '-')) : (i -= 1) {}
    if (i == scan_from || i == 0 || raw[i - 1] != ':') return null;
    let colon_start = i - 1;
    if (colon_start > 0 && raw[colon_start - 1] == ':') colon_start -= 1;
    return .{ raw_pseudo: raw[colon_start..end], start: colon_start };
}

fn wcrIsMatchedPseudoElementName(p: []const u8): bool {
    const exact: [18][]const u8 = [
        "::before", "::after", "::first-letter", "::first-line", "::marker",
        "::backdrop", "::selection", "::target-text", "::search-text",
        "::spelling-error", "::grammar-error", "::column",
        "::file-selector-button", "::details-content", "::placeholder",
        "::picker-icon", "::checkmark", "::scroll-marker",
    ];
    for (e of exact) {
        if (wcrEql(p, e)) return true;
    }
    return wcrEql(p, "::scroll-marker-group") ||
        wcrEql(p, "::view-transition") ||
        wcrStartsWith(p, "::highlight(") ||
        wcrStartsWith(p, "::scroll-button(") ||
        wcrStartsWith(p, "::view-transition-group(") ||
        wcrStartsWith(p, "::view-transition-image-pair(") ||
        wcrStartsWith(p, "::view-transition-new(") ||
        wcrStartsWith(p, "::view-transition-old(");
}

fn wcrUnescapeCssPart(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '\\' && i + 1 < s.len) {
            i += 1;
            out.appendByte(s[i]) catch {};
        } else {
            out.appendByte(s[i]) catch {};
        }
    }
    return out.toOwnedSlice() catch "";
}

fn wcrFindPartHostForSingle(wctx: WcrCtx, element: JSValue, base_sel: []const u8): JSValue {
    const part_idx_opt = wcrIndexOfIgnoreCase(base_sel, "::part(");
    if (part_idx_opt == null) return jsNull();
    const part_idx = part_idx_opt.?;
    const host_prefix = wcrTrim(base_sel[0..part_idx]);
    let pos: usize = part_idx + 7;
    const ps = pos;
    while (pos < base_sel.len && base_sel[pos] != ')') : (pos += 1) {}
    if (pos >= base_sel.len) return jsNull();
    const part_inside = wcrTrim(base_sel[ps..pos]);
    if (part_inside.len == 0) return jsNull();
    const tail = wcrTrim(base_sel[pos + 1 ..]);

    if (!wcrIsValidObj(element) || wcrGetIntProp(wctx.ctx, element, "nodeType", 0) != 1) return jsNull();
    const j_part = jsNewString(wctx.ctx, "part");
    defer JS_FreeValue(wctx.ctx, j_part);
    const raw_part_v = wcrCallMethod1(wctx.ctx, element, "getAttribute", j_part);
    defer JS_FreeValue(wctx.ctx, raw_part_v);
    const raw_part = wcrTrim(wcrJsToStr(wctx.ctx, wctx.alloc, raw_part_v));
    if (raw_part.len == 0) return jsNull();

    let cur_parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, raw_part);
    const req_parts = wcrSplitCssTopLevelWhitespace(wctx.alloc, part_inside);
    if (req_parts.items.len == 0) return jsNull();

    if (tail.len > 0) {
        if (!wcrMatchesSingleSelector(wctx, element, wcrJoin2(wctx.alloc, "*", tail), jsUndefined(), jsUndefined())) return jsNull();
    }

    // Walk up shadow roots (supporting exportparts forwarding across nested shadows)
    let cur_el = JS_DupValue(wctx.ctx, element);
    defer JS_FreeValue(wctx.ctx, cur_el);
    let depth: i32 = 0;
    while (depth < 8) : (depth += 1) {
        const el_root = wcrCallMethod0(wctx.ctx, cur_el, "getRootNode");
        defer JS_FreeValue(wctx.ctx, el_root);
        if (!wcrIsValidObj(el_root) || wcrGetIntProp(wctx.ctx, el_root, "nodeType", 0) != 11) break;
        const host = JS_GetPropertyStr(wctx.ctx, el_root, "host");
        if (!wcrIsValidObj(host)) {
            JS_FreeValue(wctx.ctx, host);
            break;
        }
        // Check if cur_parts satisfies all req_parts
        let all_match = true;
        for (rp of req_parts.items) {
            const unesc = wcrUnescapeCssPart(wctx.alloc, rp);
            let found = false;
            for (pt of cur_parts.items) {
                if (wcrEql(pt, unesc)) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                all_match = false;
                break;
            }
        }
        if (all_match) {
            let host_ok = false;
            if (host_prefix.len == 0 || wcrEqlIgnoreCase(host_prefix, ":host")) {
                host_ok = true;
            } else if (wcrStartsWithIgnoreCase(host_prefix, ":host(") && host_prefix[host_prefix.len - 1] == ')') {
                const h_arg = wcrTrim(host_prefix[6 .. host_prefix.len - 1]);
                host_ok = wcrMatchesSingleSelector(wctx, host, h_arg, jsUndefined(), jsUndefined());
            } else {
                host_ok = wcrMatchesSingleSelector(wctx, host, host_prefix, jsUndefined(), jsUndefined());
            }
            if (host_ok) {
                return host; // caller owns ref
            }
        }
        // Otherwise check exportparts on host to propagate to outer shadow host
        const j_ep = jsNewString(wctx.ctx, "exportparts");
        const raw_ep_v = wcrCallMethod1(wctx.ctx, host, "getAttribute", j_ep);
        JS_FreeValue(wctx.ctx, j_ep);
        const raw_ep = wcrTrim(wcrJsToStr(wctx.ctx, wctx.alloc, raw_ep_v));
        JS_FreeValue(wctx.ctx, raw_ep_v);
        if (raw_ep.len == 0) {
            JS_FreeValue(wctx.ctx, host);
            break;
        }
        let next_parts = ManagedVec<[]const u8>.init(wctx.alloc);
        let ei: usize = 0;
        while (ei < raw_ep.len) {
            const c_opt = wcrIndexOfByte(raw_ep[ei..], ',');
            let ee = raw_ep.len;
            if (c := c_opt) {
                ee = ei + c;
            }
            const seg = wcrTrim(raw_ep[ei..ee]);
            if (seg.len > 0) {
                const col_opt = wcrIndexOfByte(seg, ':');
                let inner_nm = seg;
                let outer_nm = seg;
                if (col := col_opt) {
                    inner_nm = wcrTrim(seg[0..col]);
                    outer_nm = wcrTrim(seg[col + 1 ..]);
                }
                for (pt of cur_parts.items) {
                    if (wcrEql(pt, inner_nm)) {
                        next_parts.push(outer_nm) catch {};
                        break;
                    }
                }
            }
            ei = if (ee < raw_ep.len) ee + 1 else raw_ep.len;
        }
        if (next_parts.items.len == 0) {
            JS_FreeValue(wctx.ctx, host);
            break;
        }
        cur_parts = next_parts;
        JS_FreeValue(wctx.ctx, cur_el);
        cur_el = host;
    }
    return jsNull();
}

fn wcrMatchPartSelector(wctx: WcrCtx, element: JSValue, base_sel: []const u8): bool {
    const h = wcrFindPartHostForSingle(wctx, element, base_sel);
    const ok = wcrIsValidObj(h);
    JS_FreeValue(wctx.ctx, h);
    return ok;
}

fn wcrReplacePartSiblingCalls(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (wcrIndexOfIgnoreCase(s, "sibling-index") == null && wcrIndexOfIgnoreCase(s, "sibling-count") == null) return s;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (wcrStartsWithIgnoreCase(s[i..], "sibling-index") || wcrStartsWithIgnoreCase(s[i..], "sibling-count")) {
            let j = i + 13;
            while (j < s.len && wcrIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && wcrIsWs(s[j])) : (j += 1) {}
                if (j < s.len && s[j] == ')') {
                    out.appendByte('1') catch return s;
                    i = j + 1;
                    continue;
                }
            }
        }
        out.appendByte(s[i]) catch return s;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wcrRewritePartDecl(wctx: WcrCtx, element: JSValue, sel_str: []const u8, decl_block: []const u8): []const u8 {
    if (wcrIndexOfIgnoreCase(sel_str, "::part(") == null) return decl_block;
    const selectors = wcrSplitTopLevelComma(wctx.alloc, sel_str);
    let matched_host = jsNull();
    for (raw_item of selectors.items) {
        const raw = wcrTrim(raw_item);
        if (raw.len == 0) continue;
        const sp = wcrSplitMatchedPseudoEl(wctx.alloc, raw);
        if (wcrIndexOfIgnoreCase(sp.base, "::part(") != null) {
            const h = wcrFindPartHostForSingle(wctx, element, sp.base);
            if (wcrIsValidObj(h)) {
                matched_host = h;
                break;
            }
            JS_FreeValue(wctx.ctx, h);
        }
    }
    if (!wcrIsValidObj(matched_host)) return decl_block;
    let res_buf = OwnedBytes.init(wctx.alloc);
    {
        defer JS_FreeValue(wctx.ctx, matched_host);
        let tmp = decl_block;
        if (wcrIndexOfIgnoreCase(tmp, "attr(") != null) {
            tmp = wcrResolveAttrExpressions(wctx, matched_host, tmp);
        }
        tmp = wcrReplacePartSiblingCalls(wctx.alloc, tmp);
        res_buf.appendSlice(tmp) catch return decl_block;
    }
    return res_buf.toOwnedSlice() catch "";
}

fn wcrSplitMatchedPseudoEl(alloc: std.mem.Allocator, raw: []const u8): struct { pseudo: []const u8, base: []const u8 } {
    let cur_base = raw;
    let pseudo_start: usize = raw.len;
    let found_any = false;
    while (pm := wcrExtractTrailingPseudoEl(cur_base)) {
        let p = wcrToLowerAlloc(alloc, pm.raw_pseudo);
        if (wcrStartsWith(p, ":") && !wcrStartsWith(p, "::")) {
            p = wcrJoin2(alloc, ":", p);
        }
        if (wcrIsMatchedPseudoElementName(p)) {
            found_any = true;
            pseudo_start = pm.start;
            cur_base = wcrTrim(raw[0..pm.start]);
        } else {
            break;
        }
    }
    if (found_any) {
        let p_full = wcrToLowerAlloc(alloc, raw[pseudo_start..]);
        if (wcrStartsWith(p_full, ":") && !wcrStartsWith(p_full, "::")) {
            p_full = wcrJoin2(alloc, ":", p_full);
        }
        return .{ pseudo: p_full, base: cur_base };
    }
    return .{ pseudo: "", base: raw };
}

fn wcrMatchesSelector(
    wctx: WcrCtx,
    element: JSValue,
    selector_str: []const u8,
    normalized_pseudo: []const u8,
    scope_el: JSValue,
    ns_map: JSValue,
): bool {
    if (!wcrIsValidObj(element) || selector_str.len == 0) return false;
    const selectors = wcrSplitTopLevelComma(wctx.alloc, selector_str);
    for (raw_item of selectors.items) {
        const raw = wcrTrim(raw_item);
        if (raw.len == 0) continue;

        const sp = wcrSplitMatchedPseudoEl(wctx.alloc, raw);
        const sel_pseudo = sp.pseudo;
        const base_sel = sp.base;

        if (normalized_pseudo.len > 0) {
            if (wcrStartsWith(sel_pseudo, "::scroll-button(") && wcrStartsWith(normalized_pseudo, "::scroll-button(")) {
                const d1 = wcrResolveScrollButtonDir(wctx, sel_pseudo, element);
                const d2 = wcrResolveScrollButtonDir(wctx, normalized_pseudo, element);
                if (d1 == null || d2 == null || !wcrEql(d1.?, d2.?)) continue;
            } else if (!wcrEql(sel_pseudo, normalized_pseudo)) {
                continue;
            }
        } else {
            if (sel_pseudo.len > 0) continue;
        }

        if (wcrIndexOf(base_sel, "::part(") != null) {
            if (wcrMatchPartSelector(wctx, element, base_sel)) return true;
            continue;
        }

        if (base_sel.len == 0) {
            if (sel_pseudo.len > 0) return true;
            continue;
        }
        if (wcrMatchesSingleSelector(wctx, element, base_sel, scope_el, ns_map)) return true;
    }
    return false;
}

fn wcrContainsLegacyPseudoEl(arg: []const u8): bool {
    let i: usize = 0;
    while (i < arg.len) : (i += 1) {
        if (arg[i] == ':') {
            if (i > 0 && arg[i - 1] == ':') continue;
            if (i + 1 < arg.len && arg[i + 1] == ':') {
                const j = i + 2;
                if (j < arg.len && wcrIsAlpha(arg[j])) return true;
            } else {
                const rest = arg[i + 1 ..];
                const leg: [4][]const u8 = [ "before", "after", "first-line", "first-letter" ];
                for (lw of leg) {
                    if (wcrStartsWithIgnoreCase(rest, lw)) {
                        const after = i + 1 + lw.len;
                        if (after >= arg.len || !wcrIsIdentChar(arg[after])) return true;
                    }
                }
            }
        }
    }
    return false;
}

fn wcrCalcSingleSelectorSpecificity(alloc: std.mem.Allocator, sel: []const u8): i32 {
    const s = wcrTrim(sel);
    if (s.len == 0) return 0;
    let a: i32 = 0;
    let b: i32 = 0;
    let c: i32 = 0;
    let i: usize = 0;
    const len = s.len;
    while (i < len) {
        const ch = s[i];
        if (wcrIsWs(ch) || ch == '>' || ch == '+' || ch == '~' || ch == '*' || ch == '&') {
            i += 1;
            continue;
        }
        if (ch == '#') {
            i += 1;
            while (i < len && (wcrIsIdentChar(s[i]) || s[i] == '\\')) {
                if (s[i] == '\\' && i + 1 < len) i += 1;
                i += 1;
            }
            a += 1;
            continue;
        }
        if (ch == '.') {
            i += 1;
            while (i < len && (wcrIsIdentChar(s[i]) || s[i] == '\\')) {
                if (s[i] == '\\' && i + 1 < len) i += 1;
                i += 1;
            }
            b += 1;
            continue;
        }
        if (ch == '[') {
            let d: i32 = 1;
            i += 1;
            while (i < len && d > 0) {
                if (s[i] == '"' || s[i] == '\'') {
                    const q = s[i];
                    i += 1;
                    while (i < len && s[i] != q) {
                        if (s[i] == '\\' && i + 1 < len) i += 1;
                        i += 1;
                    }
                } else if (s[i] == '[') {
                    d += 1;
                } else if (s[i] == ']') {
                    d -= 1;
                }
                i += 1;
            }
            b += 1;
            continue;
        }
        if (ch == ':') {
            if (i + 1 < len && s[i + 1] == ':') {
                i += 2;
                while (i < len && wcrIsIdentChar(s[i])) : (i += 1) {}
                if (i < len && s[i] == '(') {
                    let d: i32 = 1;
                    i += 1;
                    while (i < len && d > 0) {
                        if (s[i] == '(') d += 1 else if (s[i] == ')') d -= 1;
                        i += 1;
                    }
                }
                c += 1;
                continue;
            }
            i += 1;
            const ns = i;
            while (i < len && wcrIsIdentChar(s[i])) : (i += 1) {}
            const p_name = wcrToLowerAlloc(alloc, s[ns..i]);
            if (i < len && s[i] == '(') {
                let d: i32 = 1;
                i += 1;
                const arg_start = i;
                while (i < len && d > 0) {
                    if (s[i] == '(') d += 1 else if (s[i] == ')') d -= 1;
                    i += 1;
                }
                const inner = if (i > arg_start) s[arg_start .. i - 1] else "";
                if (wcrEql(p_name, "where")) continue;
                if (wcrEql(p_name, "is") || wcrEql(p_name, "not") || wcrEql(p_name, "has")) {
                    const args = wcrSplitTopLevelComma(alloc, inner);
                    let max_sub: i32 = 0;
                    for (raw_arg of args.items) {
                        let arg_trim = wcrTrim(raw_arg);
                        if (arg_trim.len > 0 && (arg_trim[0] == '>' || arg_trim[0] == '+' || arg_trim[0] == '~')) {
                            arg_trim = wcrTrim(arg_trim[1..]);
                        }
                        if (arg_trim.len == 0) continue;
                        if (wcrContainsLegacyPseudoEl(arg_trim)) continue;
                        const sub = wcrCalcSingleSelectorSpecificity(alloc, arg_trim);
                        if (sub > max_sub) max_sub = sub;
                    }
                    a += (max_sub >> 16) & 0xff;
                    b += (max_sub >> 8) & 0xff;
                    c += max_sub & 0xff;
                    continue;
                }
                b += 1;
                continue;
            }
            b += 1;
            continue;
        }
        if (wcrIsAlpha(ch) || ch == '_' || ch == '-' || ch == '\\') {
            while (i < len && (wcrIsIdentChar(s[i]) || s[i] == '|' || s[i] == '\\')) {
                if (s[i] == '\\' && i + 1 < len) i += 1;
                i += 1;
            }
            c += 1;
            continue;
        }
        i += 1;
    }
    return ((a & 0xff) << 16) | ((b & 0xff) << 8) | (c & 0xff);
}

fn wcrCalcMatchedSelectorSpecificity(wctx: WcrCtx, element: JSValue, sel_str: []const u8, normalized_pseudo: []const u8): i32 {
    if (wcrIndexOfByte(sel_str, ',') == null) {
        return wcrCalcSingleSelectorSpecificity(wctx.alloc, sel_str);
    }
    const parts = wcrSplitTopLevelComma(wctx.alloc, sel_str);
    let max_spec: i32 = 0;
    for (p of parts.items) {
        const pt = wcrTrim(p);
        if (pt.len == 0) continue;
        if (wcrMatchesSelector(wctx, element, pt, normalized_pseudo, jsUndefined(), jsUndefined())) {
            const sp = wcrCalcSingleSelectorSpecificity(wctx.alloc, pt);
            if (sp > max_spec) max_spec = sp;
        }
    }
    return max_spec;
}

// =========================================================================
// 7. parseCssRulesInto (Stylesheet Rule Collection, @layer/@media/@supports/@scope, Cascade Sort)
// =========================================================================

const WcrMatchedRule = struct {
    decl: []const u8,
    layer: []const u8,
    spec: i32,
    prox: i32, // -1 means Infinity
    order: i32,
};

const WcrLayerState = struct {
    order_map: ManagedStringMap<i32>,
    layer_seq: i32,
    anon_seq: i32,
};

fn wcrRegisterLayerPath(alloc: std.mem.Allocator, ls: *WcrLayerState, full_path: []const u8): []const u8 {
    if (full_path.len == 0) return "";
    let acc: []const u8 = "";
    let i: usize = 0;
    while (i < full_path.len) {
        const dot_opt = wcrIndexOfByte(full_path[i..], '.');
        let seg_end = full_path.len;
        if (d := dot_opt) seg_end = i + d;
        const seg = wcrTrim(full_path[i..seg_end]);
        if (seg.len > 0) {
            acc = if (acc.len > 0) wcrJoin3(alloc, acc, ".", seg) else seg;
            if (!ls.order_map.contains(acc)) {
                ls.order_map.put(acc, ls.layer_seq) catch {};
                ls.layer_seq += 1;
            }
        }
        i = seg_end + 1;
    }
    return acc;
}

fn wcrPushLayer(alloc: std.mem.Allocator, ls: *WcrLayerState, layer_prefix: []const u8, raw_name: []const u8): []const u8 {
    const nm = wcrTrim(raw_name);
    let full_buf = OwnedBytes.init(alloc);
    if (nm.len > 0) {
        const fp = if (layer_prefix.len > 0) wcrJoin3(alloc, layer_prefix, ".", nm) else nm;
        full_buf.appendSlice(wcrRegisterLayerPath(alloc, ls, fp)) catch {};
    } else {
        const anon_num = std.fmt.allocPrint(alloc, "{d}", .{ls.anon_seq}) catch "0";
        ls.anon_seq += 1;
        const anon_name = wcrJoin2(alloc, "__anon_", anon_num);
        const fp = if (layer_prefix.len > 0) wcrJoin3(alloc, layer_prefix, ".", anon_name) else anon_name;
        full_buf.appendSlice(wcrRegisterLayerPath(alloc, ls, fp)) catch {};
    }
    return full_buf.toOwnedSlice() catch "";
}

fn wcrCmpLayer(alloc: std.mem.Allocator, ls: *WcrLayerState, a: []const u8, b: []const u8): i32 {
    if (wcrEql(a, b)) return 0;
    if (a.len == 0) return 1;
    if (b.len == 0) return -1;
    let ia: usize = 0;
    let ib: usize = 0;
    let acc: []const u8 = "";
    while (ia < a.len && ib < b.len) {
        const da = wcrIndexOfByte(a[ia..], '.');
        const db = wcrIndexOfByte(b[ib..], '.');
        let ea = a.len;
        if (d := da) ea = ia + d;
        let eb = b.len;
        if (d := db) eb = ib + d;
        const sa = a[ia..ea];
        const sb = b[ib..eb];
        if (!wcrEql(sa, sb)) {
            const pa = if (acc.len > 0) wcrJoin3(alloc, acc, ".", sa) else sa;
            const pb = if (acc.len > 0) wcrJoin3(alloc, acc, ".", sb) else sb;
            const oa = ls.order_map.get(pa) ?? 0;
            const ob = ls.order_map.get(pb) ?? 0;
            return oa - ob;
        }
        acc = if (acc.len > 0) wcrJoin3(alloc, acc, ".", sa) else sa;
        ia = ea + 1;
        ib = eb + 1;
    }
    if (ia < a.len) return -1;
    return 1;
}

fn wcrIsCommentSepChar(c: u8): bool {
    return c == '+' || c == '-' || c == '.' || c == '%' || c == '#' || c == '\\' ||
        wcrIsIdentChar(c) || wcrIsDigit(c);
}

fn wcrStripCssComments(alloc: std.mem.Allocator, txt: []const u8): []const u8 {
    if (wcrIndexOf(txt, "/*") == null) return txt;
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
                wcrIsCommentSepChar(out.items[out.items.len - 1]) && wcrIsCommentSepChar(txt[i]))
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

fn wcrMatchKeyframesAt(txt: []const u8, i: usize): usize {
    const rest = txt[i..];
    if (wcrStartsWithIgnoreCase(rest, "@keyframes")) {
        const after = i + 10;
        if (after >= txt.len || !wcrIsIdentChar(txt[after])) return 10;
    } else if (wcrStartsWithIgnoreCase(rest, "@-webkit-keyframes")) {
        const after = i + 18;
        if (after >= txt.len || !wcrIsIdentChar(txt[after])) return 18;
    }
    return 0;
}

fn wcrSkipCssBlockBody(txt: []const u8, start: usize): usize {
    let j: usize = start;
    let in_quote: u8 = 0;
    while (j < txt.len) : (j += 1) {
        const c = txt[j];
        if (in_quote != 0) {
            if (c == '\\' && j + 1 < txt.len) {
                j += 1;
            } else if (c == in_quote) {
                in_quote = 0;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            in_quote = c;
            continue;
        }
        if (c == '/' && j + 1 < txt.len && txt[j + 1] == '*') {
            j += 2;
            while (j + 1 < txt.len && !(txt[j] == '*' && txt[j + 1] == '/')) : (j += 1) {}
            if (j + 1 < txt.len) j += 1 else return txt.len;
            continue;
        }
        if (c == ';') return j + 1;
        if (c == '{') {
            j += 1;
            break;
        }
    }
    if (j >= txt.len) return txt.len;
    let depth: i32 = 1;
    while (j < txt.len && depth > 0) : (j += 1) {
        const c = txt[j];
        if (in_quote != 0) {
            if (c == '\\' && j + 1 < txt.len) {
                j += 1;
            } else if (c == in_quote) {
                in_quote = 0;
            }
            continue;
        }
        if (c == '"' || c == '\'') {
            in_quote = c;
            continue;
        }
        if (c == '/' && j + 1 < txt.len && txt[j + 1] == '*') {
            j += 2;
            while (j + 1 < txt.len && !(txt[j] == '*' && txt[j + 1] == '/')) : (j += 1) {}
            if (j + 1 < txt.len) j += 1 else return txt.len;
            continue;
        }
        if (c == '{') {
            depth += 1;
        } else if (c == '}') {
            depth -= 1;
        }
    }
    return j;
}

fn wcrStripKeyframesBlocks(alloc: std.mem.Allocator, txt: []const u8): []const u8 {
    if (wcrIndexOfIgnoreCase(txt, "@keyframes") == null && wcrIndexOfIgnoreCase(txt, "@-webkit-keyframes") == null) {
        return txt;
    }
    let out = OwnedBytes.init(alloc);
    let stripped = false;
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
            const c_start = i;
            i += 2;
            while (i + 1 < txt.len && !(txt[i] == '*' && txt[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < txt.len) i += 2 else i = txt.len;
            out.appendSlice(txt[c_start..i]) catch {};
            continue;
        }
        if (ch == '@') {
            const kw_len = wcrMatchKeyframesAt(txt, i);
            if (kw_len > 0) {
                stripped = true;
                let j = wcrSkipCssBlockBody(txt, i + kw_len);
                if (out.items.len == 0 || wcrIsWs(out.items[out.items.len - 1])) {
                    while (j < txt.len && wcrIsWs(txt[j])) : (j += 1) {}
                }
                i = j;
                continue;
            }
        }
        out.appendByte(ch) catch {};
        i += 1;
    }
    if (!stripped) return txt;
    return out.toOwnedSlice() catch "";
}

fn wcrResolveVpUnitPx(num: f64, unit_raw: []const u8, vw: f64, vh: f64): f64? {
    let u = unit_raw;
    if (u.len >= 3 && (u[0] == 's' || u[0] == 'S' || u[0] == 'l' || u[0] == 'L' || u[0] == 'd' || u[0] == 'D')) {
        if (u[1] == 'v' || u[1] == 'V') u = u[1..];
    }
    if (wcrEqlIgnoreCase(u, "vw") || wcrEqlIgnoreCase(u, "vi")) return num * vw / 100.0;
    if (wcrEqlIgnoreCase(u, "vh") || wcrEqlIgnoreCase(u, "vb")) return num * vh / 100.0;
    if (wcrEqlIgnoreCase(u, "vmin")) return num * @min(vw, vh) / 100.0;
    if (wcrEqlIgnoreCase(u, "vmax")) return num * @max(vw, vh) / 100.0;
    return null;
}

fn wcrEvalMediaCalc(expr_raw: []const u8, vw: f64, vh: f64): f64? {
    let s = wcrTrim(expr_raw);
    if (s.len == 0) return null;
    while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
        let depth: i32 = 0;
        let wraps = true;
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            if (s[i] == '(') depth += 1
            else if (s[i] == ')') {
                depth -= 1;
                if (depth == 0 && i + 1 < s.len) {
                    wraps = false;
                    break;
                }
            }
        }
        if (!wraps) break;
        s = wcrTrim(s[1 .. s.len - 1]);
    }
    if (wcrStartsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
        return wcrEvalMediaCalc(s[5 .. s.len - 1], vw, vh);
    }
    let depth: i32 = 0;
    let i: usize = s.len;
    while (i > 0) {
        i -= 1;
        const c = s[i];
        if (c == ')') depth += 1
        else if (c == '(') depth -= 1
        else if (depth == 0 && (c == '+' || c == '-') && i > 0 && wcrIsWs(s[i - 1]) && i + 1 < s.len && wcrIsWs(s[i + 1])) {
            const lhs = wcrEvalMediaCalc(s[0..i], vw, vh) ?? return null;
            const rhs = wcrEvalMediaCalc(s[i + 1 ..], vw, vh) ?? return null;
            return if (c == '+') lhs + rhs else lhs - rhs;
        }
    }
    depth = 0;
    i = s.len;
    while (i > 0) {
        i -= 1;
        const c = s[i];
        if (c == ')') depth += 1
        else if (c == '(') depth -= 1
        else if (depth == 0 && (c == '*' || c == '/') && i > 0 && i + 1 < s.len) {
            const lhs = wcrEvalMediaCalc(s[0..i], vw, vh) ?? return null;
            const rhs = wcrEvalMediaCalc(s[i + 1 ..], vw, vh) ?? return null;
            if (c == '*') return lhs * rhs;
            if (rhs == 0.0) return null;
            return lhs / rhs;
        }
    }
    let k: usize = 0;
    if (k < s.len && (s[k] == '+' || s[k] == '-')) k += 1;
    let has_d = false;
    while (k < s.len && s[k] >= '0' && s[k] <= '9') : (k += 1) has_d = true;
    if (k < s.len && s[k] == '.') {
        k += 1;
        while (k < s.len && s[k] >= '0' && s[k] <= '9') : (k += 1) has_d = true;
    }
    if (!has_d) return null;
    const num = std.fmt.parseFloat(f64, s[0..k]) catch return null;
    const unit = wcrTrim(s[k..]);
    if (unit.len == 0 || wcrEqlIgnoreCase(unit, "px")) return num;
    if (wcrEqlIgnoreCase(unit, "em") || wcrEqlIgnoreCase(unit, "rem")) return num * 16.0;
    if (wcrEqlIgnoreCase(unit, "pt")) return num * (96.0 / 72.0);
    if (wcrEqlIgnoreCase(unit, "pc")) return num * 16.0;
    if (wcrEqlIgnoreCase(unit, "in")) return num * 96.0;
    if (wcrEqlIgnoreCase(unit, "cm")) return num * (96.0 / 2.54);
    if (wcrEqlIgnoreCase(unit, "mm")) return num * (96.0 / 25.4);
    if (wcrEqlIgnoreCase(unit, "q")) return num * (96.0 / 101.6);
    if (wcrEqlIgnoreCase(unit, "ch") || wcrEqlIgnoreCase(unit, "ex")) return num * 8.0;
    if (wcrEqlIgnoreCase(unit, "lh") || wcrEqlIgnoreCase(unit, "rlh")) return num * 22.0;
    return wcrResolveVpUnitPx(num, unit, vw, vh);
}

fn wcrNormalizeMediaQuery(alloc: std.mem.Allocator, query: []const u8, vw: f64, vh: f64): []const u8 {
    let out = OwnedBytes.init(alloc);
    let changed = false;
    let i: usize = 0;
    while (i < query.len) {
        if (wcrStartsWithIgnoreCase(query[i..], "calc(")) {
            let j: usize = i + 5;
            let depth: i32 = 1;
            while (j < query.len && depth > 0) : (j += 1) {
                if (query[j] == '(') depth += 1
                else if (query[j] == ')') depth -= 1;
            }
            if (depth == 0) {
                if (px := wcrEvalMediaCalc(query[i + 5 .. j - 1], vw, vh)) {
                    const fs = std.fmt.allocPrint(alloc, "{d:.4}px", .{px}) catch "";
                    if (fs.len > 0) {
                        out.appendSlice(fs) catch return query;
                        changed = true;
                        i = j;
                        continue;
                    }
                }
            }
        }
        if ((query[i] >= '0' && query[i] <= '9') || (query[i] == '.' && i + 1 < query.len && query[i + 1] >= '0' && query[i + 1] <= '9')) {
            const prev_ok = (i == 0) || (!(query[i - 1] >= 'a' && query[i - 1] <= 'z') && !(query[i - 1] >= 'A' && query[i - 1] <= 'Z') && !(query[i - 1] >= '0' && query[i - 1] <= '9') && query[i - 1] != '-' && query[i - 1] != '_');
            if (prev_ok) {
                let j: usize = i;
                while (j < query.len && ((query[j] >= '0' && query[j] <= '9') || query[j] == '.')) : (j += 1) {}
                const u_start = j;
                while (j < query.len && ((query[j] >= 'a' && query[j] <= 'z') || (query[j] >= 'A' && query[j] <= 'Z'))) : (j += 1) {}
                if (j > u_start) {
                    if (num := std.fmt.parseFloat(f64, query[i..u_start]) catch null) {
                        if (px := wcrResolveVpUnitPx(num, query[u_start..j], vw, vh)) {
                            const fs = std.fmt.allocPrint(alloc, "{d:.4}px", .{px}) catch "";
                            if (fs.len > 0) {
                                out.appendSlice(fs) catch return query;
                                changed = true;
                                i = j;
                                continue;
                            }
                        }
                    }
                }
            }
        }
        out.appendByte(query[i]) catch return query;
        i += 1;
    }
    return if (changed) (out.toOwnedSlice() catch "") else query;
}

fn wcrParseNonNegInt(s_raw: []const u8): i64? {
    const s = wcrTrim(s_raw);
    if (s.len == 0) return null;
    let i: usize = 0;
    if (s[0] == '+') {
        i = 1;
        if (i >= s.len) return null;
    }
    let val: i64 = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c < '0' || c > '9') return null;
        if (val > 1_000_000_000) return 1_000_000_000;
        val = val * 10 + @as(i64, c - '0');
    }
    return val;
}

fn wcrColorFeatureDefault(name: []const u8): i64? {
    if (wcrEqlIgnoreCase(name, "color")) return 8;
    if (wcrEqlIgnoreCase(name, "monochrome")) return 0;
    if (wcrEqlIgnoreCase(name, "color-index")) return 0;
    return null;
}

fn wcrEvalColorMediaFeature(inner_raw: []const u8): bool? {
    const inner = wcrTrim(inner_raw);
    if (inner.len == 0) return null;
    if (c_idx := wcrIndexOfByte(inner, ':')) {
        const feat = wcrTrim(inner[0..c_idx]);
        const val_s = wcrTrim(inner[c_idx + 1 ..]);
        let mode: u8 = 0;
        let base_name = feat;
        if (wcrStartsWithIgnoreCase(feat, "min-")) {
            mode = 1;
            base_name = feat[4..];
        } else if (wcrStartsWithIgnoreCase(feat, "max-")) {
            mode = 2;
            base_name = feat[4..];
        }
        const cur_val = wcrColorFeatureDefault(base_name) ?? return null;
        const rhs_val = wcrParseNonNegInt(val_s) ?? return false;
        if (mode == 1) return cur_val >= rhs_val;
        if (mode == 2) return cur_val <= rhs_val;
        return cur_val == rhs_val;
    }
    if (cur_val := wcrColorFeatureDefault(inner)) {
        return cur_val > 0;
    }
    let op_idx: usize? = null;
    let op_len: usize = 0;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        const ch = inner[i];
        if (ch == '<' || ch == '>' || ch == '=') {
            op_idx = i;
            op_len = if ((ch == '<' || ch == '>') && i + 1 < inner.len && inner[i + 1] == '=') 2 else 1;
            break;
        }
    }
    if (oi := op_idx) {
        const lhs = wcrTrim(inner[0..oi]);
        const op = inner[oi .. oi + op_len];
        const rhs = wcrTrim(inner[oi + op_len ..]);
        if (wcrIndexOfByte(rhs, '<') != null || wcrIndexOfByte(rhs, '>') != null || wcrIndexOfByte(rhs, '=') != null) return null;
        if (cur_l := wcrColorFeatureDefault(lhs)) {
            const rv = wcrParseNonNegInt(rhs) ?? return false;
            if (wcrEql(op, "<")) return cur_l < rv;
            if (wcrEql(op, "<=")) return cur_l <= rv;
            if (wcrEql(op, ">")) return cur_l > rv;
            if (wcrEql(op, ">=")) return cur_l >= rv;
            return cur_l == rv;
        }
        if (cur_r := wcrColorFeatureDefault(rhs)) {
            const lv = wcrParseNonNegInt(lhs) ?? return false;
            if (wcrEql(op, "<")) return lv < cur_r;
            if (wcrEql(op, "<=")) return lv <= cur_r;
            if (wcrEql(op, ">")) return lv > cur_r;
            if (wcrEql(op, ">=")) return lv >= cur_r;
            return lv == cur_r;
        }
    }
    return null;
}

fn wcrNormalizeColorMediaFeatures(alloc: std.mem.Allocator, query: []const u8): []const u8 {
    if (wcrIndexOfIgnoreCase(query, "color") == null && wcrIndexOfIgnoreCase(query, "monochrome") == null) {
        return query;
    }
    let out = OwnedBytes.init(alloc);
    let changed = false;
    let i: usize = 0;
    while (i < query.len) {
        if (query[i] == '(') {
            let d: i32 = 0;
            let k = i;
            let close_opt: usize? = null;
            while (k < query.len) : (k += 1) {
                if (query[k] == '(') d += 1
                else if (query[k] == ')') {
                    d -= 1;
                    if (d == 0) {
                        close_opt = k;
                        break;
                    }
                }
            }
            if (close_idx := close_opt) {
                const inner = query[i + 1 .. close_idx];
                if (wcrIndexOfByte(inner, '(') == null) {
                    if (res := wcrEvalColorMediaFeature(inner)) {
                        changed = true;
                        out.appendSlice(if (res) "(min-width: 0px)" else "(min-width: 99999999px)") catch return query;
                        i = close_idx + 1;
                        continue;
                    }
                }
            }
        }
        out.appendByte(query[i]) catch return query;
        i += 1;
    }
    return if (changed) (out.toOwnedSlice() catch "") else query;
}

fn wcrEvalMediaQuery(wctx: WcrCtx, element: JSValue, query_raw: []const u8): bool {
    const query = wcrNormalizeColorMediaFeatures(wctx.alloc, query_raw);
    if (wcrIsValidObj(element)) {
        const doc = JS_GetPropertyStr(wctx.ctx, element, "ownerDocument");
        defer JS_FreeValue(wctx.ctx, doc);
        if (wcrIsValidObj(doc)) {
            const win = JS_GetPropertyStr(wctx.ctx, doc, "defaultView");
            defer JS_FreeValue(wctx.ctx, win);
            if (wcrIsValidObj(win)) {
                const mm = JS_GetPropertyStr(wctx.ctx, win, "matchMedia");
                defer JS_FreeValue(wctx.ctx, mm);
                if (JS_IsFunction(wctx.ctx, mm)) {
                    const vw = @as(f64, @floatFromInt(wcrGetIntProp(wctx.ctx, win, "innerWidth", 800)));
                    const vh = @as(f64, @floatFromInt(wcrGetIntProp(wctx.ctx, win, "innerHeight", 600)));
                    const norm_q = wcrNormalizeMediaQuery(wctx.alloc, query, vw, vh);
                    const jq = jsNewString(wctx.ctx, norm_q);
                    defer JS_FreeValue(wctx.ctx, jq);
                    let args: [1]JSValue = [jq];
                    const res = JS_Call(wctx.ctx, mm, win, 1, unsafe { @ptrCast(&args[0]) });
                    defer JS_FreeValue(wctx.ctx, res);
                    if (jsIsException(res)) {
                        const ex = JS_GetException(wctx.ctx);
                        JS_FreeValue(wctx.ctx, ex);
                    } else if (wcrIsValidObj(res)) {
                        const mv = JS_GetPropertyStr(wctx.ctx, res, "matches");
                        defer JS_FreeValue(wctx.ctx, mv);
                        return JS_ToBool(wctx.ctx, mv) != 0;
                    }
                }
            }
        }
    }
    const g_vw = @as(f64, @floatFromInt(wcrGetIntProp(wctx.ctx, wctx.global_obj, "innerWidth", 800)));
    const g_vh = @as(f64, @floatFromInt(wcrGetIntProp(wctx.ctx, wctx.global_obj, "innerHeight", 600)));
    const norm_gq = wcrNormalizeMediaQuery(wctx.alloc, query, g_vw, g_vh);
    const jq = jsNewString(wctx.ctx, norm_gq);
    defer JS_FreeValue(wctx.ctx, jq);
    if (!wcrHasGlobalFn(wctx, "matchMedia")) return true;
    const res = wcrCallGlobal1(wctx, "matchMedia", jq);
    defer JS_FreeValue(wctx.ctx, res);
    if (!wcrIsValidObj(res)) return true;
    const mv = JS_GetPropertyStr(wctx.ctx, res, "matches");
    defer JS_FreeValue(wctx.ctx, mv);
    return JS_ToBool(wctx.ctx, mv) != 0;
}

fn wcrEvalSupports(wctx: WcrCtx, element: JSValue, cond: []const u8): bool {
    if (wcrHasGlobalFn(wctx, "__capsurf_evalSupportsCondition")) {
        const jc = jsNewString(wctx.ctx, cond);
        defer JS_FreeValue(wctx.ctx, jc);
        const res = wcrCallGlobal1(wctx, "__capsurf_evalSupportsCondition", jc);
        defer JS_FreeValue(wctx.ctx, res);
        if (res.tag == JS_TAG_BOOL && JS_ToBool(wctx.ctx, res) != 0) return true;
    } else {
        const css_obj = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "CSS");
        defer JS_FreeValue(wctx.ctx, css_obj);
        if (wcrIsValidObj(css_obj)) {
            const jc = jsNewString(wctx.ctx, cond);
            defer JS_FreeValue(wctx.ctx, jc);
            const res = wcrCallMethod1(wctx.ctx, css_obj, "supports", jc);
            defer JS_FreeValue(wctx.ctx, res);
            if (JS_ToBool(wctx.ctx, res) != 0) return true;
        }
    }
    if (wcrGetDocIsQuirks(wctx, element)) {
        const t = wcrTrim(cond);
        if (t.len >= 4 && t[0] == '(' && t[t.len - 1] == ')') {
            const inner = wcrTrim(t[1 .. t.len - 1]);
            if (colon := wcrIndexOfByte(inner, ':')) {
                const p_low = wcrToLowerAlloc(wctx.alloc, wcrTrim(inner[0..colon]));
                const v_str = wcrTrim(inner[colon + 1 ..]);
                const v_low = wcrToLowerAlloc(wctx.alloc, v_str);
                if (wcrIsHashlessHexQuirkProp(p_low)) {
                    if (wcrValidateAndNormQuirkColorValue(wctx, p_low, v_str, v_low, true) != null) return true;
                } else if (wcrIsUnitlessQuirkProp(p_low)) {
                    if (wcrValidateAndNormQuirkLengthValue(wctx.alloc, p_low, v_str, v_low, true) != null) return true;
                }
            }
        }
    }
    return false;
}

fn wcrGetParsedRulesJs(wctx: WcrCtx, parse_fn: JSValue, txt: []const u8): JSValue {
    let cache = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_win_rulesCache");
    if (!wcrIsValidObj(cache)) {
        JS_FreeValue(wctx.ctx, cache);
        cache = JS_Eval(wctx.ctx, "new Map()", 9, "<wrcache>", 0);
        * = JS_SetPropertyStr(wctx.ctx, wctx.global_obj, "__capsurf_win_rulesCache", JS_DupValue(wctx.ctx, cache));
    }
    defer JS_FreeValue(wctx.ctx, cache);

    const j_txt = jsNewString(wctx.ctx, txt);
    defer JS_FreeValue(wctx.ctx, j_txt);
    const has_v = wcrCallMethod1(wctx.ctx, cache, "has", j_txt);
    defer JS_FreeValue(wctx.ctx, has_v);
    if (JS_ToBool(wctx.ctx, has_v) != 0) {
        return wcrCallMethod1(wctx.ctx, cache, "get", j_txt);
    }
    const stripped_txt = wcrTrim(wcrStripKeyframesBlocks(wctx.alloc, txt));
    const clean_txt = wcrStripCssComments(wctx.alloc, stripped_txt);
    const j_clean = jsNewString(wctx.ctx, clean_txt);
    defer JS_FreeValue(wctx.ctx, j_clean);
    let args: [1]JSValue = [j_clean];
    const parsed = JS_Call(wctx.ctx, parse_fn, wctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(parsed)) {
        wcrClearException(wctx.ctx);
        return JS_NewArray(wctx.ctx);
    }
    if (wcrGetIntProp(wctx.ctx, cache, "size", 0) >= 128) {
        const clr = wcrCallMethod0(wctx.ctx, cache, "clear");
        JS_FreeValue(wctx.ctx, clr);
    }
    const set_r = wcrCallMethod2(wctx.ctx, cache, "set", j_txt, parsed);
    JS_FreeValue(wctx.ctx, set_r);
    return parsed;
}

fn wcrHasElementClass(fast_classes: []const []const u8, cls: []const u8): bool {
    for (c of fast_classes) {
        if (wcrEql(c, cls)) return true;
    }
    return false;
}

fn wcrHasRealNestedBlock(d_text: []const u8): bool {
    let paren_depth: i32 = 0;
    let brace_depth: i32 = 0;
    let bracket_depth: i32 = 0;
    let in_quote: u8 = 0;
    let stmt_start: usize = 0;
    let i: usize = 0;
    while (i < d_text.len) : (i += 1) {
        const c = d_text[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < d_text.len) {
                i += 1;
                continue;
            }
            if (c == in_quote) in_quote = 0;
        } else if (c == '\\' && i + 1 < d_text.len) {
            i += 1;
        } else if (c == '"' || c == '\'') {
            in_quote = c;
        } else if (c == '(') {
            paren_depth += 1;
        } else if (c == ')') {
            if (paren_depth > 0) paren_depth -= 1;
        } else if (c == '[') {
            bracket_depth += 1;
        } else if (c == ']') {
            if (bracket_depth > 0) bracket_depth -= 1;
        } else if (c == '{') {
            if (brace_depth == 0 && paren_depth == 0 && bracket_depth == 0) {
                const prefix = wcrTrim(d_text[stmt_start..i]);
                if (!(wcrStartsWith(prefix, "--") && wcrIndexOfByte(prefix, ':') != null)) {
                    return true;
                }
            }
            brace_depth += 1;
        } else if (c == '}') {
            if (brace_depth > 0) brace_depth -= 1;
        } else if (c == ';' && paren_depth == 0 && brace_depth == 0 && bracket_depth == 0) {
            stmt_start = i + 1;
        }
    }
    return false;
}

fn wcrCollectNestedRules(
    wctx: WcrCtx,
    element: JSValue,
    parse_fn: JSValue,
    ls: *WcrLayerState,
    matched: *ManagedVec<WcrMatchedRule>,
    seq: *i32,
    layer_prefix: []const u8,
    cur_prox: i32,
    normalized_pseudo: []const u8,
    scope_root: JSValue,
    ns_map: JSValue,
    fast_el: bool,
    fast_classes: []const []const u8,
    fast_id: []const u8,
    raw_cur_sel: []const u8,
    d_text: []const u8,
    nest_depth: i32,
) {
    if (nest_depth > 12) return;
    const implicit_scope = wcrIsValidObj(scope_root) && raw_cur_sel.len > 0 && (raw_cur_sel[0] == '>' || raw_cur_sel[0] == '+' || raw_cur_sel[0] == '~');
    const cur_sel = if (implicit_scope) wcrJoin2(wctx.alloc, ":scope ", raw_cur_sel) else raw_cur_sel;
    const spec_sel = if (implicit_scope) raw_cur_sel else cur_sel;

    if (wcrIndexOfByte(d_text, '{') == null || !wcrHasRealNestedBlock(d_text)) {
        if (fast_el && !wcrIsValidObj(scope_root)) {
            if (wcrIsSimpleClassOrId(cur_sel, '.')) {
                if (wcrHasElementClass(fast_classes, cur_sel[1..])) {
                    matched.push(WcrMatchedRule{
                        decl: d_text,
                        layer: layer_prefix,
                        spec: wcrCalcSingleSelectorSpecificity(wctx.alloc, spec_sel),
                        prox: cur_prox,
                        order: seq.*,
                    }) catch {};
                    seq.* += 1;
                }
                return;
            }
            if (wcrIsSimpleClassOrId(cur_sel, '#')) {
                if (wcrEql(fast_id, cur_sel[1..])) {
                    matched.push(WcrMatchedRule{
                        decl: d_text,
                        layer: layer_prefix,
                        spec: wcrCalcSingleSelectorSpecificity(wctx.alloc, spec_sel),
                        prox: cur_prox,
                        order: seq.*,
                    }) catch {};
                    seq.* += 1;
                }
                return;
            }
        }
        if (wcrMatchesSelector(wctx, element, cur_sel, normalized_pseudo, scope_root, ns_map)) {
            matched.push(WcrMatchedRule{
                decl: wcrRewritePartDecl(wctx, element, cur_sel, d_text),
                layer: layer_prefix,
                spec: wcrCalcMatchedSelectorSpecificity(wctx, element, spec_sel, normalized_pseudo),
                prox: cur_prox,
                order: seq.*,
            }) catch {};
            seq.* += 1;
        }
        return;
    }

    const sub_rules = wcrGetParsedRulesJs(wctx, parse_fn, d_text);
    defer JS_FreeValue(wctx.ctx, sub_rules);
    const slen = wcrGetArrayLen(wctx.ctx, sub_rules);
    let own_decls = OwnedBytes.init(wctx.alloc);
    let si: u32 = 0;
    while (si < slen) : (si += 1) {
        const sr = JS_GetPropertyUint32(wctx.ctx, sub_rules, si);
        defer JS_FreeValue(wctx.ctx, sr);
        if (!wcrIsValidObj(sr)) continue;
        const s_sel = wcrTrim(wcrGetStrProp(wctx.ctx, wctx.alloc, sr, "selectorText") ?? "");
        const s_decl = wcrGetStrProp(wctx.ctx, wctx.alloc, sr, "declText") ?? "";
        if (wcrStartsWithIgnoreCase(s_sel, "@media") && (s_sel.len == 6 || wcrIsWs(s_sel[6]))) {
            const mq = wcrTrim(s_sel[6..]);
            if (wcrEvalMediaQuery(wctx, element, mq) && s_decl.len < d_text.len) {
                wcrCollectNestedRules(wctx, element, parse_fn, ls, matched, seq, layer_prefix, cur_prox, normalized_pseudo, scope_root, ns_map, fast_el, fast_classes, fast_id, cur_sel, s_decl, nest_depth + 1);
            }
        } else if (wcrStartsWithIgnoreCase(s_sel, "@supports") && (s_sel.len == 9 || wcrIsWs(s_sel[9]))) {
            const sc = wcrTrim(s_sel[9..]);
            if (wcrEvalSupports(wctx, element, sc) && s_decl.len < d_text.len) {
                wcrCollectNestedRules(wctx, element, parse_fn, ls, matched, seq, layer_prefix, cur_prox, normalized_pseudo, scope_root, ns_map, fast_el, fast_classes, fast_id, cur_sel, s_decl, nest_depth + 1);
            }
        } else if (wcrStartsWithIgnoreCase(s_sel, "@layer") && (s_sel.len == 6 || wcrIsWs(s_sel[6]))) {
            if (s_decl.len < d_text.len) {
                let next_buf = OwnedBytes.init(wctx.alloc);
                next_buf.appendSlice(wcrPushLayer(wctx.alloc, ls, layer_prefix, wcrTrim(s_sel[6..]))) catch {};
                wcrCollectNestedRules(wctx, element, parse_fn, ls, matched, seq, next_buf.items, cur_prox, normalized_pseudo, scope_root, ns_map, fast_el, fast_classes, fast_id, cur_sel, s_decl, nest_depth + 1);
            }
        } else if (wcrStartsWith(s_sel, "@")) {
            continue;
        } else if (s_sel.len > 0) {
            const needs_is = wcrIndexOfByte(cur_sel, ',') != null || wcrIndexOfByte(cur_sel, ' ') != null || wcrIndexOfByte(cur_sel, '>') != null || wcrIndexOfByte(cur_sel, '+') != null || wcrIndexOfByte(cur_sel, '~') != null;
            const parent_ref = if (needs_is) wcrJoin3(wctx.alloc, ":is(", cur_sel, ")") else cur_sel;
            let fb = OwnedBytes.init(wctx.alloc);
            if (wcrIndexOfByte(s_sel, '&') != null) {
                for (ch of s_sel) {
                    if (ch == '&') fb.appendSlice(parent_ref) catch {} else fb.appendByte(ch) catch {};
                }
            } else {
                fb.appendSlice(parent_ref) catch {};
                fb.appendByte(' ') catch {};
                fb.appendSlice(s_sel) catch {};
            }
            const full_sel = fb.items;
            if (s_decl.len < d_text.len) {
                wcrCollectNestedRules(wctx, element, parse_fn, ls, matched, seq, layer_prefix, cur_prox, normalized_pseudo, scope_root, ns_map, fast_el, fast_classes, fast_id, full_sel, s_decl, nest_depth + 1);
            }
        } else {
            if (css_txt := wcrGetStrProp(wctx.ctx, wctx.alloc, sr, "cssText")) {
                if (css_txt.len > 0) {
                    if (own_decls.items.len > 0) own_decls.appendByte(';') catch {};
                    own_decls.appendSlice(css_txt) catch {};
                }
            }
        }
    }
    if (own_decls.items.len > 0 && wcrMatchesSelector(wctx, element, cur_sel, normalized_pseudo, scope_root, ns_map)) {
        matched.push(WcrMatchedRule{
            decl: wcrRewritePartDecl(wctx, element, cur_sel, own_decls.items),
            layer: layer_prefix,
            spec: wcrCalcMatchedSelectorSpecificity(wctx, element, spec_sel, normalized_pseudo),
            prox: cur_prox,
            order: seq.*,
        }) catch {};
        seq.* += 1;
    }
}

fn wcrParseNamespaceRule(wctx: WcrCtx, raw_css: []const u8, ns_map: JSValue) {
    if (!wcrIsValidObj(ns_map)) return;
    let pos: usize = 10; // after "@namespace"
    while (pos < raw_css.len && wcrIsWs(raw_css[pos])) : (pos += 1) {}
    if (pos >= raw_css.len) return;

    let prefix: []const u8 = "";
    if (!wcrStartsWithIgnoreCase(raw_css[pos..], "url(") && raw_css[pos] != '"' && raw_css[pos] != '\'') {
        const ps = pos;
        while (pos < raw_css.len && !wcrIsWs(raw_css[pos])) : (pos += 1) {}
        prefix = raw_css[ps..pos];
        while (pos < raw_css.len && wcrIsWs(raw_css[pos])) : (pos += 1) {}
    }
    if (pos >= raw_css.len) return;

    let uri: []const u8 = "";
    if (wcrStartsWithIgnoreCase(raw_css[pos..], "url(")) {
        pos += 4;
        while (pos < raw_css.len && wcrIsWs(raw_css[pos])) : (pos += 1) {}
        if (pos < raw_css.len && (raw_css[pos] == '"' || raw_css[pos] == '\'')) {
            const q = raw_css[pos];
            pos += 1;
            const us = pos;
            while (pos < raw_css.len && raw_css[pos] != q) : (pos += 1) {}
            uri = raw_css[us..pos];
        } else {
            const us = pos;
            while (pos < raw_css.len && raw_css[pos] != ')' && !wcrIsWs(raw_css[pos])) : (pos += 1) {}
            uri = raw_css[us..pos];
        }
    } else if (raw_css[pos] == '"' || raw_css[pos] == '\'') {
        const q = raw_css[pos];
        pos += 1;
        const us = pos;
        while (pos < raw_css.len && raw_css[pos] != q) : (pos += 1) {}
        uri = raw_css[us..pos];
    } else {
        return;
    }

    if (prefix.len > 0) {
        const pf = JS_GetPropertyStr(wctx.ctx, ns_map, "prefixes");
        defer JS_FreeValue(wctx.ctx, pf);
        wcrMapSetStr(wctx.ctx, pf, prefix, uri);
    } else {
        * = JS_SetPropertyStr(wctx.ctx, ns_map, "defaultNs", jsNewString(wctx.ctx, uri));
    }
}

struct WcrSibInfo {
    idx: i32,
    cnt: i32,
}

fn wcrGetSiblingIndexCount(wctx: WcrCtx, el: JSValue): WcrSibInfo {
    if (!wcrIsValidObj(el)) return WcrSibInfo{ idx: 1, cnt: 1 };
    const parent = JS_GetPropertyStr(wctx.ctx, el, "parentElement");
    defer JS_FreeValue(wctx.ctx, parent);
    if (!wcrIsValidObj(parent)) return WcrSibInfo{ idx: 1, cnt: 1 };
    const children = JS_GetPropertyStr(wctx.ctx, parent, "children");
    defer JS_FreeValue(wctx.ctx, children);
    const clen = wcrGetArrayLen(wctx.ctx, children);
    if (clen == 0) return WcrSibInfo{ idx: 1, cnt: 1 };
    let idx: i32 = 1;
    let cnt: i32 = 0;
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const ch = JS_GetPropertyUint32(wctx.ctx, children, i);
        defer JS_FreeValue(wctx.ctx, ch);
        if (!wcrIsValidObj(ch)) continue;
        if (wcrGetIntProp(wctx.ctx, ch, "nodeType", 1) != 1) continue;
        cnt += 1;
        if (wcrSameNode(wctx.ctx, ch, el)) {
            idx = cnt;
        }
    }
    if (cnt <= 0) return WcrSibInfo{ idx: 1, cnt: 1 };
    return WcrSibInfo{ idx: idx, cnt: cnt };
}

fn wcrExpandSiblingCalls(wctx: WcrCtx, el: JSValue, s: []const u8): []const u8 {
    if (wcrIndexOfIgnoreCase(s, "sibling-index") == null && wcrIndexOfIgnoreCase(s, "sibling-count") == null) return s;
    const sc = wcrGetSiblingIndexCount(wctx, el);
    const idx_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{sc.idx}) catch return s;
    const cnt_s = std.fmt.allocPrint(wctx.alloc, "{d}", .{sc.cnt}) catch return s;
    let out = OwnedBytes.init(wctx.alloc);
    let i: usize = 0;
    while (i < s.len) {
        let is_idx = false;
        let is_cnt = false;
        if (wcrStartsWithIgnoreCase(s[i..], "sibling-index")) {
            is_idx = true;
        } else if (wcrStartsWithIgnoreCase(s[i..], "sibling-count")) {
            is_cnt = true;
        }
        if (is_idx || is_cnt) {
            let j = i + 13;
            while (j < s.len && wcrIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] == '(') {
                j += 1;
                while (j < s.len && wcrIsWs(s[j])) : (j += 1) {}
                if (j < s.len && s[j] == ')') {
                    out.appendSlice(if (is_idx) idx_s else cnt_s) catch return s;
                    i = j + 1;
                    continue;
                }
            }
        }
        out.appendByte(s[i]) catch return s;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn wcrStripOuterParens(s_raw: []const u8): []const u8 {
    let s = wcrTrim(s_raw);
    while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
        let d: i32 = 0;
        let in_q: u8 = 0;
        let wraps_all = true;
        let i: usize = 0;
        while (i < s.len) : (i += 1) {
            const ch = s[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < s.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
                continue;
            }
            if (ch == '"' || ch == '\'') { in_q = ch; continue; }
            if (ch == '(') d += 1 else if (ch == ')') d -= 1;
            if (d == 0 && i + 1 < s.len) { wraps_all = false; break; }
        }
        if (!wraps_all) break;
        s = wcrTrim(s[1 .. s.len - 1]);
    }
    return s;
}

fn wcrGetContainerAxisPx(wctx: WcrCtx, el: JSValue, cs: JSValue, is_width: bool): f64? {
    const prop = if (is_width) "width" else "height";
    const jp = jsNewString(wctx.ctx, prop);
    defer JS_FreeValue(wctx.ctx, jp);
    const pv_js = wcrCallMethod1(wctx.ctx, cs, "getPropertyValue", jp);
    defer JS_FreeValue(wctx.ctx, pv_js);
    const pv_s = wcrTrim(wcrJsToStr(wctx.ctx, wctx.alloc, pv_js));
    if (pv_s.len > 0 && !wcrEqlIgnoreCase(pv_s, "auto")) {
        if (px := wcrEvalMediaCalc(pv_s, 800.0, 600.0)) return px;
    }
    const off_prop = if (is_width) "offsetWidth" else "offsetHeight";
    const off_v = JS_GetPropertyStr(wctx.ctx, el, off_prop);
    defer JS_FreeValue(wctx.ctx, off_v);
    let num: f64 = 0.0;
    if (JS_ToFloat64(wctx.ctx, unsafe { &num }, off_v) == 0 && std.math.isFinite(num)) {
        return num;
    }
    return null;
}

fn wcrCmpContainerDim(lhs: f64, op: []const u8, rhs: f64): bool {
    const eps: f64 = 0.001;
    if (wcrEql(op, "=")) return @abs(lhs - rhs) <= eps;
    if (wcrEql(op, "<")) return lhs < rhs - eps;
    if (wcrEql(op, "<=")) return lhs <= rhs + eps;
    if (wcrEql(op, ">")) return lhs > rhs + eps;
    if (wcrEql(op, ">=")) return lhs >= rhs - eps;
    return false;
}

fn wcrEvalSingleContainerSizeFeat(wctx: WcrCtx, container_el: JSValue, cs: JSValue, feat_raw: []const u8): bool {
    const feat_stripped = wcrStripOuterParens(feat_raw);
    if (feat_stripped.len == 0) return false;
    const feat = wcrTrim(wcrExpandSiblingCalls(wctx, container_el, feat_stripped));
    if (feat.len == 0 || wcrHasRandomCall(feat)) return false;

    // Colon form: (width: 100px), (min-width: ...), (max-width: ...), (inline-size: ...), etc.
    let colon_idx: usize? = null;
    let p_depth: i32 = 0;
    let i: usize = 0;
    while (i < feat.len) : (i += 1) {
        if (feat[i] == '(') { p_depth += 1; continue; }
        if (feat[i] == ')') { if (p_depth > 0) p_depth -= 1; continue; }
        if (feat[i] == ':' && p_depth == 0) { colon_idx = i; break; }
    }
    if (ci := colon_idx) {
        const name = wcrTrim(feat[0..ci]);
        const val_s = wcrTrim(feat[ci + 1 ..]);
        const rv = wcrEvalMediaCalc(val_s, 800.0, 600.0) ?? return false;
        if (wcrEqlIgnoreCase(name, "width") || wcrEqlIgnoreCase(name, "inline-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, true) ?? return false;
            return wcrCmpContainerDim(cur, "=", rv);
        }
        if (wcrEqlIgnoreCase(name, "min-width") || wcrEqlIgnoreCase(name, "min-inline-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, true) ?? return false;
            return wcrCmpContainerDim(cur, ">=", rv);
        }
        if (wcrEqlIgnoreCase(name, "max-width") || wcrEqlIgnoreCase(name, "max-inline-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, true) ?? return false;
            return wcrCmpContainerDim(cur, "<=", rv);
        }
        if (wcrEqlIgnoreCase(name, "height") || wcrEqlIgnoreCase(name, "block-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, false) ?? return false;
            return wcrCmpContainerDim(cur, "=", rv);
        }
        if (wcrEqlIgnoreCase(name, "min-height") || wcrEqlIgnoreCase(name, "min-block-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, false) ?? return false;
            return wcrCmpContainerDim(cur, ">=", rv);
        }
        if (wcrEqlIgnoreCase(name, "max-height") || wcrEqlIgnoreCase(name, "max-block-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, false) ?? return false;
            return wcrCmpContainerDim(cur, "<=", rv);
        }
        return false;
    }

    // Range syntax: width = <expr>, width >= <expr>, <expr> <= width, etc.
    p_depth = 0;
    i = 0;
    let op_start: usize? = null;
    let op_len: usize = 0;
    while (i < feat.len) : (i += 1) {
        if (feat[i] == '(') { p_depth += 1; continue; }
        if (feat[i] == ')') { if (p_depth > 0) p_depth -= 1; continue; }
        if (p_depth == 0 && (feat[i] == '<' || feat[i] == '>' || feat[i] == '=')) {
            op_start = i;
            if ((feat[i] == '<' || feat[i] == '>') && i + 1 < feat.len && feat[i + 1] == '=') {
                op_len = 2;
            } else {
                op_len = 1;
            }
            break;
        }
    }
    if (os := op_start) {
        const lhs = wcrTrim(feat[0..os]);
        const op = feat[os .. os + op_len];
        const rhs = wcrTrim(feat[os + op_len ..]);
        if (wcrEqlIgnoreCase(lhs, "width") || wcrEqlIgnoreCase(lhs, "inline-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, true) ?? return false;
            const rv = wcrEvalMediaCalc(rhs, 800.0, 600.0) ?? return false;
            return wcrCmpContainerDim(cur, op, rv);
        }
        if (wcrEqlIgnoreCase(lhs, "height") || wcrEqlIgnoreCase(lhs, "block-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, false) ?? return false;
            const rv = wcrEvalMediaCalc(rhs, 800.0, 600.0) ?? return false;
            return wcrCmpContainerDim(cur, op, rv);
        }
        if (wcrEqlIgnoreCase(rhs, "width") || wcrEqlIgnoreCase(rhs, "inline-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, true) ?? return false;
            const lv = wcrEvalMediaCalc(lhs, 800.0, 600.0) ?? return false;
            return wcrCmpContainerDim(lv, op, cur);
        }
        if (wcrEqlIgnoreCase(rhs, "height") || wcrEqlIgnoreCase(rhs, "block-size")) {
            const cur = wcrGetContainerAxisPx(wctx, container_el, cs, false) ?? return false;
            const lv = wcrEvalMediaCalc(lhs, 800.0, 600.0) ?? return false;
            return wcrCmpContainerDim(lv, op, cur);
        }
    }
    return false;
}

fn wcrEvalContainerSizeCond(wctx: WcrCtx, container_el: JSValue, cs: JSValue, cond_raw: []const u8): bool {
    const cond = wcrStripOuterParens(cond_raw);
    if (cond.len == 0) return false;
    let or_parts = ManagedVec<[]const u8>.init(wctx.alloc);
    let and_parts = ManagedVec<[]const u8>.init(wctx.alloc);
    {
        let start: usize = 0;
        let d: i32 = 0;
        let in_q: u8 = 0;
        let i: usize = 0;
        while (i < cond.len) : (i += 1) {
            const ch = cond[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < cond.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
                continue;
            }
            if (ch == '"' || ch == '\'') { in_q = ch; continue; }
            if (ch == '(') { d += 1; continue; }
            if (ch == ')') { if (d > 0) d -= 1; continue; }
            if (d == 0) {
                if (i + 4 <= cond.len && wcrIsWs(cond[i]) && wcrEqlIgnoreCase(cond[i + 1 .. i + 3], "or") && wcrIsWs(cond[i + 3])) {
                    or_parts.push(wcrTrim(cond[start..i])) catch {};
                    start = i + 4;
                    i += 3;
                } else if (i + 5 <= cond.len && wcrIsWs(cond[i]) && wcrEqlIgnoreCase(cond[i + 1 .. i + 4], "and") && wcrIsWs(cond[i + 4])) {
                    and_parts.push(wcrTrim(cond[start..i])) catch {};
                    start = i + 5;
                    i += 4;
                }
            }
        }
        if (or_parts.items.len > 0) {
            or_parts.push(wcrTrim(cond[start..])) catch {};
        } else if (and_parts.items.len > 0) {
            and_parts.push(wcrTrim(cond[start..])) catch {};
        }
    }
    if (or_parts.items.len > 1) {
        for (op of or_parts.items) {
            if (wcrEvalContainerSizeCond(wctx, container_el, cs, op)) return true;
        }
        return false;
    }
    if (and_parts.items.len > 1) {
        for (ap of and_parts.items) {
            if (!wcrEvalContainerSizeCond(wctx, container_el, cs, ap)) return false;
        }
        return true;
    }
    if (wcrStartsWithIgnoreCase(cond, "not ") || wcrStartsWithIgnoreCase(cond, "not(")) {
        return !wcrEvalContainerSizeCond(wctx, container_el, cs, wcrTrim(cond[3..]));
    }
    return wcrEvalSingleContainerSizeFeat(wctx, container_el, cs, cond);
}

fn wcrEvalSingleContainerStyle(wctx: WcrCtx, container_el: JSValue, cs: JSValue, feat_raw: []const u8): bool {
    const feat = wcrTrim(feat_raw);
    if (feat.len == 0) return false;
    let colon_idx: usize? = null;
    let p_depth: i32 = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i < feat.len) : (i += 1) {
        const ch = feat[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < feat.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') { p_depth += 1; continue; }
        if (ch == ')') { if (p_depth > 0) p_depth -= 1; continue; }
        if (ch == ':' && p_depth == 0) {
            colon_idx = i;
            break;
        }
    }
    const prop_name = if (ci := colon_idx) wcrTrim(feat[0..ci]) else feat;
    if (!wcrStartsWith(prop_name, "--") || prop_name.len <= 2) return false;

    const jp = jsNewString(wctx.ctx, prop_name);
    defer JS_FreeValue(wctx.ctx, jp);
    const pv_js = wcrCallMethod1(wctx.ctx, cs, "getPropertyValue", jp);
    defer JS_FreeValue(wctx.ctx, pv_js);
    const pv_s = wcrTrim(wcrJsToStr(wctx.ctx, wctx.alloc, pv_js));

    if (colon_idx == null) {
        return pv_s.len > 0;
    }
    let rhs = wcrTrim(feat[colon_idx.? + 1 ..]);
    if (wcrHasRandomCall(rhs) || wcrHasRandomCall(pv_s)) return false;
    if (wcrIndexOfIgnoreCase(rhs, "attr(") != null) {
        rhs = wcrTrim(wcrResolveAttrExpressions(wctx, container_el, rhs));
    }
    const had_sib = wcrIndexOfIgnoreCase(rhs, "sibling-index") != null || wcrIndexOfIgnoreCase(rhs, "sibling-count") != null;
    if (had_sib) {
        rhs = wcrTrim(wcrExpandSiblingCalls(wctx, container_el, rhs));
    }
    if (wcrEql(pv_s, rhs)) return true;
    if (had_sib || wcrIndexOfIgnoreCase(rhs, "calc(") != null) {
        if (rv := wcrEvalMediaCalc(rhs, 800.0, 600.0)) {
            if (pv := wcrEvalMediaCalc(pv_s, 800.0, 600.0)) {
                return @abs(pv - rv) <= 0.001;
            }
        }
    }
    return false;
}

fn wcrEvalContainerStyleCond(wctx: WcrCtx, container_el: JSValue, cs: JSValue, cond_raw: []const u8): bool {
    let cond = wcrTrim(cond_raw);
    if (cond.len == 0) return false;
    while (cond.len >= 2 && cond[0] == '(' && cond[cond.len - 1] == ')') {
        let d: i32 = 0;
        let in_q: u8 = 0;
        let wraps_all = true;
        let i: usize = 0;
        while (i < cond.len) : (i += 1) {
            const ch = cond[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < cond.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
                continue;
            }
            if (ch == '"' || ch == '\'') { in_q = ch; continue; }
            if (ch == '(') d += 1 else if (ch == ')') d -= 1;
            if (d == 0 && i + 1 < cond.len) { wraps_all = false; break; }
        }
        if (!wraps_all) break;
        cond = wcrTrim(cond[1 .. cond.len - 1]);
    }
    let or_parts = ManagedVec<[]const u8>.init(wctx.alloc);
    let and_parts = ManagedVec<[]const u8>.init(wctx.alloc);
    {
        let start: usize = 0;
        let d: i32 = 0;
        let in_q: u8 = 0;
        let i: usize = 0;
        while (i < cond.len) : (i += 1) {
            const ch = cond[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < cond.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
                continue;
            }
            if (ch == '"' || ch == '\'') { in_q = ch; continue; }
            if (ch == '(') { d += 1; continue; }
            if (ch == ')') { if (d > 0) d -= 1; continue; }
            if (d == 0) {
                if (i + 4 <= cond.len && wcrIsWs(cond[i]) && wcrEqlIgnoreCase(cond[i + 1 .. i + 3], "or") && wcrIsWs(cond[i + 3])) {
                    or_parts.push(wcrTrim(cond[start..i])) catch {};
                    start = i + 4;
                    i += 3;
                } else if (i + 5 <= cond.len && wcrIsWs(cond[i]) && wcrEqlIgnoreCase(cond[i + 1 .. i + 4], "and") && wcrIsWs(cond[i + 4])) {
                    and_parts.push(wcrTrim(cond[start..i])) catch {};
                    start = i + 5;
                    i += 4;
                }
            }
        }
        if (or_parts.items.len > 0) {
            or_parts.push(wcrTrim(cond[start..])) catch {};
        } else if (and_parts.items.len > 0) {
            and_parts.push(wcrTrim(cond[start..])) catch {};
        }
    }
    if (or_parts.items.len > 1) {
        for (op of or_parts.items) {
            if (wcrEvalContainerStyleCond(wctx, container_el, cs, op)) return true;
        }
        return false;
    }
    if (and_parts.items.len > 1) {
        for (ap of and_parts.items) {
            if (!wcrEvalContainerStyleCond(wctx, container_el, cs, ap)) return false;
        }
        return true;
    }
    if (wcrStartsWithIgnoreCase(cond, "not ") || wcrStartsWithIgnoreCase(cond, "not(")) {
        return !wcrEvalContainerStyleCond(wctx, container_el, cs, wcrTrim(cond[3..]));
    }
    if (wcrStartsWithIgnoreCase(cond, "style(") && cond[cond.len - 1] == ')') {
        return wcrEvalSingleContainerStyle(wctx, container_el, cs, cond[6 .. cond.len - 1]);
    }
    return false;
}

enum WcrCqEval {
    False,
    True,
    Unknown,
}

fn wcrIsValidPositionAreaKw(kw: []const u8): bool {
    const kws: [29][]const u8 = [
        "left", "center", "right", "span-left", "span-right",
        "x-start", "x-end", "span-x-start", "span-x-end",
        "top", "bottom", "span-top", "span-bottom",
        "y-start", "y-end", "span-y-start", "span-y-end",
        "block-start", "block-end", "span-block-start", "span-block-end",
        "inline-start", "inline-end", "span-inline-start", "span-inline-end",
        "self-block-start", "self-block-end", "self-inline-start", "self-inline-end",
    ];
    for (k of kws) {
        if (wcrEqlIgnoreCase(kw, k)) return true;
    }
    return wcrEqlIgnoreCase(kw, "start") ||
        wcrEqlIgnoreCase(kw, "end") ||
        wcrEqlIgnoreCase(kw, "span-start") ||
        wcrEqlIgnoreCase(kw, "span-end") ||
        wcrEqlIgnoreCase(kw, "self-start") ||
        wcrEqlIgnoreCase(kw, "self-end") ||
        wcrEqlIgnoreCase(kw, "span-self-start") ||
        wcrEqlIgnoreCase(kw, "span-self-end") ||
        wcrEqlIgnoreCase(kw, "span-all") ||
        wcrEqlIgnoreCase(kw, "span-self-block-start") ||
        wcrEqlIgnoreCase(kw, "span-self-block-end") ||
        wcrEqlIgnoreCase(kw, "span-self-inline-start") ||
        wcrEqlIgnoreCase(kw, "span-self-inline-end") ||
        wcrEqlIgnoreCase(kw, "any");
}

fn wcrTryTacticBit(kw: []const u8): u8 {
    if (wcrEqlIgnoreCase(kw, "flip-block")) return 1;
    if (wcrEqlIgnoreCase(kw, "flip-inline")) return 2;
    if (wcrEqlIgnoreCase(kw, "flip-start")) return 4;
    if (wcrEqlIgnoreCase(kw, "flip-x")) return 8;
    if (wcrEqlIgnoreCase(kw, "flip-y")) return 16;
    return 0;
}

fn wcrIsValidDashedIdent(tok: []const u8): bool {
    if (tok.len <= 2 || tok[0] != '-' || tok[1] != '-') return false;
    let i: usize = 2;
    while (i < tok.len) : (i += 1) {
        const c = tok[i];
        const ok = (c >= 'a' && c <= 'z') ||
            (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') ||
            c == '-' ||
            c == '_' ||
            c >= 0x80;
        if (!ok) return false;
    }
    return true;
}

fn wcrIsValidAnchoredFallbackValue(raw: []const u8): bool {
    let it = std.mem.tokenizeAny(u8, raw, " \t\r\n");
    let toks: [8][]const u8 = [""; 8];
    let count: usize = 0;
    while (tok := it.next()) {
        if (count >= 8) return false;
        toks[count] = tok;
        count += 1;
    }
    if (count == 0) return false;
    if (count == 1) {
        const t1 = toks[0];
        return wcrEqlIgnoreCase(t1, "none") ||
            wcrTryTacticBit(t1) != 0 ||
            wcrIsValidDashedIdent(t1) ||
            wcrIsValidPositionAreaKw(t1);
    }
    let dashed_cnt: usize = 0;
    let tactic_mask: u8 = 0;
    let all_try = true;
    let ti: usize = 0;
    while (ti < count) : (ti += 1) {
        const tok = toks[ti];
        const bit = wcrTryTacticBit(tok);
        if (bit != 0) {
            if ((tactic_mask & bit) != 0) {
                all_try = false;
                break;
            }
            tactic_mask |= bit;
        } else if (wcrIsValidDashedIdent(tok)) {
            if (dashed_cnt >= 1) {
                all_try = false;
                break;
            }
            dashed_cnt += 1;
        } else {
            all_try = false;
            break;
        }
    }
    if (all_try) return true;
    if (count == 2) {
        const t1 = toks[0];
        const t2 = toks[1];
        if (wcrEqlIgnoreCase(t1, "none") || wcrEqlIgnoreCase(t2, "none")) return false;
        return wcrIsValidPositionAreaKw(t1) && wcrIsValidPositionAreaKw(t2);
    }
    return false;
}

fn wcrHasTopLevelCqCombinator(cond_raw: []const u8): bool {
    const s = wcrTrim(cond_raw);
    if (s.len >= 4 && wcrEqlIgnoreCase(s[0..3], "not") && (wcrIsWs(s[3]) || s[3] == '(')) {
        return true;
    }
    let d: i32 = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < s.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') { d += 1; continue; }
        if (ch == ')') {
            if (d > 0) d -= 1;
            if (d == 0) {
                if (i + 3 <= s.len && wcrEqlIgnoreCase(s[i + 1 .. i + 3], "or") && (i + 3 == s.len || wcrIsWs(s[i + 3]) || s[i + 3] == '(')) return true;
                if (i + 4 <= s.len && wcrEqlIgnoreCase(s[i + 1 .. i + 4], "and") && (i + 4 == s.len || wcrIsWs(s[i + 4]) || s[i + 4] == '(')) return true;
            }
            continue;
        }
        if (d == 0 && wcrIsWs(ch)) {
            if (i + 4 <= s.len && wcrEqlIgnoreCase(s[i + 1 .. i + 3], "or") && (wcrIsWs(s[i + 3]) || s[i + 3] == '(')) return true;
            if (i + 5 <= s.len && wcrEqlIgnoreCase(s[i + 1 .. i + 4], "and") && (wcrIsWs(s[i + 4]) || s[i + 4] == '(')) return true;
        }
    }
    return false;
}

fn wcrEvalAnchoredFeature3(clause_raw: []const u8): WcrCqEval {
    const s = wcrStripOuterParens(clause_raw);
    if (s.len == 0) return WcrCqEval.Unknown;
    if (wcrHasTopLevelCqCombinator(s)) {
        return wcrEvalAnchoredOrClause3(s);
    }
    if (wcrEqlIgnoreCase(s, "fallback")) {
        return WcrCqEval.False;
    }
    if (colon := wcrIndexOfByte(s, ':')) {
        const feat = wcrTrim(s[0..colon]);
        const val = wcrTrim(s[colon + 1 ..]);
        if (wcrEqlIgnoreCase(feat, "fallback")) {
            return if (wcrIsValidAnchoredFallbackValue(val)) WcrCqEval.False else WcrCqEval.Unknown;
        }
        return WcrCqEval.Unknown;
    }
    return WcrCqEval.Unknown;
}

fn wcrEvalAnchoredAndClause3(cond_raw: []const u8): WcrCqEval {
    const s = wcrTrim(cond_raw);
    if (s.len == 0) return WcrCqEval.Unknown;
    if (s.len >= 4 && wcrEqlIgnoreCase(s[0..3], "not") && (wcrIsWs(s[3]) || s[3] == '(')) {
        const sub = wcrEvalAnchoredAndClause3(s[3..]);
        if (sub == WcrCqEval.True) return WcrCqEval.False;
        if (sub == WcrCqEval.False) return WcrCqEval.True;
        return WcrCqEval.Unknown;
    }
    let pos: usize = 0;
    let seg_start: usize = 0;
    let d: i32 = 0;
    let in_q: u8 = 0;
    let any_clause = false;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        const ch = s[pos];
        if (in_q != 0) {
            if (ch == '\\' && pos + 1 < s.len) { pos += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') {
            d += 1;
        } else if (ch == ')') {
            if (d > 0) d -= 1;
            if (d == 0 && pos + 4 <= s.len &&
                wcrEqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                (pos + 4 == s.len || wcrIsWs(s[pos + 4]) || s[pos + 4] == '('))
            {
                const seg = wcrTrim(s[seg_start .. pos + 1]);
                if (seg.len > 0) {
                    any_clause = true;
                    const r = wcrEvalAnchoredFeature3(seg);
                    if (r == WcrCqEval.False) return WcrCqEval.False;
                    if (r == WcrCqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 4;
                pos += 3;
            }
        } else if (d == 0 && pos + 5 <= s.len &&
            wcrIsWs(ch) &&
            wcrEqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
            (wcrIsWs(s[pos + 4]) || s[pos + 4] == '('))
        {
            const seg = wcrTrim(s[seg_start..pos]);
            if (seg.len > 0) {
                any_clause = true;
                const r = wcrEvalAnchoredFeature3(seg);
                if (r == WcrCqEval.False) return WcrCqEval.False;
                if (r == WcrCqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 4;
            pos += 3;
        }
    }
    const tail = wcrTrim(s[seg_start..]);
    if (tail.len > 0) {
        any_clause = true;
        const r = wcrEvalAnchoredFeature3(tail);
        if (r == WcrCqEval.False) return WcrCqEval.False;
        if (r == WcrCqEval.Unknown) saw_unknown = true;
    }
    if (!any_clause) return WcrCqEval.Unknown;
    return if (saw_unknown) WcrCqEval.Unknown else WcrCqEval.True;
}

fn wcrEvalAnchoredOrClause3(cond_raw: []const u8): WcrCqEval {
    const s = wcrTrim(cond_raw);
    if (s.len == 0) return WcrCqEval.Unknown;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let d: i32 = 0;
    let in_q: u8 = 0;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        const ch = s[pos];
        if (in_q != 0) {
            if (ch == '\\' && pos + 1 < s.len) { pos += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') {
            d += 1;
        } else if (ch == ')') {
            if (d > 0) d -= 1;
            if (d == 0 && pos + 3 <= s.len &&
                wcrEqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                (pos + 3 == s.len || wcrIsWs(s[pos + 3]) || s[pos + 3] == '('))
            {
                const seg = wcrTrim(s[seg_start .. pos + 1]);
                if (seg.len > 0) {
                    const r = wcrEvalAnchoredAndClause3(seg);
                    if (r == WcrCqEval.True) return WcrCqEval.True;
                    if (r == WcrCqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 3;
                pos += 2;
            }
        } else if (d == 0 && pos + 4 <= s.len &&
            wcrIsWs(ch) &&
            wcrEqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
            (wcrIsWs(s[pos + 3]) || s[pos + 3] == '('))
        {
            const seg = wcrTrim(s[seg_start..pos]);
            if (seg.len > 0) {
                const r = wcrEvalAnchoredAndClause3(seg);
                if (r == WcrCqEval.True) return WcrCqEval.True;
                if (r == WcrCqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 3;
            pos += 2;
        }
    }
    const tail = wcrTrim(s[seg_start..]);
    if (tail.len > 0) {
        const r = wcrEvalAnchoredAndClause3(tail);
        if (r == WcrCqEval.True) return WcrCqEval.True;
        if (r == WcrCqEval.Unknown) saw_unknown = true;
    }
    return if (saw_unknown) WcrCqEval.Unknown else WcrCqEval.False;
}

fn wcrEvalSingleContainerClause3(
    wctx: WcrCtx,
    container_el: JSValue,
    cs: JSValue,
    clause_raw: []const u8,
    is_size_container: bool,
    is_anchored_container: bool,
): WcrCqEval {
    const trimmed = wcrTrim(clause_raw);
    const s = wcrStripOuterParens(trimmed);
    if (s.len == 0) return WcrCqEval.False;
    if (s.len < trimmed.len && wcrHasTopLevelCqCombinator(s)) {
        return wcrEvalContainerOrClause3(wctx, container_el, cs, s, is_size_container, is_anchored_container);
    }
    if (s.len >= 10 && wcrStartsWithIgnoreCase(s, "anchored(") && s[s.len - 1] == ')') {
        if (!is_anchored_container) return WcrCqEval.Unknown;
        return wcrEvalAnchoredOrClause3(s[9 .. s.len - 1]);
    }
    if (s.len >= 7 && wcrStartsWithIgnoreCase(s, "style(") && s[s.len - 1] == ')') {
        const inner = wcrTrim(s[6 .. s.len - 1]);
        if (inner.len >= 9 && wcrStartsWithIgnoreCase(inner, "anchored(")) {
            return WcrCqEval.Unknown;
        }
        if (wcrHasRandomCall(inner)) {
            return WcrCqEval.Unknown;
        }
        return if (wcrEvalSingleContainerStyle(wctx, container_el, cs, inner)) WcrCqEval.True else WcrCqEval.False;
    }
    if (!is_size_container) return WcrCqEval.Unknown;
    if (wcrHasRandomCall(s)) {
        return WcrCqEval.Unknown;
    }
    if (wcrIndexOfIgnoreCase(s, "width") == null
        && wcrIndexOfIgnoreCase(s, "height") == null
        && wcrIndexOfIgnoreCase(s, "inline-size") == null
        && wcrIndexOfIgnoreCase(s, "block-size") == null)
    {
        return WcrCqEval.Unknown;
    }
    return if (wcrEvalSingleContainerSizeFeat(wctx, container_el, cs, s)) WcrCqEval.True else WcrCqEval.False;
}

fn wcrEvalContainerAndClause3(
    wctx: WcrCtx,
    container_el: JSValue,
    cs: JSValue,
    cond_raw: []const u8,
    is_size_container: bool,
    is_anchored_container: bool,
): WcrCqEval {
    const s = wcrTrim(cond_raw);
    if (s.len == 0) return WcrCqEval.False;
    if (s.len >= 4 && wcrEqlIgnoreCase(s[0..3], "not") && (wcrIsWs(s[3]) || s[3] == '(')) {
        const sub = wcrEvalContainerAndClause3(wctx, container_el, cs, s[3..], is_size_container, is_anchored_container);
        if (sub == WcrCqEval.True) return WcrCqEval.False;
        if (sub == WcrCqEval.False) return WcrCqEval.True;
        return WcrCqEval.Unknown;
    }
    let pos: usize = 0;
    let seg_start: usize = 0;
    let d: i32 = 0;
    let in_q: u8 = 0;
    let any_clause = false;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        const ch = s[pos];
        if (in_q != 0) {
            if (ch == '\\' && pos + 1 < s.len) { pos += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') {
            d += 1;
        } else if (ch == ')') {
            if (d > 0) d -= 1;
            if (d == 0 && pos + 4 <= s.len &&
                wcrEqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                (pos + 4 == s.len || wcrIsWs(s[pos + 4]) || s[pos + 4] == '('))
            {
                const seg = wcrTrim(s[seg_start .. pos + 1]);
                if (seg.len > 0) {
                    any_clause = true;
                    const r = wcrEvalSingleContainerClause3(wctx, container_el, cs, seg, is_size_container, is_anchored_container);
                    if (r == WcrCqEval.False) return WcrCqEval.False;
                    if (r == WcrCqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 4;
                pos += 3;
            }
        } else if (d == 0 && pos + 5 <= s.len &&
            wcrIsWs(ch) &&
            wcrEqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
            (wcrIsWs(s[pos + 4]) || s[pos + 4] == '('))
        {
            const seg = wcrTrim(s[seg_start..pos]);
            if (seg.len > 0) {
                any_clause = true;
                const r = wcrEvalSingleContainerClause3(wctx, container_el, cs, seg, is_size_container, is_anchored_container);
                if (r == WcrCqEval.False) return WcrCqEval.False;
                if (r == WcrCqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 4;
            pos += 3;
        }
    }
    const tail = wcrTrim(s[seg_start..]);
    if (tail.len > 0) {
        any_clause = true;
        const r = wcrEvalSingleContainerClause3(wctx, container_el, cs, tail, is_size_container, is_anchored_container);
        if (r == WcrCqEval.False) return WcrCqEval.False;
        if (r == WcrCqEval.Unknown) saw_unknown = true;
    }
    if (!any_clause) return WcrCqEval.False;
    return if (saw_unknown) WcrCqEval.Unknown else WcrCqEval.True;
}

fn wcrEvalContainerOrClause3(
    wctx: WcrCtx,
    container_el: JSValue,
    cs: JSValue,
    cond_raw: []const u8,
    is_size_container: bool,
    is_anchored_container: bool,
): WcrCqEval {
    const s = wcrTrim(cond_raw);
    if (s.len == 0) return WcrCqEval.False;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let d: i32 = 0;
    let in_q: u8 = 0;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        const ch = s[pos];
        if (in_q != 0) {
            if (ch == '\\' && pos + 1 < s.len) { pos += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') {
            d += 1;
        } else if (ch == ')') {
            if (d > 0) d -= 1;
            if (d == 0 && pos + 3 <= s.len &&
                wcrEqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                (pos + 3 == s.len || wcrIsWs(s[pos + 3]) || s[pos + 3] == '('))
            {
                const seg = wcrTrim(s[seg_start .. pos + 1]);
                if (seg.len > 0) {
                    const r = wcrEvalContainerAndClause3(wctx, container_el, cs, seg, is_size_container, is_anchored_container);
                    if (r == WcrCqEval.True) return WcrCqEval.True;
                    if (r == WcrCqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 3;
                pos += 2;
            }
        } else if (d == 0 && pos + 4 <= s.len &&
            wcrIsWs(ch) &&
            wcrEqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
            (wcrIsWs(s[pos + 3]) || s[pos + 3] == '('))
        {
            const seg = wcrTrim(s[seg_start..pos]);
            if (seg.len > 0) {
                const r = wcrEvalContainerAndClause3(wctx, container_el, cs, seg, is_size_container, is_anchored_container);
                if (r == WcrCqEval.True) return WcrCqEval.True;
                if (r == WcrCqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 3;
            pos += 2;
        }
    }
    const tail = wcrTrim(s[seg_start..]);
    if (tail.len > 0) {
        const r = wcrEvalContainerAndClause3(wctx, container_el, cs, tail, is_size_container, is_anchored_container);
        if (r == WcrCqEval.True) return WcrCqEval.True;
        if (r == WcrCqEval.Unknown) saw_unknown = true;
    }
    return if (saw_unknown) WcrCqEval.Unknown else WcrCqEval.False;
}

fn wcrEvalContainerQuery(wctx: WcrCtx, element: JSValue, prelude_raw: []const u8): bool {
    const prelude = wcrTrim(prelude_raw);
    if (prelude.len == 0) return false;
    const has_style = wcrIndexOfIgnoreCase(prelude, "style(") != null;
    const has_anchored = wcrIndexOfIgnoreCase(prelude, "anchored(") != null;
    const has_size = wcrIndexOfIgnoreCase(prelude, "width") != null
        || wcrIndexOfIgnoreCase(prelude, "height") != null
        || wcrIndexOfIgnoreCase(prelude, "inline-size") != null
        || wcrIndexOfIgnoreCase(prelude, "block-size") != null;
    if (!has_style && !has_anchored && !has_size) {
        return false;
    }
    let cname: []const u8 = "";
    let cond = prelude;
    if (lp := wcrIndexOfByte(prelude, '(')) {
        const before = wcrTrim(prelude[0..lp]);
        if (before.len > 0 && !wcrEqlIgnoreCase(before, "not") && !wcrStartsWithIgnoreCase(before, "style") && !wcrStartsWithIgnoreCase(before, "anchored")) {
            let ws_idx: usize? = null;
            let bi: usize = 0;
            while (bi < before.len) : (bi += 1) {
                if (wcrIsWs(before[bi])) {
                    ws_idx = bi;
                    break;
                }
            }
            if (wi := ws_idx) {
                const first_tok = wcrTrim(before[0..wi]);
                const rest_tok = wcrTrim(before[wi..]);
                if (wcrEqlIgnoreCase(rest_tok, "not") || wcrEqlIgnoreCase(rest_tok, "style") || wcrEqlIgnoreCase(rest_tok, "anchored")) {
                    cname = first_tok;
                    cond = wcrTrim(prelude[wi..]);
                } else {
                    cname = before;
                    cond = wcrTrim(prelude[lp..]);
                }
            } else {
                cname = before;
                cond = wcrTrim(prelude[lp..]);
            }
        }
    }
    if (!wcrIsValidObj(element)) return false;
    let cur = JS_GetPropertyStr(wctx.ctx, element, "parentElement");
    while (wcrIsValidObj(cur) && wcrGetIntProp(wctx.ctx, cur, "nodeType", 0) == 1) {
        const cs = wcrCallGlobal1(wctx, "getComputedStyle", cur);
        if (wcrIsValidObj(cs)) {
            let name_ok = true;
            if (cname.len > 0) {
                const jcn = jsNewString(wctx.ctx, "container-name");
                const cn_js = wcrCallMethod1(wctx.ctx, cs, "getPropertyValue", jcn);
                JS_FreeValue(wctx.ctx, jcn);
                const cn_s = wcrTrim(wcrJsToStr(wctx.ctx, wctx.alloc, cn_js));
                JS_FreeValue(wctx.ctx, cn_js);
                name_ok = wcrEql(cn_s, cname);
            }
            const jct = jsNewString(wctx.ctx, "container-type");
            const ct_js = wcrCallMethod1(wctx.ctx, cs, "getPropertyValue", jct);
            JS_FreeValue(wctx.ctx, jct);
            const ct_s = wcrTrim(wcrJsToStr(wctx.ctx, wctx.alloc, ct_js));
            JS_FreeValue(wctx.ctx, ct_js);
            const is_size_container = wcrIndexOfIgnoreCase(ct_s, "size") != null;
            const is_anchored_container = wcrIndexOfIgnoreCase(ct_s, "anchored") != null;
            const type_ok = (has_size && is_size_container) || (has_anchored && is_anchored_container);
            if (name_ok && type_ok) {
                const res = wcrEvalContainerOrClause3(wctx, cur, cs, cond, is_size_container, is_anchored_container);
                JS_FreeValue(wctx.ctx, cs);
                JS_FreeValue(wctx.ctx, cur);
                return res == WcrCqEval.True;
            } else if (name_ok && has_style) {
                const res = wcrEvalContainerOrClause3(wctx, cur, cs, cond, is_size_container, is_anchored_container);
                JS_FreeValue(wctx.ctx, cs);
                if (res == WcrCqEval.True) {
                    JS_FreeValue(wctx.ctx, cur);
                    return true;
                }
            } else {
                JS_FreeValue(wctx.ctx, cs);
            }
        } else {
            JS_FreeValue(wctx.ctx, cs);
        }
        const next_p = JS_GetPropertyStr(wctx.ctx, cur, "parentElement");
        JS_FreeValue(wctx.ctx, cur);
        cur = next_p;
    }
    JS_FreeValue(wctx.ctx, cur);
    return false;
}

fn wcrCollectFromText(
    wctx: WcrCtx,
    element: JSValue,
    parse_fn: JSValue,
    ls: *WcrLayerState,
    matched: *ManagedVec<WcrMatchedRule>,
    seq: *i32,
    normalized_pseudo: []const u8,
    fast_el: bool,
    fast_classes: []const []const u8,
    fast_id: []const u8,
    text: []const u8,
    layer_prefix: []const u8,
    scope_root: JSValue,
    scope_prox: i32,
    depth: i32,
    ns_map: JSValue,
) {
    if (depth >= 32) return;
    if (JS_IsFunction(wctx.ctx, parse_fn)) {
        const rules = wcrGetParsedRulesJs(wctx, parse_fn, wcrTrim(text));
        defer JS_FreeValue(wctx.ctx, rules);
        const rlen = wcrGetArrayLen(wctx.ctx, rules);
        let i: u32 = 0;
        while (i < rlen) : (i += 1) {
            const r = JS_GetPropertyUint32(wctx.ctx, rules, i);
            defer JS_FreeValue(wctx.ctx, r);
            if (!wcrIsValidObj(r)) continue;
            const sel = wcrTrim(wcrGetStrProp(wctx.ctx, wctx.alloc, r, "selectorText") ?? "");
            const raw_css = wcrTrim(wcrGetStrProp(wctx.ctx, wctx.alloc, r, "cssText") ?? "");
            const decl_txt = wcrGetStrProp(wctx.ctx, wctx.alloc, r, "declText") ?? "";

            if (sel.len == 0 && wcrStartsWithIgnoreCase(raw_css, "@namespace") && (raw_css.len == 10 || wcrIsWs(raw_css[10]))) {
                wcrParseNamespaceRule(wctx, raw_css, ns_map);
                continue;
            }
            if (sel.len == 0 && raw_css.len > 0 && wcrIsValidObj(scope_root) && wcrIndexOfByte(raw_css, ':') != null && wcrIndexOfByte(raw_css, '{') == null && !wcrStartsWith(raw_css, "@")) {
                if (wcrSameNode(wctx.ctx, element, scope_root) && normalized_pseudo.len == 0) {
                    matched.push(WcrMatchedRule{
                        decl: raw_css,
                        layer: layer_prefix,
                        spec: 0,
                        prox: scope_prox,
                        order: seq.*,
                    }) catch {};
                    seq.* += 1;
                }
                continue;
            }
            if (sel.len == 0 && wcrStartsWithIgnoreCase(raw_css, "@layer") && (raw_css.len == 6 || wcrIsWs(raw_css[6]))) {
                let stmt = wcrTrim(raw_css[6..]);
                if (wcrEndsWith(stmt, ";")) stmt = wcrTrim(stmt[0 .. stmt.len - 1]);
                if (stmt.len > 0) {
                    let ni: usize = 0;
                    while (ni < stmt.len) {
                        const c_opt = wcrIndexOfByte(stmt[ni..], ',');
                        let ne = stmt.len;
                        if (c := c_opt) ne = ni + c;
                        const nm = wcrTrim(stmt[ni..ne]);
                        if (nm.len > 0) {
                            const fp = if (layer_prefix.len > 0) wcrJoin3(wctx.alloc, layer_prefix, ".", nm) else nm;
                            * = wcrRegisterLayerPath(wctx.alloc, ls, fp);
                        }
                        ni = ne + 1;
                    }
                }
                continue;
            }
            if (wcrStartsWithIgnoreCase(sel, "@layer") && (sel.len == 6 || wcrIsWs(sel[6]))) {
                let next_buf = OwnedBytes.init(wctx.alloc);
                next_buf.appendSlice(wcrPushLayer(wctx.alloc, ls, layer_prefix, sel[6..])) catch {};
                wcrCollectFromText(wctx, element, parse_fn, ls, matched, seq, normalized_pseudo, fast_el, fast_classes, fast_id, decl_txt, next_buf.items, scope_root, scope_prox, depth + 1, ns_map);
            } else if (wcrStartsWithIgnoreCase(sel, "@media") && (sel.len == 6 || wcrIsWs(sel[6]))) {
                const query = wcrTrim(sel[6..]);
                if (wcrEvalMediaQuery(wctx, element, query)) {
                    wcrCollectFromText(wctx, element, parse_fn, ls, matched, seq, normalized_pseudo, fast_el, fast_classes, fast_id, decl_txt, layer_prefix, scope_root, scope_prox, depth + 1, ns_map);
                }
            } else if (wcrStartsWithIgnoreCase(sel, "@supports") && (sel.len == 9 || wcrIsWs(sel[9]))) {
                const cond = wcrTrim(sel[9..]);
                if (wcrEvalSupports(wctx, element, cond)) {
                    wcrCollectFromText(wctx, element, parse_fn, ls, matched, seq, normalized_pseudo, fast_el, fast_classes, fast_id, decl_txt, layer_prefix, scope_root, scope_prox, depth + 1, ns_map);
                }
            } else if (wcrStartsWithIgnoreCase(sel, "@container") && (sel.len == 10 || wcrIsWs(sel[10]) || sel[10] == '(')) {
                const c_prelude = wcrTrim(sel[10..]);
                if (wcrEvalContainerQuery(wctx, element, c_prelude)) {
                    wcrCollectFromText(wctx, element, parse_fn, ls, matched, seq, normalized_pseudo, fast_el, fast_classes, fast_id, decl_txt, layer_prefix, scope_root, scope_prox, depth + 1, ns_map);
                }
            } else if (wcrStartsWithIgnoreCase(sel, "@scope") && (sel.len == 6 || wcrIsWs(sel[6]))) {
                if (!wcrHasGlobalFn(wctx, "parseScopePrelude")) continue;
                const prelude = wcrTrim(sel[6..]);
                const j_pre = jsNewString(wctx.ctx, prelude);
                defer JS_FreeValue(wctx.ctx, j_pre);
                const sp = wcrCallGlobal1(wctx, "parseScopePrelude", j_pre);
                defer JS_FreeValue(wctx.ctx, sp);
                if (!wcrIsValidObj(sp)) continue;
                const valid_v = JS_GetPropertyStr(wctx.ctx, sp, "valid");
                defer JS_FreeValue(wctx.ctx, valid_v);
                if (JS_ToBool(wctx.ctx, valid_v) == 0) continue;

                const start_v = JS_GetPropertyStr(wctx.ctx, sp, "start");
                defer JS_FreeValue(wctx.ctx, start_v);
                const end_v = JS_GetPropertyStr(wctx.ctx, sp, "end");
                defer JS_FreeValue(wctx.ctx, end_v);
                const start_opt = wcrJsToOptStr(wctx.ctx, wctx.alloc, start_v);
                const end_opt = wcrJsToOptStr(wctx.ctx, wctx.alloc, end_v);

                let cand_roots = ManagedVec<JSValue>.init(wctx.alloc);
                let cand_proxs = ManagedVec<i32>.init(wctx.alloc);

                if (st_sel := start_opt) {
                    let cur = JS_DupValue(wctx.ctx, element);
                    let dist: i32 = 0;
                    while (wcrIsValidObj(cur) && wcrGetIntProp(wctx.ctx, cur, "nodeType", 0) == 1) {
                        if (wcrMatchesSingleSelector(wctx, cur, st_sel, scope_root, jsUndefined())) {
                            cand_roots.push(JS_DupValue(wctx.ctx, cur)) catch {};
                            cand_proxs.push(dist) catch {};
                        }
                        const pe = JS_GetPropertyStr(wctx.ctx, cur, "parentElement");
                        JS_FreeValue(wctx.ctx, cur);
                        cur = pe;
                        dist += 1;
                    }
                    JS_FreeValue(wctx.ctx, cur);
                } else {
                    let cur = JS_DupValue(wctx.ctx, element);
                    let dist: i32 = 0;
                    while (wcrIsValidObj(cur) && wcrGetIntProp(wctx.ctx, cur, "nodeType", 0) == 1) {
                        let has_style = false;
                        const ch_arr = JS_GetPropertyStr(wctx.ctx, cur, "children");
                        defer JS_FreeValue(wctx.ctx, ch_arr);
                        const ch_len = wcrGetArrayLen(wctx.ctx, ch_arr);
                        let k: u32 = 0;
                        while (k < ch_len) : (k += 1) {
                            const ch_el = JS_GetPropertyUint32(wctx.ctx, ch_arr, k);
                            defer JS_FreeValue(wctx.ctx, ch_el);
                            if (wcrEql(wcrGetElementTagLower(wctx, ch_el), "style")) {
                                has_style = true;
                                break;
                            }
                        }
                        if (has_style) {
                            cand_roots.push(JS_DupValue(wctx.ctx, cur)) catch {};
                            cand_proxs.push(dist) catch {};
                            JS_FreeValue(wctx.ctx, cur);
                            break;
                        }
                        const pe = JS_GetPropertyStr(wctx.ctx, cur, "parentElement");
                        JS_FreeValue(wctx.ctx, cur);
                        cur = pe;
                        dist += 1;
                    }
                    if (cand_roots.items.len == 0) JS_FreeValue(wctx.ctx, cur);
                }

                let ci: usize = 0;
                while (ci < cand_roots.items.len) : (ci += 1) {
                    const c_root = cand_roots.items[ci];
                    const c_prox = cand_proxs.items[ci];
                    let excluded = false;
                    if (end_sel := end_opt) {
                        let ec = JS_DupValue(wctx.ctx, element);
                        while (wcrIsValidObj(ec) && wcrGetIntProp(wctx.ctx, ec, "nodeType", 0) == 1 && !wcrSameNode(wctx.ctx, ec, c_root)) {
                            if (wcrMatchesSingleSelector(wctx, ec, end_sel, c_root, jsUndefined())) {
                                excluded = true;
                                break;
                            }
                            const pe = JS_GetPropertyStr(wctx.ctx, ec, "parentElement");
                            JS_FreeValue(wctx.ctx, ec);
                            ec = pe;
                        }
                        JS_FreeValue(wctx.ctx, ec);
                    }
                    if (!excluded) {
                        wcrCollectFromText(wctx, element, parse_fn, ls, matched, seq, normalized_pseudo, fast_el, fast_classes, fast_id, decl_txt, layer_prefix, c_root, c_prox, 0, ns_map);
                    }
                    JS_FreeValue(wctx.ctx, c_root);
                }
            } else if (wcrStartsWith(sel, "@")) {
                continue;
            } else if (sel.len > 0) {
                wcrCollectNestedRules(wctx, element, parse_fn, ls, matched, seq, layer_prefix, scope_prox, normalized_pseudo, scope_root, ns_map, fast_el, fast_classes, fast_id, sel, decl_txt, 0);
            }
        }
        return;
    }

    // Fallback simple { } rule scan when splitStylesheetRules is unavailable
    let pos: usize = 0;
    while (pos < text.len) {
        const ob_opt = wcrIndexOfByte(text[pos..], '{');
        if (ob_opt == null) break;
        const ob = pos + ob_opt.?;
        const cb_opt = wcrIndexOfByte(text[ob + 1 ..], '}');
        if (cb_opt == null) break;
        const cb = ob + 1 + cb_opt.?;
        const sel_str = wcrTrim(text[pos..ob]);
        const decl_block = text[ob + 1 .. cb];
        if (sel_str.len > 0 && wcrIndexOfByte(sel_str, '}') == null && wcrIndexOfByte(decl_block, '{') == null) {
            if (wcrMatchesSelector(wctx, element, sel_str, normalized_pseudo, jsUndefined(), ns_map)) {
                matched.push(WcrMatchedRule{
                    decl: wcrRewritePartDecl(wctx, element, sel_str, decl_block),
                    layer: layer_prefix,
                    spec: wcrCalcMatchedSelectorSpecificity(wctx, element, sel_str, normalized_pseudo),
                    prox: -1,
                    order: seq.*,
                }) catch {};
                seq.* += 1;
            }
        }
        pos = cb + 1;
    }
}

fn wcrCmpMatchedRule(alloc: std.mem.Allocator, ls: *WcrLayerState, x: WcrMatchedRule, y: WcrMatchedRule, imp_mode: bool): i32 {
    const lc = if (imp_mode) wcrCmpLayer(alloc, ls, y.layer, x.layer) else wcrCmpLayer(alloc, ls, x.layer, y.layer);
    if (lc != 0) return lc;
    if (x.spec != y.spec) return x.spec - y.spec;
    if (x.prox != y.prox) {
        if (x.prox < 0) return -1; // Infinity - py > 0 => py - Infinity < 0
        if (y.prox < 0) return 1;
        return y.prox - x.prox;
    }
    return x.order - y.order;
}

fn wcrSortMatchedRules(alloc: std.mem.Allocator, ls: *WcrLayerState, items: []WcrMatchedRule, imp_mode: bool) {
    // Insertion sort preserves stability and is fast for typical matched rule counts
    let i: usize = 1;
    while (i < items.len) : (i += 1) {
        const key = items[i];
        let j: usize = i;
        while (j > 0 && wcrCmpMatchedRule(alloc, ls, items[j - 1], key, imp_mode) > 0) : (j -= 1) {
            items[j] = items[j - 1];
        }
        items[j] = key;
    }
}

fn wcrParseCssRulesInto(
    wctx: WcrCtx,
    element: JSValue,
    css_text_or_list: JSValue,
    computed_map: JSValue,
    normalized_pseudo: []const u8,
    mode: []const u8,
) {
    let sheet_list = ManagedVec<[]const u8>.init(wctx.alloc);
    let raw_buf = OwnedBytes.init(wctx.alloc);
    if (JS_IsArray(css_text_or_list)) {
        const len = wcrGetArrayLen(wctx.ctx, css_text_or_list);
        let i: u32 = 0;
        while (i < len) : (i += 1) {
            const item = JS_GetPropertyUint32(wctx.ctx, css_text_or_list, i);
            defer JS_FreeValue(wctx.ctx, item);
            const s = wcrJsToStr(wctx.ctx, wctx.alloc, item);
            sheet_list.push(s) catch {};
            if (i > 0) raw_buf.appendByte('\n') catch {};
            raw_buf.appendSlice(s) catch {};
        }
    } else {
        const s = wcrJsToStr(wctx.ctx, wctx.alloc, css_text_or_list);
        sheet_list.push(s) catch {};
        raw_buf.appendSlice(s) catch {};
    }
    const clean_css = raw_buf.items;

    const parse_fn = JS_GetPropertyStr(wctx.ctx, wctx.global_obj, "splitStylesheetRules");
    defer JS_FreeValue(wctx.ctx, parse_fn);

    let ls = WcrLayerState{
        order_map: ManagedStringMap<i32>.init(wctx.alloc),
        layer_seq: 0,
        anon_seq: 0,
    };
    let matched = ManagedVec<WcrMatchedRule>.init(wctx.alloc);
    let seq: i32 = 0;

    const fast_el = normalized_pseudo.len == 0 && wcrIsValidObj(element) && wcrGetIntProp(wctx.ctx, element, "nodeType", 0) == 1;
    let fast_classes = ManagedVec<[]const u8>.init(wctx.alloc);
    let fast_id: []const u8 = "";
    if (fast_el) {
        const cn = JS_GetPropertyStr(wctx.ctx, element, "className");
        defer JS_FreeValue(wctx.ctx, cn);
        if (cn.tag == JS_TAG_STRING) {
            const cs = wcrTrim(wcrJsToStr(wctx.ctx, wctx.alloc, cn));
            if (cs.len > 0) {
                fast_classes = wcrSplitCssTopLevelWhitespace(wctx.alloc, cs);
            }
        }
        fast_id = wcrGetStrProp(wctx.ctx, wctx.alloc, element, "id") ?? "";
    }

    for (sheet_text of sheet_list.items) {
        if (sheet_text.len == 0) continue;
        const has_ns_kw = std.mem.indexOf(u8, sheet_text, "@namespace") != null || std.mem.indexOf(u8, sheet_text, "@NAMESPACE") != null;
        const sheet_ns_map = if (has_ns_kw) JS_Eval(wctx.ctx, "({defaultNs:null,prefixes:new Map()})", 37, "<ns>", 0) else jsNull();
        defer JS_FreeValue(wctx.ctx, sheet_ns_map);
        wcrCollectFromText(
            wctx,
            element,
            parse_fn,
            &ls,
            &matched,
            &seq,
            normalized_pseudo,
            fast_el,
            fast_classes.items,
            fast_id,
            sheet_text,
            "",
            jsUndefined(),
            -1,
            0,
            sheet_ns_map,
        );
    }

    if (matched.items.len == 0) return;

    const has_revert_layer = wcrIndexOfIgnoreCase(clean_css, "revert-layer") != null || wcrHasVarOrEnvCall(clean_css);
    const has_revert_rule = wcrIndexOfIgnoreCase(clean_css, "revert-rule") != null || wcrHasVarOrEnvCall(clean_css);

    if (!wcrEql(mode, "important")) {
        const normal_sorted = unsafe { wctx.alloc.dupe(WcrMatchedRule, matched.items) } catch return;
        wcrSortMatchedRules(wctx.alloc, &ls, normal_sorted, false);
        let cur_layer = normal_sorted[0].layer;
        let prev_layer_snap = if (has_revert_layer) wcrCloneMap(wctx, computed_map) else jsNull();
        defer JS_FreeValue(wctx.ctx, prev_layer_snap);
        for (m of normal_sorted) {
            if (has_revert_layer && !wcrEql(m.layer, cur_layer)) {
                cur_layer = m.layer;
                JS_FreeValue(wctx.ctx, prev_layer_snap);
                prev_layer_snap = wcrCloneMap(wctx, computed_map);
            }
            const prev_rule_snap = if (has_revert_rule) wcrCloneMap(wctx, computed_map) else jsNull();
            defer JS_FreeValue(wctx.ctx, prev_rule_snap);
            wcrParseDeclarationsBlockInto(wctx, element, m.decl, computed_map, "normal", prev_layer_snap, prev_rule_snap);
        }
    }

    let has_any_imp = false;
    if (!wcrEql(mode, "normal")) {
        for (m of matched.items) {
            if (wcrIndexOfIgnoreCase(m.decl, "!important") != null) {
                has_any_imp = true;
                break;
            }
        }
    }
    if (has_any_imp) {
        const imp_sorted = unsafe { wctx.alloc.dupe(WcrMatchedRule, matched.items) } catch return;
        wcrSortMatchedRules(wctx.alloc, &ls, imp_sorted, true);
        let cur_imp_layer = imp_sorted[0].layer;
        let prev_imp_snap = if (has_revert_layer) wcrCloneMap(wctx, computed_map) else jsNull();
        defer JS_FreeValue(wctx.ctx, prev_imp_snap);
        for (m of imp_sorted) {
            if (has_revert_layer && !wcrEql(m.layer, cur_imp_layer)) {
                cur_imp_layer = m.layer;
                JS_FreeValue(wctx.ctx, prev_imp_snap);
                prev_imp_snap = wcrCloneMap(wctx, computed_map);
            }
            const prev_rule_snap = if (has_revert_rule) wcrCloneMap(wctx, computed_map) else jsNull();
            defer JS_FreeValue(wctx.ctx, prev_rule_snap);
            wcrParseDeclarationsBlockInto(wctx, element, m.decl, computed_map, "important", prev_imp_snap, prev_rule_snap);
        }
    }
}

// =========================================================================
// 8. QuickJS Bridge Exports
// =========================================================================

fn wcrJsArgToStr(wctx: WcrCtx, v: JSValue): []const u8 {
    return wcrJsToStr(wctx.ctx, wctx.alloc, v);
}

@c fn qjs_win_splitCssDeclarations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const arr = JS_NewArray(ctx);
    if (argc < 1) return arr;
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);
    const wctx = WcrCtx{ ctx: ctx, global_obj: g_obj, alloc: alloc };
    const block = wcrJsArgToStr(wctx, unsafe { argv[0] });
    const parts = wcrSplitCssDeclarations(alloc, block);
    let idx: u32 = 0;
    for (p of parts.items) {
        * = JS_SetPropertyUint32(ctx, arr, idx, jsNewString(ctx, p));
        idx += 1;
    }
    return arr;
}

@c fn qjs_win_parseDeclarationsBlockInto(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);
    const wctx = WcrCtx{ ctx: ctx, global_obj: g_obj, alloc: alloc };

    const element = unsafe { argv[0] };
    const decl_block = wcrJsArgToStr(wctx, unsafe { argv[1] });
    const computed_map = unsafe { argv[2] };
    const imp_filter = if (argc >= 4) wcrJsArgToStr(wctx, unsafe { argv[3] }) else "";
    const prev_layer_snap = if (argc >= 5) unsafe { argv[4] } else jsNull();
    const prev_rule_snap = if (argc >= 6) unsafe { argv[5] } else jsNull();

    wcrParseDeclarationsBlockInto(wctx, element, decl_block, computed_map, imp_filter, prev_layer_snap, prev_rule_snap);
    return jsUndefined();
}

@c fn qjs_win_matchesSelector(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsBool(false);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);
    const wctx = WcrCtx{ ctx: ctx, global_obj: g_obj, alloc: alloc };

    const element = unsafe { argv[0] };
    const sel_str = wcrJsArgToStr(wctx, unsafe { argv[1] });
    const norm_pseudo = if (argc >= 3) wcrJsArgToStr(wctx, unsafe { argv[2] }) else "";
    const scope_el = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    const ns_map = if (argc >= 5) unsafe { argv[4] } else jsUndefined();

    return jsBool(wcrMatchesSelector(wctx, element, sel_str, norm_pseudo, scope_el, ns_map));
}

@c fn qjs_win_calcMatchedSelectorSpecificity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsInt(0);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);
    const wctx = WcrCtx{ ctx: ctx, global_obj: g_obj, alloc: alloc };

    const element = unsafe { argv[0] };
    const sel_str = wcrJsArgToStr(wctx, unsafe { argv[1] });
    const norm_pseudo = if (argc >= 3) wcrJsArgToStr(wctx, unsafe { argv[2] }) else "";

    return jsInt(wcrCalcMatchedSelectorSpecificity(wctx, element, sel_str, norm_pseudo));
}

@c fn qjs_win_parseCssRulesInto(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);
    const wctx = WcrCtx{ ctx: ctx, global_obj: g_obj, alloc: alloc };

    const element = unsafe { argv[0] };
    const css_text_or_list = unsafe { argv[1] };
    const computed_map = unsafe { argv[2] };
    const norm_pseudo = if (argc >= 4) wcrJsArgToStr(wctx, unsafe { argv[3] }) else "";
    const mode = if (argc >= 5) wcrJsArgToStr(wctx, unsafe { argv[4] }) else "";

    wcrParseCssRulesInto(wctx, element, css_text_or_list, computed_map, norm_pseudo, mode);
    return jsUndefined();
}

@c fn qjs_win_getDefaultDisplayForElement(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "inline");
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);
    const wctx = WcrCtx{ ctx: ctx, global_obj: g_obj, alloc: alloc };

    const res = wcrGetDefaultDisplayForElement(wctx, unsafe { argv[0] });
    return jsNewString(ctx, res);
}

@c fn qjs_win_isInheritedCssProp(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop = wcrJsToStr(ctx, alloc, unsafe { argv[0] });
    return jsBool(wcrIsInheritedCssProp(prop));
}

pub fn registerWindowCssRules(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_win_splitCssDeclarations", qjs_win_splitCssDeclarations, 1);
    defineMethod(ctx, global, "__capsurf_win_parseDeclarationsBlockInto", qjs_win_parseDeclarationsBlockInto, 6);
    defineMethod(ctx, global, "__capsurf_win_matchesSelector", qjs_win_matchesSelector, 5);
    defineMethod(ctx, global, "__capsurf_win_calcMatchedSelectorSpecificity", qjs_win_calcMatchedSelectorSpecificity, 3);
    defineMethod(ctx, global, "__capsurf_win_parseCssRulesInto", qjs_win_parseCssRulesInto, 5);
    defineMethod(ctx, global, "__capsurf_win_getDefaultDisplayForElement", qjs_win_getDefaultDisplayForElement, 1);
    defineMethod(ctx, global, "__capsurf_win_isInheritedCssProp", qjs_win_isInheritedCssProp, 1);
}
