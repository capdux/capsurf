// src/js/impl/cssom_cascade_impl.cp
// Pure CP CSS cascade & var()/env() variable resolution engine.
// Sunk from src/js/shim/cssom.js:
// calcSingleSelectorSpecificity, calcMatchingSpecificity, parseDeclsIntoMap,
// collectDocCascadeData, getElementInlineDecl, findWinningDecl,
// resolvePropCascade, substituteVarsWithCascade, resolveCssVars, resolveWithCascadeIfNeeded.

import { OwnedBytes, ManagedVec, ManagedStringMap, ManagedAutoMap } from "cap:col";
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
    JS_CallConstructor,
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
    jsFloat,
    jsIsException,
    jsNewString,
    defineMethod,
} from "../qjs_engine.cp";
import { parseAttrExpr, evaluateCssAttr } from "../../css/attr_evaluator.cp";

// =========================================================================
// 1. Basic ASCII & String Helpers
// =========================================================================

fn ccIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn ccTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn ccIsAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn ccIsDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn ccIsIdentChar(c: u8): bool {
    return ccIsAlpha(c) || ccIsDigit(c) || c == '_' || c == '-';
}

fn ccToLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn ccToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, s.len) } catch return s; // arena-scoped
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = ccToLowerAscii(s[i]);
    }
    return out;
}

fn ccStartsWith(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.mem.eql(u8, s[0..prefix.len], prefix);
}

fn ccStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.ascii.eqlIgnoreCase(s[0..prefix.len], prefix);
}

fn ccEndsWith(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.mem.eql(u8, s[s.len - suffix.len ..], suffix);
}

fn ccEndsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.ascii.eqlIgnoreCase(s[s.len - suffix.len ..], suffix);
}

fn ccContainsByte(s: []const u8, b: u8): bool {
    return std.mem.indexOfScalar(u8, s, b) != null;
}

fn ccContainsIgnoreCase(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + needle.len], needle)) return true;
    }
    return false;
}

fn ccContainsIgnoreCaseWord(hay: []const u8, word: []const u8): bool {
    if (word.len == 0 || hay.len < word.len) return false;
    let i: usize = 0;
    while (i + word.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + word.len], word)) {
            const left_ok = i == 0 || !ccIsIdentChar(hay[i - 1]);
            const right_ok = i + word.len == hay.len || !ccIsIdentChar(hay[i + word.len]);
            if (left_ok && right_ok) return true;
        }
    }
    return false;
}

fn ccJoin2(alloc: std.mem.Allocator, a: []const u8, b: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, a.len + b.len) } catch return ""; // arena-scoped
    if (a.len > 0) @memcpy(out[0..a.len], a);
    if (b.len > 0) @memcpy(out[a.len .. a.len + b.len], b);
    return out;
}

fn ccJoin3(alloc: std.mem.Allocator, a: []const u8, b: []const u8, c: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, a.len + b.len + c.len) } catch return ""; // arena-scoped
    let pos: usize = 0;
    if (a.len > 0) {
        @memcpy(out[pos .. pos + a.len], a);
        pos += a.len;
    }
    if (b.len > 0) {
        @memcpy(out[pos .. pos + b.len], b);
        pos += b.len;
    }
    if (c.len > 0) {
        @memcpy(out[pos .. pos + c.len], c);
    }
    return out;
}

// =========================================================================
// 2. QuickJS Helpers
// =========================================================================

fn qjsIsNullOrUndef(v: JSValue): bool {
    return v.tag == JS_TAG_NULL || v.tag == JS_TAG_UNDEFINED;
}

fn qjsIsValidObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn qjsClearException(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn qjsToAllocStr(ctx: *JSContext, alloc: std.mem.Allocator, v: JSValue): ([]const u8)? {
    if (qjsIsNullOrUndef(v)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) {
        qjsClearException(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, s) } catch null; // arena-scoped
}

fn ccGetInlineStyleText(ctx: *JSContext, alloc: std.mem.Allocator, el: JSValue): []const u8 {
    if (qjsIsValidObj(el)) {
        if (cs := qjsGetStrProp(ctx, alloc, el, "_styleCascadeText")) {
            if (cs.len > 0) return cs;
        }
    }
    const j_style_attr = jsNewString(ctx, "style");
    const attr_js = qjsCallMethod1(ctx, el, "getAttribute", j_style_attr);
    JS_FreeValue(ctx, j_style_attr);
    defer JS_FreeValue(ctx, attr_js);
    return qjsToAllocStr(ctx, alloc, attr_js) ?? "";
}

fn qjsGetStrProp(ctx: *JSContext, alloc: std.mem.Allocator, obj: JSValue, name: [*c]const u8): ([]const u8)? {
    if (!qjsIsValidObj(obj)) return null;
    const val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (jsIsException(val)) {
        qjsClearException(ctx);
        return null;
    }
    return qjsToAllocStr(ctx, alloc, val);
}

fn qjsGetIntProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: i32): i32 {
    if (!qjsIsValidObj(obj)) return fallback;
    const val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (jsIsException(val) || qjsIsNullOrUndef(val)) {
        if (jsIsException(val)) qjsClearException(ctx);
        return fallback;
    }
    let res: i32 = fallback;
    if (JS_ToInt32(ctx, &res, val) != 0) {
        qjsClearException(ctx);
        return fallback;
    }
    return res;
}

fn qjsGetFloatProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: f64): f64 {
    if (!qjsIsValidObj(obj)) return fallback;
    const val = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (jsIsException(val) || qjsIsNullOrUndef(val)) {
        if (jsIsException(val)) qjsClearException(ctx);
        return fallback;
    }
    let res: f64 = fallback;
    if (JS_ToFloat64(ctx, &res, val) != 0) {
        qjsClearException(ctx);
        return fallback;
    }
    return res;
}

fn qjsCallMethod1(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8, arg0: JSValue): JSValue {
    if (!qjsIsValidObj(obj)) return jsUndefined();
    const fn_val = JS_GetPropertyStr(ctx, obj, method_name);
    if (jsIsException(fn_val)) {
        qjsClearException(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [arg0];
    const res = JS_Call(ctx, fn_val, obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        qjsClearException(ctx);
        return jsUndefined();
    }
    return res;
}

fn qjsCallMethod0(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8): JSValue {
    if (!qjsIsValidObj(obj)) return jsUndefined();
    const fn_val = JS_GetPropertyStr(ctx, obj, method_name);
    if (jsIsException(fn_val)) {
        qjsClearException(ctx);
        return jsUndefined();
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let dummy: [1]JSValue = [jsUndefined()];
    const res = JS_Call(ctx, fn_val, obj, 0, unsafe { @ptrCast(&dummy[0]) });
    if (jsIsException(res)) {
        qjsClearException(ctx);
        return jsUndefined();
    }
    return res;
}

fn qjsCallGlobalBool1(ctx: *JSContext, global_obj: JSValue, fn_name: [*c]const u8, a0: JSValue): bool {
    const fn_val = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, fn_val);
    if (jsIsException(fn_val)) {
        qjsClearException(ctx);
        return false;
    }
    if (!JS_IsFunction(ctx, fn_val)) return false;
    let args: [1]JSValue = [a0];
    const res = JS_Call(ctx, fn_val, global_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        qjsClearException(ctx);
        return false;
    }
    return JS_ToBool(ctx, res) > 0;
}

fn qjsCallGlobalBoolStr2(ctx: *JSContext, global_obj: JSValue, fn_name: [*c]const u8, s0: []const u8, s1: []const u8): bool {
    const fn_val = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, fn_val);
    if (jsIsException(fn_val)) {
        qjsClearException(ctx);
        return false;
    }
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const j0 = jsNewString(ctx, s0);
    const j1 = jsNewString(ctx, s1);
    defer JS_FreeValue(ctx, j0);
    defer JS_FreeValue(ctx, j1);
    let args: [2]JSValue = [j0, j1];
    const res = JS_Call(ctx, fn_val, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        qjsClearException(ctx);
        return false;
    }
    return JS_ToBool(ctx, res) > 0;
}

fn qjsCallGlobalStr2(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, fn_name: [*c]const u8, s0: []const u8, s1: []const u8): ([]const u8)? {
    const fn_val = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, fn_val);
    if (jsIsException(fn_val)) {
        qjsClearException(ctx);
        return null;
    }
    if (!JS_IsFunction(ctx, fn_val)) return null;
    const j0 = jsNewString(ctx, s0);
    const j1 = jsNewString(ctx, s1);
    defer JS_FreeValue(ctx, j0);
    defer JS_FreeValue(ctx, j1);
    let args: [2]JSValue = [j0, j1];
    const res = JS_Call(ctx, fn_val, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        qjsClearException(ctx);
        return null;
    }
    return qjsToAllocStr(ctx, alloc, res);
}

// =========================================================================
// 3. Static CSS Cascade Tables
// =========================================================================

fn isWideKw(low: []const u8): bool {
    return std.mem.eql(u8, low, "initial") ||
        std.mem.eql(u8, low, "inherit") ||
        std.mem.eql(u8, low, "unset") ||
        std.mem.eql(u8, low, "revert") ||
        std.mem.eql(u8, low, "revert-layer") ||
        std.mem.eql(u8, low, "revert-rule");
}

const INHERITED_STD_PROPS: [43][]const u8 = [
    "color", "direction", "font-family", "font-size", "font-style", "font-variant", "font-weight",
    "letter-spacing", "line-height", "text-align", "text-indent", "text-transform", "visibility",
    "white-space", "word-spacing", "border-spacing", "border-collapse", "caption-side", "cursor",
    "empty-cells", "list-style", "list-style-image", "list-style-position", "list-style-type",
    "orphans", "quotes", "widows", "text-size-adjust", "dynamic-range-limit",
    "font-size-adjust", "font-synthesis", "font-synthesis-weight", "font-synthesis-style",
    "font-synthesis-small-caps", "font-synthesis-position",
    "font-variant-alternates", "font-variant-caps", "font-variant-east-asian",
    "font-variant-ligatures", "font-variant-numeric",
    "math-depth", "math-style", "interpolate-size",
];

fn isInheritedStdProp(prop: []const u8): bool {
    for (p of INHERITED_STD_PROPS) {
        if (std.mem.eql(u8, prop, p)) return true;
    }
    return false;
}

struct StdInitialPair {
    prop: []const u8;
    val: []const u8;
}

const STD_INITIAL_VALUES: [50]StdInitialPair = [
    StdInitialPair{ prop: "display", val: "inline" },
    StdInitialPair{ prop: "font-weight", val: "400" },
    StdInitialPair{ prop: "text-size-adjust", val: "auto" },
    StdInitialPair{ prop: "dynamic-range-limit", val: "no-limit" },
    StdInitialPair{ prop: "interpolate-size", val: "numeric-only" },
    StdInitialPair{ prop: "math-depth", val: "0" },
    StdInitialPair{ prop: "math-style", val: "normal" },
    StdInitialPair{ prop: "border-spacing", val: "0px" },
    StdInitialPair{ prop: "text-indent", val: "0px" },
    StdInitialPair{ prop: "margin", val: "0px" },
    StdInitialPair{ prop: "margin-top", val: "0px" },
    StdInitialPair{ prop: "margin-right", val: "0px" },
    StdInitialPair{ prop: "margin-bottom", val: "0px" },
    StdInitialPair{ prop: "margin-left", val: "0px" },
    StdInitialPair{ prop: "padding", val: "0px" },
    StdInitialPair{ prop: "padding-top", val: "0px" },
    StdInitialPair{ prop: "padding-right", val: "0px" },
    StdInitialPair{ prop: "padding-bottom", val: "0px" },
    StdInitialPair{ prop: "padding-left", val: "0px" },
    StdInitialPair{ prop: "background-color", val: "rgba(0, 0, 0, 0)" },
    StdInitialPair{ prop: "background-image", val: "none" },
    StdInitialPair{ prop: "background-position", val: "0% 0%" },
    StdInitialPair{ prop: "background-size", val: "auto" },
    StdInitialPair{ prop: "background-repeat", val: "repeat" },
    StdInitialPair{ prop: "background-attachment", val: "scroll" },
    StdInitialPair{ prop: "background-origin", val: "padding-box" },
    StdInitialPair{ prop: "background-clip", val: "border-box" },
    StdInitialPair{ prop: "color", val: "rgb(0, 0, 0)" },
    StdInitialPair{ prop: "white-space", val: "normal" },
    StdInitialPair{ prop: "transition-duration", val: "0s" },
    StdInitialPair{ prop: "transition-delay", val: "0s" },
    StdInitialPair{ prop: "interest-delay-start", val: "normal" },
    StdInitialPair{ prop: "interest-delay-end", val: "normal" },
    StdInitialPair{ prop: "animation-composition", val: "replace" },
    StdInitialPair{ prop: "animation-timeline", val: "auto" },
    StdInitialPair{ prop: "transition-property", val: "all" },
    StdInitialPair{ prop: "transition-timing-function", val: "ease" },
    StdInitialPair{ prop: "border-top-width", val: "0px" },
    StdInitialPair{ prop: "border-right-width", val: "0px" },
    StdInitialPair{ prop: "border-bottom-width", val: "0px" },
    StdInitialPair{ prop: "border-left-width", val: "0px" },
    StdInitialPair{ prop: "border-top-style", val: "none" },
    StdInitialPair{ prop: "border-right-style", val: "none" },
    StdInitialPair{ prop: "border-bottom-style", val: "none" },
    StdInitialPair{ prop: "border-left-style", val: "none" },
    StdInitialPair{ prop: "border-top-color", val: "currentcolor" },
    StdInitialPair{ prop: "border-right-color", val: "currentcolor" },
    StdInitialPair{ prop: "border-bottom-color", val: "currentcolor" },
    StdInitialPair{ prop: "border-left-color", val: "currentcolor" },
    StdInitialPair{ prop: "", val: "" },
];

fn getStdInitialValue(prop: []const u8): ([]const u8)? {
    for (entry of STD_INITIAL_VALUES) {
        if (entry.prop.len > 0 && std.mem.eql(u8, prop, entry.prop)) return entry.val;
    }
    return null;
}

const UA_BLOCK_TAGS: [35][]const u8 = [
    "ADDRESS", "ARTICLE", "ASIDE", "BLOCKQUOTE", "BODY", "DD", "DETAILS", "DIALOG",
    "DIV", "DL", "DT", "FIELDSET", "FIGCAPTION", "FIGURE", "FOOTER", "FORM",
    "H1", "H2", "H3", "H4", "H5", "H6", "HEADER", "HGROUP", "HR", "HTML",
    "LI", "MAIN", "NAV", "OL", "P", "PRE", "SEARCH", "SECTION", "UL",
];

fn isUaBlockTag(tag_upper: []const u8): bool {
    for (t of UA_BLOCK_TAGS) {
        if (std.mem.eql(u8, tag_upper, t)) return true;
    }
    return false;
}

fn isMultiColorProp(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "border-color") ||
        std.mem.eql(u8, prop, "border-block-color") ||
        std.mem.eql(u8, prop, "border-inline-color") ||
        std.mem.eql(u8, prop, "caret-color") ||
        std.mem.eql(u8, prop, "scrollbar-color");
}

fn isAdvColorPropName(prop: []const u8): bool {
    return std.mem.eql(u8, prop, "color") ||
        ccEndsWith(prop, "-color") ||
        std.mem.eql(u8, prop, "box-shadow") ||
        std.mem.eql(u8, prop, "text-shadow") ||
        std.mem.eql(u8, prop, "fill") ||
        std.mem.eql(u8, prop, "stroke") ||
        isMultiColorProp(prop);
}

struct SysColorPair {
    name: []const u8;
    light: []const u8;
    dark: []const u8;
}

const SYS_COLOR_TABLE: [42]SysColorPair = [
    SysColorPair{ name: "activetext", light: "rgb(255, 0, 0)", dark: "rgb(255, 158, 158)" },
    SysColorPair{ name: "buttonborder", light: "rgb(118, 118, 118)", dark: "rgb(133, 133, 133)" },
    SysColorPair{ name: "buttonface", light: "rgb(240, 240, 240)", dark: "rgb(59, 59, 59)" },
    SysColorPair{ name: "buttontext", light: "rgb(0, 0, 0)", dark: "rgb(255, 255, 255)" },
    SysColorPair{ name: "canvas", light: "rgb(255, 255, 255)", dark: "rgb(18, 18, 18)" },
    SysColorPair{ name: "canvastext", light: "rgb(0, 0, 0)", dark: "rgb(255, 255, 255)" },
    SysColorPair{ name: "field", light: "rgb(255, 255, 255)", dark: "rgb(59, 59, 59)" },
    SysColorPair{ name: "fieldtext", light: "rgb(0, 0, 0)", dark: "rgb(255, 255, 255)" },
    SysColorPair{ name: "graytext", light: "rgb(109, 109, 109)", dark: "rgb(166, 166, 166)" },
    SysColorPair{ name: "highlight", light: "rgb(0, 120, 215)", dark: "rgb(26, 115, 232)" },
    SysColorPair{ name: "highlighttext", light: "rgb(255, 255, 255)", dark: "rgb(255, 255, 255)" },
    SysColorPair{ name: "linktext", light: "rgb(0, 0, 238)", dark: "rgb(158, 158, 255)" },
    SysColorPair{ name: "mark", light: "rgb(255, 255, 0)", dark: "rgb(255, 255, 0)" },
    SysColorPair{ name: "marktext", light: "rgb(0, 0, 0)", dark: "rgb(0, 0, 0)" },
    SysColorPair{ name: "selecteditem", light: "rgb(0, 120, 215)", dark: "rgb(26, 115, 232)" },
    SysColorPair{ name: "selecteditemtext", light: "rgb(255, 255, 255)", dark: "rgb(255, 255, 255)" },
    SysColorPair{ name: "visitedtext", light: "rgb(85, 26, 139)", dark: "rgb(208, 173, 240)" },
    SysColorPair{ name: "accentcolor", light: "rgb(0, 120, 215)", dark: "rgb(26, 115, 232)" },
    SysColorPair{ name: "accentcolortext", light: "rgb(255, 255, 255)", dark: "rgb(255, 255, 255)" },
    SysColorPair{ name: "activeborder", light: "rgb(180, 180, 180)", dark: "rgb(80, 80, 80)" },
    SysColorPair{ name: "activecaption", light: "rgb(153, 180, 209)", dark: "rgb(40, 50, 60)" },
    SysColorPair{ name: "appworkspace", light: "rgb(171, 171, 171)", dark: "rgb(40, 40, 40)" },
    SysColorPair{ name: "background", light: "rgb(0, 0, 0)", dark: "rgb(0, 0, 0)" },
    SysColorPair{ name: "buttonhighlight", light: "rgb(255, 255, 255)", dark: "rgb(100, 100, 100)" },
    SysColorPair{ name: "buttonshadow", light: "rgb(160, 160, 160)", dark: "rgb(30, 30, 30)" },
    SysColorPair{ name: "captiontext", light: "rgb(0, 0, 0)", dark: "rgb(255, 255, 255)" },
    SysColorPair{ name: "inactiveborder", light: "rgb(244, 247, 252)", dark: "rgb(50, 50, 50)" },
    SysColorPair{ name: "inactivecaption", light: "rgb(191, 205, 219)", dark: "rgb(60, 60, 60)" },
    SysColorPair{ name: "inactivecaptiontext", light: "rgb(0, 0, 0)", dark: "rgb(200, 200, 200)" },
    SysColorPair{ name: "infobackground", light: "rgb(255, 255, 225)", dark: "rgb(50, 50, 40)" },
    SysColorPair{ name: "infotext", light: "rgb(0, 0, 0)", dark: "rgb(255, 255, 255)" },
    SysColorPair{ name: "menu", light: "rgb(240, 240, 240)", dark: "rgb(30, 30, 30)" },
    SysColorPair{ name: "menutext", light: "rgb(0, 0, 0)", dark: "rgb(255, 255, 255)" },
    SysColorPair{ name: "scrollbar", light: "rgb(200, 200, 200)", dark: "rgb(60, 60, 60)" },
    SysColorPair{ name: "threeddarkshadow", light: "rgb(105, 105, 105)", dark: "rgb(20, 20, 20)" },
    SysColorPair{ name: "threedface", light: "rgb(240, 240, 240)", dark: "rgb(59, 59, 59)" },
    SysColorPair{ name: "threedhighlight", light: "rgb(255, 255, 255)", dark: "rgb(100, 100, 100)" },
    SysColorPair{ name: "threedlightshadow", light: "rgb(227, 227, 227)", dark: "rgb(80, 80, 80)" },
    SysColorPair{ name: "threedshadow", light: "rgb(160, 160, 160)", dark: "rgb(30, 30, 30)" },
    SysColorPair{ name: "window", light: "rgb(255, 255, 255)", dark: "rgb(18, 18, 18)" },
    SysColorPair{ name: "windowframe", light: "rgb(100, 100, 100)", dark: "rgb(80, 80, 80)" },
    SysColorPair{ name: "windowtext", light: "rgb(0, 0, 0)", dark: "rgb(255, 255, 255)" },
];

fn lookupSysColor(word: []const u8, is_dark: bool): ([]const u8)? {
    for (entry of SYS_COLOR_TABLE) {
        if (std.ascii.eqlIgnoreCase(word, entry.name)) {
            return if (is_dark) entry.dark else entry.light;
        }
    }
    return null;
}

fn hasAnySysColorWord(s: []const u8): bool {
    let i: usize = 0;
    while (i < s.len) {
        if (ccIsAlpha(s[i])) {
            const start = i;
            while (i < s.len && ccIsIdentChar(s[i])) : (i += 1) {}
            const left_ok = start == 0 || !ccIsIdentChar(s[start - 1]);
            if (left_ok && lookupSysColor(s[start..i], false) != null) return true;
        } else {
            i += 1;
        }
    }
    return false;
}

fn getShorthandsForLonghand(prop: []const u8, out_buf: *[6][]const u8): usize {
    let n: usize = 0;
    if (std.mem.eql(u8, prop, "border-top-left-radius")) {
        out_buf[0] = "border-radius"; out_buf[1] = "border-top-radius"; out_buf[2] = "border-left-radius";
        out_buf[3] = "border-block-start-radius"; out_buf[4] = "border-inline-start-radius";
        return 5;
    }
    if (std.mem.eql(u8, prop, "border-top-right-radius")) {
        out_buf[0] = "border-radius"; out_buf[1] = "border-top-radius"; out_buf[2] = "border-right-radius";
        out_buf[3] = "border-block-start-radius"; out_buf[4] = "border-inline-end-radius";
        return 5;
    }
    if (std.mem.eql(u8, prop, "border-bottom-right-radius")) {
        out_buf[0] = "border-radius"; out_buf[1] = "border-bottom-radius"; out_buf[2] = "border-right-radius";
        out_buf[3] = "border-block-end-radius"; out_buf[4] = "border-inline-end-radius";
        return 5;
    }
    if (std.mem.eql(u8, prop, "border-bottom-left-radius")) {
        out_buf[0] = "border-radius"; out_buf[1] = "border-bottom-radius"; out_buf[2] = "border-left-radius";
        out_buf[3] = "border-block-end-radius"; out_buf[4] = "border-inline-start-radius";
        return 5;
    }
    if (std.mem.eql(u8, prop, "border-top-color")) {
        out_buf[0] = "border-color"; out_buf[1] = "border"; out_buf[2] = "border-top";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-right-color")) {
        out_buf[0] = "border-color"; out_buf[1] = "border"; out_buf[2] = "border-right";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-bottom-color")) {
        out_buf[0] = "border-color"; out_buf[1] = "border"; out_buf[2] = "border-bottom";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-left-color")) {
        out_buf[0] = "border-color"; out_buf[1] = "border"; out_buf[2] = "border-left";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-top-style")) {
        out_buf[0] = "border-style"; out_buf[1] = "border"; out_buf[2] = "border-top";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-right-style")) {
        out_buf[0] = "border-style"; out_buf[1] = "border"; out_buf[2] = "border-right";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-bottom-style")) {
        out_buf[0] = "border-style"; out_buf[1] = "border"; out_buf[2] = "border-bottom";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-left-style")) {
        out_buf[0] = "border-style"; out_buf[1] = "border"; out_buf[2] = "border-left";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-top-width")) {
        out_buf[0] = "border-width"; out_buf[1] = "border"; out_buf[2] = "border-top";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-right-width")) {
        out_buf[0] = "border-width"; out_buf[1] = "border"; out_buf[2] = "border-right";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-bottom-width")) {
        out_buf[0] = "border-width"; out_buf[1] = "border"; out_buf[2] = "border-bottom";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-left-width")) {
        out_buf[0] = "border-width"; out_buf[1] = "border"; out_buf[2] = "border-left";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-image-source") || std.mem.eql(u8, prop, "border-image-slice") ||
        std.mem.eql(u8, prop, "border-image-width") || std.mem.eql(u8, prop, "border-image-outset") ||
        std.mem.eql(u8, prop, "border-image-repeat")) {
        out_buf[0] = "border"; out_buf[1] = "border-image";
        return 2;
    }
    if (std.mem.eql(u8, prop, "offset-position") || std.mem.eql(u8, prop, "offset-path") ||
        std.mem.eql(u8, prop, "offset-distance") || std.mem.eql(u8, prop, "offset-rotate") ||
        std.mem.eql(u8, prop, "offset-anchor")) {
        out_buf[0] = "offset";
        return 1;
    }
    if (std.mem.eql(u8, prop, "position-try-order") || std.mem.eql(u8, prop, "position-try-fallbacks")) {
        out_buf[0] = "position-try";
        return 1;
    }
    if (std.mem.eql(u8, prop, "text-decoration-line") || std.mem.eql(u8, prop, "text-decoration-style") ||
        std.mem.eql(u8, prop, "text-decoration-thickness") || std.mem.eql(u8, prop, "text-decoration-color")) {
        out_buf[0] = "text-decoration";
        return 1;
    }
    if (std.mem.eql(u8, prop, "list-style-position") || std.mem.eql(u8, prop, "list-style-image") ||
        std.mem.eql(u8, prop, "list-style-type")) {
        out_buf[0] = "list-style";
        return 1;
    }
    if (std.mem.eql(u8, prop, "align-content") || std.mem.eql(u8, prop, "justify-content")) {
        out_buf[0] = "place-content";
        return 1;
    }
    if (std.mem.eql(u8, prop, "align-items") || std.mem.eql(u8, prop, "justify-items")) {
        out_buf[0] = "place-items";
        return 1;
    }
    if (std.mem.eql(u8, prop, "align-self") || std.mem.eql(u8, prop, "justify-self")) {
        out_buf[0] = "place-self";
        return 1;
    }
    if (std.mem.eql(u8, prop, "flex-direction") || std.mem.eql(u8, prop, "flex-wrap")) {
        out_buf[0] = "flex-flow";
        return 1;
    }
    if (std.mem.eql(u8, prop, "flex-grow") || std.mem.eql(u8, prop, "flex-shrink") || std.mem.eql(u8, prop, "flex-basis")) {
        out_buf[0] = "flex";
        return 1;
    }
    if (std.mem.eql(u8, prop, "text-emphasis-style") || std.mem.eql(u8, prop, "text-emphasis-color")) {
        out_buf[0] = "text-emphasis";
        return 1;
    }
    if (std.mem.eql(u8, prop, "text-wrap-mode")) {
        out_buf[0] = "text-wrap"; out_buf[1] = "white-space";
        return 2;
    }
    if (std.mem.eql(u8, prop, "text-wrap-style")) {
        out_buf[0] = "text-wrap";
        return 1;
    }
    if (std.mem.eql(u8, prop, "white-space-collapse")) {
        out_buf[0] = "white-space";
        return 1;
    }
    if (std.mem.eql(u8, prop, "text-spacing-trim") || std.mem.eql(u8, prop, "text-autospace")) {
        out_buf[0] = "text-spacing";
        return 1;
    }
    if (std.mem.eql(u8, prop, "animation-range-start") || std.mem.eql(u8, prop, "animation-range-end")) {
        out_buf[0] = "animation"; out_buf[1] = "animation-range";
        return 2;
    }
    if (ccStartsWith(prop, "animation-") && !std.mem.eql(u8, prop, "animation-range")) {
        out_buf[0] = "animation";
        return 1;
    }
    if (std.mem.eql(u8, prop, "transition-property") || std.mem.eql(u8, prop, "transition-duration") ||
        std.mem.eql(u8, prop, "transition-timing-function") || std.mem.eql(u8, prop, "transition-delay") ||
        std.mem.eql(u8, prop, "transition-behavior")) {
        out_buf[0] = "transition";
        return 1;
    }
    if (std.mem.eql(u8, prop, "outline-color") || std.mem.eql(u8, prop, "outline-style") || std.mem.eql(u8, prop, "outline-width")) {
        out_buf[0] = "outline";
        return 1;
    }
    if (std.mem.eql(u8, prop, "column-rule-width") || std.mem.eql(u8, prop, "column-rule-style") || std.mem.eql(u8, prop, "column-rule-color")) {
        out_buf[0] = "column-rule";
        return 1;
    }
    if (std.mem.eql(u8, prop, "row-rule-width") || std.mem.eql(u8, prop, "row-rule-style") || std.mem.eql(u8, prop, "row-rule-color")) {
        out_buf[0] = "row-rule";
        return 1;
    }
    if (std.mem.eql(u8, prop, "rule-width") || std.mem.eql(u8, prop, "rule-style") || std.mem.eql(u8, prop, "rule-color")) {
        out_buf[0] = "rule";
        return 1;
    }
    if (std.mem.eql(u8, prop, "column-width") || std.mem.eql(u8, prop, "column-count") ||
        std.mem.eql(u8, prop, "column-height") || std.mem.eql(u8, prop, "column-wrap")) {
        out_buf[0] = "columns";
        return 1;
    }
    if (std.mem.eql(u8, prop, "overflow-x") || std.mem.eql(u8, prop, "overflow-y")) {
        out_buf[0] = "overflow";
        return 1;
    }
    if (std.mem.eql(u8, prop, "row-gap") || std.mem.eql(u8, prop, "column-gap")) {
        out_buf[0] = "gap"; out_buf[1] = "grid-gap";
        return 2;
    }
    if (std.mem.eql(u8, prop, "contain-intrinsic-width") || std.mem.eql(u8, prop, "contain-intrinsic-height")) {
        out_buf[0] = "contain-intrinsic-size";
        return 1;
    }
    if (std.mem.eql(u8, prop, "container-name") || std.mem.eql(u8, prop, "container-type")) {
        out_buf[0] = "container";
        return 1;
    }
    if (std.mem.eql(u8, prop, "scroll-margin-top") || std.mem.eql(u8, prop, "scroll-margin-right") ||
        std.mem.eql(u8, prop, "scroll-margin-bottom") || std.mem.eql(u8, prop, "scroll-margin-left")) {
        out_buf[0] = "scroll-margin";
        return 1;
    }
    if (std.mem.eql(u8, prop, "scroll-margin-block-start") || std.mem.eql(u8, prop, "scroll-margin-block-end")) {
        out_buf[0] = "scroll-margin-block";
        return 1;
    }
    if (std.mem.eql(u8, prop, "scroll-margin-inline-start") || std.mem.eql(u8, prop, "scroll-margin-inline-end")) {
        out_buf[0] = "scroll-margin-inline";
        return 1;
    }
    if (std.mem.eql(u8, prop, "scroll-padding-top") || std.mem.eql(u8, prop, "scroll-padding-right") ||
        std.mem.eql(u8, prop, "scroll-padding-bottom") || std.mem.eql(u8, prop, "scroll-padding-left")) {
        out_buf[0] = "scroll-padding";
        return 1;
    }
    if (std.mem.eql(u8, prop, "scroll-padding-block-start") || std.mem.eql(u8, prop, "scroll-padding-block-end")) {
        out_buf[0] = "scroll-padding-block";
        return 1;
    }
    if (std.mem.eql(u8, prop, "scroll-padding-inline-start") || std.mem.eql(u8, prop, "scroll-padding-inline-end")) {
        out_buf[0] = "scroll-padding-inline";
        return 1;
    }
    if (std.mem.eql(u8, prop, "top") || std.mem.eql(u8, prop, "right") ||
        std.mem.eql(u8, prop, "bottom") || std.mem.eql(u8, prop, "left")) {
        out_buf[0] = "inset";
        return 1;
    }
    if (std.mem.eql(u8, prop, "margin-top") || std.mem.eql(u8, prop, "margin-right") ||
        std.mem.eql(u8, prop, "margin-bottom") || std.mem.eql(u8, prop, "margin-left")) {
        out_buf[0] = "margin";
        return 1;
    }
    if (std.mem.eql(u8, prop, "padding-top") || std.mem.eql(u8, prop, "padding-right") ||
        std.mem.eql(u8, prop, "padding-bottom") || std.mem.eql(u8, prop, "padding-left")) {
        out_buf[0] = "padding";
        return 1;
    }
    if (std.mem.eql(u8, prop, "inset-block-start") || std.mem.eql(u8, prop, "inset-block-end")) {
        out_buf[0] = "inset-block";
        return 1;
    }
    if (std.mem.eql(u8, prop, "inset-inline-start") || std.mem.eql(u8, prop, "inset-inline-end")) {
        out_buf[0] = "inset-inline";
        return 1;
    }
    if (std.mem.eql(u8, prop, "margin-block-start") || std.mem.eql(u8, prop, "margin-block-end")) {
        out_buf[0] = "margin-block";
        return 1;
    }
    if (std.mem.eql(u8, prop, "margin-inline-start") || std.mem.eql(u8, prop, "margin-inline-end")) {
        out_buf[0] = "margin-inline";
        return 1;
    }
    if (std.mem.eql(u8, prop, "padding-block-start") || std.mem.eql(u8, prop, "padding-block-end")) {
        out_buf[0] = "padding-block";
        return 1;
    }
    if (std.mem.eql(u8, prop, "padding-inline-start") || std.mem.eql(u8, prop, "padding-inline-end")) {
        out_buf[0] = "padding-inline";
        return 1;
    }
    if (std.mem.eql(u8, prop, "border-block-start-width")) {
        out_buf[0] = "border-block-width"; out_buf[1] = "border-block-start"; out_buf[2] = "border-block";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-block-end-width")) {
        out_buf[0] = "border-block-width"; out_buf[1] = "border-block-end"; out_buf[2] = "border-block";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-block-start-style")) {
        out_buf[0] = "border-block-style"; out_buf[1] = "border-block-start"; out_buf[2] = "border-block";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-block-end-style")) {
        out_buf[0] = "border-block-style"; out_buf[1] = "border-block-end"; out_buf[2] = "border-block";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-block-start-color")) {
        out_buf[0] = "border-block-color"; out_buf[1] = "border-block-start"; out_buf[2] = "border-block";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-block-end-color")) {
        out_buf[0] = "border-block-color"; out_buf[1] = "border-block-end"; out_buf[2] = "border-block";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-inline-start-width")) {
        out_buf[0] = "border-inline-width"; out_buf[1] = "border-inline-start"; out_buf[2] = "border-inline";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-inline-end-width")) {
        out_buf[0] = "border-inline-width"; out_buf[1] = "border-inline-end"; out_buf[2] = "border-inline";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-inline-start-style")) {
        out_buf[0] = "border-inline-style"; out_buf[1] = "border-inline-start"; out_buf[2] = "border-inline";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-inline-end-style")) {
        out_buf[0] = "border-inline-style"; out_buf[1] = "border-inline-end"; out_buf[2] = "border-inline";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-inline-start-color")) {
        out_buf[0] = "border-inline-color"; out_buf[1] = "border-inline-start"; out_buf[2] = "border-inline";
        return 3;
    }
    if (std.mem.eql(u8, prop, "border-inline-end-color")) {
        out_buf[0] = "border-inline-color"; out_buf[1] = "border-inline-end"; out_buf[2] = "border-inline";
        return 3;
    }
    if (std.mem.eql(u8, prop, "grid-row-start") || std.mem.eql(u8, prop, "grid-row-end")) {
        out_buf[0] = "grid-row"; out_buf[1] = "grid-area";
        return 2;
    }
    if (std.mem.eql(u8, prop, "grid-column-start") || std.mem.eql(u8, prop, "grid-column-end")) {
        out_buf[0] = "grid-column"; out_buf[1] = "grid-area";
        return 2;
    }
    if (std.mem.eql(u8, prop, "grid-template-rows") || std.mem.eql(u8, prop, "grid-template-columns") ||
        std.mem.eql(u8, prop, "grid-template-areas")) {
        out_buf[0] = "grid-template"; out_buf[1] = "grid"; out_buf[2] = "grid-lanes";
        return 3;
    }
    if (std.mem.eql(u8, prop, "grid-lanes-direction")) {
        out_buf[0] = "grid-lanes";
        return 1;
    }
    if (std.mem.eql(u8, prop, "grid-auto-flow") || std.mem.eql(u8, prop, "grid-auto-rows") ||
        std.mem.eql(u8, prop, "grid-auto-columns")) {
        out_buf[0] = "grid";
        return 1;
    }
    if (std.mem.eql(u8, prop, "overscroll-behavior-x") || std.mem.eql(u8, prop, "overscroll-behavior-y")) {
        out_buf[0] = "overscroll-behavior";
        return 1;
    }
    if (std.mem.eql(u8, prop, "font-variant-ligatures") || std.mem.eql(u8, prop, "font-variant-alternates") ||
        std.mem.eql(u8, prop, "font-variant-numeric") || std.mem.eql(u8, prop, "font-variant-east-asian") ||
        std.mem.eql(u8, prop, "font-variant-position") || std.mem.eql(u8, prop, "font-variant-emoji")) {
        out_buf[0] = "font-variant";
        return 1;
    }
    if (std.mem.eql(u8, prop, "font-variant-caps")) {
        out_buf[0] = "font-variant"; out_buf[1] = "font";
        return 2;
    }
    if (std.mem.eql(u8, prop, "font-style") || std.mem.eql(u8, prop, "font-weight") ||
        std.mem.eql(u8, prop, "font-stretch") || std.mem.eql(u8, prop, "font-size") ||
        std.mem.eql(u8, prop, "line-height") || std.mem.eql(u8, prop, "font-family")) {
        out_buf[0] = "font";
        return 1;
    }
    if (std.mem.eql(u8, prop, "background-image") || std.mem.eql(u8, prop, "background-position") ||
        std.mem.eql(u8, prop, "background-size") || std.mem.eql(u8, prop, "background-repeat") ||
        std.mem.eql(u8, prop, "background-attachment") || std.mem.eql(u8, prop, "background-origin") ||
        std.mem.eql(u8, prop, "background-clip") || std.mem.eql(u8, prop, "background-color")) {
        out_buf[0] = "background";
        return 1;
    }
    if (ccStartsWith(prop, "mask-")) {
        if (std.mem.eql(u8, prop, "mask-image") || std.mem.eql(u8, prop, "mask-position") ||
            std.mem.eql(u8, prop, "mask-size") || std.mem.eql(u8, prop, "mask-repeat") ||
            std.mem.eql(u8, prop, "mask-origin") || std.mem.eql(u8, prop, "mask-clip") ||
            std.mem.eql(u8, prop, "mask-composite") || std.mem.eql(u8, prop, "mask-mode") ||
            std.mem.eql(u8, prop, "mask-border-source") || std.mem.eql(u8, prop, "mask-border-slice") ||
            std.mem.eql(u8, prop, "mask-border-width") || std.mem.eql(u8, prop, "mask-border-outset") ||
            std.mem.eql(u8, prop, "mask-border-repeat")) {
            out_buf[0] = "mask";
            return 1;
        }
    }
    * = n;
    return 0;
}

// =========================================================================
// 4. Data Structures for Cascade
// =========================================================================

struct Spec {
    ids: i32;
    cls: i32;
    typ: i32;
}

struct DeclEntry {
    value: []const u8;
    priority: []const u8;
    seq: i32;
}

struct NsMap {
    has_default: bool;
    default_ns: []const u8;
    prefixes: ManagedStringMap<[]const u8>;
    has_js_obj: bool;
    js_obj: JSValue;
    sheet_href: []const u8 = "";
}

struct CascadeRule {
    selector_text: []const u8;
    layer_order: f64;
    rule_order: i32;
    decls: ManagedStringMap<DeclEntry>;
    ns_map: *NsMap!;
}

struct RegPropInfo {
    name: []const u8;
    syntax: []const u8;
    has_initial: bool;
    initial_value: []const u8;
    inherits: bool;
    layer_order: f64 = 1.0e9;
}

struct CascadeData {
    rules: ManagedVec<CascadeRule>;
    reg_props: ManagedStringMap<RegPropInfo>;
    ns_maps: ManagedVec<*NsMap!>;
    has_namespace: bool;
}

struct WinDecl {
    value: []const u8;
    priority: []const u8;
    layer_order: f64;
    rule_order: i32;
    seq: i32;
    spec: Spec;
    from_shorthand: []const u8;
    sheet_href: []const u8 = "";
}

struct VarCall {
    is_env: bool;
    is_ident: bool;
    is_random_item: bool;
    start: usize;
    end: usize;
    name: []const u8;
    has_fb: bool;
    fb: []const u8;
}

struct CascadeCtx {
    ctx: *JSContext;
    global_obj: JSValue;
    alloc: std.mem.Allocator;
}

// =========================================================================
// 5. CSS Splitting & Specificity Helpers
// =========================================================================

fn ccSplitTopLevelComma(alloc: std.mem.Allocator, s: []const u8): ManagedVec<[]const u8> {
    let out = ManagedVec<[]const u8>.init(alloc);
    let p_depth: i32 = 0;
    let b_depth: i32 = 0;
    let quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\') {
                i += 1;
            } else if (ch == quote) {
                quote = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '(') {
            p_depth += 1;
        } else if (ch == ')') {
            if (p_depth > 0) p_depth -= 1;
        } else if (ch == '[') {
            b_depth += 1;
        } else if (ch == ']') {
            if (b_depth > 0) b_depth -= 1;
        } else if (ch == ',' && p_depth == 0 && b_depth == 0) {
            out.push(s[start..i]) catch {};
            start = i + 1;
        }
    }
    out.push(s[start..]) catch {};
    return out;
}

fn ccStripCssCommentsOutsideQuotes(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (std.mem.indexOf(u8, s, "/*") == null) return s;
    let out = OwnedBytes.init(alloc);
    let quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (quote != 0) {
            out.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                out.appendByte(s[i]) catch {};
            } else if (ch == quote) {
                quote = 0;
            }
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            out.appendByte(ch) catch {};
            i += 1;
            continue;
        }
        if (ch == '/' && i + 1 < s.len && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < s.len && !(s[i] == '*' && s[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < s.len) {
                i += 2;
            } else {
                i = s.len;
            }
            continue;
        }
        out.appendByte(ch) catch {};
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn ccSplitCssDeclarations(alloc: std.mem.Allocator, block: []const u8): ManagedVec<[]const u8> {
    let out = ManagedVec<[]const u8>.init(alloc);
    let depth: i32 = 0;
    let quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < block.len) : (i += 1) {
        const ch = block[i];
        if (quote != 0) {
            if (ch == '\\') {
                i += 1;
            } else if (ch == quote) {
                quote = 0;
            }
            continue;
        }
        if (ch == '/' && i + 1 < block.len && block[i + 1] == '*') {
            i += 2;
            while (i + 1 < block.len && !(block[i] == '*' && block[i + 1] == '/')) : (i += 1) {}
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
        } else if (ch == '(') {
            depth += 1;
        } else if (ch == ')') {
            if (depth > 0) depth -= 1;
        } else if (ch == ';' && depth == 0) {
            const sub = ccTrim(block[start..i]);
            if (sub.len > 0) out.push(sub) catch {};
            start = i + 1;
        }
    }
    if (start < block.len) {
        const tail = ccTrim(block[start..]);
        if (tail.len > 0) out.push(tail) catch {};
    }
    return out;
}

fn calcSingleSelectorSpecificity(alloc: std.mem.Allocator, sel: []const u8): Spec {
    let ids: i32 = 0;
    let cls: i32 = 0;
    let typ: i32 = 0;

    // 1. Strip :where(...) (non-nested parens, case-insensitive)
    let no_where = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < sel.len) {
        if (i + 7 <= sel.len && ccStartsWithIgnoreCase(sel[i..], ":where(")) {
            let j: usize = i + 7;
            let matched = false;
            while (j < sel.len) : (j += 1) {
                if (sel[j] == '(') break;
                if (sel[j] == ')') {
                    matched = true;
                    break;
                }
            }
            if (matched) {
                i = j + 1;
                continue;
            }
        }
        no_where.appendByte(sel[i]) catch {};
        i += 1;
    }

    // 2. Strip ::pseudo-element and count typ++
    let cleaned = OwnedBytes.init(alloc);
    let w = no_where.items;
    i = 0;
    while (i < w.len) {
        if (i + 2 < w.len && w[i] == ':' && w[i + 1] == ':' && ccIsIdentChar(w[i + 2])) {
            typ += 1;
            i += 2;
            while (i < w.len && ccIsIdentChar(w[i])) : (i += 1) {}
            continue;
        }
        cleaned.appendByte(w[i]) catch {};
        i += 1;
    }

    // 3. Scan cleaned selector
    const c_str = cleaned.items;
    i = 0;
    while (i < c_str.len) : (i += 1) {
        const c = c_str[i];
        if (c == '#') {
            ids += 1;
        } else if (c == '.' || c == '[') {
            cls += 1;
            if (c == '[') {
                if (end_pos := std.mem.indexOfScalarPos(u8, c_str, i, ']')) {
                    i = end_pos;
                }
            }
        } else if (c == ':' && (i + 1 >= c_str.len || c_str[i + 1] != ':')) {
            cls += 1;
        } else if (ccIsAlpha(c)) {
            const prev_ok = i == 0 || ccIsWs(c_str[i - 1]) ||
                c_str[i - 1] == '>' || c_str[i - 1] == '+' || c_str[i - 1] == '~' ||
                c_str[i - 1] == ',' || c_str[i - 1] == '(' || c_str[i - 1] == '|';
            if (prev_ok) {
                let j: usize = i;
                while (j < c_str.len && ccIsIdentChar(c_str[j])) : (j += 1) {}
                if (j >= c_str.len || c_str[j] != '|') {
                    typ += 1;
                }
                i = j - 1;
            }
        }
    }
    return Spec{ ids: ids, cls: cls, typ: typ };
}

fn specGreater(a: Spec, b: Spec): bool {
    if (a.ids != b.ids) return a.ids > b.ids;
    if (a.cls != b.cls) return a.cls > b.cls;
    return a.typ > b.typ;
}

fn nsMapToJs(cctx: CascadeCtx, ns: *NsMap!): JSValue {
    if (ns.has_js_obj) return ns.js_obj;
    const obj = JS_NewObject(cctx.ctx);
    if (ns.has_default) {
        * = JS_SetPropertyStr(cctx.ctx, obj, "defaultNs", jsNewString(cctx.ctx, ns.default_ns));
    } else {
        * = JS_SetPropertyStr(cctx.ctx, obj, "defaultNs", jsNull());
    }
    const map_ctor = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "Map");
    defer JS_FreeValue(cctx.ctx, map_ctor);
    // Construct new Map() via JS_Eval or global Map if needed; simpler: build array and call new Map
    let map_val = jsUndefined();
    if (ns.prefixes.count() > 0) {
        map_val = JS_Eval(cctx.ctx, "new Map()", 9, "<nsmap>", 0);
        if (jsIsException(map_val)) {
            qjsClearException(cctx.ctx);
            map_val = jsUndefined();
        } else {
            const set_fn = JS_GetPropertyStr(cctx.ctx, map_val, "set");
            defer JS_FreeValue(cctx.ctx, set_fn);
            if (JS_IsFunction(cctx.ctx, set_fn)) {
                let si: usize = 0;
                while (si < ns.prefixes.slotCount()) : (si += 1) {
                    if (!ns.prefixes.isOccupied(si)) continue;
                    const jk = jsNewString(cctx.ctx, ns.prefixes.keyAt(si));
                    const jv = jsNewString(cctx.ctx, ns.prefixes.valueAt(si));
                    let args: [2]JSValue = [jk, jv];
                    const r = JS_Call(cctx.ctx, set_fn, map_val, 2, unsafe { @ptrCast(&args[0]) });
                    JS_FreeValue(cctx.ctx, r);
                    JS_FreeValue(cctx.ctx, jk);
                    JS_FreeValue(cctx.ctx, jv);
                }
            }
        }
    } else {
        map_val = JS_Eval(cctx.ctx, "new Map()", 9, "<nsmap>", 0);
        if (jsIsException(map_val)) {
            qjsClearException(cctx.ctx);
            map_val = jsNull();
        }
    }
    * = JS_SetPropertyStr(cctx.ctx, obj, "prefixes", map_val);
    ns.has_js_obj = true;
    ns.js_obj = obj;
    return obj;
}

fn calcMatchingSpecificityWithJsNs(
    cctx: CascadeCtx,
    el: JSValue,
    selector_text: []const u8,
    ns_map_opt: (*NsMap!)?,
    raw_js_ns: JSValue,
): Spec? {
    const parts = ccSplitTopLevelComma(cctx.alloc, selector_text);
    let has_best = false;
    let best = Spec{ ids: 0, cls: 0, typ: 0 };

    const match_ns_fn = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_matchesElementSelector");
    defer JS_FreeValue(cctx.ctx, match_ns_fn);
    const has_match_ns_fn = JS_IsFunction(cctx.ctx, match_ns_fn);

    let use_ns = false;
    let js_ns_obj = jsUndefined();
    if (ns := ns_map_opt) {
        if ((ns.has_default || ns.prefixes.count() > 0) && has_match_ns_fn) {
            use_ns = true;
            js_ns_obj = nsMapToJs(cctx, ns);
        }
    } else if (qjsIsValidObj(raw_js_ns) && has_match_ns_fn) {
        const def_ns = JS_GetPropertyStr(cctx.ctx, raw_js_ns, "defaultNs");
        const pref_val = JS_GetPropertyStr(cctx.ctx, raw_js_ns, "prefixes");
        const pref_sz = qjsGetIntProp(cctx.ctx, pref_val, "size", 0);
        const has_def = !qjsIsNullOrUndef(def_ns);
        JS_FreeValue(cctx.ctx, def_ns);
        JS_FreeValue(cctx.ctx, pref_val);
        if (has_def || pref_sz > 0) {
            use_ns = true;
            js_ns_obj = raw_js_ns;
        }
    }

    const matches_fn = JS_GetPropertyStr(cctx.ctx, el, "matches");
    defer JS_FreeValue(cctx.ctx, matches_fn);
    const has_matches_fn = JS_IsFunction(cctx.ctx, matches_fn);

    for (raw_part of parts.items) {
        const s = ccTrim(raw_part);
        if (s.len == 0) continue;
        let ok = false;
        const js_sel = jsNewString(cctx.ctx, s);
        if (use_ns || (has_match_ns_fn && ccContainsIgnoreCase(s, ":state("))) {
            let args: [5]JSValue = [el, js_sel, jsNull(), jsBool(true), js_ns_obj];
            const res = JS_Call(cctx.ctx, match_ns_fn, cctx.global_obj, 5, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(res)) {
                qjsClearException(cctx.ctx);
            } else {
                ok = JS_ToBool(cctx.ctx, res) > 0;
                JS_FreeValue(cctx.ctx, res);
            }
        } else if (has_matches_fn) {
            let args: [1]JSValue = [js_sel];
            const res = JS_Call(cctx.ctx, matches_fn, el, 1, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(res)) {
                qjsClearException(cctx.ctx);
            } else {
                ok = JS_ToBool(cctx.ctx, res) > 0;
                JS_FreeValue(cctx.ctx, res);
            }
        }
        JS_FreeValue(cctx.ctx, js_sel);
        if (!ok) continue;

        const sp = calcSingleSelectorSpecificity(cctx.alloc, s);
        if (!has_best || specGreater(sp, best)) {
            has_best = true;
            best = sp;
        }
    }
    if (!has_best) return null;
    return best;
}

// =========================================================================
// 6. Declaration Parsing (parseDeclsIntoMap)
// =========================================================================

fn stripImportantSuffix(val: []const u8, out_pri: *[]const u8): []const u8 {
    const trimmed = ccTrim(val);
    if (trimmed.len >= 10 && ccEndsWithIgnoreCase(trimmed, "important")) {
        let j = trimmed.len - 9;
        while (j > 0 && ccIsWs(trimmed[j - 1])) : (j -= 1) {}
        if (j > 0 && trimmed[j - 1] == '!') {
            out_pri.* = "important";
            // Strip from original val up to '!'
            let k = val.len;
            while (k > 0 && ccIsWs(val[k - 1])) : (k -= 1) {}
            if (k >= 9) k -= 9;
            while (k > 0 && ccIsWs(val[k - 1])) : (k -= 1) {}
            if (k > 0 && val[k - 1] == '!') k -= 1;
            return val[0..k];
        }
    }
    out_pri.* = "";
    return val;
}

fn parseDeclsIntoMap(alloc: std.mem.Allocator, decl_text: []const u8): ManagedStringMap<DeclEntry> {
    let map = ManagedStringMap<DeclEntry>.init(alloc);
    if (decl_text.len == 0) return map;
    const cleaned = ccStripCssCommentsOutsideQuotes(alloc, decl_text);
    const parts = ccSplitCssDeclarations(alloc, cleaned);
    let i: i32 = 0;
    for (part of parts.items) {
        const colon_opt = std.mem.indexOfScalar(u8, part, ':');
        if (colon_opt == null) {
            i += 1;
            continue;
        }
        const colon = colon_opt.?;
        if (colon == 0) {
            i += 1;
            continue;
        }
        const raw_name = ccTrim(part[0..colon]);
        const key = if (ccStartsWith(raw_name, "--")) raw_name else ccToLowerAlloc(alloc, raw_name);
        if (std.mem.eql(u8, key, "--")) {
            i += 1;
            continue;
        }
        let val = part[colon + 1 ..];
        let pri: []const u8 = "";
        val = stripImportantSuffix(val, &pri);
        const trimmed = ccTrim(val);

        if (ccStartsWith(key, "--")) {
            const stored = if (trimmed.len == 0) " " else trimmed;
            const cur = map.get(key);
            if (cur == null || !std.mem.eql(u8, cur.?.priority, "important") || std.mem.eql(u8, pri, "important")) {
                map.put(key, DeclEntry{ value: stored, priority: pri, seq: i }) catch {};
            }
        } else if (trimmed.len > 0 || std.mem.eql(u8, key, "initial-value")) {
            const stored = if (std.mem.eql(u8, key, "initial-value") && trimmed.len == 0) " " else trimmed;
            const cur = map.get(key);
            if (cur == null || !std.mem.eql(u8, cur.?.priority, "important") || std.mem.eql(u8, pri, "important")) {
                map.put(key, DeclEntry{ value: stored, priority: pri, seq: i }) catch {};
            }
        }
        i += 1;
    }
    return map;
}

// =========================================================================
// 7. @namespace Parsing & collectDocCascadeData
// =========================================================================

fn parseAtNamespace(raw_css: []const u8, out_prefix: *[]const u8, out_uri: *[]const u8): bool {
    if (!ccStartsWithIgnoreCase(raw_css, "@namespace")) return false;
    let p: usize = 10;
    if (p >= raw_css.len || !ccIsWs(raw_css[p])) return false;
    while (p < raw_css.len && ccIsWs(raw_css[p])) : (p += 1) {}
    if (p >= raw_css.len) return false;

    let prefix: []const u8 = "";
    // Check optional prefix before url(...) or string
    if (!ccStartsWithIgnoreCase(raw_css[p..], "url(") && raw_css[p] != '"' && raw_css[p] != '\'') {
        const p_start = p;
        if (!(ccIsAlpha(raw_css[p]) || raw_css[p] == '_' || raw_css[p] == '-')) return false;
        p += 1;
        while (p < raw_css.len && ccIsIdentChar(raw_css[p])) : (p += 1) {}
        if (p >= raw_css.len || !ccIsWs(raw_css[p])) return false;
        prefix = raw_css[p_start..p];
        while (p < raw_css.len && ccIsWs(raw_css[p])) : (p += 1) {}
        if (p >= raw_css.len) return false;
    }

    let uri: []const u8 = "";
    if (ccStartsWithIgnoreCase(raw_css[p..], "url(")) {
        p += 4;
        while (p < raw_css.len && ccIsWs(raw_css[p])) : (p += 1) {}
        if (p >= raw_css.len) return false;
        if (raw_css[p] == '"' || raw_css[p] == '\'') {
            const q = raw_css[p];
            p += 1;
            const u_start = p;
            while (p < raw_css.len && raw_css[p] != q) : (p += 1) {}
            if (p >= raw_css.len) return false;
            uri = raw_css[u_start..p];
            p += 1;
        } else {
            const u_start = p;
            while (p < raw_css.len && raw_css[p] != ')' && raw_css[p] != '"' && raw_css[p] != '\'') : (p += 1) {}
            if (p >= raw_css.len || raw_css[p] != ')') return false;
            uri = ccTrim(raw_css[u_start..p]);
        }
        while (p < raw_css.len && ccIsWs(raw_css[p])) : (p += 1) {}
        if (p >= raw_css.len || raw_css[p] != ')') return false;
        p += 1;
    } else if (raw_css[p] == '"' || raw_css[p] == '\'') {
        const q = raw_css[p];
        p += 1;
        const u_start = p;
        while (p < raw_css.len && raw_css[p] != q) : (p += 1) {}
        if (p >= raw_css.len) return false;
        uri = raw_css[u_start..p];
        p += 1;
    } else {
        return false;
    }

    while (p < raw_css.len && ccIsWs(raw_css[p])) : (p += 1) {}
    if (p < raw_css.len && raw_css[p] == ';') p += 1;
    while (p < raw_css.len && ccIsWs(raw_css[p])) : (p += 1) {}
    if (p != raw_css.len) return false;

    out_prefix.* = prefix;
    out_uri.* = uri;
    return true;
}

fn parentSelNeedsIsWrap(parent_sel: []const u8): bool {
    let paren: i32 = 0;
    let bracket: i32 = 0;
    let in_q: u8 = 0;
    const tr = std.mem.trim(u8, parent_sel, " \t\r\n");
    for (ch of tr) {
        if (in_q != 0) {
            if (ch == in_q) in_q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_q = ch;
            continue;
        }
        if (ch == '(') paren += 1;
        else if (ch == ')' && paren > 0) paren -= 1;
        else if (ch == '[') bracket += 1;
        else if (ch == ']' && bracket > 0) bracket -= 1;
        else if (paren == 0 && bracket == 0) {
            if (ch == ',' || ch == ' ' || ch == '\t' || ch == '>' || ch == '+' || ch == '~') return true;
        }
    }
    return false;
}

fn replaceAmpersandSel(alloc: std.mem.Allocator, raw_sel: []const u8, parent_sel: []const u8): []const u8 {
    if (parent_sel.len == 0) return raw_sel;
    const needs_is = parentSelNeedsIsWrap(parent_sel);
    if (!ccContainsByte(raw_sel, '&')) {
        if (needs_is) {
            let out = OwnedBytes.init(alloc);
            out.appendSlice(":is(") catch {};
            out.appendSlice(parent_sel) catch {};
            out.appendSlice(") ") catch {};
            out.appendSlice(raw_sel) catch {};
            return out.toOwnedSlice() catch "";
        }
        return ccJoin3(alloc, parent_sel, " ", raw_sel);
    }
    let out = OwnedBytes.init(alloc);
    for (ch of raw_sel) {
        if (ch == '&') {
            if (needs_is) {
                out.appendSlice(":is(") catch {};
                out.appendSlice(parent_sel) catch {};
                out.appendByte(')') catch {};
            } else {
                out.appendSlice(parent_sel) catch {};
            }
        } else {
            out.appendByte(ch) catch {};
        }
    }
    return out.toOwnedSlice() catch "";
}

fn newNsMap(cctx: CascadeCtx, data: *CascadeData): *NsMap! {
    // Arena-scoped NsMap node bulk-freed when arena.deinit() runs
    let ptr = unsafe { cctx.alloc.create(NsMap) } catch unreachable;
    ptr.* = NsMap{
        has_default: false,
        default_ns: "",
        prefixes: ManagedStringMap<[]const u8>.init(cctx.alloc),
        has_js_obj: false,
        js_obj: jsUndefined(),
        sheet_href: "",
    };
    data.ns_maps.push(ptr) catch {};
    return ptr;
}

fn freeCascadeNsJsObjs(cctx: CascadeCtx, data: *CascadeData) {
    for (ns of data.ns_maps.items) {
        if (ns.has_js_obj) {
            JS_FreeValue(cctx.ctx, ns.js_obj);
            ns.has_js_obj = false;
        }
    }
}

fn registerAtPropertyInJs(cctx: CascadeCtx, pname: []const u8, info: RegPropInfo) {
    const at_map = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_atProperties");
    defer JS_FreeValue(cctx.ctx, at_map);
    if (!qjsIsValidObj(at_map)) return;
    const set_fn = JS_GetPropertyStr(cctx.ctx, at_map, "set");
    defer JS_FreeValue(cctx.ctx, set_fn);
    if (!JS_IsFunction(cctx.ctx, set_fn)) return;

    const at_obj = JS_NewObject(cctx.ctx);
    defer JS_FreeValue(cctx.ctx, at_obj);
    * = JS_SetPropertyStr(cctx.ctx, at_obj, "name", jsNewString(cctx.ctx, info.name));
    * = JS_SetPropertyStr(cctx.ctx, at_obj, "syntax", jsNewString(cctx.ctx, info.syntax));
    if (info.has_initial) {
        * = JS_SetPropertyStr(cctx.ctx, at_obj, "initialValue", jsNewString(cctx.ctx, info.initial_value));
    } else {
        * = JS_SetPropertyStr(cctx.ctx, at_obj, "initialValue", jsNull());
    }
    * = JS_SetPropertyStr(cctx.ctx, at_obj, "inherits", jsBool(info.inherits));

    const jname = jsNewString(cctx.ctx, pname);
    defer JS_FreeValue(cctx.ctx, jname);
    let args: [2]JSValue = [jname, at_obj];
    const r = JS_Call(cctx.ctx, set_fn, at_map, 2, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(cctx.ctx, r);
}

fn checkParsePropertySyntaxUniversal(cctx: CascadeCtx, syn_str: []const u8, out_universal: *bool): bool {
    const fn_val = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_parsePropertySyntax");
    defer JS_FreeValue(cctx.ctx, fn_val);
    if (!JS_IsFunction(cctx.ctx, fn_val)) {
        out_universal.* = std.mem.eql(u8, ccTrim(syn_str), "*");
        return true;
    }
    const js_syn = jsNewString(cctx.ctx, syn_str);
    defer JS_FreeValue(cctx.ctx, js_syn);
    let args: [1]JSValue = [js_syn];
    const res = JS_Call(cctx.ctx, fn_val, cctx.global_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(cctx.ctx, res);
    if (jsIsException(res) || qjsIsNullOrUndef(res)) {
        if (jsIsException(res)) qjsClearException(cctx.ctx);
        return false;
    }
    out_universal.* = qjsGetIntProp(cctx.ctx, res, "universal", 0) != 0;
    if (!out_universal.*) {
        const uval = JS_GetPropertyStr(cctx.ctx, res, "universal");
        defer JS_FreeValue(cctx.ctx, uval);
        out_universal.* = JS_ToBool(cctx.ctx, uval) > 0;
    }
    return true;
}

fn ccHasRandomFuncCall(s: []const u8): bool {
    if (s.len < 7) return false;
    let i: usize = 0;
    while (i + 7 <= s.len) : (i += 1) {
        const ch = s[i];
        if (ch == 'r' || ch == 'R') {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) {
                if (ccStartsWithIgnoreCase(s[i..], "random(") || ccStartsWithIgnoreCase(s[i..], "random-item(")) {
                    return true;
                }
            }
        }
    }
    return false;
}

fn checkValidRegisteredPropValue(cctx: CascadeCtx, syn_str: []const u8, val_str: []const u8, req_indep: bool): bool {
    if (ccHasRandomFuncCall(val_str)) return false;
    const fn_val = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_isValidRegisteredPropertyValue");
    defer JS_FreeValue(cctx.ctx, fn_val);
    if (!JS_IsFunction(cctx.ctx, fn_val)) return true;
    const j0 = jsNewString(cctx.ctx, syn_str);
    const j1 = jsNewString(cctx.ctx, val_str);
    defer JS_FreeValue(cctx.ctx, j0);
    defer JS_FreeValue(cctx.ctx, j1);
    let args: [3]JSValue = [j0, j1, jsBool(req_indep)];
    const res = JS_Call(cctx.ctx, fn_val, cctx.global_obj, 3, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(cctx.ctx, res);
    if (jsIsException(res)) {
        qjsClearException(cctx.ctx);
        return false;
    }
    return JS_ToBool(cctx.ctx, res) > 0;
}

struct WalkState {
    layer_seq: i32;
    rule_seq: i32;
    layer_map: ManagedStringMap<f64>;
}

fn getOrAssignLayerOrder(ws: *WalkState, alloc: std.mem.Allocator, name: []const u8): f64 {
    if (ord := ws.layer_map.get(name)) {
        return ord;
    }
    ws.layer_seq += 1;
    const ord = @as(f64, @floatFromInt(ws.layer_seq));
    ws.layer_map.put(name, ord) catch {};
    return ord;
}

fn walkCascadeBlock(
    cctx: CascadeCtx,
    data: *CascadeData,
    ws: *WalkState,
    text: []const u8,
    layer_order: f64,
    parent_sel: []const u8,
    ns_map: *NsMap!,
) {
    if (text.len == 0) return;
    if (parent_sel.len > 0 && !ccContainsByte(text, '{')) {
        const decls = parseDeclsIntoMap(cctx.alloc, text);
        if (decls.count() > 0) {
            ws.rule_seq += 1;
            data.rules.push(CascadeRule{
                selector_text: parent_sel,
                layer_order: layer_order,
                rule_order: ws.rule_seq,
                decls: decls,
                ns_map: ns_map,
            }) catch {};
        }
        return;
    }
    const split_fn = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_splitStylesheetRules");
    defer JS_FreeValue(cctx.ctx, split_fn);
    if (!JS_IsFunction(cctx.ctx, split_fn)) return;

    const jtxt = jsNewString(cctx.ctx, text);
    defer JS_FreeValue(cctx.ctx, jtxt);
    let s_args: [1]JSValue = [jtxt];
    const chunks = JS_Call(cctx.ctx, split_fn, cctx.global_obj, 1, unsafe { @ptrCast(&s_args[0]) });
    defer JS_FreeValue(cctx.ctx, chunks);
    if (jsIsException(chunks) || !JS_IsArray(chunks)) {
        if (jsIsException(chunks)) qjsClearException(cctx.ctx);
        return;
    }

    const n = qjsGetIntProp(cctx.ctx, chunks, "length", 0);
    let i: i32 = 0;
    while (i < n) : (i += 1) {
        const c = JS_GetPropertyUint32(cctx.ctx, chunks, @as(u32, @intCast(i)));
        defer JS_FreeValue(cctx.ctx, c);
        if (!qjsIsValidObj(c)) continue;

        const raw_css_opt = qjsGetStrProp(cctx.ctx, cctx.alloc, c, "cssText");
        const raw_css = ccTrim(raw_css_opt ?? "");

        let ns_prefix: []const u8 = "";
        let ns_uri: []const u8 = "";
        if (parseAtNamespace(raw_css, &ns_prefix, &ns_uri)) {
            data.has_namespace = true;
            if (ns_prefix.len == 0) {
                ns_map.has_default = true;
                ns_map.default_ns = ns_uri;
            } else {
                ns_map.prefixes.put(ns_prefix, ns_uri) catch {};
            }
            continue;
        }

        const raw_sel_opt = qjsGetStrProp(cctx.ctx, cctx.alloc, c, "selectorText");
        const raw_sel = ccTrim(raw_sel_opt ?? "");
        if (raw_sel.len == 0) {
            if (ccStartsWith(raw_css, "@layer")) {
                let stmt = ccTrim(raw_css[6..]);
                if (stmt.len > 0 && stmt[stmt.len - 1] == ';') {
                    stmt = ccTrim(stmt[0 .. stmt.len - 1]);
                }
                let lit = std.mem.splitScalar(u8, stmt, ',');
                while (lpart_raw := lit.next()) {
                    const lpart = ccTrim(lpart_raw);
                    if (lpart.len > 0) {
                        * = getOrAssignLayerOrder(ws, cctx.alloc, lpart);
                    }
                }
            }
            continue;
        }

        const decl_text_opt = qjsGetStrProp(cctx.ctx, cctx.alloc, c, "declText");
        const decl_text = decl_text_opt ?? "";

        if (ccStartsWith(raw_sel, "@property ")) {
            const pname = ccTrim(raw_sel[10..]);
            if (ccStartsWith(pname, "--") && pname.len > 2) {
                const pm = parseDeclsIntoMap(cctx.alloc, decl_text);
                const syn_e = pm.get("syntax");
                const inh_e = pm.get("inherits");
                const init_e = pm.get("initial-value");
                if (syn_e != null && inh_e != null) {
                    let syn_str = ccTrim(syn_e.?.value);
                    if ((ccStartsWith(syn_str, "\"") && ccEndsWith(syn_str, "\"")) ||
                        (ccStartsWith(syn_str, "'") && ccEndsWith(syn_str, "'"))) {
                        if (syn_str.len >= 2) {
                            syn_str = syn_str[1 .. syn_str.len - 1];
                            let is_univ = false;
                            if (checkParsePropertySyntaxUniversal(cctx, syn_str, &is_univ)) {
                                const inh_low = ccToLowerAlloc(cctx.alloc, ccTrim(inh_e.?.value));
                                if (std.mem.eql(u8, inh_low, "true") || std.mem.eql(u8, inh_low, "false")) {
                                    let has_init = false;
                                    let init_val: []const u8 = "";
                                    if (ie := init_e) {
                                        has_init = true;
                                        const it = ccTrim(ie.value);
                                        init_val = if (it.len == 0) " " else it;
                                    }
                                    const valid_at = (has_init && checkValidRegisteredPropValue(cctx, syn_str, init_val, true)) ||
                                        (!has_init && is_univ);
                                    if (valid_at) {
                                        const info = RegPropInfo{
                                            name: pname,
                                            syntax: syn_str,
                                            has_initial: has_init,
                                            initial_value: init_val,
                                            inherits: std.mem.eql(u8, inh_low, "true"),
                                            layer_order: layer_order,
                                        };
                                        let should_reg = true;
                                        if (ex := data.reg_props.get(pname)) {
                                            if (layer_order < ex.layer_order) should_reg = false;
                                        }
                                        if (should_reg) {
                                            data.reg_props.put(pname, info) catch {};
                                            registerAtPropertyInJs(cctx, pname, info);
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            continue;
        }

        if (ccStartsWith(raw_sel, "@layer")) {
            const lname_raw = ccTrim(raw_sel[6..]);
            if (decl_text.len == 0) {
                let lit = std.mem.splitScalar(u8, lname_raw, ',');
                while (lpart_raw := lit.next()) {
                    const lpart = ccTrim(lpart_raw);
                    if (lpart.len > 0) {
                        * = getOrAssignLayerOrder(ws, cctx.alloc, lpart);
                    }
                }
            } else {
                let my_layer: f64 = 0.0;
                if (lname_raw.len > 0) {
                    my_layer = getOrAssignLayerOrder(ws, cctx.alloc, lname_raw);
                } else {
                    ws.layer_seq += 1;
                    my_layer = @as(f64, @floatFromInt(ws.layer_seq));
                }
                walkCascadeBlock(cctx, data, ws, decl_text, my_layer, parent_sel, ns_map);
            }
            continue;
        }

        if (raw_sel[0] == '@') {
            if (ccStartsWithIgnoreCase(raw_sel, "@function") ||
                ccStartsWithIgnoreCase(raw_sel, "@keyframes") ||
                ccStartsWithIgnoreCase(raw_sel, "@-webkit-keyframes") ||
                ccStartsWithIgnoreCase(raw_sel, "@font-face") ||
                ccStartsWithIgnoreCase(raw_sel, "@mixin") ||
                ccStartsWithIgnoreCase(raw_sel, "@starting-style") ||
                (ccStartsWithIgnoreCase(raw_sel, "@container") &&
                 (raw_sel.len == 10 || raw_sel[10] == ' ' || raw_sel[10] == '\t' || raw_sel[10] == '\n' || raw_sel[10] == '\r' || raw_sel[10] == '('))) {
                continue;
            }
            walkCascadeBlock(cctx, data, ws, decl_text, layer_order, parent_sel, ns_map);
            continue;
        }

        const eff_sel = replaceAmpersandSel(cctx.alloc, raw_sel, parent_sel);
        if (ccContainsByte(decl_text, '{')) {
            walkCascadeBlock(cctx, data, ws, decl_text, layer_order, eff_sel, ns_map);
        } else {
            const decls = parseDeclsIntoMap(cctx.alloc, decl_text);
            if (decls.count() > 0) {
                ws.rule_seq += 1;
                data.rules.push(CascadeRule{
                    selector_text: eff_sel,
                    layer_order: layer_order,
                    rule_order: ws.rule_seq,
                    decls: decls,
                    ns_map: ns_map,
                }) catch {};
            }
        }
    }
}

fn getDocForEl(cctx: CascadeCtx, el: JSValue): JSValue {
    if (qjsIsValidObj(el)) {
        const od = JS_GetPropertyStr(cctx.ctx, el, "ownerDocument");
        if (qjsIsValidObj(od)) return od;
        JS_FreeValue(cctx.ctx, od);
    }
    const gdoc = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "document");
    if (qjsIsValidObj(gdoc)) return gdoc;
    JS_FreeValue(cctx.ctx, gdoc);
    return jsNull();
}

fn walkAtPropertyRulesOnly(
    cctx: CascadeCtx,
    data: *CascadeData,
    ws: *WalkState,
    txt: []const u8,
    ns_map: *NsMap!,
) {
    if (txt.len == 0) return;
    const split_fn = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_splitStylesheetRules");
    defer JS_FreeValue(cctx.ctx, split_fn);
    if (!JS_IsFunction(cctx.ctx, split_fn)) return;
    const jtxt = jsNewString(cctx.ctx, txt);
    let s_args: [1]JSValue = [jtxt];
    const chunks = JS_Call(cctx.ctx, split_fn, cctx.global_obj, 1, unsafe { @ptrCast(&s_args[0]) });
    JS_FreeValue(cctx.ctx, jtxt);
    defer JS_FreeValue(cctx.ctx, chunks);
    if (!jsIsException(chunks) && JS_IsArray(chunks)) {
        const clen = qjsGetIntProp(cctx.ctx, chunks, "length", 0);
        let ci: i32 = 0;
        while (ci < clen) : (ci += 1) {
            const ch = JS_GetPropertyUint32(cctx.ctx, chunks, @as(u32, @intCast(ci)));
            defer JS_FreeValue(cctx.ctx, ch);
            const rsel = ccTrim(qjsGetStrProp(cctx.ctx, cctx.alloc, ch, "selectorText") ?? "");
            if (ccStartsWith(rsel, "@property ")) {
                const rcss = qjsGetStrProp(cctx.ctx, cctx.alloc, ch, "cssText");
                const full_css = rcss ?? ccJoin3(cctx.alloc, rsel, "{", ccJoin2(cctx.alloc, qjsGetStrProp(cctx.ctx, cctx.alloc, ch, "declText") ?? "", "}"));
                walkCascadeBlock(cctx, data, ws, full_css, 1.0e9, "", ns_map);
            }
        }
    } else if (jsIsException(chunks)) {
        qjsClearException(cctx.ctx);
    }
}

fn walkAdoptedStyleSheets(
    cctx: CascadeCtx,
    data: *CascadeData,
    ws: *WalkState,
    root_obj: JSValue,
    only_at_property: bool,
) {
    const adopted = JS_GetPropertyStr(cctx.ctx, root_obj, "adoptedStyleSheets");
    defer JS_FreeValue(cctx.ctx, adopted);
    if (!qjsIsValidObj(adopted)) return;
    const alen = qjsGetIntProp(cctx.ctx, adopted, "length", 0);
    let ai: i32 = 0;
    while (ai < alen) : (ai += 1) {
        const sheet = JS_GetPropertyUint32(cctx.ctx, adopted, @as(u32, @intCast(ai)));
        defer JS_FreeValue(cctx.ctx, sheet);
        if (!qjsIsValidObj(sheet)) continue;
        const dis = JS_GetPropertyStr(cctx.ctx, sheet, "disabled");
        const is_dis = !qjsIsNullOrUndef(dis) && JS_ToBool(cctx.ctx, dis) > 0;
        JS_FreeValue(cctx.ctx, dis);
        if (is_dis) continue;
        let sheet_css: []const u8 = "";
        const ct = JS_GetPropertyStr(cctx.ctx, sheet, "_cascadeCssText");
        if (ct.tag == JS_TAG_STRING) {
            if (ct_s := qjsToAllocStr(cctx.ctx, cctx.alloc, ct)) {
                if (ct_s.len > 0) {
                    sheet_css = ct_s;
                }
            }
        }
        JS_FreeValue(cctx.ctx, ct);
        if (sheet_css.len == 0) {
            const crules = JS_GetPropertyStr(cctx.ctx, sheet, "cssRules");
            defer JS_FreeValue(cctx.ctx, crules);
            if (!qjsIsValidObj(crules)) continue;
            const rlen = qjsGetIntProp(cctx.ctx, crules, "length", 0);
            let sbuf = OwnedBytes.init(cctx.alloc);
            let ri: i32 = 0;
            while (ri < rlen) : (ri += 1) {
                const r_obj = JS_GetPropertyUint32(cctx.ctx, crules, @as(u32, @intCast(ri)));
                defer JS_FreeValue(cctx.ctx, r_obj);
                if (!qjsIsValidObj(r_obj)) continue;
                if (rt_str := qjsGetStrProp(cctx.ctx, cctx.alloc, r_obj, "cssText")) {
                    sbuf.appendSlice(rt_str) catch {};
                    sbuf.appendByte('\n') catch {};
                }
            }
            sheet_css = sbuf.toOwnedSlice() catch "";
        }
        if (sheet_css.len > 0) {
            const ns_map = newNsMap(cctx, data);
            if (only_at_property) {
                walkAtPropertyRulesOnly(cctx, data, ws, sheet_css, ns_map);
            } else {
                walkCascadeBlock(cctx, data, ws, sheet_css, 1.0e9, "", ns_map);
            }
        }
    }
}

fn walkShadowRootsForCascade(
    cctx: CascadeCtx,
    data: *CascadeData,
    ws: *WalkState,
    root_node: JSValue,
    doc: JSValue,
    el_root: JSValue,
    is_el_in_shadow: bool,
    visited: *ManagedAutoMap<u64, u8>,
) {
    if (!qjsIsValidObj(root_node)) return;
    const key = root_node.u.uint64;
    if (visited.contains(key)) return;
    visited.put(key, 1) catch {};

    const is_not_doc = key != doc.u.uint64;
    if (is_not_doc) {
        const is_own_shadow = is_el_in_shadow && qjsIsValidObj(el_root) && key == el_root.u.uint64;
        const j_style = jsNewString(cctx.ctx, "style");
        const s_styles = qjsCallMethod1(cctx.ctx, root_node, "querySelectorAll", j_style);
        JS_FreeValue(cctx.ctx, j_style);
        defer JS_FreeValue(cctx.ctx, s_styles);

        if (qjsIsValidObj(s_styles)) {
            const slen = qjsGetIntProp(cctx.ctx, s_styles, "length", 0);
            let si: i32 = 0;
            while (si < slen) : (si += 1) {
                const st_el = JS_GetPropertyUint32(cctx.ctx, s_styles, @as(u32, @intCast(si)));
                defer JS_FreeValue(cctx.ctx, st_el);
                let txt: []const u8 = "";
                const sh = JS_GetPropertyStr(cctx.ctx, st_el, "_sheet");
                defer JS_FreeValue(cctx.ctx, sh);
                if (qjsIsValidObj(sh)) {
                    const dis = JS_GetPropertyStr(cctx.ctx, sh, "disabled");
                    const is_dis = !qjsIsNullOrUndef(dis) && JS_ToBool(cctx.ctx, dis) > 0;
                    JS_FreeValue(cctx.ctx, dis);
                    if (is_dis) continue;
                    const mut_v = JS_GetPropertyStr(cctx.ctx, sh, "_hasCssomMutation");
                    const has_mut = !qjsIsNullOrUndef(mut_v) && JS_ToBool(cctx.ctx, mut_v) > 0;
                    JS_FreeValue(cctx.ctx, mut_v);
                    const ct = JS_GetPropertyStr(cctx.ctx, sh, "_cascadeCssText");
                    defer JS_FreeValue(cctx.ctx, ct);
                    if (ct.tag == JS_TAG_STRING) {
                        const ct_s = qjsToAllocStr(cctx.ctx, cctx.alloc, ct) ?? "";
                        if (has_mut || ct_s.len > 0) {
                            txt = ct_s;
                        } else {
                            txt = qjsGetStrProp(cctx.ctx, cctx.alloc, st_el, "textContent") ?? "";
                        }
                    } else {
                        txt = qjsGetStrProp(cctx.ctx, cctx.alloc, st_el, "textContent") ?? "";
                    }
                } else {
                    txt = qjsGetStrProp(cctx.ctx, cctx.alloc, st_el, "textContent") ?? "";
                }
                const ns_map = newNsMap(cctx, data);
                if (is_own_shadow) {
                    walkCascadeBlock(cctx, data, ws, txt, 1.0e9, "", ns_map);
                } else {
                    walkAtPropertyRulesOnly(cctx, data, ws, txt, ns_map);
                }
            }
        }
        walkAdoptedStyleSheets(cctx, data, ws, root_node, !is_own_shadow);
    }

    const j_star = jsNewString(cctx.ctx, "*");
    const all_els = qjsCallMethod1(cctx.ctx, root_node, "querySelectorAll", j_star);
    JS_FreeValue(cctx.ctx, j_star);
    defer JS_FreeValue(cctx.ctx, all_els);
    if (qjsIsValidObj(all_els)) {
        const alen = qjsGetIntProp(cctx.ctx, all_els, "length", 0);
        let ai: i32 = 0;
        while (ai < alen) : (ai += 1) {
            const node = JS_GetPropertyUint32(cctx.ctx, all_els, @as(u32, @intCast(ai)));
            defer JS_FreeValue(cctx.ctx, node);
            let sr = JS_GetPropertyStr(cctx.ctx, node, "_shadowRoot");
            if (!qjsIsValidObj(sr)) {
                JS_FreeValue(cctx.ctx, sr);
                sr = JS_GetPropertyStr(cctx.ctx, node, "shadowRoot");
            }
            defer JS_FreeValue(cctx.ctx, sr);
            if (qjsIsValidObj(sr)) {
                walkShadowRootsForCascade(cctx, data, ws, sr, doc, el_root, is_el_in_shadow, visited);
            }
        }
    }
}

fn ccHasRelStylesheet(rel: []const u8): bool {
    let it = std.mem.tokenizeAny(u8, rel, " \t\r\n\x0c");
    while (tok := it.next()) {
        if (std.ascii.eqlIgnoreCase(tok, "stylesheet")) return true;
    }
    return false;
}

fn ccHasDashedFnCall(s: []const u8): bool {
    let i: usize = 0;
    let in_sq = false;
    let in_dq = false;
    while (i + 3 < s.len) : (i += 1) {
        const ch = s[i];
        if (ch == '\\' && i + 1 < s.len) {
            i += 1;
            continue;
        }
        if (in_sq) {
            if (ch == '\'') in_sq = false;
            continue;
        }
        if (in_dq) {
            if (ch == '"') in_dq = false;
            continue;
        }
        if (ch == '\'') {
            in_sq = true;
            continue;
        }
        if (ch == '"') {
            in_dq = true;
            continue;
        }
        if (ch == '-' && s[i + 1] == '-') {
            const prev_ok = i == 0 || !ccIsIdentChar(s[i - 1]);
            if (prev_ok) {
                let j = i + 2;
                while (j < s.len && (ccIsIdentChar(s[j]) || s[j] >= 0x80)) : (j += 1) {}
                if (j > i + 2 && j < s.len && s[j] == '(') return true;
            }
        }
    }
    return false;
}

fn ccUrlHasScheme(u: []const u8): bool {
    let i: usize = 0;
    while (i < u.len) : (i += 1) {
        const c = u[i];
        if (c == ':') return i > 0;
        if (c == '/' || c == '?' || c == '#') return false;
        const ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.';
        if (!ok) return false;
    }
    return false;
}

fn ccHasAbsHttpUrlCall(s: []const u8): bool {
    return std.mem.indexOf(u8, s, "url(\"http://") != null ||
        std.mem.indexOf(u8, s, "url(\"https://") != null ||
        std.mem.indexOf(u8, s, "url(http://") != null ||
        std.mem.indexOf(u8, s, "url(https://") != null;
}

fn ccHasRelativeUrlCall(s: []const u8): bool {
    let i: usize = 0;
    while (i + 4 < s.len) : (i += 1) {
        if (ccStartsWithIgnoreCase(s[i..], "url(") && (i == 0 || !ccIsIdentChar(s[i - 1]))) {
            let j = i + 4;
            while (j < s.len && ccIsWs(s[j])) : (j += 1) {}
            if (j < s.len && (s[j] == '"' || s[j] == '\'')) j += 1;
            while (j < s.len && ccIsWs(s[j])) : (j += 1) {}
            if (j < s.len && s[j] != '#' && s[j] != '/' && s[j] != ')') {
                let k = j;
                while (k < s.len && s[k] != ')' && s[k] != '"' && s[k] != '\'') : (k += 1) {}
                const inner = ccTrim(s[j..k]);
                if (inner.len > 0 && !ccUrlHasScheme(inner)) return true;
            }
        }
    }
    return false;
}

fn ccResolveCssUrlsIfNeeded(cctx: CascadeCtx, el: JSValue, val: []const u8, sheet_href: []const u8): []const u8 {
    if (!ccHasRelativeUrlCall(val)) return val;

    let base_href = sheet_href;
    if (std.ascii.eqlIgnoreCase(base_href, "about:blank")) base_href = "";
    if (base_href.len == 0 || !ccUrlHasScheme(base_href)) {
        let doc_base: []const u8 = "";
        const doc = getDocForEl(cctx, el);
        defer JS_FreeValue(cctx.ctx, doc);
        if (qjsIsValidObj(doc)) {
            const b0 = qjsGetStrProp(cctx.ctx, cctx.alloc, doc, "baseURI") ?? "";
            if (b0.len > 0 && !std.ascii.eqlIgnoreCase(b0, "about:blank")) doc_base = b0;
        }
        if (doc_base.len == 0) {
            const loc = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "location");
            defer JS_FreeValue(cctx.ctx, loc);
            if (qjsIsValidObj(loc)) {
                const b1 = qjsGetStrProp(cctx.ctx, cctx.alloc, loc, "href") ?? "";
                if (b1.len > 0 && !std.ascii.eqlIgnoreCase(b1, "about:blank")) doc_base = b1;
            }
        }
        if (base_href.len > 0 && doc_base.len > 0) {
            const url_c = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "URL");
            defer JS_FreeValue(cctx.ctx, url_c);
            if (JS_IsFunction(cctx.ctx, url_c)) {
                const j_sh = jsNewString(cctx.ctx, base_href);
                const j_db = jsNewString(cctx.ctx, doc_base);
                let b_args: [2]JSValue = [j_sh, j_db];
                const uo = JS_CallConstructor(cctx.ctx, url_c, 2, unsafe { @ptrCast(&b_args[0]) });
                JS_FreeValue(cctx.ctx, j_sh);
                JS_FreeValue(cctx.ctx, j_db);
                if (jsIsException(uo)) {
                    qjsClearException(cctx.ctx);
                } else {
                    defer JS_FreeValue(cctx.ctx, uo);
                    if (qjsIsValidObj(uo)) {
                        const abs_sh = qjsGetStrProp(cctx.ctx, cctx.alloc, uo, "href") ?? "";
                        if (abs_sh.len > 0) base_href = abs_sh;
                    }
                }
            }
        } else if (base_href.len == 0) {
            base_href = doc_base;
        }
    }
    if (base_href.len == 0) return val;

    const url_ctor = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "URL");
    defer JS_FreeValue(cctx.ctx, url_ctor);
    if (!JS_IsFunction(cctx.ctx, url_ctor)) return val;

    let out = OwnedBytes.init(cctx.alloc);
    let last: usize = 0;
    let changed = false;
    let i: usize = 0;
    let in_sq = false;
    let in_dq = false;
    while (i < val.len) {
        const ch = val[i];
        if (ch == '\\' && i + 1 < val.len) {
            i += 2;
            continue;
        }
        if (in_sq) {
            if (ch == '\'') in_sq = false;
            i += 1;
            continue;
        }
        if (in_dq) {
            if (ch == '"') in_dq = false;
            i += 1;
            continue;
        }
        if (ch == '\'') {
            in_sq = true;
            i += 1;
            continue;
        }
        if (ch == '"') {
            in_dq = true;
            i += 1;
            continue;
        }
        if (i + 4 <= val.len && ccStartsWithIgnoreCase(val[i..], "url(") && (i == 0 || !ccIsIdentChar(val[i - 1]))) {
            let p = i + 4;
            let u_sq = false;
            let u_dq = false;
            while (p < val.len) : (p += 1) {
                const uc = val[p];
                if (uc == '\\' && p + 1 < val.len) {
                    p += 1;
                    continue;
                }
                if (u_sq) {
                    if (uc == '\'') u_sq = false;
                } else if (u_dq) {
                    if (uc == '"') u_dq = false;
                } else if (uc == '\'') {
                    u_sq = true;
                } else if (uc == '"') {
                    u_dq = true;
                } else if (uc == ')') {
                    break;
                }
            }
            if (p < val.len && val[p] == ')') {
                let inner = ccTrim(val[i + 4 .. p]);
                if (inner.len >= 2 && ((inner[0] == '"' && inner[inner.len - 1] == '"') || (inner[0] == '\'' && inner[inner.len - 1] == '\''))) {
                    inner = inner[1 .. inner.len - 1];
                }
                if (inner.len > 0 && inner[0] != '#' && !ccUrlHasScheme(inner)) {
                    const j_rel = jsNewString(cctx.ctx, inner);
                    const j_base = jsNewString(cctx.ctx, base_href);
                    let u_args: [2]JSValue = [j_rel, j_base];
                    const u_obj = JS_CallConstructor(cctx.ctx, url_ctor, 2, unsafe { @ptrCast(&u_args[0]) });
                    JS_FreeValue(cctx.ctx, j_rel);
                    JS_FreeValue(cctx.ctx, j_base);
                    if (jsIsException(u_obj)) {
                        qjsClearException(cctx.ctx);
                    } else {
                        defer JS_FreeValue(cctx.ctx, u_obj);
                        if (qjsIsValidObj(u_obj)) {
                            const abs_href = qjsGetStrProp(cctx.ctx, cctx.alloc, u_obj, "href") ?? "";
                            if (abs_href.len > 0) {
                                out.appendSlice(val[last..i]) catch {};
                                out.appendSlice("url(\"") catch {};
                                out.appendSlice(abs_href) catch {};
                                out.appendSlice("\")") catch {};
                                last = p + 1;
                                changed = true;
                            }
                        }
                    }
                }
                i = p + 1;
                continue;
            }
        }
        i += 1;
    }
    if (!changed) return val;
    if (last < val.len) out.appendSlice(val[last..]) catch {};
    return out.toOwnedSlice() catch "";
}

fn ccSerializeSheetCssRules(ctx: *JSContext, alloc: std.mem.Allocator, sheet: JSValue): []const u8 {
    const crules = JS_GetPropertyStr(ctx, sheet, "cssRules");
    defer JS_FreeValue(ctx, crules);
    if (!qjsIsValidObj(crules)) return "";
    const rlen = qjsGetIntProp(ctx, crules, "length", 0);
    let sbuf = OwnedBytes.init(alloc);
    let ri: i32 = 0;
    while (ri < rlen) : (ri += 1) {
        const r_obj = JS_GetPropertyUint32(ctx, crules, @as(u32, @intCast(ri)));
        defer JS_FreeValue(ctx, r_obj);
        if (!qjsIsValidObj(r_obj)) continue;
        if (rt_str := qjsGetStrProp(ctx, alloc, r_obj, "cssText")) {
            sbuf.appendSlice(rt_str) catch {};
            sbuf.appendByte('\n') catch {};
        }
    }
    return sbuf.toOwnedSlice() catch "";
}

fn collectDocCascadeData(cctx: CascadeCtx, el: JSValue): CascadeData {
    let data = CascadeData{
        rules: ManagedVec<CascadeRule>.init(cctx.alloc),
        reg_props: ManagedStringMap<RegPropInfo>.init(cctx.alloc),
        ns_maps: ManagedVec<*NsMap!>.init(cctx.alloc),
        has_namespace: false,
    };
    const doc = getDocForEl(cctx, el);
    defer JS_FreeValue(cctx.ctx, doc);
    if (!qjsIsValidObj(doc)) return data;

    const qsa_fn = JS_GetPropertyStr(cctx.ctx, doc, "querySelectorAll");
    const has_qsa = JS_IsFunction(cctx.ctx, qsa_fn);
    JS_FreeValue(cctx.ctx, qsa_fn);
    if (!has_qsa) return data;

    const el_root = qjsCallMethod0(cctx.ctx, el, "getRootNode");
    defer JS_FreeValue(cctx.ctx, el_root);
    let is_el_in_shadow = false;
    if (qjsIsValidObj(el_root) && el_root.u.uint64 != doc.u.uint64) {
        const host = JS_GetPropertyStr(cctx.ctx, el_root, "host");
        is_el_in_shadow = !qjsIsNullOrUndef(host) && JS_ToBool(cctx.ctx, host) > 0;
        JS_FreeValue(cctx.ctx, host);
    }

    const j_style = jsNewString(cctx.ctx, "style, link");
    const styles = qjsCallMethod1(cctx.ctx, doc, "querySelectorAll", j_style);
    JS_FreeValue(cctx.ctx, j_style);
    defer JS_FreeValue(cctx.ctx, styles);

    let ws = WalkState{ layer_seq: 0, rule_seq: 0, layer_map: ManagedStringMap<f64>.init(cctx.alloc) };
    if (qjsIsValidObj(styles)) {
        const slen = qjsGetIntProp(cctx.ctx, styles, "length", 0);
        let i: i32 = 0;
        while (i < slen) : (i += 1) {
            const st_el = JS_GetPropertyUint32(cctx.ctx, styles, @as(u32, @intCast(i)));
            defer JS_FreeValue(cctx.ctx, st_el);
            const tag_s = qjsGetStrProp(cctx.ctx, cctx.alloc, st_el, "tagName") ?? "";
            if (std.ascii.eqlIgnoreCase(tag_s, "link")) {
                const j_rel = jsNewString(cctx.ctx, "rel");
                const rel_v = qjsCallMethod1(cctx.ctx, st_el, "getAttribute", j_rel);
                JS_FreeValue(cctx.ctx, j_rel);
                const rel_s = qjsToAllocStr(cctx.ctx, cctx.alloc, rel_v) ?? "";
                JS_FreeValue(cctx.ctx, rel_v);
                if (!ccHasRelStylesheet(rel_s)) continue;

                const sh = JS_GetPropertyStr(cctx.ctx, st_el, "sheet");
                defer JS_FreeValue(cctx.ctx, sh);
                if (!qjsIsValidObj(sh)) continue;

                const dis = JS_GetPropertyStr(cctx.ctx, sh, "disabled");
                const is_dis = !qjsIsNullOrUndef(dis) && JS_ToBool(cctx.ctx, dis) > 0;
                JS_FreeValue(cctx.ctx, dis);
                if (is_dis) continue;

                const sync_r = qjsCallMethod0(cctx.ctx, sh, "_syncFromOwner");
                JS_FreeValue(cctx.ctx, sync_r);

                let txt = qjsGetStrProp(cctx.ctx, cctx.alloc, sh, "_cascadeCssText") ?? "";
                if (txt.len == 0) {
                    const load_r = qjsCallMethod0(cctx.ctx, sh, "_loadLinkSheet");
                    JS_FreeValue(cctx.ctx, load_r);
                    txt = qjsGetStrProp(cctx.ctx, cctx.alloc, sh, "_cascadeCssText") ?? "";
                }
                if (txt.len == 0) {
                    txt = qjsGetStrProp(cctx.ctx, cctx.alloc, sh, "_preloadedCssText") ?? "";
                }
                if (txt.len == 0) {
                    txt = ccSerializeSheetCssRules(cctx.ctx, cctx.alloc, sh);
                }
                if (txt.len == 0) continue;

                let sh_href = qjsGetStrProp(cctx.ctx, cctx.alloc, sh, "href") ?? "";
                if (sh_href.len == 0) {
                    sh_href = qjsGetStrProp(cctx.ctx, cctx.alloc, st_el, "href") ?? "";
                }
                if (sh_href.len == 0) {
                    const j_href = jsNewString(cctx.ctx, "href");
                    const href_v = qjsCallMethod1(cctx.ctx, st_el, "getAttribute", j_href);
                    JS_FreeValue(cctx.ctx, j_href);
                    sh_href = qjsToAllocStr(cctx.ctx, cctx.alloc, href_v) ?? "";
                    JS_FreeValue(cctx.ctx, href_v);
                }
                if (std.ascii.eqlIgnoreCase(sh_href, "about:blank")) sh_href = "";
                const ns_map = newNsMap(cctx, &data);
                ns_map.sheet_href = sh_href;
                if (is_el_in_shadow) {
                    walkAtPropertyRulesOnly(cctx, &data, &ws, txt, ns_map);
                } else {
                    walkCascadeBlock(cctx, &data, &ws, txt, 1.0e9, "", ns_map);
                }
                continue;
            }
            let txt: []const u8 = "";
            const sh = JS_GetPropertyStr(cctx.ctx, st_el, "_sheet");
            defer JS_FreeValue(cctx.ctx, sh);
            if (qjsIsValidObj(sh)) {
                const dis = JS_GetPropertyStr(cctx.ctx, sh, "disabled");
                const is_dis = !qjsIsNullOrUndef(dis) && JS_ToBool(cctx.ctx, dis) > 0;
                JS_FreeValue(cctx.ctx, dis);
                if (is_dis) continue;
                const mut_v = JS_GetPropertyStr(cctx.ctx, sh, "_hasCssomMutation");
                const has_mut = !qjsIsNullOrUndef(mut_v) && JS_ToBool(cctx.ctx, mut_v) > 0;
                JS_FreeValue(cctx.ctx, mut_v);
                const ct = JS_GetPropertyStr(cctx.ctx, sh, "_cascadeCssText");
                defer JS_FreeValue(cctx.ctx, ct);
                if (ct.tag == JS_TAG_STRING) {
                    const ct_s = qjsToAllocStr(cctx.ctx, cctx.alloc, ct) ?? "";
                    if (has_mut || ct_s.len > 0) {
                        txt = ct_s;
                    } else {
                        txt = qjsGetStrProp(cctx.ctx, cctx.alloc, st_el, "textContent") ?? "";
                    }
                } else {
                    txt = qjsGetStrProp(cctx.ctx, cctx.alloc, st_el, "textContent") ?? "";
                }
            } else {
                txt = qjsGetStrProp(cctx.ctx, cctx.alloc, st_el, "textContent") ?? "";
            }
            const ns_map = newNsMap(cctx, &data);
            if (is_el_in_shadow) {
                walkAtPropertyRulesOnly(cctx, &data, &ws, txt, ns_map);
            } else {
                walkCascadeBlock(cctx, &data, &ws, txt, 1.0e9, "", ns_map);
            }
        }
    }

    walkAdoptedStyleSheets(cctx, &data, &ws, doc, is_el_in_shadow);

    let visited = ManagedAutoMap<u64, u8>.init(cctx.alloc);
    walkShadowRootsForCascade(cctx, &data, &ws, doc, doc, el_root, is_el_in_shadow, &visited);
    return data;
}

// =========================================================================
// 8. Winning Declaration Lookup (findWinningDecl)
// =========================================================================

fn cmpWinDecl(_: void, a: WinDecl, b: WinDecl): bool {
    const ai: i32 = if (std.mem.eql(u8, a.priority, "important")) 1 else 0;
    const bi: i32 = if (std.mem.eql(u8, b.priority, "important")) 1 else 0;
    if (ai != bi) return ai > bi;
    if (a.layer_order != b.layer_order) {
        if (ai == 1) {
            const a_inline = a.layer_order >= 2.0e9;
            const b_inline = b.layer_order >= 2.0e9;
            if (a_inline != b_inline) return a_inline;
            return a.layer_order < b.layer_order;
        }
        return a.layer_order > b.layer_order;
    }
    if (a.spec.ids != b.spec.ids) return a.spec.ids > b.spec.ids;
    if (a.spec.cls != b.spec.cls) return a.spec.cls > b.spec.cls;
    if (a.spec.typ != b.spec.typ) return a.spec.typ > b.spec.typ;
    if (a.rule_order != b.rule_order) return a.rule_order > b.rule_order;
    if (a.seq != b.seq) return a.seq > b.seq;
    const a_sh = a.from_shorthand.len > 0;
    const b_sh = b.from_shorthand.len > 0;
    if (a_sh && !b_sh) return false;
    if (!a_sh && b_sh) return true;
    return false;
}

fn pushInlineCandidate(
    cctx: CascadeCtx,
    el: JSValue,
    style_obj: JSValue,
    has_style: bool,
    has_inline_map: bool,
    inline_map: *const ManagedStringMap<DeclEntry>,
    p_name: []const u8,
    from_sh: []const u8,
    idx_bias: i32,
    candidates: *ManagedVec<WinDecl>,
) {
    let dom_val: []const u8 = "";
    let has_dom_val = false;
    let dom_pri: []const u8 = "";
    let dom_seq: i32 = 0;

    if (has_style) {
        const jprop = jsNewString(cctx.ctx, p_name);
        defer JS_FreeValue(cctx.ctx, jprop);
        const v_js = qjsCallMethod1(cctx.ctx, style_obj, "getPropertyValue", jprop);
        defer JS_FreeValue(cctx.ctx, v_js);
        if (v_opt := qjsToAllocStr(cctx.ctx, cctx.alloc, v_js)) {
            if (v_opt.len > 0) {
                dom_val = v_opt;
                has_dom_val = true;
            }
        }
        const p_js = qjsCallMethod1(cctx.ctx, style_obj, "getPropertyPriority", jprop);
        defer JS_FreeValue(cctx.ctx, p_js);
        if (p_opt := qjsToAllocStr(cctx.ctx, cctx.alloc, p_js)) {
            dom_pri = p_opt;
        }
        const s_js = qjsCallMethod1(cctx.ctx, style_obj, "__capsurf_getSeq", jprop);
        defer JS_FreeValue(cctx.ctx, s_js);
        if (!qjsIsNullOrUndef(s_js)) {
            let tmp_seq: i32 = 0;
            if (JS_ToInt32(cctx.ctx, &tmp_seq, s_js) == 0) dom_seq = tmp_seq;
        }
    }
    * = el;

    const map_entry = if (has_inline_map) inline_map.get(p_name) else null;
    if (has_dom_val) {
        let seq: i32 = 0;
        if (dom_seq > 0) {
            seq = dom_seq;
        } else if (map_entry != null && std.mem.eql(u8, map_entry.?.value, dom_val)) {
            seq = map_entry.?.seq;
        } else {
            seq = 1000000 + idx_bias;
        }
        candidates.push(WinDecl{
            value: dom_val,
            priority: dom_pri,
            layer_order: 2.0e9,
            rule_order: 2000000000,
            seq: seq,
            spec: Spec{ ids: 1000000000, cls: 0, typ: 0 },
            from_shorthand: from_sh,
        }) catch {};
    } else if (me := map_entry) {
        candidates.push(WinDecl{
            value: me.value,
            priority: me.priority,
            layer_order: 2.0e9,
            rule_order: 2000000000,
            seq: me.seq,
            spec: Spec{ ids: 1000000000, cls: 0, typ: 0 },
            from_shorthand: from_sh,
        }) catch {};
    }
}

fn makeDeclKey(alloc: std.mem.Allocator, c: WinDecl): []const u8 {
    return unsafe {
        std.fmt.allocPrint(alloc, "{d}:{d}:{s}:{d}", .{
            @as(i64, @intFromFloat(c.layer_order)),
            c.rule_order,
            c.priority,
            c.seq,
        })
    } catch ""; // arena-scoped
}

fn findWinningDecl(
    cctx: CascadeCtx,
    el: JSValue,
    prop: []const u8,
    cascade: *const CascadeData,
    max_layer_order: f64,
    max_rule_order: i32,
    skip_decls: *const ManagedStringMap<u8>,
): WinDecl? {
    return findWinningDeclFiltered(cctx, el, prop, cascade, max_layer_order, max_rule_order, skip_decls, 1.0e12, -1.0e12, true);
}

fn findWinningDeclFiltered(
    cctx: CascadeCtx,
    el: JSValue,
    prop: []const u8,
    cascade: *const CascadeData,
    max_layer_order: f64,
    max_rule_order: i32,
    skip_decls: *const ManagedStringMap<u8>,
    norm_lt: f64,
    imp_gt: f64,
    allow_imp: bool,
): WinDecl? {
    let candidates = ManagedVec<WinDecl>.init(cctx.alloc);
    let sh_buf: [6][]const u8 = ["", "", "", "", "", ""];
    let sh_count: usize = 0;
    if (!ccStartsWith(prop, "--")) {
        sh_count = getShorthandsForLonghand(prop, &sh_buf);
    }

    if (max_layer_order >= 2.0e9 && max_rule_order >= 2000000000) {
        const inline_attr = ccGetInlineStyleText(cctx.ctx, cctx.alloc, el);
        const has_inline_map = inline_attr.len > 0;
        let inline_map = ManagedStringMap<DeclEntry>.init(cctx.alloc);
        if (has_inline_map) {
            inline_map = parseDeclsIntoMap(cctx.alloc, inline_attr);
        }

        const style_obj = JS_GetPropertyStr(cctx.ctx, el, "style");
        defer JS_FreeValue(cctx.ctx, style_obj);
        const has_style = qjsIsValidObj(style_obj);

        pushInlineCandidate(cctx, el, style_obj, has_style, has_inline_map, &inline_map, prop, "", 0, &candidates);
        let si: usize = 0;
        while (si < sh_count) : (si += 1) {
            pushInlineCandidate(cctx, el, style_obj, has_style, has_inline_map, &inline_map, sh_buf[si], sh_buf[si], @as(i32, @intCast(si + 1)), &candidates);
        }
    }

    for (r of cascade.rules.items) {
        if (r.layer_order > max_layer_order) continue;
        if (r.layer_order == max_layer_order && r.rule_order > max_rule_order) continue;

        const direct_d = r.decls.get(prop);
        let checked_match = false;
        let matched_spec: Spec? = null;

        if (dd := direct_d) {
            checked_match = true;
            matched_spec = calcMatchingSpecificityWithJsNs(cctx, el, r.selector_text, r.ns_map, jsUndefined());
            if (sp := matched_spec) {
                candidates.push(WinDecl{
                    value: dd.value,
                    priority: dd.priority,
                    layer_order: r.layer_order,
                    rule_order: r.rule_order,
                    seq: dd.seq,
                    spec: sp,
                    from_shorthand: "",
                    sheet_href: r.ns_map.sheet_href,
                }) catch {};
            }
        }

        let si: usize = 0;
        while (si < sh_count) : (si += 1) {
            const sh_name = sh_buf[si];
            if (sh_d := r.decls.get(sh_name)) {
                if (!checked_match) {
                    checked_match = true;
                    matched_spec = calcMatchingSpecificityWithJsNs(cctx, el, r.selector_text, r.ns_map, jsUndefined());
                }
                if (sp := matched_spec) {
                    candidates.push(WinDecl{
                        value: sh_d.value,
                        priority: sh_d.priority,
                        layer_order: r.layer_order,
                        rule_order: r.rule_order,
                        seq: sh_d.seq,
                        spec: sp,
                        from_shorthand: sh_name,
                        sheet_href: r.ns_map.sheet_href,
                    }) catch {};
                }
            }
        }
    }

    if (candidates.items.len == 0) return null;
    std.mem.sort(WinDecl, candidates.items, {}, cmpWinDecl);

    if (skip_decls.count() > 0 || !allow_imp || norm_lt < 1.0e12 || imp_gt > -1.0e12) {
        for (c of candidates.items) {
            const c_imp = std.mem.eql(u8, c.priority, "important");
            if (c_imp) {
                if (!allow_imp || c.layer_order <= imp_gt) continue;
            } else {
                if (c.layer_order >= norm_lt) continue;
            }
            if (skip_decls.count() > 0) {
                const key = makeDeclKey(cctx.alloc, c);
                if (skip_decls.contains(key)) continue;
            }
            return c;
        }
        return null;
    }
    return candidates.items[0];
}

// =========================================================================
// 9. var() / env() Detection & Substitution
// =========================================================================

fn hasCalcCall(s: []const u8): bool {
    if (s.len < 5) return false;
    let i: usize = 0;
    while (i + 5 <= s.len) : (i += 1) {
        const ch = s[i];
        if ((ch == 'c' || ch == 'C') && ccStartsWithIgnoreCase(s[i..], "calc(")) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) return true;
        }
    }
    return false;
}

fn hasVarOrEnvCall(s: []const u8): bool {
    if (s.len < 4 || std.mem.indexOfScalar(u8, s, '(') == null) return false;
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
        if (i + 4 <= s.len && (ch == 'v' || ch == 'V' || ch == 'e' || ch == 'E') &&
            (ccStartsWithIgnoreCase(s[i..], "var(") || ccStartsWithIgnoreCase(s[i..], "env("))) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) return true;
        } else if (i + 6 <= s.len && (ch == 'i' || ch == 'I') && ccStartsWithIgnoreCase(s[i..], "ident(")) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) return true;
        } else if (i + 12 <= s.len && (ch == 'r' || ch == 'R') && ccStartsWithIgnoreCase(s[i..], "random-item(")) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) return true;
        }
    }
    return false;
}

fn ccHasAttrCall(s: []const u8): bool {
    if (s.len < 5) return false;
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
        if (i + 5 <= s.len && (ch == 'a' || ch == 'A') && ccStartsWithIgnoreCase(s[i..], "attr(")) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) return true;
        }
    }
    return false;
}

fn ccHasIfCall(s: []const u8): bool {
    if (s.len < 3) return false;
    let i: usize = 0;
    while (i + 3 <= s.len) : (i += 1) {
        const ch = s[i];
        if ((ch == 'i' || ch == 'I') && ccStartsWithIgnoreCase(s[i..], "if(")) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) return true;
        }
    }
    return false;
}

fn ccHasUrlOrImageSetFunc(s: []const u8): bool {
    const fns: [5][]const u8 = ["url(", "src(", "image-set(", "-webkit-image-set(", "image("];
    for (f of fns) {
        let i: usize = 0;
        while (i + f.len <= s.len) : (i += 1) {
            if (ccStartsWithIgnoreCase(s[i..], f)) {
                if (i == 0 || !ccIsIdentChar(s[i - 1])) return true;
            }
        }
    }
    return false;
}

fn ccQuoteCssString(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    out.appendByte('"') catch {};
    for (ch of s) {
        if (ch == '\\' || ch == '"') {
            out.appendByte('\\') catch {};
            out.appendByte(ch) catch {};
        } else if (ch == '\n') {
            out.appendSlice("\\a ") catch {};
        } else {
            out.appendByte(ch) catch {};
        }
    }
    out.appendByte('"') catch {};
    return out.toOwnedSlice() catch "";
}

fn ccIsValidCustomIdent(s: []const u8): bool {
    const t = ccTrim(s);
    if (t.len == 0) return false;
    if (std.ascii.eqlIgnoreCase(t, "initial") ||
        std.ascii.eqlIgnoreCase(t, "inherit") ||
        std.ascii.eqlIgnoreCase(t, "unset") ||
        std.ascii.eqlIgnoreCase(t, "revert") ||
        std.ascii.eqlIgnoreCase(t, "revert-layer") ||
        std.ascii.eqlIgnoreCase(t, "revert-rule") ||
        std.ascii.eqlIgnoreCase(t, "default")) {
        return false;
    }
    if (ccIsDigit(t[0])) return false;
    if (t.len >= 2 && t[0] == '-' && ccIsDigit(t[1])) return false;
    for (c of t) {
        if (!ccIsIdentChar(c) && c < 0x80) return false;
    }
    return true;
}

fn ccHasTopLevelComma(s: []const u8): bool {
    let mq: u8 = 0;
    let md: i32 = 0;
    let mi: usize = 0;
    while (mi < s.len) : (mi += 1) {
        const mc = s[mi];
        if (mq != 0) {
            if (mc == '\\' && mi + 1 < s.len) {
                mi += 1;
                continue;
            }
            if (mc == mq) mq = 0;
        } else if (mc == '"' || mc == '\'') {
            mq = mc;
        } else if (mc == '(') {
            md += 1;
        } else if (mc == ')') {
            if (md > 0) md -= 1;
        } else if (mc == ',' && md == 0) {
            return true;
        }
    }
    return false;
}

fn stripCssComments(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 1 < s.len && s[i] == '/' && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < s.len && !(s[i] == '*' && s[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < s.len) {
                i += 2;
            } else {
                i = s.len;
            }
            continue;
        }
        out.appendByte(s[i]) catch {};
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn findFirstVarCall(alloc: std.mem.Allocator, s: []const u8): VarCall? {
    if (s.len < 4) return null;
    let i: usize = 0;
    while (i + 3 < s.len) : (i += 1) {
        let is_env = false;
        let is_var = false;
        let is_ident = false;
        let is_random_item = false;
        if (i + 4 <= s.len && (s[i] == 'v' || s[i] == 'V') && ccStartsWithIgnoreCase(s[i..], "var(")) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) is_var = true;
        } else if (i + 4 <= s.len && (s[i] == 'e' || s[i] == 'E') && ccStartsWithIgnoreCase(s[i..], "env(")) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) is_env = true;
        } else if (i + 6 <= s.len && (s[i] == 'i' || s[i] == 'I') && ccStartsWithIgnoreCase(s[i..], "ident(")) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) is_ident = true;
        } else if (i + 12 <= s.len && (s[i] == 'r' || s[i] == 'R') && ccStartsWithIgnoreCase(s[i..], "random-item(")) {
            if (i == 0 || !ccIsIdentChar(s[i - 1])) is_random_item = true;
        }
        if (is_var || is_env || is_ident || is_random_item) {
            const prefix_len: usize = if (is_random_item) 12 else if (is_ident) 6 else 4;
            let depth: i32 = 1;
            let in_sq = false;
            let in_dq = false;
            let has_comma = false;
            let comma_idx: usize = 0;
            let j: usize = i + prefix_len;
            while (j < s.len && depth > 0) : (j += 1) {
                const c = s[j];
                if (in_sq) {
                    if (c == '\\' && j + 1 < s.len) {
                        j += 1;
                        continue;
                    }
                    if (c == '\'') in_sq = false;
                    continue;
                }
                if (in_dq) {
                    if (c == '\\' && j + 1 < s.len) {
                        j += 1;
                        continue;
                    }
                    if (c == '"') in_dq = false;
                    continue;
                }
                if (c == '\'') {
                    in_sq = true;
                    continue;
                }
                if (c == '"') {
                    in_dq = true;
                    continue;
                }
                if (c == '(') {
                    depth += 1;
                } else if (c == ')') {
                    depth -= 1;
                    if (depth == 0) break;
                } else if (!is_ident && !is_random_item && c == ',' && depth == 1 && !has_comma) {
                    has_comma = true;
                    comma_idx = j;
                }
            }
            const closed = depth == 0;
            const end_pos = if (closed) j + 1 else s.len;
            const inner_end = if (closed) j else s.len;
            if (is_random_item) {
                return VarCall{
                    is_env: false,
                    is_ident: false,
                    is_random_item: true,
                    start: i,
                    end: end_pos,
                    name: s[i + 12 .. inner_end],
                    has_fb: closed,
                    fb: "",
                };
            }
            if (is_ident) {
                return VarCall{
                    is_env: false,
                    is_ident: true,
                    is_random_item: false,
                    start: i,
                    end: end_pos,
                    name: s[i + 6 .. inner_end],
                    has_fb: closed,
                    fb: "",
                };
            }
            const raw_name = if (has_comma) s[i + 4 .. comma_idx] else s[i + 4 .. inner_end];
            const name = ccTrim(stripCssComments(alloc, raw_name));
            let fb: []const u8 = if (has_comma) s[comma_idx + 1 .. inner_end] else "";
            if (!closed && has_comma && depth > 1) {
                let fb_buf = OwnedBytes.init(alloc);
                fb_buf.appendSlice(fb) catch {};
                let r: i32 = 0;
                while (r < depth - 1) : (r += 1) {
                    fb_buf.appendByte(')') catch {};
                }
                fb = fb_buf.toOwnedSlice() catch "";
            }
            return VarCall{
                is_env: is_env,
                is_ident: false,
                is_random_item: false,
                start: i,
                end: end_pos,
                name: name,
                has_fb: has_comma,
                fb: fb,
            };
        }
    }
    return null;
}

fn isValidEnvName(name: []const u8): bool {
    if (name.len == 0) return false;
    if (!(ccIsAlpha(name[0]) || name[0] == '_' || name[0] == '-')) return false;
    let i: usize = 1;
    while (i < name.len && ccIsIdentChar(name[i])) : (i += 1) {}
    while (i < name.len) {
        if (!ccIsWs(name[i])) return false;
        while (i < name.len && ccIsWs(name[i])) : (i += 1) {}
        if (i >= name.len) return false;
        if (name[i] == '0') {
            i += 1;
            if (i < name.len && ccIsDigit(name[i])) return false;
        } else if (name[i] >= '1' && name[i] <= '9') {
            i += 1;
            while (i < name.len && ccIsDigit(name[i])) : (i += 1) {}
        } else {
            return false;
        }
    }
    return true;
}

// =========================================================================
// 10. System Color & UA Default Helpers
// =========================================================================

fn getUaDefaultValue(cctx: CascadeCtx, el: JSValue, prop: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, prop, "display")) {
        if (qjsIsValidObj(el)) {
            if (tag := qjsGetStrProp(cctx.ctx, cctx.alloc, el, "tagName")) {
                const up = std.ascii.allocUpperString(cctx.alloc, tag) catch "";
                if (isUaBlockTag(up)) return "block";
            }
        }
        return "inline";
    }
    if (std.mem.eql(u8, prop, "margin") ||
        std.mem.eql(u8, prop, "margin-top") ||
        std.mem.eql(u8, prop, "margin-right") ||
        std.mem.eql(u8, prop, "margin-bottom") ||
        std.mem.eql(u8, prop, "margin-left")) {
        if (qjsIsValidObj(el)) {
            if (tag := qjsGetStrProp(cctx.ctx, cctx.alloc, el, "tagName")) {
                const up = std.ascii.allocUpperString(cctx.alloc, tag) catch "";
                if (std.mem.eql(u8, up, "BODY")) return "8px";
            }
        }
    }
    return getStdInitialValue(prop);
}

fn resolveSystemColorForEl(
    cctx: CascadeCtx,
    el: JSValue,
    val: []const u8,
    cascade: (*const CascadeData)?,
): []const u8 {
    if (val.len == 0 || !hasAnySysColorWord(val)) return val;
    let is_dark = false;
    if (qjsGetIntProp(cctx.ctx, el, "nodeType", 0) == 1) {
        if (cas := cascade) {
            let vset = ManagedStringMap<u8>.init(cctx.alloc);
            let cset = ManagedStringMap<u8>.init(cctx.alloc);
            let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
            if (cs := resolvePropCascade(cctx, el, "color-scheme", cas, 2.0e9, 2000000000, &vset, false, &cset, &empty_skip)) {
                if (ccContainsIgnoreCaseWord(cs, "dark")) {
                    const t = ccTrim(cs);
                    let end: usize = 0;
                    while (end < t.len && !ccIsWs(t[end])) : (end += 1) {}
                    if (std.ascii.eqlIgnoreCase(t[0..end], "dark")) is_dark = true;
                }
            }
        }
    }
    let out = OwnedBytes.init(cctx.alloc);
    let i: usize = 0;
    while (i < val.len) {
        if (ccIsAlpha(val[i])) {
            const start = i;
            while (i < val.len && ccIsIdentChar(val[i])) : (i += 1) {}
            const word = val[start..i];
            const left_ok = start == 0 || !ccIsIdentChar(val[start - 1]);
            if (left_ok) {
                if (rep := lookupSysColor(word, is_dark)) {
                    out.appendSlice(rep) catch {};
                    continue;
                }
            }
            out.appendSlice(word) catch {};
        } else {
            out.appendByte(val[i]) catch {};
            i += 1;
        }
    }
    return out.toOwnedSlice() catch "";
}

// =========================================================================
// 11. Registered Property Lookup & Canonicalization
// =========================================================================

fn getRegisteredPropertyInfo(cctx: CascadeCtx, prop: []const u8, cascade: *const CascadeData): RegPropInfo? {
    const reg_map = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_registeredProperties");
    defer JS_FreeValue(cctx.ctx, reg_map);
    if (qjsIsValidObj(reg_map)) {
        const jprop = jsNewString(cctx.ctx, prop);
        const entry = qjsCallMethod1(cctx.ctx, reg_map, "get", jprop);
        JS_FreeValue(cctx.ctx, jprop);
        defer JS_FreeValue(cctx.ctx, entry);
        if (qjsIsValidObj(entry)) {
            const syn = qjsGetStrProp(cctx.ctx, cctx.alloc, entry, "syntax") ?? "";
            const init_js = JS_GetPropertyStr(cctx.ctx, entry, "initialValue");
            defer JS_FreeValue(cctx.ctx, init_js);
            let has_init = false;
            let init_val: []const u8 = "";
            if (!qjsIsNullOrUndef(init_js)) {
                if (iv := qjsToAllocStr(cctx.ctx, cctx.alloc, init_js)) {
                    has_init = true;
                    init_val = iv;
                }
            }
            const inh_js = JS_GetPropertyStr(cctx.ctx, entry, "inherits");
            defer JS_FreeValue(cctx.ctx, inh_js);
            const inherits = JS_ToBool(cctx.ctx, inh_js) > 0;
            return RegPropInfo{
                name: prop,
                syntax: syn,
                has_initial: has_init,
                initial_value: init_val,
                inherits: inherits,
            };
        }
    }
    return cascade.reg_props.get(prop);
}

fn parsePxFloat(s: []const u8): f64 {
    const t = ccTrim(s);
    if (t.len < 3 || !ccEndsWithIgnoreCase(t, "px")) return 16.0;
    const num_str = t[0 .. t.len - 2];
    const parsed = std.fmt.parseFloat(f64, num_str) catch return 16.0;
    return if (parsed == 0.0) 16.0 else parsed;
}

fn ccHasInheritCall(s: []const u8): bool {
    let i: usize = 0;
    while (i + 8 <= s.len) : (i += 1) {
        const prev_ok = (i == 0) || (!ccIsAlpha(s[i - 1]) && !ccIsDigit(s[i - 1]) && s[i - 1] != '_' && s[i - 1] != '-');
        if (prev_ok && ccStartsWithIgnoreCase(s[i..], "inherit(")) return true;
    }
    return false;
}

fn ccResolveInheritCalls(
    cctx: CascadeCtx,
    el: JSValue,
    raw: []const u8,
    cascade: *const CascadeData,
    depth: i32,
): []const u8 {
    if (depth > 8 || !ccHasInheritCall(raw)) return raw;
    const parent = getParentEl(cctx.ctx, el);
    defer JS_FreeValue(cctx.ctx, parent);
    const has_parent = (qjsGetIntProp(cctx.ctx, parent, "nodeType", 0) == 1);

    let out = OwnedBytes.init(cctx.alloc);
    let i: usize = 0;
    while (i < raw.len) {
        const prev_ok = (i == 0) || (!ccIsAlpha(raw[i - 1]) && !ccIsDigit(raw[i - 1]) && raw[i - 1] != '_' && raw[i - 1] != '-');
        if (prev_ok && i + 8 <= raw.len && ccStartsWithIgnoreCase(raw[i..], "inherit(")) {
            let j = i + 8;
            let d: i32 = 1;
            let comma_pos: usize? = null;
            while (j < raw.len && d > 0) : (j += 1) {
                if (raw[j] == '(') d += 1
                else if (raw[j] == ')') d -= 1
                else if (raw[j] == ',' && d == 1 && comma_pos == null) comma_pos = j;
            }
            if (d == 0) {
                const inside_end = j - 1;
                const prop_name = ccTrim(if (cp := comma_pos) raw[i + 8 .. cp] else raw[i + 8 .. inside_end]);
                const fallback_opt: ([]const u8)? = if (cp := comma_pos) ccTrim(raw[cp + 1 .. inside_end]) else null;
                let found_parent = false;
                if (has_parent && prop_name.len > 0) {
                    let p_visited = ManagedStringMap<u8>.init(cctx.alloc);
                    let p_cyclic = ManagedStringMap<u8>.init(cctx.alloc);
                    let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                    if (pv := resolvePropCascade(cctx, parent, prop_name, cascade, 2.0e9, 2000000000, &p_visited, true, &p_cyclic, &empty_skip)) {
                        const p_reg_opt = if (ccStartsWith(prop_name, "--")) getRegisteredPropertyInfo(cctx, prop_name, cascade) else null;
                        const pv_canon = if (p_reg_opt != null) canonicalizeRegisteredPropVal(cctx, parent, prop_name, p_reg_opt, pv, cascade, &p_visited, &p_cyclic) else pv;
                        if (pv_c := pv_canon) {
                            const pvt = ccTrim(pv_c);
                            if (pvt.len > 0) {
                                out.appendSlice(pvt) catch return raw;
                                found_parent = true;
                            }
                        }
                    }
                }
                if (!found_parent) {
                    if (fb := fallback_opt) {
                        const rv = ccResolveInheritCalls(cctx, el, fb, cascade, depth + 1);
                        out.appendSlice(rv) catch return raw;
                    }
                }
                i = j;
                continue;
            }
        }
        out.appendByte(raw[i]) catch return raw;
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return raw;
    return owned;
}

fn canonicalizeRegisteredPropVal(
    cctx: CascadeCtx,
    el: JSValue,
    prop: []const u8,
    reg_opt: RegPropInfo?,
    val_opt: ([]const u8)?,
    cascade: *const CascadeData,
    visited: *ManagedStringMap<u8>,
    cyclic_set: *ManagedStringMap<u8>,
): ([]const u8)? {
    if (val_opt == null) return null;
    let v = val_opt.?;
    if (!ccStartsWith(prop, "--")) return v;
    if (reg_opt == null) return v;
    const reg = reg_opt.?;
    const syn_trimmed = ccTrim(reg.syntax);
    if (syn_trimmed.len == 0 || std.mem.eql(u8, syn_trimmed, "*")) return v;
    if (ccHasInheritCall(v)) {
        v = ccResolveInheritCalls(cctx, el, v, cascade, 0);
    }

    const canon_fn = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_canonicalizeRegisteredPropVal");
    defer JS_FreeValue(cctx.ctx, canon_fn);
    if (!JS_IsFunction(cctx.ctx, canon_fn)) return v;

    let fs_px: f64 = 16.0;
    if (!std.mem.eql(u8, prop, "font-size") && !visited.contains("font-size")) {
        let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
        if (fs_raw := resolvePropCascade(cctx, el, "font-size", cascade, 2.0e9, 2000000000, visited, false, cyclic_set, &empty_skip)) {
            fs_px = parsePxFloat(fs_raw);
        }
    }
    const js_syn = jsNewString(cctx.ctx, reg.syntax);
    const js_val = jsNewString(cctx.ctx, v);
    defer JS_FreeValue(cctx.ctx, js_syn);
    defer JS_FreeValue(cctx.ctx, js_val);
    let args: [4]JSValue = [js_syn, js_val, jsFloat(fs_px), el];
    const res = JS_Call(cctx.ctx, canon_fn, cctx.global_obj, 4, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(cctx.ctx, res);
    if (jsIsException(res)) {
        qjsClearException(cctx.ctx);
        return v;
    }
    if (qjsIsNullOrUndef(res)) return null;
    return qjsToAllocStr(cctx.ctx, cctx.alloc, res);
}

fn getParentEl(ctx: *JSContext, el: JSValue): JSValue {
    let p = JS_GetPropertyStr(ctx, el, "parentElement");
    if (qjsIsValidObj(p)) return p;
    JS_FreeValue(ctx, p);
    p = JS_GetPropertyStr(ctx, el, "parentNode");
    if (qjsIsValidObj(p)) return p;
    JS_FreeValue(ctx, p);
    return jsNull();
}

// =========================================================================
// 12. Core Cascade & Variable Substitution (Mutual Recursion)
// =========================================================================

fn ccEvalLengthExpr(cctx: CascadeCtx, expr: []const u8, fs_px: f64): f64? {
    const eval_fn = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_win_evalCssLengthExpr");
    defer JS_FreeValue(cctx.ctx, eval_fn);
    if (!JS_IsFunction(cctx.ctx, eval_fn)) return null;
    const j_expr = jsNewString(cctx.ctx, expr);
    defer JS_FreeValue(cctx.ctx, j_expr);
    let args: [3]JSValue = [j_expr, jsFloat(0.0), jsFloat(fs_px)];
    const res = JS_Call(cctx.ctx, eval_fn, cctx.global_obj, 3, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(cctx.ctx, res);
    if (jsIsException(res)) {
        qjsClearException(cctx.ctx);
        return null;
    }
    if (qjsIsNullOrUndef(res)) return null;
    let out: f64 = 0.0;
    if (JS_ToFloat64(cctx.ctx, &out, res) != 0) {
        qjsClearException(cctx.ctx);
        return null;
    }
    if (std.math.isNan(out) || std.math.isInf(out)) return null;
    return out;
}

fn ccEvalIdentFn(
    cctx: CascadeCtx,
    el: JSValue,
    inside: []const u8,
    cascade: *const CascadeData,
    visited: *ManagedStringMap<u8>,
    cyclic_set: *ManagedStringMap<u8>,
    owner_prop: ([]const u8)?,
): ([]const u8)? {
    const exp_opt: ([]const u8)? = if (hasVarOrEnvCall(inside))
        substituteVarsWithCascade(cctx, el, inside, cascade, visited, cyclic_set, owner_prop)
    else
        inside;
    if (exp_opt == null) return null;
    const expanded = exp_opt.?;
    let out = OwnedBytes.init(cctx.alloc);
    let count: usize = 0;
    let i: usize = 0;
    while (i < expanded.len) {
        while (i < expanded.len && ccIsWs(expanded[i])) : (i += 1) {}
        if (i >= expanded.len) break;
        const start = i;
        let p_depth: i32 = 0;
        let in_q: u8 = 0;
        while (i < expanded.len) : (i += 1) {
            const ch = expanded[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < expanded.len) {
                    i += 1;
                } else if (ch == in_q) {
                    in_q = 0;
                }
                continue;
            }
            if (ch == '"' || ch == '\'') {
                in_q = ch;
            } else if (ch == '(') {
                p_depth += 1;
            } else if (ch == ')') {
                if (p_depth > 0) p_depth -= 1;
            } else if (p_depth == 0 && ccIsWs(ch)) {
                break;
            }
        }
        const tok = ccTrim(expanded[start..i]);
        if (tok.len == 0) continue;
        count += 1;

        if (tok.len >= 2 && (tok[0] == '"' || tok[0] == '\'') && tok[tok.len - 1] == tok[0]) {
            const inner_s = tok[1 .. tok.len - 1];
            let si: usize = 0;
            while (si < inner_s.len) : (si += 1) {
                if (inner_s[si] == '\\' && si + 1 < inner_s.len) {
                    si += 1;
                }
                out.appendByte(inner_s[si]) catch return null;
            }
        } else if (std.mem.indexOfScalar(u8, tok, '(') != null) {
            let fs_px: f64 = 16.0;
            if (!visited.contains("font-size")) {
                let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                if (fs_raw := resolvePropCascade(cctx, el, "font-size", cascade, 2.0e9, 2000000000, visited, false, cyclic_set, &empty_skip)) {
                    fs_px = parsePxFloat(fs_raw);
                }
            }
            const num_opt = ccEvalLengthExpr(cctx, tok, fs_px);
            if (num_opt == null) return null;
            const iv = @as(i64, @intFromFloat(@round(num_opt.?)));
            const num_str = unsafe { std.fmt.allocPrint(cctx.alloc, "{d}", .{iv}) } catch return null;
            out.appendSlice(num_str) catch return null;
        } else if (iv := std.fmt.parseInt(i64, tok, 10) catch null) {
            const num_str = unsafe { std.fmt.allocPrint(cctx.alloc, "{d}", .{iv}) } catch return null;
            out.appendSlice(num_str) catch return null;
        } else {
            if (tok[0] >= '0' && tok[0] <= '9') return null;
            if (tok[0] == '-' && tok.len > 1 && tok[1] >= '0' && tok[1] <= '9') return null;
            out.appendSlice(tok) catch return null;
        }
        if (out.items.len > 65536) return null;
    }
    if (count == 0 || out.items.len == 0) return null;
    if (out.items[0] >= '0' && out.items[0] <= '9') {
        const d_ch = out.items[0];
        const res = unsafe { std.fmt.allocPrint(cctx.alloc, "\\3{c} {s}", .{ d_ch, out.items[1..] }) } catch "";
        if (res.len > 0) return res;
        return out.toOwnedSlice() catch "";
    }
    if (out.items.len >= 2 && out.items[0] == '-' && out.items[1] >= '0' && out.items[1] <= '9') {
        const d_ch = out.items[1];
        const res = unsafe { std.fmt.allocPrint(cctx.alloc, "-\\3{c} {s}", .{ d_ch, out.items[2..] }) } catch "";
        if (res.len > 0) return res;
        return out.toOwnedSlice() catch "";
    }
    return out.toOwnedSlice() catch "";
}

fn ccEvalRandomItemFn(
    cctx: CascadeCtx,
    el: JSValue,
    inside: []const u8,
    cascade: *const CascadeData,
    visited: *ManagedStringMap<u8>,
    cyclic_set: *ManagedStringMap<u8>,
    owner_prop: ([]const u8)?,
    out_tainted: (*bool)?,
): ([]const u8)? {
    let parts = ManagedVec<[]const u8>.init(cctx.alloc);
    let p_depth: i32 = 0;
    let b_depth: i32 = 0;
    let in_q: u8 = 0;
    let part_start: usize = 0;
    let i: usize = 0;
    while (i < inside.len) : (i += 1) {
        const ch = inside[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < inside.len) {
                i += 1;
            } else if (ch == in_q) {
                in_q = 0;
            }
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_q = ch;
        } else if (ch == '(') {
            p_depth += 1;
        } else if (ch == ')') {
            if (p_depth > 0) p_depth -= 1;
        } else if (ch == '{') {
            b_depth += 1;
        } else if (ch == '}') {
            if (b_depth > 0) b_depth -= 1;
        } else if (ch == ',' && p_depth == 0 && b_depth == 0) {
            parts.push(inside[part_start..i]) catch return null;
            part_start = i + 1;
        }
    }
    parts.push(inside[part_start..]) catch return null;
    if (parts.items.len < 2) return null;

    const raw_opt = ccTrim(parts.items[0]);
    const opt_sub: ([]const u8)? = if (hasVarOrEnvCall(raw_opt))
        substituteVarsWithCascadeTainted(cctx, el, raw_opt, cascade, visited, cyclic_set, owner_prop, out_tainted)
    else
        raw_opt;
    if (opt_sub == null) return null;
    const opt_s = ccTrim(opt_sub.?);
    if (opt_s.len == 0) return null;

    const n = parts.items.len - 1;
    let selected_idx: usize = 0;
    if (opt_s.len > 6 && ccStartsWithIgnoreCase(opt_s, "fixed") && ccIsWs(opt_s[5])) {
        const num_s = ccTrim(opt_s[5..]);
        if (num_s.len == 0) return null;
        const parsed_opt: f64? = std.fmt.parseFloat(f64, num_s) catch null;
        let f: f64 = 0.0;
        if (pv := parsed_opt) {
            f = pv;
        } else if (num_s.len >= 5 && ccStartsWithIgnoreCase(num_s, "calc(") && num_s[num_s.len - 1] == ')') {
            const inner_s = ccTrim(num_s[5 .. num_s.len - 1]);
            if (iv := std.fmt.parseFloat(f64, inner_s) catch null) {
                f = iv;
            } else if (mv := ccEvalLengthExpr(cctx, inner_s, 16.0)) {
                f = mv;
            } else {
                return null;
            }
        } else {
            return null;
        }
        if (std.math.isNan(f) || std.math.isInf(f)) return null;
        if (f <= 0.0) {
            selected_idx = 0;
        } else if (f >= 1.0) {
            selected_idx = n - 1;
        } else {
            const raw_idx = @as(usize, @intFromFloat(@floor(f * @as(f64, @floatFromInt(n)))));
            selected_idx = if (raw_idx >= n) n - 1 else raw_idx;
        }
    } else if (n > 1) {
        let is_auto = false;
        let has_element_scoped = false;
        let has_property_scoped = false;
        let explicit_prop_scoped = false;
        let has_index_scoped = false;
        let dashed_name: []const u8 = "";
        let ua_name: []const u8 = "";
        let seen_any = false;
        let ti: usize = 0;
        while (ti < opt_s.len) {
            while (ti < opt_s.len && ccIsWs(opt_s[ti])) : (ti += 1) {}
            if (ti >= opt_s.len) break;
            const ts = ti;
            while (ti < opt_s.len && !ccIsWs(opt_s[ti])) : (ti += 1) {}
            const tok = opt_s[ts..ti];
            seen_any = true;
            if (std.ascii.eqlIgnoreCase(tok, "auto")) {
                is_auto = true;
                has_element_scoped = true;
                has_property_scoped = true;
                has_index_scoped = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "element-scoped")) {
                has_element_scoped = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "property-scoped")) {
                has_property_scoped = true;
                explicit_prop_scoped = true;
            } else if (std.ascii.eqlIgnoreCase(tok, "property-index-scoped")) {
                has_property_scoped = true;
                has_index_scoped = true;
            } else if (tok.len >= 2 && tok[0] == '-' && tok[1] == '-') {
                dashed_name = tok;
            } else if (tok.len >= 3 && ccStartsWithIgnoreCase(tok, "ua-")) {
                ua_name = tok;
            } else {
                return null;
            }
        }
        if (!seen_any) return null;
        const fnv_basis: u64 = ((0xcbf29ce4 as u64) << 32) | (0x84222325 as u64);
        const fnv_prime: u64 = 0x100000001b3;
        let h: u64 = fnv_basis;
        for (b of "random") {
            h ^= @as(u64, b);
            h *%= fnv_prime;
        }
        if (dashed_name.len > 0) {
            for (b of "--") {
                h ^= @as(u64, b);
                h *%= fnv_prime;
            }
            for (b of dashed_name) {
                h ^= @as(u64, b);
                h *%= fnv_prime;
            }
        }
        if (has_element_scoped) {
            const nid = qjsGetIntProp(cctx.ctx, el, "_nid", 0);
            for (b of "el:") {
                h ^= @as(u64, b);
                h *%= fnv_prime;
            }
            let x: u64 = @as(u64, @bitCast(@as(i64, nid)));
            let k: usize = 0;
            while (k < 8) : (k += 1) {
                h ^= x & 0xff;
                h *%= fnv_prime;
                x >>= 8;
            }
        }
        let eff_ua: []const u8 = "";
        if (ua_name.len > 0) {
            eff_ua = ua_name;
        } else {
            const raw_prop: []const u8 = owner_prop ?? "";
            const norm_prop: []const u8 = if (raw_prop.len > 8 && ccStartsWithIgnoreCase(raw_prop, "-webkit-")) raw_prop[8..] else raw_prop;
            if (has_index_scoped || (is_auto && !explicit_prop_scoped)) {
                eff_ua = unsafe { std.fmt.allocPrint(cctx.alloc, "ua-{s}-1", .{ norm_prop }) } catch "";
            } else if (has_property_scoped || (!has_element_scoped && dashed_name.len == 0)) {
                eff_ua = unsafe { std.fmt.allocPrint(cctx.alloc, "ua-{s}", .{ norm_prop }) } catch "";
            }
        }
        if (eff_ua.len > 0) {
            for (b of "ua:") {
                h ^= @as(u64, b);
                h *%= fnv_prime;
            }
            for (b of eff_ua) {
                h ^= @as(u64, b);
                h *%= fnv_prime;
            }
        }
        // SplitMix64 finalizer matching rwEvalRandomItemFn / rwEvalRandomFn
        h ^= h >> 30;
        h *%= ((0xbf58476d as u64) << 32) | (0x1ce4e5b9 as u64);
        h ^= h >> 27;
        h *%= ((0x94d049bb as u64) << 32) | (0x133111eb as u64);
        h ^= h >> 31;
        const r = @as(f64, @floatFromInt(h >> 11)) / 9007199254740992.0;
        if (r <= 0.0) {
            selected_idx = 0;
        } else if (r >= 1.0) {
            selected_idx = n - 1;
        } else {
            const raw_idx = @as(usize, @intFromFloat(@floor(r * @as(f64, @floatFromInt(n)))));
            selected_idx = if (raw_idx >= n) n - 1 else raw_idx;
        }
    }

    let chosen = ccTrim(parts.items[1 + selected_idx]);
    if (chosen.len >= 2 && chosen[0] == '{' && chosen[chosen.len - 1] == '}') {
        chosen = ccTrim(chosen[1 .. chosen.len - 1]);
    }
    if (chosen.len == 0) return null;
    if (hasVarOrEnvCall(chosen)) {
        return substituteVarsWithCascadeTainted(cctx, el, chosen, cascade, visited, cyclic_set, owner_prop, out_tainted);
    }
    return chosen;
}

fn substituteVarsWithCascade(
    cctx: CascadeCtx,
    el: JSValue,
    val: []const u8,
    cascade: *const CascadeData,
    visited: *ManagedStringMap<u8>,
    cyclic_set: *ManagedStringMap<u8>,
    owner_prop: ([]const u8)?,
): ([]const u8)? {
    return substituteVarsWithCascadeTainted(cctx, el, val, cascade, visited, cyclic_set, owner_prop, null);
}

fn substituteVarsWithCascadeTainted(
    cctx: CascadeCtx,
    el: JSValue,
    val: []const u8,
    cascade: *const CascadeData,
    visited: *ManagedStringMap<u8>,
    cyclic_set: *ManagedStringMap<u8>,
    owner_prop: ([]const u8)?,
    out_tainted: (*bool)?,
): ([]const u8)? {
    if (val.len == 0 || !hasVarOrEnvCall(val)) return val;
    let res = val;
    let guard: i32 = 0;
    let replacement: []const u8 = "";
    while (guard < 32) {
        guard += 1;
        const call_opt = findFirstVarCall(cctx.alloc, res);
        if (call_opt == null) break;
        const call = call_opt.?;
        let has_rep = false;
        replacement = "";

        if (call.is_random_item) {
            if (!call.has_fb) return null;
            if (ri_res := ccEvalRandomItemFn(cctx, el, call.name, cascade, visited, cyclic_set, owner_prop, out_tainted)) {
                replacement = ri_res;
                has_rep = true;
            } else {
                return null;
            }
        } else if (call.is_ident) {
            if (!call.has_fb) return null;
            if (ident_res := ccEvalIdentFn(cctx, el, call.name, cascade, visited, cyclic_set, owner_prop)) {
                replacement = ident_res;
                has_rep = true;
            } else {
                return null;
            }
        } else if (call.is_env) {
            if (!isValidEnvName(call.name)) return null;
            if (!call.has_fb) return null;
            const fb_trim = ccTrim(call.fb);
            replacement = if (call.start == 0 && call.end == res.len && fb_trim.len > 0) fb_trim else call.fb;
            has_rep = true;
        } else {
            const sub_vn_opt: ([]const u8)? = if (hasVarOrEnvCall(call.name))
                substituteVarsWithCascadeTainted(cctx, el, call.name, cascade, visited, cyclic_set, owner_prop, out_tainted)
            else
                call.name;
            if (sub_vn_opt == null) return null;
            const var_name = ccTrim(sub_vn_opt.?);
            if (ccStartsWith(var_name, "--") && var_name.len > 2) {
                if (start_depth := visited.get(var_name)) {
                    let si: usize = 0;
                    while (si < visited.slotCount()) : (si += 1) {
                        if (!visited.isOccupied(si)) continue;
                        if (visited.valueAt(si) >= start_depth) {
                            cyclic_set.put(visited.keyAt(si), 1) catch {};
                        }
                    }
                    return null;
                }
                let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                let sub_tainted = false;
                if (resolved := resolvePropCascadeFiltered(cctx, el, var_name, cascade, 2.0e9, 2000000000, visited, false, cyclic_set, &empty_skip, 1.0e12, -1.0e12, true, &sub_tainted)) {
                    replacement = resolved;
                    has_rep = true;
                    if (sub_tainted) {
                        if (ot := out_tainted) ot.* = true;
                    }
                }
            }
            if (!has_rep) {
                if (op := owner_prop) {
                    if (cyclic_set.contains(op)) {
                        if (hasVarOrEnvCall(res[call.end..])) {
                            * = substituteVarsWithCascadeTainted(cctx, el, res[call.end..], cascade, visited, cyclic_set, owner_prop, out_tainted);
                        }
                        return null;
                    }
                }
                if (!call.has_fb) {
                    if (hasVarOrEnvCall(res[call.end..])) {
                        * = substituteVarsWithCascadeTainted(cctx, el, res[call.end..], cascade, visited, cyclic_set, owner_prop, out_tainted);
                    }
                    return null;
                }
                const fb_trim = ccTrim(call.fb);
                const after_open_paren = call.start > 0 && res[call.start - 1] == '(';
                replacement = if (((call.start == 0 && call.end == res.len) || after_open_paren) && fb_trim.len > 0) fb_trim else call.fb;
                has_rep = true;
            }
        }

        if (has_rep && hasVarOrEnvCall(replacement)) {
            if (sub := substituteVarsWithCascadeTainted(cctx, el, replacement, cascade, visited, cyclic_set, owner_prop, out_tainted)) {
                replacement = sub;
            } else {
                return null;
            }
        }

        let need_pre = false;
        let need_post = false;
        if (replacement.len > 0) {
            if (call.start > 0 && ccIsIdentChar(res[call.start - 1]) && ccIsIdentChar(replacement[0])) {
                need_pre = true;
            }
            if (call.end < res.len) {
                const ac = res[call.end];
                const last_rep = replacement[replacement.len - 1];
                if ((ac == '%' || ccIsIdentChar(ac)) && (ccIsIdentChar(last_rep) || last_rep == '.')) {
                    need_post = true;
                }
            }
        }
        let next_buf = OwnedBytes.init(cctx.alloc);
        next_buf.appendSlice(res[0..call.start]) catch {};
        if (need_pre) next_buf.appendByte(' ') catch {};
        next_buf.appendSlice(replacement) catch {};
        if (need_post) next_buf.appendByte(' ') catch {};
        next_buf.appendSlice(res[call.end..]) catch {};
        res = next_buf.toOwnedSlice() catch "";
    }
    return res;
}

fn ccResolveAttrExpressionsDepth(
    cctx: CascadeCtx,
    el: JSValue,
    val: []const u8,
    cascade: *const CascadeData,
    visited: *ManagedStringMap<u8>,
    cyclic_set: *ManagedStringMap<u8>,
    owner_prop: ([]const u8)?,
    depth: i32,
    out_tainted: (*bool)?,
): ([]const u8)? {
    if (depth > 8) return val;
    if (!ccHasAttrCall(val)) return val;

    let out = OwnedBytes.init(cctx.alloc);
    let i: usize = 0;
    while (i < val.len) {
        let found: usize? = null;
        let k = i;
        while (k + 5 <= val.len) : (k += 1) {
            if (std.ascii.eqlIgnoreCase(val[k .. k + 5], "attr(") && (k == 0 || !ccIsIdentChar(val[k - 1]))) {
                found = k;
                break;
            }
        }
        if (found == null) {
            out.appendSlice(val[i..]) catch {};
            break;
        }
        const idx = found.?;
        out.appendSlice(val[i..idx]) catch {};
        let depth_p: i32 = 1;
        let j: usize = idx + 5;
        let in_quote: u8 = 0;
        while (j < val.len && depth_p > 0) {
            const c = val[j];
            if (in_quote != 0) {
                if (c == in_quote && j > 0 && val[j - 1] != '\\') in_quote = 0;
            } else if (c == '"' || c == '\'') {
                in_quote = c;
            } else if (c == '(') {
                depth_p += 1;
            } else if (c == ')') {
                depth_p -= 1;
            }
            j += 1;
        }
        if ((depth_p == 0 || j == val.len) && j > idx + 5) {
            let expr = val[idx..j];
            if (depth_p > 0) {
                let cbuf = OwnedBytes.init(cctx.alloc);
                cbuf.appendSlice(expr) catch {};
                let pi: i32 = 0;
                while (pi < depth_p) : (pi += 1) {
                    cbuf.appendByte(')') catch {};
                }
                expr = cbuf.toOwnedSlice() catch "";
            }
            const inner = expr[5 .. expr.len - 1];
            let comma_pos_opt: usize? = null;
            let pd: i32 = 0;
            let iq: u8 = 0;
            let ci: usize = 0;
            while (ci < inner.len) : (ci += 1) {
                const cc = inner[ci];
                if (iq != 0) {
                    if (cc == '\\' && ci + 1 < inner.len) {
                        ci += 1;
                        continue;
                    }
                    if (cc == iq) iq = 0;
                } else if (cc == '"' || cc == '\'') {
                    iq = cc;
                } else if (cc == '(') {
                    pd += 1;
                } else if (cc == ')') {
                    if (pd > 0) pd -= 1;
                } else if (cc == ',' && pd == 0) {
                    comma_pos_opt = ci;
                    break;
                }
            }
            const head_raw = ccTrim(if (cp := comma_pos_opt) inner[0..cp] else inner);
            const has_fb = comma_pos_opt != null;
            const fb_raw = if (cp := comma_pos_opt) inner[cp + 1 ..] else "";
            if (hasVarOrEnvCall(head_raw)) {
                const sub_head_opt = substituteVarsWithCascadeTainted(cctx, el, head_raw, cascade, visited, cyclic_set, owner_prop, out_tainted);
                if (sub_head_opt == null) return null;
                const sub_head = ccTrim(sub_head_opt.?);
                if (sub_head.len == 0 || ccHasTopLevelComma(sub_head)) return null;
                let ebuf = OwnedBytes.init(cctx.alloc);
                ebuf.appendSlice("attr(") catch {};
                ebuf.appendSlice(sub_head) catch {};
                if (has_fb) {
                    ebuf.appendByte(',') catch {};
                    ebuf.appendSlice(fb_raw) catch {};
                }
                ebuf.appendByte(')') catch {};
                expr = ebuf.toOwnedSlice() catch "";
            }

            const parsed = parseAttrExpr(expr);
            if (!parsed.is_valid) {
                return null;
            }

            let attr_val: ([]const u8)? = null;
            if (parsed.attr_name.len > 0 && qjsIsValidObj(el)) {
                const j_an = jsNewString(cctx.ctx, parsed.attr_name);
                defer JS_FreeValue(cctx.ctx, j_an);
                let attr_js = jsNull();
                const get_ns_fn = JS_GetPropertyStr(cctx.ctx, el, "getAttributeNS");
                if (jsIsException(get_ns_fn)) {
                    qjsClearException(cctx.ctx);
                    attr_js = qjsCallMethod1(cctx.ctx, el, "getAttribute", j_an);
                } else {
                    defer JS_FreeValue(cctx.ctx, get_ns_fn);
                    if (JS_IsFunction(cctx.ctx, get_ns_fn)) {
                        let ns_args: [2]JSValue = [jsNull(), j_an];
                        const r = JS_Call(cctx.ctx, get_ns_fn, el, 2, unsafe { @ptrCast(&ns_args[0]) });
                        if (jsIsException(r)) {
                            qjsClearException(cctx.ctx);
                            attr_js = jsNull();
                        } else {
                            attr_js = r;
                        }
                    } else {
                        attr_js = qjsCallMethod1(cctx.ctx, el, "getAttribute", j_an);
                    }
                }
                defer JS_FreeValue(cctx.ctx, attr_js);
                if (attr_js.tag == JS_TAG_STRING) {
                    attr_val = qjsToAllocStr(cctx.ctx, cctx.alloc, attr_js);
                }
            }

            const type_low = ccToLowerAlloc(cctx.alloc, ccTrim(parsed.type_name));
            const is_bare_or_raw = type_low.len == 0 || std.mem.eql(u8, type_low, "raw-string");
            const is_str_type = std.mem.eql(u8, type_low, "string") || std.mem.eql(u8, type_low, "type(<string>)");
            const is_num_type = std.mem.eql(u8, type_low, "number");
            const is_star_type = std.mem.eql(u8, type_low, "type(*)") || std.mem.eql(u8, type_low, "*");
            const is_custom_ident_type = std.mem.eql(u8, type_low, "type(<custom-ident>)") || std.mem.eql(u8, type_low, "<custom-ident>");

            if (is_num_type) {
                let ok_num = false;
                if (attr_val != null) {
                    const sub_num = ccTrim(attr_val.?);
                    if (sub_num.len > 0) {
                        if (fv := std.fmt.parseFloat(f64, sub_num) catch null) {
                            if (std.math.isFinite(fv)) {
                                ok_num = true;
                                if (ot := out_tainted) ot.* = true;
                                out.appendSlice(sub_num) catch {};
                            }
                        }
                    }
                }
                if (!ok_num) {
                    if (parsed.fallback != null) {
                        const fb_res = ccResolveAttrExpressionsDepth(cctx, el, parsed.fallback.?, cascade, visited, cyclic_set, owner_prop, depth + 1, out_tainted);
                        if (fb_res == null) return null;
                        out.appendSlice(fb_res.?) catch {};
                    } else {
                        return null;
                    }
                }
            } else if (is_bare_or_raw || is_str_type) {
                if (attr_val != null) {
                    if (ot := out_tainted) ot.* = true;
                    const t_av = ccTrim(attr_val.?);
                    if (is_str_type && t_av.len >= 2 && ((t_av[0] == '"' && t_av[t_av.len - 1] == '"') || (t_av[0] == '\'' && t_av[t_av.len - 1] == '\''))) {
                        out.appendSlice(t_av) catch {};
                    } else {
                        out.appendSlice(ccQuoteCssString(cctx.alloc, attr_val.?)) catch {};
                    }
                } else if (parsed.fallback != null) {
                    const fb_res = ccResolveAttrExpressionsDepth(cctx, el, parsed.fallback.?, cascade, visited, cyclic_set, owner_prop, depth + 1, out_tainted);
                    if (fb_res == null) return null;
                    out.appendSlice(fb_res.?) catch {};
                } else {
                    if (ot := out_tainted) ot.* = true;
                    out.appendSlice("\"\"") catch {};
                }
            } else if (is_star_type || is_custom_ident_type) {
                let use_fb = false;
                if (attr_val != null) {
                    let sub_av = ccTrim(attr_val.?);
                    if (hasVarOrEnvCall(sub_av)) {
                        const sub_opt = substituteVarsWithCascadeTainted(cctx, el, sub_av, cascade, visited, cyclic_set, owner_prop, out_tainted);
                        if (sub_opt == null) {
                            if (op := owner_prop) {
                                if (cyclic_set.contains(op)) return null;
                            }
                            use_fb = true;
                        } else {
                            sub_av = ccTrim(sub_opt.?);
                        }
                    }
                    if (!use_fb && ccHasAttrCall(sub_av)) {
                        const sub_a = ccResolveAttrExpressionsDepth(cctx, el, sub_av, cascade, visited, cyclic_set, owner_prop, depth + 1, out_tainted);
                        if (sub_a == null) {
                            if (op := owner_prop) {
                                if (cyclic_set.contains(op)) return null;
                            }
                            use_fb = true;
                        } else {
                            sub_av = ccTrim(sub_a.?);
                        }
                    }
                    if (!use_fb) {
                        if (is_custom_ident_type && !ccIsValidCustomIdent(sub_av)) {
                            use_fb = true;
                        } else {
                            if (ot := out_tainted) ot.* = true;
                            out.appendSlice(sub_av) catch {};
                        }
                    }
                } else {
                    use_fb = true;
                }
                if (use_fb) {
                    if (parsed.fallback != null) {
                        const fb_res = ccResolveAttrExpressionsDepth(cctx, el, parsed.fallback.?, cascade, visited, cyclic_set, owner_prop, depth + 1, out_tainted);
                        if (fb_res == null) return null;
                        out.appendSlice(fb_res.?) catch {};
                    } else {
                        return null;
                    }
                }
            } else {
                const repl_raw = evaluateCssAttr(expr, attr_val);
                if (repl_raw.len == 0 && parsed.fallback == null) {
                    return null;
                }
                if (attr_val != null && repl_raw.len > 0) {
                    if (ot := out_tainted) ot.* = true;
                }
                if (repl_raw.len >= 5 && !std.mem.eql(u8, repl_raw, expr) && ccHasAttrCall(repl_raw)) {
                    const rec_opt = ccResolveAttrExpressionsDepth(cctx, el, repl_raw, cascade, visited, cyclic_set, owner_prop, depth + 1, out_tainted);
                    if (rec_opt == null) return null;
                    out.appendSlice(rec_opt.?) catch {};
                } else {
                    out.appendSlice(repl_raw) catch {};
                }
            }
            i = j;
        } else {
            out.appendSlice(val[idx..j]) catch {};
            i = j;
        }
    }
    return out.toOwnedSlice() catch "";
}

fn ccResolveAttrExpressions(
    cctx: CascadeCtx,
    el: JSValue,
    val: []const u8,
    cascade: *const CascadeData,
    visited: *ManagedStringMap<u8>,
    cyclic_set: *ManagedStringMap<u8>,
    owner_prop: ([]const u8)?,
    out_tainted: (*bool)?,
): ([]const u8)? {
    return ccResolveAttrExpressionsDepth(cctx, el, val, cascade, visited, cyclic_set, owner_prop, 0, out_tainted);
}

fn ccResolveDeclValue(
    cctx: CascadeCtx,
    el: JSValue,
    raw_val: []const u8,
    is_custom: bool,
    prop: []const u8,
    reg_opt: RegPropInfo?,
    cascade: *const CascadeData,
    visited: *ManagedStringMap<u8>,
    cyclic_set: *ManagedStringMap<u8>,
    out_tainted: *bool,
): ([]const u8)? {
    const owner_p: ([]const u8)? = if (is_custom) prop else null;
    const attr_opt = ccResolveAttrExpressions(cctx, el, raw_val, cascade, visited, cyclic_set, owner_p, out_tainted);
    if (attr_opt == null) {
        if (is_custom && reg_opt == null) return null;
        if (is_custom && reg_opt != null) {
            const syn_t = ccTrim(reg_opt.?.syntax);
            if (syn_t.len == 0 || std.mem.eql(u8, syn_t, "*")) return "";
        }
        return "unset";
    }
    const step1 = attr_opt.?;
    if (hasVarOrEnvCall(step1)) {
        const sub_opt = substituteVarsWithCascadeTainted(cctx, el, step1, cascade, visited, cyclic_set, owner_p, out_tainted);
        if (sub_opt == null) {
            if (is_custom && reg_opt == null) return null;
            if (is_custom && reg_opt != null) {
                const syn_t = ccTrim(reg_opt.?.syntax);
                if (syn_t.len == 0 || std.mem.eql(u8, syn_t, "*")) return "";
            }
            return "unset";
        }
        const sub0 = sub_opt.?;
        let sub_final: []const u8 = sub0;
        if (ccHasAttrCall(sub0)) {
            const sub_attr = ccResolveAttrExpressions(cctx, el, sub0, cascade, visited, cyclic_set, owner_p, out_tainted);
            if (sub_attr == null) {
                if (is_custom && reg_opt == null) return null;
                if (is_custom && reg_opt != null) {
                    const syn_t = ccTrim(reg_opt.?.syntax);
                    if (syn_t.len == 0 || std.mem.eql(u8, syn_t, "*")) return "";
                }
                sub_final = "unset";
            } else {
                sub_final = sub_attr.?;
            }
        }
        if (is_custom && reg_opt != null) {
            const sub_r = if (ccHasInheritCall(sub_final)) ccResolveInheritCalls(cctx, el, sub_final, cascade, 0) else sub_final;
            const syn_t = ccTrim(reg_opt.?.syntax);
            const sub_low = ccToLowerAlloc(cctx.alloc, ccTrim(sub_r));
            if (syn_t.len > 0 && !std.mem.eql(u8, syn_t, "*") && !isWideKw(sub_low) && !ccHasRandomFuncCall(sub_r) && !checkValidRegisteredPropValue(cctx, reg_opt.?.syntax, sub_r, false)) {
                return "unset";
            }
            return sub_r;
        }
        return sub_final;
    }
    if (is_custom && reg_opt != null) {
        const step2 = if (ccHasInheritCall(step1)) ccResolveInheritCalls(cctx, el, step1, cascade, 0) else step1;
        const syn_t = ccTrim(reg_opt.?.syntax);
        const val_low = ccToLowerAlloc(cctx.alloc, ccTrim(step2));
        if (syn_t.len > 0 && !std.mem.eql(u8, syn_t, "*") && !isWideKw(val_low) && !ccHasRandomFuncCall(step2) && !checkValidRegisteredPropValue(cctx, reg_opt.?.syntax, step2, false)) {
            return "unset";
        }
        return step2;
    }
    return step1;
}

fn resolvePropCascade(
    cctx: CascadeCtx,
    el: JSValue,
    prop: []const u8,
    cascade: *const CascadeData,
    max_layer_order: f64,
    max_rule_order: i32,
    visited: *ManagedStringMap<u8>,
    is_inherited_walk: bool,
    cyclic_set: *ManagedStringMap<u8>,
    skip_decls: *const ManagedStringMap<u8>,
): ([]const u8)? {
    return resolvePropCascadeFiltered(cctx, el, prop, cascade, max_layer_order, max_rule_order, visited, is_inherited_walk, cyclic_set, skip_decls, 1.0e12, -1.0e12, true, null);
}

fn resolvePropCascadeFiltered(
    cctx: CascadeCtx,
    el: JSValue,
    prop: []const u8,
    cascade: *const CascadeData,
    max_layer_order: f64,
    max_rule_order: i32,
    visited: *ManagedStringMap<u8>,
    is_inherited_walk: bool,
    cyclic_set: *ManagedStringMap<u8>,
    skip_decls: *const ManagedStringMap<u8>,
    norm_lt: f64,
    imp_gt: f64,
    allow_imp: bool,
    out_tainted: (*bool)?,
): ([]const u8)? {
    if (qjsGetIntProp(cctx.ctx, el, "nodeType", 0) != 1) return null;
    const is_custom = ccStartsWith(prop, "--");
    let pushed_visited = false;
    if (is_custom && !is_inherited_walk) {
        if (visited.contains(prop)) return null;
        const depth: u8 = @as(u8, @intCast(@min(visited.count() + 1, 255)));
        visited.put(prop, depth) catch {};
        pushed_visited = true;
    }
    defer {
        if (pushed_visited) * = visited.remove(prop);
    }

    const reg_opt = if (is_custom) getRegisteredPropertyInfo(cctx, prop, cascade) else null;
    const d_opt = findWinningDeclFiltered(cctx, el, prop, cascade, max_layer_order, max_rule_order, skip_decls, norm_lt, imp_gt, allow_imp);

    if (d_opt == null) {
        if (is_custom) {
            if (reg := reg_opt) {
                if (!reg.inherits) {
                    const init_opt: ([]const u8)? = if (reg.has_initial) reg.initial_value else null;
                    return canonicalizeRegisteredPropVal(cctx, el, prop, reg_opt, init_opt, cascade, visited, cyclic_set);
                }
            }
            const parent = getParentEl(cctx.ctx, el);
            defer JS_FreeValue(cctx.ctx, parent);
            if (qjsGetIntProp(cctx.ctx, parent, "nodeType", 0) == 1) {
                let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                return resolvePropCascade(cctx, parent, prop, cascade, 2.0e9, 2000000000, visited, true, cyclic_set, &empty_skip);
            }
            const init_opt: ([]const u8)? = if (reg_opt != null && reg_opt.?.has_initial) reg_opt.?.initial_value else null;
            return canonicalizeRegisteredPropVal(cctx, el, prop, reg_opt, init_opt, cascade, visited, cyclic_set);
        }
        if (isInheritedStdProp(prop)) {
            const parent = getParentEl(cctx.ctx, el);
            defer JS_FreeValue(cctx.ctx, parent);
            if (qjsGetIntProp(cctx.ctx, parent, "nodeType", 0) == 1) {
                let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                if (pv := resolvePropCascade(cctx, parent, prop, cascade, 2.0e9, 2000000000, visited, true, cyclic_set, &empty_skip)) {
                    return pv;
                }
            }
        }
        return getStdInitialValue(prop);
    }

    const d = d_opt.?;
    let prop_tainted = false;
    const val_opt = ccResolveDeclValue(cctx, el, d.value, is_custom, prop, reg_opt, cascade, visited, cyclic_set, &prop_tainted);
    if (val_opt == null) return null;
    if (prop_tainted) {
        if (ot := out_tainted) ot.* = true;
    }
    let val = val_opt.?;
    if (!is_custom && prop_tainted && ccHasUrlOrImageSetFunc(val)) {
        if (isInheritedStdProp(prop)) {
            const parent = getParentEl(cctx.ctx, el);
            defer JS_FreeValue(cctx.ctx, parent);
            if (qjsGetIntProp(cctx.ctx, parent, "nodeType", 0) == 1) {
                let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                return resolvePropCascade(cctx, parent, prop, cascade, 2.0e9, 2000000000, visited, true, cyclic_set, &empty_skip);
            }
        }
        return getStdInitialValue(prop);
    }

    const low = ccToLowerAlloc(cctx.alloc, ccTrim(val));
    if (isWideKw(low)) {
        if (std.mem.eql(u8, low, "initial")) {
            if (is_custom) {
                const init_opt: ([]const u8)? = if (reg_opt != null && reg_opt.?.has_initial) reg_opt.?.initial_value else null;
                return canonicalizeRegisteredPropVal(cctx, el, prop, reg_opt, init_opt, cascade, visited, cyclic_set);
            }
            return getStdInitialValue(prop);
        }
        if (std.mem.eql(u8, low, "inherit")) {
            const parent = getParentEl(cctx.ctx, el);
            defer JS_FreeValue(cctx.ctx, parent);
            if (qjsGetIntProp(cctx.ctx, parent, "nodeType", 0) == 1) {
                let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                return resolvePropCascade(cctx, parent, prop, cascade, 2.0e9, 2000000000, visited, true, cyclic_set, &empty_skip);
            }
            if (is_custom) {
                const init_opt: ([]const u8)? = if (reg_opt != null && reg_opt.?.has_initial) reg_opt.?.initial_value else null;
                return canonicalizeRegisteredPropVal(cctx, el, prop, reg_opt, init_opt, cascade, visited, cyclic_set);
            }
            return getStdInitialValue(prop);
        }
        if (std.mem.eql(u8, low, "unset")) {
            if (is_custom) {
                if (reg_opt != null && !reg_opt.?.inherits) {
                    const init_opt: ([]const u8)? = if (reg_opt.?.has_initial) reg_opt.?.initial_value else null;
                    return canonicalizeRegisteredPropVal(cctx, el, prop, reg_opt, init_opt, cascade, visited, cyclic_set);
                }
                const parent = getParentEl(cctx.ctx, el);
                defer JS_FreeValue(cctx.ctx, parent);
                if (qjsGetIntProp(cctx.ctx, parent, "nodeType", 0) == 1) {
                    let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                    return resolvePropCascade(cctx, parent, prop, cascade, 2.0e9, 2000000000, visited, true, cyclic_set, &empty_skip);
                }
                const init_opt: ([]const u8)? = if (reg_opt != null && reg_opt.?.has_initial) reg_opt.?.initial_value else null;
                return canonicalizeRegisteredPropVal(cctx, el, prop, reg_opt, init_opt, cascade, visited, cyclic_set);
            }
            if (isInheritedStdProp(prop)) {
                const parent = getParentEl(cctx.ctx, el);
                defer JS_FreeValue(cctx.ctx, parent);
                if (qjsGetIntProp(cctx.ctx, parent, "nodeType", 0) == 1) {
                    let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                    return resolvePropCascade(cctx, parent, prop, cascade, 2.0e9, 2000000000, visited, true, cyclic_set, &empty_skip);
                }
            }
            return getStdInitialValue(prop);
        }
        if (std.mem.eql(u8, low, "revert")) {
            if (is_custom) {
                if (reg_opt != null && !reg_opt.?.inherits) {
                    const init_opt: ([]const u8)? = if (reg_opt.?.has_initial) reg_opt.?.initial_value else null;
                    return canonicalizeRegisteredPropVal(cctx, el, prop, reg_opt, init_opt, cascade, visited, cyclic_set);
                }
                const parent = getParentEl(cctx.ctx, el);
                defer JS_FreeValue(cctx.ctx, parent);
                if (qjsGetIntProp(cctx.ctx, parent, "nodeType", 0) == 1) {
                    let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                    return resolvePropCascade(cctx, parent, prop, cascade, 2.0e9, 2000000000, visited, true, cyclic_set, &empty_skip);
                }
                const init_opt: ([]const u8)? = if (reg_opt != null && reg_opt.?.has_initial) reg_opt.?.initial_value else null;
                return canonicalizeRegisteredPropVal(cctx, el, prop, reg_opt, init_opt, cascade, visited, cyclic_set);
            }
            return getUaDefaultValue(cctx, el, prop);
        }
        if (std.mem.eql(u8, low, "revert-layer")) {
            let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
            const d_imp = std.mem.eql(u8, d.priority, "important");
            if (d_imp) {
                const next_imp_gt = @max(imp_gt, d.layer_order);
                return resolvePropCascadeFiltered(cctx, el, prop, cascade, max_layer_order, max_rule_order, visited, true, cyclic_set, &empty_skip, norm_lt, next_imp_gt, true, out_tainted);
            } else {
                const next_norm_lt = @min(norm_lt, d.layer_order);
                return resolvePropCascadeFiltered(cctx, el, prop, cascade, max_layer_order, max_rule_order, visited, true, cyclic_set, &empty_skip, next_norm_lt, imp_gt, false, out_tainted);
            }
        }
        if (std.mem.eql(u8, low, "revert-rule")) {
            if (d.layer_order >= 2.0e9) {
                return resolvePropCascadeFiltered(cctx, el, prop, cascade, 1.0e9, 2000000000, visited, true, cyclic_set, skip_decls, norm_lt, imp_gt, allow_imp, out_tainted);
            }
            let next_skip = ManagedStringMap<u8>.init(cctx.alloc);
            let si: usize = 0;
            while (si < skip_decls.slotCount()) : (si += 1) {
                if (!skip_decls.isOccupied(si)) continue;
                next_skip.put(skip_decls.keyAt(si), 1) catch {};
            }
            next_skip.put(makeDeclKey(cctx.alloc, d), 1) catch {};
            return resolvePropCascadeFiltered(cctx, el, prop, cascade, max_layer_order, max_rule_order, visited, true, cyclic_set, &next_skip, norm_lt, imp_gt, allow_imp, out_tainted);
        }
    }

    if (d.from_shorthand.len > 0) {
        const sh_val = ccTrim(val);
        let lh_val: ([]const u8)? = null;
        if (sh_val.len > 0 && qjsCallGlobalBoolStr2(cctx.ctx, cctx.global_obj, "__capsurf_isValidCssValue", d.from_shorthand, sh_val)) {
            const norm_sh = qjsCallGlobalStr2(cctx.ctx, cctx.alloc, cctx.global_obj, "__capsurf_normalizeCssSpecifiedValue", d.from_shorthand, sh_val) ?? sh_val;
            const exp_fn = JS_GetPropertyStr(cctx.ctx, cctx.global_obj, "__capsurf_expandCssShorthand");
            defer JS_FreeValue(cctx.ctx, exp_fn);
            if (JS_IsFunction(cctx.ctx, exp_fn)) {
                const jsh = jsNewString(cctx.ctx, d.from_shorthand);
                const jnv = jsNewString(cctx.ctx, norm_sh);
                defer JS_FreeValue(cctx.ctx, jsh);
                defer JS_FreeValue(cctx.ctx, jnv);
                let e_args: [2]JSValue = [jsh, jnv];
                const expanded = JS_Call(cctx.ctx, exp_fn, cctx.global_obj, 2, unsafe { @ptrCast(&e_args[0]) });
                defer JS_FreeValue(cctx.ctx, expanded);
                if (!jsIsException(expanded) && JS_IsArray(expanded)) {
                    const elen = qjsGetIntProp(cctx.ctx, expanded, "length", 0);
                    let ei: i32 = 0;
                    while (ei < elen) : (ei += 1) {
                        const pair = JS_GetPropertyUint32(cctx.ctx, expanded, @as(u32, @intCast(ei)));
                        defer JS_FreeValue(cctx.ctx, pair);
                        if (qjsIsValidObj(pair)) {
                            const k_js = JS_GetPropertyUint32(cctx.ctx, pair, 0);
                            defer JS_FreeValue(cctx.ctx, k_js);
                            if (k_str := qjsToAllocStr(cctx.ctx, cctx.alloc, k_js)) {
                                if (std.mem.eql(u8, k_str, prop)) {
                                    const v_js = JS_GetPropertyUint32(cctx.ctx, pair, 1);
                                    defer JS_FreeValue(cctx.ctx, v_js);
                                    lh_val = qjsToAllocStr(cctx.ctx, cctx.alloc, v_js);
                                    break;
                                }
                            }
                        }
                    }
                } else if (jsIsException(expanded)) {
                    qjsClearException(cctx.ctx);
                }
            }
        }
        if (lh_val == null) {
            if (isInheritedStdProp(prop)) {
                const parent = getParentEl(cctx.ctx, el);
                defer JS_FreeValue(cctx.ctx, parent);
                if (qjsGetIntProp(cctx.ctx, parent, "nodeType", 0) == 1) {
                    let empty_skip = ManagedStringMap<u8>.init(cctx.alloc);
                    return resolvePropCascade(cctx, parent, prop, cascade, 2.0e9, 2000000000, visited, true, cyclic_set, &empty_skip);
                }
            }
            return getStdInitialValue(prop);
        }
        val = lh_val.?;
    }

    if (!is_custom && isAdvColorPropName(prop)) {
        val = resolveSystemColorForEl(cctx, el, val, cascade);
    }
    if (is_custom) {
        return canonicalizeRegisteredPropVal(cctx, el, prop, reg_opt, val, cascade, visited, cyclic_set);
    }
    let out_buf = OwnedBytes.init(cctx.alloc);
    out_buf.appendSlice(val) catch {};
    return out_buf.toOwnedSlice() catch null;
}

// =========================================================================
// 13. Advanced Color / Authored Cascade Detection
// =========================================================================

fn hasAdvColorOrAtRule(s: []const u8): bool {
    if (s.len == 0) return false;
    if (hasAnySysColorWord(s)) return true;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (c == '@') {
            if (ccStartsWithIgnoreCase(s[i..], "@layer") ||
                ccStartsWithIgnoreCase(s[i..], "@property") ||
                ccStartsWithIgnoreCase(s[i..], "@namespace")) {
                return true;
            }
        } else if (c == 'c' || c == 'C') {
            if ((ccStartsWithIgnoreCase(s[i..], "color-mix(") || ccStartsWithIgnoreCase(s[i..], "contrast-color(")) &&
                (i == 0 || !ccIsIdentChar(s[i - 1]))) {
                return true;
            }
        } else if (c == 'l' || c == 'L') {
            if (ccStartsWithIgnoreCase(s[i..], "light-dark(") && (i == 0 || !ccIsIdentChar(s[i - 1]))) {
                return true;
            }
        } else if (c == 'f' || c == 'F') {
            if (i + 5 <= s.len && ccStartsWithIgnoreCase(s[i..], "from") &&
                (i == 0 || !ccIsIdentChar(s[i - 1])) && ccIsWs(s[i + 4])) {
                return true;
            }
        }
    }
    return false;
}

fn checkDocAdvColorCache(cctx: CascadeCtx, el: JSValue, is_color_only: bool): bool {
    const doc = getDocForEl(cctx, el);
    defer JS_FreeValue(cctx.ctx, doc);
    if (!qjsIsValidObj(doc)) return false;

    const qsa_fn = JS_GetPropertyStr(cctx.ctx, doc, "querySelectorAll");
    const has_qsa = JS_IsFunction(cctx.ctx, qsa_fn);
    JS_FreeValue(cctx.ctx, qsa_fn);
    if (!has_qsa) return false;

    const inline_only = qjsGetFloatProp(cctx.ctx, cctx.global_obj, "__capsurf_inlineStyleEpoch", 0.0);
    const tree_de = qjsGetFloatProp(cctx.ctx, cctx.global_obj, "__capsurf_domMutationEpoch", 0.0) - inline_only;
    const sheet_ce = qjsGetFloatProp(cctx.ctx, cctx.global_obj, "__capsurf_cssom_epoch", 0.0) - inline_only;

    const cache = JS_GetPropertyStr(cctx.ctx, doc, "_advColorStyleCache");
    defer JS_FreeValue(cctx.ctx, cache);
    if (qjsIsValidObj(cache)) {
        const c_tree = qjsGetFloatProp(cctx.ctx, cache, "treeDe", -1.0e18);
        const c_sheet = qjsGetFloatProp(cctx.ctx, cache, "sheetCe", -1.0e18);
        if (c_tree == tree_de && c_sheet == sheet_ce) {
            const has_adv_v = JS_GetPropertyStr(cctx.ctx, cache, "hasAdv");
            const has_cc_v = JS_GetPropertyStr(cctx.ctx, cache, "hasCurrentColor");
            const has_adv = JS_ToBool(cctx.ctx, has_adv_v) > 0;
            const has_cc = JS_ToBool(cctx.ctx, has_cc_v) > 0;
            JS_FreeValue(cctx.ctx, has_adv_v);
            JS_FreeValue(cctx.ctx, has_cc_v);
            return has_adv || (is_color_only && has_cc);
        }
    }

    let has_adv = false;
    let has_cc = false;
    const j_style = jsNewString(cctx.ctx, "style, link");
    const styles = qjsCallMethod1(cctx.ctx, doc, "querySelectorAll", j_style);
    JS_FreeValue(cctx.ctx, j_style);
    defer JS_FreeValue(cctx.ctx, styles);

    if (qjsIsValidObj(styles)) {
        const slen = qjsGetIntProp(cctx.ctx, styles, "length", 0);
        let i: i32 = 0;
        while (i < slen) : (i += 1) {
            const st = JS_GetPropertyUint32(cctx.ctx, styles, @as(u32, @intCast(i)));
            defer JS_FreeValue(cctx.ctx, st);
            const tag_s = qjsGetStrProp(cctx.ctx, cctx.alloc, st, "tagName") ?? "";
            let txt: []const u8 = "";
            if (std.ascii.eqlIgnoreCase(tag_s, "link")) {
                const j_rel = jsNewString(cctx.ctx, "rel");
                const rel_v = qjsCallMethod1(cctx.ctx, st, "getAttribute", j_rel);
                JS_FreeValue(cctx.ctx, j_rel);
                const rel_s = qjsToAllocStr(cctx.ctx, cctx.alloc, rel_v) ?? "";
                JS_FreeValue(cctx.ctx, rel_v);
                if (!ccHasRelStylesheet(rel_s)) continue;
                const sh = JS_GetPropertyStr(cctx.ctx, st, "sheet");
                defer JS_FreeValue(cctx.ctx, sh);
                if (!qjsIsValidObj(sh)) continue;
                const dis = JS_GetPropertyStr(cctx.ctx, sh, "disabled");
                const is_dis = !qjsIsNullOrUndef(dis) && JS_ToBool(cctx.ctx, dis) > 0;
                JS_FreeValue(cctx.ctx, dis);
                if (is_dis) continue;
                txt = qjsGetStrProp(cctx.ctx, cctx.alloc, sh, "_cascadeCssText") ?? "";
                if (txt.len == 0) {
                    txt = qjsGetStrProp(cctx.ctx, cctx.alloc, sh, "_preloadedCssText") ?? "";
                }
            } else {
                txt = qjsGetStrProp(cctx.ctx, cctx.alloc, st, "textContent") ?? "";
            }
            if (hasVarOrEnvCall(txt) || hasAdvColorOrAtRule(txt) ||
                ccContainsIgnoreCaseWord(txt, "revert-rule") || ccContainsIgnoreCaseWord(txt, "revert-layer")) {
                has_adv = true;
                break;
            }
            if (!has_cc && ccContainsIgnoreCaseWord(txt, "currentcolor")) {
                has_cc = true;
            }
        }
    }

    const new_cache = JS_NewObject(cctx.ctx);
    * = JS_SetPropertyStr(cctx.ctx, new_cache, "treeDe", jsFloat(tree_de));
    * = JS_SetPropertyStr(cctx.ctx, new_cache, "sheetCe", jsFloat(sheet_ce));
    * = JS_SetPropertyStr(cctx.ctx, new_cache, "hasAdv", jsBool(has_adv));
    * = JS_SetPropertyStr(cctx.ctx, new_cache, "hasCurrentColor", jsBool(has_cc));
    * = JS_SetPropertyStr(cctx.ctx, doc, "_advColorStyleCache", new_cache);

    return has_adv || (is_color_only && has_cc);
}

// =========================================================================
// 14. JS Serialization for __capsurf_collectDocCascadeData
// =========================================================================

fn cascadeDataToJs(cctx: CascadeCtx, data: *const CascadeData): JSValue {
    const out = JS_NewObject(cctx.ctx);
    const rules_arr = JS_NewArray(cctx.ctx);
    let ri: u32 = 0;
    for (r of data.rules.items) {
        const r_obj = JS_NewObject(cctx.ctx);
        * = JS_SetPropertyStr(cctx.ctx, r_obj, "selectorText", jsNewString(cctx.ctx, r.selector_text));
        * = JS_SetPropertyStr(cctx.ctx, r_obj, "layerOrder", jsFloat(r.layer_order));
        * = JS_SetPropertyStr(cctx.ctx, r_obj, "ruleOrder", jsInt(r.rule_order));

        let decls_map = JS_Eval(cctx.ctx, "new Map()", 9, "<decls>", 0);
        if (jsIsException(decls_map)) {
            qjsClearException(cctx.ctx);
            decls_map = JS_NewObject(cctx.ctx);
        } else {
            const set_fn = JS_GetPropertyStr(cctx.ctx, decls_map, "set");
            defer JS_FreeValue(cctx.ctx, set_fn);
            if (JS_IsFunction(cctx.ctx, set_fn)) {
                let si: usize = 0;
                while (si < r.decls.slotCount()) : (si += 1) {
                    if (!r.decls.isOccupied(si)) continue;
                    const dv = r.decls.valueAt(si);
                    const d_obj = JS_NewObject(cctx.ctx);
                    * = JS_SetPropertyStr(cctx.ctx, d_obj, "value", jsNewString(cctx.ctx, dv.value));
                    * = JS_SetPropertyStr(cctx.ctx, d_obj, "priority", jsNewString(cctx.ctx, dv.priority));
                    * = JS_SetPropertyStr(cctx.ctx, d_obj, "seq", jsInt(dv.seq));
                    const jk = jsNewString(cctx.ctx, r.decls.keyAt(si));
                    let args: [2]JSValue = [jk, d_obj];
                    const res = JS_Call(cctx.ctx, set_fn, decls_map, 2, unsafe { @ptrCast(&args[0]) });
                    JS_FreeValue(cctx.ctx, res);
                    JS_FreeValue(cctx.ctx, jk);
                    JS_FreeValue(cctx.ctx, d_obj);
                }
            }
        }
        * = JS_SetPropertyStr(cctx.ctx, r_obj, "decls", decls_map);
        const ns_js = nsMapToJs(cctx, r.ns_map);
        * = JS_SetPropertyStr(cctx.ctx, r_obj, "nsMap", JS_DupValue(cctx.ctx, ns_js));
        * = JS_SetPropertyUint32(cctx.ctx, rules_arr, ri, r_obj);
        ri += 1;
    }
    * = JS_SetPropertyStr(cctx.ctx, out, "rules", rules_arr);

    let reg_obj = JS_Eval(cctx.ctx, "Object.create(null)", 19, "<regprops>", 0);
    if (jsIsException(reg_obj)) {
        qjsClearException(cctx.ctx);
        reg_obj = JS_NewObject(cctx.ctx);
    }
    let rsi: usize = 0;
    while (rsi < data.reg_props.slotCount()) : (rsi += 1) {
        if (!data.reg_props.isOccupied(rsi)) continue;
        const rv = data.reg_props.valueAt(rsi);
        const k_slice = data.reg_props.keyAt(rsi);
        const p_obj = JS_NewObject(cctx.ctx);
        * = JS_SetPropertyStr(cctx.ctx, p_obj, "name", jsNewString(cctx.ctx, rv.name));
        * = JS_SetPropertyStr(cctx.ctx, p_obj, "syntax", jsNewString(cctx.ctx, rv.syntax));
        if (rv.has_initial) {
            * = JS_SetPropertyStr(cctx.ctx, p_obj, "initialValue", jsNewString(cctx.ctx, rv.initial_value));
        } else {
            * = JS_SetPropertyStr(cctx.ctx, p_obj, "initialValue", jsNull());
        }
        * = JS_SetPropertyStr(cctx.ctx, p_obj, "inherits", jsBool(rv.inherits));
        const key_z = unsafe { cctx.alloc.allocSentinel(u8, k_slice.len, 0) } catch continue; // arena-scoped
        @memcpy(key_z, k_slice);
        * = JS_SetPropertyStr(cctx.ctx, reg_obj, key_z.ptr, p_obj);
    }
    * = JS_SetPropertyStr(cctx.ctx, out, "regProps", reg_obj);
    * = JS_SetPropertyStr(cctx.ctx, out, "hasNamespace", jsBool(data.has_namespace));
    return out;
}

// =========================================================================
// 15. QJS Entrypoints
// =========================================================================

@c fn qjs_resolveCssVars(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const el = unsafe { argv[0] };
    const val = unsafe { argv[1] };
    if (val.tag != JS_TAG_STRING) return JS_DupValue(ctx, val);

    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return JS_DupValue(ctx, val);
    defer JS_FreeCString(ctx, ptr);
    const val_s = unsafe { ptr.?[0..len] };
    if (val_s.len == 0 || !hasVarOrEnvCall(val_s)) return JS_DupValue(ctx, val);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    let cctx = CascadeCtx{
        ctx: ctx,
        global_obj: JS_GetGlobalObject(ctx),
        alloc: alloc,
    };
    defer JS_FreeValue(ctx, cctx.global_obj);

    let cascade = collectDocCascadeData(cctx, el);
    defer freeCascadeNsJsObjs(cctx, &cascade);

    let vset = ManagedStringMap<u8>.init(alloc);
    let cset = ManagedStringMap<u8>.init(alloc);
    const out_opt = substituteVarsWithCascade(cctx, el, val_s, &cascade, &vset, &cset, null);
    if (out := out_opt) {
        return jsNewString(ctx, out);
    }
    return jsNewString(ctx, "");
}

@c fn qjs_resolveWithCascadeIfNeeded(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 3) return jsUndefined();
    const el = unsafe { argv[0] };
    const prop_js = unsafe { argv[1] };
    const val_js = unsafe { argv[2] };

    if (qjsGetIntProp(ctx, el, "nodeType", 0) != 1) return JS_DupValue(ctx, val_js);

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    let p_len: usize = 0;
    const p_ptr = JS_ToCStringLen2(ctx, &p_len, prop_js, 0);
    if (p_ptr == null) return JS_DupValue(ctx, val_js);
    defer JS_FreeCString(ctx, p_ptr);
    const prop = unsafe { alloc.dupe(u8, p_ptr.?[0..p_len]) } catch return JS_DupValue(ctx, val_js); // arena-scoped

    const val_is_str = val_js.tag == JS_TAG_STRING;
    const val_s = if (val_is_str) (qjsToAllocStr(ctx, alloc, val_js) ?? "") else "";
    const low = if (val_is_str) ccToLowerAlloc(alloc, ccTrim(val_s)) else "";
    const is_custom = ccStartsWith(prop, "--");

    const has_special_val = val_is_str && (hasVarOrEnvCall(val_s) || std.mem.eql(u8, low, "revert-layer") || std.mem.eql(u8, low, "revert-rule"));

    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);
    let cctx = CascadeCtx{ ctx: ctx, global_obj: g_obj, alloc: alloc };

    if (!has_special_val && JS_ToBool(ctx, val_js) > 0) {
        if (qjsCallGlobalBool1(ctx, g_obj, "__capsurf_hasAnyCssAnimState", el) ||
            qjsCallGlobalBool1(ctx, g_obj, "__capsurf_hasWebAnimForEl", el) ||
            qjsCallGlobalBool1(ctx, g_obj, "__capsurf_hasCssAnimState", el)) {
            return JS_DupValue(ctx, val_js);
        }
    }

    if (is_custom) {
        let cascade = collectDocCascadeData(cctx, el);
        defer freeCascadeNsJsObjs(cctx, &cascade);
        let empty_skip = ManagedStringMap<u8>.init(alloc);
        const win_opt = findWinningDecl(cctx, el, prop, &cascade, 2.0e9, 2000000000, &empty_skip);

        let win_special = false;
        let win_has_var = false;
        let win_has_if = false;
        let win_has_attr = false;
        let win_has_fn = false;
        if (w := win_opt) {
            win_has_if = ccHasIfCall(w.value);
            win_has_attr = ccHasAttrCall(w.value);
            win_has_fn = ccHasDashedFnCall(w.value);
            win_has_var = hasVarOrEnvCall(w.value);
            const wlow = ccToLowerAlloc(alloc, ccTrim(w.value));
            win_special = win_has_var || isWideKw(wlow);
        }

        if ((win_has_if || win_has_attr || win_has_fn) && !(val_is_str && (ccHasIfCall(val_s) || ccHasAttrCall(val_s) || ccHasDashedFnCall(val_s)))) {
            return JS_DupValue(ctx, val_js);
        }

        const val_falsy = JS_ToBool(ctx, val_js) <= 0;
        if (val_falsy || isWideKw(low) || (val_is_str && hasVarOrEnvCall(val_s)) || win_special) {
            let vset = ManagedStringMap<u8>.init(alloc);
            let cset = ManagedStringMap<u8>.init(alloc);
            if (r := resolvePropCascade(cctx, el, prop, &cascade, 2.0e9, 2000000000, &vset, false, &cset, &empty_skip)) {
                if ((ccHasDashedFnCall(r) || ccHasIfCall(r) || ccHasAttrCall(r) || ccHasRandomFuncCall(r)) &&
                    !(val_is_str && (ccHasDashedFnCall(val_s) || ccHasIfCall(val_s) || ccHasAttrCall(val_s) || ccHasRandomFuncCall(val_s)))) {
                    return JS_DupValue(ctx, val_js);
                }
                return jsNewString(ctx, r);
            }
            if (isWideKw(low) || win_has_var) {
                return jsNewString(ctx, "");
            }
        }
        return JS_DupValue(ctx, val_js);
    }

    let maybe_authored_var = has_special_val || (val_is_str && ccHasRelativeUrlCall(val_s));
    const is_adv_color_prop = isAdvColorPropName(prop);
    const is_color_only_prop = std.mem.eql(u8, prop, "color") || ccEndsWith(prop, "-color");

    if (!maybe_authored_var) {
        const inline_attr = ccGetInlineStyleText(ctx, alloc, el);

        if (hasVarOrEnvCall(inline_attr) ||
            hasAdvColorOrAtRule(inline_attr) ||
            ccContainsIgnoreCaseWord(inline_attr, "revert-rule") ||
            (is_color_only_prop && ccContainsIgnoreCaseWord(inline_attr, "currentcolor"))) {
            maybe_authored_var = true;
        } else if (is_color_only_prop) {
            const style_obj = JS_GetPropertyStr(ctx, el, "style");
            defer JS_FreeValue(ctx, style_obj);
            if (qjsIsValidObj(style_obj)) {
                const jprop = jsNewString(ctx, prop);
                const pv_js = qjsCallMethod1(ctx, style_obj, "getPropertyValue", jprop);
                JS_FreeValue(ctx, jprop);
                defer JS_FreeValue(ctx, pv_js);
                const pv_s = qjsToAllocStr(ctx, alloc, pv_js) ?? "";
                if (ccContainsIgnoreCaseWord(pv_s, "currentcolor")) {
                    maybe_authored_var = true;
                }
            }
            if (!maybe_authored_var) {
                maybe_authored_var = checkDocAdvColorCache(cctx, el, is_color_only_prop);
            }
        } else {
            maybe_authored_var = checkDocAdvColorCache(cctx, el, is_color_only_prop);
        }
    }

    if (!maybe_authored_var) return JS_DupValue(ctx, val_js);

    let cascade = collectDocCascadeData(cctx, el);
    defer freeCascadeNsJsObjs(cctx, &cascade);
    let empty_skip = ManagedStringMap<u8>.init(alloc);
    const win_opt = findWinningDecl(cctx, el, prop, &cascade, 2.0e9, 2000000000, &empty_skip);

    if (win := win_opt) {
        if ((ccHasIfCall(win.value) || ccHasAttrCall(win.value) || ccHasDashedFnCall(win.value) || ccHasRandomFuncCall(win.value)) &&
            !(val_is_str && (ccHasIfCall(val_s) || ccHasAttrCall(val_s) || ccHasDashedFnCall(val_s) || ccHasRandomFuncCall(val_s)))) {
            return JS_DupValue(ctx, val_js);
        }
        if (std.ascii.eqlIgnoreCase(prop, "font-size") && hasVarOrEnvCall(win.value) && val_is_str && val_s.len > 0 && !hasVarOrEnvCall(val_s)) {
            const ap = JS_GetPropertyStr(ctx, g_obj, "__capsurf_atProperties");
            let has_reg = false;
            if (ap.tag == JS_TAG_OBJECT) {
                has_reg = qjsGetIntProp(ctx, ap, "size", 0) > 0;
            }
            JS_FreeValue(ctx, ap);
            if (!has_reg) {
                const rp = JS_GetPropertyStr(ctx, g_obj, "__capsurf_registeredProperties");
                if (rp.tag == JS_TAG_OBJECT) {
                    has_reg = qjsGetIntProp(ctx, rp, "size", 0) > 0;
                }
                JS_FreeValue(ctx, rp);
            }
            if (has_reg) return JS_DupValue(ctx, val_js);
        }
        const wlow = ccToLowerAlloc(alloc, ccTrim(win.value));
        const should_resolve = hasVarOrEnvCall(win.value) ||
            ccHasRelativeUrlCall(win.value) ||
            isWideKw(wlow) ||
            std.mem.eql(u8, prop, "white-space") ||
            cascade.has_namespace ||
            (is_adv_color_prop && hasAdvColorOrAtRule(win.value)) ||
            (is_color_only_prop && ccContainsIgnoreCaseWord(win.value, "currentcolor"));
        if (should_resolve) {
            let vset = ManagedStringMap<u8>.init(alloc);
            let cset = ManagedStringMap<u8>.init(alloc);
            if (resolved := resolvePropCascade(cctx, el, prop, &cascade, 2.0e9, 2000000000, &vset, false, &cset, &empty_skip)) {
                if (!qjsCallGlobalBoolStr2(ctx, g_obj, "__capsurf_isValidCssValue", prop, resolved)) {
                    if (isInheritedStdProp(prop)) {
                        const parent = getParentEl(ctx, el);
                        defer JS_FreeValue(ctx, parent);
                        if (qjsGetIntProp(ctx, parent, "nodeType", 0) == 1) {
                            let pvset = ManagedStringMap<u8>.init(alloc);
                            let pcset = ManagedStringMap<u8>.init(alloc);
                            if (pv := resolvePropCascade(cctx, parent, prop, &cascade, 2.0e9, 2000000000, &pvset, true, &pcset, &empty_skip)) {
                                return jsNewString(ctx, pv);
                            }
                        }
                    }
                    if (init_v := getStdInitialValue(prop)) {
                        return jsNewString(ctx, init_v);
                    }
                }
                const res_has_pct_or_calc = std.mem.indexOfScalar(u8, resolved, '%') != null || hasCalcCall(resolved);
                if (res_has_pct_or_calc && val_is_str && val_s.len > 0 &&
                    !hasVarOrEnvCall(val_s) && !hasCalcCall(val_s) &&
                    (std.mem.indexOf(u8, val_s, "px") != null || std.mem.indexOf(u8, val_s, "deg") != null || std.mem.eql(u8, prop, "math-depth")) &&
                    qjsCallGlobalBoolStr2(ctx, g_obj, "__capsurf_isValidCssValue", prop, val_s)) {
                    return JS_DupValue(ctx, val_js);
                }
                const has_sheet_href = win.sheet_href.len > 0 && !std.ascii.eqlIgnoreCase(win.sheet_href, "about:blank");
                if (!has_sheet_href && val_is_str && val_s.len > 0 && !hasVarOrEnvCall(val_s) && ccHasAbsHttpUrlCall(val_s) && ccHasRelativeUrlCall(resolved)) {
                    return JS_DupValue(ctx, val_js);
                }
                const resolved_urls = ccResolveCssUrlsIfNeeded(cctx, el, resolved, win.sheet_href);
                return jsNewString(ctx, resolved_urls);
            }
            if (init_v := getStdInitialValue(prop)) {
                return jsNewString(ctx, init_v);
            }
        }
    }

    if (win_opt == null && cascade.has_namespace) {
        if (init_v := getStdInitialValue(prop)) {
            return jsNewString(ctx, init_v);
        }
    }

    if (val_is_str && std.mem.indexOf(u8, val_s, "var(") != null) {
        let vset = ManagedStringMap<u8>.init(alloc);
        let cset = ManagedStringMap<u8>.init(alloc);
        const out_opt = substituteVarsWithCascade(cctx, el, val_s, &cascade, &vset, &cset, null);
        if (out_opt == null) {
            if (init_v := getStdInitialValue(prop)) {
                return jsNewString(ctx, init_v);
            }
            return jsNewString(ctx, "");
        }
        const out = out_opt.?;
        const out_urls = ccResolveCssUrlsIfNeeded(cctx, el, out, if (w := win_opt) w.sheet_href else "");
        if (!qjsCallGlobalBoolStr2(ctx, g_obj, "__capsurf_isValidCssValue", prop, out_urls)) {
            if (init_v := getStdInitialValue(prop)) {
                return jsNewString(ctx, init_v);
            }
        }
        return jsNewString(ctx, out_urls);
    }

    if (val_is_str && ccHasRelativeUrlCall(val_s)) {
        const resolved_urls = ccResolveCssUrlsIfNeeded(cctx, el, val_s, if (w := win_opt) w.sheet_href else "");
        return jsNewString(ctx, resolved_urls);
    }

    return JS_DupValue(ctx, val_js);
}

@c fn qjs_calcMatchingSpecificity(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsNull();
    const el = unsafe { argv[0] };
    const sel_js = unsafe { argv[1] };
    const ns_js = if (argc >= 3) unsafe { argv[2] } else jsNull();

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const sel = qjsToAllocStr(ctx, alloc, sel_js) ?? "";
    if (sel.len == 0) return jsNull();

    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);
    let cctx = CascadeCtx{ ctx: ctx, global_obj: g_obj, alloc: alloc };

    if (sp := calcMatchingSpecificityWithJsNs(cctx, el, sel, null, ns_js)) {
        const arr = JS_NewArray(ctx);
        * = JS_SetPropertyUint32(ctx, arr, 0, jsInt(sp.ids));
        * = JS_SetPropertyUint32(ctx, arr, 1, jsInt(sp.cls));
        * = JS_SetPropertyUint32(ctx, arr, 2, jsInt(sp.typ));
        return arr;
    }
    return jsNull();
}

@c fn qjs_collectDocCascadeData(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const el = if (argc >= 1) unsafe { argv[0] } else jsNull();

    let arena = std.heap.ArenaAllocator.init(std.heap.page_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const g_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g_obj);
    let cctx = CascadeCtx{ ctx: ctx, global_obj: g_obj, alloc: alloc };

    let cascade = collectDocCascadeData(cctx, el);
    defer freeCascadeNsJsObjs(cctx, &cascade);
    return cascadeDataToJs(cctx, &cascade);
}

// =========================================================================
// 16. Public Registration
// =========================================================================

pub fn registerCssomCascadeHelpers(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_resolveCssVars", qjs_resolveCssVars, 2);
    defineMethod(ctx, global, "__capsurf_resolveWithCascadeIfNeeded", qjs_resolveWithCascadeIfNeeded, 3);
    defineMethod(ctx, global, "__capsurf_calcMatchingSpecificity", qjs_calcMatchingSpecificity, 3);
    defineMethod(ctx, global, "__capsurf_collectDocCascadeData", qjs_collectDocCascadeData, 1);
}
