// src/js/impl/window_css_rawmap_impl.cp
// Pure CP implementation of style node collection, CSS variable resolution,
// element declaration collection, and raw computed style map construction.
// Sunk from src/js/shim/window.js lines 2437-3873:
// - getStyleNodesForElement
// - resolveVarsInMap
// - collectElementOwnDeclarations
// - resolveInlineStyleUrls
// - collectRawComputedMapReadonly
// - collectRawComputedMap

@c {
    "quickjs.h",
    fn JS_DeleteProperty(ctx: *JSContext, obj: JSValue, prop: u32, flags: i32): i32;
}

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
    JS_NewAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewArray,
    JS_Call,
    JS_CallConstructor,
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
// 1. Constants & Property Tables
// =========================================================================

const MAX_VAR_LEN: usize = 65536;

const INHERITED_CSS_PROPS: [98][]const u8 = [
    "color", "font-size", "font-family", "font-weight", "font-style",
    "line-height", "text-align", "visibility", "direction", "white-space",
    "white-space-collapse", "text-wrap-mode", "text-wrap-style", "text-wrap",
    "letter-spacing", "word-spacing", "cursor", "hyphenate-character", "hyphenate-limit-chars", "interactivity", "caret-color", "caret-shape",
    "text-combine-upright", "text-orientation", "writing-mode",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-shadow", "text-underline-position", "text-decoration-skip-ink",
    "border-collapse", "border-spacing", "caption-side", "empty-cells",
    "image-orientation", "image-rendering", "image-resolution", "accent-color", "color-adjust", "color-scheme", "color-interpolation-filters", "forced-color-adjust", "print-color-adjust", "scrollbar-color",
    "ruby-align", "ruby-position", "ruby-merge", "ruby-overhang",
    "list-style-image", "list-style-position", "list-style-type",
    "font-feature-settings", "font-kerning", "font-stretch", "font-width", "font-variant",
    "font-variant-alternates", "font-variant-caps", "font-variant-east-asian",
    "font-variant-ligatures", "font-variant-numeric",
    "font-size-adjust", "font-synthesis", "font-synthesis-weight", "font-synthesis-style",
    "font-synthesis-small-caps", "font-synthesis-position", "math-depth", "math-style",
    "font-language-override", "font-optical-sizing", "font-palette", "font-variant-emoji", "font-variant-position", "font-variation-settings",
    "hanging-punctuation", "hyphens", "line-break", "overflow-wrap", "tab-size",
    "text-align-all", "text-align-last", "text-fit", "text-indent", "text-justify",
    "text-transform", "word-break", "word-wrap", "clip-rule", "orphans", "widows", "quotes", "block-ellipsis", "pointer-events", "text-size-adjust", "dynamic-range-limit", "interpolate-size",
];

fn rwIsInheritedCssProp(prop: []const u8): bool {
    if (rwStartsWith(prop, "--")) return true;
    for (item of INHERITED_CSS_PROPS) {
        if (std.mem.eql(u8, item, prop)) return true;
    }
    return false;
}

const STANDARD_COMPUTED_LONGHANDS: [435][]const u8 = [
    "align-content", "align-items", "align-self", "alignment-baseline", "anchor-name", "anchor-scope", "animation-composition", "animation-delay", "animation-direction",
    "animation-duration", "animation-fill-mode", "animation-iteration-count", "animation-name",
    "animation-play-state", "animation-range-end", "animation-range-start", "animation-timeline", "animation-timing-function", "appearance", "aspect-ratio",
    "backdrop-filter", "backface-visibility", "background-attachment", "background-blend-mode",
    "background-clip", "background-color", "background-image", "background-origin",
    "background-position-x", "background-position-y", "background-repeat", "background-size", "baseline-shift",
    "block-ellipsis", "block-size", "bookmark-level", "bookmark-state", "border-block-end-color", "border-block-end-style", "border-block-end-width",
    "border-block-start-color", "border-block-start-style", "border-block-start-width",
    "border-bottom-color", "border-bottom-left-radius", "border-bottom-right-radius",
    "border-bottom-style", "border-bottom-width", "border-clip", "border-collapse",
    "border-end-end-radius", "border-end-start-radius",
    "border-image-outset", "border-image-repeat", "border-image-slice", "border-image-source", "border-image-width",
    "border-inline-end-color", "border-inline-end-style", "border-inline-end-width",
    "border-inline-start-color", "border-inline-start-style", "border-inline-start-width",
    "border-left-color", "border-left-style", "border-left-width",
    "border-right-color", "border-right-style", "border-right-width", "border-shape", "border-spacing",
    "border-start-end-radius", "border-start-start-radius",
    "border-top-color", "border-top-left-radius", "border-top-right-radius",
    "border-top-style", "border-top-width", "bottom", "box-decoration-break", "box-shadow", "box-shadow-blur", "box-shadow-color", "box-shadow-offset", "box-shadow-position", "box-shadow-spread",
    "box-sizing", "break-after", "break-before", "break-inside", "caption-side", "caret-color", "caret-shape",
    "clear", "clip", "clip-path", "color", "color-adjust", "color-interpolation-filters", "color-scheme", "column-count", "column-fill", "column-gap", "print-color-adjust",
    "flood-color", "flood-opacity", "lighting-color",
    "column-rule-color", "column-rule-style", "column-rule-width", "column-span", "column-width", "column-height", "column-wrap", "contain",
    "contain-intrinsic-block-size", "contain-intrinsic-height", "contain-intrinsic-inline-size", "contain-intrinsic-width",
    "content", "content-visibility", "continue", "container-name", "container-type", "counter-increment", "counter-reset", "counter-set", "cursor", "direction", "display", "initial-letter", "margin-trim",
    "clip-rule", "mask-border-mode", "mask-border-outset", "mask-border-repeat", "mask-border-slice", "mask-border-source", "mask-border-width",
    "mask-clip", "mask-composite", "mask-image", "mask-mode", "mask-origin", "mask-position", "mask-repeat", "mask-size", "mask-type",
    "empty-cells", "field-sizing", "filter", "flex-basis", "flex-direction", "flex-grow", "flex-shrink",
    "flex-wrap", "float", "font-family", "font-feature-settings", "font-kerning", "font-language-override", "font-optical-sizing", "font-palette", "font-size", "font-size-adjust", "font-synthesis", "font-synthesis-position", "font-synthesis-small-caps", "font-synthesis-style", "font-synthesis-weight",
    "font-width", "font-style", "font-variant", "font-variant-caps", "font-variant-east-asian", "font-variant-emoji", "font-variant-ligatures", "font-variant-numeric", "font-variant-position", "font-variation-settings", "font-weight", "grid-auto-columns",
    "grid-auto-flow", "grid-auto-rows", "grid-column-end", "grid-column-start",
    "grid-row-end", "grid-row-start", "grid-template-areas", "grid-template-columns",
    "grid-template-rows", "hanging-punctuation", "height", "hyphenate-character", "hyphenate-limit-chars", "hyphens", "image-orientation", "image-rendering", "image-resolution", "interactivity", "interest-delay-end", "interest-delay-start",
    "inline-size", "inset-block-end", "inset-block-start", "inset-inline-end", "inset-inline-start",
    "isolation", "justify-content", "justify-items", "justify-self", "left", "letter-spacing", "line-break",
    "line-height", "list-style-image", "list-style-position", "list-style-type",
    "margin-block-end", "margin-block-start", "margin-bottom", "margin-inline-end", "margin-inline-start",
    "margin-left", "margin-right", "margin-top", "max-block-size", "max-height", "max-inline-size", "max-lines", "max-width",
    "min-block-size", "min-height", "min-inline-size", "min-width", "mix-blend-mode", "nav-down", "nav-left", "nav-right", "nav-up", "object-fit", "object-position", "object-view-box", "opacity",
    "order", "orphans", "outline-color", "outline-offset", "outline-style", "outline-width", "overlay",
    "overscroll-behavior-block", "overscroll-behavior-inline", "overscroll-behavior-x", "overscroll-behavior-y",
    "overflow-anchor", "overflow-block", "overflow-clip-margin", "overflow-inline", "overflow-wrap", "overflow-x", "overflow-y",
    "padding-block-end", "padding-block-start", "padding-bottom", "padding-inline-end", "padding-inline-start",
    "padding-left", "padding-right", "padding-top", "page", "perspective", "perspective-origin", "pointer-events",
    "position", "position-anchor", "position-try-fallbacks", "position-try-order", "position-visibility", "quotes", "reading-flow", "reading-order", "resize", "right", "rotate", "row-gap",
    "ruby-align", "ruby-merge", "ruby-overhang", "ruby-position", "row-rule-color", "row-rule-style", "row-rule-width", "rule-color", "rule-style", "rule-width", "scale", "scroll-axis-lock", "scroll-behavior", "scroll-marker-group", "scroll-target-group", "scrollbar-color", "scrollbar-gutter", "scrollbar-width",
    "-webkit-transform", "-moz-transform",
    "scroll-margin-block-end", "scroll-margin-block-start", "scroll-margin-bottom",
    "scroll-margin-inline-end", "scroll-margin-inline-start", "scroll-margin-left",
    "scroll-margin-right", "scroll-margin-top",
    "scroll-padding-block-end", "scroll-padding-block-start", "scroll-padding-bottom",
    "scroll-padding-inline-end", "scroll-padding-inline-start", "scroll-padding-left",
    "scroll-padding-right", "scroll-padding-top",
    "scroll-snap-align", "scroll-snap-stop", "scroll-snap-type", "shape-image-threshold", "shape-margin", "shape-outside",
    "tab-size", "table-layout", "text-align", "text-align-all", "text-align-last", "text-autospace", "text-box-edge", "text-combine-upright", "text-decoration-color", "text-decoration-inset", "text-decoration-line",
    "text-decoration-skip-ink", "text-decoration-skip-spaces", "text-decoration-style", "text-decoration-thickness",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-fit", "text-group-align", "text-indent", "text-justify", "text-orientation", "text-overflow", "text-shadow", "text-spacing-trim", "text-transform",
    "text-underline-offset", "text-underline-position",
    "text-wrap", "text-wrap-mode", "text-wrap-style",
    "top", "touch-action", "transform", "transform-box", "transform-origin", "transform-style",
    "transition-delay", "transition-duration", "transition-property",
    "transition-timing-function", "translate", "unicode-bidi", "user-select", "vertical-align",
    "view-transition-class", "view-transition-group", "view-transition-name",
    "visibility", "white-space", "white-space-collapse", "widows", "width", "will-change", "word-break", "word-space-transform", "word-spacing", "word-wrap",
    "writing-mode", "z-index", "zoom", "scroll-initial-target",
    "accent-color", "math-depth", "math-style", "offset-anchor", "offset-distance", "offset-path", "offset-position", "offset-rotate",
    "text-size-adjust", "text-box-trim",
    "cx", "cy", "x", "y", "r", "rx", "ry", "d", "fill", "fill-opacity", "fill-rule",
    "stroke", "stroke-dasharray", "stroke-dashoffset", "stroke-linecap", "stroke-linejoin", "stroke-miterlimit", "stroke-opacity", "stroke-width",
    "color-interpolation", "dominant-baseline", "marker-start", "marker-mid", "marker-end",
    "paint-order", "shape-rendering", "stop-color", "stop-opacity", "text-anchor", "text-rendering", "vector-effect", "font-variant-alternates", "dynamic-range-limit", "interpolate-size",
];

fn rwIsStandardComputedLonghand(prop: []const u8): bool {
    for (item of STANDARD_COMPUTED_LONGHANDS) {
        if (std.mem.eql(u8, item, prop)) return true;
    }
    return false;
}

const VAL_CHECK_PROPS: [24][]const u8 = [
    "text-transform", "text-combine-upright", "text-orientation", "writing-mode",
    "align-items", "align-self", "flex-direction", "flex-grow", "flex-shrink",
    "flex-basis", "flex-wrap", "order", "column-gap", "row-gap", "gap",
    "grid-column-gap", "grid-row-gap", "grid-gap", "grid-template-areas",
    "grid-template-columns", "grid-template-rows", "shape-outside", "clip-path",
    "math-depth",
];

const TIMING_ANIM_PROPS: [6][]const u8 = [
    "animation-delay", "animation-duration", "animation-timing-function",
    "animation-play-state", "transition-delay", "transition-duration",
];

// =========================================================================
// 2. Basic ASCII & String Helpers
// =========================================================================

fn rwIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn rwTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn rwIsAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn rwIsDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn rwIsAlnum(c: u8): bool {
    return rwIsAlpha(c) || rwIsDigit(c);
}

fn rwIsIdentChar(c: u8): bool {
    return rwIsAlnum(c) || c == '_' || c == '-';
}

fn rwToLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn rwToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, s.len) } catch return "";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = rwToLowerAscii(s[i]);
    }
    return out;
}

fn rwEql(a: []const u8, b: []const u8): bool {
    return std.mem.eql(u8, a, b);
}

fn rwEqlIgnoreCase(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (rwToLowerAscii(a[i]) != rwToLowerAscii(b[i])) return false;
    }
    return true;
}

fn rwStartsWith(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return std.mem.eql(u8, s[0..prefix.len], prefix);
}

fn rwStartsWithIgnoreCase(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    return rwEqlIgnoreCase(s[0..prefix.len], prefix);
}

fn rwEndsWith(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return std.mem.eql(u8, s[s.len - suffix.len ..], suffix);
}

fn rwEndsWithIgnoreCase(s: []const u8, suffix: []const u8): bool {
    if (s.len < suffix.len) return false;
    return rwEqlIgnoreCase(s[s.len - suffix.len ..], suffix);
}

fn rwIndexOf(hay: []const u8, needle: []const u8): usize? {
    return std.mem.indexOf(u8, hay, needle);
}

fn rwIndexOfFrom(hay: []const u8, needle: []const u8, start: usize): usize? {
    if (start >= hay.len) return null;
    if (idx := std.mem.indexOf(u8, hay[start..], needle)) {
        return start + idx;
    }
    return null;
}

fn rwIndexOfIgnoreCase(hay: []const u8, needle: []const u8): usize? {
    if (needle.len == 0) return 0;
    if (hay.len < needle.len) return null;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (rwEqlIgnoreCase(hay[i .. i + needle.len], needle)) return i;
    }
    return null;
}

fn rwDupeZ(alloc: std.mem.Allocator, s: []const u8): [:0]const u8 {
    const buf = unsafe { alloc.allocSentinel(u8, s.len, 0) } catch return "";
    unsafe { @memcpy(buf[0..s.len], s); }
    return buf;
}

fn rwJoin2(alloc: std.mem.Allocator, a: []const u8, b: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, a.len + b.len) } catch return "";
    if (a.len > 0) @memcpy(out[0..a.len], a);
    if (b.len > 0) @memcpy(out[a.len .. a.len + b.len], b);
    return out;
}

fn rwJoin3(alloc: std.mem.Allocator, a: []const u8, b: []const u8, c: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, a.len + b.len + c.len) } catch return "";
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

fn rwIsCssWideKeyword(s: []const u8): bool {
    const t = rwTrim(s);
    return rwEqlIgnoreCase(t, "inherit") ||
        rwEqlIgnoreCase(t, "initial") ||
        rwEqlIgnoreCase(t, "unset") ||
        rwEqlIgnoreCase(t, "revert") ||
        rwEqlIgnoreCase(t, "revert-layer") ||
        rwEqlIgnoreCase(t, "revert-rule");
}

fn rwContainsCssWideWord(s: []const u8): bool {
    const words: [6][]const u8 = ["inherit", "initial", "unset", "revert-layer", "revert-rule", "revert"];
    for (w of words) {
        let i: usize = 0;
        while (i + w.len <= s.len) : (i += 1) {
            if (rwEqlIgnoreCase(s[i .. i + w.len], w)) {
                const left_ok = i == 0 || !rwIsIdentChar(s[i - 1]);
                const right_ok = i + w.len == s.len || !rwIsIdentChar(s[i + w.len]);
                if (left_ok && right_ok) return true;
            }
        }
    }
    return false;
}

fn rwHasRelStylesheet(rel_raw: []const u8): bool {
    let i: usize = 0;
    while (i < rel_raw.len) {
        while (i < rel_raw.len && rwIsWs(rel_raw[i])) : (i += 1) {}
        const start = i;
        while (i < rel_raw.len && !rwIsWs(rel_raw[i])) : (i += 1) {}
        if (i > start && rwEqlIgnoreCase(rel_raw[start..i], "stylesheet")) return true;
    }
    return false;
}

fn rwHasRelToken(rel_raw: []const u8, token: []const u8): bool {
    let i: usize = 0;
    while (i < rel_raw.len) {
        while (i < rel_raw.len && rwIsWs(rel_raw[i])) : (i += 1) {}
        const start = i;
        while (i < rel_raw.len && !rwIsWs(rel_raw[i])) : (i += 1) {}
        if (i > start && rwEqlIgnoreCase(rel_raw[start..i], token)) return true;
    }
    return false;
}

fn rwStripCssComments(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (rwIndexOf(s, "/*") == null) return s;
    let out = OwnedBytes.init(alloc);
    let had_cycle = false;
    let i: usize = 0;
    while (i < s.len) {
        if (i + 1 < s.len && s[i] == '/' && s[i + 1] == '*') {
            if (end_idx := rwIndexOfFrom(s, "*/", i + 2)) {
                i = end_idx + 2;
            } else {
                break;
            }
        } else {
            out.appendByte(s[i]) catch return s;
            i += 1;
        }
    }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

fn rwSplitTopLevelCommas(alloc: std.mem.Allocator, s: []const u8): ManagedVec<[]const u8> {
    let out = ManagedVec<[]const u8>.init(alloc);
    let pd: i32 = 0;
    let bd: i32 = 0;
    let sq: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (sq != 0) {
            if (ch == sq && (i == 0 || s[i - 1] != '\\')) sq = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            sq = ch;
            continue;
        }
        if (ch == '(') pd += 1
        else if (ch == ')' && pd > 0) pd -= 1
        else if (ch == '[') bd += 1
        else if (ch == ']' && bd > 0) bd -= 1
        else if (ch == ',' && pd == 0 && bd == 0) {
            out.push(s[start..i]) catch {};
            start = i + 1;
        }
    }
    if (start <= s.len) {
        out.push(s[start..]) catch {};
    }
    return out;
}

fn rwSplitSelectorsTopLevel(alloc: std.mem.Allocator, st_text: []const u8): ManagedVec<[]const u8> {
    let sels = ManagedVec<[]const u8>.init(alloc);
    let sd: i32 = 0;
    let sb: i32 = 0;
    let sq: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < st_text.len) : (i += 1) {
        const ch = st_text[i];
        if (sq != 0) {
            if (ch == sq && (i == 0 || st_text[i - 1] != '\\')) sq = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            sq = ch;
            continue;
        }
        if (ch == '(') sd += 1
        else if (ch == ')' && sd > 0) sd -= 1
        else if (ch == '[') sb += 1
        else if (ch == ']' && sb > 0) sb -= 1
        else if (sd == 0 && sb == 0 && ch == ',') {
            const trimmed = rwTrim(st_text[start..i]);
            if (trimmed.len > 0) sels.push(trimmed) catch {};
            start = i + 1;
        }
    }
    const tail = rwTrim(st_text[start..]);
    if (tail.len > 0) sels.push(tail) catch {};
    return sels;
}

fn rwU32ToBase36(alloc: std.mem.Allocator, val: u32): []const u8 {
    if (val == 0) return "0";
    const digits = "0123456789abcdefghijklmnopqrstuvwxyz";
    let buf: [16]u8 = [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    let n = val;
    let pos: usize = 16;
    while (n > 0) {
        pos -= 1;
        buf[pos] = digits[@as(usize, n % 36)];
        n /= 36;
    }
    return unsafe { alloc.dupe(u8, buf[pos..16]) } catch "0";
}

fn rwFormatFixed6Clean(alloc: std.mem.Allocator, v: f64): []const u8 {
    if (std.math.isNan(v) || std.math.isInf(v)) return "0";
    let val = v;
    if (@abs(val) < 0.0000005) val = 0.0;
    const raw = unsafe { std.fmt.allocPrint(alloc, "{d:.6}", .{val}) } catch return "0";
    if (rwIndexOf(raw, ".") == null) return raw;
    let end = raw.len;
    while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
    if (end > 0 && raw[end - 1] == '.') end -= 1;
    if (end == 0) return "0";
    const res = raw[0..end];
    if (std.mem.eql(u8, res, "-0")) return "0";
    return res;
}

// =========================================================================
// 3. QuickJS Helpers
// =========================================================================

fn rwDummyPtr(): [*]const JSValue {
    let d: [1]JSValue = [jsUndefined()];
    return unsafe { @ptrCast(&d[0]) };
}

fn rwClearEx(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn rwIsNullOrUndef(v: JSValue): bool {
    return v.tag == JS_TAG_NULL || v.tag == JS_TAG_UNDEFINED;
}

fn rwIsValidObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn rwSameJsValue(a: JSValue, b: JSValue): bool {
    if (a.tag != b.tag) return false;
    return unsafe { a.u.uint64 == b.u.uint64 };
}

fn rwToAllocStr(ctx_raw: *JSContext!, alloc: std.mem.Allocator, v: JSValue): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (rwIsNullOrUndef(v)) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) {
        rwClearEx(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, s) } catch null;
}

fn rwToStringOrEmpty(ctx_raw: *JSContext!, alloc: std.mem.Allocator, v: JSValue): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (rwIsNullOrUndef(v)) return "";
    if (s := rwToAllocStr(ctx, alloc, v)) return s;
    return "";
}

fn rwGetPropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8): JSValue {
    if (!rwIsValidObj(obj)) return jsUndefined();
    const val = JS_GetPropertyStr(ctx, obj, name);
    if (jsIsException(val)) {
        rwClearEx(ctx);
        return jsUndefined();
    }
    return val;
}

fn rwGetStrProp(ctx_raw: *JSContext!, alloc: std.mem.Allocator, obj: JSValue, name: [*c]const u8): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const val = rwGetPropStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    return rwToAllocStr(ctx, alloc, val);
}

fn rwGetStyleAttrBaseURL(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, el: JSValue): ([]const u8)? {
    if (!rwIsValidObj(el)) return null;
    const wm = rwGetPropStr(ctx, global_obj, "__capsurf_styleAttrBaseURLMap");
    defer JS_FreeValue(ctx, wm);
    if (!rwIsValidObj(wm)) return null;
    const get_fn = rwGetPropStr(ctx, wm, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return null;
    let args: [1]JSValue = [el];
    const val = unsafe { JS_Call(ctx, get_fn, wm, 1, @ptrCast(&args[0])) };
    if (jsIsException(val)) {
        rwClearEx(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, val);
    return rwToAllocStr(ctx, alloc, val);
}

fn rwGetIntProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: i32): i32 {
    const val = rwGetPropStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (rwIsNullOrUndef(val)) return fallback;
    let res: i32 = fallback;
    if (JS_ToInt32(ctx, &res, val) != 0) {
        rwClearEx(ctx);
        return fallback;
    }
    return res;
}

fn rwGetFloatProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: f64): f64 {
    const val = rwGetPropStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (rwIsNullOrUndef(val)) return fallback;
    let res: f64 = fallback;
    if (JS_ToFloat64(ctx, &res, val) != 0) {
        rwClearEx(ctx);
        return fallback;
    }
    return res;
}

fn rwGetBoolProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8, fallback: bool): bool {
    const val = rwGetPropStr(ctx, obj, name);
    defer JS_FreeValue(ctx, val);
    if (rwIsNullOrUndef(val)) return fallback;
    return JS_ToBool(ctx, val) > 0;
}

fn rwHasMethod(ctx: *JSContext, obj: JSValue, name: [*c]const u8): bool {
    if (!rwIsValidObj(obj)) return false;
    const f = rwGetPropStr(ctx, obj, name);
    defer JS_FreeValue(ctx, f);
    return JS_IsFunction(ctx, f);
}

fn rwGetArrayLen(ctx: *JSContext, arr: JSValue): u32 {
    if (!rwIsValidObj(arr)) return 0;
    const lv = rwGetPropStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, lv);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, lv) != 0) {
        rwClearEx(ctx);
        return 0;
    }
    if (n <= 0) return 0;
    return @intCast(n);
}

fn rwArrayPush(ctx: *JSContext, arr: JSValue, idx: *u32, val: JSValue) {
    * = JS_SetPropertyUint32(ctx, arr, idx.*, JS_DupValue(ctx, val));
    idx.* += 1;
}

fn rwDeletePropStr(ctx: *JSContext, obj: JSValue, name: [*c]const u8) {
    if (!rwIsValidObj(obj)) return;
    const atom = JS_NewAtom(ctx, name);
    * = JS_DeleteProperty(ctx, obj, atom, 0);
    JS_FreeAtom(ctx, atom);
}

fn rwCallMethod0(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8): JSValue {
    if (!rwIsValidObj(obj)) return jsUndefined();
    const fn_val = rwGetPropStr(ctx, obj, method_name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const res = JS_Call(ctx, fn_val, obj, 0, rwDummyPtr());
    if (jsIsException(res)) {
        rwClearEx(ctx);
        return jsUndefined();
    }
    return res;
}

fn rwCallMethod1(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8, a0: JSValue): JSValue {
    if (!rwIsValidObj(obj)) return jsUndefined();
    const fn_val = rwGetPropStr(ctx, obj, method_name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [1]JSValue = [a0];
    const res = JS_Call(ctx, fn_val, obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        rwClearEx(ctx);
        return jsUndefined();
    }
    return res;
}

fn rwCallMethod2(ctx: *JSContext, obj: JSValue, method_name: [*c]const u8, a0: JSValue, a1: JSValue): JSValue {
    if (!rwIsValidObj(obj)) return jsUndefined();
    const fn_val = rwGetPropStr(ctx, obj, method_name);
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    let args: [2]JSValue = [a0, a1];
    const res = JS_Call(ctx, fn_val, obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        rwClearEx(ctx);
        return jsUndefined();
    }
    return res;
}

fn rwNewJsMap(ctx: *JSContext, global_obj: JSValue, init_opt: JSValue?): JSValue {
    const ctor = rwGetPropStr(ctx, global_obj, "Map");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return JS_NewObject(ctx);
    if (init_val := init_opt) {
        let args: [1]JSValue = [init_val];
        const m = JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(m)) return m;
        rwClearEx(ctx);
    }
    const m = JS_CallConstructor(ctx, ctor, 0, rwDummyPtr());
    if (jsIsException(m)) {
        rwClearEx(ctx);
        return JS_NewObject(ctx);
    }
    return m;
}

fn rwNewJsSet(ctx: *JSContext, global_obj: JSValue, init_opt: JSValue?): JSValue {
    const ctor = rwGetPropStr(ctx, global_obj, "Set");
    defer JS_FreeValue(ctx, ctor);
    if (!JS_IsFunction(ctx, ctor)) return JS_NewObject(ctx);
    if (init_val := init_opt) {
        let args: [1]JSValue = [init_val];
        const s = JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(s)) return s;
        rwClearEx(ctx);
    }
    const s = JS_CallConstructor(ctx, ctor, 0, rwDummyPtr());
    if (jsIsException(s)) {
        rwClearEx(ctx);
        return JS_NewObject(ctx);
    }
    return s;
}

fn rwMapHas(ctx: *JSContext, map: JSValue, key: []const u8): bool {
    if (!rwIsValidObj(map)) return false;
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    const res = rwCallMethod1(ctx, map, "has", j_k);
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn rwMapGet(ctx: *JSContext, map: JSValue, key: []const u8): JSValue {
    if (!rwIsValidObj(map)) return jsUndefined();
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    return rwCallMethod1(ctx, map, "get", j_k);
}

fn rwMapGetStr(ctx_raw: *JSContext!, alloc: std.mem.Allocator, map: JSValue, key: []const u8): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const v = rwMapGet(ctx, map, key);
    defer JS_FreeValue(ctx, v);
    return rwToAllocStr(ctx, alloc, v);
}

fn rwMapSetVal(ctx: *JSContext, map: JSValue, key: []const u8, val: JSValue) {
    if (!rwIsValidObj(map)) return;
    const fn_val = rwGetPropStr(ctx, map, "set");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return;
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    let args: [2]JSValue = [j_k, val];
    const res = JS_Call(ctx, fn_val, map, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) rwClearEx(ctx) else JS_FreeValue(ctx, res);
}

fn rwMapSetStr(ctx: *JSContext, map: JSValue, key: []const u8, val: []const u8) {
    const j_v = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, j_v);
    rwMapSetVal(ctx, map, key, j_v);
}

fn rwMapDelete(ctx: *JSContext, map: JSValue, key: []const u8) {
    if (!rwIsValidObj(map)) return;
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    const res = rwCallMethod1(ctx, map, "delete", j_k);
    JS_FreeValue(ctx, res);
}

fn rwMapEntriesArray(ctx: *JSContext, global_obj: JSValue, map: JSValue): JSValue {
    if (!rwIsValidObj(map)) return JS_NewArray(ctx);
    const arr_ctor = rwGetPropStr(ctx, global_obj, "Array");
    defer JS_FreeValue(ctx, arr_ctor);
    const from_fn = rwGetPropStr(ctx, arr_ctor, "from");
    defer JS_FreeValue(ctx, from_fn);
    if (!JS_IsFunction(ctx, from_fn)) return JS_NewArray(ctx);
    let args: [1]JSValue = [map];
    const res = JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        rwClearEx(ctx);
        return JS_NewArray(ctx);
    }
    return res;
}

fn rwSetHas(ctx: *JSContext, set_obj: JSValue, key: JSValue): bool {
    if (!rwIsValidObj(set_obj)) return false;
    const res = rwCallMethod1(ctx, set_obj, "has", key);
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn rwSetAdd(ctx: *JSContext, set_obj: JSValue, key: JSValue) {
    if (!rwIsValidObj(set_obj)) return;
    const res = rwCallMethod1(ctx, set_obj, "add", key);
    JS_FreeValue(ctx, res);
}

fn rwSetHasStr(ctx: *JSContext, set_obj: JSValue, key: []const u8): bool {
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    return rwSetHas(ctx, set_obj, j_k);
}

fn rwSetAddStr(ctx: *JSContext, set_obj: JSValue, key: []const u8) {
    const j_k = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, j_k);
    rwSetAdd(ctx, set_obj, j_k);
}

fn rwGetTagLower(ctx_raw: *JSContext!, alloc: std.mem.Allocator, el: JSValue): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (!rwIsValidObj(el)) return "";
    const ln_opt = rwGetStrProp(ctx, alloc, el, "localName");
    if (ln_opt != null && ln_opt.?.len > 0) {
        const res = rwToLowerAlloc(alloc, ln_opt.?);
        return res;
    }
    const tn_opt = rwGetStrProp(ctx, alloc, el, "tagName");
    if (tn_opt != null && tn_opt.?.len > 0) {
        const res = rwToLowerAlloc(alloc, tn_opt.?);
        return res;
    }
    return "";
}

fn rwGetAttribute(ctx_raw: *JSContext!, alloc: std.mem.Allocator, el: JSValue, attr: []const u8): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (!rwIsValidObj(el)) return null;
    if (rwHasMethod(ctx, el, "getAttributeNS")) {
        const j_attr = jsNewString(ctx, attr);
        defer JS_FreeValue(ctx, j_attr);
        const res = rwCallMethod2(ctx, el, "getAttributeNS", jsNull(), j_attr);
        defer JS_FreeValue(ctx, res);
        return rwToAllocStr(ctx, alloc, res);
    }
    if (!rwHasMethod(ctx, el, "getAttribute")) return null;
    const j_attr = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, j_attr);
    const res = rwCallMethod1(ctx, el, "getAttribute", j_attr);
    defer JS_FreeValue(ctx, res);
    return rwToAllocStr(ctx, alloc, res);
}

fn rwGetInlineStyleText(ctx_raw: *JSContext!, alloc: std.mem.Allocator, el: JSValue): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    let raw: []const u8 = "";
    if (rwIsValidObj(el)) {
        const cascade_v = JS_GetPropertyStr(ctx, el, "_styleCascadeText");
        if (!jsIsException(cascade_v)) {
            defer JS_FreeValue(ctx, cascade_v);
            if (cascade_v.tag == JS_TAG_STRING) {
                if (s := rwToAllocStr(ctx, alloc, cascade_v)) {
                    if (s.len > 0) raw = s;
                }
            }
        } else {
            rwClearEx(ctx);
        }
    }
    if (raw.len == 0) {
        raw = rwGetAttribute(ctx_raw, alloc, el, "style") ?? "";
    }
    if (rwIndexOf(raw, "/*") == null) return raw;
    let out = OwnedBytes.init(alloc);
    let in_quote: u8 = 0;
    let i: usize = 0;
    while (i < raw.len) {
        const ch = raw[i];
        if (in_quote != 0) {
            out.appendByte(ch) catch return raw;
            if (ch == '\\' && i + 1 < raw.len) {
                i += 1;
                out.appendByte(raw[i]) catch return raw;
            } else if (ch == in_quote) {
                in_quote = 0;
            }
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            in_quote = ch;
            out.appendByte(ch) catch return raw;
            i += 1;
            continue;
        }
        if (i + 1 < raw.len && ch == '/' && raw[i + 1] == '*') {
            if (end_idx := rwIndexOfFrom(raw, "*/", i + 2)) {
                i = end_idx + 2;
            } else {
                break;
            }
        } else {
            out.appendByte(ch) catch return raw;
            i += 1;
        }
    }
    return out.toOwnedSlice() catch "";
}

fn rwHasAttribute(ctx: *JSContext, el: JSValue, attr: []const u8): bool {
    if (!rwIsValidObj(el)) return false;
    if (!rwHasMethod(ctx, el, "hasAttribute")) return false;
    const j_attr = jsNewString(ctx, attr);
    defer JS_FreeValue(ctx, j_attr);
    const res = rwCallMethod1(ctx, el, "hasAttribute", j_attr);
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn rwGetRootNode(ctx: *JSContext, el: JSValue): JSValue {
    if (!rwHasMethod(ctx, el, "getRootNode")) return jsNull();
    return rwCallMethod0(ctx, el, "getRootNode");
}

fn rwCallWinHelper(ctx: *JSContext, global_obj: JSValue, primary: [*c]const u8, fallback: [*c]const u8, argc: i32, argv: [*]const JSValue!): JSValue {
    let fn_val = rwGetPropStr(ctx, global_obj, primary);
    if (!JS_IsFunction(ctx, fn_val)) {
        JS_FreeValue(ctx, fn_val);
        fn_val = rwGetPropStr(ctx, global_obj, fallback);
    }
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return jsUndefined();
    const res = JS_Call(ctx, fn_val, global_obj, argc, argv);
    if (jsIsException(res)) {
        rwClearEx(ctx);
        return jsUndefined();
    }
    return res;
}

fn rwParseNonNegInt(s_raw: []const u8): i64? {
    const s = rwTrim(s_raw);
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

fn rwColorFeatureDefault(name: []const u8): i64? {
    if (rwEqlIgnoreCase(name, "color")) return 8;
    if (rwEqlIgnoreCase(name, "monochrome")) return 0;
    if (rwEqlIgnoreCase(name, "color-index")) return 0;
    return null;
}

fn rwEvalColorMediaFeature(inner_raw: []const u8): bool? {
    const inner = rwTrim(inner_raw);
    if (inner.len == 0) return null;
    // Colon form: (color: 8), (min-color: 1), (max-color: 8), (monochrome: 0), (color-index: 0)
    if (c_idx := rwIndexOf(inner, ":")) {
        const feat = rwTrim(inner[0..c_idx]);
        const val_s = rwTrim(inner[c_idx + 1 ..]);
        let mode: u8 = 0; // 0=eq, 1=min, 2=max
        let base_name = feat;
        if (rwStartsWithIgnoreCase(feat, "min-")) {
            mode = 1;
            base_name = feat[4..];
        } else if (rwStartsWithIgnoreCase(feat, "max-")) {
            mode = 2;
            base_name = feat[4..];
        }
        const cur_val = rwColorFeatureDefault(base_name) ?? return null;
        const rhs_val = rwParseNonNegInt(val_s) ?? return false;
        if (mode == 1) return cur_val >= rhs_val;
        if (mode == 2) return cur_val <= rhs_val;
        return cur_val == rhs_val;
    }
    // Boolean form: (color), (monochrome), (color-index)
    if (cur_val := rwColorFeatureDefault(inner)) {
        return cur_val > 0;
    }
    // Simple range form: (color >= 1), (1 <= color), (color > 0), etc.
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
        const lhs = rwTrim(inner[0..oi]);
        const op = inner[oi .. oi + op_len];
        const rhs = rwTrim(inner[oi + op_len ..]);
        if (rwIndexOf(rhs, "<") != null || rwIndexOf(rhs, ">") != null || rwIndexOf(rhs, "=") != null) return null;
        if (cur_l := rwColorFeatureDefault(lhs)) {
            const rv = rwParseNonNegInt(rhs) ?? return false;
            if (std.mem.eql(u8, op, "<")) return cur_l < rv;
            if (std.mem.eql(u8, op, "<=")) return cur_l <= rv;
            if (std.mem.eql(u8, op, ">")) return cur_l > rv;
            if (std.mem.eql(u8, op, ">=")) return cur_l >= rv;
            return cur_l == rv;
        }
        if (cur_r := rwColorFeatureDefault(rhs)) {
            const lv = rwParseNonNegInt(lhs) ?? return false;
            if (std.mem.eql(u8, op, "<")) return lv < cur_r;
            if (std.mem.eql(u8, op, "<=")) return lv <= cur_r;
            if (std.mem.eql(u8, op, ">")) return lv > cur_r;
            if (std.mem.eql(u8, op, ">=")) return lv >= cur_r;
            return lv == cur_r;
        }
    }
    return null;
}

fn rwNormalizeColorMediaFeatures(alloc: std.mem.Allocator, query: []const u8): []const u8 {
    if (rwIndexOfIgnoreCase(query, "color") == null && rwIndexOfIgnoreCase(query, "monochrome") == null) {
        return query;
    }
    let out = OwnedBytes.init(alloc);
    let changed = false;
    let i: usize = 0;
    while (i < query.len) {
        if (query[i] == '(') {
            if (close_idx := rwFindMatchingParen(query, i)) {
                const inner = query[i + 1 .. close_idx];
                if (rwIndexOf(inner, "(") == null) {
                    if (res := rwEvalColorMediaFeature(inner)) {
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
    if (!changed) return query;
    const owned = out.toOwnedSlice() catch return query;
    return owned;
}

fn rwEvaluateMediaQueryOnWin(ctx: *JSContext, target_win: JSValue, query: []const u8): bool {
    const mm = rwGetPropStr(ctx, target_win, "matchMedia");
    defer JS_FreeValue(ctx, mm);
    if (!JS_IsFunction(ctx, mm)) return true;
    const j_q = jsNewString(ctx, query);
    defer JS_FreeValue(ctx, j_q);
    let args: [1]JSValue = [j_q];
    const mql = JS_Call(ctx, mm, target_win, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, mql);
    if (jsIsException(mql)) {
        rwClearEx(ctx);
        return true;
    }
    return rwGetBoolProp(ctx, mql, "matches", true);
}

fn rwEvaluateMediaQuery(ctx: *JSContext, global_obj: JSValue, query: []const u8): bool {
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const norm_q = rwNormalizeColorMediaFeatures(arena.allocator(), query);
    return rwEvaluateMediaQueryOnWin(ctx, global_obj, norm_q);
}

fn rwParsePxCssValue(s_raw: []const u8): f64? {
    const s = rwTrim(s_raw);
    if (s.len > 2 && rwEqlIgnoreCase(s[s.len - 2 ..], "px")) {
        const num_s = rwTrim(s[0 .. s.len - 2]);
        const v = std.fmt.parseFloat(f64, num_s) catch return null;
        if (std.math.isFinite(v) && v >= 0.0) return v;
    }
    return null;
}

fn rwGetIframeElementForWin(ctx: *JSContext, win: JSValue, doc: JSValue): JSValue {
    if (rwIsValidObj(win)) {
        const fe1 = rwGetPropStr(ctx, win, "_frameElement");
        if (rwIsValidObj(fe1)) return fe1;
        JS_FreeValue(ctx, fe1);
        const fe2 = rwGetPropStr(ctx, win, "frameElement");
        if (rwIsValidObj(fe2)) return fe2;
        JS_FreeValue(ctx, fe2);
    }
    if (rwIsValidObj(doc)) {
        const fe3 = rwGetPropStr(ctx, doc, "_iframeElement");
        if (rwIsValidObj(fe3)) return fe3;
        JS_FreeValue(ctx, fe3);
    }
    return jsNull();
}

fn rwGetIframeDimFromEl(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, fe: JSValue, prop: [*c]const u8, attr_name: []const u8, fallback: f64): f64 {
    const st = rwGetPropStr(ctx, fe, "style");
    defer JS_FreeValue(ctx, st);
    if (rwIsValidObj(st)) {
        if (sv := rwGetStrProp(ctx, alloc, st, prop)) {
            if (px := rwParsePxCssValue(sv)) {
                if (px > 0.0) return px;
            }
        }
    }
    if (pv := rwGetStrProp(ctx, alloc, fe, prop)) {
        const p_trim = rwTrim(pv);
        if (p_trim.len > 0) {
            if (px := rwParsePxCssValue(p_trim)) {
                if (px > 0.0) return px;
            }
            const pf = std.fmt.parseFloat(f64, p_trim) catch -1.0;
            if (std.math.isFinite(pf) && pf > 0.0) return pf;
        }
    }
    if (rwHasMethod(ctx, fe, "getAttribute")) {
        if (av := rwGetAttribute(ctx, alloc, fe, attr_name)) {
            const a_trim = rwTrim(av);
            if (a_trim.len > 0) {
                if (px := rwParsePxCssValue(a_trim)) {
                    if (px > 0.0) return px;
                }
                const af = std.fmt.parseFloat(f64, a_trim) catch -1.0;
                if (std.math.isFinite(af) && af > 0.0) return af;
            }
        }
    }
    let nid: i32 = 0;
    const nid_v = rwGetPropStr(ctx, fe, "_nid");
    if (nid_v.tag == JS_TAG_INT) * = JS_ToInt32(ctx, &nid, nid_v);
    JS_FreeValue(ctx, nid_v);
    if (nid > 0) {
        const fn_val = rwGetPropStr(ctx, global_obj, "__capsurf_get_computed_prop");
        defer JS_FreeValue(ctx, fn_val);
        if (JS_IsFunction(ctx, fn_val)) {
            const j_prop = jsNewString(ctx, attr_name);
            defer JS_FreeValue(ctx, j_prop);
            let args: [2]JSValue = [jsInt(nid), j_prop];
            const res = JS_Call(ctx, fn_val, global_obj, 2, unsafe { @ptrCast(&args[0]) });
            defer JS_FreeValue(ctx, res);
            if (jsIsException(res)) {
                rwClearEx(ctx);
            } else if (res.tag == JS_TAG_STRING) {
                if (cv := rwToAllocStr(ctx, alloc, res)) {
                    if (px := rwParsePxCssValue(cv)) {
                        if (px > 0.0) return px;
                    }
                }
            }
        }
    }
    return fallback;
}

fn rwHasJsOnlyMediaFeature(q: []const u8): bool {
    const js_feats: [11][]const u8 = [
        "device-", "resolution", "aspect-ratio", "prefers-", "hover",
        "em", "display-mode", "display-state", "dynamic-range",
        "forced-colors", "inverted-colors",
    ];
    for (jf of js_feats) {
        if (rwIndexOfIgnoreCase(q, jf) != null) return true;
    }
    return false;
}

fn rwEvaluateMediaQueryForEl(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, element: JSValue, query: []const u8): bool {
    const norm_q = rwNormalizeColorMediaFeatures(alloc, query);
    let target_win = global_obj;
    let owned_win: JSValue = jsNull();
    if (rwIsValidObj(element)) {
        const doc = rwGetPropStr(ctx, element, "ownerDocument");
        defer JS_FreeValue(ctx, doc);
        if (rwIsValidObj(doc)) {
            const win = rwGetPropStr(ctx, doc, "defaultView");
            if (rwIsValidObj(win)) {
                owned_win = win;
                target_win = owned_win;
            } else {
                JS_FreeValue(ctx, win);
            }
        }
    }
    defer JS_FreeValue(ctx, owned_win);

    const native_eval = rwGetPropStr(ctx, global_obj, "__capsurf_eval_media_query");
    defer JS_FreeValue(ctx, native_eval);
    if (JS_IsFunction(ctx, native_eval) && !rwHasJsOnlyMediaFeature(norm_q)) {
        const dims = rwGetElementViewDims(ctx, global_obj, element);
        let cur_media: []const u8 = "screen";
        const em_v = rwGetPropStr(ctx, target_win, "__capsurf_emulated_media");
        defer JS_FreeValue(ctx, em_v);
        if (em_v.tag == JS_TAG_STRING) {
            if (es := rwToAllocStr(ctx, alloc, em_v)) {
                if (es.len > 0) cur_media = es;
            }
        } else {
            const g_em = rwGetPropStr(ctx, global_obj, "__capsurf_emulated_media");
            defer JS_FreeValue(ctx, g_em);
            if (g_em.tag == JS_TAG_STRING) {
                if (ges := rwToAllocStr(ctx, alloc, g_em)) {
                    if (ges.len > 0) cur_media = ges;
                }
            }
        }
        const j_q = jsNewString(ctx, norm_q);
        const j_m = jsNewString(ctx, cur_media);
        defer JS_FreeValue(ctx, j_q);
        defer JS_FreeValue(ctx, j_m);
        let args: [4]JSValue = [j_q, jsFloat(dims.vw), jsFloat(dims.vh), j_m];
        const res = JS_Call(ctx, native_eval, global_obj, 4, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, res);
        if (jsIsException(res)) {
            rwClearEx(ctx);
        } else if (res.tag == JS_TAG_BOOL) {
            return JS_ToBool(ctx, res) > 0;
        }
    }

    if (rwIsValidObj(owned_win)) {
        const mm = rwGetPropStr(ctx, owned_win, "matchMedia");
        const is_fn = JS_IsFunction(ctx, mm);
        JS_FreeValue(ctx, mm);
        if (is_fn) {
            return rwEvaluateMediaQueryOnWin(ctx, owned_win, norm_q);
        }
    }
    return rwEvaluateMediaQueryOnWin(ctx, global_obj, norm_q);
}

struct RwVpDims {
    vw: f64,
    vh: f64,
}

struct RwIframeVpCacheEntry {
    valid: bool = false,
    ctx_ptr: usize = 0,
    global_ptr: u64 = 0,
    doc_ptr: u64 = 0,
    fe_ptr: u64 = 0,
    fe_nid: i32 = 0,
    base_vw: f64 = 0.0,
    base_vh: f64 = 0.0,
    parent_css_sig: u64 = 0,
    vw: f64 = 0.0,
    vh: f64 = 0.0,
}

struct RwReadonlyCacheEntry {
    ctx_ptr: usize,
    el_ptr: u64,
    pseudo_hash: u64,
    map: JSValue,
}

@tls let g_in_rw_view_dims: bool = false;
@tls let g_rw_cached_vw: f64 = 0.0;
@tls let g_rw_cached_vh: f64 = 0.0;
@tls let g_rw_vp_depth: u32 = 0;
@tls let g_rw_vp_has: bool = false;
@tls let g_rw_vp_doc_ptr: u64 = 0;
@tls let g_rw_vp_val: RwVpDims = RwVpDims{ vw: 0.0, vh: 0.0 };
@tls let g_rw_ro_cache: [32]RwReadonlyCacheEntry = undefined;
@tls let g_rw_ro_cache_len: usize = 0;
@tls let g_rw_iframe_vp_cache: [8]RwIframeVpCacheEntry = [
    RwIframeVpCacheEntry{}, RwIframeVpCacheEntry{}, RwIframeVpCacheEntry{}, RwIframeVpCacheEntry{},
    RwIframeVpCacheEntry{}, RwIframeVpCacheEntry{}, RwIframeVpCacheEntry{}, RwIframeVpCacheEntry{},
];

fn rwClearReadonlyCache(ctx: *JSContext) {
    let i: usize = 0;
    while (i < g_rw_ro_cache_len) : (i += 1) {
        JS_FreeValue(ctx, g_rw_ro_cache[i].map);
    }
    g_rw_ro_cache_len = 0;
}

fn rwPseudoHash(s: []const u8): u64 {
    if (s.len == 0) return 0;
    return rwVpHashMixBytes(14695981039346656037, s);
}

fn rwVpHashMixU64(h_in: u64, v: u64): u64 {
    let h = h_in ^ v;
    h *%= 0x100000001b3;
    return h;
}

fn rwVpHashMixBytes(h_in: u64, s: []const u8): u64 {
    let h = h_in;
    for (b of s) {
        h ^= @as(u64, b);
        h *%= 0x100000001b3;
    }
    return rwVpHashMixU64(h, @as(u64, s.len));
}

fn rwVpHashJsVal(ctx: *JSContext, v: JSValue, h_in: u64): u64 {
    if (v.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
        if (ptr != null) {
            defer JS_FreeCString(ctx, ptr);
            return rwVpHashMixBytes(h_in, unsafe { ptr.?[0..len] });
        }
        rwClearEx(ctx);
    } else if (v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64) {
        return rwVpHashMixU64(h_in, unsafe { v.u.uint64 });
    } else if (v.tag == JS_TAG_NULL || v.tag == JS_TAG_UNDEFINED) {
        return rwVpHashMixU64(h_in, 0x9e3779b97f4a7c15);
    }
    return rwVpHashMixU64(h_in, @as(u64, @bitCast(@as(i64, v.tag))));
}

fn rwVpHashJsProp(ctx: *JSContext, obj: JSValue, prop: [*c]const u8, h_in: u64): u64 {
    const v = rwGetPropStr(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    return rwVpHashJsVal(ctx, v, h_in);
}

fn rwSheetTextHasDomDepSel(t: []const u8): bool {
    if (rwIndexOf(t, "~") != null || rwIndexOf(t, "+") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":has(") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":empty") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":last-") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":nth-") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":only-") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":first-") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":target") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":checked") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":valid") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":invalid") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":state(") != null) return true;
    if (rwIndexOfIgnoreCase(t, ":defined") != null) return true;
    return false;
}

fn rwIsStaticCacheableTag(ctx: *JSContext, element: JSValue): bool {
    if (!rwIsValidObj(element)) return false;
    const tn_v = rwGetPropStr(ctx, element, "tagName");
    defer JS_FreeValue(ctx, tn_v);
    if (tn_v.tag != JS_TAG_STRING) return false;
    let tlen: usize = 0;
    const tptr = JS_ToCStringLen2(ctx, &tlen, tn_v, 0);
    if (tptr == null) {
        rwClearEx(ctx);
        return false;
    }
    defer JS_FreeCString(ctx, tptr);
    const tag = unsafe { tptr.?[0..tlen] };
    if (rwEqlIgnoreCase(tag, "input") ||
        rwEqlIgnoreCase(tag, "select") ||
        rwEqlIgnoreCase(tag, "option") ||
        rwEqlIgnoreCase(tag, "textarea") ||
        rwEqlIgnoreCase(tag, "details") ||
        rwEqlIgnoreCase(tag, "dialog") ||
        rwEqlIgnoreCase(tag, "fieldset") ||
        rwEqlIgnoreCase(tag, "progress") ||
        rwEqlIgnoreCase(tag, "meter")) {
        return false;
    }
    return true;
}

fn rwComputeAncInlineSig(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue): u64 {
    * = alloc;
    let h: u64 = 0xcbf29ce484222325;
    if (!rwIsValidObj(element)) return h & @as(u64, 0x1fffffffffffff);
    let cur = rwGetFlatParent(ctx, element);
    let depth: u32 = 0;
    while (rwIsValidObj(cur) && rwGetIntProp(ctx, cur, "nodeType", 0) == 1 && depth < 128) : (depth += 1) {
        h = rwVpHashMixU64(h, unsafe { cur.u.uint64 });
        const cst = rwGetPropStr(ctx, cur, "_styleCascadeText");
        let has_cst = false;
        if (cst.tag == JS_TAG_STRING) {
            let slen: usize = 0;
            const sptr = JS_ToCStringLen2(ctx, &slen, cst, 0);
            if (sptr != null) {
                defer JS_FreeCString(ctx, sptr);
                if (slen > 0) {
                    h = rwVpHashMixBytes(h, unsafe { sptr.?[0..slen] });
                    has_cst = true;
                }
            } else {
                rwClearEx(ctx);
            }
        }
        JS_FreeValue(ctx, cst);
        if (!has_cst) {
            if (rwHasMethod(ctx, cur, "getAttribute")) {
                const ga_fn = rwGetPropStr(ctx, cur, "getAttribute");
                defer JS_FreeValue(ctx, ga_fn);
                if (JS_IsFunction(ctx, ga_fn)) {
                    const key_s = jsNewString(ctx, "style");
                    defer JS_FreeValue(ctx, key_s);
                    let ga_args: [1]JSValue = [key_s];
                    const sv = JS_Call(ctx, ga_fn, cur, 1, unsafe { @ptrCast(&ga_args[0]) });
                    if (jsIsException(sv)) {
                        rwClearEx(ctx);
                        h = rwVpHashMixU64(h, 0);
                    } else {
                        defer JS_FreeValue(ctx, sv);
                        h = rwVpHashJsVal(ctx, sv, h);
                    }
                } else {
                    h = rwVpHashMixU64(h, 0);
                }
            } else {
                h = rwVpHashMixU64(h, 0);
            }
        }
        const next_p = rwGetFlatParent(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next_p;
    }
    JS_FreeValue(ctx, cur);
    return h & @as(u64, 0x1fffffffffffff);
}

fn rwComputeAncDomSig(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue): u64 {
    * = alloc;
    let h: u64 = 0xcbf29ce484222325;
    if (!rwIsValidObj(element)) return h & @as(u64, 0x1fffffffffffff);
    let cur = JS_DupValue(ctx, element);
    let depth: u32 = 0;
    while (rwIsValidObj(cur) && rwGetIntProp(ctx, cur, "nodeType", 0) == 1 && depth < 128) : (depth += 1) {
        h = rwVpHashMixU64(h, unsafe { cur.u.uint64 });
        const dn = rwGetBoolProp(ctx, cur, "_displayNone", false);
        h = rwVpHashMixU64(h, if (dn) @as(u64, 1) else @as(u64, 0));
        h = rwVpHashJsProp(ctx, cur, "_styleCascadeText", h);

        const attr_list = rwGetPropStr(ctx, cur, "_attrList");
        if (JS_IsArray(attr_list)) {
            const alen = rwGetArrayLen(ctx, attr_list);
            h = rwVpHashMixU64(h, @as(u64, alen));
            let ai: u32 = 0;
            while (ai < alen) : (ai += 1) {
                const item = JS_GetPropertyUint32(ctx, attr_list, ai);
                defer JS_FreeValue(ctx, item);
                if (!rwIsValidObj(item)) continue;
                h = rwVpHashJsProp(ctx, item, "name", h);
                h = rwVpHashMixU64(h, 61);
                h = rwVpHashJsProp(ctx, item, "value", h);
            }
            JS_FreeValue(ctx, attr_list);
        } else {
            JS_FreeValue(ctx, attr_list);
            const attrs_nm = rwGetPropStr(ctx, cur, "attributes");
            defer JS_FreeValue(ctx, attrs_nm);
            if (rwIsValidObj(attrs_nm)) {
                const alen = rwGetArrayLen(ctx, attrs_nm);
                h = rwVpHashMixU64(h, @as(u64, alen));
                let ai: u32 = 0;
                while (ai < alen) : (ai += 1) {
                    const item = JS_GetPropertyUint32(ctx, attrs_nm, ai);
                    defer JS_FreeValue(ctx, item);
                    if (!rwIsValidObj(item)) continue;
                    h = rwVpHashJsProp(ctx, item, "name", h);
                    h = rwVpHashMixU64(h, 61);
                    h = rwVpHashJsProp(ctx, item, "value", h);
                }
            } else {
                h = rwVpHashMixU64(h, 0);
            }
        }
        const next_p = rwGetFlatParent(ctx, cur);
        JS_FreeValue(ctx, cur);
        cur = next_p;
    }
    JS_FreeValue(ctx, cur);
    return h & @as(u64, 0x1fffffffffffff);
}

fn rwVpHashContainerStyleChildren(ctx: *JSContext, container: JSValue, h_in: u64): u64 {
    if (!rwIsValidObj(container)) return rwVpHashMixU64(h_in, 0);
    const ch = rwGetPropStr(ctx, container, "_children");
    defer JS_FreeValue(ctx, ch);
    if (!rwIsValidObj(ch)) return rwVpHashMixU64(h_in, 0);
    const clen = rwGetArrayLen(ctx, ch);
    let h = rwVpHashMixU64(h_in, @as(u64, clen));
    if (clen > 128) return 0;
    let i: u32 = 0;
    while (i < clen) : (i += 1) {
        const node = JS_GetPropertyUint32(ctx, ch, i);
        defer JS_FreeValue(ctx, node);
        if (!rwIsValidObj(node)) continue;
        h = rwVpHashMixU64(h, unsafe { node.u.uint64 });
        const tn_v = rwGetPropStr(ctx, node, "tagName");
        defer JS_FreeValue(ctx, tn_v);
        if (tn_v.tag == JS_TAG_STRING) {
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tn_v, 0);
            if (tptr != null) {
                defer JS_FreeCString(ctx, tptr);
                const tslice = unsafe { tptr.?[0..tlen] };
                if (rwEqlIgnoreCase(tslice, "STYLE")) {
                    const sh = rwGetPropStr(ctx, node, "_sheet");
                    defer JS_FreeValue(ctx, sh);
                    if (rwIsValidObj(sh)) {
                        h = rwVpHashJsProp(ctx, sh, "_hasCssomMutation", h);
                        h = rwVpHashJsProp(ctx, sh, "_cascadeCssText", h);
                    }
                    h = rwVpHashJsProp(ctx, node, "textContent", h);
                } else if (rwEqlIgnoreCase(tslice, "LINK")) {
                    h = rwVpHashJsProp(ctx, node, "href", h);
                    h = rwVpHashJsProp(ctx, node, "rel", h);
                    h = rwVpHashJsProp(ctx, node, "media", h);
                    h = rwVpHashJsProp(ctx, node, "disabled", h);
                }
            } else {
                rwClearEx(ctx);
            }
        }
    }
    return h;
}

fn rwComputeIframeParentCssSig(ctx: *JSContext, fe: JSValue): u64 {
    let h: u64 = 0xcbf29ce484222325;
    h = rwVpHashJsProp(ctx, fe, "_styleCascadeText", h);
    h = rwVpHashJsProp(ctx, fe, "width", h);
    h = rwVpHashJsProp(ctx, fe, "height", h);
    const attrs = rwGetPropStr(ctx, fe, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    if (rwIsValidObj(attrs)) {
        h = rwVpHashMixU64(h, 1);
        h = rwVpHashJsProp(ctx, attrs, "style", h);
        h = rwVpHashJsProp(ctx, attrs, "width", h);
        h = rwVpHashJsProp(ctx, attrs, "height", h);
        h = rwVpHashJsProp(ctx, attrs, "class", h);
        h = rwVpHashJsProp(ctx, attrs, "id", h);
    } else {
        h = rwVpHashMixU64(h, 0);
    }
    const pdoc = rwGetPropStr(ctx, fe, "ownerDocument");
    defer JS_FreeValue(ctx, pdoc);
    if (!rwIsValidObj(pdoc)) return h;
    h = rwVpHashMixU64(h, unsafe { pdoc.u.uint64 });
    const head = rwGetPropStr(ctx, pdoc, "head");
    defer JS_FreeValue(ctx, head);
    const hh = rwVpHashContainerStyleChildren(ctx, head, h);
    if (hh == 0) return 0;
    h = hh;
    const body = rwGetPropStr(ctx, pdoc, "body");
    defer JS_FreeValue(ctx, body);
    const bh = rwVpHashContainerStyleChildren(ctx, body, h);
    if (bh == 0) return 0;
    h = bh;
    const sn_cache = rwGetPropStr(ctx, pdoc, "_cachedStyleNodes");
    defer JS_FreeValue(ctx, sn_cache);
    if (rwIsValidObj(sn_cache)) {
        const nodes = rwGetPropStr(ctx, sn_cache, "nodes");
        defer JS_FreeValue(ctx, nodes);
        if (rwIsValidObj(nodes)) {
            const nlen = rwGetArrayLen(ctx, nodes);
            h = rwVpHashMixU64(h, @as(u64, nlen));
            let ni: u32 = 0;
            while (ni < nlen) : (ni += 1) {
                const sn = JS_GetPropertyUint32(ctx, nodes, ni);
                defer JS_FreeValue(ctx, sn);
                if (rwIsValidObj(sn)) {
                    h = rwVpHashMixU64(h, unsafe { sn.u.uint64 });
                    h = rwVpHashJsProp(ctx, sn, "_cachedHashVal", h);
                    h = rwVpHashJsProp(ctx, sn, "_cachedHashText", h);
                }
            }
        }
    }
    return h;
}

fn rwGetElementViewDims(ctx: *JSContext, global_obj: JSValue, element: JSValue): RwVpDims {
    if (g_in_rw_view_dims) {
        return RwVpDims{
            vw: if (g_rw_cached_vw > 0.0) g_rw_cached_vw else 800.0,
            vh: if (g_rw_cached_vh > 0.0) g_rw_cached_vh else 600.0,
        };
    }
    if (g_rw_vp_depth > 0 && g_rw_vp_has && rwIsValidObj(element)) {
        const chk_doc = rwGetPropStr(ctx, element, "ownerDocument");
        defer JS_FreeValue(ctx, chk_doc);
        if (rwIsValidObj(chk_doc)) {
            const chk_ptr = unsafe { chk_doc.u.uint64 };
            if (chk_ptr == g_rw_vp_doc_ptr) return g_rw_vp_val;
        }
    }
    g_in_rw_view_dims = true;
    defer { g_in_rw_view_dims = false; }

    let target = global_obj;
    let owned_win: JSValue = jsNull();
    let owned_doc: JSValue = jsNull();
    if (rwIsValidObj(element)) {
        const doc = rwGetPropStr(ctx, element, "ownerDocument");
        if (rwIsValidObj(doc)) {
            owned_doc = doc;
            const win = rwGetPropStr(ctx, doc, "defaultView");
            if (rwIsValidObj(win)) {
                owned_win = win;
                target = owned_win;
            } else {
                JS_FreeValue(ctx, win);
            }
        } else {
            JS_FreeValue(ctx, doc);
        }
    }
    defer JS_FreeValue(ctx, owned_win);
    defer JS_FreeValue(ctx, owned_doc);

    let fe: JSValue = jsNull();
    let has_fe = false;
    let ctx_ptr: usize = 0;
    let global_ptr: u64 = 0;
    let doc_ptr: u64 = 0;
    let fe_ptr: u64 = 0;
    let fe_nid: i32 = 0;
    let parent_css_sig: u64 = 0;
    let slot: usize = 0;
    if (rwIsValidObj(owned_win) || rwIsValidObj(owned_doc)) {
        fe = rwGetIframeElementForWin(ctx, owned_win, owned_doc);
        if (rwIsValidObj(fe)) {
            has_fe = true;
            ctx_ptr = unsafe { @intFromPtr(ctx) };
            global_ptr = unsafe { global_obj.u.uint64 };
            doc_ptr = if (rwIsValidObj(owned_doc)) unsafe { owned_doc.u.uint64 } else 0;
            fe_ptr = unsafe { fe.u.uint64 };
            fe_nid = rwGetIntProp(ctx, fe, "_nid", 0);
            parent_css_sig = rwComputeIframeParentCssSig(ctx, fe);
            slot = @as(usize, @intCast((doc_ptr ^ fe_ptr) & 7));
            if (parent_css_sig != 0) {
                const ent = g_rw_iframe_vp_cache[slot];
                if (ent.valid &&
                    ent.ctx_ptr == ctx_ptr &&
                    ent.global_ptr == global_ptr &&
                    ent.doc_ptr == doc_ptr &&
                    ent.fe_ptr == fe_ptr &&
                    ent.fe_nid == fe_nid &&
                    ent.parent_css_sig == parent_css_sig) {
                    const cached_res = RwVpDims{ vw: ent.vw, vh: ent.vh };
                    if (cached_res.vw > 0.0) g_rw_cached_vw = cached_res.vw;
                    if (cached_res.vh > 0.0) g_rw_cached_vh = cached_res.vh;
                    if (g_rw_vp_depth > 0 && rwIsValidObj(owned_doc)) {
                        g_rw_vp_has = true;
                        g_rw_vp_doc_ptr = doc_ptr;
                        g_rw_vp_val = cached_res;
                    }
                    return cached_res;
                }
            }
        }
    }
    defer JS_FreeValue(ctx, fe);

    const prev_vp = rwGetBoolProp(ctx, global_obj, "__capsurf_in_vp_dims", false);
    * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_in_vp_dims", jsBool(true));
    defer { * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_in_vp_dims", jsBool(prev_vp)); }

    let vw = rwGetFloatProp(ctx, target, "innerWidth", 0.0);
    let vh = rwGetFloatProp(ctx, target, "innerHeight", 0.0);
    if (vw > 0.0) g_rw_cached_vw = vw;
    if (vh > 0.0) g_rw_cached_vh = vh;
    if (has_fe) {
        let arena_inst = std.heap.ArenaAllocator.init(std.heap.c_allocator);
        defer arena_inst.deinit();
        const tmp_alloc = arena_inst.allocator();
        vw = rwGetIframeDimFromEl(ctx, global_obj, tmp_alloc, fe, "width", "width", if (vw > 0.0) vw else 300.0);
        vh = rwGetIframeDimFromEl(ctx, global_obj, tmp_alloc, fe, "height", "height", if (vh > 0.0) vh else 150.0);
        if (parent_css_sig != 0) {
            g_rw_iframe_vp_cache[slot] = RwIframeVpCacheEntry{
                valid: true,
                ctx_ptr: ctx_ptr,
                global_ptr: global_ptr,
                doc_ptr: doc_ptr,
                fe_ptr: fe_ptr,
                fe_nid: fe_nid,
                base_vw: 0.0,
                base_vh: 0.0,
                parent_css_sig: parent_css_sig,
                vw: vw,
                vh: vh,
            };
        }
    }
    if (vw > 0.0) g_rw_cached_vw = vw;
    if (vh > 0.0) g_rw_cached_vh = vh;
    const res = RwVpDims{ vw: vw, vh: vh };
    if (g_rw_vp_depth > 0 && rwIsValidObj(owned_doc)) {
        g_rw_vp_has = true;
        g_rw_vp_doc_ptr = unsafe { owned_doc.u.uint64 };
        g_rw_vp_val = res;
    }
    return res;
}

fn rwEvaluateSupportsCondition(ctx: *JSContext, global_obj: JSValue, cond: []const u8): bool {
    const css_obj = rwGetPropStr(ctx, global_obj, "CSS");
    defer JS_FreeValue(ctx, css_obj);
    if (!rwIsValidObj(css_obj)) return true;
    const sup_fn = rwGetPropStr(ctx, css_obj, "supports");
    defer JS_FreeValue(ctx, sup_fn);
    if (!JS_IsFunction(ctx, sup_fn)) return true;
    const j_c = jsNewString(ctx, rwTrim(cond));
    defer JS_FreeValue(ctx, j_c);
    let args: [1]JSValue = [j_c];
    const res = JS_Call(ctx, sup_fn, css_obj, 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        rwClearEx(ctx);
        return false;
    }
    return JS_ToBool(ctx, res) > 0;
}

fn rwCssSupports2(ctx: *JSContext, global_obj: JSValue, prop: []const u8, val: []const u8): bool {
    const css_obj = rwGetPropStr(ctx, global_obj, "CSS");
    defer JS_FreeValue(ctx, css_obj);
    if (!rwIsValidObj(css_obj)) return true;
    const sup_fn = rwGetPropStr(ctx, css_obj, "supports");
    defer JS_FreeValue(ctx, sup_fn);
    if (!JS_IsFunction(ctx, sup_fn)) return true;
    const j_p = jsNewString(ctx, prop);
    const j_v = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, j_p);
    defer JS_FreeValue(ctx, j_v);
    let args: [2]JSValue = [j_p, j_v];
    const res = JS_Call(ctx, sup_fn, css_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) {
        rwClearEx(ctx);
        return false;
    }
    return JS_ToBool(ctx, res) > 0;
}

fn rwMatchesSelector(ctx: *JSContext, global_obj: JSValue, el: JSValue, sel: []const u8, pseudo: []const u8): bool {
    const j_sel = jsNewString(ctx, sel);
    const j_pseudo = jsNewString(ctx, pseudo);
    defer JS_FreeValue(ctx, j_sel);
    defer JS_FreeValue(ctx, j_pseudo);
    let args: [3]JSValue = [el, j_sel, j_pseudo];
    const res = rwCallWinHelper(ctx, global_obj, "__capsurf_win_matchesSelector", "matchesSelector", 3, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) > 0;
}

fn rwElementMatches(ctx: *JSContext, global_obj: JSValue, el: JSValue, sel: []const u8): bool {
    if (rwHasMethod(ctx, el, "matches")) {
        const j_sel = jsNewString(ctx, sel);
        defer JS_FreeValue(ctx, j_sel);
        const m_fn = rwGetPropStr(ctx, el, "matches");
        defer JS_FreeValue(ctx, m_fn);
        let args: [1]JSValue = [j_sel];
        const res = JS_Call(ctx, m_fn, el, 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(res)) {
            defer JS_FreeValue(ctx, res);
            return JS_ToBool(ctx, res) > 0;
        }
        rwClearEx(ctx);
        return false;
    }
    return rwMatchesSelector(ctx, global_obj, el, sel, "");
}

fn rwParseCssRulesInto(ctx: *JSContext, global_obj: JSValue, element: JSValue, css_text_or_list: JSValue, target_map: JSValue, pseudo: []const u8, mode_opt: ([]const u8)?) {
    const j_pseudo = jsNewString(ctx, pseudo);
    defer JS_FreeValue(ctx, j_pseudo);
    if (mode := mode_opt) {
        const j_mode = jsNewString(ctx, mode);
        defer JS_FreeValue(ctx, j_mode);
        let args: [5]JSValue = [element, css_text_or_list, target_map, j_pseudo, j_mode];
        const r = rwCallWinHelper(ctx, global_obj, "__capsurf_win_parseCssRulesInto", "parseCssRulesInto", 5, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
    } else {
        let args: [4]JSValue = [element, css_text_or_list, target_map, j_pseudo];
        const r = rwCallWinHelper(ctx, global_obj, "__capsurf_win_parseCssRulesInto", "parseCssRulesInto", 4, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
    }
}

fn rwParseDeclarationsBlockInto(ctx: *JSContext, global_obj: JSValue, element: JSValue, decl_block: []const u8, target_map: JSValue, imp_filter_opt: ([]const u8)?) {
    const j_decl = jsNewString(ctx, decl_block);
    defer JS_FreeValue(ctx, j_decl);
    if (imp := imp_filter_opt) {
        const j_imp = jsNewString(ctx, imp);
        defer JS_FreeValue(ctx, j_imp);
        let args: [4]JSValue = [element, j_decl, target_map, j_imp];
        const r = rwCallWinHelper(ctx, global_obj, "__capsurf_win_parseDeclarationsBlockInto", "parseDeclarationsBlockInto", 4, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
    } else {
        let args: [3]JSValue = [element, j_decl, target_map];
        const r = rwCallWinHelper(ctx, global_obj, "__capsurf_win_parseDeclarationsBlockInto", "parseDeclarationsBlockInto", 3, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, r);
    }
}

fn rwParseDeclarationsBlockIntoWithSnap(ctx: *JSContext, global_obj: JSValue, element: JSValue, decl_block: []const u8, target_map: JSValue, imp_filter_opt: ([]const u8)?, prev_layer_snap: JSValue, prev_rule_snap: JSValue) {
    const j_decl = jsNewString(ctx, decl_block);
    defer JS_FreeValue(ctx, j_decl);
    const j_imp = jsNewString(ctx, imp_filter_opt ?? "");
    defer JS_FreeValue(ctx, j_imp);
    let args: [6]JSValue = [element, j_decl, target_map, j_imp, prev_layer_snap, prev_rule_snap];
    const r = rwCallWinHelper(ctx, global_obj, "__capsurf_win_parseDeclarationsBlockInto", "parseDeclarationsBlockInto", 6, unsafe { @ptrCast(&args[0]) });
    JS_FreeValue(ctx, r);
}

fn rwEvalCssLengthExpr(ctx: *JSContext, global_obj: JSValue, expr: []const u8, ref_px: f64, fs_px: f64, lh_px_opt: f64?): f64? {
    const j_expr = jsNewString(ctx, expr);
    defer JS_FreeValue(ctx, j_expr);
    const j_ref = jsFloat(ref_px);
    const j_fs = jsFloat(fs_px);
    let res: JSValue = jsUndefined();
    if (lh := lh_px_opt) {
        const j_lh = jsFloat(lh);
        let args: [4]JSValue = [j_expr, j_ref, j_fs, j_lh];
        res = rwCallWinHelper(ctx, global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 4, unsafe { @ptrCast(&args[0]) });
    } else {
        let args: [3]JSValue = [j_expr, j_ref, j_fs];
        res = rwCallWinHelper(ctx, global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 3, unsafe { @ptrCast(&args[0]) });
    }
    defer JS_FreeValue(ctx, res);
    if (rwIsNullOrUndef(res)) return null;
    let out: f64 = 0.0;
    if (JS_ToFloat64(ctx, &out, res) != 0) {
        rwClearEx(ctx);
        return null;
    }
    if (std.math.isNan(out) || std.math.isInf(out)) return null;
    return out;
}

fn rwFindMatchingParen(s: []const u8, open_idx: usize): usize? {
    let depth: usize = 0;
    let i = open_idx;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') {
            depth += 1;
        } else if (s[i] == ')') {
            if (depth <= 1) return i;
            depth -= 1;
        }
    }
    return null;
}

fn rwHasAngleUnit(s: []const u8): bool {
    return rwIndexOfIgnoreCase(s, "deg") != null ||
        rwIndexOfIgnoreCase(s, "rad") != null ||
        rwIndexOfIgnoreCase(s, "grad") != null ||
        rwIndexOfIgnoreCase(s, "turn") != null;
}

fn rwEvalCssAngleExpr(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, expr: []const u8, fs_px: f64): f64? {
    // Pass 1: evaluate length-based sign(...)/abs(...) and trig sin(...)/cos(...)/tan(...) sub-expressions
    let pass1 = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < expr.len) {
        let matched_len: usize = 0;
        let is_trig = false;
        if (i == 0 || !rwIsIdentChar(expr[i - 1])) {
            if (rwStartsWithIgnoreCase(expr[i..], "sign(")) {
                matched_len = 5;
            } else if (rwStartsWithIgnoreCase(expr[i..], "abs(")) {
                matched_len = 4;
            } else if (rwStartsWithIgnoreCase(expr[i..], "sin(") || rwStartsWithIgnoreCase(expr[i..], "cos(") || rwStartsWithIgnoreCase(expr[i..], "tan(")) {
                matched_len = 4;
                is_trig = true;
            }
        }
        if (matched_len > 0) {
            if (close_idx := rwFindMatchingParen(expr, i + matched_len - 1)) {
                const inner = expr[i + matched_len .. close_idx];
                if (is_trig || !rwHasAngleUnit(inner)) {
                    if (v := rwEvalCssLengthExpr(ctx, global_obj, expr[i .. close_idx + 1], 0.0, fs_px, null)) {
                        const s = unsafe { std.fmt.allocPrint(alloc, "{d}", .{v}) } catch rwFormatFixed6Clean(alloc, v);
                        pass1.appendSlice(s) catch {};
                        i = close_idx + 1;
                        continue;
                    }
                }
            }
        }
        pass1.appendByte(expr[i]) catch {};
        i += 1;
    }

    // Pass 2: normalize angle units (deg/rad/grad/turn) to unitless degree numbers
    const p1 = pass1.items;
    let pass2 = OwnedBytes.init(alloc);
    let j: usize = 0;
    while (j < p1.len) {
        const prev_ok = (j == 0) || !rwIsIdentChar(p1[j - 1]);
        if (prev_ok && (rwIsDigit(p1[j]) || (p1[j] == '.' && j + 1 < p1.len && rwIsDigit(p1[j + 1])))) {
            let k = j;
            while (k < p1.len && rwIsDigit(p1[k])) : (k += 1) {}
            if (k < p1.len && p1[k] == '.') {
                k += 1;
                while (k < p1.len && rwIsDigit(p1[k])) : (k += 1) {}
            }
            if (k < p1.len && (p1[k] == 'e' || p1[k] == 'E')) {
                let ek = k + 1;
                if (ek < p1.len && (p1[ek] == '+' || p1[ek] == '-')) ek += 1;
                if (ek < p1.len && rwIsDigit(p1[ek])) {
                    k = ek;
                    while (k < p1.len && rwIsDigit(p1[k])) : (k += 1) {}
                }
            }
            const num_s = p1[j..k];
            let unit_end = k;
            while (unit_end < p1.len && rwIsAlpha(p1[unit_end])) : (unit_end += 1) {}
            if (unit_end > k && (unit_end == p1.len || !rwIsIdentChar(p1[unit_end]))) {
                const unit_s = p1[k..unit_end];
                if (n := std.fmt.parseFloat(f64, num_s) catch null) {
                    let deg_val: f64? = null;
                    if (rwEqlIgnoreCase(unit_s, "deg")) deg_val = n
                    else if (rwEqlIgnoreCase(unit_s, "rad")) deg_val = (n * 180.0) / std.math.pi
                    else if (rwEqlIgnoreCase(unit_s, "grad")) deg_val = n * 0.9
                    else if (rwEqlIgnoreCase(unit_s, "turn")) deg_val = n * 360.0;
                    if (dv := deg_val) {
                        const ds = unsafe { std.fmt.allocPrint(alloc, "{d}", .{dv}) } catch rwFormatFixed6Clean(alloc, dv);
                        pass2.appendSlice(ds) catch {};
                        j = unit_end;
                        continue;
                    }
                }
            }
        }
        pass2.appendByte(p1[j]) catch {};
        j += 1;
    }

    return rwEvalCssLengthExpr(ctx, global_obj, pass2.items, 0.0, fs_px, null);
}

const RwCssMathUnit = enum {
    none,
    px,
    pct,
    deg,
    sec,
};

const RwCssMathVal = struct {
    val: f64,
    unit: RwCssMathUnit,
    has_px: bool,
    has_pct: bool,
    px_dim: i32 = 0,
    pct_dim: i32 = 0,
    deg_dim: i32 = 0,
    sec_dim: i32 = 0,
};

const RwSiblingStats = struct {
    idx: f64,
    cnt: f64,
};

const RwCssMathParser = struct {
    alloc: std.mem.Allocator,
    s: []const u8,
    pos: usize,
    fs_px: f64,
    sib_idx: f64,
    sib_cnt: f64,
    depth: i32,
};

fn rwMathSkipWs(p: *RwCssMathParser) {
    while (p.pos < p.s.len && rwIsWs(p.s[p.pos])) : (p.pos += 1) {}
}

fn rwMathIsNanOrInf(v: f64): bool {
    return std.math.isNan(v) || std.math.isInf(v);
}

fn rwMathHasRelevantKeyword(s: []const u8): bool {
    if (rwIndexOfIgnoreCase(s, "infinity") != null) return true;
    if (rwIndexOfIgnoreCase(s, "nan") != null) return true;
    if (rwIndexOfIgnoreCase(s, "calc-mix(") != null) return true;
    if (rwIndexOfIgnoreCase(s, "sign(") != null) return true;
    if (rwIndexOfIgnoreCase(s, "sibling-index") != null) return true;
    if (rwIndexOfIgnoreCase(s, "sibling-count") != null) return true;
    if (rwIndexOfIgnoreCase(s, "sin(") != null || rwIndexOfIgnoreCase(s, "cos(") != null || rwIndexOfIgnoreCase(s, "tan(") != null) return true;
    if (rwIndexOf(s, "/0") != null || rwIndexOf(s, "/ 0") != null ||
        rwIndexOf(s, "/-0") != null || rwIndexOf(s, "/ -0") != null ||
        rwIndexOf(s, "/(") != null || rwIndexOf(s, "/ (") != null) return true;
    return false;
}

fn rwMathDimUnit(px_d: i32, pct_d: i32, deg_d: i32, sec_d: i32): RwCssMathUnit {
    if (px_d == 1 && pct_d == 0 && deg_d == 0 && sec_d == 0) return .px;
    if (px_d == 0 && pct_d == 1 && deg_d == 0 && sec_d == 0) return .pct;
    if (px_d == 0 && pct_d == 0 && deg_d == 1 && sec_d == 0) return .deg;
    if (px_d == 0 && pct_d == 0 && deg_d == 0 && sec_d == 1) return .sec;
    return .none;
}

fn rwMathCombineAddSub(a: RwCssMathVal, b: RwCssMathVal, is_sub: bool): RwCssMathVal {
    const bv = if (is_sub) -b.val else b.val;
    let out_unit = a.unit;
    if (out_unit == .none) out_unit = b.unit;
    const has_a_dim = a.px_dim != 0 || a.pct_dim != 0 || a.deg_dim != 0 || a.sec_dim != 0;
    return RwCssMathVal{
        val: a.val + bv,
        unit: out_unit,
        has_px: a.has_px || b.has_px,
        has_pct: a.has_pct || b.has_pct,
        px_dim: if (has_a_dim) a.px_dim else b.px_dim,
        pct_dim: if (has_a_dim) a.pct_dim else b.pct_dim,
        deg_dim: if (has_a_dim) a.deg_dim else b.deg_dim,
        sec_dim: if (has_a_dim) a.sec_dim else b.sec_dim,
    };
}

fn rwMathCombineMul(a: RwCssMathVal, b: RwCssMathVal): RwCssMathVal? {
    const px_d = a.px_dim + b.px_dim;
    const pct_d = a.pct_dim + b.pct_dim;
    const deg_d = a.deg_dim + b.deg_dim;
    const sec_d = a.sec_dim + b.sec_dim;
    const out_unit = rwMathDimUnit(px_d, pct_d, deg_d, sec_d);
    return RwCssMathVal{
        val: a.val * b.val,
        unit: out_unit,
        has_px: a.has_px || b.has_px || px_d != 0,
        has_pct: a.has_pct || b.has_pct || pct_d != 0,
        px_dim: px_d,
        pct_dim: pct_d,
        deg_dim: deg_d,
        sec_dim: sec_d,
    };
}

fn rwMathCombineDiv(a: RwCssMathVal, b: RwCssMathVal): RwCssMathVal? {
    const px_d = a.px_dim - b.px_dim;
    const pct_d = a.pct_dim - b.pct_dim;
    const deg_d = a.deg_dim - b.deg_dim;
    const sec_d = a.sec_dim - b.sec_dim;
    const out_unit = rwMathDimUnit(px_d, pct_d, deg_d, sec_d);
    return RwCssMathVal{
        val: a.val / b.val,
        unit: out_unit,
        has_px: px_d != 0,
        has_pct: pct_d != 0,
        px_dim: px_d,
        pct_dim: pct_d,
        deg_dim: deg_d,
        sec_dim: sec_d,
    };
}

fn rwMathResolveUnit(unit_s: []const u8, fs_px: f64): (struct { factor: f64, unit: RwCssMathUnit })? {
    if (unit_s.len == 0) return .{ factor: 1.0, unit: .none };
    if (std.mem.eql(u8, unit_s, "%")) return .{ factor: 1.0, unit: .pct };
    if (rwEqlIgnoreCase(unit_s, "px")) return .{ factor: 1.0, unit: .px };
    if (rwEqlIgnoreCase(unit_s, "em")) return .{ factor: fs_px, unit: .px };
    if (rwEqlIgnoreCase(unit_s, "rem")) return .{ factor: 16.0, unit: .px };
    if (rwEqlIgnoreCase(unit_s, "cm")) return .{ factor: 96.0 / 2.54, unit: .px };
    if (rwEqlIgnoreCase(unit_s, "mm")) return .{ factor: 96.0 / 25.4, unit: .px };
    if (rwEqlIgnoreCase(unit_s, "q")) return .{ factor: 96.0 / 101.6, unit: .px };
    if (rwEqlIgnoreCase(unit_s, "in")) return .{ factor: 96.0, unit: .px };
    if (rwEqlIgnoreCase(unit_s, "pt")) return .{ factor: 96.0 / 72.0, unit: .px };
    if (rwEqlIgnoreCase(unit_s, "pc")) return .{ factor: 16.0, unit: .px };
    if (rwEqlIgnoreCase(unit_s, "deg")) return .{ factor: 1.0, unit: .deg };
    if (rwEqlIgnoreCase(unit_s, "rad")) return .{ factor: 180.0 / std.math.pi, unit: .deg };
    if (rwEqlIgnoreCase(unit_s, "grad")) return .{ factor: 0.9, unit: .deg };
    if (rwEqlIgnoreCase(unit_s, "turn")) return .{ factor: 360.0, unit: .deg };
    if (rwEqlIgnoreCase(unit_s, "s")) return .{ factor: 1.0, unit: .sec };
    if (rwEqlIgnoreCase(unit_s, "ms")) return .{ factor: 0.001, unit: .sec };
    if (rwEqlIgnoreCase(unit_s, "vw") || rwEqlIgnoreCase(unit_s, "vh") ||
        rwEqlIgnoreCase(unit_s, "vmin") || rwEqlIgnoreCase(unit_s, "vmax") ||
        rwEqlIgnoreCase(unit_s, "ex") || rwEqlIgnoreCase(unit_s, "ch") ||
        rwEqlIgnoreCase(unit_s, "lh") || rwEqlIgnoreCase(unit_s, "rlh"))
    {
        return .{ factor: fs_px, unit: .px };
    }
    return null;
}

fn rwMathToRadians(v: RwCssMathVal): f64 {
    if (v.unit == .deg) return v.val * (std.math.pi / 180.0);
    return v.val;
}

fn rwMathParseArgs(p: *RwCssMathParser): ManagedVec<RwCssMathVal> {
    let args = ManagedVec<RwCssMathVal>.init(p.alloc);
    rwMathSkipWs(p);
    if (p.pos < p.s.len && p.s[p.pos] == ')') {
        p.pos += 1;
        return args;
    }
    while (p.pos < p.s.len) {
        if (v := rwMathParseExpr(p)) {
            args.push(v) catch {};
        } else {
            break;
        }
        rwMathSkipWs(p);
        if (p.pos < p.s.len && p.s[p.pos] == ',') {
            p.pos += 1;
            continue;
        }
        if (p.pos < p.s.len && p.s[p.pos] == ')') {
            p.pos += 1;
        }
        break;
    }
    return args;
}

fn rwMathParseCalcMix(p: *RwCssMathParser): RwCssMathVal? {
    const MixItem = struct {
        v: RwCssMathVal,
        has_pct: bool,
        pct: f64,
    };
    let items = ManagedVec<MixItem>.init(p.alloc);
    rwMathSkipWs(p);
    while (p.pos < p.s.len) {
        if (p.s[p.pos] == ')') {
            p.pos += 1;
            break;
        }
        const v = rwMathParseExpr(p) ?? return null;
        rwMathSkipWs(p);
        let has_pct = false;
        let pct_val: f64 = 0.0;
        if (p.pos < p.s.len && p.s[p.pos] != ',' && p.s[p.pos] != ')') {
            const pv = rwMathParseExpr(p) ?? return null;
            has_pct = true;
            pct_val = if (pv.unit == .pct) pv.val / 100.0 else pv.val;
            if (pct_val < 0.0) pct_val = 0.0;
            if (pct_val > 1.0) pct_val = 1.0;
        }
        items.push(MixItem{ v: v, has_pct: has_pct, pct: pct_val }) catch {};
        rwMathSkipWs(p);
        if (p.pos < p.s.len && p.s[p.pos] == ',') {
            p.pos += 1;
            continue;
        }
        if (p.pos < p.s.len && p.s[p.pos] == ')') {
            p.pos += 1;
            break;
        }
    }
    if (items.items.len == 0) return null;

    let spec_sum: f64 = 0.0;
    let unspec_count: usize = 0;
    for (it of items.items) {
        if (it.has_pct) {
            spec_sum += it.pct;
        } else {
            unspec_count += 1;
        }
    }
    const rem_pct = if (spec_sum < 1.0 && unspec_count > 0) (1.0 - spec_sum) / @as(f64, @floatFromInt(unspec_count)) else 0.0;
    let total_w: f64 = 0.0;
    for (it of items.items) {
        total_w += if (it.has_pct) it.pct else rem_pct;
    }
    if (total_w == 0.0) {
        const first_v = items.items[0].v;
        return RwCssMathVal{
            val: 0.0,
            unit: first_v.unit,
            has_px: first_v.has_px,
            has_pct: first_v.has_pct,
        };
    }

    const norm_div = if (total_w > 1.0) total_w else 1.0;
    let acc: f64 = 0.0;
    let out_unit = items.items[0].v.unit;
    let any_px = false;
    let any_pct = false;
    for (it of items.items) {
        const w = (if (it.has_pct) it.pct else rem_pct) / norm_div;
        acc += it.v.val * w;
        if (out_unit == .none) out_unit = it.v.unit;
        if (it.v.has_px) any_px = true;
        if (it.v.has_pct) any_pct = true;
    }
    return RwCssMathVal{
        val: acc,
        unit: out_unit,
        has_px: any_px,
        has_pct: any_pct,
    };
}

fn rwMathParseFactor(p: *RwCssMathParser): RwCssMathVal? {
    if (p.depth > 64) return null;
    p.depth += 1;
    defer { p.depth -= 1; }

    rwMathSkipWs(p);
    if (p.pos >= p.s.len) return null;

    if (p.s[p.pos] == '+') {
        p.pos += 1;
        return rwMathParseFactor(p);
    }
    if (p.s[p.pos] == '-') {
        p.pos += 1;
        if (v := rwMathParseFactor(p)) {
            return RwCssMathVal{
                val: -v.val,
                unit: v.unit,
                has_px: v.has_px,
                has_pct: v.has_pct,
                px_dim: v.px_dim,
                pct_dim: v.pct_dim,
                deg_dim: v.deg_dim,
                sec_dim: v.sec_dim,
            };
        }
        return null;
    }
    if (p.s[p.pos] == '(') {
        p.pos += 1;
        const inner = rwMathParseExpr(p) ?? return null;
        rwMathSkipWs(p);
        if (p.pos < p.s.len && p.s[p.pos] == ')') p.pos += 1;
        return inner;
    }

    // Check identifier / function
    if (rwIsAlpha(p.s[p.pos])) {
        const id_start = p.pos;
        while (p.pos < p.s.len && (rwIsAlnum(p.s[p.pos]) || p.s[p.pos] == '-')) : (p.pos += 1) {}
        const ident = p.s[id_start..p.pos];
        if (p.pos < p.s.len && p.s[p.pos] == '(') {
            p.pos += 1;
            if (rwEqlIgnoreCase(ident, "calc")) {
                const v = rwMathParseExpr(p) ?? return null;
                rwMathSkipWs(p);
                if (p.pos < p.s.len && p.s[p.pos] == ')') p.pos += 1;
                return v;
            }
            if (rwEqlIgnoreCase(ident, "calc-mix")) {
                return rwMathParseCalcMix(p);
            }
            if (rwEqlIgnoreCase(ident, "sibling-index")) {
                rwMathSkipWs(p);
                if (p.pos < p.s.len && p.s[p.pos] == ')') p.pos += 1;
                return RwCssMathVal{ val: p.sib_idx, unit: .none, has_px: false, has_pct: false };
            }
            if (rwEqlIgnoreCase(ident, "sibling-count")) {
                rwMathSkipWs(p);
                if (p.pos < p.s.len && p.s[p.pos] == ')') p.pos += 1;
                return RwCssMathVal{ val: p.sib_cnt, unit: .none, has_px: false, has_pct: false };
            }
            let args = rwMathParseArgs(p);
            if (args.items.len == 0) return null;
            if (rwEqlIgnoreCase(ident, "min")) {
                let res = args.items[0];
                for (a of args.items[1..]) {
                    if (std.math.isNan(res.val) || std.math.isNan(a.val)) {
                        res.val = std.math.nan(f64);
                    } else if (a.val < res.val) {
                        res.val = a.val;
                    }
                    res.has_px = res.has_px || a.has_px;
                    res.has_pct = res.has_pct || a.has_pct;
                    if (res.unit == .none) res.unit = a.unit;
                }
                return res;
            }
            if (rwEqlIgnoreCase(ident, "max")) {
                let res = args.items[0];
                for (a of args.items[1..]) {
                    if (std.math.isNan(res.val) || std.math.isNan(a.val)) {
                        res.val = std.math.nan(f64);
                    } else if (a.val > res.val) {
                        res.val = a.val;
                    }
                    res.has_px = res.has_px || a.has_px;
                    res.has_pct = res.has_pct || a.has_pct;
                    if (res.unit == .none) res.unit = a.unit;
                }
                return res;
            }
            if (rwEqlIgnoreCase(ident, "clamp") && args.items.len >= 3) {
                const lo = args.items[0];
                const mid = args.items[1];
                const hi = args.items[2];
                let out_v = mid.val;
                if (std.math.isNan(lo.val) || std.math.isNan(mid.val) || std.math.isNan(hi.val)) {
                    out_v = std.math.nan(f64);
                } else {
                    if (out_v > hi.val) out_v = hi.val;
                    if (out_v < lo.val) out_v = lo.val;
                }
                return RwCssMathVal{
                    val: out_v,
                    unit: if (mid.unit != .none) mid.unit else lo.unit,
                    has_px: lo.has_px || mid.has_px || hi.has_px,
                    has_pct: lo.has_pct || mid.has_pct || hi.has_pct,
                };
            }
            if (rwEqlIgnoreCase(ident, "abs")) {
                let res = args.items[0];
                res.val = @abs(res.val);
                return res;
            }
            if (rwEqlIgnoreCase(ident, "sign")) {
                const a = args.items[0];
                let sv: f64 = a.val;
                if (!std.math.isNan(a.val)) {
                    if (a.val > 0.0) sv = 1.0
                    else if (a.val < 0.0) sv = -1.0
                    else sv = a.val; // preserves +0.0 and -0.0
                }
                return RwCssMathVal{ val: sv, unit: .none, has_px: false, has_pct: false };
            }
            if (rwEqlIgnoreCase(ident, "sin")) {
                return RwCssMathVal{ val: @sin(rwMathToRadians(args.items[0])), unit: .none, has_px: false, has_pct: false };
            }
            if (rwEqlIgnoreCase(ident, "cos")) {
                return RwCssMathVal{ val: @cos(rwMathToRadians(args.items[0])), unit: .none, has_px: false, has_pct: false };
            }
            if (rwEqlIgnoreCase(ident, "tan")) {
                return RwCssMathVal{ val: @tan(rwMathToRadians(args.items[0])), unit: .none, has_px: false, has_pct: false };
            }
            if (rwEqlIgnoreCase(ident, "sqrt")) {
                return RwCssMathVal{ val: @sqrt(args.items[0].val), unit: .none, has_px: false, has_pct: false };
            }
            if (rwEqlIgnoreCase(ident, "pow") && args.items.len >= 2) {
                return RwCssMathVal{ val: std.math.pow(f64, args.items[0].val, args.items[1].val), unit: .none, has_px: false, has_pct: false };
            }
            if (rwEqlIgnoreCase(ident, "exp")) {
                return RwCssMathVal{ val: @exp(args.items[0].val), unit: .none, has_px: false, has_pct: false };
            }
            if (rwEqlIgnoreCase(ident, "log")) {
                return RwCssMathVal{ val: @log(args.items[0].val), unit: .none, has_px: false, has_pct: false };
            }
            return null;
        }
        if (rwEqlIgnoreCase(ident, "infinity")) {
            return RwCssMathVal{ val: std.math.inf(f64), unit: .none, has_px: false, has_pct: false };
        }
        if (rwEqlIgnoreCase(ident, "nan")) {
            return RwCssMathVal{ val: std.math.nan(f64), unit: .none, has_px: false, has_pct: false };
        }
        if (rwEqlIgnoreCase(ident, "pi")) {
            return RwCssMathVal{ val: std.math.pi, unit: .none, has_px: false, has_pct: false };
        }
        if (rwEqlIgnoreCase(ident, "e")) {
            return RwCssMathVal{ val: std.math.e, unit: .none, has_px: false, has_pct: false };
        }
        return null;
    }

    // Parse number + optional unit
    const num_start = p.pos;
    let has_digit = false;
    while (p.pos < p.s.len && rwIsDigit(p.s[p.pos])) : (p.pos += 1) {
        has_digit = true;
    }
    if (p.pos < p.s.len && p.s[p.pos] == '.') {
        p.pos += 1;
        while (p.pos < p.s.len && rwIsDigit(p.s[p.pos])) : (p.pos += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return null;
    if (p.pos < p.s.len && (p.s[p.pos] == 'e' || p.s[p.pos] == 'E')) {
        const exp_save = p.pos;
        p.pos += 1;
        if (p.pos < p.s.len && (p.s[p.pos] == '+' || p.s[p.pos] == '-')) p.pos += 1;
        let exp_digits = false;
        while (p.pos < p.s.len && rwIsDigit(p.s[p.pos])) : (p.pos += 1) {
            exp_digits = true;
        }
        if (!exp_digits) p.pos = exp_save;
    }
    const num_val = std.fmt.parseFloat(f64, p.s[num_start..p.pos]) catch return null;

    let unit_s: []const u8 = "";
    if (p.pos < p.s.len && p.s[p.pos] == '%') {
        unit_s = "%";
        p.pos += 1;
    } else if (p.pos < p.s.len && rwIsAlpha(p.s[p.pos])) {
        const u_start = p.pos;
        while (p.pos < p.s.len && rwIsAlpha(p.s[p.pos])) : (p.pos += 1) {}
        unit_s = p.s[u_start..p.pos];
    }
    const resolved = rwMathResolveUnit(unit_s, p.fs_px) ?? return null;
    return RwCssMathVal{
        val: num_val * resolved.factor,
        unit: resolved.unit,
        has_px: resolved.unit == .px,
        has_pct: resolved.unit == .pct,
        px_dim: if (resolved.unit == .px) 1 else 0,
        pct_dim: if (resolved.unit == .pct) 1 else 0,
        deg_dim: if (resolved.unit == .deg) 1 else 0,
        sec_dim: if (resolved.unit == .sec) 1 else 0,
    };
}

fn rwMathParseTerm(p: *RwCssMathParser): RwCssMathVal? {
    let lhs = rwMathParseFactor(p) ?? return null;
    while (true) {
        rwMathSkipWs(p);
        if (p.pos >= p.s.len) break;
        const op = p.s[p.pos];
        if (op != '*' && op != '/') break;
        p.pos += 1;
        const rhs = rwMathParseFactor(p) ?? return null;
        if (op == '*') {
            lhs = rwMathCombineMul(lhs, rhs) ?? return null;
        } else {
            lhs = rwMathCombineDiv(lhs, rhs) ?? return null;
        }
    }
    return lhs;
}

fn rwMathParseExpr(p: *RwCssMathParser): RwCssMathVal? {
    let lhs = rwMathParseTerm(p) ?? return null;
    while (true) {
        rwMathSkipWs(p);
        if (p.pos >= p.s.len) break;
        const op = p.s[p.pos];
        if (op != '+' && op != '-') break;
        p.pos += 1;
        const rhs = rwMathParseTerm(p) ?? return null;
        lhs = rwMathCombineAddSub(lhs, rhs, op == '-');
    }
    return lhs;
}

fn rwEvalCssMathFull(alloc: std.mem.Allocator, expr: []const u8, fs_px: f64, sib_idx: f64, sib_cnt: f64): RwCssMathVal? {
    let parser = RwCssMathParser{
        alloc: alloc,
        s: rwTrim(expr),
        pos: 0,
        fs_px: fs_px,
        sib_idx: sib_idx,
        sib_cnt: sib_cnt,
        depth: 0,
    };
    const res = rwMathParseExpr(&parser) ?? return null;
    rwMathSkipWs(&parser);
    if (parser.pos < parser.s.len) return null;
    return res;
}

fn rwFormatCssMathResult(alloc: std.mem.Allocator, prop: []const u8, res: RwCssMathVal, allow_finite: bool): ([]const u8)? {
    const is_scale = rwEqlIgnoreCase(prop, "scale");
    const is_time_prop = rwEqlIgnoreCase(prop, "animation-duration") ||
        rwEqlIgnoreCase(prop, "animation-delay") ||
        rwEqlIgnoreCase(prop, "transition-duration") ||
        rwEqlIgnoreCase(prop, "transition-delay") ||
        rwEqlIgnoreCase(prop, "interest-delay-start") ||
        rwEqlIgnoreCase(prop, "interest-delay-end");

    if (std.math.isNan(res.val)) {
        if (is_time_prop || res.unit == .sec) return "0s";
        if (res.unit == .deg) return "0deg";
        if (is_scale || res.unit == .none) return "0";
        return "0px";
    }
    if (std.math.isInf(res.val)) {
        const is_neg = res.val < 0.0;
        if (is_scale || res.unit == .none) return if (is_neg) "-10000000" else "10000000";
        if (is_time_prop || res.unit == .sec) return if (is_neg) "-10000000s" else "10000000s";
        if (res.unit == .deg) return if (is_neg) "-10000000deg" else "10000000deg";
        if (res.unit == .pct && !res.has_px) return if (is_neg) "-10000000%" else "10000000%";
        return if (is_neg) "-10000000px" else "10000000px";
    }
    if (!allow_finite) return null;
    if (res.has_px && res.has_pct) return null;
    let out_v = res.val;
    if (is_scale && res.unit == .pct) {
        out_v = out_v / 100.0;
    }
    const num_f = rwFormatFixed6Clean(alloc, out_v);
    if (is_scale || res.unit == .none) return num_f;
    if (res.unit == .sec) return rwJoin2(alloc, num_f, "s");
    if (res.unit == .deg) return rwJoin2(alloc, num_f, "deg");
    if (res.unit == .pct) return rwJoin2(alloc, num_f, "%");
    return rwJoin2(alloc, num_f, "px");
}

fn rwSimplifyTransformMath(alloc: std.mem.Allocator, val: []const u8, fs_px: f64, sib_idx: f64, sib_cnt: f64): ([]const u8)? {
    if (!rwMathHasRelevantKeyword(val)) return null;
    let out = OwnedBytes.init(alloc);
    let changed = false;
    let i: usize = 0;
    while (i < val.len) {
        let matched_fn: usize = 0;
        if (i == 0 || !rwIsIdentChar(val[i - 1])) {
            if (rwStartsWithIgnoreCase(val[i..], "rotate(") || rwStartsWithIgnoreCase(val[i..], "skewx(") || rwStartsWithIgnoreCase(val[i..], "skewy(")) {
                matched_fn = 6;
            } else if (rwStartsWithIgnoreCase(val[i..], "rotatex(") || rwStartsWithIgnoreCase(val[i..], "rotatey(") || rwStartsWithIgnoreCase(val[i..], "rotatez(")) {
                matched_fn = 7;
            }
        }
        if (matched_fn > 0) {
            const open_pos = i + matched_fn;
            const close_pos = rwFindMatchingParen(val, open_pos) ?? val.len;
            const inner = rwTrim(val[open_pos + 1 .. close_pos]);
            if (rwMathHasRelevantKeyword(inner)) {
                if (res := rwEvalCssMathFull(alloc, inner, fs_px, sib_idx, sib_cnt)) {
                    if (rwMathIsNanOrInf(res.val)) {
                        out.appendSlice(val[i .. open_pos + 1]) catch return null;
                        out.appendSlice("0deg)") catch return null;
                        i = if (close_pos < val.len) close_pos + 1 else val.len;
                        changed = true;
                        continue;
                    } else if (res.unit == .deg) {
                        const fmt_deg = rwFormatFixed6Clean(alloc, res.val);
                        out.appendSlice(val[i .. open_pos + 1]) catch return null;
                        out.appendSlice(fmt_deg) catch return null;
                        out.appendSlice("deg)") catch return null;
                        i = if (close_pos < val.len) close_pos + 1 else val.len;
                        changed = true;
                        continue;
                    }
                }
            }
        }
        out.appendByte(val[i]) catch return null;
        i += 1;
    }
    if (!changed) return null;
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

fn rwComputeSiblingStats(ctx: *JSContext, element: JSValue): RwSiblingStats {
    if (!rwIsValidObj(element)) return RwSiblingStats{ idx: 1.0, cnt: 1.0 };
    const parent = rwGetPropStr(ctx, element, "parentNode");
    defer JS_FreeValue(ctx, parent);
    if (!rwIsValidObj(parent)) return RwSiblingStats{ idx: 1.0, cnt: 1.0 };
    let idx: usize = 0;
    let cnt: usize = 0;
    const parent_nt = rwGetIntProp(ctx, parent, "nodeType", 0);
    if (parent_nt != 11) {
        const ch_arr = rwGetPropStr(ctx, parent, "_children");
        defer JS_FreeValue(ctx, ch_arr);
        if (rwIsValidObj(ch_arr)) {
            const ch_len = rwGetArrayLen(ctx, ch_arr);
            let i: u32 = 0;
            while (i < ch_len) : (i += 1) {
                const child = JS_GetPropertyUint32(ctx, ch_arr, i);
                if (rwIsValidObj(child) && rwGetIntProp(ctx, child, "nodeType", 0) == 1) {
                    cnt += 1;
                    if (rwSameJsValue(child, element)) idx = cnt;
                }
                JS_FreeValue(ctx, child);
            }
        }
    }
    if (cnt == 0) {
        const cn_arr = rwGetPropStr(ctx, parent, "childNodes");
        defer JS_FreeValue(ctx, cn_arr);
        if (rwIsValidObj(cn_arr)) {
            const cn_len = rwGetArrayLen(ctx, cn_arr);
            let i: u32 = 0;
            while (i < cn_len) : (i += 1) {
                const child = JS_GetPropertyUint32(ctx, cn_arr, i);
                if (rwIsValidObj(child) && rwGetIntProp(ctx, child, "nodeType", 0) == 1) {
                    cnt += 1;
                    if (rwSameJsValue(child, element)) idx = cnt;
                }
                JS_FreeValue(ctx, child);
            }
        }
    }
    if (cnt == 0) {
        let cur = rwGetPropStr(ctx, parent, "firstChild");
        while (rwIsValidObj(cur)) {
            if (rwGetIntProp(ctx, cur, "nodeType", 0) == 1) {
                cnt += 1;
                if (rwSameJsValue(cur, element)) idx = cnt;
            }
            const nxt = rwGetPropStr(ctx, cur, "nextSibling");
            JS_FreeValue(ctx, cur);
            cur = nxt;
        }
    }
    if (idx == 0) idx = 1;
    if (cnt == 0) cnt = 1;
    return RwSiblingStats{
        idx: @as(f64, @floatFromInt(idx)),
        cnt: @as(f64, @floatFromInt(cnt)),
    };
}

fn rwReplaceSiblingCallsWithOne(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    if (rwIndexOfIgnoreCase(s, "sibling-index") == null && rwIndexOfIgnoreCase(s, "sibling-count") == null) return s;
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (i + 13 <= s.len && (rwStartsWithIgnoreCase(s[i..], "sibling-index") || rwStartsWithIgnoreCase(s[i..], "sibling-count"))) {
            const prev_ok = (i == 0) || !rwIsIdentChar(s[i - 1]);
            if (prev_ok) {
                let j = i + 13;
                while (j < s.len && rwIsWs(s[j])) : (j += 1) {}
                if (j < s.len && s[j] == '(') {
                    j += 1;
                    while (j < s.len && rwIsWs(s[j])) : (j += 1) {}
                    if (j < s.len && s[j] == ')') {
                        out.appendByte('1') catch return s;
                        i = j + 1;
                        continue;
                    }
                }
            }
        }
        out.appendByte(s[i]) catch return s;
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

fn rwSimplifyNestedCalcMix(alloc: std.mem.Allocator, val: []const u8, fs_px: f64, sib_idx: f64, sib_cnt: f64): ([]const u8)? {
    if (rwIndexOfIgnoreCase(val, "calc-mix(") == null) return null;
    let out = OwnedBytes.init(alloc);
    let changed = false;
    let i: usize = 0;
    while (i < val.len) {
        if (i + 9 <= val.len && rwStartsWithIgnoreCase(val[i..], "calc-mix(") && (i == 0 || !rwIsIdentChar(val[i - 1]))) {
            if (close_pos := rwFindMatchingParen(val, i + 8)) {
                const sub = val[i .. close_pos + 1];
                if (sub_res := rwEvalCssMathFull(alloc, sub, fs_px, sib_idx, sib_cnt)) {
                    if (sub_fmt := rwFormatCssMathResult(alloc, "", sub_res, true)) {
                        out.appendSlice(sub_fmt) catch return null;
                        i = close_pos + 1;
                        changed = true;
                        continue;
                    }
                }
            }
        }
        out.appendByte(val[i]) catch return null;
        i += 1;
    }
    if (!changed) return null;
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

fn rwRestoreInlineCalcMixDecls(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, raw_inline: []const u8, computed_map: JSValue) {
    const is_valid_fn = rwGetPropStr(ctx, global_obj, "__capsurf_isValidCssValue");
    defer JS_FreeValue(ctx, is_valid_fn);
    const has_valid = JS_IsFunction(ctx, is_valid_fn);

    let start: usize = 0;
    let depth: i32 = 0;
    let i: usize = 0;
    while (i <= raw_inline.len) : (i += 1) {
        const at_end = (i == raw_inline.len);
        if (!at_end) {
            if (raw_inline[i] == '(') depth += 1
            else if (raw_inline[i] == ')' && depth > 0) depth -= 1;
        }
        if (at_end || (depth == 0 && raw_inline[i] == ';')) {
            const decl = rwTrim(raw_inline[start..i]);
            start = i + 1;
            if (decl.len == 0 || rwIndexOfIgnoreCase(decl, "calc-mix(") == null) continue;
            if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                const prop_raw = rwTrim(decl[0..colon]);
                let val_raw = rwTrim(decl[colon + 1 ..]);
                if (prop_raw.len == 0 || val_raw.len == 0) continue;
                const prop = std.ascii.allocLowerString(alloc, prop_raw) catch prop_raw;
                if (rwStartsWith(prop, "--")) continue;
                if (val_raw.len >= 10 && rwEndsWithIgnoreCase(val_raw, "!important")) {
                    val_raw = rwTrim(val_raw[0 .. val_raw.len - 10]);
                }
                if (val_raw.len == 0 || rwIndexOfIgnoreCase(val_raw, "calc-mix(") == null) continue;
                if (has_valid) {
                    const j_p = jsNewString(ctx, prop);
                    const j_v = jsNewString(ctx, val_raw);
                    let args: [2]JSValue = [j_p, j_v];
                    const vr = JS_Call(ctx, is_valid_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
                    JS_FreeValue(ctx, j_p);
                    JS_FreeValue(ctx, j_v);
                    const ok = if (jsIsException(vr)) blk: { rwClearEx(ctx); break :blk false; } else JS_ToBool(ctx, vr) > 0;
                    JS_FreeValue(ctx, vr);
                    if (!ok) continue;
                }
                rwMapSetStr(ctx, computed_map, prop, val_raw);
            }
        }
    }
}

fn rwSimplifyCssMathInComputedMap(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, element: JSValue, computed_map: JSValue, fs_px: f64) {
    const entries = rwMapEntriesArray(ctx, global_obj, computed_map);
    defer JS_FreeValue(ctx, entries);
    if (!JS_IsArray(entries)) return;
    const elen = rwGetArrayLen(ctx, entries);
    let sib_computed = false;
    let sib_stats = RwSiblingStats{ idx: 1.0, cnt: 1.0 };
    let ei: u32 = 0;
    while (ei < elen) : (ei += 1) {
        const pair = JS_GetPropertyUint32(ctx, entries, ei);
        defer JS_FreeValue(ctx, pair);
        const kv = JS_GetPropertyUint32(ctx, pair, 0);
        const vv = JS_GetPropertyUint32(ctx, pair, 1);
        defer JS_FreeValue(ctx, kv);
        defer JS_FreeValue(ctx, vv);
        const ks = rwToStringOrEmpty(ctx, alloc, kv);
        if (ks.len == 0 || rwStartsWith(ks, "--")) continue;
        if (vv.tag != JS_TAG_STRING) continue;
        const val = rwTrim(rwToAllocStr(ctx, alloc, vv) ?? "");
        const is_rotate_calc = rwEqlIgnoreCase(ks, "rotate") && rwIndexOfIgnoreCase(val, "calc(") != null;
        if (val.len == 0 || (!rwMathHasRelevantKeyword(val) && !is_rotate_calc)) continue;

        if (!sib_computed && (rwIndexOfIgnoreCase(val, "sibling-index") != null || rwIndexOfIgnoreCase(val, "sibling-count") != null)) {
            sib_stats = rwComputeSiblingStats(ctx, element);
            sib_computed = true;
        }
        if (rwEqlIgnoreCase(ks, "transform")) {
            if (new_t := rwSimplifyTransformMath(alloc, val, fs_px, sib_stats.idx, sib_stats.cnt)) {
                rwMapSetStr(ctx, computed_map, ks, new_t);
            }
            continue;
        }
        const is_mix = rwIndexOfIgnoreCase(val, "calc-mix(") != null;
        const is_direct_sib = rwEqlIgnoreCase(val, "sibling-index()") || rwEqlIgnoreCase(val, "sibling-count()");
        const is_rotate_trig = is_rotate_calc || (rwEqlIgnoreCase(ks, "rotate") &&
            (rwIndexOfIgnoreCase(val, "sibling-") != null || rwIndexOfIgnoreCase(val, "sin(") != null ||
             rwIndexOfIgnoreCase(val, "cos(") != null || rwIndexOfIgnoreCase(val, "tan(") != null));
        let simplified = false;
        if (res := rwEvalCssMathFull(alloc, val, fs_px, sib_stats.idx, sib_stats.cnt)) {
            if (fmt := rwFormatCssMathResult(alloc, ks, res, is_mix || is_direct_sib || is_rotate_trig)) {
                rwMapSetStr(ctx, computed_map, ks, fmt);
                if (is_mix && rwEqlIgnoreCase(ks, "width")) {
                    * = unsafe { JS_SetPropertyStr(ctx, computed_map, "_calcMixWidth", jsBool(true)) };
                }
                simplified = true;
            }
        }
        if (!simplified && is_mix) {
            if (nested := rwSimplifyNestedCalcMix(alloc, val, fs_px, sib_stats.idx, sib_stats.cnt)) {
                rwMapSetStr(ctx, computed_map, ks, nested);
            }
        }
    }
}

fn rwGetRegisteredProp(ctx: *JSContext, global_obj: JSValue, prop_name: []const u8): JSValue {
    const rp = rwGetPropStr(ctx, global_obj, "__capsurf_registeredProperties");
    defer JS_FreeValue(ctx, rp);
    if (rwIsValidObj(rp)) {
        const v = rwMapGet(ctx, rp, prop_name);
        if (rwIsValidObj(v)) return v;
        JS_FreeValue(ctx, v);
    }
    const ap = rwGetPropStr(ctx, global_obj, "__capsurf_atProperties");
    defer JS_FreeValue(ctx, ap);
    if (rwIsValidObj(ap)) {
        const v = rwMapGet(ctx, ap, prop_name);
        if (rwIsValidObj(v)) return v;
        JS_FreeValue(ctx, v);
    }
    return jsNull();
}

// =========================================================================
// 4. getStyleNodesForElement
// =========================================================================

fn rwScanStylesRecursive(ctx: *JSContext, alloc: std.mem.Allocator, node: JSValue, out_arr: JSValue, out_idx: *u32) {
    if (!rwIsValidObj(node)) return;
    const tag = rwGetTagLower(ctx, alloc, node);
    const is_style = std.mem.eql(u8, tag, "style");
    const is_link = std.mem.eql(u8, tag, "link");
    const conn_v = rwGetPropStr(ctx, node, "isConnected");
    const is_conn = !(conn_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, conn_v) == 0);
    JS_FreeValue(ctx, conn_v);

    if (is_conn) {
        if (is_style) {
            rwArrayPush(ctx, out_arr, out_idx, node);
        } else if (is_link) {
            const rel_s = rwGetAttribute(ctx, alloc, node, "rel") ?? "";
            if (rwHasRelStylesheet(rel_s)) {
                rwArrayPush(ctx, out_arr, out_idx, node);
            }
        }
    }

    const ch_arr = rwGetPropStr(ctx, node, "_children");
    defer JS_FreeValue(ctx, ch_arr);
    if (rwIsValidObj(ch_arr)) {
        const ch_len = rwGetArrayLen(ctx, ch_arr);
        let i: u32 = 0;
        while (i < ch_len) : (i += 1) {
            const child = JS_GetPropertyUint32(ctx, ch_arr, i);
            rwScanStylesRecursive(ctx, alloc, child, out_arr, out_idx);
            JS_FreeValue(ctx, child);
        }
    } else {
        let cur = rwGetPropStr(ctx, node, "firstChild");
        while (rwIsValidObj(cur)) {
            rwScanStylesRecursive(ctx, alloc, cur, out_arr, out_idx);
            const nxt = rwGetPropStr(ctx, cur, "nextSibling");
            JS_FreeValue(ctx, cur);
            cur = nxt;
        }
        JS_FreeValue(ctx, cur);
    }
}

fn getStyleNodesForElementImpl(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, element: JSValue): JSValue {
    if (!rwIsValidObj(element)) return JS_NewArray(ctx);

    let doc = rwGetPropStr(ctx, element, "ownerDocument");
    if (!rwIsValidObj(doc)) {
        JS_FreeValue(ctx, doc);
        doc = rwGetPropStr(ctx, global_obj, "document");
    }
    defer JS_FreeValue(ctx, doc);

    const root_node = rwGetRootNode(ctx, element);
    defer JS_FreeValue(ctx, root_node);

    let style_scope = doc;
    let is_shadow_scope = false;
    if (rwIsValidObj(root_node)) {
        const rnt = rwGetIntProp(ctx, root_node, "nodeType", 0);
        if (rnt == 9) {
            style_scope = root_node;
        } else if (rnt == 11) {
            const host = rwGetPropStr(ctx, root_node, "host");
            const has_host = JS_ToBool(ctx, host) > 0;
            if (has_host) {
                const hconn_v = rwGetPropStr(ctx, host, "isConnected");
                const hconn = !(hconn_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, hconn_v) == 0);
                JS_FreeValue(ctx, hconn_v);
                if (hconn) {
                    style_scope = root_node;
                    is_shadow_scope = true;
                }
            }
            JS_FreeValue(ctx, host);
        }
    }

    if (!rwIsValidObj(style_scope)) return JS_NewArray(ctx);

    const inline_only = rwGetFloatProp(ctx, global_obj, "__capsurf_inlineStyleEpoch", 0.0);
    const eff_cssom_epoch = rwGetFloatProp(ctx, global_obj, "__capsurf_cssom_epoch", 0.0) - inline_only;

    const sn_cache = rwGetPropStr(ctx, style_scope, "_cachedStyleNodes");
    defer JS_FreeValue(ctx, sn_cache);
    if (rwIsValidObj(sn_cache)) {
        const c_css = rwGetFloatProp(ctx, sn_cache, "cssomEpoch", -1.0);
        if (c_css == eff_cssom_epoch) {
            const cached_nodes = rwGetPropStr(ctx, sn_cache, "nodes");
            if (rwIsValidObj(cached_nodes)) return cached_nodes;
            JS_FreeValue(ctx, cached_nodes);
        }
    }

    const style_nodes = JS_NewArray(ctx);
    let out_idx: u32 = 0;

    if (rwHasMethod(ctx, style_scope, "querySelectorAll")) {
        const j_sel = jsNewString(ctx, "style, link");
        defer JS_FreeValue(ctx, j_sel);
        const qsa_fn = rwGetPropStr(ctx, style_scope, "querySelectorAll");
        defer JS_FreeValue(ctx, qsa_fn);
        let args: [1]JSValue = [j_sel];
        const list = JS_Call(ctx, qsa_fn, style_scope, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(list)) {
            rwClearEx(ctx);
        } else {
            defer JS_FreeValue(ctx, list);
            const list_len = rwGetArrayLen(ctx, list);
            let i: u32 = 0;
            while (i < list_len) : (i += 1) {
                const node = JS_GetPropertyUint32(ctx, list, i);
                defer JS_FreeValue(ctx, node);
                if (!rwIsValidObj(node)) continue;
                if (!is_shadow_scope) {
                    const conn_v = rwGetPropStr(ctx, node, "isConnected");
                    const is_conn = !(conn_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, conn_v) == 0);
                    JS_FreeValue(ctx, conn_v);
                    if (!is_conn) continue;
                }
                const tag = rwGetTagLower(ctx, alloc, node);
                if (std.mem.eql(u8, tag, "style")) {
                    rwArrayPush(ctx, style_nodes, &out_idx, node);
                } else if (std.mem.eql(u8, tag, "link")) {
                    const rel_s = rwGetAttribute(ctx, alloc, node, "rel") ?? "";
                    if (rwHasRelStylesheet(rel_s)) {
                        rwArrayPush(ctx, style_nodes, &out_idx, node);
                    }
                }
            }
        }
    }

    if (out_idx == 0) {
        if (rwGetIntProp(ctx, style_scope, "nodeType", 0) == 11) {
            rwScanStylesRecursive(ctx, alloc, style_scope, style_nodes, &out_idx);
        } else {
            const hd = rwGetPropStr(ctx, style_scope, "head");
            if (rwIsValidObj(hd)) rwScanStylesRecursive(ctx, alloc, hd, style_nodes, &out_idx);
            JS_FreeValue(ctx, hd);

            const bd = rwGetPropStr(ctx, style_scope, "body");
            if (rwIsValidObj(bd)) rwScanStylesRecursive(ctx, alloc, bd, style_nodes, &out_idx);
            JS_FreeValue(ctx, bd);

            const de = rwGetPropStr(ctx, style_scope, "documentElement");
            if (rwIsValidObj(de)) rwScanStylesRecursive(ctx, alloc, de, style_nodes, &out_idx);
            JS_FreeValue(ctx, de);
        }
    }

    const cache_obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, cache_obj, "cssomEpoch", jsFloat(eff_cssom_epoch));
    * = JS_SetPropertyStr(ctx, cache_obj, "nodes", JS_DupValue(ctx, style_nodes));
    * = JS_SetPropertyStr(ctx, style_scope, "_cachedStyleNodes", cache_obj);

    return style_nodes;
}

// =========================================================================
// 5. resolveInlineStyleUrls
// =========================================================================

fn resolveInlineStyleUrlsImpl(ctx_raw: *JSContext!, global_obj: JSValue, alloc: std.mem.Allocator, el: JSValue, raw: []const u8): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (raw.len == 0 || rwIndexOf(raw, "url(") == null) return raw;
    const res_fn = rwGetPropStr(ctx, global_obj, "__capsurf_resolveUrlsInCssText");
    defer JS_FreeValue(ctx, res_fn);
    if (!JS_IsFunction(ctx, res_fn)) return raw;

    let base: []const u8 = "";
    if (rwIsValidObj(el)) {
        if (b0 := rwGetStyleAttrBaseURL(ctx, alloc, global_obj, el)) {
            if (b0.len > 0) base = b0;
        }
        if (base.len == 0) {
            const od = rwGetPropStr(ctx, el, "ownerDocument");
            defer JS_FreeValue(ctx, od);
            if (b1 := rwGetStrProp(ctx, alloc, od, "baseURI")) {
                if (b1.len > 0) base = b1;
            }
        }
    }
    if (base.len == 0) {
        const doc = rwGetPropStr(ctx, global_obj, "document");
        defer JS_FreeValue(ctx, doc);
        if (b2 := rwGetStrProp(ctx, alloc, doc, "baseURI")) {
            if (b2.len > 0) base = b2;
        }
    }
    if (base.len == 0) {
        const loc = rwGetPropStr(ctx, global_obj, "location");
        defer JS_FreeValue(ctx, loc);
        if (b3 := rwGetStrProp(ctx, alloc, loc, "href")) {
            if (b3.len > 0) base = b3;
        }
    }
    if (base.len == 0) return raw;

    if (rwIndexOf(raw, "--") == null) {
        const j_raw = jsNewString(ctx, raw);
        const j_base = jsNewString(ctx, base);
        defer JS_FreeValue(ctx, j_raw);
        defer JS_FreeValue(ctx, j_base);
        let args: [2]JSValue = [j_raw, j_base];
        const out_v = JS_Call(ctx, res_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(ctx, out_v);
        if (jsIsException(out_v)) {
            rwClearEx(ctx);
            return raw;
        }
        return rwToAllocStr(ctx, alloc, out_v) ?? raw;
    }

    // Preserve url(...) verbatim inside custom property (--*) declarations per CSS Variables spec.
    let out = OwnedBytes.init(alloc);
    let start: usize = 0;
    let p_depth: i32 = 0;
    let b_depth: i32 = 0;
    let c_depth: i32 = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i <= raw.len) : (i += 1) {
        const at_end = (i == raw.len);
        if (!at_end) {
            const ch = raw[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < raw.len) {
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
            if (ch == '(') { p_depth += 1; continue; }
            if (ch == ')') { if (p_depth > 0) p_depth -= 1; continue; }
            if (ch == '[') { b_depth += 1; continue; }
            if (ch == ']') { if (b_depth > 0) b_depth -= 1; continue; }
            if (ch == '{') { c_depth += 1; continue; }
            if (ch == '}') { if (c_depth > 0) c_depth -= 1; continue; }
        }
        if (at_end || (p_depth == 0 && b_depth == 0 && c_depth == 0 && raw[i] == ';')) {
            const seg = raw[start..i];
            const seg_trim = rwTrim(seg);
            let is_custom_decl = false;
            if (colon := std.mem.indexOfScalar(u8, seg_trim, ':')) {
                const pname = rwTrim(seg_trim[0..colon]);
                if (rwStartsWith(pname, "--")) is_custom_decl = true;
            }
            if (!is_custom_decl && rwIndexOf(seg, "url(") != null) {
                const j_seg = jsNewString(ctx, seg);
                const j_base = jsNewString(ctx, base);
                defer JS_FreeValue(ctx, j_seg);
                defer JS_FreeValue(ctx, j_base);
                let args: [2]JSValue = [j_seg, j_base];
                const out_v = JS_Call(ctx, res_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
                defer JS_FreeValue(ctx, out_v);
                if (jsIsException(out_v)) {
                    rwClearEx(ctx);
                    out.appendSlice(seg) catch return raw;
                } else {
                    const rep = rwToAllocStr(ctx, alloc, out_v) ?? seg;
                    out.appendSlice(rep) catch return raw;
                }
            } else {
                out.appendSlice(seg) catch return raw;
            }
            if (!at_end) {
                out.appendByte(';') catch return raw;
            }
            start = i + 1;
        }
    }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

// =========================================================================
// 6. canonicalizeRegisteredPropVal
// =========================================================================

fn rwReplaceCurrentColor(alloc: std.mem.Allocator, col_val: []const u8, resolved_col: []const u8): []const u8 {
    let out = OwnedBytes.init(alloc);
    let had_cycle = false;
    let i: usize = 0;
    const target = "currentcolor";
    while (i < col_val.len) {
        if (i + target.len <= col_val.len && rwEqlIgnoreCase(col_val[i .. i + target.len], target)) {
            const left_ok = i == 0 || !rwIsIdentChar(col_val[i - 1]);
            const right_ok = i + target.len == col_val.len || !rwIsIdentChar(col_val[i + target.len]);
            if (left_ok && right_ok) {
                out.appendSlice(resolved_col) catch return col_val;
                i += target.len;
                continue;
            }
        }
        out.appendByte(col_val[i]) catch return col_val;
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

fn rwEvalPctLinearParts(ctx_raw: *JSContext!, global_obj: JSValue, alloc: std.mem.Allocator, val: []const u8, fs_px: f64, lh_px_opt: f64?): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    let s = val;
    if (rwStartsWithIgnoreCase(s, "calc(") && rwEndsWith(s, ")")) {
        s = rwTrim(s[5 .. s.len - 1]);
    }
    // Replace `<number>%` with `0px` for p0, and `<number>px` for p100
    let s0 = OwnedBytes.init(alloc);
    let s100 = OwnedBytes.init(alloc);
    s0.appendSlice("calc(") catch return null;
    s100.appendSlice("calc(") catch return null;

    let i: usize = 0;
    while (i < s.len) {
        // Check if s[i..] starts a number followed by '%'
        let j = i;
        if (j < s.len && (s[j] == '+' || s[j] == '-')) j += 1;
        let has_digit = false;
        while (j < s.len && rwIsDigit(s[j])) : (j += 1) {
            has_digit = true;
        }
        if (j < s.len && s[j] == '.') {
            j += 1;
            while (j < s.len && rwIsDigit(s[j])) : (j += 1) {
                has_digit = true;
            }
        }
        if (has_digit && j < s.len && (s[j] == 'e' || s[j] == 'E')) {
            let k = j + 1;
            if (k < s.len && (s[k] == '+' || s[k] == '-')) k += 1;
            let exp_d = false;
            while (k < s.len && rwIsDigit(s[k])) : (k += 1) {
                exp_d = true;
            }
            if (exp_d) j = k;
        }
        if (has_digit && j < s.len && s[j] == '%') {
            s0.appendSlice("0px") catch return null;
            s100.appendSlice(s[i..j]) catch return null;
            s100.appendSlice("px") catch return null;
            i = j + 1;
        } else {
            s0.appendByte(s[i]) catch return null;
            s100.appendByte(s[i]) catch return null;
            i += 1;
        }
    }
    s0.appendByte(')') catch return null;
    s100.appendByte(')') catch return null;

    if (p0 := rwEvalCssLengthExpr(ctx, global_obj, s0.items, 0.0, fs_px, lh_px_opt)) {
        if (p100 := rwEvalCssLengthExpr(ctx, global_obj, s100.items, 0.0, fs_px, lh_px_opt)) {
            const pct = p100 - p0;
            const pct_str = rwJoin2(alloc, rwFormatFixed6Clean(alloc, pct), "%");
            const px_str = rwJoin2(alloc, rwFormatFixed6Clean(alloc, @abs(p0)), "px");
            if (@abs(p0) < 0.000001) return pct_str;
            if (@abs(pct) < 0.000001) {
                if (p0 < 0.0) return rwJoin2(alloc, "-", px_str);
                return px_str;
            }
            const sign_sep = if (p0 < 0.0) " - " else " + ";
            return unsafe { std.fmt.allocPrint(alloc, "calc({s}{s}{s})", .{ pct_str, sign_sep, px_str }) } catch null;
        }
    }
    return null;
}

fn rwDecodeCssStringToken(alloc: std.mem.Allocator, tk: []const u8): []const u8 {
    if (tk.len >= 2 && ((tk[0] == '\'' && tk[tk.len - 1] == '\'') || (tk[0] == '"' && tk[tk.len - 1] == '"'))) {
        const inner = tk[1 .. tk.len - 1];
        let out = OwnedBytes.init(alloc);
        out.appendByte('"') catch return tk;
        let i: usize = 0;
        while (i < inner.len) {
            if (inner[i] == '\\' && i + 1 < inner.len) {
                i += 1;
                // Check hex escape
                let hex_end = i;
                while (hex_end < inner.len && hex_end - i < 6) : (hex_end += 1) {
                    const hc = inner[hex_end];
                    const is_hex = (hc >= '0' && hc <= '9') || (hc >= 'a' && hc <= 'f') || (hc >= 'A' && hc <= 'F');
                    if (!is_hex) break;
                }
                if (hex_end > i) {
                    const cp = std.fmt.parseInt(u32, inner[i..hex_end], 16) catch 0xFFFD;
                    i = hex_end;
                    if (i < inner.len && rwIsWs(inner[i])) i += 1;
                    let valid_cp: u21 = 0xFFFD;
                    if (cp > 0 && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF)) {
                        valid_cp = @intCast(cp);
                    }
                    let ubuf: [4]u8 = [0, 0, 0, 0];
                    const ulen = std.unicode.utf8Encode(valid_cp, &ubuf) catch 0;
                    let ui: usize = 0;
                    while (ui < ulen) : (ui += 1) {
                        const uch = ubuf[ui];
                        if (uch == '\\' || uch == '"') out.appendByte('\\') catch return tk;
                        out.appendByte(uch) catch return tk;
                    }
                } else {
                    const ch = inner[i];
                    i += 1;
                    if (ch == '\\' || ch == '"') out.appendByte('\\') catch return tk;
                    out.appendByte(ch) catch return tk;
                }
            } else {
                const ch = inner[i];
                if (ch == '\\' || ch == '"') out.appendByte('\\') catch return tk;
                out.appendByte(ch) catch return tk;
                i += 1;
            }
        }
        out.appendByte('"') catch return tk;
    const owned = out.toOwnedSlice() catch return "";
    return owned;
    }
    return tk;
}

fn rwResolveCurrentColorFromTree(
    ctx_raw: *JSContext!,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    el_opt: JSValue,
    computed_map_opt: JSValue,
    active_el_ref: JSValue,
): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    let cur_el = if (rwIsValidObj(el_opt) && rwGetIntProp(ctx, el_opt, "nodeType", 0) == 1) JS_DupValue(ctx, el_opt) else JS_DupValue(ctx, active_el_ref);
    if (!rwIsValidObj(cur_el)) {
        JS_FreeValue(ctx, cur_el);
        cur_el = rwGetPropStr(ctx, global_obj, "__capsurf_activeComputedEl");
    }
    if (rwIsValidObj(cur_el) && rwIsValidObj(active_el_ref) && rwSameJsValue(cur_el, active_el_ref) && rwIsValidObj(computed_map_opt)) {
        const self_c = rwTrim(rwMapGetStr(ctx, alloc, computed_map_opt, "color") ?? "");
        if (self_c.len > 0 && !rwEqlIgnoreCase(self_c, "currentcolor") && !rwEqlIgnoreCase(self_c, "inherit")) {
            JS_FreeValue(ctx, cur_el);
            const res = unsafe { alloc.dupe(u8, self_c) } catch return "rgb(0, 0, 0)";
            return res;
        }
        let pe = rwGetPropStr(ctx, cur_el, "parentElement");
        if (!rwIsValidObj(pe)) {
            JS_FreeValue(ctx, pe);
            pe = rwGetPropStr(ctx, cur_el, "parentNode");
        }
        JS_FreeValue(ctx, cur_el);
        cur_el = pe;
    }
    let guard: i32 = 0;
    while (rwIsValidObj(cur_el) && rwGetIntProp(ctx, cur_el, "nodeType", 0) == 1 && guard < 32) {
        guard += 1;
        const c_map = collectRawComputedMapReadonlyImpl(ctx, global_obj, alloc, cur_el, "");
        const raw_c = if (rwIsValidObj(c_map)) rwTrim(rwMapGetStr(ctx, alloc, c_map, "color") ?? "") else "";
        JS_FreeValue(ctx, c_map);
        if (raw_c.len > 0 && !rwEqlIgnoreCase(raw_c, "currentcolor") && !rwEqlIgnoreCase(raw_c, "inherit")) {
            JS_FreeValue(ctx, cur_el);
            const res = unsafe { alloc.dupe(u8, raw_c) } catch return "rgb(0, 0, 0)";
            return res;
        }
        let pe = rwGetPropStr(ctx, cur_el, "parentElement");
        if (!rwIsValidObj(pe)) {
            JS_FreeValue(ctx, pe);
            pe = rwGetPropStr(ctx, cur_el, "parentNode");
        }
        JS_FreeValue(ctx, cur_el);
        cur_el = pe;
    }
    JS_FreeValue(ctx, cur_el);
    return "rgb(0, 0, 0)";
}

fn canonicalizeRegisteredPropValImpl(
    ctx_raw: *JSContext!,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    syn_raw: []const u8,
    raw_val: []const u8,
    fs_px: f64,
    el_opt: JSValue,
    lh_px_opt: f64?,
    computed_map_opt: JSValue,
    active_el_ref: JSValue,
): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const prev_canon_el = rwGetPropStr(ctx, global_obj, "__capsurf_activeComputedEl");
    if (el_opt.tag != JS_TAG_UNDEFINED) {
        * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl", JS_DupValue(ctx, el_opt));
    }
    defer {
        * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl", prev_canon_el);
    }

    const syn = if (syn_raw.len > 0) rwTrim(syn_raw) else "*";
    if (std.mem.eql(u8, syn, "*") && std.mem.eql(u8, raw_val, " ")) return " ";
    const val = rwTrim(raw_val);
    if (val.len == 0 || std.mem.eql(u8, syn, "*")) return val;

    if (rwIndexOf(syn, "|") != null) {
        const is_valid_fn = rwGetPropStr(ctx, global_obj, "__capsurf_isValidRegisteredPropertyValue");
        defer JS_FreeValue(ctx, is_valid_fn);
        if (JS_IsFunction(ctx, is_valid_fn)) {
            let start: usize = 0;
            let i: usize = 0;
            while (i <= syn.len) : (i += 1) {
                if (i == syn.len || syn[i] == '|') {
                    const br = rwTrim(syn[start..i]);
                    if (br.len > 0) {
                        const j_br = jsNewString(ctx, br);
                        const j_v = jsNewString(ctx, val);
                        let args: [3]JSValue = [j_br, j_v, jsBool(false)];
                        const vr = JS_Call(ctx, is_valid_fn, global_obj, 3, unsafe { @ptrCast(&args[0]) });
                        JS_FreeValue(ctx, j_br);
                        JS_FreeValue(ctx, j_v);
                        const ok = if (jsIsException(vr)) blk: { rwClearEx(ctx); break :blk false; } else JS_ToBool(ctx, vr) > 0;
                        JS_FreeValue(ctx, vr);
                        if (ok) {
                            const c_res = canonicalizeRegisteredPropValImpl(ctx, global_obj, alloc, br, val, fs_px, jsUndefined(), lh_px_opt, computed_map_opt, active_el_ref);
                            return unsafe { alloc.dupe(u8, c_res) } catch val;
                        }
                    }
                    start = i + 1;
                }
            }
        }
        return val;
    }

    if (rwEndsWith(syn, "#")) {
        const base_syn = rwTrim(syn[0 .. syn.len - 1]);
        let items = rwSplitTopLevelCommas(alloc, val);
        if (items.items.len > 0) {
            let out = OwnedBytes.init(alloc);
            let idx: usize = 0;
            while (idx < items.items.len) : (idx += 1) {
                if (idx > 0) out.appendSlice(", ") catch return val;
                const canon_s = canonicalizeRegisteredPropValImpl(ctx, global_obj, alloc, base_syn, rwTrim(items.items[idx]), fs_px, jsUndefined(), lh_px_opt, computed_map_opt, active_el_ref);
                out.appendSlice(canon_s) catch return val;
            }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
        }
    }

    if (rwEndsWith(syn, "+") && !rwEqlIgnoreCase(syn, "<string>+")) {
        const base_syn = rwTrim(syn[0 .. syn.len - 1]);
        const split_fn = rwGetPropStr(ctx, global_obj, "__capsurf_splitCssTokens");
        defer JS_FreeValue(ctx, split_fn);
        if (JS_IsFunction(ctx, split_fn)) {
            const j_v = jsNewString(ctx, val);
            defer JS_FreeValue(ctx, j_v);
            let args: [1]JSValue = [j_v];
            const toks = JS_Call(ctx, split_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
            if (!jsIsException(toks)) {
                defer JS_FreeValue(ctx, toks);
                const tlen = rwGetArrayLen(ctx, toks);
                if (tlen > 0) {
                    let out = OwnedBytes.init(alloc);
                    let ti: u32 = 0;
                    while (ti < tlen) : (ti += 1) {
                        if (ti > 0) out.appendByte(' ') catch return val;
                        const tv = JS_GetPropertyUint32(ctx, toks, ti);
                        const ts = rwToStringOrEmpty(ctx, alloc, tv);
                        JS_FreeValue(ctx, tv);
                        const canon_s = canonicalizeRegisteredPropValImpl(ctx, global_obj, alloc, base_syn, ts, fs_px, jsUndefined(), lh_px_opt, computed_map_opt, active_el_ref);
                        out.appendSlice(canon_s) catch return val;
                    }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
                }
            } else {
                rwClearEx(ctx);
            }
        }
    }

    if (std.mem.eql(u8, syn, "<transform-list>")) {
        const split_fn = rwGetPropStr(ctx, global_obj, "__capsurf_splitCssTokens");
        defer JS_FreeValue(ctx, split_fn);
        if (JS_IsFunction(ctx, split_fn)) {
            const j_v = jsNewString(ctx, val);
            defer JS_FreeValue(ctx, j_v);
            let args: [1]JSValue = [j_v];
            const toks = JS_Call(ctx, split_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
            if (!jsIsException(toks)) {
                defer JS_FreeValue(ctx, toks);
                const tlen = rwGetArrayLen(ctx, toks);
                if (tlen > 0) {
                    let out = OwnedBytes.init(alloc);
                    let ti: u32 = 0;
                    while (ti < tlen) : (ti += 1) {
                        if (ti > 0) out.appendByte(' ') catch return val;
                        const tv = JS_GetPropertyUint32(ctx, toks, ti);
                        const ts = rwToStringOrEmpty(ctx, alloc, tv);
                        JS_FreeValue(ctx, tv);
                        const canon_s = canonicalizeRegisteredPropValImpl(ctx, global_obj, alloc, "<transform-function>", ts, fs_px, jsUndefined(), lh_px_opt, computed_map_opt, active_el_ref);
                        out.appendSlice(canon_s) catch return val;
                    }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
                }
            } else {
                rwClearEx(ctx);
            }
        }
        return val;
    }

    if (std.mem.eql(u8, syn, "<transform-function>")) {
        if (lp := rwIndexOf(val, "(")) {
            if (val.len > lp + 1 && val[val.len - 1] == ')') {
                const fn_name = val[0..lp];
                let ok_name = fn_name.len > 0;
                for (c of fn_name) {
                    if (!rwIsIdentChar(c)) {
                        ok_name = false;
                        break;
                    }
                }
                if (ok_name) {
                    const fl = rwToLowerAlloc(alloc, fn_name);
                    let raw_args = rwSplitTopLevelCommas(alloc, val[lp + 1 .. val.len - 1]);
                    let out = OwnedBytes.init(alloc);
                    out.appendSlice(fn_name) catch return val;
                    out.appendByte('(') catch return val;
                    let ai: usize = 0;
                    while (ai < raw_args.items.len) : (ai += 1) {
                        if (ai > 0) out.appendSlice(", ") catch return val;
                        const a = rwTrim(raw_args.items[ai]);
                        let arg_syn: []const u8 = "";
                        if (std.mem.eql(u8, fl, "translate") || std.mem.eql(u8, fl, "translatex") || std.mem.eql(u8, fl, "translatey")) {
                            arg_syn = "<length-percentage>";
                        } else if (std.mem.eql(u8, fl, "translatez") || std.mem.eql(u8, fl, "perspective")) {
                            arg_syn = "<length>";
                        } else if (std.mem.eql(u8, fl, "translate3d")) {
                            arg_syn = if (ai < 2) "<length-percentage>" else "<length>";
                        } else if (std.mem.eql(u8, fl, "rotate") || std.mem.eql(u8, fl, "rotatex") || std.mem.eql(u8, fl, "rotatey") || std.mem.eql(u8, fl, "rotatez") || std.mem.eql(u8, fl, "skew") || std.mem.eql(u8, fl, "skewx") || std.mem.eql(u8, fl, "skewy")) {
                            arg_syn = "<angle>";
                        } else if (std.mem.eql(u8, fl, "rotate3d")) {
                            arg_syn = if (ai == 3) "<angle>" else "<number>";
                        } else if (rwStartsWith(fl, "scale") || rwStartsWith(fl, "matrix")) {
                            arg_syn = "<number>";
                        }
                        if (arg_syn.len > 0) {
                            const canon_s = canonicalizeRegisteredPropValImpl(ctx, global_obj, alloc, arg_syn, a, fs_px, jsUndefined(), lh_px_opt, computed_map_opt, active_el_ref);
                            out.appendSlice(canon_s) catch return val;
                        } else {
                            out.appendSlice(a) catch return val;
                        }
                    }
                    out.appendByte(')') catch return val;
    const owned = out.toOwnedSlice() catch return "";
    return owned;
                }
            }
        }
        return val;
    }

    if (std.mem.eql(u8, syn, "<length>")) {
        if (px := rwEvalCssLengthExpr(ctx, global_obj, val, 0.0, fs_px, lh_px_opt)) {
            return rwJoin2(alloc, rwFormatFixed6Clean(alloc, px), "px");
        }
    } else if (std.mem.eql(u8, syn, "<percentage>")) {
        if (rwIndexOf(val, "%") != null) {
            let fake = OwnedBytes.init(alloc);
            for (ch of val) {
                if (ch == '%') fake.appendSlice("px") catch return val
                else fake.appendByte(ch) catch return val;
            }
            if (fpx := rwEvalCssLengthExpr(ctx, global_obj, fake.items, 0.0, fs_px, lh_px_opt)) {
                return rwJoin2(alloc, rwFormatFixed6Clean(alloc, fpx), "%");
            }
        }
    } else if (std.mem.eql(u8, syn, "<length-percentage>")) {
        if (rwIndexOf(val, "%") == null) {
            if (px := rwEvalCssLengthExpr(ctx, global_obj, val, 0.0, fs_px, lh_px_opt)) {
                return rwJoin2(alloc, rwFormatFixed6Clean(alloc, px), "px");
            }
        } else {
            if (res_lp := rwEvalPctLinearParts(ctx, global_obj, alloc, val, fs_px, lh_px_opt)) {
                return res_lp;
            }
        }
    } else if (std.mem.eql(u8, syn, "<color>")) {
        let col_val = val;
        if (rwIndexOfIgnoreCase(col_val, "currentcolor") != null && !rwGetBoolProp(ctx, global_obj, "__capsurf_inCanonColor", false)) {
            * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_inCanonColor", jsBool(true));
            defer { * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_inCanonColor", jsBool(false)); }

            const resolved_col = rwResolveCurrentColorFromTree(ctx, global_obj, alloc, el_opt, computed_map_opt, active_el_ref);
            col_val = rwReplaceCurrentColor(alloc, col_val, resolved_col);
        }
        if (rwStartsWithIgnoreCase(col_val, "color(srgb ") &&
            col_val.len >= 13 && col_val[col_val.len - 1] == ')' &&
            std.mem.indexOfScalar(u8, col_val, '%') == null &&
            rwIndexOfIgnoreCase(col_val, "from ") == null &&
            rwIndexOfIgnoreCase(col_val, "var(") == null &&
            rwIndexOfIgnoreCase(col_val, "currentcolor") == null &&
            (rwIndexOfIgnoreCase(col_val, "calc(") != null ||
             rwIndexOfIgnoreCase(col_val, "sibling-index") != null ||
             rwIndexOfIgnoreCase(col_val, "sibling-count") != null))
        {
            const body_srgb = rwTrim(col_val[11 .. col_val.len - 1]);
            let toks_srgb = ManagedVec<[]const u8>.init(alloc);
            let ti_s: usize = 0;
            while (ti_s < body_srgb.len) {
                while (ti_s < body_srgb.len && rwIsWs(body_srgb[ti_s])) : (ti_s += 1) {}
                if (ti_s >= body_srgb.len) break;
                if (body_srgb[ti_s] == '/') {
                    toks_srgb.push("/") catch {};
                    ti_s += 1;
                    continue;
                }
                const ts_start = ti_s;
                let p_dep: i32 = 0;
                while (ti_s < body_srgb.len) : (ti_s += 1) {
                    const c = body_srgb[ti_s];
                    if (c == '(') p_dep += 1
                    else if (c == ')') { if (p_dep > 0) p_dep -= 1; }
                    else if (p_dep == 0 && (rwIsWs(c) || c == '/')) break;
                }
                if (ti_s > ts_start) {
                    toks_srgb.push(body_srgb[ts_start..ti_s]) catch {};
                }
            }
            const has_alpha = toks_srgb.items.len == 5 && std.mem.eql(u8, toks_srgb.items[3], "/");
            if (toks_srgb.items.len == 3 || has_alpha) {
                let srgb_sib = RwSiblingStats{ idx: 1.0, cnt: 1.0 };
                if (rwIndexOfIgnoreCase(col_val, "sibling-index") != null || rwIndexOfIgnoreCase(col_val, "sibling-count") != null) {
                    const sib_el = if (rwIsValidObj(el_opt)) el_opt else active_el_ref;
                    srgb_sib = rwComputeSiblingStats(ctx, sib_el);
                }
                let ch_strs: [3][]const u8 = ["0", "0", "0"];
                let all_ok = true;
                let ci_s: usize = 0;
                while (ci_s < 3) : (ci_s += 1) {
                    const tok = toks_srgb.items[ci_s];
                    if (rwEqlIgnoreCase(tok, "none")) {
                        ch_strs[ci_s] = "none";
                    } else if (mv := rwEvalCssMathFull(alloc, tok, fs_px, srgb_sib.idx, srgb_sib.cnt)) {
                        if (mv.unit == .none && !std.math.isNan(mv.val) && !std.math.isInf(mv.val)) {
                            ch_strs[ci_s] = rwFormatFixed6Clean(alloc, mv.val);
                        } else {
                            all_ok = false;
                            break;
                        }
                    } else {
                        all_ok = false;
                        break;
                    }
                }
                if (all_ok) {
                    if (!has_alpha) {
                        return unsafe { std.fmt.allocPrint(alloc, "color(srgb {s} {s} {s})", .{ ch_strs[0], ch_strs[1], ch_strs[2] }) } catch col_val;
                    } else {
                        const atok = toks_srgb.items[4];
                        if (rwEqlIgnoreCase(atok, "none")) {
                            return unsafe { std.fmt.allocPrint(alloc, "color(srgb {s} {s} {s} / none)", .{ ch_strs[0], ch_strs[1], ch_strs[2] }) } catch col_val;
                        } else if (av := rwEvalCssMathFull(alloc, atok, fs_px, srgb_sib.idx, srgb_sib.cnt)) {
                            if (av.unit == .none && !std.math.isNan(av.val) && !std.math.isInf(av.val)) {
                                let clamped = av.val;
                                if (clamped < 0.0) clamped = 0.0;
                                if (clamped > 1.0) clamped = 1.0;
                                if (@abs(clamped - 1.0) < 1.0e-7) {
                                    return unsafe { std.fmt.allocPrint(alloc, "color(srgb {s} {s} {s})", .{ ch_strs[0], ch_strs[1], ch_strs[2] }) } catch col_val;
                                }
                                return unsafe { std.fmt.allocPrint(alloc, "color(srgb {s} {s} {s} / {s})", .{ ch_strs[0], ch_strs[1], ch_strs[2], rwFormatFixed6Clean(alloc, clamped) }) } catch col_val;
                            }
                        }
                    }
                }
            }
        }
        if (std.mem.startsWith(u8, col_val, "color(srgb ") &&
            col_val.len >= 13 && col_val[col_val.len - 1] == ')' &&
            std.mem.indexOfScalar(u8, col_val, '%') == null &&
            std.mem.indexOf(u8, col_val, "calc(") == null &&
            std.mem.indexOf(u8, col_val, "from ") == null &&
            std.mem.indexOf(u8, col_val, "var(") == null &&
            std.mem.indexOf(u8, col_val, "currentcolor") == null)
        {
            if (std.mem.indexOf(u8, col_val, "none") != null) {
                let ri: usize = 11;
                while (ri < col_val.len - 1) : (ri += 1) {
                    if (col_val[ri] == '.') {
                        let rj = ri + 1;
                        while (rj < col_val.len - 1 && col_val[rj] >= '0' && col_val[rj] <= '9') : (rj += 1) {}
                        const frac_len = rj - (ri + 1);
                        if ((frac_len == 7 || frac_len == 8) && col_val[rj - 1] != '0') return col_val;
                        ri = rj;
                    }
                }
            } else if (std.mem.indexOfScalar(u8, col_val, '/') == null) {
                const body = std.mem.trim(u8, col_val[11 .. col_val.len - 1], " \t\r\n");
                let it = std.mem.tokenizeAny(u8, body, " \t\r\n");
                let n_parts: usize = 0;
                let all_unit_num = true;
                while (tok := it.next()) {
                    n_parts += 1;
                    const v = std.fmt.parseFloat(f64, tok) catch {
                        all_unit_num = false;
                        break;
                    };
                    if (!(v >= 0.0 && v <= 1.0)) {
                        all_unit_num = false;
                        break;
                    }
                }
                if (all_unit_num && n_parts == 3) return col_val;
            }
        }
        const nsc_fn = rwGetPropStr(ctx, global_obj, "__capsurf_normalizeSingleColor");
        defer JS_FreeValue(ctx, nsc_fn);
        if (JS_IsFunction(ctx, nsc_fn)) {
            const j_cv = jsNewString(ctx, col_val);
            defer JS_FreeValue(ctx, j_cv);
            let args: [1]JSValue = [j_cv];
            const nc = JS_Call(ctx, nsc_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
            defer JS_FreeValue(ctx, nc);
            if (!jsIsException(nc)) {
                if (ncs := rwToAllocStr(ctx, alloc, nc)) {
                    if (ncs.len > 0) return ncs;
                }
            } else {
                rwClearEx(ctx);
            }
        }
        const ncv_fn = rwGetPropStr(ctx, global_obj, "__capsurf_normalizeCssValue");
        defer JS_FreeValue(ctx, ncv_fn);
        if (JS_IsFunction(ctx, ncv_fn)) {
            const j_p = jsNewString(ctx, "color");
            const j_cv = jsNewString(ctx, col_val);
            defer JS_FreeValue(ctx, j_p);
            defer JS_FreeValue(ctx, j_cv);
            let args: [2]JSValue = [j_p, j_cv];
            const nc = JS_Call(ctx, ncv_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
            defer JS_FreeValue(ctx, nc);
            if (!jsIsException(nc)) {
                if (ncs := rwToAllocStr(ctx, alloc, nc)) return ncs;
            } else {
                rwClearEx(ctx);
            }
        }
    } else if (std.mem.eql(u8, syn, "<angle>")) {
        // Check simple `<num>(deg|rad|grad|turn)`
        let unit_start = val.len;
        while (unit_start > 0 && rwIsAlpha(val[unit_start - 1])) : (unit_start -= 1) {}
        if (unit_start > 0 && unit_start < val.len) {
            const num_s = val[0..unit_start];
            const unit_s = val[unit_start..];
            if (n := std.fmt.parseFloat(f64, num_s) catch null) {
                let deg: f64? = null;
                if (rwEqlIgnoreCase(unit_s, "deg")) deg = n
                else if (rwEqlIgnoreCase(unit_s, "rad")) deg = (n * 180.0) / std.math.pi
                else if (rwEqlIgnoreCase(unit_s, "grad")) deg = n * 0.9
                else if (rwEqlIgnoreCase(unit_s, "turn")) deg = n * 360.0;
                if (d := deg) {
                    return rwJoin2(alloc, rwFormatFixed6Clean(alloc, d), "deg");
                }
            }
        }
        // Fallback: if math expression, eval via angle-aware evaluator
        if (rwStartsWithIgnoreCase(val, "calc(") || rwStartsWithIgnoreCase(val, "min(") || rwStartsWithIgnoreCase(val, "max(") || rwStartsWithIgnoreCase(val, "clamp(")) {
            if (deg := rwEvalCssAngleExpr(ctx, global_obj, alloc, val, fs_px)) {
                return rwJoin2(alloc, rwFormatFixed6Clean(alloc, deg), "deg");
            }
        }
    } else if (std.mem.eql(u8, syn, "<time>")) {
        if (rwEndsWithIgnoreCase(val, "ms") && val.len > 2) {
            if (n := std.fmt.parseFloat(f64, val[0 .. val.len - 2]) catch null) {
                return rwJoin2(alloc, rwFormatFixed6Clean(alloc, n / 1000.0), "s");
            }
        } else if (rwEndsWithIgnoreCase(val, "s") && val.len > 1) {
            if (n := std.fmt.parseFloat(f64, val[0 .. val.len - 1]) catch null) {
                return rwJoin2(alloc, rwFormatFixed6Clean(alloc, n), "s");
            }
        }
    } else if (std.mem.eql(u8, syn, "<resolution>")) {
        let unit_start = val.len;
        while (unit_start > 0 && rwIsAlpha(val[unit_start - 1])) : (unit_start -= 1) {}
        if (unit_start > 0 && unit_start < val.len) {
            const num_s = val[0..unit_start];
            const unit_s = val[unit_start..];
            if (n := std.fmt.parseFloat(f64, num_s) catch null) {
                let dppx: f64? = null;
                if (rwEqlIgnoreCase(unit_s, "dppx") || rwEqlIgnoreCase(unit_s, "x")) dppx = n
                else if (rwEqlIgnoreCase(unit_s, "dpi")) dppx = n / 96.0
                else if (rwEqlIgnoreCase(unit_s, "dpcm")) dppx = (n * 2.54) / 96.0;
                if (d := dppx) {
                    return rwJoin2(alloc, rwFormatFixed6Clean(alloc, d), "dppx");
                }
            }
        }
    } else if (std.mem.eql(u8, syn, "<string>") || rwStartsWithIgnoreCase(syn, "<string>")) {
        if (rwIndexOf(syn, "#") != null && rwIndexOf(syn, "+") == null) {
            let items = rwSplitTopLevelCommas(alloc, val);
            if (items.items.len > 0) {
                let out = OwnedBytes.init(alloc);
                let ii: usize = 0;
                while (ii < items.items.len) : (ii += 1) {
                    if (ii > 0) out.appendSlice(", ") catch return val;
                    out.appendSlice(rwDecodeCssStringToken(alloc, rwTrim(items.items[ii]))) catch return val;
                }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
            }
        } else {
            const split_fn = rwGetPropStr(ctx, global_obj, "__capsurf_splitCssTokens");
            defer JS_FreeValue(ctx, split_fn);
            if (JS_IsFunction(ctx, split_fn)) {
                const j_v = jsNewString(ctx, val);
                defer JS_FreeValue(ctx, j_v);
                let args: [1]JSValue = [j_v];
                const toks = JS_Call(ctx, split_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
                if (!jsIsException(toks)) {
                    defer JS_FreeValue(ctx, toks);
                    const tlen = rwGetArrayLen(ctx, toks);
                    if (tlen > 0) {
                        let out = OwnedBytes.init(alloc);
                        let ti: u32 = 0;
                        while (ti < tlen) : (ti += 1) {
                            if (ti > 0) out.appendByte(' ') catch return val;
                            const tv = JS_GetPropertyUint32(ctx, toks, ti);
                            const ts = rwToStringOrEmpty(ctx, alloc, tv);
                            JS_FreeValue(ctx, tv);
                            if (rwEndsWith(ts, ",")) {
                                out.appendSlice(rwDecodeCssStringToken(alloc, ts[0 .. ts.len - 1])) catch return val;
                                out.appendByte(',') catch return val;
                            } else {
                                out.appendSlice(rwDecodeCssStringToken(alloc, ts)) catch return val;
                            }
                        }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
                    }
                } else {
                    rwClearEx(ctx);
                }
            }
        }
        return rwDecodeCssStringToken(alloc, val);
    } else if (std.mem.eql(u8, syn, "<integer>") || std.mem.eql(u8, syn, "<number>")) {
        if (rwStartsWithIgnoreCase(val, "calc(")) {
            if (num := rwEvalCssLengthExpr(ctx, global_obj, val, 0.0, fs_px, null)) {
                if (std.mem.eql(u8, syn, "<integer>")) {
                    const rounded = @round(num);
                    return rwFormatFixed6Clean(alloc, rounded);
                }
                return rwFormatFixed6Clean(alloc, num);
            }
        }
    }

    return val;
}

// =========================================================================
// 7. resolveVarsInMap
// =========================================================================

fn rwHasVarOrEnvCall(s: []const u8): bool {
    return rwFindNextVarOrEnv(s, 0) != null;
}

fn rwFindNextVarOrEnv(s: []const u8, start: usize): usize? {
    let i = start;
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
        if (i + 4 <= s.len && (rwEqlIgnoreCase(s[i .. i + 4], "var(") || rwEqlIgnoreCase(s[i .. i + 4], "env("))) {
            if (i == 0 || !rwIsIdentChar(s[i - 1])) return i;
        } else if (i + 5 <= s.len && rwEqlIgnoreCase(s[i .. i + 5], "attr(")) {
            if (i == 0 || !rwIsIdentChar(s[i - 1])) return i;
        } else if (i + 3 <= s.len && rwEqlIgnoreCase(s[i .. i + 3], "if(")) {
            if (i == 0 || !rwIsIdentChar(s[i - 1])) return i;
        } else if (i + 6 <= s.len && rwEqlIgnoreCase(s[i .. i + 6], "ident(")) {
            if (i == 0 || !rwIsIdentChar(s[i - 1])) return i;
        } else if (i + 8 <= s.len && rwEqlIgnoreCase(s[i .. i + 8], "inherit(")) {
            if (i == 0 || !rwIsIdentChar(s[i - 1])) return i;
        } else if (i + 12 <= s.len && rwEqlIgnoreCase(s[i .. i + 12], "random-item(")) {
            if (i == 0 || !rwIsIdentChar(s[i - 1])) return i;
        } else if (i + 7 <= s.len && rwEqlIgnoreCase(s[i .. i + 7], "random(")) {
            if (i == 0 || !rwIsIdentChar(s[i - 1])) return i;
        } else if (i + 3 < s.len && s[i] == '-' && s[i + 1] == '-') {
            if (i == 0 || !rwIsIdentChar(s[i - 1])) {
                let k: usize = i + 2;
                while (k < s.len && rwIsIdentChar(s[k])) : (k += 1) {}
                if (k > i + 2 && k < s.len && s[k] == '(') {
                    return i;
                }
            }
        }
    }
    return null;
}

fn rwHasFontRelativeUnit(s: []const u8): bool {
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
        if (i > 0 && rwIsDigit(s[i - 1])) {
            if (i + 3 <= s.len && rwEqlIgnoreCase(s[i .. i + 3], "cap")) {
                if (i + 3 == s.len || !rwIsIdentChar(s[i + 3])) return true;
            }
            if (i + 2 <= s.len && (rwEqlIgnoreCase(s[i .. i + 2], "em") || rwEqlIgnoreCase(s[i .. i + 2], "ex") ||
                rwEqlIgnoreCase(s[i .. i + 2], "ch") || rwEqlIgnoreCase(s[i .. i + 2], "ic") || rwEqlIgnoreCase(s[i .. i + 2], "lh"))) {
                if (i + 2 == s.len || !rwIsIdentChar(s[i + 2])) return true;
            }
        }
    }
    return false;
}

fn rwIsOverflowProp(name: []const u8): bool {
    return rwEqlIgnoreCase(name, "overflow") ||
        rwEqlIgnoreCase(name, "overflow-x") ||
        rwEqlIgnoreCase(name, "overflow-y") ||
        rwEqlIgnoreCase(name, "overflow-inline") ||
        rwEqlIgnoreCase(name, "overflow-block");
}

fn rwHasViewportUnit(s: []const u8): bool {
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
        if (i > 0 && rwIsDigit(s[i - 1])) {
            if (i + 5 <= s.len && (rwEqlIgnoreCase(s[i .. i + 5], "svmin") || rwEqlIgnoreCase(s[i .. i + 5], "svmax") ||
                rwEqlIgnoreCase(s[i .. i + 5], "lvmin") || rwEqlIgnoreCase(s[i .. i + 5], "lvmax") ||
                rwEqlIgnoreCase(s[i .. i + 5], "dvmin") || rwEqlIgnoreCase(s[i .. i + 5], "dvmax"))) {
                if (i + 5 == s.len || !rwIsIdentChar(s[i + 5])) return true;
            }
            if (i + 4 <= s.len && (rwEqlIgnoreCase(s[i .. i + 4], "vmin") || rwEqlIgnoreCase(s[i .. i + 4], "vmax"))) {
                if (i + 4 == s.len || !rwIsIdentChar(s[i + 4])) return true;
            }
            if (i + 3 <= s.len && (rwEqlIgnoreCase(s[i .. i + 3], "svw") || rwEqlIgnoreCase(s[i .. i + 3], "svh") ||
                rwEqlIgnoreCase(s[i .. i + 3], "svi") || rwEqlIgnoreCase(s[i .. i + 3], "svb") ||
                rwEqlIgnoreCase(s[i .. i + 3], "lvw") || rwEqlIgnoreCase(s[i .. i + 3], "lvh") ||
                rwEqlIgnoreCase(s[i .. i + 3], "lvi") || rwEqlIgnoreCase(s[i .. i + 3], "lvb") ||
                rwEqlIgnoreCase(s[i .. i + 3], "dvw") || rwEqlIgnoreCase(s[i .. i + 3], "dvh") ||
                rwEqlIgnoreCase(s[i .. i + 3], "dvi") || rwEqlIgnoreCase(s[i .. i + 3], "dvb"))) {
                if (i + 3 == s.len || !rwIsIdentChar(s[i + 3])) return true;
            }
            if (i + 2 <= s.len && (rwEqlIgnoreCase(s[i .. i + 2], "vw") || rwEqlIgnoreCase(s[i .. i + 2], "vh") ||
                rwEqlIgnoreCase(s[i .. i + 2], "vi") || rwEqlIgnoreCase(s[i .. i + 2], "vb"))) {
                if (i + 2 == s.len || !rwIsIdentChar(s[i + 2])) return true;
            }
        }
    }
    return false;
}

fn rwCustomPropDependsOnViewport(st: *VarResolverState, name: []const u8, depth: i32): bool {
    if (depth > 8) return false;
    const raw_opt = st.custom_raw.get(name);
    if (raw_opt == null) return false;
    const raw = raw_opt.?;
    if (rwHasViewportUnit(raw)) return true;
    let i: usize = 0;
    while (i + 4 <= raw.len) : (i += 1) {
        if (rwEqlIgnoreCase(raw[i .. i + 4], "var(")) {
            let j = i + 4;
            while (j < raw.len && rwIsWs(raw[j])) : (j += 1) {}
            const n_start = j;
            while (j < raw.len && (rwIsIdentChar(raw[j]) || raw[j] == '-')) : (j += 1) {}
            const ref_name = raw[n_start..j];
            if (rwIsValidCustomPropName(ref_name) && rwCustomPropDependsOnViewport(st, ref_name, depth + 1)) {
                return true;
            }
            i = j;
        }
    }
    return false;
}

fn rwStripLeadingWsAndComments(s: []const u8): []const u8 {
    let i: usize = 0;
    while (i < s.len) {
        if (rwIsWs(s[i])) {
            i += 1;
        } else if (i + 1 < s.len && s[i] == '/' && s[i + 1] == '*') {
            if (end_idx := rwIndexOfFrom(s, "*/", i + 2)) {
                i = end_idx + 2;
            } else {
                return "";
            }
        } else {
            break;
        }
    }
    return rwTrim(s[i..]);
}

fn rwHasMathOrSiblingOrAttrFn(s: []const u8): bool {
    const fns: [8][]const u8 = ["sign(", "abs(", "calc(", "min(", "max(", "clamp(", "sibling-", "attr("];
    for (f of fns) {
        let i: usize = 0;
        while (i + f.len <= s.len) : (i += 1) {
            if (rwEqlIgnoreCase(s[i .. i + f.len], f)) {
                if (i == 0 || !rwIsIdentChar(s[i - 1])) return true;
            }
        }
    }
    return false;
}

struct RwCssFuncParam {
    name: []const u8,
    type_syntax: []const u8,
    default_val: ([]const u8)?,
}

struct RwCssFuncDef {
    name: []const u8,
    params: []const RwCssFuncParam,
    return_type: []const u8,
    body_text: []const u8,
    scope_idx: usize,
}

struct RwFuncLocalEntry {
    raw: []const u8,
    type_syntax: []const u8,
    resolved: ([]const u8)?,
    is_resolved: bool,
    is_invalid: bool,
    is_visiting: bool,
    has_param_initial: bool,
    param_initial_val: ([]const u8)?,
    param_initial_invalid: bool,
}

struct RwFuncStackFrame {
    func_name: []const u8,
    locals: ManagedStringMap<RwFuncLocalEntry>,
    result_raw: ([]const u8)?,
    return_type: []const u8,
    scope_idx: usize,
}

const VisitedCustomProp = struct {
    name: []const u8,
    val: []const u8,
};

let g_rw_func_random_invoc_counter: u64 = 0;

const VarResolverState = struct {
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    computed_map: JSValue,
    element: JSValue,
    inh_snap: JSValue,
    has_inh_snap: bool,
    prev_layer_snap: JSValue,
    has_prev_layer_snap: bool,
    prev_rule_snap: JSValue,
    has_prev_rule_snap: bool,
    custom_raw: ManagedStringMap<[]const u8>,
    resolved_custom: ManagedStringMap<[]const u8>,
    cycled_custom: ManagedStringMap<u8>,
    visiting_set: ManagedStringMap<u8>,
    visiting_stack: ManagedVec<[]const u8>,
    track_visited: bool,
    visited_custom_for_prop: ManagedVec<VisitedCustomProp>,
    attr_tainted_custom: ManagedStringMap<u8>,
    font_rel_custom: ManagedStringMap<u8>,
    funcs_loaded: bool,
    func_scopes: ManagedVec<ManagedStringMap<RwCssFuncDef> >,
    func_frames: ManagedVec<RwFuncStackFrame>,
    func_frame_limit: i64?,
    active_funcs: ManagedStringMap<u8>,
    skip_own_shadow: bool,
    cur_prop_name: []const u8,
    cur_random_idx: u32,
    defer_random: bool,
    random_in_func_typed: bool,
    random_invoc_id: u64,
};

fn rwResolveRegisteredInitialValue(st: *VarResolverState, var_name: []const u8): ([]const u8)? {
    const reg = rwGetRegisteredProp(st.ctx, st.global_obj, var_name);
    defer JS_FreeValue(st.ctx, reg);
    if (!rwIsValidObj(reg)) return null;
    const iv = rwGetPropStr(st.ctx, reg, "initialValue");
    defer JS_FreeValue(st.ctx, iv);
    if (rwIsNullOrUndef(iv)) return null;
    const syn = rwGetStrProp(st.ctx, st.alloc, reg, "syntax") ?? "*";
    const iv_str = rwToStringOrEmpty(st.ctx, st.alloc, iv);
    const res = canonicalizeRegisteredPropValImpl(st.ctx, st.global_obj, st.alloc, syn, iv_str, 16.0, jsUndefined(), null, jsUndefined(), jsUndefined());
    return unsafe { st.alloc.dupe(u8, res) } catch null;
}

fn rwEvalIdentFn(st: *VarResolverState, inside: []const u8, depth: i32): ([]const u8)? {
    const exp_opt: ([]const u8)? = if (rwHasVarOrEnvCall(inside)) rwSubstituteStr(st, inside, depth + 1) else inside;
    if (exp_opt == null) return null;
    const expanded = exp_opt.?;
    let out = OwnedBytes.init(st.alloc);
    let count: usize = 0;
    let i: usize = 0;
    while (i < expanded.len) {
        while (i < expanded.len && rwIsWs(expanded[i])) : (i += 1) {}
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
            } else if (p_depth == 0 && rwIsWs(ch)) {
                break;
            }
        }
        const tok = rwTrim(expanded[start..i]);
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
        } else if (rwIndexOf(tok, "(") != null) {
            let fs_px: f64 = 16.0;
            const raw_fs_str = rwTrim(rwMapGetStr(st.ctx, st.alloc, st.computed_map, "font-size") ?? "");
            if (raw_fs_str.len > 0) {
                if (parsed_fs := rwEvalCssLengthExpr(st.ctx, st.global_obj, raw_fs_str, 16.0, 16.0, null)) {
                    if (parsed_fs > 0.0) fs_px = parsed_fs;
                }
            }
            const num_opt = rwEvalCssLengthExpr(st.ctx, st.global_obj, tok, 0.0, fs_px, null);
            if (num_opt == null) return null;
            const iv = @as(i64, @intFromFloat(@floor(num_opt.? + 0.5)));
            const num_str = unsafe { std.fmt.allocPrint(st.alloc, "{d}", .{iv}) } catch return null;
            out.appendSlice(num_str) catch return null;
        } else if (iv := std.fmt.parseInt(i64, tok, 10) catch null) {
            const num_str = unsafe { std.fmt.allocPrint(st.alloc, "{d}", .{iv}) } catch return null;
            out.appendSlice(num_str) catch return null;
        } else if (fv := std.fmt.parseFloat(f64, tok) catch null) {
            if (!std.math.isFinite(fv)) return null;
            const iv = @as(i64, @intFromFloat(@floor(fv + 0.5)));
            const num_str = unsafe { std.fmt.allocPrint(st.alloc, "{d}", .{iv}) } catch return null;
            out.appendSlice(num_str) catch return null;
        } else {
            if (tok[0] >= '0' && tok[0] <= '9') return null;
            if (tok[0] == '-' && tok.len > 1 && tok[1] >= '0' && tok[1] <= '9') return null;
            out.appendSlice(tok) catch return null;
        }
        if (out.items.len > MAX_VAR_LEN) return null;
    }
    if (count == 0 || out.items.len == 0) return null;
    if (out.items[0] >= '0' && out.items[0] <= '9') {
        const d_ch = out.items[0];
        const r1 = unsafe { std.fmt.allocPrint(st.alloc, "\\3{c} {s}", .{ d_ch, out.items[1..] }) } catch "";
        if (r1.len > 0) return r1;
    const owned = out.toOwnedSlice() catch return "";
    return owned;
    }
    if (out.items.len >= 2 && out.items[0] == '-' && out.items[1] >= '0' && out.items[1] <= '9') {
        const d_ch = out.items[1];
        const r2 = unsafe { std.fmt.allocPrint(st.alloc, "-\\3{c} {s}", .{ d_ch, out.items[2..] }) } catch "";
        if (r2.len > 0) return r2;
    const owned = out.toOwnedSlice() catch return "";
    return owned;
    }
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

fn rwEvalRandomItemFn(st: *VarResolverState, inside: []const u8, depth: i32): ([]const u8)? {
    let parts = ManagedVec<[]const u8>.init(st.alloc);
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

    const raw_opt = rwTrim(parts.items[0]);
    const opt_sub: ([]const u8)? = if (rwHasVarOrEnvCall(raw_opt)) rwSubstituteStr(st, raw_opt, depth + 1) else raw_opt;
    if (opt_sub == null) return null;
    const opt_s = rwTrim(opt_sub.?);
    if (opt_s.len == 0) return null;

    const n = parts.items.len - 1;
    let selected_idx: usize = 0;
    if (opt_s.len > 6 && rwEqlIgnoreCase(opt_s[0..5], "fixed") && rwIsWs(opt_s[5])) {
        const num_s = rwTrim(opt_s[5..]);
        if (num_s.len == 0) return null;
        const parsed_opt: f64? = std.fmt.parseFloat(f64, num_s) catch null;
        let f: f64 = 0.0;
        if (pv := parsed_opt) {
            f = pv;
        } else if (num_s.len >= 5 && rwEqlIgnoreCase(num_s[0..5], "calc(")) {
            if (mv := rwEvalCssMathFull(st.alloc, num_s, 16.0, 0.0, 1.0)) {
                f = mv.val;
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
    } else {
        let is_auto = false;
        let has_element_scoped = false;
        let has_property_scoped = false;
        let explicit_prop_scoped = false;
        let has_index_scoped = false;
        let dashed_name: []const u8 = "";
        let ua_name: []const u8 = "";
        let ti: usize = 0;
        let seen_any = false;
        while (ti < opt_s.len) {
            while (ti < opt_s.len && rwIsWs(opt_s[ti])) : (ti += 1) {}
            if (ti >= opt_s.len) break;
            const ts = ti;
            while (ti < opt_s.len && !rwIsWs(opt_s[ti])) : (ti += 1) {}
            const tok = opt_s[ts..ti];
            seen_any = true;
            if (rwEqlIgnoreCase(tok, "auto")) {
                is_auto = true;
                has_element_scoped = true;
                has_property_scoped = true;
                has_index_scoped = true;
            } else if (rwEqlIgnoreCase(tok, "element-scoped")) {
                has_element_scoped = true;
            } else if (rwEqlIgnoreCase(tok, "property-scoped")) {
                has_property_scoped = true;
                explicit_prop_scoped = true;
            } else if (rwEqlIgnoreCase(tok, "property-index-scoped")) {
                has_property_scoped = true;
                has_index_scoped = true;
            } else if (tok.len >= 2 && tok[0] == '-' && tok[1] == '-') {
                dashed_name = tok;
            } else if (tok.len >= 3 && rwEqlIgnoreCase(tok[0..3], "ua-")) {
                ua_name = tok;
            } else {
                return null;
            }
        }
        if (!seen_any) return null;
        let h: u64 = 0xcbf29ce484222325;
        h = rwFnv1aBytes(h, "random");
        if (dashed_name.len > 0) {
            h = rwFnv1aBytes(h, "--");
            h = rwFnv1aBytes(h, dashed_name);
        }
        if (has_element_scoped) {
            const nid = rwGetIntProp(st.ctx, st.element, "_nid", 0);
            h = rwFnv1aBytes(h, "el:");
            h = rwFnv1aU64(h, @as(u64, @bitCast(@as(i64, nid))));
            if (st.random_in_func_typed) {
                h = rwFnv1aBytes(h, "inv:");
                h = rwFnv1aU64(h, st.random_invoc_id);
            }
        }
        let eff_ua: []const u8 = "";
        if (ua_name.len > 0) {
            eff_ua = ua_name;
        } else if (has_index_scoped || (is_auto && !explicit_prop_scoped)) {
            const idx_1 = st.cur_random_idx + 1;
            st.cur_random_idx += 1;
            eff_ua = unsafe { std.fmt.allocPrint(st.alloc, "ua-{s}-{d}", .{ rwNormalizeRandomPropName(st.cur_prop_name), idx_1 }) } catch "";
        } else if (has_property_scoped || (!has_element_scoped && dashed_name.len == 0)) {
            eff_ua = unsafe { std.fmt.allocPrint(st.alloc, "ua-{s}", .{ rwNormalizeRandomPropName(st.cur_prop_name) }) } catch "";
        }
        if (eff_ua.len > 0) {
            h = rwFnv1aBytes(h, "ua:");
            h = rwFnv1aBytes(h, eff_ua);
        }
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

    let chosen = rwTrim(parts.items[1 + selected_idx]);
    if (chosen.len >= 2 && chosen[0] == '{' && chosen[chosen.len - 1] == '}') {
        chosen = rwTrim(chosen[1 .. chosen.len - 1]);
    }
    if (chosen.len == 0) return null;
    if (rwHasVarOrEnvCall(chosen)) {
        return rwSubstituteStr(st, chosen, depth + 1);
    }
    return chosen;
}

fn rwFnv1aBytes(seed: u64, data: []const u8): u64 {
    let h = seed;
    for (b of data) {
        h ^= @as(u64, b);
        h *%= 0x100000001b3;
    }
    return h;
}

fn rwFnv1aU64(seed: u64, v: u64): u64 {
    let h = seed;
    let x = v;
    let k: usize = 0;
    while (k < 8) : (k += 1) {
        h ^= x & 0xff;
        h *%= 0x100000001b3;
        x >>= 8;
    }
    return h;
}

fn rwNormalizeRandomPropName(prop: []const u8): []const u8 {
    if (prop.len > 8 && rwEqlIgnoreCase(prop[0..8], "-webkit-")) {
        return prop[8..];
    }
    return prop;
}

fn rwIsRandomOptionsToken(raw: []const u8): bool {
    const t = rwTrim(raw);
    if (t.len == 0) return false;
    if (t.len >= 2 && t[0] == '-' && t[1] == '-') return true;
    if (t.len >= 3 && rwEqlIgnoreCase(t[0..3], "ua-")) return true;
    if (rwEqlIgnoreCase(t, "auto") ||
        rwEqlIgnoreCase(t, "element-scoped") ||
        rwEqlIgnoreCase(t, "property-scoped") ||
        rwEqlIgnoreCase(t, "property-index-scoped")) {
        return true;
    }
    if (t.len > 6 && rwEqlIgnoreCase(t[0..5], "fixed") && rwIsWs(t[5])) return true;
    // Also handle multi-token options like "--foo element-scoped" or "element-scoped property-scoped"
    let sp: usize = 0;
    while (sp < t.len && !rwIsWs(t[sp])) : (sp += 1) {}
    if (sp < t.len) {
        const first = t[0..sp];
        if (first.len >= 2 && first[0] == '-' && first[1] == '-') return true;
        if (first.len >= 3 && rwEqlIgnoreCase(first[0..3], "ua-")) return true;
        if (rwEqlIgnoreCase(first, "auto") ||
            rwEqlIgnoreCase(first, "element-scoped") ||
            rwEqlIgnoreCase(first, "property-scoped") ||
            rwEqlIgnoreCase(first, "property-index-scoped")) {
            return true;
        }
    }
    return false;
}

fn rwIsPctResolvableRandomProp(prop: []const u8): bool {
    if (prop.len == 0) return false;
    if (prop.len >= 2 && prop[0] == '-' && prop[1] == '-') return true;
    return rwEqlIgnoreCase(prop, "font-size") ||
        rwEqlIgnoreCase(prop, "color") ||
        rwEqlIgnoreCase(prop, "background-color") ||
        rwEqlIgnoreCase(prop, "border-color") ||
        rwEqlIgnoreCase(prop, "outline-color") ||
        rwEqlIgnoreCase(prop, "fill") ||
        rwEqlIgnoreCase(prop, "stroke") ||
        rwEqlIgnoreCase(prop, "font-palette");
}

fn rwIsRadialGradColorStopArg(full_val: []const u8, random_idx: usize): bool {
    let d: i32 = 0;
    let seen_comma = false;
    let i = random_idx;
    while (i > 0) {
        i -= 1;
        const ch = full_val[i];
        if (ch == ')') {
            d += 1;
        } else if (ch == '(') {
            if (d == 0) {
                let ne = i;
                while (ne > 0 && rwIsIdentChar(full_val[ne - 1])) : (ne -= 1) {}
                const fn_name = full_val[ne..i];
                if (rwEqlIgnoreCase(fn_name, "radial-gradient") ||
                    rwEqlIgnoreCase(fn_name, "repeating-radial-gradient")) {
                    return seen_comma;
                }
                seen_comma = false;
            } else {
                d -= 1;
            }
        } else if (ch == ',' && d == 0) {
            seen_comma = true;
        }
    }
    return false;
}

fn rwFormatRandomNumber(alloc: std.mem.Allocator, val: f64, unit: RwCssMathUnit): ([]const u8)? {
    if (std.math.isNan(val) || std.math.isInf(val)) return null;
    const clean_v = if (val == 0.0) 0.0 else val;
    const unit_s: []const u8 = switch (unit) {
        .px => "px",
        .pct => "%",
        .deg => "deg",
        .sec => "s",
        else => "",
    };
    const rounded = @round(clean_v);
    if (@abs(clean_v - rounded) < 0.000001 && @abs(rounded) < 1000000000000.0) {
        return unsafe { std.fmt.allocPrint(alloc, "{d}{s}", .{ @as(i64, @intFromFloat(rounded)), unit_s }) } catch null;
    }
    let buf: [64]u8 = undefined;
    const formatted = std.fmt.bufPrint(&buf, "{d:.4}", .{clean_v}) catch return null;
    let end = formatted.len;
    if (std.mem.indexOfScalar(u8, formatted, '.') != null) {
        while (end > 0 && formatted[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && formatted[end - 1] == '.') end -= 1;
    }
    return unsafe { std.fmt.allocPrint(alloc, "{s}{s}", .{ formatted[0..end], unit_s }) } catch null;
}

const RwRelRgbCh = struct {
    r: f64,
    g: f64,
    b: f64,
    alpha: f64,
};

fn rwParseRgbOrRgbaChannels(s_in: []const u8): RwRelRgbCh? {
    const s = rwTrim(s_in);
    let scale: f64 = 1.0;
    let body: []const u8 = "";
    if (s.len > 5 && rwEqlIgnoreCase(s[0..4], "rgb(") && s[s.len - 1] == ')') {
        body = rwTrim(s[4 .. s.len - 1]);
    } else if (s.len > 6 && rwEqlIgnoreCase(s[0..5], "rgba(") && s[s.len - 1] == ')') {
        body = rwTrim(s[5 .. s.len - 1]);
    } else if (s.len > 12 && rwEqlIgnoreCase(s[0..11], "color(srgb ") && s[s.len - 1] == ')') {
        body = rwTrim(s[11 .. s.len - 1]);
        scale = 255.0;
    } else {
        return null;
    }

    let vals: [4]f64 = [0.0, 0.0, 0.0, 1.0];
    let n_vals: usize = 0;
    let i: usize = 0;
    while (i < body.len && n_vals < 4) {
        while (i < body.len && (rwIsWs(body[i]) || body[i] == ',' || body[i] == '/')) : (i += 1) {}
        if (i >= body.len) break;
        const ts = i;
        while (i < body.len && !rwIsWs(body[i]) && body[i] != ',' && body[i] != '/') : (i += 1) {}
        const tok = body[ts..i];
        if (tok.len == 0) continue;
        let is_pct = false;
        let num_tok = tok;
        if (num_tok[num_tok.len - 1] == '%') {
            is_pct = true;
            num_tok = num_tok[0 .. num_tok.len - 1];
        }
        const v = std.fmt.parseFloat(f64, num_tok) catch return null;
        if (n_vals < 3) {
            vals[n_vals] = if (is_pct) v * 2.55 else v * scale;
        } else {
            vals[3] = if (is_pct) v / 100.0 else v;
        }
        n_vals += 1;
    }
    if (n_vals < 3) return null;
    return RwRelRgbCh{ r: vals[0], g: vals[1], b: vals[2], alpha: vals[3] };
}

fn rwExtractEnclosingRelRgbCh(st: *VarResolverState, full_val: []const u8, random_idx: usize, depth: i32): RwRelRgbCh? {
    if (random_idx == 0 || random_idx > full_val.len) return null;
    let p: usize = random_idx;
    let d: i32 = 0;
    while (p > 0) {
        p -= 1;
        const ch = full_val[p];
        if (ch == ')') {
            d += 1;
            continue;
        }
        if (ch != '(') continue;
        if (d > 0) {
            d -= 1;
            continue;
        }
        let name_end: usize = p;
        let name_start: usize = name_end;
        while (name_start > 0 && rwIsAlpha(full_val[name_start - 1])) : (name_start -= 1) {}
        const fn_name = full_val[name_start..name_end];
        if (!rwEqlIgnoreCase(fn_name, "rgb") && !rwEqlIgnoreCase(fn_name, "rgba")) {
            continue;
        }
        let k: usize = p + 1;
        while (k < random_idx && rwIsWs(full_val[k])) : (k += 1) {}
        if (k + 5 > random_idx || !rwEqlIgnoreCase(full_val[k .. k + 4], "from") || !rwIsWs(full_val[k + 4])) {
            continue;
        }
        k += 4;
        while (k < random_idx && rwIsWs(full_val[k])) : (k += 1) {}
        const orig_start = k;
        let od: i32 = 0;
        while (k < random_idx) : (k += 1) {
            const c = full_val[k];
            if (c == '(') {
                od += 1;
            } else if (c == ')') {
                if (od == 0) break;
                od -= 1;
            } else if (od == 0 && rwIsWs(c)) {
                break;
            }
        }
        const orig_raw = rwTrim(full_val[orig_start..k]);
        if (orig_raw.len == 0 || rwIndexOfIgnoreCase(orig_raw, "random(") != null) return null;
        const orig_sub: ([]const u8)? = if (rwHasVarOrEnvCall(orig_raw)) rwSubstituteStr(st, orig_raw, depth + 1) else orig_raw;
        if (orig_sub == null) return null;
        const orig_s = rwTrim(orig_sub.?);
        if (orig_s.len == 0) return null;
        if (direct := rwParseRgbOrRgbaChannels(orig_s)) {
            return direct;
        }
        const nsc_fn = rwGetPropStr(st.ctx, st.global_obj, "__capsurf_normalizeSingleColor");
        defer JS_FreeValue(st.ctx, nsc_fn);
        if (JS_IsFunction(st.ctx, nsc_fn)) {
            const j_cv = jsNewString(st.ctx, orig_s);
            defer JS_FreeValue(st.ctx, j_cv);
            let args: [1]JSValue = [j_cv];
            const nc = JS_Call(st.ctx, nsc_fn, st.global_obj, 1, unsafe { @ptrCast(&args[0]) });
            defer JS_FreeValue(st.ctx, nc);
            if (!jsIsException(nc)) {
                if (ncs := rwToAllocStr(st.ctx, st.alloc, nc)) {
                    return rwParseRgbOrRgbaChannels(ncs);
                }
            } else {
                rwClearEx(st.ctx);
            }
        }
        return null;
    }
    return null;
}

fn rwSubstRelRgbIdents(alloc: std.mem.Allocator, expr: []const u8, ch: RwRelRgbCh): []const u8 {
    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < expr.len) {
        if (rwIsAlpha(expr[i])) {
            let j: usize = i;
            while (j < expr.len && rwIsAlpha(expr[j])) : (j += 1) {}
            const left_ok = i == 0 || !rwIsIdentChar(expr[i - 1]);
            const right_ok = j == expr.len || !rwIsIdentChar(expr[j]);
            const word = expr[i..j];
            if (left_ok && right_ok) {
                if (rwEqlIgnoreCase(word, "r")) {
                    out.appendByte('(') catch return expr;
                    out.appendSlice(rwFormatFixed6Clean(alloc, ch.r)) catch return expr;
                    out.appendByte(')') catch return expr;
                    i = j;
                    continue;
                }
                if (rwEqlIgnoreCase(word, "g")) {
                    out.appendByte('(') catch return expr;
                    out.appendSlice(rwFormatFixed6Clean(alloc, ch.g)) catch return expr;
                    out.appendByte(')') catch return expr;
                    i = j;
                    continue;
                }
                if (rwEqlIgnoreCase(word, "b")) {
                    out.appendByte('(') catch return expr;
                    out.appendSlice(rwFormatFixed6Clean(alloc, ch.b)) catch return expr;
                    out.appendByte(')') catch return expr;
                    i = j;
                    continue;
                }
                if (rwEqlIgnoreCase(word, "alpha")) {
                    out.appendByte('(') catch return expr;
                    out.appendSlice(rwFormatFixed6Clean(alloc, ch.alpha)) catch return expr;
                    out.appendByte(')') catch return expr;
                    i = j;
                    continue;
                }
            }
            out.appendSlice(word) catch return expr;
            i = j;
            continue;
        }
        out.appendByte(expr[i]) catch return expr;
        i += 1;
    }
    return out.toOwnedSlice() catch "";
}

fn rwEvalRandomFn(st: *VarResolverState, inside: []const u8, depth: i32, full_val: []const u8, random_idx: usize): ([]const u8)? {
    let parts = ManagedVec<[]const u8>.init(st.alloc);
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
    if (parts.items.len < 2 || parts.items.len > 4) return null;

    let has_opt = false;
    let opt_raw: []const u8 = "";
    let min_raw: []const u8 = "";
    let max_raw: []const u8 = "";
    let has_step = false;
    let step_raw: []const u8 = "";
    if (parts.items.len == 2) {
        min_raw = rwTrim(parts.items[0]);
        max_raw = rwTrim(parts.items[1]);
    } else if (parts.items.len == 4) {
        has_opt = true;
        opt_raw = rwTrim(parts.items[0]);
        min_raw = rwTrim(parts.items[1]);
        max_raw = rwTrim(parts.items[2]);
        has_step = true;
        step_raw = rwTrim(parts.items[3]);
    } else {
        if (rwIsRandomOptionsToken(parts.items[0])) {
            has_opt = true;
            opt_raw = rwTrim(parts.items[0]);
            min_raw = rwTrim(parts.items[1]);
            max_raw = rwTrim(parts.items[2]);
        } else {
            min_raw = rwTrim(parts.items[0]);
            max_raw = rwTrim(parts.items[1]);
            has_step = true;
            step_raw = rwTrim(parts.items[2]);
        }
    }

    const fs_px = rwGetElementFontSizePx(st);
    let is_fixed = false;
    let fixed_r: f64 = 0.0;
    let is_auto = !has_opt;
    let has_element_scoped = !has_opt;
    let has_property_scoped = !has_opt;
    let explicit_prop_scoped = false;
    let has_index_scoped = !has_opt;
    let dashed_name: []const u8 = "";
    let ua_name: []const u8 = "";

    if (has_opt) {
        const opt_sub: ([]const u8)? = if (rwHasVarOrEnvCall(opt_raw)) rwSubstituteStr(st, opt_raw, depth + 1) else opt_raw;
        if (opt_sub == null) return null;
        const opt_s = rwTrim(opt_sub.?);
        if (opt_s.len == 0) return null;
        if (opt_s.len > 6 && rwEqlIgnoreCase(opt_s[0..5], "fixed") && rwIsWs(opt_s[5])) {
            is_fixed = true;
            const num_s = rwTrim(opt_s[5..]);
            if (num_s.len == 0) return null;
            const parsed_opt: f64? = std.fmt.parseFloat(f64, num_s) catch null;
            if (pv := parsed_opt) {
                fixed_r = pv;
            } else if (mv := rwEvalCssMathFull(st.alloc, num_s, fs_px, 0.0, 1.0)) {
                fixed_r = mv.val;
            } else {
                return null;
            }
            if (std.math.isNan(fixed_r) || std.math.isInf(fixed_r)) return null;
        } else {
            let ti: usize = 0;
            let seen_any = false;
            while (ti < opt_s.len) {
                while (ti < opt_s.len && rwIsWs(opt_s[ti])) : (ti += 1) {}
                if (ti >= opt_s.len) break;
                const ts = ti;
                while (ti < opt_s.len && !rwIsWs(opt_s[ti])) : (ti += 1) {}
                const tok = opt_s[ts..ti];
                seen_any = true;
                if (rwEqlIgnoreCase(tok, "auto")) {
                    is_auto = true;
                    has_element_scoped = true;
                    has_property_scoped = true;
                    has_index_scoped = true;
                } else if (rwEqlIgnoreCase(tok, "element-scoped")) {
                    has_element_scoped = true;
                } else if (rwEqlIgnoreCase(tok, "property-scoped")) {
                    has_property_scoped = true;
                    explicit_prop_scoped = true;
                } else if (rwEqlIgnoreCase(tok, "property-index-scoped")) {
                    has_property_scoped = true;
                    has_index_scoped = true;
                } else if (tok.len >= 2 && tok[0] == '-' && tok[1] == '-') {
                    dashed_name = tok;
                } else if (tok.len >= 3 && rwEqlIgnoreCase(tok[0..3], "ua-")) {
                    ua_name = tok;
                } else {
                    return null;
                }
            }
            if (!seen_any) return null;
        }
    }

    const min_sub: ([]const u8)? = if (rwHasVarOrEnvCall(min_raw)) rwSubstituteStr(st, min_raw, depth + 1) else min_raw;
    const max_sub: ([]const u8)? = if (rwHasVarOrEnvCall(max_raw)) rwSubstituteStr(st, max_raw, depth + 1) else max_raw;
    if (min_sub == null || max_sub == null) return null;
    const min_s = rwTrim(min_sub.?);
    const max_s = rwTrim(max_sub.?);
    if (min_s.len == 0 || max_s.len == 0) return null;

    let rel_ch_loaded = false;
    let rel_ch: RwRelRgbCh? = null;
    let min_mv_opt = rwEvalCssMathFull(st.alloc, min_s, fs_px, 0.0, 1.0);
    if (min_mv_opt == null && rwIndexOfIgnoreCase(full_val, "from ") != null) {
        if (!rel_ch_loaded) {
            rel_ch_loaded = true;
            rel_ch = rwExtractEnclosingRelRgbCh(st, full_val, random_idx, depth);
        }
        if (rc := rel_ch) {
            min_mv_opt = rwEvalCssMathFull(st.alloc, rwSubstRelRgbIdents(st.alloc, min_s, rc), fs_px, 0.0, 1.0);
        }
    }
    const min_mv = min_mv_opt ?? return null;

    let max_mv_opt = rwEvalCssMathFull(st.alloc, max_s, fs_px, 0.0, 1.0);
    if (max_mv_opt == null && rwIndexOfIgnoreCase(full_val, "from ") != null) {
        if (!rel_ch_loaded) {
            rel_ch_loaded = true;
            rel_ch = rwExtractEnclosingRelRgbCh(st, full_val, random_idx, depth);
        }
        if (rc := rel_ch) {
            max_mv_opt = rwEvalCssMathFull(st.alloc, rwSubstRelRgbIdents(st.alloc, max_s, rc), fs_px, 0.0, 1.0);
        }
    }
    const max_mv = max_mv_opt ?? return null;

    let step_v: f64 = 0.0;
    let step_unit: RwCssMathUnit = .none;
    let step_has_pct = false;
    if (has_step) {
        const step_sub: ([]const u8)? = if (rwHasVarOrEnvCall(step_raw)) rwSubstituteStr(st, step_raw, depth + 1) else step_raw;
        if (step_sub == null) return null;
        const step_s = rwTrim(step_sub.?);
        if (step_s.len == 0) return null;
        let step_mv_opt = rwEvalCssMathFull(st.alloc, step_s, fs_px, 0.0, 1.0);
        if (step_mv_opt == null && rwIndexOfIgnoreCase(full_val, "from ") != null) {
            if (!rel_ch_loaded) {
                rel_ch_loaded = true;
                rel_ch = rwExtractEnclosingRelRgbCh(st, full_val, random_idx, depth);
            }
            if (rc := rel_ch) {
                step_mv_opt = rwEvalCssMathFull(st.alloc, rwSubstRelRgbIdents(st.alloc, step_s, rc), fs_px, 0.0, 1.0);
            }
        }
        const step_mv = step_mv_opt ?? return null;
        step_v = step_mv.val;
        step_unit = step_mv.unit;
        step_has_pct = step_mv.has_pct || step_mv.unit == .pct;
    }

    if (std.math.isNan(min_mv.val) || std.math.isNan(max_mv.val) || (has_step && std.math.isNan(step_v))) {
        return "calc(NaN)";
    }
    if (std.math.isInf(min_mv.val)) {
        return if (min_mv.val > 0.0) "calc(infinity)" else "calc(-infinity)";
    }
    if (std.math.isInf(max_mv.val)) {
        return "calc(NaN)";
    }

    let r: f64 = fixed_r;
    if (!is_fixed) {
        let h: u64 = 0xcbf29ce484222325;
        h = rwFnv1aBytes(h, "random");
        if (dashed_name.len > 0) {
            h = rwFnv1aBytes(h, "--");
            h = rwFnv1aBytes(h, dashed_name);
        }
        if (has_element_scoped) {
            const nid = rwGetIntProp(st.ctx, st.element, "_nid", 0);
            h = rwFnv1aBytes(h, "el:");
            h = rwFnv1aU64(h, @as(u64, @bitCast(@as(i64, nid))));
            if (st.random_in_func_typed) {
                h = rwFnv1aBytes(h, "inv:");
                h = rwFnv1aU64(h, st.random_invoc_id);
            }
        }
        let eff_ua: []const u8 = "";
        if (ua_name.len > 0) {
            eff_ua = ua_name;
        } else if (has_index_scoped || (is_auto && !explicit_prop_scoped)) {
            const idx_1 = st.cur_random_idx + 1;
            st.cur_random_idx += 1;
            eff_ua = unsafe { std.fmt.allocPrint(st.alloc, "ua-{s}-{d}", .{ rwNormalizeRandomPropName(st.cur_prop_name), idx_1 }) } catch "";
        } else if (has_property_scoped || (!has_element_scoped && dashed_name.len == 0)) {
            eff_ua = unsafe { std.fmt.allocPrint(st.alloc, "ua-{s}", .{ rwNormalizeRandomPropName(st.cur_prop_name) }) } catch "";
        }
        if (eff_ua.len > 0) {
            h = rwFnv1aBytes(h, "ua:");
            h = rwFnv1aBytes(h, eff_ua);
        }
        // SplitMix64 finalizer so 1-byte suffix differences (e.g. "ua-prop-1" vs
        // "ua-prop-2") avalanche across all 64 bits instead of differing by ~1e-7.
        h ^= h >> 30;
        h *%= ((0xbf58476d as u64) << 32) | (0x1ce4e5b9 as u64);
        h ^= h >> 27;
        h *%= ((0x94d049bb as u64) << 32) | (0x133111eb as u64);
        h ^= h >> 31;
        r = @as(f64, @floatFromInt(h >> 11)) / 9007199254740992.0;
    }

    const has_unresolvable_pct = (min_mv.has_pct || max_mv.has_pct || min_mv.unit == .pct || max_mv.unit == .pct || step_has_pct) &&
        !rwIsPctResolvableRandomProp(st.cur_prop_name) &&
        !rwIsRadialGradColorStopArg(full_val, random_idx);
    if (has_unresolvable_pct) {
        let r_ser = r;
        if (r_ser < 0.0) r_ser = 0.0;
        if (r_ser > 1.0) r_ser = 1.0;
        const r_fmt = rwFormatRandomNumber(st.alloc, r_ser, .none) ?? return null;
        const min_fmt = rwFormatRandomNumber(st.alloc, min_mv.val, min_mv.unit) ?? return null;
        const max_fmt = rwFormatRandomNumber(st.alloc, max_mv.val, max_mv.unit) ?? return null;
        if (has_step) {
            const step_fmt = rwFormatRandomNumber(st.alloc, step_v, step_unit) ?? return null;
            return unsafe { std.fmt.allocPrint(st.alloc, "random(fixed {s}, {s}, {s}, {s})", .{ r_fmt, min_fmt, max_fmt, step_fmt }) } catch null;
        }
        return unsafe { std.fmt.allocPrint(st.alloc, "random(fixed {s}, {s}, {s})", .{ r_fmt, min_fmt, max_fmt }) } catch null;
    }

    const eff_min = min_mv.val;
    const eff_max = if (max_mv.val < eff_min) eff_min else max_mv.val;
    let res_val: f64 = eff_min;
    if (has_step && step_v > 0.0) {
        if (std.math.isInf(step_v)) {
            res_val = eff_min;
        } else {
            const raw_steps = @floor((eff_max - eff_min) / step_v);
            const step_count = if (raw_steps < 0.0) 0.0 else raw_steps;
            if (r >= 1.0) {
                res_val = eff_min + step_count * step_v;
            } else {
                res_val = eff_min + @floor(r * (step_count + 1.0)) * step_v;
            }
        }
    } else {
        res_val = eff_min + r * (eff_max - eff_min);
    }

    const res_unit = if (min_mv.unit != .none) min_mv.unit else max_mv.unit;
    if (res_unit == .none && rwEqlIgnoreCase(st.cur_prop_name, "math-depth")) {
        res_val = @round(res_val);
    }
    return rwFormatRandomNumber(st.alloc, res_val, res_unit);
}

const AttrNumUnit = struct {
    num: []const u8,
    unit: []const u8,
};

fn rwIsAttrNumericStr(s: []const u8): bool {
    const t = rwTrim(s);
    if (t.len == 0) return false;
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    let has_digits = false;
    while (i < t.len && rwIsDigit(t[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < t.len && t[i] == '.') {
        i += 1;
        while (i < t.len && rwIsDigit(t[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return false;
    if (i < t.len && (t[i] == 'e' || t[i] == 'E')) {
        i += 1;
        if (i < t.len && (t[i] == '+' || t[i] == '-')) i += 1;
        let has_exp = false;
        while (i < t.len && rwIsDigit(t[i])) : (i += 1) {
            has_exp = true;
        }
        if (!has_exp) return false;
    }
    return i == t.len;
}

fn rwIsAttrIntegerStr(s: []const u8): bool {
    const t = rwTrim(s);
    if (t.len == 0) return false;
    let i: usize = 0;
    if (t[i] == '+' || t[i] == '-') i += 1;
    let has_digits = false;
    while (i < t.len && rwIsDigit(t[i])) : (i += 1) {
        has_digits = true;
    }
    return has_digits && i == t.len;
}

fn rwParseAttrNumAndUnit(s: []const u8): AttrNumUnit? {
    if (s.len == 0) return null;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digits = false;
    while (i < s.len && rwIsDigit(s[i])) : (i += 1) {
        has_digits = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && rwIsDigit(s[i])) : (i += 1) {
            has_digits = true;
        }
    }
    if (!has_digits) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        const saved = i;
        i += 1;
        if (i < s.len && (s[i] == '+' || s[i] == '-')) i += 1;
        let has_exp = false;
        while (i < s.len && rwIsDigit(s[i])) : (i += 1) {
            has_exp = true;
        }
        if (!has_exp) i = saved;
    }
    const num_part = s[0..i];
    const unit_part = s[i..];
    if (unit_part.len == 0) return null;
    for (c of unit_part) {
        if (!rwIsAlpha(c) && c != '%') return null;
    }
    return AttrNumUnit{ num: num_part, unit: unit_part };
}

fn rwIsAttrUnitType(t: []const u8): bool {
    const units: [49][]const u8 = [
        "em", "ex", "ch", "cap", "ic", "rem", "lh", "rlh", "rcap", "rch", "rex", "ric",
        "px", "cm", "mm", "q", "in", "pt", "pc", "vw", "vh", "vi", "vb", "vmin", "vmax",
        "svw", "svh", "svi", "svb", "svmin", "svmax", "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax", "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
    ];
    for (u of units) {
        if (std.mem.eql(u8, t, u)) return true;
    }
    const extra: [10][]const u8 = [
        "%", "deg", "rad", "grad", "turn", "s", "ms", "hz", "khz", "dpi",
    ];
    for (u of extra) {
        if (std.mem.eql(u8, t, u)) return true;
    }
    return std.mem.eql(u8, t, "dpcm") || std.mem.eql(u8, t, "dppx");
}

fn rwIsValidAttrIdent(s: []const u8): bool {
    const t = rwTrim(s);
    if (t.len == 0) return false;
    if (t.len >= 2 && t[0] == '-' && t[1] == '-') return false;
    if (rwIsDigit(t[0])) return false;
    if (t[0] == '-') {
        if (t.len == 1) return false;
        if (rwIsDigit(t[1])) return false;
    }
    for (c of t) {
        if (!rwIsIdentChar(c) && c < 0x80) return false;
    }
    if (rwEqlIgnoreCase(t, "initial") || rwEqlIgnoreCase(t, "inherit") || rwEqlIgnoreCase(t, "unset") ||
        rwEqlIgnoreCase(t, "revert") || rwEqlIgnoreCase(t, "revert-layer") || rwEqlIgnoreCase(t, "revert-rule") ||
        rwEqlIgnoreCase(t, "default")) {
        return false;
    }
    return true;
}

fn rwHasBalancedSyntax(s: []const u8): bool {
    let p_depth: i32 = 0;
    let b_depth: i32 = 0;
    let c_depth: i32 = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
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
        } else if (ch == '(') {
            p_depth += 1;
        } else if (ch == ')') {
            if (p_depth == 0) return false;
            p_depth -= 1;
        } else if (ch == '[') {
            b_depth += 1;
        } else if (ch == ']') {
            if (b_depth == 0) return false;
            b_depth -= 1;
        } else if (ch == '{') {
            c_depth += 1;
        } else if (ch == '}') {
            if (c_depth == 0) return false;
            c_depth -= 1;
        }
    }
    return in_q == 0 && p_depth == 0 && b_depth == 0 && c_depth == 0;
}

fn rwIsQuotedCssStringList(s: []const u8): bool {
    const t = rwTrim(s);
    if (t.len < 2) return false;
    let i: usize = 0;
    let count: usize = 0;
    while (i < t.len) {
        while (i < t.len && rwIsWs(t[i])) : (i += 1) {}
        if (i >= t.len) break;
        const q = t[i];
        if (q != '"' && q != '\'') return false;
        i += 1;
        let closed = false;
        while (i < t.len) : (i += 1) {
            if (t[i] == '\\' && i + 1 < t.len) {
                i += 1;
                continue;
            }
            if (t[i] == q) {
                closed = true;
                i += 1;
                break;
            }
        }
        if (!closed) return false;
        count += 1;
    }
    return count > 0;
}

fn rwIsAttrLengthUnit(u: []const u8): bool {
    const units: [49][]const u8 = [
        "em", "ex", "ch", "cap", "ic", "rem", "lh", "rlh", "rcap", "rch", "rex", "ric",
        "px", "cm", "mm", "q", "in", "pt", "pc", "vw", "vh", "vi", "vb", "vmin", "vmax",
        "svw", "svh", "svi", "svb", "svmin", "svmax", "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax",
        "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax", "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax",
    ];
    for (lu of units) {
        if (std.mem.eql(u8, u, lu)) return true;
    }
    return false;
}

fn rwIsAttrAngleUnit(u: []const u8): bool {
    return std.mem.eql(u8, u, "deg") || std.mem.eql(u8, u, "rad") || std.mem.eql(u8, u, "grad") || std.mem.eql(u8, u, "turn");
}

fn rwIsAttrTimeUnit(u: []const u8): bool {
    return std.mem.eql(u8, u, "s") || std.mem.eql(u8, u, "ms");
}

fn rwIsAttrMathFn(s: []const u8): bool {
    const t = rwTrim(s);
    if (t.len < 6 || t[t.len - 1] != ')') return false;
    return rwStartsWithIgnoreCase(t, "calc(") || rwStartsWithIgnoreCase(t, "min(") ||
        rwStartsWithIgnoreCase(t, "max(") || rwStartsWithIgnoreCase(t, "clamp(") ||
        rwStartsWithIgnoreCase(t, "abs(") || rwStartsWithIgnoreCase(t, "sign(") ||
        rwStartsWithIgnoreCase(t, "round(") || rwStartsWithIgnoreCase(t, "mod(") ||
        rwStartsWithIgnoreCase(t, "rem(") || rwStartsWithIgnoreCase(t, "sin(") ||
        rwStartsWithIgnoreCase(t, "cos(") || rwStartsWithIgnoreCase(t, "tan(") ||
        rwStartsWithIgnoreCase(t, "pow(") || rwStartsWithIgnoreCase(t, "sqrt(") ||
        rwStartsWithIgnoreCase(t, "hypot(") || rwStartsWithIgnoreCase(t, "log(") ||
        rwStartsWithIgnoreCase(t, "exp(");
}

fn rwHexDigitVal(ch: u8): u8 {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return 0xFF;
}

fn rwFormatFixed4Trim(alloc: std.mem.Allocator, v: f64): ([]const u8)? {
    const raw = unsafe { std.fmt.allocPrint(alloc, "{d:.4}", .{v}) } catch return null;
    if (std.mem.indexOfScalar(u8, raw, '.') != null) {
        let end = raw.len;
        while (end > 0 && raw[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && raw[end - 1] == '.') end -= 1;
        return raw[0..end];
    }
    return raw;
}

fn rwNormalizeAttrHexAlphaColor(alloc: std.mem.Allocator, s: []const u8): ([]const u8)? {
    const t = rwTrim(s);
    if (t.len != 5 && t.len != 9) return null;
    if (t[0] != '#') return null;
    let r: u8 = 0;
    let g: u8 = 0;
    let b: u8 = 0;
    let a: u8 = 255;
    if (t.len == 5) {
        const d0 = rwHexDigitVal(t[1]);
        const d1 = rwHexDigitVal(t[2]);
        const d2 = rwHexDigitVal(t[3]);
        const d3 = rwHexDigitVal(t[4]);
        if (d0 == 0xFF || d1 == 0xFF || d2 == 0xFF || d3 == 0xFF) return null;
        r = (d0 << 4) | d0;
        g = (d1 << 4) | d1;
        b = (d2 << 4) | d2;
        a = (d3 << 4) | d3;
    } else {
        const d0 = rwHexDigitVal(t[1]);
        const d1 = rwHexDigitVal(t[2]);
        const d2 = rwHexDigitVal(t[3]);
        const d3 = rwHexDigitVal(t[4]);
        const d4 = rwHexDigitVal(t[5]);
        const d5 = rwHexDigitVal(t[6]);
        const d6 = rwHexDigitVal(t[7]);
        const d7 = rwHexDigitVal(t[8]);
        if (d0 == 0xFF || d1 == 0xFF || d2 == 0xFF || d3 == 0xFF || d4 == 0xFF || d5 == 0xFF || d6 == 0xFF || d7 == 0xFF) return null;
        r = (d0 << 4) | d1;
        g = (d2 << 4) | d3;
        b = (d4 << 4) | d5;
        a = (d6 << 4) | d7;
    }
    if (a == 255) {
        return unsafe { std.fmt.allocPrint(alloc, "rgb({d}, {d}, {d})", .{ r, g, b }) } catch null;
    }
    if (a == 0) {
        return unsafe { std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, 0)", .{ r, g, b }) } catch null;
    }
    const a_f = @as(f64, @floatFromInt(a)) / 255.0;
    if (a_str := rwFormatFixed4Trim(alloc, a_f)) {
        return unsafe { std.fmt.allocPrint(alloc, "rgba({d}, {d}, {d}, {s})", .{ r, g, b, a_str }) } catch null;
    }
    return null;
}

fn rwMatchSingleAttrType(st: *VarResolverState, raw_branch: []const u8, sub_val: []const u8, out_tainted: *bool): ([]const u8)? {
    let br = rwTrim(raw_branch);
    if (br.len == 0) return null;
    const is_list = br[br.len - 1] == '+' || br[br.len - 1] == '#';
    if (is_list) {
        if (br.len < 2 || rwIsWs(br[br.len - 2])) return null;
        br = br[0 .. br.len - 1];
    }

    if (std.mem.eql(u8, br, "*")) {
        if (sub_val.len > 0) {
            out_tainted.* = true;
            return sub_val;
        }
        return null;
    }
    if (std.mem.eql(u8, br, "<url>")) {
        return null;
    }
    if (std.mem.eql(u8, br, "<string>")) {
        if (is_list) {
            if (rwIsQuotedCssStringList(sub_val)) {
                out_tainted.* = true;
                return sub_val;
            }
            return null;
        }
        if (rwIsQuotedCssString(sub_val)) {
            out_tainted.* = true;
            return sub_val;
        }
        return null;
    }
    if (std.mem.eql(u8, br, "<custom-ident>") || std.mem.eql(u8, br, "<ident>")) {
        if (rwIsValidAttrIdent(sub_val)) {
            out_tainted.* = true;
            return sub_val;
        }
        return null;
    }
    if (std.mem.eql(u8, br, "<integer>")) {
        if (rwIsAttrIntegerStr(sub_val)) {
            out_tainted.* = true;
            return sub_val;
        }
        if (rwIsAttrMathFn(sub_val)) {
            if (mres := rwEvalCssMathFull(st.alloc, sub_val, 16.0, 1.0, 1.0)) {
                if (mres.unit == .none && !mres.has_px && !mres.has_pct) {
                    out_tainted.* = true;
                    return sub_val;
                }
            }
        }
        return null;
    }
    if (std.mem.eql(u8, br, "<number>")) {
        if (rwIsAttrNumericStr(sub_val)) {
            out_tainted.* = true;
            return sub_val;
        }
        if (rwIsAttrMathFn(sub_val)) {
            if (mres := rwEvalCssMathFull(st.alloc, sub_val, 16.0, 1.0, 1.0)) {
                if (mres.unit == .none && !mres.has_px && !mres.has_pct) {
                    out_tainted.* = true;
                    return sub_val;
                }
            }
        }
        return null;
    }
    if (std.mem.eql(u8, br, "<length>") || std.mem.eql(u8, br, "<percentage>") || std.mem.eql(u8, br, "<length-percentage>") ||
        std.mem.eql(u8, br, "<angle>") || std.mem.eql(u8, br, "<time>")) {
        if (sub_val.len == 0) return null;
        if (rwIsAttrMathFn(sub_val)) {
            if (mres := rwEvalCssMathFull(st.alloc, sub_val, 16.0, 1.0, 1.0)) {
                const ok_m = if (std.mem.eql(u8, br, "<length>"))
                    (mres.unit == .px && !mres.has_pct)
                else if (std.mem.eql(u8, br, "<percentage>"))
                    (mres.unit == .pct && !mres.has_px)
                else if (std.mem.eql(u8, br, "<length-percentage>"))
                    (mres.unit == .px || mres.unit == .pct)
                else if (std.mem.eql(u8, br, "<angle>"))
                    (mres.unit == .deg)
                else
                    (mres.unit == .sec);
                if (ok_m) {
                    out_tainted.* = true;
                    return sub_val;
                }
            }
            return null;
        }
        if (nu := rwParseAttrNumAndUnit(sub_val)) {
            const unit_low = rwToLowerAlloc(st.alloc, nu.unit);
            const ok = if (std.mem.eql(u8, br, "<length>"))
                rwIsAttrLengthUnit(unit_low)
            else if (std.mem.eql(u8, br, "<percentage>"))
                std.mem.eql(u8, unit_low, "%")
            else if (std.mem.eql(u8, br, "<length-percentage>"))
                (rwIsAttrLengthUnit(unit_low) || std.mem.eql(u8, unit_low, "%"))
            else if (std.mem.eql(u8, br, "<angle>"))
                rwIsAttrAngleUnit(unit_low)
            else
                rwIsAttrTimeUnit(unit_low);
            if (!ok) return null;
            out_tainted.* = true;
            if (fv := std.fmt.parseFloat(f64, nu.num) catch null) {
                if (std.math.isFinite(fv)) {
                    return unsafe { std.fmt.allocPrint(st.alloc, "{d}{s}", .{ fv, unit_low }) } catch null;
                }
            }
            return unsafe { std.fmt.allocPrint(st.alloc, "{s}{s}", .{ nu.num, unit_low }) } catch null;
        }
        if ((std.mem.eql(u8, sub_val, "0") || std.mem.eql(u8, sub_val, "+0") || std.mem.eql(u8, sub_val, "-0")) &&
            (std.mem.eql(u8, br, "<length>") || std.mem.eql(u8, br, "<length-percentage>"))) {
            out_tainted.* = true;
            return "0px";
        }
        return null;
    }
    if (std.mem.eql(u8, br, "<color>")) {
        if (sub_val.len > 0 && !rwIsAttrNumericStr(sub_val) && rwParseAttrNumAndUnit(sub_val) == null && rwCssSupports2(st.ctx, st.global_obj, "color", sub_val)) {
            out_tainted.* = true;
            if (norm_hex := rwNormalizeAttrHexAlphaColor(st.alloc, sub_val)) {
                return norm_hex;
            }
            return sub_val;
        }
        return null;
    }
    if (std.mem.eql(u8, br, "<image>")) {
        if (sub_val.len > 0 && rwCssSupports2(st.ctx, st.global_obj, "background-image", sub_val)) {
            out_tainted.* = true;
            return sub_val;
        }
        return null;
    }
    if (std.mem.eql(u8, br, "<resolution>") || std.mem.eql(u8, br, "<transform-function>") || std.mem.eql(u8, br, "<transform-list>")) {
        if (sub_val.len > 0) {
            out_tainted.* = true;
            return sub_val;
        }
        return null;
    }
    // Literal CSS keyword in type(...) (e.g. type(italic), type(invalid | blue), type(<number> | lighter | bold))
    if (br[0] != '<' && rwIsValidAttrIdent(br)) {
        if (rwEqlIgnoreCase(sub_val, br)) {
            out_tainted.* = true;
            return sub_val;
        }
        return null;
    }
    return null;
}

fn rwIsQuotedCssString(s: []const u8): bool {
    const t = rwTrim(s);
    if (t.len < 2) return false;
    const q = t[0];
    if (q != '"' && q != '\'') return false;
    if (t[t.len - 1] != q) return false;
    let i: usize = 1;
    while (i + 1 < t.len) : (i += 1) {
        if (t[i] == '\\') {
            i += 1;
            continue;
        }
        if (t[i] == q) return false;
    }
    return true;
}

fn rwQuoteEscapeAttrStr(alloc: std.mem.Allocator, s: []const u8): ([]const u8)? {
    let out = OwnedBytes.init(alloc);
    out.appendByte('"') catch return null;
    for (ch of s) {
        if (ch == '"' || ch == '\\') {
            out.appendByte('\\') catch return null;
        }
        out.appendByte(ch) catch return null;
    }
    out.appendByte('"') catch return null;
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

fn rwEvalAttrFallback(st: *VarResolverState, has_fallback: bool, fallback: []const u8, depth: i32, out_tainted: *bool): ([]const u8)? {
    if (!has_fallback) return null;
    const cur_cycled = st.visiting_stack.items.len > 0 && st.cycled_custom.contains(st.visiting_stack.items[st.visiting_stack.items.len - 1]);
    if (cur_cycled) return null;
    if (rwHasVarOrEnvCall(fallback)) {
        return rwSubstituteStrTainted(st, fallback, depth + 1, out_tainted);
    }
    return fallback;
}

fn rwEvalAttrFn(st: *VarResolverState, inside: []const u8, depth: i32, out_tainted: *bool): ([]const u8)? {
    let p_depth: i32 = 0;
    let in_q: u8 = 0;
    let comma_idx: usize? = null;
    let k: usize = 0;
    while (k < inside.len) : (k += 1) {
        const ch = inside[k];
        if (in_q != 0) {
            if (ch == '\\' && k + 1 < inside.len) {
                k += 1;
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
        } else if (ch == ',' && p_depth == 0) {
            comma_idx = k;
            break;
        }
    }

    let main_part = rwTrim(if (c := comma_idx) inside[0..c] else inside);
    const has_fallback = comma_idx != null;
    const fallback = if (c := comma_idx) rwStripLeadingWsAndComments(inside[c + 1 ..]) else "";

    if (main_part.len == 0) return null;
    if (rwHasVarOrEnvCall(main_part)) {
        const sub_main_opt = rwSubstituteStr(st, main_part, depth + 1);
        if (sub_main_opt == null) return null;
        const sm = rwTrim(sub_main_opt.?);
        if (sm.len == 0) return null;
        // Comma introduced by var() expansion in attr() argument head is invalid
        let mq: u8 = 0;
        let md: i32 = 0;
        let mi: usize = 0;
        while (mi < sm.len) : (mi += 1) {
            const mc = sm[mi];
            if (mq != 0) {
                if (mc == '\\' && mi + 1 < sm.len) { mi += 1; continue; }
                if (mc == mq) mq = 0;
            } else if (mc == '"' || mc == '\'') {
                mq = mc;
            } else if (mc == '(') {
                md += 1;
            } else if (mc == ')') {
                if (md > 0) md -= 1;
            } else if (mc == ',' && md == 0) {
                return null;
            }
        }
        main_part = sm;
    }
    let ti: usize = 0;
    while (ti < main_part.len && !rwIsWs(main_part[ti])) : (ti += 1) {}
    const attr_name = main_part[0..ti];
    if (attr_name.len == 0) return null;
    for (ac of attr_name) {
        if (!rwIsIdentChar(ac) && ac != '|' && ac != '*' && ac < 0x80) return null;
    }

    const rest_raw = rwTrim(main_part[ti..]);
    const type_part = rwToLowerAlloc(st.alloc, rest_raw);
    const is_bare = type_part.len == 0;

    const attr_low = rwToLowerAlloc(st.alloc, attr_name);
    const attr_visit_key = unsafe { std.fmt.allocPrint(st.alloc, "attr:{s}", .{attr_low}) } catch return null;

    if (is_bare) {
        // Bare attr() only cycles if attr_visit_key is already on the stack without an intervening prop: boundary
        let si = st.visiting_stack.items.len;
        while (si > 0) {
            si -= 1;
            const item = st.visiting_stack.items[si];
            if (rwStartsWith(item, "prop:")) break;
            if (std.mem.eql(u8, item, attr_visit_key)) {
                let ci = si;
                while (ci < st.visiting_stack.items.len) : (ci += 1) {
                    st.cycled_custom.put(st.visiting_stack.items[ci], 1) catch {};
                }
                return null;
            }
        }
        let attr_val: ([]const u8)? = null;
        if (rwIsValidObj(st.element)) {
            attr_val = rwGetAttribute(st.ctx, st.alloc, st.element, attr_name);
        }
        if (av := attr_val) {
            out_tainted.* = true;
            return rwQuoteEscapeAttrStr(st.alloc, av);
        }
        if (has_fallback) {
            return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
        }
        out_tainted.* = true;
        return "\"\"";
    }

    // Typed attr() participates in full cycle detection across prop: and attr:
    if (st.visiting_set.contains(attr_visit_key)) {
        let idx: usize? = null;
        let si: usize = 0;
        while (si < st.visiting_stack.items.len) : (si += 1) {
            if (std.mem.eql(u8, st.visiting_stack.items[si], attr_visit_key)) {
                idx = si;
                break;
            }
        }
        if (start_i := idx) {
            let ci = start_i;
            while (ci < st.visiting_stack.items.len) : (ci += 1) {
                st.cycled_custom.put(st.visiting_stack.items[ci], 1) catch {};
            }
        }
        return null;
    }
    if (st.cycled_custom.contains(attr_visit_key)) {
        return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
    }

    if (rwIndexOf(type_part, "url") != null) {
        return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
    }

    let attr_val: ([]const u8)? = null;
    if (rwIsValidObj(st.element)) {
        attr_val = rwGetAttribute(st.ctx, st.alloc, st.element, attr_name);
    }
    if (attr_val == null) {
        return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
    }

    let sub_val = rwTrim(attr_val.?);
    if (std.mem.eql(u8, type_part, "raw-string")) {
        out_tainted.* = true;
        return rwQuoteEscapeAttrStr(st.alloc, attr_val.?);
    }
    if (std.mem.eql(u8, type_part, "string")) {
        out_tainted.* = true;
        if (rwIsQuotedCssString(sub_val)) return sub_val;
        return rwQuoteEscapeAttrStr(st.alloc, attr_val.?);
    }
    if (std.mem.eql(u8, type_part, "number")) {
        if (sub_val.len > 0 && rwIsAttrNumericStr(sub_val)) {
            out_tainted.* = true;
            return sub_val;
        }
        return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
    }
    if (rwIsAttrUnitType(type_part)) {
        if (sub_val.len > 0 && rwIsAttrNumericStr(sub_val)) {
            const suffix = if (std.mem.eql(u8, type_part, "q")) "Q" else type_part;
            out_tainted.* = true;
            return unsafe { std.fmt.allocPrint(st.alloc, "{s}{s}", .{ sub_val, suffix }) } catch null;
        }
        return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
    }
    if (!rwHasBalancedSyntax(sub_val)) {
        return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
    }
    if (rwHasVarOrEnvCall(sub_val)) {
        st.visiting_stack.push(attr_visit_key) catch return null;
        st.visiting_set.put(attr_visit_key, 1) catch return null;
        let sub_tainted = false;
        const sub_res_opt = rwSubstituteStrTainted(st, sub_val, depth + 1, &sub_tainted);
        * = st.visiting_stack.pop();
        * = st.visiting_set.remove(attr_visit_key);
        if (sub_tainted) out_tainted.* = true;
        if (sub_res_opt == null) {
            if (st.visiting_stack.items.len > 0 && st.cycled_custom.contains(st.visiting_stack.items[st.visiting_stack.items.len - 1])) {
                return null;
            }
            return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
        }
        sub_val = rwTrim(sub_res_opt.?);
    }

    if (rwStartsWith(type_part, "type(") && type_part[type_part.len - 1] == ')') {
        const inner_t = rwTrim(type_part[5 .. type_part.len - 1]);
        if (inner_t.len == 0) return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
        let chk_s: usize = 0;
        let chk_i: usize = 0;
        while (chk_i <= inner_t.len) : (chk_i += 1) {
            if (chk_i == inner_t.len || inner_t[chk_i] == '|') {
                if (rwTrim(inner_t[chk_s..chk_i]).len == 0) return null;
                chk_s = chk_i + 1;
            }
        }
        let b_start: usize = 0;
        let bi: usize = 0;
        while (bi <= inner_t.len) : (bi += 1) {
            if (bi == inner_t.len || inner_t[bi] == '|') {
                const br = rwTrim(inner_t[b_start..bi]);
                if (br.len > 0) {
                    if (matched := rwMatchSingleAttrType(st, br, sub_val, out_tainted)) {
                        return matched;
                    }
                }
                b_start = bi + 1;
            }
        }
        return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
    }
    return rwEvalAttrFallback(st, has_fallback, fallback, depth, out_tainted);
}

fn rwIsUrlOrImageSetFunc(s: []const u8): bool {
    const fns: [5][]const u8 = ["url(", "src(", "image-set(", "-webkit-image-set(", "image("];
    for (f of fns) {
        let i: usize = 0;
        while (i + f.len <= s.len) : (i += 1) {
            if (rwEqlIgnoreCase(s[i .. i + f.len], f)) {
                if (i == 0 || !rwIsIdentChar(s[i - 1])) return true;
            }
        }
    }
    return false;
}

fn rwIsInsideUrlOrImageSetContext(val: []const u8, pos: usize): bool {
    let i: usize = 0;
    let in_q: u8 = 0;
    let fn_stack: [32]bool = undefined;
    let sp: usize = 0;
    while (i < pos && i < val.len) : (i += 1) {
        const ch = val[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < val.len) {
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
        if (ch == '(') {
            let is_url_fn = false;
            const fns: [5][]const u8 = ["url", "src", "image-set", "-webkit-image-set", "image"];
            for (fn_nm of fns) {
                if (i >= fn_nm.len && rwEqlIgnoreCase(val[i - fn_nm.len .. i], fn_nm)) {
                    const before = i - fn_nm.len;
                    if (before == 0 || !rwIsIdentChar(val[before - 1])) {
                        is_url_fn = true;
                        break;
                    }
                }
            }
            if (sp < 32) {
                fn_stack[sp] = is_url_fn;
                sp += 1;
            }
        } else if (ch == ')') {
            if (sp > 0) sp -= 1;
        }
    }
    let k: usize = 0;
    while (k < sp) : (k += 1) {
        if (fn_stack[k]) return true;
    }
    return false;
}

struct RwStyleDim {
    kind: u8, // 1=number, 2=length(px), 3=pct, 4=angle(deg), 5=time(ms), 6=res(dpi)
    val: f64,
}

fn rwTrimLeft(s: []const u8): []const u8 {
    let i: usize = 0;
    while (i < s.len && rwIsWs(s[i])) : (i += 1) {}
    return s[i..];
}

fn rwIsValidCustomPropName(s: []const u8): bool {
    if (!rwStartsWith(s, "--") || s.len <= 2) return false;
    for (c of s) {
        if (!rwIsIdentChar(c) && c < 0x80) return false;
    }
    return true;
}

fn rwHasTopLevelBang(s: []const u8): bool {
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
        if (ch == '(' || ch == '[' || ch == '{') { d += 1; continue; }
        if (ch == ')' || ch == ']' || ch == '}') { if (d > 0) d -= 1; continue; }
        if (d == 0 && ch == '!') return true;
    }
    return false;
}

fn rwGetElementFontSizePx(st: *VarResolverState): f64 {
    if (fs_s := rwMapGetStr(st.ctx, st.alloc, st.computed_map, "font-size")) {
        const t = rwTrim(fs_s);
        if (nu := rwParseAttrNumAndUnit(t)) {
            if (rwEqlIgnoreCase(nu.unit, "px")) {
                if (fv := std.fmt.parseFloat(f64, nu.num) catch null) {
                    if (std.math.isFinite(fv) && fv > 0.0) return fv;
                }
            }
        }
    }
    return 16.0;
}

fn rwResolveStyleCustomPropVal(st: *VarResolverState, name: []const u8, depth: i32): ([]const u8)? {
    let v_opt = rwResolveCustomProp(st, name, depth);
    if (st.track_visited) {
        st.visited_custom_for_prop.push(VisitedCustomProp{ name: name, val: v_opt ?? "" }) catch {};
    }
    if (st.attr_tainted_custom.contains(name)) {
        // caller also checks attr_tainted_custom
    }
    if (v := v_opt) {
        const tv = rwTrim(v);
        if (rwEqlIgnoreCase(tv, "initial")) {
            return rwResolveRegisteredInitialValue(st, name);
        }
        if (rwEqlIgnoreCase(tv, "inherit")) {
            const inh_snap = rwGetPropStr(st.ctx, st.computed_map, "_inheritedSnap");
            defer JS_FreeValue(st.ctx, inh_snap);
            if (rwIsValidObj(inh_snap) && rwMapHas(st.ctx, inh_snap, name)) {
                return rwMapGetStr(st.ctx, st.alloc, inh_snap, name);
            }
            return rwResolveRegisteredInitialValue(st, name);
        }
        if (rwEqlIgnoreCase(tv, "unset")) {
            let reg_inh = true;
            const reg = rwGetRegisteredProp(st.ctx, st.global_obj, name);
            defer JS_FreeValue(st.ctx, reg);
            if (rwIsValidObj(reg)) {
                const inh_v = rwGetPropStr(st.ctx, reg, "inherits");
                if (inh_v.tag == JS_TAG_BOOL && JS_ToBool(st.ctx, inh_v) == 0) {
                    reg_inh = false;
                }
                JS_FreeValue(st.ctx, inh_v);
            }
            if (!reg_inh) {
                return rwResolveRegisteredInitialValue(st, name);
            }
            const inh_snap = rwGetPropStr(st.ctx, st.computed_map, "_inheritedSnap");
            defer JS_FreeValue(st.ctx, inh_snap);
            if (rwIsValidObj(inh_snap) && rwMapHas(st.ctx, inh_snap, name)) {
                return rwMapGetStr(st.ctx, st.alloc, inh_snap, name);
            }
            return rwResolveRegisteredInitialValue(st, name);
        }
        return v;
    }
    return rwResolveRegisteredInitialValue(st, name);
}

fn rwParseStyleRangeDim(st: *VarResolverState, s_raw: []const u8, fs_px: f64): RwStyleDim? {
    const s = rwTrim(s_raw);
    if (s.len == 0) return null;
    if (rwHasTopLevelBang(s)) return null;
    if (rwIsCssWideKeyword(s)) return null;
    if (rwIsAttrMathFn(s)) {
        if (mres := rwEvalCssMathFull(st.alloc, s, fs_px, 1.0, 1.0)) {
            if (mres.unit == .none && !mres.has_px && !mres.has_pct) {
                return RwStyleDim{ kind: 1, val: mres.val };
            }
            if (mres.unit == .px && !mres.has_pct) {
                return RwStyleDim{ kind: 2, val: mres.val };
            }
            if (mres.unit == .pct && !mres.has_px) {
                return RwStyleDim{ kind: 3, val: mres.val };
            }
            if (mres.unit == .deg) {
                return RwStyleDim{ kind: 4, val: mres.val };
            }
            if (mres.unit == .sec) {
                return RwStyleDim{ kind: 5, val: mres.val * 1000.0 };
            }
        }
        return null;
    }
    if (nu := rwParseAttrNumAndUnit(s)) {
        if (fv := std.fmt.parseFloat(f64, nu.num) catch null) {
            if (!std.math.isFinite(fv)) return null;
            const u = rwToLowerAlloc(st.alloc, nu.unit);
            if (std.mem.eql(u8, u, "px")) return RwStyleDim{ kind: 2, val: fv };
            if (std.mem.eql(u8, u, "em")) return RwStyleDim{ kind: 2, val: fv * fs_px };
            if (std.mem.eql(u8, u, "rem")) return RwStyleDim{ kind: 2, val: fv * 16.0 };
            if (std.mem.eql(u8, u, "cm")) return RwStyleDim{ kind: 2, val: fv * (96.0 / 2.54) };
            if (std.mem.eql(u8, u, "mm")) return RwStyleDim{ kind: 2, val: fv * (96.0 / 25.4) };
            if (std.mem.eql(u8, u, "in")) return RwStyleDim{ kind: 2, val: fv * 96.0 };
            if (std.mem.eql(u8, u, "pt")) return RwStyleDim{ kind: 2, val: fv * (96.0 / 72.0) };
            if (std.mem.eql(u8, u, "pc")) return RwStyleDim{ kind: 2, val: fv * 16.0 };
            if (std.mem.eql(u8, u, "q")) return RwStyleDim{ kind: 2, val: fv * (96.0 / 101.6) };
            if (std.mem.eql(u8, u, "%")) return RwStyleDim{ kind: 3, val: fv };
            if (std.mem.eql(u8, u, "deg")) return RwStyleDim{ kind: 4, val: fv };
            if (std.mem.eql(u8, u, "rad")) return RwStyleDim{ kind: 4, val: fv * (180.0 / std.math.pi) };
            if (std.mem.eql(u8, u, "grad")) return RwStyleDim{ kind: 4, val: fv * 0.9 };
            if (std.mem.eql(u8, u, "turn")) return RwStyleDim{ kind: 4, val: fv * 360.0 };
            if (std.mem.eql(u8, u, "ms")) return RwStyleDim{ kind: 5, val: fv };
            if (std.mem.eql(u8, u, "s")) return RwStyleDim{ kind: 5, val: fv * 1000.0 };
            if (std.mem.eql(u8, u, "dpi")) return RwStyleDim{ kind: 6, val: fv };
            if (std.mem.eql(u8, u, "dpcm")) return RwStyleDim{ kind: 6, val: fv * 2.54 };
            if (std.mem.eql(u8, u, "dppx") || std.mem.eql(u8, u, "x")) return RwStyleDim{ kind: 6, val: fv * 96.0 };
            return null;
        }
    }
    if (rwIsAttrNumericStr(s)) {
        if (fv := std.fmt.parseFloat(f64, s) catch null) {
            if (std.math.isFinite(fv)) {
                return RwStyleDim{ kind: 1, val: fv };
            }
        }
    }
    return null;
}

fn rwCompareStyleDims(a: RwStyleDim, b: RwStyleDim, op_kind: u8): bool {
    const compat = (a.kind == b.kind) ||
        (a.kind == 1 && a.val == 0.0 && b.kind == 2) ||
        (b.kind == 1 && b.val == 0.0 && a.kind == 2);
    if (!compat) return false;
    const eps: f64 = 1.0e-6;
    if (op_kind == 2) return a.val >= b.val - eps;
    if (op_kind == 3) return a.val <= b.val + eps;
    if (op_kind == 4) return a.val > b.val + eps;
    if (op_kind == 5) return a.val < b.val - eps;
    if (op_kind == 6) return @abs(a.val - b.val) <= eps;
    return false;
}

fn rwResolveRangeOperand(st: *VarResolverState, raw_op: []const u8, depth: i32, out_tainted: *bool, fs_px: f64): RwStyleDim? {
    const op = rwTrim(raw_op);
    if (op.len == 0 || rwHasTopLevelBang(op)) return null;
    if (rwIsValidCustomPropName(op)) {
        const pv = rwResolveStyleCustomPropVal(st, op, depth + 1);
        if (st.attr_tainted_custom.contains(op)) out_tainted.* = true;
        if (s := pv) {
            return rwParseStyleRangeDim(st, s, fs_px);
        }
        return null;
    }
    if (rwHasVarOrEnvCall(op)) {
        let sub_tainted = false;
        const sub_opt = rwSubstituteStrTainted(st, op, depth + 1, &sub_tainted);
        if (sub_tainted) out_tainted.* = true;
        if (s := sub_opt) {
            return rwParseStyleRangeDim(st, s, fs_px);
        }
        return null;
    }
    return rwParseStyleRangeDim(st, op, fs_px);
}

fn rwCompareRegCustomVals(st: *VarResolverState, reg: JSValue, lhs_val: []const u8, rhs_val: []const u8, fs_px: f64): bool {
    const syn_raw = rwGetStrProp(st.ctx, st.alloc, reg, "syntax") ?? "*";
    const syn = rwTrim(syn_raw);
    if (std.mem.eql(u8, syn, "*")) {
        return std.mem.eql(u8, rwTrim(lhs_val), rwTrim(rhs_val));
    }
    if (rwEqlIgnoreCase(syn, "<number>") || rwEqlIgnoreCase(syn, "<integer>") ||
        rwEqlIgnoreCase(syn, "<length>") || rwEqlIgnoreCase(syn, "<percentage>") ||
        rwEqlIgnoreCase(syn, "<length-percentage>") || rwEqlIgnoreCase(syn, "<angle>") ||
        rwEqlIgnoreCase(syn, "<time>") || rwEqlIgnoreCase(syn, "<resolution>")) {
        const ld_opt = rwParseStyleRangeDim(st, lhs_val, fs_px);
        const rd_opt = rwParseStyleRangeDim(st, rhs_val, fs_px);
        if (ld_opt != null && rd_opt != null) {
            const ld = ld_opt.?;
            const rd = rd_opt.?;
            if (ld.kind != rd.kind) {
                const zero_len_ok = (rwEqlIgnoreCase(syn, "<length>") || rwEqlIgnoreCase(syn, "<length-percentage>")) &&
                    ((ld.kind == 1 && ld.val == 0.0 && rd.kind == 2) || (rd.kind == 1 && rd.val == 0.0 && ld.kind == 2));
                if (!zero_len_ok) return false;
            }
            return @abs(ld.val - rd.val) <= 1.0e-6;
        }
        return false;
    }
    if (rwEqlIgnoreCase(syn, "<color>")) {
        const lc = canonicalizeRegisteredPropValImpl(st.ctx, st.global_obj, st.alloc, syn, lhs_val, fs_px, st.element, null, st.computed_map, st.element);
        const rc = canonicalizeRegisteredPropValImpl(st.ctx, st.global_obj, st.alloc, syn, rhs_val, fs_px, st.element, null, st.computed_map, st.element);
        return rwEqlIgnoreCase(rwTrim(lc), rwTrim(rc));
    }
    return std.mem.eql(u8, rwTrim(lhs_val), rwTrim(rhs_val));
}

fn rwEvalStyleFeature(st: *VarResolverState, feat_raw: []const u8, depth: i32, out_tainted: *bool): bool {
    const feat = rwTrim(feat_raw);
    if (feat.len == 0) return false;

    // Scan for top-level ':' or up to 2 range operators (>=, <=, >, <, =)
    let colon_idx: usize? = null;
    let op_idxs: [3]usize = [0, 0, 0];
    let op_lens: [3]usize = [0, 0, 0];
    let op_kinds: [3]u8 = [0, 0, 0]; // 2='>=', 3='<=', 4='>', 5='<', 6='='
    let op_cnt: usize = 0;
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
        if (p_depth == 0) {
            if (ch == ':') {
                colon_idx = i;
                break;
            } else if (i + 1 < feat.len && ch == '>' && feat[i + 1] == '=') {
                if (op_cnt >= 2) return false;
                op_idxs[op_cnt] = i;
                op_lens[op_cnt] = 2;
                op_kinds[op_cnt] = 2;
                op_cnt += 1;
                i += 1;
            } else if (i + 1 < feat.len && ch == '<' && feat[i + 1] == '=') {
                if (op_cnt >= 2) return false;
                op_idxs[op_cnt] = i;
                op_lens[op_cnt] = 2;
                op_kinds[op_cnt] = 3;
                op_cnt += 1;
                i += 1;
            } else if (ch == '>') {
                if (op_cnt >= 2) return false;
                op_idxs[op_cnt] = i;
                op_lens[op_cnt] = 1;
                op_kinds[op_cnt] = 4;
                op_cnt += 1;
            } else if (ch == '<') {
                if (op_cnt >= 2) return false;
                op_idxs[op_cnt] = i;
                op_lens[op_cnt] = 1;
                op_kinds[op_cnt] = 5;
                op_cnt += 1;
            } else if (ch == '=') {
                if (op_cnt >= 2) return false;
                op_idxs[op_cnt] = i;
                op_lens[op_cnt] = 1;
                op_kinds[op_cnt] = 6;
                op_cnt += 1;
            }
        }
    }

    if (colon_idx == null && op_cnt == 0) {
        if (!rwIsValidCustomPropName(feat)) return false;
        const prop_val = rwResolveStyleCustomPropVal(st, feat, depth + 1);
        if (st.attr_tainted_custom.contains(feat)) {
            out_tainted.* = true;
        }
        return prop_val != null && rwTrim(prop_val.?).len > 0;
    }

    const fs_px = rwGetElementFontSizePx(st);

    if (ci := colon_idx) {
        const lhs = rwTrim(feat[0..ci]);
        const rhs_raw = rwTrim(feat[ci + 1 ..]);
        if (!rwIsValidCustomPropName(lhs)) return false;
        if (rwEqlIgnoreCase(rhs_raw, "revert") || rwEqlIgnoreCase(rhs_raw, "revert-layer")) {
            return false;
        }

        const lhs_val_opt = rwResolveStyleCustomPropVal(st, lhs, depth + 1);
        if (st.attr_tainted_custom.contains(lhs)) {
            out_tainted.* = true;
        }
        const reg = rwGetRegisteredProp(st.ctx, st.global_obj, lhs);
        defer JS_FreeValue(st.ctx, reg);
        const is_reg = rwIsValidObj(reg);

        const is_initial = rwEqlIgnoreCase(rhs_raw, "initial");
        const is_inherit = rwEqlIgnoreCase(rhs_raw, "inherit");
        const is_unset = rwEqlIgnoreCase(rhs_raw, "unset");
        if (is_initial || is_inherit || is_unset) {
            let reg_inh = true;
            if (is_reg) {
                const inh_v = rwGetPropStr(st.ctx, reg, "inherits");
                if (inh_v.tag == JS_TAG_BOOL && JS_ToBool(st.ctx, inh_v) == 0) {
                    reg_inh = false;
                }
                JS_FreeValue(st.ctx, inh_v);
            }
            const treat_as_initial = is_initial || (is_unset && !reg_inh);
            if (treat_as_initial) {
                if (st.func_frames.items.len > 0) {
                    let skip_f = false;
                    let max_f: usize = st.func_frames.items.len - 1;
                    if (lim := st.func_frame_limit) {
                        if (lim < 0) { skip_f = true; } else {
                            const ul = @as(usize, @intCast(lim));
                            if (ul < max_f) max_f = ul;
                        }
                    }
                    let fi: i64 = if (skip_f) -1 else @as(i64, max_f);
                    while (fi >= 0) : (fi -= 1) {
                        const f_idx = @as(usize, @intCast(fi));
                        if (ep := st.func_frames.items[f_idx].locals.get(lhs)) {
                            let target_init: ([]const u8)? = null;
                            if (ep.has_param_initial && !ep.param_initial_invalid) {
                                target_init = ep.param_initial_val;
                            }
                            if (tv := target_init) {
                                if (lv := lhs_val_opt) {
                                    if (is_reg) return rwCompareRegCustomVals(st, reg, lv, tv, fs_px);
                                    return std.mem.eql(u8, rwTrim(lv), rwTrim(tv));
                                }
                                return false;
                            }
                            return lhs_val_opt == null;
                        }
                    }
                }
                if (is_reg) {
                    const iv_v = rwGetPropStr(st.ctx, reg, "initialValue");
                    defer JS_FreeValue(st.ctx, iv_v);
                    if (!rwIsNullOrUndef(iv_v)) {
                        const iv_s = rwTrim(rwToStringOrEmpty(st.ctx, st.alloc, iv_v));
                        if (lv := lhs_val_opt) {
                            return rwCompareRegCustomVals(st, reg, lv, iv_s, fs_px);
                        }
                        return false;
                    }
                }
                return lhs_val_opt == null;
            } else {
                if (st.func_frames.items.len > 0) {
                    let skip_f = false;
                    let max_f: usize = st.func_frames.items.len - 1;
                    if (lim := st.func_frame_limit) {
                        if (lim < 0) { skip_f = true; } else {
                            const ul = @as(usize, @intCast(lim));
                            if (ul < max_f) max_f = ul;
                        }
                    }
                    let fi: i64 = if (skip_f) -1 else @as(i64, max_f);
                    while (fi >= 0) : (fi -= 1) {
                        const f_idx = @as(usize, @intCast(fi));
                        if (st.func_frames.items[f_idx].locals.get(lhs) != null) {
                            const prev_lim = st.func_frame_limit;
                            st.func_frame_limit = @as(i64, @intCast(f_idx)) - 1;
                            const inh_opt = rwResolveCustomProp(st, lhs, depth + 1);
                            st.func_frame_limit = prev_lim;
                            if (tv := inh_opt) {
                                if (lv := lhs_val_opt) {
                                    if (is_reg) return rwCompareRegCustomVals(st, reg, lv, tv, fs_px);
                                    return std.mem.eql(u8, rwTrim(lv), rwTrim(tv));
                                }
                                return false;
                            }
                            return lhs_val_opt == null;
                        }
                    }
                }
                const inh_snap = rwGetPropStr(st.ctx, st.computed_map, "_inheritedSnap");
                defer JS_FreeValue(st.ctx, inh_snap);
                let target_opt: ([]const u8)? = null;
                if (rwIsValidObj(inh_snap) && rwMapHas(st.ctx, inh_snap, lhs)) {
                    target_opt = rwMapGetStr(st.ctx, st.alloc, inh_snap, lhs);
                } else if (is_reg) {
                    target_opt = rwResolveRegisteredInitialValue(st, lhs);
                }
                if (tv := target_opt) {
                    if (lv := lhs_val_opt) {
                        if (is_reg) return rwCompareRegCustomVals(st, reg, lv, tv, fs_px);
                        return std.mem.eql(u8, rwTrim(lv), rwTrim(tv));
                    }
                    return false;
                }
                return lhs_val_opt == null;
            }
        }

        let rhs_tainted = false;
        const rhs_val_opt: ([]const u8)? = if (rwHasVarOrEnvCall(rhs_raw))
            rwSubstituteStrTainted(st, rhs_raw, depth + 1, &rhs_tainted)
        else
            rhs_raw;
        if (rhs_tainted) {
            out_tainted.* = true;
        }
        if (lhs_val_opt == null || rhs_val_opt == null) return false;
        const lhs_val = rwTrim(lhs_val_opt.?);
        const rhs_val = rwTrim(rhs_val_opt.?);
        if (local_type_opt := rwLookupLocalTypeSyntax(st, lhs)) {
            if (local_type_opt.len > 0 && !std.mem.eql(u8, local_type_opt, "*")) {
                if (c_lhs := rwValidateFuncTypeValue(st, local_type_opt, lhs_val)) {
                    if (c_rhs := rwValidateFuncTypeValue(st, local_type_opt, rhs_val)) {
                        return std.mem.eql(u8, rwTrim(c_lhs), rwTrim(c_rhs));
                    }
                }
                return false;
            }
            return std.mem.eql(u8, lhs_val, rhs_val);
        }
        if (is_reg) {
            return rwCompareRegCustomVals(st, reg, lhs_val, rhs_val, fs_px);
        }
        return std.mem.eql(u8, lhs_val, rhs_val);
    }

    // Range syntax: 1 operator (A op B) or 2 operators (A op1 B op2 C)
    if (op_cnt == 1) {
        const a_str = feat[0..op_idxs[0]];
        const b_str = feat[op_idxs[0] + op_lens[0] ..];
        const da_opt = rwResolveRangeOperand(st, a_str, depth, out_tainted, fs_px);
        const db_opt = rwResolveRangeOperand(st, b_str, depth, out_tainted, fs_px);
        if (da_opt == null || db_opt == null) return false;
        return rwCompareStyleDims(da_opt.?, db_opt.?, op_kinds[0]);
    }
    if (op_cnt == 2) {
        const k1 = op_kinds[0];
        const k2 = op_kinds[1];
        const both_lt = (k1 == 3 || k1 == 5) && (k2 == 3 || k2 == 5);
        const both_gt = (k1 == 2 || k1 == 4) && (k2 == 2 || k2 == 4);
        if (!both_lt && !both_gt) return false;
        const a_str = feat[0..op_idxs[0]];
        const b_str = feat[op_idxs[0] + op_lens[0] .. op_idxs[1]];
        const c_str = feat[op_idxs[1] + op_lens[1] ..];
        const da_opt = rwResolveRangeOperand(st, a_str, depth, out_tainted, fs_px);
        const db_opt = rwResolveRangeOperand(st, b_str, depth, out_tainted, fs_px);
        const dc_opt = rwResolveRangeOperand(st, c_str, depth, out_tainted, fs_px);
        if (da_opt == null || db_opt == null || dc_opt == null) return false;
        return rwCompareStyleDims(da_opt.?, db_opt.?, k1) && rwCompareStyleDims(db_opt.?, dc_opt.?, k2);
    }
    return false;
}

fn rwSplitStyleQueryByKw(alloc: std.mem.Allocator, q: []const u8, kw: []const u8): ManagedVec<[]const u8> {
    let parts = ManagedVec<[]const u8>.init(alloc);
    let d: i32 = 0;
    let in_q: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < q.len) : (i += 1) {
        const ch = q[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < q.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') { d += 1; continue; }
        if (ch == ')') { if (d > 0) d -= 1; continue; }
        if (d == 0 && i + kw.len <= q.len && rwEqlIgnoreCase(q[i .. i + kw.len], kw)) {
            const left_ok = i > 0 && (rwIsWs(q[i - 1]) || q[i - 1] == ')');
            const right_ok = i + kw.len < q.len && (rwIsWs(q[i + kw.len]) || q[i + kw.len] == '(');
            if (left_ok && right_ok) {
                parts.push(rwTrim(q[start..i])) catch {};
                i += kw.len;
                start = i;
                if (i > 0) i -= 1;
            }
        }
    }
    if (parts.items.len > 0) {
        parts.push(rwTrim(q[start..])) catch {};
    }
    return parts;
}

fn rwStripOuterParens(q_raw: []const u8): []const u8 {
    let q = rwTrim(q_raw);
    while (q.len >= 2 && q[0] == '(' && q[q.len - 1] == ')') {
        let d: i32 = 0;
        let in_q: u8 = 0;
        let wraps_all = true;
        let i: usize = 0;
        while (i < q.len) : (i += 1) {
            const ch = q[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < q.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
                continue;
            }
            if (ch == '"' || ch == '\'') { in_q = ch; continue; }
            if (ch == '(') d += 1 else if (ch == ')') d -= 1;
            if (d == 0 && i + 1 < q.len) { wraps_all = false; break; }
        }
        if (!wraps_all) break;
        q = rwTrim(q[1 .. q.len - 1]);
    }
    return q;
}

fn rwEvalStyleQuery(st: *VarResolverState, q_raw: []const u8, depth: i32, out_tainted: *bool): bool {
    const q = rwStripOuterParens(q_raw);
    if (q.len == 0) return false;
    const or_parts = rwSplitStyleQueryByKw(st.alloc, q, "or");
    const and_parts = rwSplitStyleQueryByKw(st.alloc, q, "and");
    if (or_parts.items.len > 1 && and_parts.items.len > 1) return false;
    if (or_parts.items.len > 1) {
        for (op of or_parts.items) {
            if (op.len == 0 || rwStartsWithIgnoreCase(op, "not ") || rwStartsWithIgnoreCase(op, "not(")) return false;
        }
        let any_ok = false;
        for (op of or_parts.items) {
            if (rwEvalStyleQuery(st, op, depth, out_tainted)) any_ok = true;
        }
        return any_ok;
    }
    if (and_parts.items.len > 1) {
        for (ap of and_parts.items) {
            if (ap.len == 0 || rwStartsWithIgnoreCase(ap, "not ") || rwStartsWithIgnoreCase(ap, "not(")) return false;
        }
        let all_ok = true;
        for (ap of and_parts.items) {
            if (!rwEvalStyleQuery(st, ap, depth, out_tainted)) all_ok = false;
        }
        return all_ok;
    }
    if (rwStartsWithIgnoreCase(q, "not ") || rwStartsWithIgnoreCase(q, "not(")) {
        return !rwEvalStyleQuery(st, rwTrim(q[3..]), depth, out_tainted);
    }
    return rwEvalStyleFeature(st, q, depth, out_tainted);
}

fn rwIsValidIfAtom(atom_raw: []const u8): bool {
    const a = rwTrim(atom_raw);
    if (a.len == 0) return false;
    if (a[0] == '(' && a[a.len - 1] == ')') return true;
    if (rwStartsWithIgnoreCase(a, "style(") && a[a.len - 1] == ')') return true;
    if (rwStartsWithIgnoreCase(a, "media(") && a[a.len - 1] == ')') return true;
    if (rwStartsWithIgnoreCase(a, "supports(") && a[a.len - 1] == ')') return true;
    return false;
}

fn rwEvalMediaRangeLeaf(query: []const u8, vw: f64, vh: f64): bool? {
    const q = rwStripOuterParens(query);
    if (q.len == 0) return null;
    let op_idx: usize? = null;
    let op_len: usize = 0;
    let op_kind: u8 = 0; // 1:<, 2:<=, 3:>, 4:>=, 5:=
    let i: usize = 0;
    while (i < q.len) : (i += 1) {
        if (q[i] == '<') {
            op_idx = i;
            if (i + 1 < q.len && q[i + 1] == '=') { op_len = 2; op_kind = 2; } else { op_len = 1; op_kind = 1; }
            break;
        }
        if (q[i] == '>') {
            op_idx = i;
            if (i + 1 < q.len && q[i + 1] == '=') { op_len = 2; op_kind = 4; } else { op_len = 1; op_kind = 3; }
            break;
        }
        if (q[i] == '=') {
            op_idx = i;
            op_len = 1;
            op_kind = 5;
            break;
        }
    }
    const oi = op_idx ?? return null;
    const lhs = rwTrim(q[0..oi]);
    const rhs = rwTrim(q[oi + op_len ..]);
    let actual: f64 = 0.0;
    if (rwEqlIgnoreCase(lhs, "width")) {
        actual = vw;
    } else if (rwEqlIgnoreCase(lhs, "height")) {
        actual = vh;
    } else {
        return null;
    }
    const target = rwParsePxCssValue(rhs) ?? return null;
    const eps: f64 = 0.001;
    if (op_kind == 1) return actual < target - eps;
    if (op_kind == 2) return actual <= target + eps;
    if (op_kind == 3) return actual > target + eps;
    if (op_kind == 4) return actual + eps >= target;
    return @abs(actual - target) <= eps;
}

fn rwEvalMediaConditionForEl(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, element: JSValue, raw_q: []const u8, depth: i32): bool {
    if (depth > 32) return false;
    const q = rwStripOuterParens(raw_q);
    if (q.len == 0) return false;
    const or_parts = rwSplitStyleQueryByKw(alloc, q, "or");
    if (or_parts.items.len > 1) {
        for (op of or_parts.items) {
            if (rwEvalMediaConditionForEl(ctx, global_obj, alloc, element, op, depth + 1)) return true;
        }
        return false;
    }
    const and_parts = rwSplitStyleQueryByKw(alloc, q, "and");
    if (and_parts.items.len > 1) {
        for (ap of and_parts.items) {
            if (!rwEvalMediaConditionForEl(ctx, global_obj, alloc, element, ap, depth + 1)) return false;
        }
        return true;
    }
    if (rwStartsWithIgnoreCase(q, "not ") || rwStartsWithIgnoreCase(q, "not(")) {
        return !rwEvalMediaConditionForEl(ctx, global_obj, alloc, element, rwTrim(q[3..]), depth + 1);
    }
    const dims = rwGetElementViewDims(ctx, global_obj, element);
    if (r := rwEvalMediaRangeLeaf(q, dims.vw, dims.vh)) return r;
    let mq = q;
    if (q[0] != '(' && !rwStartsWithIgnoreCase(q, "not ") &&
        !rwStartsWithIgnoreCase(q, "all") && !rwStartsWithIgnoreCase(q, "screen") &&
        !rwStartsWithIgnoreCase(q, "print")) {
        mq = unsafe { std.fmt.allocPrint(alloc, "({s})", .{q}) } catch q;
    }
    return rwEvaluateMediaQueryForEl(ctx, global_obj, alloc, element, mq);
}

fn rwEvalIfCondition(st: *VarResolverState, cond_raw: []const u8, depth: i32, out_tainted: *bool): bool {
    let cond = rwTrim(cond_raw);
    if (cond.len == 0) return false;
    if (rwStartsWithIgnoreCase(cond, "var(") || rwStartsWithIgnoreCase(cond, "attr(") || rwStartsWithIgnoreCase(cond, "if(")) {
        let sub_tainted = false;
        const sub_opt = rwSubstituteStrTainted(st, cond, depth + 1, &sub_tainted);
        if (sub_tainted) out_tainted.* = true;
        if (sub_opt == null) return false;
        cond = rwTrim(sub_opt.?);
        if (cond.len == 0) return false;
    }
    cond = rwStripOuterParens(cond);
    if (cond.len == 0) return false;
    if (rwEqlIgnoreCase(cond, "else")) return true;

    const or_parts = rwSplitStyleQueryByKw(st.alloc, cond, "or");
    const and_parts = rwSplitStyleQueryByKw(st.alloc, cond, "and");
    if (or_parts.items.len > 1 && and_parts.items.len > 1) return false;
    if (or_parts.items.len > 1) {
        for (op of or_parts.items) {
            if (!rwIsValidIfAtom(op)) return false;
        }
        let any_ok = false;
        for (op of or_parts.items) {
            if (rwEvalIfCondition(st, op, depth, out_tainted)) any_ok = true;
        }
        return any_ok;
    }
    if (and_parts.items.len > 1) {
        for (ap of and_parts.items) {
            if (!rwIsValidIfAtom(ap)) return false;
        }
        let all_ok = true;
        for (ap of and_parts.items) {
            if (!rwEvalIfCondition(st, ap, depth, out_tainted)) all_ok = false;
        }
        return all_ok;
    }
    if (rwStartsWithIgnoreCase(cond, "not ") || rwStartsWithIgnoreCase(cond, "not(")) {
        const rest = rwTrim(cond[3..]);
        if (!rwIsValidIfAtom(rest)) return false;
        return !rwEvalIfCondition(st, rest, depth, out_tainted);
    }
    if (rwStartsWithIgnoreCase(cond, "style(") && cond[cond.len - 1] == ')') {
        return rwEvalStyleQuery(st, cond[6 .. cond.len - 1], depth, out_tainted);
    }
    if (rwStartsWithIgnoreCase(cond, "media(") && cond[cond.len - 1] == ')') {
        const inner_m = rwTrim(cond[6 .. cond.len - 1]);
        if (inner_m.len == 0) return false;
        return rwEvalMediaConditionForEl(st.ctx, st.global_obj, st.alloc, st.element, inner_m, depth + 1);
    }
    if (rwStartsWithIgnoreCase(cond, "supports(") && cond[cond.len - 1] == ')') {
        const inner_s = rwTrim(cond[9 .. cond.len - 1]);
        if (inner_s.len == 0) return false;
        let sq = inner_s;
        if (inner_s[0] != '(' && !rwStartsWithIgnoreCase(inner_s, "not ") &&
            !rwStartsWithIgnoreCase(inner_s, "selector(")) {
            if (rwIndexOf(inner_s, ":") != null) {
                sq = unsafe { std.fmt.allocPrint(st.alloc, "({s})", .{inner_s}) } catch inner_s;
            } else {
                return false;
            }
        }
        return rwEvaluateSupportsCondition(st.ctx, st.global_obj, sq);
    }
    return false;
}

fn rwEvalIfFn(st: *VarResolverState, inside: []const u8, depth: i32, out_tainted: *bool): ([]const u8)? {
    if (depth > 32) return null;
    if (rwTrim(inside).len == 0) return null;
    let branches = ManagedVec<[]const u8>.init(st.alloc);
    let b_start: usize = 0;
    let p_depth: i32 = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
    while (i < inside.len) : (i += 1) {
        const ch = inside[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < inside.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; continue; }
        if (ch == '(') { p_depth += 1; continue; }
        if (ch == ')') { if (p_depth > 0) p_depth -= 1; continue; }
        if (ch == ';' && p_depth == 0) {
            branches.push(inside[b_start..i]) catch return null;
            b_start = i + 1;
        }
    }
    if (b_start < inside.len) {
        branches.push(inside[b_start..]) catch return null;
    }

    // Pass 1: Syntax-validate all branches before evaluating
    let non_empty_count: usize = 0;
    for (raw_b of branches.items) {
        if (rwTrim(raw_b).len == 0) continue;
        non_empty_count += 1;
        let colon_idx: usize? = null;
        let cp_depth: i32 = 0;
        let c_in_q: u8 = 0;
        let ci: usize = 0;
        while (ci < raw_b.len) : (ci += 1) {
            const cch = raw_b[ci];
            if (c_in_q != 0) {
                if (cch == '\\' && ci + 1 < raw_b.len) { ci += 1; } else if (cch == c_in_q) { c_in_q = 0; }
                continue;
            }
            if (cch == '"' || cch == '\'') { c_in_q = cch; continue; }
            if (cch == '(') { cp_depth += 1; continue; }
            if (cch == ')') { if (cp_depth > 0) cp_depth -= 1; continue; }
            if (cch == ':' && cp_depth == 0) {
                colon_idx = ci;
                break;
            }
        }
        if (colon_idx == null) return null;
        const cond_str = rwTrim(raw_b[0..colon_idx.?]);
        const val_raw = raw_b[colon_idx.? + 1 ..];
        if (cond_str.len == 0 || cond_str[0] == '!') return null;
        if (rwHasTopLevelBang(val_raw)) return null;
    }
    if (non_empty_count == 0) return null;

    // Pass 2: Evaluate branches in order
    for (raw_b of branches.items) {
        if (rwTrim(raw_b).len == 0) continue;
        let colon_idx: usize? = null;
        let cp_depth: i32 = 0;
        let c_in_q: u8 = 0;
        let ci: usize = 0;
        while (ci < raw_b.len) : (ci += 1) {
            const cch = raw_b[ci];
            if (c_in_q != 0) {
                if (cch == '\\' && ci + 1 < raw_b.len) { ci += 1; } else if (cch == c_in_q) { c_in_q = 0; }
                continue;
            }
            if (cch == '"' || cch == '\'') { c_in_q = cch; continue; }
            if (cch == '(') { cp_depth += 1; continue; }
            if (cch == ')') { if (cp_depth > 0) cp_depth -= 1; continue; }
            if (cch == ':' && cp_depth == 0) {
                colon_idx = ci;
                break;
            }
        }
        if (colon_idx == null) return null;
        const cond_str = rwTrim(raw_b[0..colon_idx.?]);
        const val_str = rwTrimLeft(raw_b[colon_idx.? + 1 ..]);
        let cond_tainted = false;
        const matched = rwEvalIfCondition(st, cond_str, depth, &cond_tainted);
        if (cond_tainted) out_tainted.* = true;
        if (matched) {
            let val_tainted = false;
            const res = if (rwHasVarOrEnvCall(val_str))
                rwSubstituteStrTainted(st, val_str, depth + 1, &val_tainted)
            else
                val_str;
            if (val_tainted) out_tainted.* = true;
            return res;
        }
    }
    return null;
}

// =========================================================================
// 7b. CSS @function / --dashed-function() Support (css-mixins-1)
// =========================================================================

fn rwStripTypeWrapper(raw_t: []const u8): []const u8 {
    const t = rwTrim(raw_t);
    if (t.len >= 6 && rwStartsWithIgnoreCase(t, "type(") && t[t.len - 1] == ')') {
        return rwTrim(t[5 .. t.len - 1]);
    }
    return t;
}

fn rwFindMatchingBraceCss(s: []const u8, open_pos: usize): usize? {
    if (open_pos >= s.len || s[open_pos] != '{') return null;
    let d: i32 = 1;
    let i: usize = open_pos + 1;
    let in_q: u8 = 0;
    while (i < s.len && d > 0) : (i += 1) {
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
        } else if (ch == '{') {
            d += 1;
        } else if (ch == '}') {
            d -= 1;
            if (d == 0) return i;
        }
    }
    return null;
}

fn rwSplitTopLevelCommaList(alloc: std.mem.Allocator, s: []const u8): [][]const u8 {
    let parts = ManagedVec<[]const u8>.init(alloc);
    let start: usize = 0;
    let pd: i32 = 0;
    let bd: i32 = 0;
    let cd: i32 = 0;
    let in_q: u8 = 0;
    let i: usize = 0;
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
        } else if (ch == '(') {
            pd += 1;
        } else if (ch == ')') {
            if (pd > 0) pd -= 1;
        } else if (ch == '[') {
            bd += 1;
        } else if (ch == ']') {
            if (bd > 0) bd -= 1;
        } else if (ch == '{') {
            cd += 1;
        } else if (ch == '}') {
            if (cd > 0) cd -= 1;
        } else if (ch == ',' && pd == 0 && bd == 0 && cd == 0) {
            parts.push(s[start..i]) catch {};
            start = i + 1;
        }
    }
    if (start <= s.len) {
        parts.push(s[start..]) catch {};
    }
    return parts.toOwnedSlice() catch &.{};
}

fn rwParseFunctionParams(alloc: std.mem.Allocator, raw_params: []const u8): []const RwCssFuncParam {
    const trimmed = rwTrim(raw_params);
    if (trimmed.len == 0) return [];
    const segs = rwSplitTopLevelCommaList(alloc, trimmed);
    let out = ManagedVec<RwCssFuncParam>.init(alloc);
    for (seg_raw of segs) {
        const seg = rwTrim(seg_raw);
        if (seg.len == 0) continue;
        // Split optional top-level ':' for default value
        let colon_pos: usize? = null;
        let pd: i32 = 0;
        let cd: i32 = 0;
        let in_q: u8 = 0;
        let ci: usize = 0;
        while (ci < seg.len) : (ci += 1) {
            const ch = seg[ci];
            if (in_q != 0) {
                if (ch == '\\' && ci + 1 < seg.len) { ci += 1; } else if (ch == in_q) { in_q = 0; }
                continue;
            }
            if (ch == '"' || ch == '\'') { in_q = ch; }
            else if (ch == '(') { pd += 1; }
            else if (ch == ')') { if (pd > 0) pd -= 1; }
            else if (ch == '{') { cd += 1; }
            else if (ch == '}') { if (cd > 0) cd -= 1; }
            else if (ch == ':' && pd == 0 && cd == 0) { colon_pos = ci; break; }
        }
        const lhs = rwTrim(if (cp := colon_pos) seg[0..cp] else seg);
        const def_opt: ([]const u8)? = if (cp := colon_pos) rwTrim(seg[cp + 1 ..]) else null;
        if (!rwStartsWith(lhs, "--")) continue;
        let ni: usize = 2;
        while (ni < lhs.len && rwIsIdentChar(lhs[ni])) : (ni += 1) {}
        const pname = lhs[0..ni];
        if (pname.len <= 2) continue;
        const type_syn = rwStripTypeWrapper(lhs[ni..]);
        out.push(RwCssFuncParam{
            name: pname,
            type_syntax: type_syn,
            default_val: def_opt,
        }) catch {};
    }
    const empty_params: [0]RwCssFuncParam = [];
    return out.toOwnedSlice() catch [];
}

fn rwEvalAtSupportsCondForFunc(st: *VarResolverState, cond_raw: []const u8): bool {
    const cond = rwTrim(cond_raw);
    if (cond.len == 0) return false;
    const css_obj = rwGetPropStr(st.ctx, st.global_obj, "CSS");
    defer JS_FreeValue(st.ctx, css_obj);
    if (rwIsValidObj(css_obj)) {
        const sup_fn = rwGetPropStr(st.ctx, css_obj, "supports");
        defer JS_FreeValue(st.ctx, sup_fn);
        if (JS_IsFunction(st.ctx, sup_fn)) {
            const j_c = jsNewString(st.ctx, cond);
            defer JS_FreeValue(st.ctx, j_c);
            let args: [1]JSValue = [j_c];
            const r = JS_Call(st.ctx, sup_fn, css_obj, 1, unsafe { @ptrCast(&args[0]) });
            defer JS_FreeValue(st.ctx, r);
            if (jsIsException(r)) {
                rwClearEx(st.ctx);
                return false;
            }
            return JS_ToBool(st.ctx, r) > 0;
        }
    }
    return false;
}

fn rwEvalAtMediaCondForFunc(st: *VarResolverState, cond_raw: []const u8): bool {
    const cond = rwTrim(cond_raw);
    if (cond.len == 0) return true;
    const inner = rwStripOuterParens(cond);
    if (inner.len > 3 && rwStartsWithIgnoreCase(inner, "not") && (rwIsWs(inner[3]) || inner[3] == '(')) {
        return !rwEvalAtMediaCondForFunc(st, rwTrim(inner[3..]));
    }
    if (rwEqlIgnoreCase(inner, "width")) return rwEvalAtMediaCondForFunc(st, "(width > 0px)");
    if (rwEqlIgnoreCase(inner, "height")) return rwEvalAtMediaCondForFunc(st, "(height > 0px)");
    if (rwEqlIgnoreCase(inner, "device-width")) return rwEvalAtMediaCondForFunc(st, "(device-width > 0px)");
    if (rwEqlIgnoreCase(inner, "device-height")) return rwEvalAtMediaCondForFunc(st, "(device-height > 0px)");
    const mm_fn = rwGetPropStr(st.ctx, st.global_obj, "matchMedia");
    defer JS_FreeValue(st.ctx, mm_fn);
    if (JS_IsFunction(st.ctx, mm_fn)) {
        const j_c = jsNewString(st.ctx, cond);
        defer JS_FreeValue(st.ctx, j_c);
        let args: [1]JSValue = [j_c];
        const mql = JS_Call(st.ctx, mm_fn, st.global_obj, 1, unsafe { @ptrCast(&args[0]) });
        defer JS_FreeValue(st.ctx, mql);
        if (jsIsException(mql)) {
            rwClearEx(st.ctx);
            return false;
        }
        return rwGetBoolProp(st.ctx, mql, "matches", false);
    }
    return false;
}

const RwCqEval = enum {
    True,
    False,
    Unknown,
};

fn rwCqIsKwAt(s: []const u8, pos: usize, kw: []const u8): bool {
    if (pos + kw.len > s.len) return false;
    if (!rwEqlIgnoreCase(s[pos .. pos + kw.len], kw)) return false;
    const before_ok = (pos == 0) || rwIsWs(s[pos - 1]) || s[pos - 1] == ')';
    const after_ok = (pos + kw.len == s.len) || rwIsWs(s[pos + kw.len]) || s[pos + kw.len] == '(';
    return before_ok && after_ok;
}

fn rwEvalAtContainerAtom3(st: *VarResolverState, raw_in: []const u8, cw: f64, ch_v: f64, found_c: bool): RwCqEval {
    let s = rwTrim(raw_in);
    if (s.len == 0) return RwCqEval.False;
    if (s.len >= 4 && rwEqlIgnoreCase(s[0..3], "not") && (rwIsWs(s[3]) || s[3] == '(')) {
        const sub = rwEvalAtContainerAtom3(st, rwTrim(s[3..]), cw, ch_v, found_c);
        if (sub == RwCqEval.True) return RwCqEval.False;
        if (sub == RwCqEval.False) return RwCqEval.True;
        return RwCqEval.Unknown;
    }
    const stripped = rwStripOuterParens(s);
    if (stripped.len < s.len) {
        return rwEvalAtContainerOr3(st, stripped, cw, ch_v, found_c);
    }
    if (s.len >= 10 && rwStartsWithIgnoreCase(s, "anchored(") && s[s.len - 1] == ')') {
        return RwCqEval.Unknown;
    }
    if (rwIndexOfIgnoreCase(s, "random(") != null) {
        return RwCqEval.Unknown;
    }
    if (rwIndexOfIgnoreCase(s, "style(") != null) {
        if (s.len >= 7 && rwStartsWithIgnoreCase(s, "style(") && s[s.len - 1] == ')') {
            const inner_s = rwTrim(s[6 .. s.len - 1]);
            if (inner_s.len >= 9 && rwStartsWithIgnoreCase(inner_s, "anchored(")) {
                return RwCqEval.Unknown;
            }
        }
        let dummy_t = false;
        return if (rwEvalIfCondition(st, s, 0, &dummy_t)) RwCqEval.True else RwCqEval.False;
    }
    if (!found_c) return RwCqEval.False;
    // Simple width / height comparisons: width > 50px, min-width: 50px, height >= 50px, width = 100px
    if (c_pos := std.mem.indexOfScalar(u8, s, ':')) {
        const k = rwToLowerAlloc(st.alloc, rwTrim(s[0..c_pos]));
        const v_s = rwTrim(s[c_pos + 1 ..]);
        const v_px = rwEvalCssLengthExpr(st.ctx, st.global_obj, v_s, 16.0, 16.0, null) orelse return RwCqEval.Unknown;
        if (std.mem.eql(u8, k, "width") || std.mem.eql(u8, k, "inline-size")) return if (@abs(cw - v_px) < 0.01) RwCqEval.True else RwCqEval.False;
        if (std.mem.eql(u8, k, "min-width") || std.mem.eql(u8, k, "min-inline-size")) return if (cw >= v_px) RwCqEval.True else RwCqEval.False;
        if (std.mem.eql(u8, k, "max-width") || std.mem.eql(u8, k, "max-inline-size")) return if (cw <= v_px) RwCqEval.True else RwCqEval.False;
        if (std.mem.eql(u8, k, "height") || std.mem.eql(u8, k, "block-size")) return if (@abs(ch_v - v_px) < 0.01) RwCqEval.True else RwCqEval.False;
        if (std.mem.eql(u8, k, "min-height") || std.mem.eql(u8, k, "min-block-size")) return if (ch_v >= v_px) RwCqEval.True else RwCqEval.False;
        if (std.mem.eql(u8, k, "max-height") || std.mem.eql(u8, k, "max-block-size")) return if (ch_v <= v_px) RwCqEval.True else RwCqEval.False;
        return RwCqEval.Unknown;
    }
    // Range operator: width > 50px, width >= 100px, width < 200px, height <= 50px
    let op_pos: usize = 0;
    let op_len: usize = 0;
    let op_k: u8 = 0; // 1:>=, 2:<=, 3:>, 4:<, 5:=
    let oi: usize = 0;
    while (oi < s.len) : (oi += 1) {
        if (oi + 1 < s.len && s[oi] == '>' && s[oi + 1] == '=') { op_pos = oi; op_len = 2; op_k = 1; break; }
        if (oi + 1 < s.len && s[oi] == '<' && s[oi + 1] == '=') { op_pos = oi; op_len = 2; op_k = 2; break; }
        if (s[oi] == '>') { op_pos = oi; op_len = 1; op_k = 3; break; }
        if (s[oi] == '<') { op_pos = oi; op_len = 1; op_k = 4; break; }
        if (s[oi] == '=') { op_pos = oi; op_len = 1; op_k = 5; break; }
    }
    if (op_k != 0) {
        const lhs = rwToLowerAlloc(st.alloc, rwTrim(s[0..op_pos]));
        const rhs = rwTrim(s[op_pos + op_len ..]);
        const v_px = rwEvalCssLengthExpr(st.ctx, st.global_obj, rhs, 16.0, 16.0, null) orelse return RwCqEval.Unknown;
        const dim = if (std.mem.eql(u8, lhs, "width") || std.mem.eql(u8, lhs, "inline-size")) cw
            else if (std.mem.eql(u8, lhs, "height") || std.mem.eql(u8, lhs, "block-size")) ch_v
            else return RwCqEval.Unknown;
        let matched = false;
        if (op_k == 1) matched = dim >= v_px
        else if (op_k == 2) matched = dim <= v_px
        else if (op_k == 3) matched = dim > v_px
        else if (op_k == 4) matched = dim < v_px
        else if (op_k == 5) matched = @abs(dim - v_px) < 0.01;
        return if (matched) RwCqEval.True else RwCqEval.False;
    }
    return RwCqEval.Unknown;
}

fn rwEvalAtContainerAnd3(st: *VarResolverState, s_in: []const u8, cw: f64, ch_v: f64, found_c: bool): RwCqEval {
    const s = rwTrim(s_in);
    if (s.len == 0) return RwCqEval.False;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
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
            depth += 1;
        } else if (ch == ')') {
            if (depth > 0) depth -= 1;
        } else if (depth == 0 && rwCqIsKwAt(s, pos, "and")) {
            const seg = rwTrim(s[seg_start..pos]);
            if (seg.len == 0) return RwCqEval.False;
            const r = rwEvalAtContainerAtom3(st, seg, cw, ch_v, found_c);
            if (r == RwCqEval.False) return RwCqEval.False;
            if (r == RwCqEval.Unknown) saw_unknown = true;
            pos += 3;
            seg_start = pos;
            continue;
        }
    }
    const tail = rwTrim(s[seg_start..]);
    if (tail.len == 0) return RwCqEval.False;
    const tr = rwEvalAtContainerAtom3(st, tail, cw, ch_v, found_c);
    if (tr == RwCqEval.False) return RwCqEval.False;
    if (tr == RwCqEval.Unknown) saw_unknown = true;
    return if (saw_unknown) RwCqEval.Unknown else RwCqEval.True;
}

fn rwEvalAtContainerOr3(st: *VarResolverState, cond_raw: []const u8, cw: f64, ch_v: f64, found_c: bool): RwCqEval {
    const s = rwTrim(cond_raw);
    if (s.len == 0) return RwCqEval.False;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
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
            depth += 1;
        } else if (ch == ')') {
            if (depth > 0) depth -= 1;
        } else if (depth == 0 && (ch == ',' || rwCqIsKwAt(s, pos, "or"))) {
            const seg = rwTrim(s[seg_start..pos]);
            if (seg.len > 0) {
                const r = rwEvalAtContainerAnd3(st, seg, cw, ch_v, found_c);
                if (r == RwCqEval.True) return RwCqEval.True;
                if (r == RwCqEval.Unknown) saw_unknown = true;
            }
            if (ch != ',') pos += 2 else pos += 1;
            seg_start = pos;
            continue;
        }
    }
    const tail = rwTrim(s[seg_start..]);
    if (tail.len > 0) {
        const tr = rwEvalAtContainerAnd3(st, tail, cw, ch_v, found_c);
        if (tr == RwCqEval.True) return RwCqEval.True;
        if (tr == RwCqEval.Unknown) saw_unknown = true;
    }
    return if (saw_unknown) RwCqEval.Unknown else RwCqEval.False;
}

fn rwEvalAtContainerCondForFunc(st: *VarResolverState, cond_raw: []const u8): bool {
    const cond = rwTrim(cond_raw);
    if (cond.len == 0) return false;
    // Find nearest container ancestor with container-type != normal
    let cw: f64 = 0.0;
    let ch_v: f64 = 0.0;
    let found_c = false;
    if (rwIsValidObj(st.element)) {
        let cur = rwGetFlatParent(st.ctx, st.element);
        while (rwIsValidObj(cur) && rwGetIntProp(st.ctx, cur, "nodeType", 0) == 1) {
            const pmap = collectRawComputedMapReadonlyImpl(st.ctx, st.global_obj, st.alloc, cur, "");
            if (rwIsValidObj(pmap)) {
                const ct = rwTrim(rwMapGetStr(st.ctx, st.alloc, pmap, "container-type") ?? "");
                if (ct.len > 0 && !rwEqlIgnoreCase(ct, "normal")) {
                    const ws_s = rwTrim(rwMapGetStr(st.ctx, st.alloc, pmap, "width") ?? "");
                    const hs_s = rwTrim(rwMapGetStr(st.ctx, st.alloc, pmap, "height") ?? "");
                    if (w_px := rwEvalCssLengthExpr(st.ctx, st.global_obj, ws_s, 16.0, 16.0, null)) cw = w_px;
                    if (h_px := rwEvalCssLengthExpr(st.ctx, st.global_obj, hs_s, 16.0, 16.0, null)) ch_v = h_px;
                    JS_FreeValue(st.ctx, pmap);
                    found_c = true;
                    break;
                }
                JS_FreeValue(st.ctx, pmap);
            }
            const nxt = rwGetFlatParent(st.ctx, cur);
            JS_FreeValue(st.ctx, cur);
            cur = nxt;
        }
        JS_FreeValue(st.ctx, cur);
    }
    return rwEvalAtContainerOr3(st, cond, cw, ch_v, found_c) == RwCqEval.True;
}

fn rwCollectFunctionsFromCssText(st: *VarResolverState, raw_css: []const u8, scope_idx: usize) {
    if (rwIndexOfIgnoreCase(raw_css, "@function") == null) return;
    const css = rwStripCssComments(st.alloc, raw_css);
    let i: usize = 0;
    let in_q: u8 = 0;
    while (i < css.len) {
        const ch = css[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < css.len) { i += 2; continue; }
            if (ch == in_q) in_q = 0;
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') { in_q = ch; i += 1; continue; }
        if (ch == '@' && i + 9 < css.len && rwStartsWithIgnoreCase(css[i..], "@function") && (rwIsWs(css[i + 9]) || css[i + 9] == '-')) {
            let p = i + 9;
            while (p < css.len && rwIsWs(css[p])) : (p += 1) {}
            if (p + 2 < css.len && css[p] == '-' && css[p + 1] == '-') {
                const name_s = p;
                p += 2;
                while (p < css.len && rwIsIdentChar(css[p])) : (p += 1) {}
                const fn_name = css[name_s..p];
                if (p < css.len && css[p] == '(') {
                    if (close_p := rwFindMatchingParen(css, p)) {
                        const params_raw = css[p + 1 .. close_p];
                        p = close_p + 1;
                        while (p < css.len && rwIsWs(css[p])) : (p += 1) {}
                        let ret_type: []const u8 = "";
                        if (p + 7 <= css.len && rwStartsWithIgnoreCase(css[p..], "returns") && (p + 7 == css.len || rwIsWs(css[p + 7]))) {
                            p += 7;
                            while (p < css.len && rwIsWs(css[p])) : (p += 1) {}
                            const rt_s = p;
                            while (p < css.len && css[p] != '{') : (p += 1) {}
                            ret_type = rwStripTypeWrapper(css[rt_s..p]);
                        } else {
                            while (p < css.len && css[p] != '{' && css[p] != ';') : (p += 1) {}
                        }
                        if (p < css.len && css[p] == '{') {
                            if (close_b := rwFindMatchingBraceCss(css, p)) {
                                const body = css[p + 1 .. close_b];
                                const params = rwParseFunctionParams(st.alloc, params_raw);
                                st.func_scopes.items[scope_idx].put(fn_name, RwCssFuncDef{
                                    name: fn_name,
                                    params: params,
                                    return_type: ret_type,
                                    body_text: body,
                                    scope_idx: scope_idx,
                                }) catch {};
                                i = close_b + 1;
                                continue;
                            }
                        }
                    }
                }
            }
        } else if (ch == '@' && (rwStartsWithIgnoreCase(css[i..], "@supports") || rwStartsWithIgnoreCase(css[i..], "@media") || rwStartsWithIgnoreCase(css[i..], "@layer"))) {
            const is_sup = rwStartsWithIgnoreCase(css[i..], "@supports");
            const is_med = rwStartsWithIgnoreCase(css[i..], "@media");
            let p = i;
            while (p < css.len && css[p] != '{' && css[p] != ';') : (p += 1) {}
            if (p < css.len && css[p] == '{') {
                if (close_b := rwFindMatchingBraceCss(css, p)) {
                    const hdr = rwTrim(css[i..p]);
                    const inner = css[p + 1 .. close_b];
                    let ok = true;
                    if (is_sup) {
                        ok = rwEvalAtSupportsCondForFunc(st, rwTrim(hdr[9..]));
                    } else if (is_med) {
                        ok = rwEvalAtMediaCondForFunc(st, rwTrim(hdr[6..]));
                    }
                    if (ok) {
                        rwCollectFunctionsFromCssText(st, inner, scope_idx);
                    }
                    i = close_b + 1;
                    continue;
                }
            }
        }
        i += 1;
    }
}

fn rwMakeActiveFuncKey(alloc: std.mem.Allocator, scope_idx: usize, fn_name: []const u8): []const u8 {
    return unsafe { std.fmt.allocPrint(alloc, "{d}:{s}", .{ scope_idx, fn_name }) } catch fn_name;
}

fn rwCurrentFuncScopeIdx(st: *VarResolverState): usize {
    if (st.func_frames.items.len > 0) {
        return st.func_frames.items[st.func_frames.items.len - 1].scope_idx;
    }
    if (st.func_scopes.items.len > 0) {
        return st.func_scopes.items.len - 1;
    }
    return 0;
}

fn rwLookupFunc(st: *VarResolverState, fn_name: []const u8, max_scope_idx: usize): RwCssFuncDef? {
    if (st.func_scopes.items.len == 0) return null;
    const hi = if (max_scope_idx < st.func_scopes.items.len) max_scope_idx else st.func_scopes.items.len - 1;
    let si: i64 = @as(i64, @intCast(hi));
    while (si >= 0) : (si -= 1) {
        const u_si: usize = @intCast(si);
        if (def := st.func_scopes.items[u_si].get(fn_name)) {
            return def;
        }
    }
    return null;
}

fn rwEnsureFunctionsLoaded(st: *VarResolverState) {
    if (st.funcs_loaded) return;
    st.funcs_loaded = true;

    // Collect scopes from innermost (element's shadow root) to outermost (document)
    let scopes = ManagedVec<JSValue>.init(st.alloc);
    defer {
        for (sc of scopes.items) JS_FreeValue(st.ctx, sc);
    }

    if (rwIsValidObj(st.element)) {
        let cur_root = rwGetRootNode(st.ctx, st.element);
        while (rwIsValidObj(cur_root)) {
            scopes.push(cur_root) catch { JS_FreeValue(st.ctx, cur_root); break; };
            if (rwGetIntProp(st.ctx, cur_root, "nodeType", 0) == 11) {
                const host = rwGetPropStr(st.ctx, cur_root, "host");
                defer JS_FreeValue(st.ctx, host);
                if (rwIsValidObj(host)) {
                    cur_root = rwGetRootNode(st.ctx, host);
                    continue;
                }
            }
            break;
        }
    }
    if (scopes.items.len == 0) {
        const doc = rwGetPropStr(st.ctx, st.global_obj, "document");
        if (rwIsValidObj(doc)) {
            scopes.push(doc) catch { JS_FreeValue(st.ctx, doc); };
        } else {
            JS_FreeValue(st.ctx, doc);
        }
    }

    // Iterate outer -> inner so each scope gets its own table (0 = outermost/doc)
    let si: i64 = @as(i64, scopes.items.len) - 1;
    while (si >= 0) : (si -= 1) {
        const sc = scopes.items[@as(usize, @intCast(si))];
        const cur_idx = st.func_scopes.items.len;
        st.func_scopes.push(ManagedStringMap<RwCssFuncDef>.init(st.alloc)) catch break;
        const css_txt = rwCollectScopeCssText(st.ctx, st.global_obj, st.alloc, sc);
        if (css_txt.len > 0) {
            rwCollectFunctionsFromCssText(st, css_txt, cur_idx);
        }
    }

    // Mirror L8252-8325: include ::slotted() shadow scopes and :host own _shadowRoot
    if (rwIsValidObj(st.element) && rwGetIntProp(st.ctx, st.element, "nodeType", 0) == 1) {
        if (!std.mem.eql(u8, rwGetTagLower(st.ctx, st.alloc, st.element), "slot")) {
            const get_slot_fn = rwGetPropStr(st.ctx, st.global_obj, "__capsurf_findAssignedSlot");
            defer JS_FreeValue(st.ctx, get_slot_fn);
            const has_get_slot = JS_IsFunction(st.ctx, get_slot_fn);

            let slot_chain = ManagedVec<JSValue>.init(st.alloc);
            defer {
                for (sl of slot_chain.items) JS_FreeValue(st.ctx, sl);
            }
            const seen_slots = rwNewJsSet(st.ctx, st.global_obj, null);
            defer JS_FreeValue(st.ctx, seen_slots);

            let cur_slot: JSValue = jsNull();
            if (has_get_slot) {
                let args: [2]JSValue = [st.element, jsBool(true)];
                cur_slot = JS_Call(st.ctx, get_slot_fn, st.global_obj, 2, unsafe { @ptrCast(&args[0]) });
                if (jsIsException(cur_slot)) { rwClearEx(st.ctx); cur_slot = jsNull(); }
            } else {
                cur_slot = rwGetPropStr(st.ctx, st.element, "assignedSlot");
            }
            while (rwIsValidObj(cur_slot) && !rwSetHas(st.ctx, seen_slots, cur_slot)) {
                rwSetAdd(st.ctx, seen_slots, cur_slot);
                slot_chain.push(cur_slot) catch { JS_FreeValue(st.ctx, cur_slot); break; };
                if (has_get_slot) {
                    let args: [2]JSValue = [cur_slot, jsBool(true)];
                    cur_slot = JS_Call(st.ctx, get_slot_fn, st.global_obj, 2, unsafe { @ptrCast(&args[0]) });
                    if (jsIsException(cur_slot)) { rwClearEx(st.ctx); cur_slot = jsNull(); }
                } else {
                    cur_slot = rwGetPropStr(st.ctx, cur_slot, "assignedSlot");
                }
            }
            JS_FreeValue(st.ctx, cur_slot);

            let sli: i64 = @as(i64, slot_chain.items.len) - 1;
            while (sli >= 0) : (sli -= 1) {
                const sl = slot_chain.items[@as(usize, @intCast(sli))];
                const sl_scope = rwGetRootNode(st.ctx, sl);
                defer JS_FreeValue(st.ctx, sl_scope);
                if (!rwIsValidObj(sl_scope) || rwGetIntProp(st.ctx, sl_scope, "nodeType", 0) != 11) continue;
                const css_txt_sl = rwCollectScopeCssText(st.ctx, st.global_obj, st.alloc, sl_scope);
                if (css_txt_sl.len > 0 && rwIndexOf(css_txt_sl, "::slotted(") != null) {
                    const cur_idx = st.func_scopes.items.len;
                    st.func_scopes.push(ManagedStringMap<RwCssFuncDef>.init(st.alloc)) catch break;
                    rwCollectFunctionsFromCssText(st, css_txt_sl, cur_idx);
                }
            }
        }

        if (!st.skip_own_shadow) {
            const own_shadow = rwGetPropStr(st.ctx, st.element, "_shadowRoot");
            defer JS_FreeValue(st.ctx, own_shadow);
            if (rwIsValidObj(own_shadow)) {
                const css_txt_host = rwCollectScopeCssText(st.ctx, st.global_obj, st.alloc, own_shadow);
                if (css_txt_host.len > 0 && rwIndexOf(css_txt_host, ":host") != null) {
                    const cur_idx = st.func_scopes.items.len;
                    st.func_scopes.push(ManagedStringMap<RwCssFuncDef>.init(st.alloc)) catch return;
                    rwCollectFunctionsFromCssText(st, css_txt_host, cur_idx);
                }
            }
        }
    }
}

fn rwLookupLocalTypeSyntax(st: *VarResolverState, name: []const u8): ([]const u8)? {
    if (st.func_frames.items.len == 0) return null;
    let fi: i64 = @as(i64, st.func_frames.items.len) - 1;
    while (fi >= 0) : (fi -= 1) {
        const frame = &st.func_frames.items[@as(usize, @intCast(fi))];
        if (ent := frame.locals.get(name)) {
            return ent.type_syntax;
        }
    }
    return null;
}

fn rwValidateFuncTypeValue(st: *VarResolverState, raw_syntax: []const u8, raw_val: []const u8): ([]const u8)? {
    const syn = rwStripTypeWrapper(raw_syntax);
    const val = rwTrim(raw_val);
    if (syn.len == 0 || std.mem.eql(u8, syn, "*")) return raw_val;
    if (val.len == 0) return null;

    // Split union branches by '|'
    let start: usize = 0;
    let i: usize = 0;
    while (i <= syn.len) : (i += 1) {
        if (i == syn.len || syn[i] == '|') {
            const br = rwTrim(syn[start..i]);
            start = i + 1;
            if (br.len == 0) continue;
            if (br.len >= 2 && (br[br.len - 1] == '+' || br[br.len - 1] == '#') && !rwIsWs(br[br.len - 2])) {
                const is_comma = br[br.len - 1] == '#';
                const base_br = rwTrim(br[0 .. br.len - 1]);
                if (base_br.len == 0 || base_br[base_br.len - 1] == '+' || base_br[base_br.len - 1] == '#') continue;
                let parts = ManagedVec<[]const u8>.init(st.alloc);
                if (is_comma) {
                    parts = rwSplitTopLevelCommas(st.alloc, val);
                } else {
                    let ti: usize = 0;
                    let in_q: u8 = 0;
                    let pd: i32 = 0;
                    while (ti < val.len) {
                        while (ti < val.len && rwIsWs(val[ti])) : (ti += 1) {}
                        if (ti >= val.len) break;
                        const ts = ti;
                        while (ti < val.len) : (ti += 1) {
                            const ch = val[ti];
                            if (in_q != 0) {
                                if (ch == '\\' && ti + 1 < val.len) {
                                    ti += 1;
                                } else if (ch == in_q) {
                                    in_q = 0;
                                }
                                continue;
                            }
                            if (ch == '"' || ch == '\'') {
                                in_q = ch;
                            } else if (ch == '(') {
                                pd += 1;
                            } else if (ch == ')') {
                                if (pd > 0) pd -= 1;
                            } else if (rwIsWs(ch) && pd == 0) {
                                break;
                            }
                        }
                        if (ti > ts) {
                            parts.push(val[ts..ti]) catch return null;
                        }
                    }
                }
                if (parts.items.len > 0) {
                    let out = OwnedBytes.init(st.alloc);
                    let all_ok = true;
                    let pi: usize = 0;
                    while (pi < parts.items.len) : (pi += 1) {
                        const part = rwTrim(parts.items[pi]);
                        if (part.len == 0) {
                            all_ok = false;
                            break;
                        }
                        if (canon_p := rwValidateFuncTypeValue(st, base_br, part)) {
                            if (pi > 0) {
                                out.appendSlice(if (is_comma) ", " else " ") catch return null;
                            }
                            out.appendSlice(canon_p) catch return null;
                        } else {
                            all_ok = false;
                            break;
                        }
                    }
                    if (all_ok) return out.toOwnedSlice() catch [];
                }
                continue;
            }
            if (std.mem.eql(u8, br, "<color>")) {
                if (rwCssSupports2(st.ctx, st.global_obj, "color", val)) {
                    const fs_px = rwGetElementFontSizePx(st);
                    const canon = canonicalizeRegisteredPropValImpl(st.ctx, st.global_obj, st.alloc, "<color>", val, fs_px, st.element, null, st.computed_map, st.element);
                    if (canon.len > 0) return unsafe { st.alloc.dupe(u8, canon) } catch val;
                    return val;
                }
                continue;
            }
            if (std.mem.eql(u8, br, "<length>")) {
                const fs_px = rwGetElementFontSizePx(st);
                if (rwIndexOfIgnoreCase(val, "calc(") != null || rwIndexOfIgnoreCase(val, "min(") != null || rwIndexOfIgnoreCase(val, "max(") != null || rwIndexOfIgnoreCase(val, "clamp(") != null) {
                    if (mres := rwEvalCssMathFull(st.alloc, val, fs_px, 1.0, 1.0)) {
                        if (mres.has_px && !mres.has_pct) {
                            if (fmt := rwFormatCssMathResult(st.alloc, "width", mres, true)) return fmt;
                        }
                    }
                }
            }
            let dummy_t = false;
            if (m := rwMatchSingleAttrType(st, br, val, &dummy_t)) {
                const fs_px = rwGetElementFontSizePx(st);
                const canon = canonicalizeRegisteredPropValImpl(st.ctx, st.global_obj, st.alloc, br, m, fs_px, st.element, null, st.computed_map, st.element);
                if (canon.len > 0) return unsafe { st.alloc.dupe(u8, canon) } catch m;
                return m;
            }
        }
    }
    return null;
}

fn rwExecFunctionBody(st: *VarResolverState, frame: *RwFuncStackFrame, body: []const u8) {
    let i: usize = 0;
    let in_q: u8 = 0;
    while (i < body.len) {
        while (i < body.len && (rwIsWs(body[i]) || body[i] == ';')) : (i += 1) {}
        if (i >= body.len) break;
        if (body[i] == '@') {
            const is_sup = rwStartsWithIgnoreCase(body[i..], "@supports");
            const is_med = rwStartsWithIgnoreCase(body[i..], "@media");
            const is_cnt = rwStartsWithIgnoreCase(body[i..], "@container");
            let p = i;
            while (p < body.len && body[p] != '{' && body[p] != ';') : (p += 1) {}
            if (p < body.len && body[p] == '{') {
                if (close_b := rwFindMatchingBraceCss(body, p)) {
                    const hdr = rwTrim(body[i..p]);
                    const inner = body[p + 1 .. close_b];
                    let ok = false;
                    if (is_sup) {
                        ok = rwEvalAtSupportsCondForFunc(st, rwTrim(hdr[9..]));
                    } else if (is_med) {
                        ok = rwEvalAtMediaCondForFunc(st, rwTrim(hdr[6..]));
                    } else if (is_cnt) {
                        ok = rwEvalAtContainerCondForFunc(st, rwTrim(hdr[10..]));
                    }
                    if (ok) {
                        rwExecFunctionBody(st, frame, inner);
                    }
                    i = close_b + 1;
                    continue;
                }
            }
            if (p < body.len) { i = p + 1; continue; }
            break;
        }
        // Scan declaration until top-level ';' or end
        const decl_s = i;
        let pd: i32 = 0;
        let bd: i32 = 0;
        let cd: i32 = 0;
        in_q = 0;
        while (i < body.len) : (i += 1) {
            const ch = body[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < body.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
                continue;
            }
            if (ch == '"' || ch == '\'') { in_q = ch; }
            else if (ch == '(') { pd += 1; }
            else if (ch == ')') { if (pd > 0) pd -= 1; }
            else if (ch == '[') { bd += 1; }
            else if (ch == ']') { if (bd > 0) bd -= 1; }
            else if (ch == '{') { cd += 1; }
            else if (ch == '}') { if (cd > 0) cd -= 1; }
            else if (ch == ';' && pd == 0 && bd == 0 && cd == 0) { break; }
        }
        const decl = rwTrim(body[decl_s..i]);
        if (i < body.len && body[i] == ';') i += 1;
        if (decl.len == 0) continue;
        if (c_pos := std.mem.indexOfScalar(u8, decl, ':')) {
            const pname = rwTrim(decl[0..c_pos]);
            const pval = rwTrim(decl[c_pos + 1 ..]);
            if (rwEqlIgnoreCase(pname, "result")) {
                frame.result_raw = if (pval.len == 0) " " else pval;
            } else if (rwStartsWith(pname, "--") && pname.len > 2) {
                let existing_type: []const u8 = "";
                let has_pi = false;
                let pi_val: ([]const u8)? = null;
                let pi_inv = false;
                if (prev := frame.locals.get(pname)) {
                    existing_type = prev.type_syntax;
                    has_pi = prev.has_param_initial;
                    pi_val = prev.param_initial_val;
                    pi_inv = prev.param_initial_invalid;
                }
                frame.locals.put(pname, RwFuncLocalEntry{
                    raw: pval,
                    type_syntax: existing_type,
                    resolved: null,
                    is_resolved: false,
                    is_invalid: false,
                    is_visiting: false,
                    has_param_initial: has_pi,
                    param_initial_val: pi_val,
                    param_initial_invalid: pi_inv,
                }) catch {};
            }
        }
    }
}

fn rwRawCallsActiveFunc(st: *VarResolverState, raw: []const u8): bool {
    let i: usize = 0;
    let in_q: u8 = 0;
    while (i < raw.len) : (i += 1) {
        const ch = raw[i];
        if (in_q != 0) {
            if (ch == '\\' && i + 1 < raw.len) {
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
        if (i + 3 < raw.len && ch == '-' && raw[i + 1] == '-') {
            if (i == 0 || !rwIsIdentChar(raw[i - 1])) {
                let k: usize = i + 2;
                while (k < raw.len && rwIsIdentChar(raw[k])) : (k += 1) {}
                if (k > i + 2 && k < raw.len && raw[k] == '(') {
                    const caller_scope = rwCurrentFuncScopeIdx(st);
                    if (callee_def := rwLookupFunc(st, raw[i..k], caller_scope)) {
                        const akey = rwMakeActiveFuncKey(st.alloc, callee_def.scope_idx, raw[i..k]);
                        if (st.active_funcs.contains(akey)) {
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

fn rwHasDeferredRandomCall(s: []const u8): bool {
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
        if (i == 0 || !rwIsIdentChar(s[i - 1])) {
            if (i + 12 <= s.len && rwEqlIgnoreCase(s[i .. i + 12], "random-item(")) {
                return true;
            }
            if (i + 7 <= s.len && rwEqlIgnoreCase(s[i .. i + 7], "random(")) {
                let k = i + 7;
                while (k < s.len && rwIsWs(s[k])) : (k += 1) {}
                if (k + 6 <= s.len && rwEqlIgnoreCase(s[k .. k + 5], "fixed") && rwIsWs(s[k + 5])) {
                    continue;
                }
                return true;
            }
        }
    }
    return false;
}

fn rwEvalDashedFunction(st: *VarResolverState, fn_name: []const u8, raw_args: []const u8, depth: i32, out_tainted: *bool): ([]const u8)? {
    if (depth > 32) return null;
    rwEnsureFunctionsLoaded(st);
    const caller_scope = rwCurrentFuncScopeIdx(st);
    const def = rwLookupFunc(st, fn_name, caller_scope) orelse return null;
    const active_key = rwMakeActiveFuncKey(st.alloc, def.scope_idx, fn_name);
    if (st.active_funcs.contains(active_key)) return null;

    // Parse call arguments
    const trimmed_args = rwTrim(raw_args);
    let call_args: [][]const u8 = [];
    if (trimmed_args.len > 0) {
        call_args = rwSplitTopLevelCommaList(st.alloc, trimmed_args);
    }
    if (call_args.len > def.params.len) return null;

    // Evaluate provided call arguments in caller scope
    const ParamInitArg = struct {
        has_val: bool,
        val: []const u8,
        was_passed_invalid: bool,
    };
    let init_args = ManagedVec<ParamInitArg>.init(st.alloc);
    let pi: usize = 0;
    while (pi < def.params.len) : (pi += 1) {
        const param = def.params[pi];
        let has_val = false;
        let val_s: []const u8 = "";
        let was_passed_invalid = false;
        if (pi < call_args.len) {
            let raw_a = rwTrim(call_args[pi]);
            if (raw_a.len >= 2 && raw_a[0] == '{' && raw_a[raw_a.len - 1] == '}') {
                raw_a = rwTrim(raw_a[1 .. raw_a.len - 1]);
            }
            if (raw_a.len > 0) {
                let arg_val_opt = if (rwHasVarOrEnvCall(raw_a))
                    rwSubstituteStrTainted(st, raw_a, depth + 1, out_tainted)
                else
                    raw_a;
                if (av := arg_val_opt) {
                    if (param.type_syntax.len > 0 && !std.mem.eql(u8, param.type_syntax, "*")) {
                        arg_val_opt = rwValidateFuncTypeValue(st, param.type_syntax, av);
                    }
                }
                if (fv := arg_val_opt) {
                    has_val = true;
                    val_s = fv;
                } else {
                    was_passed_invalid = true;
                }
            } else {
                was_passed_invalid = true;
            }
        }
        if (!has_val && param.default_val == null && !was_passed_invalid) {
            return null;
        }
        init_args.push(ParamInitArg{
            has_val: has_val,
            val: val_s,
            was_passed_invalid: was_passed_invalid,
        }) catch return null;
    }

    // Push stack frame
    let frame = RwFuncStackFrame{
        func_name: fn_name,
        locals: ManagedStringMap<RwFuncLocalEntry>.init(st.alloc),
        result_raw: null,
        return_type: def.return_type,
        scope_idx: def.scope_idx,
    };

    st.active_funcs.put(active_key, 1) catch return null;
    st.func_frames.push(frame) catch {
        * = st.active_funcs.remove(active_key);
        return null;
    };
    const prev_limit = st.func_frame_limit;
    const saved_prop_name = st.cur_prop_name;
    const saved_random_idx = st.cur_random_idx;
    const saved_defer_random = st.defer_random;
    const saved_in_func_typed = st.random_in_func_typed;
    const saved_invoc_id = st.random_invoc_id;
    g_rw_func_random_invoc_counter +%= 1;
    st.random_invoc_id = g_rw_func_random_invoc_counter;
    st.func_frame_limit = null;
    defer {
        st.func_frame_limit = prev_limit;
        st.cur_prop_name = saved_prop_name;
        st.cur_random_idx = saved_random_idx;
        st.defer_random = saved_defer_random;
        st.random_in_func_typed = saved_in_func_typed;
        st.random_invoc_id = saved_invoc_id;
        * = st.func_frames.pop();
        * = st.active_funcs.remove(active_key);
    }

    const top_idx = st.func_frames.items.len - 1;
    pi = 0;
    while (pi < def.params.len) : (pi += 1) {
        const param = def.params[pi];
        const ia = init_args.items[pi];
        if (ia.has_val) {
            st.func_frames.items[top_idx].locals.put(param.name, RwFuncLocalEntry{
                raw: ia.val,
                type_syntax: param.type_syntax,
                resolved: ia.val,
                is_resolved: true,
                is_invalid: false,
                is_visiting: false,
                has_param_initial: true,
                param_initial_val: ia.val,
                param_initial_invalid: false,
            }) catch return null;
        } else if (dv := param.default_val) {
            st.func_frames.items[top_idx].locals.put(param.name, RwFuncLocalEntry{
                raw: dv,
                type_syntax: param.type_syntax,
                resolved: null,
                is_resolved: false,
                is_invalid: false,
                is_visiting: false,
                has_param_initial: false,
                param_initial_val: null,
                param_initial_invalid: false,
            }) catch return null;
        } else {
            st.func_frames.items[top_idx].locals.put(param.name, RwFuncLocalEntry{
                raw: "",
                type_syntax: param.type_syntax,
                resolved: null,
                is_resolved: false,
                is_invalid: true,
                is_visiting: false,
                has_param_initial: true,
                param_initial_val: null,
                param_initial_invalid: true,
            }) catch return null;
        }
    }

    // Evaluate defaulted parameters in order inside the function frame
    pi = 0;
    while (pi < def.params.len) : (pi += 1) {
        const param = def.params[pi];
        const ia = init_args.items[pi];
        if (!ia.has_val) {
            if (dv := param.default_val) {
                if (rwRawCallsActiveFunc(st, dv)) return null;
                const def_res = rwResolveCustomProp(st, param.name, depth + 1);
                if (ep_def := st.func_frames.items[top_idx].locals.getPtr(param.name)) {
                    ep_def.has_param_initial = true;
                    ep_def.param_initial_invalid = (def_res == null);
                    ep_def.param_initial_val = def_res;
                }
            }
        }
    }

    rwExecFunctionBody(st, &st.func_frames.items[top_idx], def.body_text);

    // A cycle through any local (even unused) calling an active dashed function invalidates this call
    let lsi: usize = 0;
    while (lsi < st.func_frames.items[top_idx].locals.slotCount()) : (lsi += 1) {
        if (!st.func_frames.items[top_idx].locals.isOccupied(lsi)) continue;
        if (rwRawCallsActiveFunc(st, st.func_frames.items[top_idx].locals.valueAt(lsi).raw)) {
            return null;
        }
    }

    const res_raw = st.func_frames.items[top_idx].result_raw orelse return null;
    const is_typed_result = def.return_type.len > 0 && !std.mem.eql(u8, def.return_type, "*");
    if (is_typed_result) {
        st.defer_random = false;
        st.cur_prop_name = unsafe { std.fmt.allocPrint(st.alloc, "fn:{s}:result", .{ fn_name }) } catch "fn:result";
        st.cur_random_idx = 0;
        st.random_in_func_typed = true;
    } else {
        st.defer_random = true;
    }
    let res_val: []const u8 = res_raw;
    if (rwHasVarOrEnvCall(res_raw)) {
        res_val = rwSubstituteStrTainted(st, res_raw, depth + 1, out_tainted) orelse return null;
    }
    if (is_typed_result && rwHasDeferredRandomCall(res_val)) {
        res_val = rwSubstituteStrTainted(st, res_val, depth + 1, out_tainted) orelse return null;
    }
    if (is_typed_result) {
        res_val = rwValidateFuncTypeValue(st, def.return_type, res_val) orelse return null;
    }
    return res_val;
}

fn rwSubstituteStr(st: *VarResolverState, val: []const u8, depth: i32): ([]const u8)? {
    let dummy_tainted = false;
    return rwSubstituteStrTainted(st, val, depth, &dummy_tainted);
}

fn rwSubstituteStrTainted(st: *VarResolverState, val: []const u8, depth: i32, out_tainted: *bool): ([]const u8)? {
    if (depth > 32) return val;
    if (!rwHasVarOrEnvCall(val)) return val;

    let out = OwnedBytes.init(st.alloc);
    let had_cycle = false;
    let i: usize = 0;
    while (i < val.len) {
        const idx_opt = rwFindNextVarOrEnv(val, i);
        if (idx_opt == null) {
            out.appendSlice(val[i..]) catch return null;
            if (out.items.len > MAX_VAR_LEN) return null;
            break;
        }
        const idx = idx_opt.?;
        const is_dashed_fn = idx + 3 < val.len && val[idx] == '-' && val[idx + 1] == '-';
        let dashed_name: []const u8 = "";
        let dashed_prefix_len: usize = 0;
        if (is_dashed_fn) {
            let dk: usize = idx + 2;
            while (dk < val.len && rwIsIdentChar(val[dk])) : (dk += 1) {}
            dashed_name = val[idx..dk];
            dashed_prefix_len = (dk - idx) + 1; // includes '('
        }
        const is_random_item = !is_dashed_fn && idx + 12 <= val.len && rwEqlIgnoreCase(val[idx .. idx + 12], "random-item(");
        const is_random = !is_dashed_fn && !is_random_item && idx + 7 <= val.len && rwEqlIgnoreCase(val[idx .. idx + 7], "random(");
        const is_inherit = !is_dashed_fn && !is_random_item && !is_random && idx + 8 <= val.len && rwEqlIgnoreCase(val[idx .. idx + 8], "inherit(");
        const is_ident = !is_dashed_fn && !is_random_item && !is_random && !is_inherit && idx + 6 <= val.len && rwEqlIgnoreCase(val[idx .. idx + 6], "ident(");
        const is_attr = !is_dashed_fn && !is_random_item && !is_random && !is_inherit && !is_ident && idx + 5 <= val.len && rwEqlIgnoreCase(val[idx .. idx + 5], "attr(");
        const is_if = !is_dashed_fn && !is_random_item && !is_random && !is_inherit && !is_ident && !is_attr && idx + 3 <= val.len && rwEqlIgnoreCase(val[idx .. idx + 3], "if(");
        const is_env = !is_dashed_fn && !is_random_item && !is_random && !is_inherit && !is_ident && !is_attr && !is_if && rwEqlIgnoreCase(val[idx .. idx + 4], "env(");
        const prefix_len: usize = if (is_dashed_fn) dashed_prefix_len else if (is_random_item) 12 else if (is_random) 7 else if (is_inherit) 8 else if (is_ident) 6 else if (is_attr) 5 else if (is_if) 3 else 4;
        out.appendSlice(val[i..idx]) catch return null;
        if (out.items.len > MAX_VAR_LEN) return null;

        let d: i32 = 1;
        let j: usize = idx + prefix_len;
        let in_q: u8 = 0;
        while (j < val.len && d > 0) : (j += 1) {
            const ch = val[j];
            if (in_q != 0) {
                if (ch == '\\' && j + 1 < val.len) {
                    j += 1;
                } else if (ch == in_q) {
                    in_q = 0;
                }
                continue;
            }
            if (ch == '"' || ch == '\'') {
                in_q = ch;
            } else if (ch == '(') {
                d += 1;
            } else if (ch == ')') {
                d -= 1;
            }
        }
        if ((is_dashed_fn || is_inherit || is_ident || is_random_item || is_random || is_if) && d != 0) return null;
        if (is_attr && d != 0 && j < val.len) return null;
        let inside = if (d == 0) val[idx + prefix_len .. j - 1] else val[idx + prefix_len .. j];
        if (is_attr && d != 0 && j == val.len) {
            const tr = rwTrim(inside);
            if (tr.len > 0 && tr[tr.len - 1] == ';') {
                inside = rwTrim(tr[0 .. tr.len - 1]);
            }
        }

        if (is_dashed_fn) {
            const df_res_opt = rwEvalDashedFunction(st, dashed_name, inside, depth, out_tainted);
            if (df_res_opt == null) return null;
            let df_res = df_res_opt.?;
            if (!st.defer_random && rwHasDeferredRandomCall(df_res)) {
                const sub_df = rwSubstituteStrTainted(st, df_res, depth + 1, out_tainted);
                if (sub_df == null) return null;
                df_res = sub_df.?;
            }
            out.appendSlice(df_res) catch return null;
            if (out.items.len > MAX_VAR_LEN) return null;
            i = j;
            continue;
        }

        if (is_random_item) {
            if (st.defer_random) {
                out.appendSlice(val[idx..j]) catch return null;
                if (out.items.len > MAX_VAR_LEN) return null;
                i = j;
                continue;
            }
            const ri_res_opt = rwEvalRandomItemFn(st, inside, depth);
            if (ri_res_opt == null) return null;
            out.appendSlice(ri_res_opt.?) catch return null;
            if (out.items.len > MAX_VAR_LEN) return null;
            i = j;
            continue;
        }

        if (is_random) {
            if (st.defer_random) {
                out.appendSlice(val[idx..j]) catch return null;
                if (out.items.len > MAX_VAR_LEN) return null;
                i = j;
                continue;
            }
            const r_res_opt = rwEvalRandomFn(st, inside, depth, val, idx);
            if (r_res_opt == null) return null;
            out.appendSlice(r_res_opt.?) catch return null;
            if (out.items.len > MAX_VAR_LEN) return null;
            i = j;
            continue;
        }

        if (is_inherit) {
            let inh_comma: usize? = null;
            let ipd: i32 = 0;
            let ik: usize = 0;
            let ik_q: u8 = 0;
            while (ik < inside.len) : (ik += 1) {
                const ich = inside[ik];
                if (ik_q != 0) {
                    if (ich == '\\' && ik + 1 < inside.len) {
                        ik += 1;
                    } else if (ich == ik_q) {
                        ik_q = 0;
                    }
                    continue;
                }
                if (ich == '"' || ich == '\'') {
                    ik_q = ich;
                } else if (ich == '(') {
                    ipd += 1;
                } else if (ich == ')') {
                    if (ipd > 0) ipd -= 1;
                } else if (ich == ',' && ipd == 0) {
                    inh_comma = ik;
                    break;
                }
            }
            const inh_prop = rwTrim(if (ic := inh_comma) inside[0..ic] else inside);
            if (inh_prop.len == 0) return null;
            let inh_rep: ([]const u8)? = null;
            if (st.has_inh_snap && rwMapHas(st.ctx, st.inh_snap, inh_prop)) {
                const pv = rwMapGet(st.ctx, st.inh_snap, inh_prop);
                defer JS_FreeValue(st.ctx, pv);
                if (pv.tag == JS_TAG_STRING) {
                    if (pvs := rwToAllocStr(st.ctx, st.alloc, pv)) {
                        const pvt = rwTrim(pvs);
                        if (pvt.len > 0) inh_rep = unsafe { st.alloc.dupe(u8, pvt) } catch null;
                    }
                }
            }
            if (inh_rep == null) {
                if (ic2 := inh_comma) {
                    const inh_fb = rwStripLeadingWsAndComments(inside[ic2 + 1 ..]);
                    let fb_tainted = false;
                    inh_rep = if (rwHasVarOrEnvCall(inh_fb)) rwSubstituteStrTainted(st, inh_fb, depth + 1, &fb_tainted) else inh_fb;
                    if (fb_tainted) out_tainted.* = true;
                }
            }
            if (inh_rep == null && rwStartsWith(inh_prop, "--")) {
                const reg = rwGetRegisteredProp(st.ctx, st.global_obj, inh_prop);
                defer JS_FreeValue(st.ctx, reg);
                if (rwIsValidObj(reg)) {
                    const iv = rwGetPropStr(st.ctx, reg, "initialValue");
                    defer JS_FreeValue(st.ctx, iv);
                    if (!rwIsNullOrUndef(iv)) {
                        const ivs = rwTrim(rwToStringOrEmpty(st.ctx, st.alloc, iv));
                        if (ivs.len > 0) inh_rep = unsafe { st.alloc.dupe(u8, ivs) } catch null;
                    }
                }
            }
            if (inh_rep == null) return null;
            out.appendSlice(inh_rep.?) catch return null;
            if (out.items.len > MAX_VAR_LEN) return null;
            i = j;
            continue;
        }

        if (is_ident) {
            const ident_res_opt = rwEvalIdentFn(st, inside, depth);
            if (ident_res_opt == null) return null;
            out.appendSlice(ident_res_opt.?) catch return null;
            if (out.items.len > MAX_VAR_LEN) return null;
            i = j;
            continue;
        }

        if (is_attr) {
            let attr_tainted = false;
            const attr_res_opt = rwEvalAttrFn(st, inside, depth, &attr_tainted);
            if (attr_res_opt == null) return null;
            if (attr_tainted) {
                if (rwIsInsideUrlOrImageSetContext(val, idx) || rwIsUrlOrImageSetFunc(attr_res_opt.?)) {
                    out_tainted.* = true;
                }
                // Propagate general attr-tainted flag for custom properties
                out_tainted.* = true;
            }
            out.appendSlice(attr_res_opt.?) catch return null;
            if (out.items.len > MAX_VAR_LEN) return null;
            i = j;
            continue;
        }

        if (is_if) {
            let if_tainted = false;
            const if_res_opt = rwEvalIfFn(st, inside, depth, &if_tainted);
            if (if_res_opt == null) return null;
            if (if_tainted) out_tainted.* = true;
            const if_res = if_res_opt.?;
            if (idx == i && out.items.len > 0 && if_res.len > 0 &&
                rwIsIdentChar(out.items[out.items.len - 1]) && rwIsIdentChar(if_res[0])) {
                out.appendSlice("/**/") catch return null;
            }
            out.appendSlice(if_res) catch return null;
            if (out.items.len > MAX_VAR_LEN) return null;
            i = j;
            continue;
        }

        let comma_idx: usize? = null;
        let p_depth: i32 = 0;
        let k: usize = 0;
        let k_in_q: u8 = 0;
        while (k < inside.len) : (k += 1) {
            const kch = inside[k];
            if (k_in_q != 0) {
                if (kch == '\\' && k + 1 < inside.len) {
                    k += 1;
                } else if (kch == k_in_q) {
                    k_in_q = 0;
                }
                continue;
            }
            if (kch == '"' || kch == '\'') {
                k_in_q = kch;
            } else if (kch == '(') {
                p_depth += 1;
            } else if (kch == ')') {
                if (p_depth > 0) p_depth -= 1;
            } else if (kch == ',' && p_depth == 0) {
                comma_idx = k;
                break;
            }
        }

        const raw_var_name = rwTrim(if (c := comma_idx) inside[0..c] else inside);
        const sub_vn_opt: ([]const u8)? = if (!is_env && rwHasVarOrEnvCall(raw_var_name)) rwSubstituteStr(st, raw_var_name, depth + 1) else raw_var_name;
        const var_name = if (sub_vn_opt != null) rwTrim(sub_vn_opt.?) else "";
        const var_name_valid = sub_vn_opt != null;
        const has_fallback = comma_idx != null;
        let fallback: []const u8 = "";
        if (c := comma_idx) {
            fallback = rwStripLeadingWsAndComments(inside[c + 1 ..]);
            if (d > 1 && fallback.len > 0) {
                let fb_buf = OwnedBytes.init(st.alloc);
                fb_buf.appendSlice(fallback) catch return null;
                let r: i32 = 0;
                while (r < d - 1) : (r += 1) {
                    fb_buf.appendByte(')') catch return null;
                }
                fallback = fb_buf.toOwnedSlice() catch "";
            }
        }

        let rep: ([]const u8)? = null;
        if (!is_env && var_name_valid && rwStartsWith(var_name, "--") && var_name.len > 2) {
            let var_raw_random = false;
            if (!rwHasFuncLocal(st, var_name)) {
                if (raw_c := st.custom_raw.get(var_name)) {
                    if (rwHasDeferredRandomCall(raw_c)) {
                        const reg_c = rwGetRegisteredProp(st.ctx, st.global_obj, var_name);
                        defer JS_FreeValue(st.ctx, reg_c);
                        if (!rwIsValidObj(reg_c)) {
                            rep = raw_c;
                            var_raw_random = true;
                        }
                    }
                }
            }
            if (!var_raw_random) {
                if (rwHasFuncLocal(st, var_name) || st.custom_raw.contains(var_name) || rwMapHas(st.ctx, st.computed_map, var_name)) {
                    rep = rwResolveCustomProp(st, var_name, depth + 1);
                } else {
                    rep = rwResolveRegisteredInitialValue(st, var_name);
                }
            } else if (!st.defer_random && rep != null && rwHasDeferredRandomCall(rep.?)) {
                let rr_tainted = false;
                rep = rwSubstituteStrTainted(st, rep.?, depth + 1, &rr_tainted);
                if (rr_tainted) out_tainted.* = true;
            }
            if (rep != null && st.attr_tainted_custom.contains(var_name)) {
                out_tainted.* = true;
            }
            if (st.track_visited && rep != null) {
                st.visited_custom_for_prop.push(VisitedCustomProp{ name: var_name, val: rep.? }) catch {};
            }
        }

        if (rep == null) {
            const cur_cycled = st.visiting_stack.items.len > 0 && st.cycled_custom.contains(st.visiting_stack.items[st.visiting_stack.items.len - 1]);
            if (cur_cycled) {
                had_cycle = true;
                i = j;
                continue;
            }
            if (has_fallback) {
                let fb_tainted = false;
                rep = if (rwHasVarOrEnvCall(fallback)) rwSubstituteStrTainted(st, fallback, depth + 1, &fb_tainted) else fallback;
                if (fb_tainted) out_tainted.* = true;
                if (rep == null) {
                    const post_cycled = st.visiting_stack.items.len > 0 && st.cycled_custom.contains(st.visiting_stack.items[st.visiting_stack.items.len - 1]);
                    if (post_cycled) {
                        had_cycle = true;
                        i = j;
                        continue;
                    }
                    return null;
                }
            } else {
                return null;
            }
        }

        out.appendSlice(rep.?) catch return null;
        if (out.items.len > MAX_VAR_LEN) return null;
        i = j;
    }

    if (had_cycle) return null;
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

fn rwMarkCycleReachable(st: *VarResolverState, start_name: []const u8) {
    let queue = ManagedVec<[]const u8>.init(st.alloc);
    let seen = ManagedStringMap<u8>.init(st.alloc);
    queue.push(start_name) catch return;
    seen.put(start_name, 1) catch return;
    let qi: usize = 0;
    while (qi < queue.items.len && qi < 128) : (qi += 1) {
        const cur_name = queue.items[qi];
        const raw_v = st.custom_raw.get(cur_name) ?? continue;
        let pos: usize = 0;
        while (pos + 4 <= raw_v.len) {
            const found_opt = rwFindNextVarOrEnv(raw_v, pos);
            if (found_opt == null) break;
            const fidx = found_opt.?;
            pos = fidx + 4;
            if (!rwEqlIgnoreCase(raw_v[fidx .. fidx + 4], "var(")) continue;
            let k = fidx + 4;
            while (k < raw_v.len && rwIsWs(raw_v[k])) : (k += 1) {}
            const n_start = k;
            while (k < raw_v.len && !rwIsWs(raw_v[k]) && raw_v[k] != ',' && raw_v[k] != ')') : (k += 1) {}
            const target = raw_v[n_start..k];
            if (!rwStartsWith(target, "--") || target.len <= 2) continue;
            const tk = unsafe { std.fmt.allocPrint(st.alloc, "prop:{s}", .{target}) } catch continue;
            if (st.visiting_set.contains(tk)) {
                let si: usize = 0;
                while (si < st.visiting_stack.items.len) : (si += 1) {
                    if (std.mem.eql(u8, st.visiting_stack.items[si], tk)) {
                        let ci = si;
                        while (ci < st.visiting_stack.items.len) : (ci += 1) {
                            st.cycled_custom.put(st.visiting_stack.items[ci], 1) catch {};
                        }
                        break;
                    }
                }
            } else if (st.cycled_custom.contains(tk) && !seen.contains(target)) {
                seen.put(target, 1) catch {};
                queue.push(target) catch {};
            }
        }
    }
}

fn rwHasFuncLocal(st: *VarResolverState, name: []const u8): bool {
    if (st.func_frames.items.len == 0) return false;
    let max_fi: usize = st.func_frames.items.len - 1;
    if (lim := st.func_frame_limit) {
        if (lim < 0) return false;
        const u_lim = @as(usize, @intCast(lim));
        if (u_lim < max_fi) max_fi = u_lim;
    }
    let fi: i64 = @as(i64, max_fi);
    while (fi >= 0) : (fi -= 1) {
        const f_idx = @as(usize, @intCast(fi));
        if (st.func_frames.items[f_idx].locals.contains(name)) return true;
    }
    return false;
}

fn rwResolveCustomProp(st: *VarResolverState, name: []const u8, depth: i32): ([]const u8)? {
    if (st.func_frames.items.len > 0) {
        let skip_frames = false;
        let max_fi: usize = st.func_frames.items.len - 1;
        if (lim := st.func_frame_limit) {
            if (lim < 0) {
                skip_frames = true;
            } else {
                const u_lim = @as(usize, @intCast(lim));
                if (u_lim < max_fi) max_fi = u_lim;
            }
        }
        let fi: i64 = if (skip_frames) -1 else @as(i64, max_fi);
        while (fi >= 0) : (fi -= 1) {
            const f_idx = @as(usize, @intCast(fi));
            if (ent_ptr := st.func_frames.items[f_idx].locals.getPtr(name)) {
                if (ent_ptr.is_visiting) {
                    ent_ptr.is_invalid = true;
                    return null;
                }
                if (ent_ptr.is_invalid) return null;
                if (ent_ptr.is_resolved) return ent_ptr.resolved;
                const local_raw = ent_ptr.raw;
                const local_type = ent_ptr.type_syntax;
                const is_typed_local = local_type.len > 0 && !std.mem.eql(u8, local_type, "*");
                ent_ptr.is_visiting = true;
                const prev_limit = st.func_frame_limit;
                const saved_loc_prop = st.cur_prop_name;
                const saved_loc_idx = st.cur_random_idx;
                const saved_loc_defer = st.defer_random;
                const saved_loc_typed = st.random_in_func_typed;
                st.func_frame_limit = @as(i64, @intCast(f_idx));
                if (is_typed_local) {
                    st.defer_random = false;
                    st.cur_prop_name = unsafe { std.fmt.allocPrint(st.alloc, "fn:{s}:{s}", .{ st.func_frames.items[f_idx].func_name, name }) } catch name;
                    st.cur_random_idx = 0;
                    st.random_in_func_typed = true;
                } else {
                    st.defer_random = true;
                }
                let loc_tainted = false;
                let res_opt: ([]const u8)? = if (rwHasVarOrEnvCall(local_raw))
                    rwSubstituteStrTainted(st, local_raw, depth + 1, &loc_tainted)
                else
                    local_raw;
                if (is_typed_local) {
                    if (ro := res_opt) {
                        if (rwHasDeferredRandomCall(ro)) {
                            res_opt = rwSubstituteStrTainted(st, ro, depth + 1, &loc_tainted);
                        }
                    }
                }
                st.func_frame_limit = prev_limit;
                st.cur_prop_name = saved_loc_prop;
                st.cur_random_idx = saved_loc_idx;
                st.defer_random = saved_loc_defer;
                st.random_in_func_typed = saved_loc_typed;
                if (ep2 := st.func_frames.items[f_idx].locals.getPtr(name)) {
                    ep2.is_visiting = false;
                    if (ep2.is_invalid) return null;
                }
                if (res_opt == null) {
                    if (ep2 := st.func_frames.items[f_idx].locals.getPtr(name)) {
                        ep2.is_invalid = true;
                    }
                    return null;
                }
                let final_loc = res_opt.?;
                if (rwIsCssWideKeyword(final_loc)) {
                    if (rwEqlIgnoreCase(rwTrim(final_loc), "inherit")) {
                        const prev_lim2 = st.func_frame_limit;
                        st.func_frame_limit = @as(i64, @intCast(f_idx)) - 1;
                        const inh_res = rwResolveCustomProp(st, name, depth + 1);
                        st.func_frame_limit = prev_lim2;
                        if (inh_res == null) {
                            if (ep2 := st.func_frames.items[f_idx].locals.getPtr(name)) {
                                ep2.is_invalid = true;
                            }
                            return null;
                        }
                        final_loc = inh_res.?;
                    } else if (rwEqlIgnoreCase(rwTrim(final_loc), "initial")) {
                        let got_init = false;
                        if (ep_i := st.func_frames.items[f_idx].locals.get(name)) {
                            if (ep_i.has_param_initial) {
                                if (!ep_i.param_initial_invalid) {
                                    if (piv := ep_i.param_initial_val) {
                                        final_loc = piv;
                                        got_init = true;
                                    }
                                }
                            }
                        }
                        if (!got_init) {
                            if (ep2 := st.func_frames.items[f_idx].locals.getPtr(name)) {
                                ep2.is_invalid = true;
                            }
                            return null;
                        }
                    } else {
                        if (ep2 := st.func_frames.items[f_idx].locals.getPtr(name)) {
                            ep2.is_invalid = true;
                        }
                        return null;
                    }
                }
                if (local_type.len > 0 && !std.mem.eql(u8, local_type, "*")) {
                    if (typed_v := rwValidateFuncTypeValue(st, local_type, final_loc)) {
                        final_loc = typed_v;
                    } else {
                        if (ep2 := st.func_frames.items[f_idx].locals.getPtr(name)) {
                            ep2.is_invalid = true;
                        }
                        return null;
                    }
                }
                if (ep2 := st.func_frames.items[f_idx].locals.getPtr(name)) {
                    ep2.resolved = final_loc;
                    ep2.is_resolved = true;
                }
                return final_loc;
            }
        }
    }

    const visit_key = unsafe { std.fmt.allocPrint(st.alloc, "prop:{s}", .{name}) } catch return null;
    if (st.visiting_set.contains(visit_key)) {
        let idx: usize? = null;
        let si: usize = 0;
        while (si < st.visiting_stack.items.len) : (si += 1) {
            if (std.mem.eql(u8, st.visiting_stack.items[si], visit_key)) {
                idx = si;
                break;
            }
        }
        if (start_i := idx) {
            let ci = start_i;
            while (ci < st.visiting_stack.items.len) : (ci += 1) {
                st.cycled_custom.put(st.visiting_stack.items[ci], 1) catch {};
            }
        }
        return null;
    }
    if (st.cycled_custom.contains(visit_key)) {
        if (st.visiting_stack.items.len > 0) {
            rwMarkCycleReachable(st, name);
        }
        return null;
    }
    if (!st.track_visited) {
        if (res_cached := st.resolved_custom.get(name)) return res_cached;
    }

    let raw_opt = st.custom_raw.get(name);
    if (raw_opt == null) {
        const jv = rwMapGet(st.ctx, st.computed_map, name);
        defer JS_FreeValue(st.ctx, jv);
        if (jv.tag == JS_TAG_STRING) {
            if (s := rwToAllocStr(st.ctx, st.alloc, jv)) {
                st.custom_raw.put(name, s) catch {};
                raw_opt = s;
            }
        }
    }
    if (raw_opt == null) return null;
    const raw = raw_opt.?;

    if (!rwHasVarOrEnvCall(raw)) {
        st.resolved_custom.put(name, raw) catch {};
        return raw;
    }

    st.visiting_stack.push(visit_key) catch return null;
    st.visiting_set.put(visit_key, 1) catch return null;
    const saved_prop_name = st.cur_prop_name;
    const saved_random_idx = st.cur_random_idx;
    st.cur_prop_name = name;
    st.cur_random_idx = 0;
    let prop_tainted = false;
    const res = rwSubstituteStrTainted(st, raw, depth, &prop_tainted);
    st.cur_prop_name = saved_prop_name;
    st.cur_random_idx = saved_random_idx;
    * = st.visiting_stack.pop();
    * = st.visiting_set.remove(visit_key);
    if (prop_tainted) {
        st.attr_tainted_custom.put(name, 1) catch {};
    }

    if (st.cycled_custom.contains(visit_key) || res == null) {
        return null;
    }
    const resolved_val = res.?;
    if (rwIsCssWideKeyword(resolved_val)) {
        const kw = rwTrim(resolved_val);
        let is_init = rwEqlIgnoreCase(kw, "initial");
        let is_inh = rwEqlIgnoreCase(kw, "inherit");
        const is_rl = rwEqlIgnoreCase(kw, "revert-layer");
        const is_rr = rwEqlIgnoreCase(kw, "revert-rule");
        let reg_inh = true;
        if (rwEqlIgnoreCase(kw, "unset") || rwEqlIgnoreCase(kw, "revert") || is_rl || is_rr) {
            const reg = rwGetRegisteredProp(st.ctx, st.global_obj, name);
            defer JS_FreeValue(st.ctx, reg);
            if (rwIsValidObj(reg)) {
                const inh_v = rwGetPropStr(st.ctx, reg, "inherits");
                if (inh_v.tag == JS_TAG_BOOL && JS_ToBool(st.ctx, inh_v) == 0) {
                    reg_inh = false;
                }
                JS_FreeValue(st.ctx, inh_v);
            }
            if (!is_rl && !is_rr) {
                if (reg_inh) {
                    is_inh = true;
                } else {
                    is_init = true;
                }
            }
        }
        if (is_rl || is_rr) {
            const snap = if (is_rr) st.prev_rule_snap else st.prev_layer_snap;
            const has_snap = if (is_rr) st.has_prev_rule_snap else st.has_prev_layer_snap;
            if (has_snap && rwMapHas(st.ctx, snap, name)) {
                const pv = rwMapGet(st.ctx, snap, name);
                defer JS_FreeValue(st.ctx, pv);
                if (pv.tag == JS_TAG_STRING) {
                    if (pvs := rwToAllocStr(st.ctx, st.alloc, pv)) {
                        const final_pvs: ([]const u8)? = if (rwHasVarOrEnvCall(pvs)) rwSubstituteStr(st, pvs, depth + 1) else pvs;
                        if (fp := final_pvs) {
                            st.resolved_custom.put(name, fp) catch {};
                            return fp;
                        }
                    }
                }
                return null;
            }
            if (reg_inh && st.has_inh_snap && rwMapHas(st.ctx, st.inh_snap, name)) {
                const iv = rwMapGet(st.ctx, st.inh_snap, name);
                defer JS_FreeValue(st.ctx, iv);
                if (iv.tag == JS_TAG_STRING) {
                    if (ivs := rwToAllocStr(st.ctx, st.alloc, iv)) {
                        st.resolved_custom.put(name, ivs) catch {};
                        return ivs;
                    }
                }
            }
            if (init_v := rwResolveRegisteredInitialValue(st, name)) {
                st.resolved_custom.put(name, init_v) catch {};
                return init_v;
            }
            return null;
        }
        if (is_inh) {
            if (st.has_inh_snap && rwMapHas(st.ctx, st.inh_snap, name)) {
                const iv = rwMapGet(st.ctx, st.inh_snap, name);
                defer JS_FreeValue(st.ctx, iv);
                if (iv.tag == JS_TAG_STRING) {
                    if (ivs := rwToAllocStr(st.ctx, st.alloc, iv)) {
                        st.resolved_custom.put(name, ivs) catch {};
                        return ivs;
                    }
                }
            }
            if (init_v := rwResolveRegisteredInitialValue(st, name)) {
                st.resolved_custom.put(name, init_v) catch {};
                return init_v;
            }
            return null;
        }
        if (is_init) {
            if (init_v := rwResolveRegisteredInitialValue(st, name)) {
                st.resolved_custom.put(name, init_v) catch {};
                return init_v;
            }
            return null;
        }
        return null;
    }
    st.resolved_custom.put(name, resolved_val) catch {};
    return resolved_val;
}

fn resolveVarsInMapImpl(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, computed_map: JSValue) {
    if (!rwIsValidObj(computed_map)) return;

    const entries = rwMapEntriesArray(ctx, global_obj, computed_map);
    defer JS_FreeValue(ctx, entries);
    const len = rwGetArrayLen(ctx, entries);

    const inh_snap = rwGetPropStr(ctx, computed_map, "_inheritedSnap");
    defer JS_FreeValue(ctx, inh_snap);
    const has_inh_snap = rwIsValidObj(inh_snap);

    const prev_layer_snap = rwGetPropStr(ctx, computed_map, "_prevLayerSnap");
    defer JS_FreeValue(ctx, prev_layer_snap);
    const has_prev_layer_snap = rwIsValidObj(prev_layer_snap);

    const prev_rule_snap = rwGetPropStr(ctx, computed_map, "_prevRuleSnap");
    defer JS_FreeValue(ctx, prev_rule_snap);
    const has_prev_rule_snap = rwIsValidObj(prev_rule_snap);

    const el_ref = rwGetPropStr(ctx, computed_map, "_element");
    defer JS_FreeValue(ctx, el_ref);

    let ua_map: JSValue = jsNull();
    let ua_map_init = false;
    defer if (ua_map_init) JS_FreeValue(ctx, ua_map);

    let st = VarResolverState{
        ctx: ctx,
        global_obj: global_obj,
        alloc: alloc,
        computed_map: computed_map,
        element: el_ref,
        inh_snap: inh_snap,
        has_inh_snap: has_inh_snap,
        prev_layer_snap: prev_layer_snap,
        has_prev_layer_snap: has_prev_layer_snap,
        prev_rule_snap: prev_rule_snap,
        has_prev_rule_snap: has_prev_rule_snap,
        custom_raw: ManagedStringMap<[]const u8>.init(alloc),
        resolved_custom: ManagedStringMap<[]const u8>.init(alloc),
        cycled_custom: ManagedStringMap<u8>.init(alloc),
        visiting_set: ManagedStringMap<u8>.init(alloc),
        visiting_stack: ManagedVec<[]const u8>.init(alloc),
        track_visited: false,
        visited_custom_for_prop: ManagedVec<VisitedCustomProp>.init(alloc),
        attr_tainted_custom: ManagedStringMap<u8>.init(alloc),
        font_rel_custom: ManagedStringMap<u8>.init(alloc),
        funcs_loaded: false,
        func_scopes: ManagedVec<ManagedStringMap<RwCssFuncDef> >.init(alloc),
        func_frames: ManagedVec<RwFuncStackFrame>.init(alloc),
        func_frame_limit: null,
        active_funcs: ManagedStringMap<u8>.init(alloc),
        skip_own_shadow: false,
        cur_prop_name: "",
        cur_random_idx: 0,
        defer_random: false,
        random_in_func_typed: false,
        random_invoc_id: 0,
    };
    {
        const t_props = rwGetPropStr(ctx, computed_map, "_attrTaintedProps");
        defer JS_FreeValue(ctx, t_props);
        if (JS_IsArray(t_props)) {
            const tlen = rwGetArrayLen(ctx, t_props);
            let ti: u32 = 0;
            while (ti < tlen) : (ti += 1) {
                const tv = JS_GetPropertyUint32(ctx, t_props, ti);
                const ts = rwToStringOrEmpty(ctx, alloc, tv);
                JS_FreeValue(ctx, tv);
                if (ts.len > 0) st.attr_tainted_custom.put(ts, 1) catch {};
            }
        }
    }
    {
        const fr_props = rwGetPropStr(ctx, computed_map, "_fontRelCustomProps");
        defer JS_FreeValue(ctx, fr_props);
        if (JS_IsArray(fr_props)) {
            const flen = rwGetArrayLen(ctx, fr_props);
            let fi: u32 = 0;
            while (fi < flen) : (fi += 1) {
                const fv = JS_GetPropertyUint32(ctx, fr_props, fi);
                const fs = rwToStringOrEmpty(ctx, alloc, fv);
                JS_FreeValue(ctx, fv);
                if (fs.len > 0) st.font_rel_custom.put(fs, 1) catch {};
            }
        }
    }

    const EntryItem = struct {
        key: []const u8,
        str_val: []const u8,
        is_str: bool,
    };
    let items = ManagedVec<EntryItem>.init(alloc);

    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const pair = JS_GetPropertyUint32(ctx, entries, i);
        defer JS_FreeValue(ctx, pair);
        const k_v = JS_GetPropertyUint32(ctx, pair, 0);
        const v_v = JS_GetPropertyUint32(ctx, pair, 1);
        defer JS_FreeValue(ctx, k_v);
        defer JS_FreeValue(ctx, v_v);
        const key_s = rwToStringOrEmpty(ctx, alloc, k_v);
        const is_str = v_v.tag == JS_TAG_STRING;
        const val_s = if (is_str) (rwToAllocStr(ctx, alloc, v_v) ?? "") else "";
        if (rwStartsWith(key_s, "--") && key_s.len > 2 && is_str) {
            st.custom_raw.put(key_s, val_s) catch {};
        }
        items.push(EntryItem{ key: key_s, str_val: val_s, is_str: is_str }) catch {};
    }

    // Pass 1: Resolve custom properties
    for (item of items.items) {
        if (rwStartsWith(item.key, "--") && item.key.len > 2) {
            const had_subst = item.is_str && rwHasVarOrEnvCall(item.str_val);
            const res = rwResolveCustomProp(&st, item.key, 0);
            const prop_visit_key = unsafe { std.fmt.allocPrint(alloc, "prop:{s}", .{item.key}) } catch "";
            if (res == null || (prop_visit_key.len > 0 && st.cycled_custom.contains(prop_visit_key))) {
                rwMapDelete(ctx, computed_map, item.key);
                * = st.resolved_custom.remove(item.key);
            } else if (had_subst && rwIsCssWideKeyword(res.?)) {
                const kw = rwTrim(res.?);
                let is_init = rwEqlIgnoreCase(kw, "initial");
                let is_inh = rwEqlIgnoreCase(kw, "inherit");
                const is_rl = rwEqlIgnoreCase(kw, "revert-layer");
                const is_rr = rwEqlIgnoreCase(kw, "revert-rule");
                if (rwEqlIgnoreCase(kw, "unset") || rwEqlIgnoreCase(kw, "revert")) {
                    const reg = rwGetRegisteredProp(ctx, global_obj, item.key);
                    defer JS_FreeValue(ctx, reg);
                    let reg_inh = true;
                    if (rwIsValidObj(reg)) {
                        const inh_v = rwGetPropStr(ctx, reg, "inherits");
                        if (inh_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, inh_v) == 0) {
                            reg_inh = false;
                        }
                        JS_FreeValue(ctx, inh_v);
                    }
                    if (reg_inh) {
                        is_inh = true;
                    } else {
                        is_init = true;
                    }
                }
                if (is_rl || is_rr) {
                    const snap = if (is_rr) prev_rule_snap else prev_layer_snap;
                    const has_snap = if (is_rr) has_prev_rule_snap else has_prev_layer_snap;
                    if (has_snap && rwMapHas(ctx, snap, item.key)) {
                        const pv = rwMapGet(ctx, snap, item.key);
                        defer JS_FreeValue(ctx, pv);
                        rwMapSetVal(ctx, computed_map, item.key, pv);
                        if (pv.tag == JS_TAG_STRING) {
                            if (pvs := rwToAllocStr(ctx, alloc, pv)) {
                                st.resolved_custom.put(item.key, pvs) catch {};
                            }
                        } else {
                            * = st.resolved_custom.remove(item.key);
                        }
                    } else {
                        const reg = rwGetRegisteredProp(ctx, global_obj, item.key);
                        defer JS_FreeValue(ctx, reg);
                        let reg_inh = true;
                        if (rwIsValidObj(reg)) {
                            const inh_v = rwGetPropStr(ctx, reg, "inherits");
                            if (inh_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, inh_v) == 0) {
                                reg_inh = false;
                            }
                            JS_FreeValue(ctx, inh_v);
                        }
                        if (reg_inh && has_inh_snap && rwMapHas(ctx, inh_snap, item.key)) {
                            const iv = rwMapGet(ctx, inh_snap, item.key);
                            defer JS_FreeValue(ctx, iv);
                            rwMapSetVal(ctx, computed_map, item.key, iv);
                            if (iv.tag == JS_TAG_STRING) {
                                if (ivs := rwToAllocStr(ctx, alloc, iv)) {
                                    st.resolved_custom.put(item.key, ivs) catch {};
                                }
                            } else {
                                * = st.resolved_custom.remove(item.key);
                            }
                        } else {
                            rwMapDelete(ctx, computed_map, item.key);
                            * = st.resolved_custom.remove(item.key);
                        }
                    }
                } else if (is_inh) {
                    if (has_inh_snap && rwMapHas(ctx, inh_snap, item.key)) {
                        const iv = rwMapGet(ctx, inh_snap, item.key);
                        defer JS_FreeValue(ctx, iv);
                        rwMapSetVal(ctx, computed_map, item.key, iv);
                        if (iv.tag == JS_TAG_STRING) {
                            if (ivs := rwToAllocStr(ctx, alloc, iv)) {
                                st.resolved_custom.put(item.key, ivs) catch {};
                            }
                        } else {
                            * = st.resolved_custom.remove(item.key);
                        }
                    } else {
                        rwMapDelete(ctx, computed_map, item.key);
                        * = st.resolved_custom.remove(item.key);
                    }
                } else if (is_init) {
                    const reg = rwGetRegisteredProp(ctx, global_obj, item.key);
                    defer JS_FreeValue(ctx, reg);
                    let set_reg_init = false;
                    if (rwIsValidObj(reg)) {
                        const iv = rwGetPropStr(ctx, reg, "initialValue");
                        defer JS_FreeValue(ctx, iv);
                        if (!rwIsNullOrUndef(iv)) {
                            const iv_s = rwToStringOrEmpty(ctx, alloc, iv);
                            rwMapSetStr(ctx, computed_map, item.key, iv_s);
                            st.resolved_custom.put(item.key, iv_s) catch {};
                            set_reg_init = true;
                        }
                    }
                    if (!set_reg_init) {
                        rwMapDelete(ctx, computed_map, item.key);
                        * = st.resolved_custom.remove(item.key);
                    }
                } else {
                    rwMapDelete(ctx, computed_map, item.key);
                    * = st.resolved_custom.remove(item.key);
                }
            } else if (had_subst) {
                rwMapSetStr(ctx, computed_map, item.key, res.?);
            }
        }
    }

    const exp_fn = rwGetPropStr(ctx, global_obj, "__capsurf_expandShorthand");
    defer JS_FreeValue(ctx, exp_fn);
    const has_exp_fn = JS_IsFunction(ctx, exp_fn);

    const var_seq_map = rwGetPropStr(ctx, computed_map, "_varDeclSeq");
    defer JS_FreeValue(ctx, var_seq_map);
    const has_var_seq = rwIsValidObj(var_seq_map);
    const imp_keys_set = rwGetPropStr(ctx, computed_map, "_importantKeys");
    defer JS_FreeValue(ctx, imp_keys_set);
    const has_imp_keys = rwIsValidObj(imp_keys_set);

    let restored_from_shorthand = ManagedStringMap<u8>.init(alloc);

    // Pass 2: Resolve standard properties
    for (item of items.items) {
        if (!rwStartsWith(item.key, "--") && item.is_str && rwHasVarOrEnvCall(item.str_val)) {
            if (restored_from_shorthand.contains(item.key)) continue;
            const is_font_size = rwEqlIgnoreCase(item.key, "font-size");
            const is_overflow = rwIsOverflowProp(item.key);
            if (is_font_size || is_overflow) {
                st.visited_custom_for_prop.items.len = 0;
                st.track_visited = true;
            }
            let prop_tainted = false;
            st.cur_prop_name = item.key;
            st.cur_random_idx = 0;
            const res_opt = rwSubstituteStrTainted(&st, item.str_val, 0, &prop_tainted);
            st.track_visited = false;
            let invalid = false;
            if (res_opt == null) {
                invalid = true;
            } else {
                if (prop_tainted) {
                    if (rwIsUrlOrImageSetFunc(item.str_val) || rwIsUrlOrImageSetFunc(res_opt.?)) {
                        // Only allow if attr() was outside url/image-set AND produced no url/image-set (e.g. url(...), linear-gradient(...))
                        if (rwIsUrlOrImageSetFunc(res_opt.?) && (rwIndexOfIgnoreCase(item.str_val, "image-set(") != null || rwIndexOfIgnoreCase(item.str_val, "src(") != null || rwIndexOfIgnoreCase(item.str_val, "image(") != null || rwIndexOfIgnoreCase(item.str_val, "url(") == null || rwIndexOfIgnoreCase(item.str_val, "if(") != null || rwIndexOfIgnoreCase(item.str_val, "var(") != null || rwIndexOfIgnoreCase(item.str_val, "type(*)") != null || rwIndexOfIgnoreCase(item.str_val, "type(<url>)") != null)) {
                            invalid = true;
                        }
                    }
                }
                if (is_font_size) {
                    for (vc of st.visited_custom_for_prop.items) {
                        const reg = rwGetRegisteredProp(ctx, global_obj, vc.name);
                        defer JS_FreeValue(ctx, reg);
                        if (rwIsValidObj(reg)) {
                            const syn = rwGetStrProp(ctx, alloc, reg, "syntax") ?? "*";
                            if (rwIndexOfIgnoreCase(syn, "<length>") != null || rwIndexOfIgnoreCase(syn, "<length-percentage>") != null || rwIndexOf(syn, "*") != null) {
                                if (rwHasFontRelativeUnit(vc.val) || st.font_rel_custom.contains(vc.name)) {
                                    invalid = true;
                                    break;
                                }
                            }
                        }
                    }
                }
                if (is_overflow && !invalid && rwIndexOfIgnoreCase(item.str_val, "if(") != null) {
                    for (vc of st.visited_custom_for_prop.items) {
                        if (rwHasViewportUnit(vc.val) || rwCustomPropDependsOnViewport(&st, vc.name, 0)) {
                            invalid = true;
                            break;
                        }
                    }
                }
                if (!invalid) {
                    if (rwIsCssWideKeyword(res_opt.?)) {
                        const kw = rwTrim(res_opt.?);
                        const is_rl = rwEqlIgnoreCase(kw, "revert-layer");
                        const is_rr = rwEqlIgnoreCase(kw, "revert-rule");
                        if (is_rl || is_rr) {
                            const snap = if (is_rr) prev_rule_snap else prev_layer_snap;
                            const has_snap = if (is_rr) has_prev_rule_snap else has_prev_layer_snap;
                            if (has_snap && rwMapHas(ctx, snap, item.key)) {
                                const pv = rwMapGet(ctx, snap, item.key);
                                let restored_str_opt: ([]const u8)? = null;
                                let restored_ok = false;
                                if (pv.tag == JS_TAG_STRING) {
                                    const pv_s = rwToAllocStr(ctx, alloc, pv) ?? "";
                                    if (rwHasVarOrEnvCall(pv_s)) {
                                        if (pv_sub := rwSubstituteStr(&st, pv_s, 0)) {
                                            rwMapSetStr(ctx, computed_map, item.key, pv_sub);
                                            restored_str_opt = pv_sub;
                                            restored_ok = true;
                                        } else {
                                            invalid = true;
                                        }
                                    } else {
                                        rwMapSetVal(ctx, computed_map, item.key, pv);
                                        restored_str_opt = pv_s;
                                        restored_ok = true;
                                    }
                                } else {
                                    rwMapSetVal(ctx, computed_map, item.key, pv);
                                    restored_ok = true;
                                }
                                JS_FreeValue(ctx, pv);
                                if (restored_ok) {
                                    if (r_str := restored_str_opt) {
                                        if (has_exp_fn) {
                                            const j_k = jsNewString(ctx, item.key);
                                            const j_r = jsNewString(ctx, r_str);
                                            let e_args: [2]JSValue = [j_k, j_r];
                                            const exp = JS_Call(ctx, exp_fn, global_obj, 2, unsafe { @ptrCast(&e_args[0]) });
                                            JS_FreeValue(ctx, j_k);
                                            JS_FreeValue(ctx, j_r);
                                            if (jsIsException(exp)) {
                                                rwClearEx(ctx);
                                            } else {
                                                defer JS_FreeValue(ctx, exp);
                                                if (JS_IsArray(exp)) {
                                                    const elen = rwGetArrayLen(ctx, exp);
                                                    let ei: u32 = 0;
                                                    while (ei < elen) : (ei += 1) {
                                                        const pair = JS_GetPropertyUint32(ctx, exp, ei);
                                                        defer JS_FreeValue(ctx, pair);
                                                        if (!rwIsValidObj(pair)) continue;
                                                        const p0 = JS_GetPropertyUint32(ctx, pair, 0);
                                                        const p1 = JS_GetPropertyUint32(ctx, pair, 1);
                                                        defer JS_FreeValue(ctx, p0);
                                                        defer JS_FreeValue(ctx, p1);
                                                        if (JS_ToBool(ctx, p0) > 0 && p1.tag != JS_TAG_UNDEFINED) {
                                                            const pk = rwToStringOrEmpty(ctx, alloc, p0);
                                                            let can_overwrite = !rwMapHas(ctx, computed_map, pk);
                                                            if (!can_overwrite) {
                                                                const cur_v = rwMapGet(ctx, computed_map, pk);
                                                                if (cur_v.tag == JS_TAG_STRING) {
                                                                    const cur_s = rwToAllocStr(ctx, alloc, cur_v) ?? "";
                                                                    if (std.mem.eql(u8, cur_s, item.str_val)) {
                                                                        can_overwrite = true;
                                                                    }
                                                                }
                                                                JS_FreeValue(ctx, cur_v);
                                                            }
                                                            if (can_overwrite) {
                                                                const pval = rwToStringOrEmpty(ctx, alloc, p1);
                                                                rwMapSetStr(ctx, computed_map, pk, pval);
                                                                restored_from_shorthand.put(unsafe { alloc.dupe(u8, pk) } catch pk, 1) catch {};
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                    continue;
                                }
                            } else {
                                invalid = true;
                            }
                        } else if (rwEqlIgnoreCase(kw, "inherit") || (rwEqlIgnoreCase(kw, "unset") && rwIsInheritedCssProp(item.key))) {
                            if (has_inh_snap && rwMapHas(ctx, inh_snap, item.key)) {
                                const iv = rwMapGet(ctx, inh_snap, item.key);
                                rwMapSetVal(ctx, computed_map, item.key, iv);
                                JS_FreeValue(ctx, iv);
                                continue;
                            }
                            if (rwEqlIgnoreCase(item.key, "color")) {
                                rwMapSetStr(ctx, computed_map, item.key, "rgb(0, 0, 0)");
                            } else if (rwEqlIgnoreCase(item.key, "font-style")) {
                                rwMapSetStr(ctx, computed_map, item.key, "normal");
                            } else if (rwEqlIgnoreCase(item.key, "font-weight")) {
                                rwMapSetStr(ctx, computed_map, item.key, "400");
                            } else if (rwEqlIgnoreCase(item.key, "direction")) {
                                rwMapSetStr(ctx, computed_map, item.key, "ltr");
                            } else {
                                rwMapDelete(ctx, computed_map, item.key);
                            }
                            continue;
                        } else if (rwEqlIgnoreCase(kw, "initial") || (rwEqlIgnoreCase(kw, "unset") && !rwIsInheritedCssProp(item.key))) {
                            if (rwEqlIgnoreCase(item.key, "color")) {
                                rwMapSetStr(ctx, computed_map, item.key, "rgb(0, 0, 0)");
                            } else if (rwEqlIgnoreCase(item.key, "font-style")) {
                                rwMapSetStr(ctx, computed_map, item.key, "normal");
                            } else if (rwEqlIgnoreCase(item.key, "font-weight")) {
                                rwMapSetStr(ctx, computed_map, item.key, "400");
                            } else if (rwEqlIgnoreCase(item.key, "display")) {
                                rwMapSetStr(ctx, computed_map, item.key, "inline");
                            } else if (rwEqlIgnoreCase(item.key, "direction")) {
                                rwMapSetStr(ctx, computed_map, item.key, "ltr");
                            } else {
                                rwMapDelete(ctx, computed_map, item.key);
                            }
                            continue;
                        } else if (rwEqlIgnoreCase(kw, "revert")) {
                            if (!ua_map_init && rwIsValidObj(el_ref)) {
                                ua_map_init = true;
                                ua_map = rwNewJsMap(ctx, global_obj, null);
                                if (rwIsValidObj(ua_map)) {
                                    rwApplyHtml5UaMapDefaults(ctx, alloc, el_ref, ua_map, computed_map);
                                    const ua_css = rwGetStrProp(ctx, alloc, global_obj, "__capsurf_tty_ua_css_text") ?? "";
                                    if (ua_css.len > 0) {
                                        const j_ua = jsNewString(ctx, ua_css);
                                        rwParseCssRulesInto(ctx, global_obj, el_ref, j_ua, ua_map, "", null);
                                        JS_FreeValue(ctx, j_ua);
                                    }
                                }
                            }
                            if (rwIsValidObj(ua_map) && rwMapHas(ctx, ua_map, item.key)) {
                                const ua_val = rwTrim(rwMapGetStr(ctx, alloc, ua_map, item.key) ?? "");
                                const ua_low = rwToLowerAlloc(alloc, ua_val);
                                if (ua_val.len > 0 && !std.mem.eql(u8, ua_low, "unset") && !std.mem.eql(u8, ua_low, "revert") && !std.mem.eql(u8, ua_low, "initial")) {
                                    if (std.mem.eql(u8, ua_low, "inherit")) {
                                        if (has_inh_snap && rwMapHas(ctx, inh_snap, item.key)) {
                                            const iv = rwMapGet(ctx, inh_snap, item.key);
                                            rwMapSetVal(ctx, computed_map, item.key, iv);
                                            JS_FreeValue(ctx, iv);
                                            continue;
                                        }
                                        invalid = true;
                                    } else {
                                        rwMapSetStr(ctx, computed_map, item.key, ua_val);
                                        continue;
                                    }
                                } else {
                                    invalid = true;
                                }
                            } else if (std.mem.eql(u8, item.key, "margin") && rwIsValidObj(ua_map)) {
                                const m_lhs: [4][]const u8 = ["margin-top", "margin-right", "margin-bottom", "margin-left"];
                                for (mk of m_lhs) {
                                    if (rwMapHas(ctx, ua_map, mk)) {
                                        const uv = rwTrim(rwMapGetStr(ctx, alloc, ua_map, mk) ?? "");
                                        if (uv.len > 0) {
                                            rwMapSetStr(ctx, computed_map, mk, uv);
                                            restored_from_shorthand.put(unsafe { alloc.dupe(u8, mk) } catch mk, 1) catch {};
                                        }
                                    }
                                }
                                rwMapDelete(ctx, computed_map, item.key);
                                continue;
                            } else {
                                invalid = true;
                            }
                        } else {
                            invalid = true;
                        }
                    } else if (rwIsStandardComputedLonghand(item.key)) {
                        if (!rwHasMathOrSiblingOrAttrFn(res_opt.?)) {
                            if (!rwCssSupports2(ctx, global_obj, item.key, res_opt.?)) {
                                invalid = true;
                            }
                        } else if (rwIsAttrMathFn(res_opt.?)) {
                            if (rwEqlIgnoreCase(item.key, "font-style")) {
                                invalid = true;
                            } else if (rwEqlIgnoreCase(item.key, "width") || rwEqlIgnoreCase(item.key, "height") ||
                                rwEqlIgnoreCase(item.key, "min-width") || rwEqlIgnoreCase(item.key, "max-width") ||
                                rwEqlIgnoreCase(item.key, "min-height") || rwEqlIgnoreCase(item.key, "max-height") ||
                                rwEqlIgnoreCase(item.key, "font-size")) {
                                if (mres := rwEvalCssMathFull(alloc, res_opt.?, 16.0, 1.0, 1.0)) {
                                    if (mres.unit == .none && !mres.has_px && !mres.has_pct) {
                                        invalid = true;
                                    }
                                }
                            }
                        }
                    }
                }
            }

            if (invalid) {
                if (rwIsInheritedCssProp(item.key) && has_inh_snap && rwMapHas(ctx, inh_snap, item.key)) {
                    const iv = rwMapGet(ctx, inh_snap, item.key);
                    rwMapSetVal(ctx, computed_map, item.key, iv);
                    JS_FreeValue(ctx, iv);
                } else if (rwEqlIgnoreCase(item.key, "background-color")) {
                    rwMapSetStr(ctx, computed_map, item.key, "rgba(0, 0, 0, 0)");
                } else if (rwEqlIgnoreCase(item.key, "width") && rwIndexOfIgnoreCase(item.str_val, "attr(") != null) {
                    rwMapSetStr(ctx, computed_map, item.key, "auto");
                } else {
                    rwMapDelete(ctx, computed_map, item.key);
                }
            } else {
                let res = res_opt.?;
                if (rwEqlIgnoreCase(item.key, "width") && rwIndexOfIgnoreCase(item.str_val, "attr(") != null) {
                    if (nu := rwParseAttrNumAndUnit(res)) {
                        if (fv := std.fmt.parseFloat(f64, nu.num) catch null) {
                            if (std.math.isFinite(fv)) {
                                let fs_px: f64 = 16.0;
                                if (fs_s := rwMapGetStr(ctx, alloc, computed_map, "font-size")) {
                                    if (fs_nu := rwParseAttrNumAndUnit(fs_s)) {
                                        if (rwEqlIgnoreCase(fs_nu.unit, "px")) {
                                            if (fsv := std.fmt.parseFloat(f64, fs_nu.num) catch null) {
                                                if (std.math.isFinite(fsv) && fsv > 0.0) fs_px = fsv;
                                            }
                                        }
                                    }
                                }
                                if (rwEqlIgnoreCase(nu.unit, "cap")) {
                                    const q_px = @round(fv * fs_px * 0.8 * 64.0) / 64.0;
                                    if (ps := rwFormatFixed4Trim(alloc, q_px)) {
                                        res = unsafe { std.fmt.allocPrint(alloc, "{s}px", .{ps}) } catch res;
                                    }
                                } else if (rwEqlIgnoreCase(nu.unit, "rlh")) {
                                    const q_px = fv * 22.0;
                                    if (ps := rwFormatFixed4Trim(alloc, q_px)) {
                                        res = unsafe { std.fmt.allocPrint(alloc, "{s}px", .{ps}) } catch res;
                                    }
                                } else if (rwEqlIgnoreCase(nu.unit, "lh")) {
                                    const lh_cur = rwTrim(rwMapGetStr(ctx, alloc, computed_map, "line-height") ?? "");
                                    if (lh_cur.len == 0 || rwEqlIgnoreCase(lh_cur, "normal")) {
                                        const q_px = fv * 22.0 * (fs_px / 16.0);
                                        if (ps := rwFormatFixed4Trim(alloc, q_px)) {
                                            res = unsafe { std.fmt.allocPrint(alloc, "{s}px", .{ps}) } catch res;
                                        }
                                    }
                                }
                            }
                        }
                    }
                    * = JS_SetPropertyStr(ctx, computed_map, "_attrResolvedWidth", jsBool(true));
                }
                if (rwIndexOfIgnoreCase(res, "url(") != null &&
                    (rwEqlIgnoreCase(item.key, "background-image") || rwEqlIgnoreCase(item.key, "background") ||
                     rwEqlIgnoreCase(item.key, "cursor") || rwEqlIgnoreCase(item.key, "list-style-image") ||
                     rwEqlIgnoreCase(item.key, "list-style") || rwEqlIgnoreCase(item.key, "mask-image") ||
                     rwEqlIgnoreCase(item.key, "mask") || rwEqlIgnoreCase(item.key, "border-image-source") ||
                     rwEqlIgnoreCase(item.key, "border-image") || rwEqlIgnoreCase(item.key, "content") ||
                     rwEqlIgnoreCase(item.key, "shape-outside") || rwEqlIgnoreCase(item.key, "clip-path")))
                {
                    const res_url_fn = rwGetPropStr(ctx, global_obj, "__capsurf_resolveUrlsInCssText");
                    defer JS_FreeValue(ctx, res_url_fn);
                    if (JS_IsFunction(ctx, res_url_fn)) {
                        let base_u: []const u8 = rwGetStrProp(ctx, alloc, computed_map, "_linkVarSheetHref") ?? "";
                        if (base_u.len > 0 && !rwStartsWithIgnoreCase(base_u, "http://") && !rwStartsWithIgnoreCase(base_u, "https://")) {
                            let doc_base: []const u8 = "";
                            if (rwIsValidObj(el_ref)) {
                                const od0 = rwGetPropStr(ctx, el_ref, "ownerDocument");
                                defer JS_FreeValue(ctx, od0);
                                if (b0 := rwGetStrProp(ctx, alloc, od0, "baseURI")) {
                                    if (b0.len > 0 && !rwEqlIgnoreCase(b0, "about:blank")) doc_base = b0;
                                }
                            }
                            if (doc_base.len == 0) {
                                const doc_b = rwGetPropStr(ctx, global_obj, "document");
                                defer JS_FreeValue(ctx, doc_b);
                                if (b1 := rwGetStrProp(ctx, alloc, doc_b, "baseURI")) {
                                    if (b1.len > 0 && !rwEqlIgnoreCase(b1, "about:blank")) doc_base = b1;
                                }
                            }
                            if (doc_base.len == 0) {
                                const loc_b = rwGetPropStr(ctx, global_obj, "location");
                                defer JS_FreeValue(ctx, loc_b);
                                if (b2 := rwGetStrProp(ctx, alloc, loc_b, "href")) {
                                    if (b2.len > 0 && !rwEqlIgnoreCase(b2, "about:blank")) doc_base = b2;
                                }
                            }
                            if (doc_base.len > 0) {
                                const url_c = rwGetPropStr(ctx, global_obj, "URL");
                                defer JS_FreeValue(ctx, url_c);
                                if (JS_IsFunction(ctx, url_c)) {
                                    const j_bu = jsNewString(ctx, base_u);
                                    const j_db = jsNewString(ctx, doc_base);
                                    defer JS_FreeValue(ctx, j_bu);
                                    defer JS_FreeValue(ctx, j_db);
                                    let b_args: [2]JSValue = [j_bu, j_db];
                                    const uo = unsafe { JS_CallConstructor(ctx, url_c, 2, @ptrCast(&b_args[0])) };
                                    if (jsIsException(uo)) {
                                        rwClearEx(ctx);
                                    } else {
                                        defer JS_FreeValue(ctx, uo);
                                        if (abs_h := rwGetStrProp(ctx, alloc, uo, "href")) {
                                            if (abs_h.len > 0) base_u = abs_h;
                                        }
                                    }
                                }
                            }
                        }
                        if (base_u.len == 0 && rwIsValidObj(el_ref)) {
                            const od = rwGetPropStr(ctx, el_ref, "ownerDocument");
                            defer JS_FreeValue(ctx, od);
                            if (b1 := rwGetStrProp(ctx, alloc, od, "baseURI")) {
                                if (b1.len > 0 && !rwEqlIgnoreCase(b1, "about:blank")) base_u = b1;
                            }
                        }
                        if (base_u.len == 0) {
                            const doc_u = rwGetPropStr(ctx, global_obj, "document");
                            defer JS_FreeValue(ctx, doc_u);
                            if (b2 := rwGetStrProp(ctx, alloc, doc_u, "baseURI")) {
                                if (b2.len > 0 && !rwEqlIgnoreCase(b2, "about:blank")) base_u = b2;
                            }
                        }
                        if (base_u.len == 0) {
                            const loc_u = rwGetPropStr(ctx, global_obj, "location");
                            defer JS_FreeValue(ctx, loc_u);
                            if (b3 := rwGetStrProp(ctx, alloc, loc_u, "href")) {
                                if (b3.len > 0 && !rwEqlIgnoreCase(b3, "about:blank")) base_u = b3;
                            }
                        }
                        if (base_u.len > 0) {
                            const j_res_u = jsNewString(ctx, res);
                            const j_base_u = jsNewString(ctx, base_u);
                            defer JS_FreeValue(ctx, j_res_u);
                            defer JS_FreeValue(ctx, j_base_u);
                            let u_args: [2]JSValue = [j_res_u, j_base_u];
                            const out_u = JS_Call(ctx, res_url_fn, global_obj, 2, unsafe { @ptrCast(&u_args[0]) });
                            defer JS_FreeValue(ctx, out_u);
                            if (jsIsException(out_u)) {
                                rwClearEx(ctx);
                            } else if (resolved_u := rwToAllocStr(ctx, alloc, out_u)) {
                                if (resolved_u.len > 0) res = resolved_u;
                            }
                        }
                    }
                }
                rwMapSetStr(ctx, computed_map, item.key, res);
                if (has_exp_fn) {
                    const j_k = jsNewString(ctx, item.key);
                    const j_r = jsNewString(ctx, res);
                    let args: [2]JSValue = [j_k, j_r];
                    const exp = JS_Call(ctx, exp_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
                    JS_FreeValue(ctx, j_k);
                    JS_FreeValue(ctx, j_r);
                    if (jsIsException(exp)) {
                        rwClearEx(ctx);
                    } else {
                        defer JS_FreeValue(ctx, exp);
                        if (JS_IsArray(exp)) {
                            const sh_seq = if (has_var_seq) rwGetIntProp(ctx, var_seq_map, rwDupeZ(alloc, item.key).ptr, 0) else 0;
                            const sh_imp = has_imp_keys && rwSetHasStr(ctx, imp_keys_set, item.key);
                            const elen = rwGetArrayLen(ctx, exp);
                            let ei: u32 = 0;
                            while (ei < elen) : (ei += 1) {
                                const pair = JS_GetPropertyUint32(ctx, exp, ei);
                                defer JS_FreeValue(ctx, pair);
                                if (!rwIsValidObj(pair)) continue;
                                const p0 = JS_GetPropertyUint32(ctx, pair, 0);
                                const p1 = JS_GetPropertyUint32(ctx, pair, 1);
                                defer JS_FreeValue(ctx, p0);
                                defer JS_FreeValue(ctx, p1);
                                if (JS_ToBool(ctx, p0) > 0 && p1.tag != JS_TAG_UNDEFINED) {
                                    const pk = rwToStringOrEmpty(ctx, alloc, p0);
                                    const pk_imp = has_imp_keys && rwSetHasStr(ctx, imp_keys_set, pk);
                                    if (pk_imp && !sh_imp) continue;
                                    const pk_kz = if (has_var_seq) rwDupeZ(alloc, pk) else rwDupeZ(alloc, "");
                                    const pk_seq = if (has_var_seq) rwGetIntProp(ctx, var_seq_map, pk_kz.ptr, 0) else 0;
                                    if (!rwMapHas(ctx, computed_map, pk) || (sh_imp && !pk_imp) || (sh_seq > 0 && sh_seq > pk_seq)) {
                                        const pv = rwToStringOrEmpty(ctx, alloc, p1);
                                        rwMapSetStr(ctx, computed_map, pk, pv);
                                        if (sh_imp && has_imp_keys) {
                                            rwSetAddStr(ctx, imp_keys_set, pk);
                                        }
                                        if (has_var_seq && sh_seq > 0) {
                                            * = JS_SetPropertyStr(ctx, var_seq_map, pk_kz.ptr, jsInt(sh_seq));
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

// =========================================================================
// 8. collectElementOwnDeclarations
// =========================================================================

fn rwStyleNodeMediaMatches(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, sn: JSValue): bool {
    const media_raw = rwTrim(rwGetAttribute(ctx, alloc, sn, "media") ?? "");
    if (media_raw.len == 0) return true;
    let start: usize = 0;
    let mi: usize = 0;
    while (mi <= media_raw.len) : (mi += 1) {
        if (mi == media_raw.len || media_raw[mi] == ',') {
            const mq = rwToLowerAlloc(alloc, rwTrim(media_raw[start..mi]));
            start = mi + 1;
            if (mq.len == 0) continue;
            if (std.mem.eql(u8, mq, "print") || std.mem.eql(u8, mq, "only print") || std.mem.eql(u8, mq, "speech") || std.mem.eql(u8, mq, "not screen") || std.mem.eql(u8, mq, "not all")) continue;
            if (rwIndexOf(mq, "print") != null && !rwStartsWith(mq, "not print") && rwIndexOf(mq, "screen") == null && rwIndexOf(mq, "all") == null) continue;
            if (rwEvaluateMediaQuery(ctx, global_obj, mq)) {
                return true;
            }
        }
    }
    return false;
}

fn rwScanScopeCssNode(c: *JSContext, g: JSValue, a: std.mem.Allocator, nd: JSValue, out_list: *ManagedVec<[]const u8>) {
    if (!rwIsValidObj(nd)) return;
    const tg = rwGetTagLower(c, a, nd);
    if (std.mem.eql(u8, tg, "style")) {
        if (!rwStyleNodeMediaMatches(c, g, a, nd)) {
            return;
        }
        const sh = rwGetPropStr(c, nd, "_sheet");
        defer JS_FreeValue(c, sh);
        const sh_dis = rwIsValidObj(sh) && rwGetBoolProp(c, sh, "disabled", false);
        if (!sh_dis) {
            if (rwIsValidObj(sh) && rwHasMethod(c, sh, "_syncFromOwner")) {
                const r = rwCallMethod0(c, sh, "_syncFromOwner");
                JS_FreeValue(c, r);
            }
            let txt: []const u8 = "";
            if (rwIsValidObj(sh)) {
                const has_mut = rwGetBoolProp(c, sh, "_hasCssomMutation", false);
                const ct = rwGetPropStr(c, sh, "_cascadeCssText");
                defer JS_FreeValue(c, ct);
                if (ct.tag == JS_TAG_STRING) {
                    const ct_s = rwToAllocStr(c, a, ct) ?? "";
                    if (has_mut || ct_s.len > 0) {
                        txt = ct_s;
                    } else {
                        txt = rwGetStrProp(c, a, nd, "textContent") ?? "";
                    }
                } else {
                    txt = rwGetStrProp(c, a, nd, "textContent") ?? "";
                }
            } else {
                txt = rwGetStrProp(c, a, nd, "textContent") ?? "";
            }
            if (txt.len > 0) out_list.push(txt) catch {};
        }
    } else if (std.mem.eql(u8, tg, "link")) {
        const rel_s = rwGetAttribute(c, a, nd, "rel") ?? "";
        if (rwHasRelStylesheet(rel_s) && rwStyleNodeMediaMatches(c, g, a, nd)) {
            const sh = rwGetPropStr(c, nd, "sheet");
            defer JS_FreeValue(c, sh);
            if (rwIsValidObj(sh) && !rwGetBoolProp(c, sh, "disabled", false)) {
                if (rwHasMethod(c, sh, "_syncFromOwner")) {
                    const r = rwCallMethod0(c, sh, "_syncFromOwner");
                    JS_FreeValue(c, r);
                }
                let ct = rwGetStrProp(c, a, sh, "_cascadeCssText") ?? "";
                if (ct.len == 0 && rwHasMethod(c, sh, "_loadLinkSheet")) {
                    const r2 = rwCallMethod0(c, sh, "_loadLinkSheet");
                    JS_FreeValue(c, r2);
                    ct = rwGetStrProp(c, a, sh, "_cascadeCssText") ?? "";
                }
                if (ct.len > 0) out_list.push(ct) catch {};
            }
        }
    }
    const cnodes = rwGetPropStr(c, nd, "childNodes");
    defer JS_FreeValue(c, cnodes);
    if (rwIsValidObj(cnodes)) {
        const clen = rwGetArrayLen(c, cnodes);
        let ci: u32 = 0;
        while (ci < clen) : (ci += 1) {
            const child = JS_GetPropertyUint32(c, cnodes, ci);
            rwScanScopeCssNode(c, g, a, child, out_list);
            JS_FreeValue(c, child);
        }
    }
}

fn rwCollectScopeCssText(ctx_raw: *JSContext!, global_obj: JSValue, alloc: std.mem.Allocator, sc: JSValue): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (!rwIsValidObj(sc)) return "";
    let texts = ManagedVec<[]const u8>.init(alloc);

    if (rwGetIntProp(ctx, sc, "nodeType", 0) == 11) {
        rwScanScopeCssNode(ctx, global_obj, alloc, sc, &texts);
    } else {
        const hd = rwGetPropStr(ctx, sc, "head");
        if (rwIsValidObj(hd)) rwScanScopeCssNode(ctx, global_obj, alloc, hd, &texts);
        JS_FreeValue(ctx, hd);
        const bd = rwGetPropStr(ctx, sc, "body");
        if (rwIsValidObj(bd)) rwScanScopeCssNode(ctx, global_obj, alloc, bd, &texts);
        JS_FreeValue(ctx, bd);
    }

    const adopted = rwGetPropStr(ctx, sc, "adoptedStyleSheets");
    defer JS_FreeValue(ctx, adopted);
    if (JS_IsArray(adopted)) {
        const alen = rwGetArrayLen(ctx, adopted);
        if (alen > 0) {
            const seen = rwNewJsSet(ctx, global_obj, null);
            defer JS_FreeValue(ctx, seen);
            let dedup = ManagedVec<JSValue>.init(alloc);
            let ai: i64 = @as(i64, alen) - 1;
            while (ai >= 0) : (ai -= 1) {
                const sh = JS_GetPropertyUint32(ctx, adopted, @intCast(ai));
                if (!rwIsValidObj(sh) || rwSetHas(ctx, seen, sh)) {
                    JS_FreeValue(ctx, sh);
                    continue;
                }
                rwSetAdd(ctx, seen, sh);
                dedup.push(sh) catch { JS_FreeValue(ctx, sh); };
            }
            let di: i64 = @as(i64, dedup.items.len) - 1;
            while (di >= 0) : (di -= 1) {
                const u_di: usize = @intCast(di);
                const sh = dedup.items[u_di];
                if (!rwGetBoolProp(ctx, sh, "disabled", false)) {
                    const ct = rwGetStrProp(ctx, alloc, sh, "_cascadeCssText") ?? "";
                    if (ct.len > 0) texts.push(ct) catch {};
                }
                JS_FreeValue(ctx, sh);
            }
        }
    }

    if (texts.items.len == 0) return "";
    let joined = OwnedBytes.init(alloc);
    let ti: usize = 0;
    while (ti < texts.items.len) : (ti += 1) {
        if (ti > 0) joined.appendByte('\n') catch return "";
        joined.appendSlice(texts.items[ti]) catch return "";
    }
    return joined.toOwnedSlice() catch "";
}

fn rwMatchOwnHostSel(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, element: JSValue, normalized_pseudo: []const u8, sel_str: []const u8): bool {
    const s = rwTrim(sel_str);
    if (!rwStartsWithIgnoreCase(s, ":host")) return false;
    let rest = s[5..];
    let cond_opt: ([]const u8)? = null;
    if (rest.len > 0 && rest[0] == '(') {
        if (close_p := rwFindMatchingParen(rest, 0)) {
            cond_opt = rest[1..close_p];
            rest = rest[close_p + 1 ..];
        } else {
            return false;
        }
    }
    if (rwIndexOf(rest, "::part(") != null) return false;
    if (rest.len > 0 && rwIsWs(rest[0])) return false;

    const tail = rwTrim(rest);
    let tail_pseudo: []const u8 = "";
    let tail_classes: []const u8 = tail;
    if (pe_idx := rwIndexOf(tail, "::")) {
        tail_classes = rwTrim(tail[0..pe_idx]);
        tail_pseudo = rwToLowerAlloc(alloc, rwTrim(tail[pe_idx..]));
    }
    if (!std.mem.eql(u8, tail_pseudo, normalized_pseudo)) return false;

    if (cond := cond_opt) {
        const c_trim = rwTrim(cond);
        if (c_trim.len == 0) return false;
        if (!rwElementMatches(ctx, global_obj, element, c_trim)) return false;
    }
    if (tail_classes.len > 0) {
        const tc_sel = rwJoin2(alloc, "*", tail_classes);
        if (!rwElementMatches(ctx, global_obj, element, tc_sel)) return false;
    }
    return true;
}

fn rwMatchSlottedSelector(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, element: JSValue, normalized_pseudo: []const u8, sel_str: []const u8, slot_el: JSValue): bool {
    const s = rwTrim(sel_str);
    const marker = "::slotted(";
    const sl_idx = rwIndexOfIgnoreCase(s, marker) ?? return false;
    const raw_prefix = s[0..sl_idx];
    const prefix_sel = rwTrim(raw_prefix);
    const open_idx = sl_idx + marker.len - 1;
    const close_p = rwFindMatchingParen(s, open_idx) ?? return false;
    const inner_sel = rwTrim(s[open_idx + 1 .. close_p]);
    const tail = rwTrim(s[close_p + 1 ..]);
    if (inner_sel.len == 0) return false;

    if (prefix_sel.len > 0) {
        let needs_star = false;
        if (raw_prefix.len > 0) {
            const lc = raw_prefix[raw_prefix.len - 1];
            if (lc == '>' || lc == '+' || lc == '~' || rwIsWs(lc)) needs_star = true;
        }
        const slot_test = if (needs_star) rwJoin2(alloc, prefix_sel, " *") else prefix_sel;
        if (!rwElementMatches(ctx, global_obj, slot_el, slot_test)) return false;
    }

    let tail_pseudo: []const u8 = "";
    let tail_classes: []const u8 = tail;
    if (pe_idx := rwIndexOf(tail, "::")) {
        tail_classes = rwTrim(tail[0..pe_idx]);
        tail_pseudo = rwToLowerAlloc(alloc, rwTrim(tail[pe_idx..]));
    }
    if (!std.mem.eql(u8, tail_pseudo, normalized_pseudo)) return false;

    if (tail_classes.len > 0) {
        const tc_sel = rwJoin2(alloc, "*", tail_classes);
        if (!rwElementMatches(ctx, global_obj, element, tc_sel)) return false;
    }

    return rwElementMatches(ctx, global_obj, element, inner_sel);
}

fn rwMatchPartSelector(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    element: JSValue,
    normalized_pseudo: []const u8,
    exposed_parts: JSValue,
    sel_str: []const u8,
    host_el: JSValue,
    scope_node: JSValue,
    require_host_pseudo: bool,
): bool {
    const s = rwTrim(sel_str);
    const marker = "::part(";
    const p_idx = rwIndexOfIgnoreCase(s, marker) ?? return false;
    const host_sel = rwTrim(s[0..p_idx]);
    const after_open = s[p_idx + marker.len ..];
    const close_p = rwIndexOf(after_open, ")") ?? return false;
    const req_raw = rwTrim(after_open[0..close_p]);
    const tail = rwTrim(after_open[close_p + 1 ..]);
    if (req_raw.len == 0) return false;

    if (require_host_pseudo && !std.mem.eql(u8, host_sel, ":host") && !(rwStartsWith(host_sel, ":host(") && rwEndsWith(host_sel, ")"))) {
        return false;
    }

    let ri: usize = 0;
    let has_req = false;
    while (ri < req_raw.len) {
        while (ri < req_raw.len && rwIsWs(req_raw[ri])) : (ri += 1) {}
        const rstart = ri;
        while (ri < req_raw.len && !rwIsWs(req_raw[ri])) : (ri += 1) {}
        if (ri > rstart) {
            has_req = true;
            // Unescape `\x` -> `x`
            const raw_tok = req_raw[rstart..ri];
            let rp_buf = OwnedBytes.init(alloc);
            let k: usize = 0;
            while (k < raw_tok.len) : (k += 1) {
                if (raw_tok[k] == '\\' && k + 1 < raw_tok.len) {
                    k += 1;
                }
                rp_buf.appendByte(raw_tok[k]) catch return false;
            }
            if (!rwSetHasStr(ctx, exposed_parts, rp_buf.items)) return false;
        }
    }
    if (!has_req) return false;

    if (host_sel.len > 0) {
        if (std.mem.eql(u8, host_sel, ":host")) {
            if (!rwIsValidObj(scope_node) || rwGetIntProp(ctx, scope_node, "nodeType", 0) != 11) return false;
            const shost = rwGetPropStr(ctx, scope_node, "host");
            defer JS_FreeValue(ctx, shost);
            if (!rwIsValidObj(shost) || !rwIsValidObj(host_el) || !rwSameJsValue(shost, host_el)) return false;
        } else if (rwStartsWith(host_sel, ":host(") && rwEndsWith(host_sel, ")")) {
            if (!rwIsValidObj(scope_node) || rwGetIntProp(ctx, scope_node, "nodeType", 0) != 11) return false;
            const shost = rwGetPropStr(ctx, scope_node, "host");
            defer JS_FreeValue(ctx, shost);
            if (!rwIsValidObj(shost) || !rwIsValidObj(host_el) || !rwSameJsValue(shost, host_el)) return false;
            if (!rwMatchesSelector(ctx, global_obj, host_el, host_sel[6 .. host_sel.len - 1], "")) return false;
        } else {
            if (!rwMatchesSelector(ctx, global_obj, host_el, host_sel, "")) return false;
        }
    }

    let tail_pseudo: []const u8 = "";
    let tail_classes: []const u8 = tail;
    if (pe_idx := rwIndexOf(tail, "::")) {
        tail_classes = rwTrim(tail[0..pe_idx]);
        tail_pseudo = rwToLowerAlloc(alloc, rwTrim(tail[pe_idx..]));
    }
    if (!std.mem.eql(u8, tail_pseudo, normalized_pseudo)) return false;
    if (tail_classes.len > 0) {
        const tc_sel = rwJoin2(alloc, "*", tail_classes);
        if (!rwMatchesSelector(ctx, global_obj, element, tc_sel, "")) return false;
    }
    return true;
}

struct RwScopedDecl {
    decl: []const u8,
    layer: []const u8,
    order: i32,
}

struct RwScopedLayerState {
    order_map: ManagedStringMap<i32>,
    layer_seq: i32,
    anon_seq: i32,
    decl_seq: i32,
}

struct RwScopedLayerGroup {
    decls: ManagedVec<RwScopedDecl>,
    ls: RwScopedLayerState,
}

fn rwRegisterScopedLayerPath(alloc: std.mem.Allocator, ls: *RwScopedLayerState, full_path: []const u8): []const u8 {
    if (full_path.len == 0) return "";
    let acc: []const u8 = "";
    let i: usize = 0;
    while (i < full_path.len) {
        const dot_opt = std.mem.indexOfScalar(u8, full_path[i..], '.');
        let seg_end = full_path.len;
        if (d := dot_opt) seg_end = i + d;
        const seg = rwTrim(full_path[i..seg_end]);
        if (seg.len > 0) {
            acc = if (acc.len > 0) rwJoin3(alloc, acc, ".", seg) else seg;
            if (!ls.order_map.contains(acc)) {
                ls.order_map.put(acc, ls.layer_seq) catch {};
                ls.layer_seq += 1;
            }
        }
        i = seg_end + 1;
    }
    return acc;
}

fn rwCmpScopedLayer(alloc: std.mem.Allocator, ls: *RwScopedLayerState, a: []const u8, b: []const u8): i32 {
    if (std.mem.eql(u8, a, b)) return 0;
    if (a.len == 0) return 1;
    if (b.len == 0) return -1;
    let ia: usize = 0;
    let ib: usize = 0;
    let acc: []const u8 = "";
    while (ia < a.len && ib < b.len) {
        const da = std.mem.indexOfScalar(u8, a[ia..], '.');
        const db = std.mem.indexOfScalar(u8, b[ib..], '.');
        let ea = a.len;
        if (d := da) ea = ia + d;
        let eb = b.len;
        if (d := db) eb = ib + d;
        const sa = a[ia..ea];
        const sb = b[ib..eb];
        if (!std.mem.eql(u8, sa, sb)) {
            const pa = if (acc.len > 0) rwJoin3(alloc, acc, ".", sa) else sa;
            const pb = if (acc.len > 0) rwJoin3(alloc, acc, ".", sb) else sb;
            const oa = ls.order_map.get(pa) ?? 0;
            const ob = ls.order_map.get(pb) ?? 0;
            return oa - ob;
        }
        acc = if (acc.len > 0) rwJoin3(alloc, acc, ".", sa) else sa;
        ia = ea + 1;
        ib = eb + 1;
    }
    if (ia >= a.len) return 1;
    return -1;
}

fn rwApplyScopedDeclsWithLayers(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    element: JSValue,
    target_map: JSValue,
    ls: *RwScopedLayerState,
    decls: []const RwScopedDecl,
    imp_mode: []const u8,
) {
    if (decls.len == 0) return;
    const is_imp = std.mem.eql(u8, imp_mode, "important");
    let sorted = unsafe { alloc.dupe(RwScopedDecl, decls) } catch return;

    // Insertion sort preserving order within same layer
    let i: usize = 1;
    while (i < sorted.len) : (i += 1) {
        const key = sorted[i];
        let j: usize = i;
        while (j > 0) {
            const prev = sorted[j - 1];
            const lc = if (is_imp) rwCmpScopedLayer(alloc, ls, key.layer, prev.layer) else rwCmpScopedLayer(alloc, ls, prev.layer, key.layer);
            const swap = if (lc != 0) (lc > 0) else (prev.order > key.order);
            if (!swap) break;
            sorted[j] = prev;
            j -= 1;
        }
        sorted[j] = key;
    }

    let has_rl = false;
    let has_rr = false;
    for (m of sorted) {
        if (rwIndexOfIgnoreCase(m.decl, "revert-layer") != null || rwHasVarOrEnvCall(m.decl)) {
            has_rl = true;
        }
        if (rwIndexOfIgnoreCase(m.decl, "revert-rule") != null || rwHasVarOrEnvCall(m.decl)) {
            has_rr = true;
        }
        if (has_rl && has_rr) break;
    }

    let cur_layer = sorted[0].layer;
    let prev_layer_snap = if (has_rl) rwNewJsMap(ctx, global_obj, target_map) else jsNull();
    defer JS_FreeValue(ctx, prev_layer_snap);

    for (m of sorted) {
        if (is_imp && rwIndexOfIgnoreCase(m.decl, "!important") == null) continue;
        if (has_rl && !std.mem.eql(u8, m.layer, cur_layer)) {
            cur_layer = m.layer;
            JS_FreeValue(ctx, prev_layer_snap);
            prev_layer_snap = rwNewJsMap(ctx, global_obj, target_map);
        }
        const prev_rule_snap = if (has_rr) rwNewJsMap(ctx, global_obj, target_map) else jsNull();
        defer JS_FreeValue(ctx, prev_rule_snap);
        rwParseDeclarationsBlockIntoWithSnap(ctx, global_obj, element, m.decl, target_map, imp_mode, prev_layer_snap, prev_rule_snap);
    }
}

fn rwPushScopedLayer(alloc: std.mem.Allocator, ls: *RwScopedLayerState, layer_prefix: []const u8, raw_name: []const u8): []const u8 {
    const trimmed = rwTrim(raw_name);
    const seg = if (trimmed.len > 0) trimmed else unsafe { std.fmt.allocPrint(alloc, "__anon_{d}", .{ls.anon_seq}) } catch "__anon";
    if (trimmed.len == 0) ls.anon_seq += 1;
    const fp = if (layer_prefix.len > 0) rwJoin3(alloc, layer_prefix, ".", seg) else seg;
    const res = rwRegisterScopedLayerPath(alloc, ls, fp);
    return unsafe { alloc.dupe(u8, res) } catch "";
}

fn rwParentSelNeedsIsWrap(parent_sel: []const u8): bool {
    let paren: i32 = 0;
    let bracket: i32 = 0;
    let in_q: u8 = 0;
    const tr = rwTrim(parent_sel);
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

fn rwExpandNestedSel(alloc: std.mem.Allocator, raw_sel: []const u8, parent_sel: []const u8): []const u8 {
    if (parent_sel.len == 0) return raw_sel;
    const needs_is = rwParentSelNeedsIsWrap(parent_sel);
    if (std.mem.indexOfScalar(u8, raw_sel, '&') == null) {
        if (needs_is) {
            let out = OwnedBytes.init(alloc);
            out.appendSlice(":is(") catch {};
            out.appendSlice(parent_sel) catch {};
            out.appendSlice(") ") catch {};
            out.appendSlice(raw_sel) catch {};
    const owned = out.toOwnedSlice() catch return "";
    return owned;
        }
        return rwJoin3(alloc, parent_sel, " ", raw_sel);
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
    const owned = out.toOwnedSlice() catch return "";
    return owned;
}

fn rwVisitScopedRules(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    parse_fn: JSValue,
    rules_arr: JSValue,
    kind: i32, // 0 = host, 1 = slotted, 2 = part
    element: JSValue,
    normalized_pseudo: []const u8,
    slot_or_host: JSValue,
    scope_node: JSValue,
    exposed_parts: JSValue,
    require_host_pseudo: bool,
    ls: *RwScopedLayerState,
    layer_prefix: []const u8,
    out_decls: *ManagedVec<RwScopedDecl>,
) {
    rwVisitScopedRulesNested(ctx, global_obj, alloc, parse_fn, rules_arr, kind, element, normalized_pseudo, slot_or_host, scope_node, exposed_parts, require_host_pseudo, ls, layer_prefix, "", out_decls);
}

fn rwVisitScopedRulesNested(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    parse_fn: JSValue,
    rules_arr: JSValue,
    kind: i32, // 0 = host, 1 = slotted, 2 = part
    element: JSValue,
    normalized_pseudo: []const u8,
    slot_or_host: JSValue,
    scope_node: JSValue,
    exposed_parts: JSValue,
    require_host_pseudo: bool,
    ls: *RwScopedLayerState,
    layer_prefix: []const u8,
    parent_sel: []const u8,
    out_decls: *ManagedVec<RwScopedDecl>,
) {
    if (!rwIsValidObj(rules_arr)) return;
    const len = rwGetArrayLen(ctx, rules_arr);
    let ri: u32 = 0;
    while (ri < len) : (ri += 1) {
        const r = JS_GetPropertyUint32(ctx, rules_arr, ri);
        defer JS_FreeValue(ctx, r);
        if (!rwIsValidObj(r)) continue;
        const st_text = rwTrim(rwGetStrProp(ctx, alloc, r, "selectorText") ?? "");
        const decl_text = rwGetStrProp(ctx, alloc, r, "declText") ?? "";
        const raw_css = rwTrim(rwGetStrProp(ctx, alloc, r, "rawCss") ?? "");
        if (st_text.len == 0 && rwStartsWithIgnoreCase(raw_css, "@layer") && (raw_css.len == 6 || rwIsWs(raw_css[6]))) {
            let stmt = rwTrim(raw_css[6..]);
            if (stmt.len > 0 && stmt[stmt.len - 1] == ';') stmt = rwTrim(stmt[0 .. stmt.len - 1]);
            let ni: usize = 0;
            while (ni < stmt.len) {
                const c_opt = std.mem.indexOfScalar(u8, stmt[ni..], ',');
                let ne = stmt.len;
                if (c := c_opt) ne = ni + c;
                const nm = rwTrim(stmt[ni..ne]);
                if (nm.len > 0) {
                    const fp = if (layer_prefix.len > 0) rwJoin3(alloc, layer_prefix, ".", nm) else nm;
                    * = rwRegisterScopedLayerPath(alloc, ls, fp);
                }
                ni = ne + 1;
            }
            continue;
        }
        if (st_text.len == 0) continue;
        if (!rwStartsWith(st_text, "@")) {
            let sels = rwSplitSelectorsTopLevel(alloc, st_text);
            let matched_this = false;
            let expanded_buf = OwnedBytes.init(alloc);
            const need_nested = std.mem.indexOfScalar(u8, decl_text, '{') != null;
            for (raw_sel of sels.items) {
                const sel = if (parent_sel.len > 0) rwExpandNestedSel(alloc, raw_sel, parent_sel) else raw_sel;
                if (need_nested) {
                    if (expanded_buf.items.len > 0) expanded_buf.appendSlice(", ") catch {};
                    expanded_buf.appendSlice(sel) catch {};
                }
                if (matched_this) continue;
                if (kind == 0) {
                    if (rwIndexOf(sel, ":host") != null && rwMatchOwnHostSel(ctx, global_obj, alloc, element, normalized_pseudo, sel)) {
                        out_decls.push(RwScopedDecl{ decl: decl_text, layer: layer_prefix, order: ls.decl_seq }) catch {};
                        ls.decl_seq += 1;
                        matched_this = true;
                        if (!need_nested) break;
                    }
                } else if (kind == 1) {
                    if (rwIndexOfIgnoreCase(sel, "::slotted(") != null && rwMatchSlottedSelector(ctx, global_obj, alloc, element, normalized_pseudo, sel, slot_or_host)) {
                        out_decls.push(RwScopedDecl{ decl: decl_text, layer: layer_prefix, order: ls.decl_seq }) catch {};
                        ls.decl_seq += 1;
                        matched_this = true;
                        if (!need_nested) break;
                    }
                } else {
                    if (rwIndexOfIgnoreCase(sel, "::part(") != null && rwMatchPartSelector(ctx, global_obj, alloc, element, normalized_pseudo, exposed_parts, sel, slot_or_host, scope_node, require_host_pseudo)) {
                        let resolved_decl = decl_text;
                        if ((rwIndexOfIgnoreCase(decl_text, "attr(") != null || rwIndexOf(decl_text, "--") != null) && rwIsValidObj(slot_or_host)) {
                            let host_st = VarResolverState{
                                ctx: ctx,
                                global_obj: global_obj,
                                alloc: alloc,
                                computed_map: jsUndefined(),
                                element: slot_or_host,
                                inh_snap: jsUndefined(),
                                has_inh_snap: false,
                                prev_layer_snap: jsUndefined(),
                                has_prev_layer_snap: false,
                                prev_rule_snap: jsUndefined(),
                                has_prev_rule_snap: false,
                                custom_raw: ManagedStringMap<[]const u8>.init(alloc),
                                resolved_custom: ManagedStringMap<[]const u8>.init(alloc),
                                cycled_custom: ManagedStringMap<u8>.init(alloc),
                                visiting_set: ManagedStringMap<u8>.init(alloc),
                                visiting_stack: ManagedVec<[]const u8>.init(alloc),
                                track_visited: false,
                                visited_custom_for_prop: ManagedVec<VisitedCustomProp>.init(alloc),
                                attr_tainted_custom: ManagedStringMap<u8>.init(alloc),
                                font_rel_custom: ManagedStringMap<u8>.init(alloc),
                                funcs_loaded: false,
                                func_scopes: ManagedVec<ManagedStringMap<RwCssFuncDef> >.init(alloc),
                                func_frames: ManagedVec<RwFuncStackFrame>.init(alloc),
                                func_frame_limit: null,
                                active_funcs: ManagedStringMap<u8>.init(alloc),
                                skip_own_shadow: true,
                                cur_prop_name: "",
                                cur_random_idx: 0,
                                defer_random: false,
                                random_in_func_typed: false,
                                random_invoc_id: 0,
                            };
                            let out_d = OwnedBytes.init(alloc);
                            let di: usize = 0;
                            let d_in_q: u8 = 0;
                            while (di < decl_text.len) {
                                const dch = decl_text[di];
                                if (d_in_q != 0) {
                                    out_d.appendByte(dch) catch break;
                                    if (dch == '\\' && di + 1 < decl_text.len) {
                                        di += 1;
                                        out_d.appendByte(decl_text[di]) catch break;
                                    } else if (dch == d_in_q) {
                                        d_in_q = 0;
                                    }
                                    di += 1;
                                    continue;
                                }
                                if (dch == '"' || dch == '\'') {
                                    d_in_q = dch;
                                    out_d.appendByte(dch) catch break;
                                    di += 1;
                                    continue;
                                }
                                if (di + 5 <= decl_text.len && rwEqlIgnoreCase(decl_text[di .. di + 5], "attr(") && (di == 0 || !rwIsIdentChar(decl_text[di - 1]))) {
                                    let pd: i32 = 1;
                                    let dj: usize = di + 5;
                                    let pq: u8 = 0;
                                    while (dj < decl_text.len && pd > 0) : (dj += 1) {
                                        const pc = decl_text[dj];
                                        if (pq != 0) {
                                            if (pc == '\\' && dj + 1 < decl_text.len) { dj += 1; } else if (pc == pq) { pq = 0; }
                                        } else if (pc == '"' || pc == '\'') {
                                            pq = pc;
                                        } else if (pc == '(') {
                                            pd += 1;
                                        } else if (pc == ')') {
                                            pd -= 1;
                                        }
                                    }
                                    if (pd == 0 && dj > di + 5) {
                                        const a_inside = decl_text[di + 5 .. dj - 1];
                                        let a_tainted = false;
                                        if (a_res := rwEvalAttrFn(&host_st, a_inside, 0, &a_tainted)) {
                                            out_d.appendSlice(a_res) catch break;
                                            di = dj;
                                            continue;
                                        }
                                    }
                                } else if (di + 3 < decl_text.len && dch == '-' && decl_text[di + 1] == '-' && (di == 0 || !rwIsIdentChar(decl_text[di - 1]))) {
                                    let fk: usize = di + 2;
                                    while (fk < decl_text.len && rwIsIdentChar(decl_text[fk])) : (fk += 1) {}
                                    if (fk > di + 2 && fk < decl_text.len && decl_text[fk] == '(') {
                                        let pd: i32 = 1;
                                        let dj: usize = fk + 1;
                                        let pq: u8 = 0;
                                        while (dj < decl_text.len && pd > 0) : (dj += 1) {
                                            const pc = decl_text[dj];
                                            if (pq != 0) {
                                                if (pc == '\\' && dj + 1 < decl_text.len) { dj += 1; } else if (pc == pq) { pq = 0; }
                                            } else if (pc == '"' || pc == '\'') {
                                                pq = pc;
                                            } else if (pc == '(') {
                                                pd += 1;
                                            } else if (pc == ')') {
                                                pd -= 1;
                                            }
                                        }
                                        if (pd == 0) {
                                            const fn_name = decl_text[di..fk];
                                            const f_inside = decl_text[fk + 1 .. dj - 1];
                                            let f_tainted = false;
                                            if (f_res := rwEvalDashedFunction(&host_st, fn_name, f_inside, 0, &f_tainted)) {
                                                out_d.appendSlice(f_res) catch break;
                                                di = dj;
                                                continue;
                                            }
                                        }
                                    }
                                }
                                out_d.appendByte(dch) catch break;
                                di += 1;
                            }
                            if (out_d.items.len > 0) resolved_decl = out_d.items;
                        }
                        out_decls.push(RwScopedDecl{ decl: resolved_decl, layer: layer_prefix, order: ls.decl_seq }) catch {};
                        ls.decl_seq += 1;
                        matched_this = true;
                        if (!need_nested) break;
                    }
                }
            }
            if (need_nested) {
                const next_parent = if (expanded_buf.items.len > 0) expanded_buf.items else st_text;
                const j_decl = jsNewString(ctx, decl_text);
                let args: [1]JSValue = [j_decl];
                const sub = JS_Call(ctx, parse_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, j_decl);
                if (jsIsException(sub)) {
                    rwClearEx(ctx);
                } else {
                    rwVisitScopedRulesNested(ctx, global_obj, alloc, parse_fn, sub, kind, element, normalized_pseudo, slot_or_host, scope_node, exposed_parts, require_host_pseudo, ls, layer_prefix, next_parent, out_decls);
                    JS_FreeValue(ctx, sub);
                }
            }
        } else if (rwStartsWithIgnoreCase(st_text, "@media") || rwStartsWithIgnoreCase(st_text, "@supports") || rwStartsWithIgnoreCase(st_text, "@layer")) {
            let next_layer = layer_prefix;
            const after_at = if (st_text.len > 6) st_text[6..] else "";
            if (rwStartsWithIgnoreCase(st_text, "@media") && (st_text.len == 6 || !rwIsIdentChar(st_text[6]))) {
                if (!rwEvaluateMediaQuery(ctx, global_obj, rwTrim(after_at))) continue;
            } else if (rwStartsWithIgnoreCase(st_text, "@supports") && (st_text.len == 9 || !rwIsIdentChar(st_text[9]))) {
                if (!rwEvaluateSupportsCondition(ctx, global_obj, rwTrim(st_text[9..]))) continue;
            } else if (rwStartsWithIgnoreCase(st_text, "@layer") && (st_text.len == 6 || !rwIsIdentChar(st_text[6]))) {
                const trimmed_nm = rwTrim(after_at);
                const seg = if (trimmed_nm.len > 0) trimmed_nm else unsafe { std.fmt.allocPrint(alloc, "__anon_{d}", .{ls.anon_seq}) } catch "__anon";
                if (trimmed_nm.len == 0) ls.anon_seq += 1;
                next_layer = if (layer_prefix.len > 0) rwJoin3(alloc, layer_prefix, ".", seg) else seg;
                * = rwRegisterScopedLayerPath(alloc, ls, next_layer);
            } else {
                continue;
            }
            const j_decl = jsNewString(ctx, decl_text);
            let args: [1]JSValue = [j_decl];
            const sub = JS_Call(ctx, parse_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, j_decl);
            if (jsIsException(sub)) {
                rwClearEx(ctx);
            } else {
                rwVisitScopedRulesNested(ctx, global_obj, alloc, parse_fn, sub, kind, element, normalized_pseudo, slot_or_host, scope_node, exposed_parts, require_host_pseudo, ls, next_layer, parent_sel, out_decls);
                JS_FreeValue(ctx, sub);
            }
        }
    }
}

fn collectElementOwnDeclarationsImpl(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    element: JSValue,
    style_nodes: JSValue,
    normalized_pseudo: []const u8,
    target_map: JSValue,
) {
    if (normalized_pseudo.len == 0) {
        rwApplyHtml5UaMapDefaults(ctx, alloc, element, target_map, target_map);
    }

    const ua_css = rwGetStrProp(ctx, alloc, global_obj, "__capsurf_tty_ua_css_text") ?? "";
    if (ua_css.len > 0) {
        const j_ua = jsNewString(ctx, ua_css);
        rwParseCssRulesInto(ctx, global_obj, element, j_ua, target_map, normalized_pseudo, "normal");
        JS_FreeValue(ctx, j_ua);
    }

    if (normalized_pseudo.len == 0 && rwIsValidObj(element) && rwHasMethod(ctx, element, "getAttribute")) {
        const el_tag_ua = rwGetTagLower(ctx, alloc, element);
        rwApplyAttrUaDefaults(ctx, alloc, element, el_tag_ua, target_map);
    }

    const sheet_texts = JS_NewArray(ctx);
    defer JS_FreeValue(ctx, sheet_texts);
    let sheet_texts_idx: u32 = 0;
    let used_external_css = false;

    const sn_len = rwGetArrayLen(ctx, style_nodes);
    let i: u32 = 0;
    while (i < sn_len) : (i += 1) {
        const sn = JS_GetPropertyUint32(ctx, style_nodes, i);
        defer JS_FreeValue(ctx, sn);
        if (!rwIsValidObj(sn)) continue;

        if (!rwStyleNodeMediaMatches(ctx, global_obj, alloc, sn)) continue;

        const sn_tag = rwGetTagLower(ctx, alloc, sn);
        let text: []const u8 = "";
        if (std.mem.eql(u8, sn_tag, "link")) {
            const rel_s = rwGetAttribute(ctx, alloc, sn, "rel") ?? "";
            const is_alt = rwHasRelToken(rel_s, "alternate") && rwHasRelToken(rel_s, "stylesheet");
            const exp_en = rwGetBoolProp(ctx, sn, "_explicitlyEnabled", false);
            const has_dis = rwHasAttribute(ctx, sn, "disabled");
            if ((!is_alt || exp_en) && !has_dis) {
                const sheet = rwGetPropStr(ctx, sn, "sheet");
                defer JS_FreeValue(ctx, sheet);
                if (rwIsValidObj(sheet) && !rwGetBoolProp(ctx, sheet, "disabled", false)) {
                    if (rwHasMethod(ctx, sheet, "_syncFromOwner")) {
                        const r = rwCallMethod0(ctx, sheet, "_syncFromOwner");
                        JS_FreeValue(ctx, r);
                    }
                    text = rwGetStrProp(ctx, alloc, sheet, "_cascadeCssText") ?? "";
                    if (text.len == 0 && rwHasMethod(ctx, sheet, "_loadLinkSheet")) {
                        const r2 = rwCallMethod0(ctx, sheet, "_loadLinkSheet");
                        JS_FreeValue(ctx, r2);
                        text = rwGetStrProp(ctx, alloc, sheet, "_cascadeCssText") ?? "";
                    }
                    if (text.len == 0 && !used_external_css) {
                        const ext_css = rwGetStrProp(ctx, alloc, global_obj, "__capsurf_external_css_text") ?? "";
                        if (ext_css.len > 0) {
                            text = ext_css;
                            used_external_css = true;
                        }
                    }
                    if (text.len > 0 && rwIndexOfIgnoreCase(text, "var(") != null) {
                        let sh_href = rwGetStrProp(ctx, alloc, sheet, "href") ?? "";
                        if (sh_href.len == 0) {
                            sh_href = rwGetStrProp(ctx, alloc, sn, "href") ?? "";
                        }
                        if (sh_href.len == 0) {
                            sh_href = rwGetAttribute(ctx, alloc, sn, "href") ?? "";
                        }
                        if (sh_href.len > 0) {
                            * = JS_SetPropertyStr(ctx, target_map, "_linkVarSheetHref", jsNewString(ctx, sh_href));
                        }
                    }
                }
            }
        } else {
            const sh = rwGetPropStr(ctx, sn, "_sheet");
            defer JS_FreeValue(ctx, sh);
            const sh_dis = rwIsValidObj(sh) && rwGetBoolProp(ctx, sh, "disabled", false);
            if (!sh_dis) {
                if (rwIsValidObj(sh) && rwHasMethod(ctx, sh, "_syncFromOwner")) {
                    const r = rwCallMethod0(ctx, sh, "_syncFromOwner");
                    JS_FreeValue(ctx, r);
                }
                if (rwIsValidObj(sh)) {
                    const has_mut = rwGetBoolProp(ctx, sh, "_hasCssomMutation", false);
                    const ct = rwGetPropStr(ctx, sh, "_cascadeCssText");
                    defer JS_FreeValue(ctx, ct);
                    if (ct.tag == JS_TAG_STRING) {
                        const ct_s = rwToAllocStr(ctx, alloc, ct) ?? "";
                        if (has_mut || ct_s.len > 0) {
                            text = ct_s;
                        } else {
                            text = rwGetStrProp(ctx, alloc, sn, "textContent") ?? "";
                        }
                    } else {
                        text = rwGetStrProp(ctx, alloc, sn, "textContent") ?? "";
                    }
                } else {
                    text = rwGetStrProp(ctx, alloc, sn, "textContent") ?? "";
                }
            }
        }
        if (text.len > 0) {
            const j_t = jsNewString(ctx, text);
            rwArrayPush(ctx, sheet_texts, &sheet_texts_idx, j_t);
            JS_FreeValue(ctx, j_t);
        }
    }

    const owner_doc = rwGetPropStr(ctx, element, "ownerDocument");
    const doc_fallback = if (rwIsValidObj(owner_doc)) JS_DupValue(ctx, owner_doc) else rwGetPropStr(ctx, global_obj, "document");
    JS_FreeValue(ctx, owner_doc);
    defer JS_FreeValue(ctx, doc_fallback);

    const root_for_adopted = rwGetRootNode(ctx, element);
    defer JS_FreeValue(ctx, root_for_adopted);
    let is_in_shadow_adopted = false;
    let root_is_doc_adopted = false;
    if (rwIsValidObj(root_for_adopted)) {
        const rnt_ad = rwGetIntProp(ctx, root_for_adopted, "nodeType", 0);
        if (rnt_ad == 11) {
            const h = rwGetPropStr(ctx, root_for_adopted, "host");
            is_in_shadow_adopted = JS_ToBool(ctx, h) > 0;
            JS_FreeValue(ctx, h);
        } else if (rnt_ad == 9) {
            root_is_doc_adopted = true;
        }
    }

    let adopted: JSValue = jsUndefined();
    if (is_in_shadow_adopted || root_is_doc_adopted) {
        adopted = rwGetPropStr(ctx, root_for_adopted, "adoptedStyleSheets");
    } else {
        adopted = rwGetPropStr(ctx, doc_fallback, "adoptedStyleSheets");
    }
    defer JS_FreeValue(ctx, adopted);
    if (rwIsValidObj(adopted)) {
        const alen = rwGetArrayLen(ctx, adopted);
        if (alen > 0) {
            const seen_ad = rwNewJsSet(ctx, global_obj, null);
            defer JS_FreeValue(ctx, seen_ad);
            let dedup_ad = ManagedVec<JSValue>.init(alloc);
            let ai: i64 = @as(i64, alen) - 1;
            while (ai >= 0) : (ai -= 1) {
                const sh = JS_GetPropertyUint32(ctx, adopted, @intCast(ai));
                if (!rwIsValidObj(sh) || rwSetHas(ctx, seen_ad, sh)) {
                    JS_FreeValue(ctx, sh);
                    continue;
                }
                rwSetAdd(ctx, seen_ad, sh);
                dedup_ad.push(sh) catch { JS_FreeValue(ctx, sh); };
            }
            let di: i64 = @as(i64, dedup_ad.items.len) - 1;
            while (di >= 0) : (di -= 1) {
                const u_di: usize = @intCast(di);
                const sh = dedup_ad.items[u_di];
                if (!rwGetBoolProp(ctx, sh, "disabled", false)) {
                    const t = rwGetStrProp(ctx, alloc, sh, "_cascadeCssText") ?? "";
                    if (t.len > 0) {
                        const j_t = jsNewString(ctx, t);
                        rwArrayPush(ctx, sheet_texts, &sheet_texts_idx, j_t);
                        JS_FreeValue(ctx, j_t);
                    }
                }
                JS_FreeValue(ctx, sh);
            }
        }
    }

    const parse_fn = rwGetPropStr(ctx, global_obj, "splitStylesheetRules");
    defer JS_FreeValue(ctx, parse_fn);
    const has_parse_fn = JS_IsFunction(ctx, parse_fn);

    let slotted_imp_layers = ManagedVec<RwScopedLayerGroup>.init(alloc);
    let host_imp_layers = ManagedVec<RwScopedLayerGroup>.init(alloc);

    const el_nt = rwGetIntProp(ctx, element, "nodeType", 0);
    if (rwIsValidObj(element) && el_nt == 1) {
        const own_shadow = rwGetPropStr(ctx, element, "_shadowRoot");
        defer JS_FreeValue(ctx, own_shadow);
        if (rwIsValidObj(own_shadow) && has_parse_fn) {
            const css_txt_host = rwCollectScopeCssText(ctx, global_obj, alloc, own_shadow);
            if (css_txt_host.len > 0 && rwIndexOf(css_txt_host, ":host") != null) {
                const clean_host = rwStripCssComments(alloc, css_txt_host);
                const j_ch = jsNewString(ctx, clean_host);
                let args: [1]JSValue = [j_ch];
                const rules_host = JS_Call(ctx, parse_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, j_ch);
                if (jsIsException(rules_host)) {
                    rwClearEx(ctx);
                } else {
                    defer JS_FreeValue(ctx, rules_host);
                    let matched_host_decls = ManagedVec<RwScopedDecl>.init(alloc);
                    let host_ls = RwScopedLayerState{ order_map: ManagedStringMap<i32>.init(alloc), layer_seq: 0, anon_seq: 0, decl_seq: 0 };
                    rwVisitScopedRules(ctx, global_obj, alloc, parse_fn, rules_host, 0, element, normalized_pseudo, jsNull(), jsNull(), jsNull(), false, &host_ls, "", &matched_host_decls);
                    if (matched_host_decls.items.len > 0) {
                        rwApplyScopedDeclsWithLayers(ctx, global_obj, alloc, element, target_map, &host_ls, matched_host_decls.items, "normal");
                        host_imp_layers.push(RwScopedLayerGroup{ decls: matched_host_decls, ls: host_ls }) catch {};
                    }
                }
            }
        }
    }

    if (rwIsValidObj(element) && el_nt == 1 && !std.mem.eql(u8, rwGetTagLower(ctx, alloc, element), "slot")) {
        const get_slot_fn = rwGetPropStr(ctx, global_obj, "__capsurf_findAssignedSlot");
        defer JS_FreeValue(ctx, get_slot_fn);
        const has_get_slot = JS_IsFunction(ctx, get_slot_fn);

        let slot_chain = ManagedVec<JSValue>.init(alloc);
        defer {
            for (sl of slot_chain.items) JS_FreeValue(ctx, sl);
        }
        const seen_slots = rwNewJsSet(ctx, global_obj, null);
        defer JS_FreeValue(ctx, seen_slots);

        let cur_slot: JSValue = jsNull();
        if (has_get_slot) {
            let args: [2]JSValue = [element, jsBool(true)];
            cur_slot = JS_Call(ctx, get_slot_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(cur_slot)) { rwClearEx(ctx); cur_slot = jsNull(); }
        } else {
            cur_slot = rwGetPropStr(ctx, element, "assignedSlot");
        }

        while (rwIsValidObj(cur_slot) && !rwSetHas(ctx, seen_slots, cur_slot)) {
            rwSetAdd(ctx, seen_slots, cur_slot);
            slot_chain.push(cur_slot) catch { JS_FreeValue(ctx, cur_slot); break; };
            if (has_get_slot) {
                let args: [2]JSValue = [cur_slot, jsBool(true)];
                cur_slot = JS_Call(ctx, get_slot_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
                if (jsIsException(cur_slot)) { rwClearEx(ctx); cur_slot = jsNull(); }
            } else {
                cur_slot = rwGetPropStr(ctx, cur_slot, "assignedSlot");
            }
        }
        JS_FreeValue(ctx, cur_slot);

        if (slot_chain.items.len > 0 && has_parse_fn) {
            let si: i64 = @as(i64, slot_chain.items.len) - 1;
            while (si >= 0) : (si -= 1) {
                const u_si: usize = @intCast(si);
                const sl = slot_chain.items[u_si];
                const sl_scope = rwGetRootNode(ctx, sl);
                defer JS_FreeValue(ctx, sl_scope);
                if (!rwIsValidObj(sl_scope) || rwGetIntProp(ctx, sl_scope, "nodeType", 0) != 11) continue;
                const css_txt = rwCollectScopeCssText(ctx, global_obj, alloc, sl_scope);
                if (css_txt.len == 0 || rwIndexOf(css_txt, "::slotted(") == null) continue;
                const clean_txt = rwStripCssComments(alloc, css_txt);
                const j_ct = jsNewString(ctx, clean_txt);
                let args: [1]JSValue = [j_ct];
                const rules = JS_Call(ctx, parse_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, j_ct);
                if (jsIsException(rules)) {
                    rwClearEx(ctx);
                    continue;
                }
                defer JS_FreeValue(ctx, rules);
                let matched_decls = ManagedVec<RwScopedDecl>.init(alloc);
                let slot_ls = RwScopedLayerState{ order_map: ManagedStringMap<i32>.init(alloc), layer_seq: 0, anon_seq: 0, decl_seq: 0 };
                rwVisitScopedRules(ctx, global_obj, alloc, parse_fn, rules, 1, element, normalized_pseudo, sl, sl_scope, jsNull(), false, &slot_ls, "", &matched_decls);
                if (matched_decls.items.len > 0) {
                    rwApplyScopedDeclsWithLayers(ctx, global_obj, alloc, element, target_map, &slot_ls, matched_decls.items, "normal");
                    slotted_imp_layers.insert(0, RwScopedLayerGroup{ decls: matched_decls, ls: slot_ls }) catch {};
                }
            }
        }
    }

    if (sheet_texts_idx > 0) {
        rwParseCssRulesInto(ctx, global_obj, element, sheet_texts, target_map, normalized_pseudo, null);
    }

    // ::part(...) handling
    if (rwIsValidObj(element) && el_nt == 1 && rwHasMethod(ctx, element, "getAttribute")) {
        const raw_part_attr = rwTrim(rwGetAttribute(ctx, alloc, element, "part") ?? "");
        const el_root = rwGetRootNode(ctx, element);
        defer JS_FreeValue(ctx, el_root);
        let el_root_host = if (rwIsValidObj(el_root) && rwGetIntProp(ctx, el_root, "nodeType", 0) == 11) rwGetPropStr(ctx, el_root, "host") else jsNull();
        if (raw_part_attr.len > 0 && rwIsValidObj(el_root_host)) {
            let exposed_parts = rwNewJsSet(ctx, global_obj, null);
            let pi: usize = 0;
            while (pi < raw_part_attr.len) {
                while (pi < raw_part_attr.len && rwIsWs(raw_part_attr[pi])) : (pi += 1) {}
                const pstart = pi;
                while (pi < raw_part_attr.len && !rwIsWs(raw_part_attr[pi])) : (pi += 1) {}
                if (pi > pstart) rwSetAddStr(ctx, exposed_parts, raw_part_attr[pstart..pi]);
            }
            let cur_host = el_root_host;
            let outer_layers = ManagedVec<RwScopedLayerGroup>.init(alloc);

            while (rwIsValidObj(cur_host) && rwGetIntProp(ctx, exposed_parts, "size", 0) > 0) {
                let cur_scope = rwGetRootNode(ctx, cur_host);
                if (!rwIsValidObj(cur_scope)) {
                    JS_FreeValue(ctx, cur_scope);
                    cur_scope = rwGetPropStr(ctx, cur_host, "ownerDocument");
                }
                if (!rwIsValidObj(cur_scope)) {
                    JS_FreeValue(ctx, cur_scope);
                    break;
                }
                if (has_parse_fn) {
                    const css_txt = rwCollectScopeCssText(ctx, global_obj, alloc, cur_scope);
                    if (css_txt.len > 0 && rwIndexOf(css_txt, "::part(") != null) {
                        const clean_txt = rwStripCssComments(alloc, css_txt);
                        const j_ct = jsNewString(ctx, clean_txt);
                        let args: [1]JSValue = [j_ct];
                        const rules = JS_Call(ctx, parse_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
                        JS_FreeValue(ctx, j_ct);
                        if (jsIsException(rules)) {
                            rwClearEx(ctx);
                        } else {
                            defer JS_FreeValue(ctx, rules);
                            let matched_decls = ManagedVec<RwScopedDecl>.init(alloc);
                            let part_ls = RwScopedLayerState{ order_map: ManagedStringMap<i32>.init(alloc), layer_seq: 0, anon_seq: 0, decl_seq: 0 };
                            rwVisitScopedRules(ctx, global_obj, alloc, parse_fn, rules, 2, element, normalized_pseudo, cur_host, cur_scope, exposed_parts, false, &part_ls, "", &matched_decls);
                            if (matched_decls.items.len > 0) {
                                outer_layers.push(RwScopedLayerGroup{ decls: matched_decls, ls: part_ls }) catch {};
                            }
                        }
                    }
                }
                if (rwGetIntProp(ctx, cur_scope, "nodeType", 0) == 11) {
                    const next_host = rwGetPropStr(ctx, cur_scope, "host");
                    if (rwIsValidObj(next_host)) {
                        const exp_attr = rwGetAttribute(ctx, alloc, cur_host, "exportparts") ?? "";
                        const next_parts = rwNewJsSet(ctx, global_obj, null);
                        if (rwTrim(exp_attr).len > 0) {
                            let seg_start: usize = 0;
                            let ei: usize = 0;
                            while (ei <= exp_attr.len) : (ei += 1) {
                                if (ei == exp_attr.len || exp_attr[ei] == ',') {
                                    const seg = rwTrim(exp_attr[seg_start..ei]);
                                    seg_start = ei + 1;
                                    if (seg.len == 0) continue;
                                    if (c_idx := rwIndexOf(seg, ":")) {
                                        const in_name = rwTrim(seg[0..c_idx]);
                                        const out_name = rwTrim(seg[c_idx + 1 ..]);
                                        if (in_name.len > 0 && out_name.len > 0 && rwSetHasStr(ctx, exposed_parts, in_name)) {
                                            rwSetAddStr(ctx, next_parts, out_name);
                                        }
                                    } else if (rwSetHasStr(ctx, exposed_parts, seg)) {
                                        rwSetAddStr(ctx, next_parts, seg);
                                    }
                                }
                            }
                        }
                        JS_FreeValue(ctx, exposed_parts);
                        exposed_parts = next_parts;
                        JS_FreeValue(ctx, cur_host);
                        cur_host = next_host;
                        JS_FreeValue(ctx, cur_scope);
                        continue;
                    }
                    JS_FreeValue(ctx, next_host);
                }
                JS_FreeValue(ctx, cur_scope);
                break;
            }
            JS_FreeValue(ctx, exposed_parts);
            JS_FreeValue(ctx, cur_host);

            if (normalized_pseudo.len == 0) {
                const raw_inline = resolveInlineStyleUrlsImpl(ctx, global_obj, alloc, element, rwGetInlineStyleText(ctx, alloc, element));
                if (raw_inline.len > 0) {
                    rwParseDeclarationsBlockInto(ctx, global_obj, element, raw_inline, target_map, "normal");
                }
            }
            for (*layer of outer_layers.items) {
                for (*d_item of layer.decls.items) {
                    d_item.decl = rwReplaceSiblingCallsWithOne(alloc, d_item.decl);
                }
                rwApplyScopedDeclsWithLayers(ctx, global_obj, alloc, element, target_map, &layer.ls, layer.decls.items, "normal");
            }
            const outer_imp_map = rwNewJsMap(ctx, global_obj, null);
            defer JS_FreeValue(ctx, outer_imp_map);
            let oi: i64 = @as(i64, outer_layers.items.len) - 1;
            while (oi >= 0) : (oi -= 1) {
                const u_oi: usize = @intCast(oi);
                rwApplyScopedDeclsWithLayers(ctx, global_obj, alloc, element, outer_imp_map, &outer_layers.items[u_oi].ls, outer_layers.items[u_oi].decls.items, "important");
            }
            let inner_imp_set = rwGetPropStr(ctx, target_map, "_importantKeys");
            if (!rwIsValidObj(inner_imp_set)) {
                JS_FreeValue(ctx, inner_imp_set);
                inner_imp_set = rwNewJsSet(ctx, global_obj, null);
                * = JS_SetPropertyStr(ctx, target_map, "_importantKeys", JS_DupValue(ctx, inner_imp_set));
            }
            defer JS_FreeValue(ctx, inner_imp_set);

            const o_entries = rwMapEntriesArray(ctx, global_obj, outer_imp_map);
            defer JS_FreeValue(ctx, o_entries);
            const o_len = rwGetArrayLen(ctx, o_entries);
            let oei: u32 = 0;
            while (oei < o_len) : (oei += 1) {
                const pair = JS_GetPropertyUint32(ctx, o_entries, oei);
                defer JS_FreeValue(ctx, pair);
                const ok_v = JS_GetPropertyUint32(ctx, pair, 0);
                const ov_v = JS_GetPropertyUint32(ctx, pair, 1);
                defer JS_FreeValue(ctx, ok_v);
                defer JS_FreeValue(ctx, ov_v);
                if (!rwSetHas(ctx, inner_imp_set, ok_v)) {
                    const ok_s = rwToStringOrEmpty(ctx, alloc, ok_v);
                    rwMapSetVal(ctx, target_map, ok_s, ov_v);
                    rwSetAdd(ctx, inner_imp_set, ok_v);
                }
            }

            if (normalized_pseudo.len == 0 && !rwGetBoolProp(ctx, target_map, "_skipInline", false)) {
                const raw_inline = resolveInlineStyleUrlsImpl(ctx, global_obj, alloc, element, rwGetInlineStyleText(ctx, alloc, element));
                if (raw_inline.len > 0 && rwIndexOfIgnoreCase(raw_inline, "!important") != null) {
                    rwParseDeclarationsBlockInto(ctx, global_obj, element, raw_inline, target_map, "important");
                }
            }
            for (*layer of slotted_imp_layers.items) {
                rwApplyScopedDeclsWithLayers(ctx, global_obj, alloc, element, target_map, &layer.ls, layer.decls.items, "important");
            }
            if (ua_css.len > 0 && rwIndexOf(ua_css, "!important") != null) {
                const j_ua = jsNewString(ctx, ua_css);
                rwParseCssRulesInto(ctx, global_obj, element, j_ua, target_map, normalized_pseudo, "important");
                JS_FreeValue(ctx, j_ua);
            }
            return;
        }
        JS_FreeValue(ctx, el_root_host);
    }

    if (normalized_pseudo.len == 0 && !rwGetBoolProp(ctx, target_map, "_skipInline", false)) {
        const raw_inline = if (rwHasMethod(ctx, element, "getAttribute")) resolveInlineStyleUrlsImpl(ctx, global_obj, alloc, element, rwGetInlineStyleText(ctx, alloc, element)) else "";
        if (raw_inline.len > 0) {
            rwParseDeclarationsBlockInto(ctx, global_obj, element, raw_inline, target_map, null);
        }
    }
    for (*layer of slotted_imp_layers.items) {
        rwApplyScopedDeclsWithLayers(ctx, global_obj, alloc, element, target_map, &layer.ls, layer.decls.items, "important");
    }
    for (*layer of host_imp_layers.items) {
        rwApplyScopedDeclsWithLayers(ctx, global_obj, alloc, element, target_map, &layer.ls, layer.decls.items, "important");
    }
    if (ua_css.len > 0 && rwIndexOf(ua_css, "!important") != null) {
        const j_ua = jsNewString(ctx, ua_css);
        rwParseCssRulesInto(ctx, global_obj, element, j_ua, target_map, normalized_pseudo, "important");
        JS_FreeValue(ctx, j_ua);
    }
    rwCollectFontRelCustomProps(ctx, global_obj, alloc, element, sheet_texts, normalized_pseudo, target_map);
}

fn rwScanDeclsForFontRelCustomProps(alloc: std.mem.Allocator, decl_text: []const u8, out_map: *ManagedStringMap<bool>) {
    let i: usize = 0;
    let d_start: usize = 0;
    let p_depth: i32 = 0;
    let in_q: u8 = 0;
    while (i <= decl_text.len) : (i += 1) {
        const at_end = i == decl_text.len;
        if (!at_end) {
            const ch = decl_text[i];
            if (in_q != 0) {
                if (ch == '\\' && i + 1 < decl_text.len) {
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
            if (ch == '(') { p_depth += 1; continue; }
            if (ch == ')') { if (p_depth > 0) p_depth -= 1; continue; }
            if (ch != ';' || p_depth != 0) continue;
        }
        const decl = rwTrim(decl_text[d_start..i]);
        d_start = i + 1;
        if (decl.len == 0) continue;
        if (rwStartsWith(decl, "--")) {
            if (c_idx := std.mem.indexOfScalar(u8, decl, ':')) {
                const prop_name = rwTrim(decl[0..c_idx]);
                if (prop_name.len > 2) {
                    let val_s = rwTrim(decl[c_idx + 1 ..]);
                    if (rwEndsWithIgnoreCase(val_s, "!important")) {
                        val_s = rwTrim(val_s[0 .. val_s.len - 10]);
                    }
                    out_map.put(prop_name, rwHasFontRelativeUnit(val_s)) catch {};
                }
            }
        }
    }
}

fn rwScanRulesForFontRelCustomProps(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    parse_fn: JSValue,
    element: JSValue,
    pseudo: []const u8,
    rules_arr: JSValue,
    out_map: *ManagedStringMap<bool>,
) {
    if (!rwIsValidObj(rules_arr)) return;
    const len = rwGetArrayLen(ctx, rules_arr);
    let ri: u32 = 0;
    while (ri < len) : (ri += 1) {
        const r = JS_GetPropertyUint32(ctx, rules_arr, ri);
        defer JS_FreeValue(ctx, r);
        if (!rwIsValidObj(r)) continue;
        const st_text = rwTrim(rwGetStrProp(ctx, alloc, r, "selectorText") ?? "");
        const decl_text = rwGetStrProp(ctx, alloc, r, "declText") ?? "";
        if (decl_text.len == 0) continue;
        if (rwStartsWith(st_text, "@")) {
            if (rwStartsWithIgnoreCase(st_text, "@media") ||
                rwStartsWithIgnoreCase(st_text, "@supports") ||
                rwStartsWithIgnoreCase(st_text, "@layer") ||
                rwStartsWithIgnoreCase(st_text, "@container") ||
                rwStartsWithIgnoreCase(st_text, "@scope"))
            {
                const j_sub = jsNewString(ctx, decl_text);
                let args: [1]JSValue = [j_sub];
                const sub_rules = JS_Call(ctx, parse_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, j_sub);
                if (jsIsException(sub_rules)) {
                    rwClearEx(ctx);
                } else {
                    defer JS_FreeValue(ctx, sub_rules);
                    rwScanRulesForFontRelCustomProps(ctx, global_obj, alloc, parse_fn, element, pseudo, sub_rules, out_map);
                }
            }
            continue;
        }
        if (rwIndexOf(decl_text, "--") == null) continue;
        let sels = rwSplitSelectorsTopLevel(alloc, st_text);
        let matched = false;
        for (sel of sels.items) {
            if (rwMatchesSelector(ctx, global_obj, element, sel, pseudo)) {
                matched = true;
                break;
            }
        }
        if (matched) {
            rwScanDeclsForFontRelCustomProps(alloc, decl_text, out_map);
        }
    }
}

fn rwCollectFontRelCustomProps(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    element: JSValue,
    sheet_texts: JSValue,
    pseudo: []const u8,
    target_map: JSValue,
) {
    if (!rwMapHas(ctx, target_map, "font-size")) return;
    const fs_v = rwMapGet(ctx, target_map, "font-size");
    defer JS_FreeValue(ctx, fs_v);
    if (fs_v.tag != JS_TAG_STRING) return;
    const fs_s = rwToAllocStr(ctx, alloc, fs_v) ?? "";
    if (!rwHasVarOrEnvCall(fs_s)) return;

    let font_rel_map = ManagedStringMap<bool>.init(alloc);
    const parse_fn = rwGetPropStr(ctx, global_obj, "splitStylesheetRules");
    defer JS_FreeValue(ctx, parse_fn);
    if (JS_IsFunction(ctx, parse_fn) && JS_IsArray(sheet_texts)) {
        const slen = rwGetArrayLen(ctx, sheet_texts);
        let si: u32 = 0;
        while (si < slen) : (si += 1) {
            const sv = JS_GetPropertyUint32(ctx, sheet_texts, si);
            const txt = if (sv.tag == JS_TAG_STRING) (rwToAllocStr(ctx, alloc, sv) ?? "") else "";
            JS_FreeValue(ctx, sv);
            if (txt.len == 0 || rwIndexOf(txt, "--") == null || !rwHasFontRelativeUnit(txt)) continue;
            const clean_txt = rwStripCssComments(alloc, txt);
            const j_ct = jsNewString(ctx, clean_txt);
            let args: [1]JSValue = [j_ct];
            const rules = JS_Call(ctx, parse_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, j_ct);
            if (jsIsException(rules)) {
                rwClearEx(ctx);
            } else {
                defer JS_FreeValue(ctx, rules);
                rwScanRulesForFontRelCustomProps(ctx, global_obj, alloc, parse_fn, element, pseudo, rules, &font_rel_map);
            }
        }
    }
    if (pseudo.len == 0 && rwIsValidObj(element) && rwHasMethod(ctx, element, "getAttribute")) {
        const inline_txt = rwGetInlineStyleText(ctx, alloc, element);
        if (inline_txt.len > 0 && rwIndexOf(inline_txt, "--") != null && rwHasFontRelativeUnit(inline_txt)) {
            rwScanDeclsForFontRelCustomProps(alloc, inline_txt, &font_rel_map);
        }
    }
    if (font_rel_map.count() > 0) {
        const arr = JS_NewArray(ctx);
        let ai: u32 = 0;
        let fsi: usize = 0;
        while (fsi < font_rel_map.slotCount()) : (fsi += 1) {
            if (!font_rel_map.isOccupied(fsi)) continue;
            if (font_rel_map.valueAt(fsi)) {
                const j_k = jsNewString(ctx, font_rel_map.keyAt(fsi));
                rwArrayPush(ctx, arr, &ai, j_k);
                JS_FreeValue(ctx, j_k);
            }
        }
        if (ai > 0) {
            * = JS_SetPropertyStr(ctx, target_map, "_fontRelCustomProps", arr);
        } else {
            JS_FreeValue(ctx, arr);
        }
    }
}

// =========================================================================
// 9. collectRawComputedMapReadonly & collectRawComputedMap
// =========================================================================

fn rwGetFullCacheProp(pseudo: []const u8): ([*c]const u8)? {
    if (pseudo.len == 0) return "_fullRawBaseCache";
    if (std.mem.eql(u8, pseudo, "::before")) return "_fullRawBeforeCache";
    if (std.mem.eql(u8, pseudo, "::after")) return "_fullRawAfterCache";
    return null;
}

fn rwGetBaseCacheProp(pseudo: []const u8): ([*c]const u8)? {
    if (pseudo.len == 0) return "_rawBaseCache";
    if (std.mem.eql(u8, pseudo, "::before")) return "_rawBeforeCache";
    if (std.mem.eql(u8, pseudo, "::after")) return "_rawAfterCache";
    return null;
}

fn rwGetFlatParent(ctx: *JSContext, n: JSValue): JSValue {
    if (!rwIsValidObj(n)) return jsNull();
    const aslot = rwGetPropStr(ctx, n, "assignedSlot");
    if (rwIsValidObj(aslot)) return aslot;
    JS_FreeValue(ctx, aslot);

    const pel = rwGetPropStr(ctx, n, "parentElement");
    if (rwIsValidObj(pel)) return pel;
    JS_FreeValue(ctx, pel);

    const pn = rwGetPropStr(ctx, n, "parentNode");
    if (!rwIsValidObj(pn)) {
        JS_FreeValue(ctx, pn);
        return jsNull();
    }
    const nt = rwGetIntProp(ctx, pn, "nodeType", 0);
    if (nt == 11) {
        const h = rwGetPropStr(ctx, pn, "host");
        JS_FreeValue(ctx, pn);
        if (rwIsValidObj(h)) return h;
        JS_FreeValue(ctx, h);
        return jsNull();
    }
    if (nt == 1) return pn;
    JS_FreeValue(ctx, pn);
    return jsNull();
}

fn rwIsHighlightPseudo(pseudo: []const u8): bool {
    return std.mem.eql(u8, pseudo, "::selection") ||
        std.mem.eql(u8, pseudo, "::target-text") ||
        std.mem.eql(u8, pseudo, "::search-text") ||
        std.mem.eql(u8, pseudo, "::spelling-error") ||
        std.mem.eql(u8, pseudo, "::grammar-error") ||
        rwStartsWith(pseudo, "::highlight(");
}

fn rwValidateValCheckProps(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, computed_map: JSValue, fallback_map: JSValue) {
    const is_valid_fn = rwGetPropStr(ctx, global_obj, "__capsurf_isValidCssValue");
    defer JS_FreeValue(ctx, is_valid_fn);
    if (!JS_IsFunction(ctx, is_valid_fn)) return;

    for (vp of VAL_CHECK_PROPS) {
        if (rwMapHas(ctx, computed_map, vp)) {
            const vv = rwTrim(rwMapGetStr(ctx, alloc, computed_map, vp) ?? "");
            if (!rwIsCssWideKeyword(vv)) {
                const j_vp = jsNewString(ctx, vp);
                const j_vv = jsNewString(ctx, vv);
                let args: [2]JSValue = [j_vp, j_vv];
                const vr = JS_Call(ctx, is_valid_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, j_vp);
                JS_FreeValue(ctx, j_vv);
                const ok = if (jsIsException(vr)) blk: { rwClearEx(ctx); break :blk true; } else JS_ToBool(ctx, vr) > 0;
                JS_FreeValue(ctx, vr);
                if (!ok) {
                    if (rwIsValidObj(fallback_map) && rwMapHas(ctx, fallback_map, vp)) {
                        const fv = rwMapGet(ctx, fallback_map, vp);
                        rwMapSetVal(ctx, computed_map, vp, fv);
                        JS_FreeValue(ctx, fv);
                    } else {
                        rwMapDelete(ctx, computed_map, vp);
                    }
                }
            }
        }
    }
}

const RegPropWideMeta = struct {
    inherits: bool,
    has_init: bool,
    init_val: []const u8,
};

fn rwGetRegPropWideMeta(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, prop: []const u8): RegPropWideMeta {
    let meta = RegPropWideMeta{ inherits: true, has_init: false, init_val: "" };
    if (!rwStartsWith(prop, "--")) return meta;
    const reg = rwGetRegisteredProp(ctx, global_obj, prop);
    defer JS_FreeValue(ctx, reg);
    if (!rwIsValidObj(reg)) return meta;
    const inh_v = rwGetPropStr(ctx, reg, "inherits");
    if (inh_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, inh_v) == 0) {
        meta.inherits = false;
    }
    JS_FreeValue(ctx, inh_v);
    const iv_v = rwGetPropStr(ctx, reg, "initialValue");
    defer JS_FreeValue(ctx, iv_v);
    if (!rwIsNullOrUndef(iv_v)) {
        meta.has_init = true;
        meta.init_val = rwToStringOrEmpty(ctx, alloc, iv_v);
    }
    return meta;
}

fn rwResolveCssWideKeywordsInMap(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    target_map: JSValue,
    element: JSValue,
    normalized_pseudo: []const u8,
    ancestors: []const JSValue,
) {
    const entries = rwMapEntriesArray(ctx, global_obj, target_map);
    defer JS_FreeValue(ctx, entries);
    const len = rwGetArrayLen(ctx, entries);

    let ua_map: JSValue = jsNull();
    let ua_map_init = false;
    defer if (ua_map_init) JS_FreeValue(ctx, ua_map);

    const prev_layer_snap = rwGetPropStr(ctx, target_map, "_prevLayerSnap");
    defer JS_FreeValue(ctx, prev_layer_snap);
    const has_prev_layer_snap = rwIsValidObj(prev_layer_snap);

    const prev_rule_snap = rwGetPropStr(ctx, target_map, "_prevRuleSnap");
    defer JS_FreeValue(ctx, prev_rule_snap);
    const has_prev_rule_snap = rwIsValidObj(prev_rule_snap);

    let i: u32 = 0;
    while (i < len) : (i += 1) {
        const pair = JS_GetPropertyUint32(ctx, entries, i);
        defer JS_FreeValue(ctx, pair);
        const ck_v = JS_GetPropertyUint32(ctx, pair, 0);
        const cv_v = JS_GetPropertyUint32(ctx, pair, 1);
        defer JS_FreeValue(ctx, ck_v);
        defer JS_FreeValue(ctx, cv_v);

        const ck = rwToStringOrEmpty(ctx, alloc, ck_v);
        let low = rwToLowerAlloc(alloc, rwTrim(rwToStringOrEmpty(ctx, alloc, cv_v)));
        const is_custom = rwStartsWith(ck, "--");
        const reg_meta = rwGetRegPropWideMeta(ctx, global_obj, alloc, ck);
        const has_reg_init = reg_meta.has_init;
        const reg_init_val = reg_meta.init_val;
        const inh = if (is_custom) reg_meta.inherits else rwIsInheritedCssProp(ck);

        if (std.mem.eql(u8, low, "revert-layer")) {
            if (has_prev_layer_snap && rwMapHas(ctx, prev_layer_snap, ck)) {
                const pv = rwMapGet(ctx, prev_layer_snap, ck);
                rwMapSetVal(ctx, target_map, ck, pv);
                JS_FreeValue(ctx, pv);
                continue;
            }
            low = "unset";
        }
        if (std.mem.eql(u8, low, "revert-rule")) {
            if (has_prev_rule_snap && rwMapHas(ctx, prev_rule_snap, ck)) {
                const pv = rwMapGet(ctx, prev_rule_snap, ck);
                rwMapSetVal(ctx, target_map, ck, pv);
                JS_FreeValue(ctx, pv);
                continue;
            }
            low = "unset";
        }

        if (!is_custom && std.mem.eql(u8, low, "revert")) {
            if (!ua_map_init) {
                ua_map_init = true;
                ua_map = rwNewJsMap(ctx, global_obj, null);
                if (rwIsValidObj(ua_map)) {
                    if (normalized_pseudo.len == 0) {
                        rwApplyHtml5UaMapDefaults(ctx, alloc, element, ua_map, target_map);
                    }
                    const ua_css = rwGetStrProp(ctx, alloc, global_obj, "__capsurf_tty_ua_css_text") ?? "";
                    if (ua_css.len > 0) {
                        const j_ua = jsNewString(ctx, ua_css);
                        rwParseCssRulesInto(ctx, global_obj, element, j_ua, ua_map, normalized_pseudo, null);
                        JS_FreeValue(ctx, j_ua);
                    }
                }
            }
            if (rwIsValidObj(ua_map) && rwMapHas(ctx, ua_map, ck)) {
                const ua_val = rwTrim(rwMapGetStr(ctx, alloc, ua_map, ck) ?? "");
                const ua_low = rwToLowerAlloc(alloc, ua_val);
                if (ua_val.len > 0 && !std.mem.eql(u8, ua_low, "unset") && !std.mem.eql(u8, ua_low, "revert")) {
                    if (std.mem.eql(u8, ua_low, "inherit")) {
                        low = "inherit";
                    } else if (std.mem.eql(u8, ua_low, "initial")) {
                        low = "initial";
                    } else {
                        rwMapSetStr(ctx, target_map, ck, ua_val);
                        continue;
                    }
                }
            }
        }

        if (std.mem.eql(u8, low, "inherit") || ((std.mem.eql(u8, low, "unset") || std.mem.eql(u8, low, "revert")) && inh)) {
            let resolved: ([]const u8)? = null;
            let start_idx: isize = if (normalized_pseudo.len > 0) -1 else 0;
            let ai: isize = start_idx;
            while (ai < @as(isize, @intCast(ancestors.len))) : (ai += 1) {
                const anc_el = if (ai == -1) element else blk: {
                    const u_ai: usize = @intCast(ai);
                    break :blk ancestors[u_ai];
                };
                const anc_map = collectRawComputedMapReadonlyImpl(ctx, global_obj, alloc, anc_el, "");
                defer JS_FreeValue(ctx, anc_map);
                if (rwMapHas(ctx, anc_map, ck)) {
                    const av = rwTrim(rwMapGetStr(ctx, alloc, anc_map, ck) ?? "");
                    const alow = rwToLowerAlloc(alloc, av);
                    if (std.mem.eql(u8, alow, "inherit") || ((std.mem.eql(u8, alow, "unset") || std.mem.eql(u8, alow, "revert")) && inh)) continue;
                    if (std.mem.eql(u8, alow, "initial") || std.mem.eql(u8, alow, "unset") || std.mem.eql(u8, alow, "revert")) break;
                    resolved = av;
                    break;
                }
            }
            if (r_val := resolved) {
                rwMapSetStr(ctx, target_map, ck, r_val);
            } else if (has_reg_init) {
                rwMapSetStr(ctx, target_map, ck, reg_init_val);
            } else {
                rwMapDelete(ctx, target_map, ck);
            }
        } else if (std.mem.eql(u8, low, "initial") || ((std.mem.eql(u8, low, "unset") || std.mem.eql(u8, low, "revert")) && !inh)) {
            if (std.mem.eql(u8, ck, "display")) {
                rwMapSetStr(ctx, target_map, "display", "inline");
            } else if (std.mem.eql(u8, ck, "direction")) {
                rwMapSetStr(ctx, target_map, "direction", "ltr");
            } else if (has_reg_init) {
                rwMapSetStr(ctx, target_map, ck, reg_init_val);
            } else {
                rwMapDelete(ctx, target_map, ck);
            }
        }
    }
}

fn rwResolveVarStringQuickLookup(
    ctx_raw: *JSContext!,
    alloc: std.mem.Allocator,
    v_name: []const u8,
    map: JSValue,
    visited: *ManagedStringMap<u8>,
): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    let nv = ManagedStringMap<u8>.init(alloc);
    let vsi: usize = 0;
    while (vsi < visited.slotCount()) : (vsi += 1) {
        if (!visited.isOccupied(vsi)) continue;
        nv.put(visited.keyAt(vsi), 1) catch {};
    }
    nv.put(v_name, 1) catch {};
    const raw_v = rwMapGetStr(ctx, alloc, map, v_name) ?? "";
    const res = rwResolveVarStringQuick(ctx, alloc, raw_v, map, &nv);
    return unsafe { alloc.dupe(u8, res) } catch raw_v;
}

fn rwResolveVarStringQuick(
    ctx_raw: *JSContext!,
    alloc: std.mem.Allocator,
    str: []const u8,
    map: JSValue,
    visited: *ManagedStringMap<u8>,
): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    let cur = str;
    let pass: i32 = 0;
    while (pass < 8 && rwIndexOf(cur, "var(") != null) : (pass += 1) {
        let out = OwnedBytes.init(alloc);
        let i: usize = 0;
        let changed = false;
        while (i < cur.len) {
            const idx_opt = rwIndexOfFrom(cur, "var(", i);
            if (idx_opt == null) {
                out.appendSlice(cur[i..]) catch return cur;
                break;
            }
            const idx = idx_opt.?;
            out.appendSlice(cur[i..idx]) catch return cur;
            let depth: i32 = 1;
            let j: usize = idx + 4;
            let comma_idx: usize? = null;
            while (j < cur.len && depth > 0) {
                const ch = cur[j];
                if (ch == '(') depth += 1
                else if (ch == ')') {
                    depth -= 1;
                    if (depth == 0) break;
                } else if (ch == ',' && depth == 1 && comma_idx == null) {
                    comma_idx = j;
                }
                j += 1;
            }
            if (depth != 0) {
                out.appendSlice(cur[idx..]) catch return cur;
                break;
            }
            const v_name = rwTrim(cur[idx + 4 .. (comma_idx ?? j)]);
            const fb: ([]const u8)? = if (c := comma_idx) cur[c + 1 .. j] else null;
            let rep: ([]const u8)? = null;
            if (rwStartsWith(v_name, "--") && !visited.contains(v_name) && rwMapHas(ctx, map, v_name)) {
                rep = rwResolveVarStringQuickLookup(ctx, alloc, v_name, map, visited);
            } else if (fb != null) {
                rep = rwResolveVarStringQuick(ctx, alloc, fb.?, map, visited);
            }
            if (r_s := rep) {
                out.appendSlice(r_s) catch return cur;
                changed = true;
            } else {
                out.appendSlice(cur[idx .. j + 1]) catch return cur;
            }
            i = j + 1;
        }
        cur = out.toOwnedSlice() catch "";
        if (!changed) break;
    }
    return cur;
}

fn collectRawComputedMapReadonlyImpl(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, element: JSValue, normalized_pseudo: []const u8): JSValue {
    if (!rwIsValidObj(element) || rwGetIntProp(ctx, element, "nodeType", 0) != 1) {
        return collectRawComputedMapCore(ctx, global_obj, alloc, element, normalized_pseudo, false);
    }
    const ctx_ptr = unsafe { @intFromPtr(ctx) };
    const el_ptr = element.u.uint64;
    const p_hash = rwPseudoHash(normalized_pseudo);
    if (g_rw_vp_depth > 0 && g_rw_ro_cache_len > 0) {
        let ci: usize = 0;
        while (ci < g_rw_ro_cache_len) : (ci += 1) {
            if (g_rw_ro_cache[ci].ctx_ptr == ctx_ptr &&
                g_rw_ro_cache[ci].el_ptr == el_ptr &&
                g_rw_ro_cache[ci].pseudo_hash == p_hash)
            {
                return JS_DupValue(ctx, g_rw_ro_cache[ci].map);
            }
        }
    }
    const map = collectRawComputedMapCore(ctx, global_obj, alloc, element, normalized_pseudo, true);
    if (g_rw_vp_depth > 0 && rwIsValidObj(map) && g_rw_ro_cache_len < 32) {
        g_rw_ro_cache[g_rw_ro_cache_len] = RwReadonlyCacheEntry{
            ctx_ptr: ctx_ptr,
            el_ptr: el_ptr,
            pseudo_hash: p_hash,
            map: JS_DupValue(ctx, map),
        };
        g_rw_ro_cache_len += 1;
    }
    return map;
}

fn rwFormatPxStr(alloc: std.mem.Allocator, raw_v: f64): ([]const u8)? {
    if (@abs(raw_v) < 1e-7) return unsafe { alloc.dupe(u8, "0px") } catch null;
    const rounded = @round(raw_v);
    let buf: [64]u8 = [0; 64];
    if (@abs(raw_v - rounded) < 1e-6) {
        const iv: i64 = @intFromFloat(rounded);
        const s = std.fmt.bufPrint(&buf, "{d}px", .{iv}) catch return null;
        return unsafe { alloc.dupe(u8, s) } catch null;
    }
    const scaled = @round(raw_v * 1000000.0) / 1000000.0;
    const s = std.fmt.bufPrint(&buf, "{d:.6}", .{scaled}) catch return null;
    let end = s.len;
    if (std.mem.indexOfScalar(u8, s, '.') != null) {
        while (end > 0 && s[end - 1] == '0') : (end -= 1) {}
        if (end > 0 && s[end - 1] == '.') end -= 1;
    }
    return unsafe { std.fmt.allocPrint(alloc, "{s}px", .{s[0..end]}) } catch null;
}

fn rwParseHtmlDimensionAttr(alloc: std.mem.Allocator, raw_in: []const u8, ignore_zero: bool): ([]const u8)? {
    const raw = rwTrim(raw_in);
    if (raw.len == 0) return null;
    let i: usize = 0;
    let has_digit = false;
    while (i < raw.len && raw[i] >= '0' && raw[i] <= '9') : (i += 1) {
        has_digit = true;
    }
    if (!has_digit) return null;
    let dot_idx: usize = i;
    if (i < raw.len && raw[i] == '.') {
        dot_idx = i;
        i += 1;
        while (i < raw.len && raw[i] >= '0' && raw[i] <= '9') : (i += 1) {}
    }
    const num_str = raw[0..i];
    if (ignore_zero) {
        const val = std.fmt.parseFloat(f64, num_str) catch return null;
        if (val <= 0.0) return null;
    }
    * = dot_idx;
    const is_pct = i < raw.len && raw[i] == '%';
    if (is_pct) {
        return unsafe { std.fmt.allocPrint(alloc, "{s}%", .{num_str}) } catch null;
    }
    return unsafe { std.fmt.allocPrint(alloc, "{s}px", .{num_str}) } catch null;
}

fn rwIsHtmlBodyEl(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue): bool {
    const ns_v = JS_GetPropertyStr(ctx, element, "namespaceURI");
    defer JS_FreeValue(ctx, ns_v);
    if (ns_v.tag == JS_TAG_NULL) return false;
    if (ns_v.tag == JS_TAG_STRING) {
        const ns_s = rwToAllocStr(ctx, alloc, ns_v) ?? "";
        if (!std.mem.eql(u8, ns_s, "http://www.w3.org/1999/xhtml")) return false;
    }
    const ln_v = JS_GetPropertyStr(ctx, element, "localName");
    defer JS_FreeValue(ctx, ln_v);
    if (ln_v.tag == JS_TAG_STRING) {
        const ln_s = rwToAllocStr(ctx, alloc, ln_v) ?? "";
        if (!std.mem.eql(u8, ln_s, "body")) return false;
    }
    return true;
}

fn rwApplyAttrUaDefaults(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue, el_tag_ua: []const u8, map: JSValue) {
    if (std.mem.eql(u8, el_tag_ua, "font")) {
        const fsz = rwTrim(rwGetAttribute(ctx, alloc, element, "size") ?? "");
        let mapped: ([]const u8)? = null;
        if (std.mem.eql(u8, fsz, "1")) mapped = "xx-small"
        else if (std.mem.eql(u8, fsz, "2")) mapped = "small"
        else if (std.mem.eql(u8, fsz, "3")) mapped = "medium"
        else if (std.mem.eql(u8, fsz, "4")) mapped = "large"
        else if (std.mem.eql(u8, fsz, "5")) mapped = "x-large"
        else if (std.mem.eql(u8, fsz, "6")) mapped = "xx-large"
        else if (std.mem.eql(u8, fsz, "7")) mapped = "xxx-large";
        if (m := mapped) rwMapSetStr(ctx, map, "font-size", m);
    } else if ((std.mem.eql(u8, el_tag_ua, "a") || std.mem.eql(u8, el_tag_ua, "area")) && rwHasAttribute(ctx, element, "href")) {
        rwMapSetStr(ctx, map, "color", "rgb(0, 0, 238)");
    } else if (std.mem.eql(u8, el_tag_ua, "img")) {
        if (h_attr := rwGetAttribute(ctx, alloc, element, "height")) {
            if (dim := rwParseHtmlDimensionAttr(alloc, h_attr, false)) {
                rwMapSetStr(ctx, map, "height", dim);
            }
        }
        if (b_attr := rwGetAttribute(ctx, alloc, element, "border")) {
            const bt = rwTrim(b_attr);
            let bi: usize = 0;
            while (bi < bt.len && bt[bi] >= '0' && bt[bi] <= '9') : (bi += 1) {}
            if (bi > 0) {
                const bv = std.fmt.parseInt(u32, bt[0..bi], 10) catch 0;
                if (bv > 0) {
                    const bpx = unsafe { std.fmt.allocPrint(alloc, "{d}px", .{bv}) } catch "0px";
                    rwMapSetStr(ctx, map, "border-top-width", bpx);
                    rwMapSetStr(ctx, map, "border-right-width", bpx);
                    rwMapSetStr(ctx, map, "border-bottom-width", bpx);
                    rwMapSetStr(ctx, map, "border-left-width", bpx);
                    rwMapSetStr(ctx, map, "border-top-style", "solid");
                    rwMapSetStr(ctx, map, "border-right-style", "solid");
                    rwMapSetStr(ctx, map, "border-bottom-style", "solid");
                    rwMapSetStr(ctx, map, "border-left-style", "solid");
                }
            }
        }
    } else if (std.mem.eql(u8, el_tag_ua, "table")) {
        if (h_attr := rwGetAttribute(ctx, alloc, element, "height")) {
            if (dim := rwParseHtmlDimensionAttr(alloc, h_attr, true)) {
                rwMapSetStr(ctx, map, "height", dim);
            }
        }
    }
}

fn rwApplyHtml5UaMapDefaults(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    element: JSValue,
    ua_map: JSValue,
    target_map: JSValue,
) {
    if (!rwIsValidObj(element)) return;
    const tag = rwGetTagLower(ctx, alloc, element);
    if (tag.len == 0) return;

    // Display defaults
    if (std.mem.eql(u8, tag, "datalist")) {
        const pop_v = unsafe { JS_GetPropertyStr(ctx, element, "_popoverOpen") };
        const is_open = JS_ToBool(ctx, pop_v) > 0;
        JS_FreeValue(ctx, pop_v);
        rwMapSetStr(ctx, ua_map, "display", if (is_open) "block" else "none");
    } else if (std.mem.eql(u8, tag, "head") || std.mem.eql(u8, tag, "style") || std.mem.eql(u8, tag, "script") ||
        std.mem.eql(u8, tag, "meta") || std.mem.eql(u8, tag, "link") || std.mem.eql(u8, tag, "title") ||
        std.mem.eql(u8, tag, "template") || std.mem.eql(u8, tag, "param") || std.mem.eql(u8, tag, "track") ||
        std.mem.eql(u8, tag, "source") || std.mem.eql(u8, tag, "noscript"))
    {
        rwMapSetStr(ctx, ua_map, "display", "none");
    } else if (std.mem.eql(u8, tag, "a") || std.mem.eql(u8, tag, "abbr") || std.mem.eql(u8, tag, "b") ||
        std.mem.eql(u8, tag, "bdi") || std.mem.eql(u8, tag, "bdo") || std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "code") || std.mem.eql(u8, tag, "data") || std.mem.eql(u8, tag, "dfn") ||
        std.mem.eql(u8, tag, "em") || std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "kbd") ||
        std.mem.eql(u8, tag, "mark") || std.mem.eql(u8, tag, "q") || std.mem.eql(u8, tag, "s") ||
        std.mem.eql(u8, tag, "samp") || std.mem.eql(u8, tag, "small") || std.mem.eql(u8, tag, "span") ||
        std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "sub") || std.mem.eql(u8, tag, "sup") ||
        std.mem.eql(u8, tag, "time") || std.mem.eql(u8, tag, "u") || std.mem.eql(u8, tag, "var") ||
        std.mem.eql(u8, tag, "wbr") || std.mem.eql(u8, tag, "label"))
    {
        rwMapSetStr(ctx, ua_map, "display", "inline");
    } else if (std.mem.eql(u8, tag, "button") || std.mem.eql(u8, tag, "input") || std.mem.eql(u8, tag, "select") ||
        std.mem.eql(u8, tag, "textarea") || std.mem.eql(u8, tag, "img") || std.mem.eql(u8, tag, "video") ||
        std.mem.eql(u8, tag, "audio") || std.mem.eql(u8, tag, "canvas") || std.mem.eql(u8, tag, "iframe") ||
        std.mem.eql(u8, tag, "embed") || std.mem.eql(u8, tag, "object") || std.mem.eql(u8, tag, "progress") ||
        std.mem.eql(u8, tag, "meter"))
    {
        rwMapSetStr(ctx, ua_map, "display", "inline-block");
    } else if (std.mem.eql(u8, tag, "table")) {
        rwMapSetStr(ctx, ua_map, "display", "table");
    } else if (std.mem.eql(u8, tag, "thead")) {
        rwMapSetStr(ctx, ua_map, "display", "table-header-group");
    } else if (std.mem.eql(u8, tag, "tbody")) {
        rwMapSetStr(ctx, ua_map, "display", "table-row-group");
    } else if (std.mem.eql(u8, tag, "tfoot")) {
        rwMapSetStr(ctx, ua_map, "display", "table-footer-group");
    } else if (std.mem.eql(u8, tag, "tr")) {
        rwMapSetStr(ctx, ua_map, "display", "table-row");
    } else if (std.mem.eql(u8, tag, "td") || std.mem.eql(u8, tag, "th")) {
        rwMapSetStr(ctx, ua_map, "display", "table-cell");
    } else if (std.mem.eql(u8, tag, "caption")) {
        rwMapSetStr(ctx, ua_map, "display", "table-caption");
    } else if (std.mem.eql(u8, tag, "col")) {
        rwMapSetStr(ctx, ua_map, "display", "table-column");
    } else if (std.mem.eql(u8, tag, "colgroup")) {
        rwMapSetStr(ctx, ua_map, "display", "table-column-group");
    } else {
        rwMapSetStr(ctx, ua_map, "display", "block");
    }

    // Resolve element font-size for em-based UA margins
    let fs_px: f64 = 16.0;
    let has_fs = false;
    if (rwIsValidObj(target_map) && rwMapHas(ctx, target_map, "font-size")) {
        const fs_raw = rwTrim(rwMapGetStr(ctx, alloc, target_map, "font-size") ?? "");
        if (fs_raw.len > 2 && rwEndsWithIgnoreCase(fs_raw, "px")) {
            if (v := std.fmt.parseFloat(f64, fs_raw[0 .. fs_raw.len - 2]) catch null) {
                fs_px = v;
                has_fs = true;
            }
        }
    }
    if (!has_fs) {
        if (std.mem.eql(u8, tag, "h1")) fs_px = 32.0
        else if (std.mem.eql(u8, tag, "h2")) fs_px = 24.0
        else if (std.mem.eql(u8, tag, "h3")) fs_px = 18.72
        else if (std.mem.eql(u8, tag, "h4")) fs_px = 16.0
        else if (std.mem.eql(u8, tag, "h5")) fs_px = 13.28
        else if (std.mem.eql(u8, tag, "h6")) fs_px = 10.72;
    }

    if (std.mem.eql(u8, tag, "body") && rwIsHtmlBodyEl(ctx, alloc, element)) {
        rwMapSetStr(ctx, ua_map, "margin-top", "8px");
        rwMapSetStr(ctx, ua_map, "margin-right", "8px");
        rwMapSetStr(ctx, ua_map, "margin-bottom", "8px");
        rwMapSetStr(ctx, ua_map, "margin-left", "8px");
    } else if (std.mem.eql(u8, tag, "h1")) {
        rwMapSetStr(ctx, ua_map, "font-size", "32px");
        rwMapSetStr(ctx, ua_map, "font-weight", "700");
        if (mv := rwFormatPxStr(alloc, 0.67 * fs_px)) {
            rwMapSetStr(ctx, ua_map, "margin-top", mv);
            rwMapSetStr(ctx, ua_map, "margin-bottom", mv);
        }
        rwMapSetStr(ctx, ua_map, "margin-left", "0px");
        rwMapSetStr(ctx, ua_map, "margin-right", "0px");
    } else if (std.mem.eql(u8, tag, "h2")) {
        rwMapSetStr(ctx, ua_map, "font-size", "24px");
        rwMapSetStr(ctx, ua_map, "font-weight", "700");
        if (mv := rwFormatPxStr(alloc, 0.83 * fs_px)) {
            rwMapSetStr(ctx, ua_map, "margin-top", mv);
            rwMapSetStr(ctx, ua_map, "margin-bottom", mv);
        }
        rwMapSetStr(ctx, ua_map, "margin-left", "0px");
        rwMapSetStr(ctx, ua_map, "margin-right", "0px");
    } else if (std.mem.eql(u8, tag, "h3")) {
        rwMapSetStr(ctx, ua_map, "font-size", "18.72px");
        rwMapSetStr(ctx, ua_map, "font-weight", "700");
        if (mv := rwFormatPxStr(alloc, 1.0 * fs_px)) {
            rwMapSetStr(ctx, ua_map, "margin-top", mv);
            rwMapSetStr(ctx, ua_map, "margin-bottom", mv);
        }
        rwMapSetStr(ctx, ua_map, "margin-left", "0px");
        rwMapSetStr(ctx, ua_map, "margin-right", "0px");
    } else if (std.mem.eql(u8, tag, "h4")) {
        rwMapSetStr(ctx, ua_map, "font-size", "16px");
        rwMapSetStr(ctx, ua_map, "font-weight", "700");
        if (mv := rwFormatPxStr(alloc, 1.33 * fs_px)) {
            rwMapSetStr(ctx, ua_map, "margin-top", mv);
            rwMapSetStr(ctx, ua_map, "margin-bottom", mv);
        }
        rwMapSetStr(ctx, ua_map, "margin-left", "0px");
        rwMapSetStr(ctx, ua_map, "margin-right", "0px");
    } else if (std.mem.eql(u8, tag, "h5")) {
        rwMapSetStr(ctx, ua_map, "font-size", "13.28px");
        rwMapSetStr(ctx, ua_map, "font-weight", "700");
        if (mv := rwFormatPxStr(alloc, 1.67 * fs_px)) {
            rwMapSetStr(ctx, ua_map, "margin-top", mv);
            rwMapSetStr(ctx, ua_map, "margin-bottom", mv);
        }
        rwMapSetStr(ctx, ua_map, "margin-left", "0px");
        rwMapSetStr(ctx, ua_map, "margin-right", "0px");
    } else if (std.mem.eql(u8, tag, "h6")) {
        rwMapSetStr(ctx, ua_map, "font-size", "10.72px");
        rwMapSetStr(ctx, ua_map, "font-weight", "700");
        if (mv := rwFormatPxStr(alloc, 2.33 * fs_px)) {
            rwMapSetStr(ctx, ua_map, "margin-top", mv);
            rwMapSetStr(ctx, ua_map, "margin-bottom", mv);
        }
        rwMapSetStr(ctx, ua_map, "margin-left", "0px");
        rwMapSetStr(ctx, ua_map, "margin-right", "0px");
    } else if (std.mem.eql(u8, tag, "p") || std.mem.eql(u8, tag, "dl") || std.mem.eql(u8, tag, "pre")) {
        if (mv := rwFormatPxStr(alloc, 1.0 * fs_px)) {
            rwMapSetStr(ctx, ua_map, "margin-top", mv);
            rwMapSetStr(ctx, ua_map, "margin-bottom", mv);
        }
        rwMapSetStr(ctx, ua_map, "margin-left", "0px");
        rwMapSetStr(ctx, ua_map, "margin-right", "0px");
    } else if (std.mem.eql(u8, tag, "ul") || std.mem.eql(u8, tag, "ol")) {
        if (mv := rwFormatPxStr(alloc, 1.0 * fs_px)) {
            rwMapSetStr(ctx, ua_map, "margin-top", mv);
            rwMapSetStr(ctx, ua_map, "margin-bottom", mv);
        }
        rwMapSetStr(ctx, ua_map, "margin-left", "0px");
        rwMapSetStr(ctx, ua_map, "margin-right", "0px");
        rwMapSetStr(ctx, ua_map, "padding-left", "40px");
    } else if (std.mem.eql(u8, tag, "blockquote") || std.mem.eql(u8, tag, "figure")) {
        if (mv := rwFormatPxStr(alloc, 1.0 * fs_px)) {
            rwMapSetStr(ctx, ua_map, "margin-top", mv);
            rwMapSetStr(ctx, ua_map, "margin-bottom", mv);
        }
        rwMapSetStr(ctx, ua_map, "margin-left", "40px");
        rwMapSetStr(ctx, ua_map, "margin-right", "40px");
    } else if (std.mem.eql(u8, tag, "hr")) {
        rwMapSetStr(ctx, ua_map, "margin-top", "8px");
        rwMapSetStr(ctx, ua_map, "margin-bottom", "8px");
        rwMapSetStr(ctx, ua_map, "margin-left", "0px");
        rwMapSetStr(ctx, ua_map, "margin-right", "0px");
        rwMapSetStr(ctx, ua_map, "border-top-width", "1px");
    } else if (std.mem.eql(u8, tag, "iframe")) {
        rwMapSetStr(ctx, ua_map, "border-top-width", "2px");
        rwMapSetStr(ctx, ua_map, "border-right-width", "2px");
        rwMapSetStr(ctx, ua_map, "border-bottom-width", "2px");
        rwMapSetStr(ctx, ua_map, "border-left-width", "2px");
        rwMapSetStr(ctx, ua_map, "border-top-style", "inset");
        rwMapSetStr(ctx, ua_map, "border-right-style", "inset");
        rwMapSetStr(ctx, ua_map, "border-bottom-style", "inset");
        rwMapSetStr(ctx, ua_map, "border-left-style", "inset");
    } else if (std.mem.eql(u8, tag, "b") || std.mem.eql(u8, tag, "strong") || std.mem.eql(u8, tag, "th")) {
        rwMapSetStr(ctx, ua_map, "font-weight", "700");
    } else if (std.mem.eql(u8, tag, "i") || std.mem.eql(u8, tag, "em") || std.mem.eql(u8, tag, "cite") ||
        std.mem.eql(u8, tag, "var") || std.mem.eql(u8, tag, "dfn") || std.mem.eql(u8, tag, "address"))
    {
        rwMapSetStr(ctx, ua_map, "font-style", "italic");
    }

    if (rwHasMethod(ctx, element, "getAttribute")) {
        rwApplyAttrUaDefaults(ctx, alloc, element, tag, ua_map);
    }
}

fn collectRawComputedMapImpl(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, element: JSValue, normalized_pseudo: []const u8): JSValue {
    return collectRawComputedMapCore(ctx, global_obj, alloc, element, normalized_pseudo, false);
}

fn collectRawComputedMapCore(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, element: JSValue, normalized_pseudo: []const u8, readonly_mode: bool): JSValue {
    const prev_vp_depth = g_rw_vp_depth;
    g_rw_vp_depth += 1;
    defer {
        g_rw_vp_depth = prev_vp_depth;
        if (prev_vp_depth == 0) {
            g_rw_vp_has = false;
            g_rw_vp_doc_ptr = 0;
            rwClearReadonlyCache(ctx);
        }
    }
    if (std.mem.eql(u8, normalized_pseudo, "::first-letter") && rwIsValidObj(element) && rwGetIntProp(ctx, element, "nodeType", 0) == 1) {
        const h_map = collectRawComputedMapReadonlyImpl(ctx, global_obj, alloc, element, "");
        defer JS_FreeValue(ctx, h_map);
        const host_disp = rwToLowerAlloc(alloc, rwTrim(rwMapGetStr(ctx, alloc, h_map, "display") ?? ""));
        if (std.mem.eql(u8, host_disp, "flex") || std.mem.eql(u8, host_disp, "inline-flex") || std.mem.eql(u8, host_disp, "grid") || std.mem.eql(u8, host_disp, "inline-grid")) {
            return rwNewJsMap(ctx, global_obj, null);
        }
    }

    const style_nodes = getStyleNodesForElementImpl(ctx, global_obj, alloc, element);
    defer JS_FreeValue(ctx, style_nodes);
    const sn_len = rwGetArrayLen(ctx, style_nodes);

    const cur_dom_epoch = rwGetFloatProp(ctx, global_obj, "__capsurf_domMutationEpoch", 0.0);
    const cur_cssom_epoch = rwGetFloatProp(ctx, global_obj, "__capsurf_cssom_epoch", 0.0);
    const cur_inline_epoch = rwGetFloatProp(ctx, global_obj, "__capsurf_inlineStyleEpoch", 0.0);
    const cur_tree_dom_epoch = cur_dom_epoch - cur_inline_epoch;
    const cur_eff_cssom_epoch = cur_cssom_epoch - cur_inline_epoch;
    let has_cur_anc_inline_sig = false;
    let cur_anc_inline_sig: u64 = 0;
    let has_cur_anc_dom_sig = false;
    let cur_anc_dom_sig: u64 = 0;
    let has_static_tag_chk = false;
    let is_static_cacheable_tag = false;
    let sheets_has_style_attr = false;
    let sheets_has_dom_dep_sel = false;

    let cur_active_el: JSValue = jsNull();
    const od = rwGetPropStr(ctx, element, "ownerDocument");
    if (rwIsValidObj(od)) {
        cur_active_el = rwGetPropStr(ctx, od, "activeElement");
    } else {
        const doc = rwGetPropStr(ctx, global_obj, "document");
        if (rwIsValidObj(doc)) cur_active_el = rwGetPropStr(ctx, doc, "activeElement");
        JS_FreeValue(ctx, doc);
    }
    JS_FreeValue(ctx, od);
    if (cur_active_el.tag == JS_TAG_UNDEFINED) cur_active_el = jsNull();
    defer JS_FreeValue(ctx, cur_active_el);

    const cur_hovered_nid = rwGetIntProp(ctx, global_obj, "__capsurf_hovered_nid", 0);
    const is_before_or_after = std.mem.eql(u8, normalized_pseudo, "::before") || std.mem.eql(u8, normalized_pseudo, "::after");
    const cache_prop_opt = rwGetBaseCacheProp(normalized_pseudo);
    const full_cache_prop_opt = rwGetFullCacheProp(normalized_pseudo);

    const el_inline_self = if (rwIsValidObj(element) && rwHasMethod(ctx, element, "getAttribute"))
        resolveInlineStyleUrlsImpl(ctx, global_obj, alloc, element, rwGetInlineStyleText(ctx, alloc, element))
    else
        "";
    const raw_inline_self = if (normalized_pseudo.len == 0) el_inline_self else "";
    const has_inline_imp = rwIndexOfIgnoreCase(raw_inline_self, "!important") != null;

    let has_anim_state = false;
    const has_anim_fn = rwGetPropStr(ctx, global_obj, "__capsurf_hasCssAnimState");
    defer JS_FreeValue(ctx, has_anim_fn);
    if (JS_IsFunction(ctx, has_anim_fn)) {
        let args: [1]JSValue = [element];
        const ar = JS_Call(ctx, has_anim_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(ar)) rwClearEx(ctx) else {
            has_anim_state = JS_ToBool(ctx, ar) > 0;
            JS_FreeValue(ctx, ar);
        }
    }

    const can_use_full_cache = full_cache_prop_opt != null && sn_len <= 64 && !has_anim_state;
    const can_use_raw_cache = cache_prop_opt != null && (!has_inline_imp || is_before_or_after) && sn_len <= 64;

    let sheet_key: []const u8 = "";
    let computed_map: JSValue = jsNull();
    let hit_base_cache = false;

    if (can_use_full_cache || can_use_raw_cache) {
        let sk_buf = OwnedBytes.init(alloc);
        let si: u32 = 0;
        while (si < sn_len) : (si += 1) {
            const sn = JS_GetPropertyUint32(ctx, style_nodes, si);
            defer JS_FreeValue(ctx, sn);
            if (!rwIsValidObj(sn)) continue;

            let t: []const u8 = "";
            const sh = rwGetPropStr(ctx, sn, "_sheet");
            defer JS_FreeValue(ctx, sh);
            if (rwIsValidObj(sh)) {
                const has_mut = rwGetBoolProp(ctx, sh, "_hasCssomMutation", false);
                const ct = rwGetPropStr(ctx, sh, "_cascadeCssText");
                defer JS_FreeValue(ctx, ct);
                if (ct.tag == JS_TAG_STRING) {
                    const ct_s = rwToAllocStr(ctx, alloc, ct) ?? "";
                    if (has_mut || ct_s.len > 0) {
                        t = ct_s;
                    } else {
                        t = rwGetStrProp(ctx, alloc, sn, "textContent") ?? "";
                    }
                } else {
                    t = rwGetStrProp(ctx, alloc, sn, "textContent") ?? "";
                }
            } else {
                t = rwGetStrProp(ctx, alloc, sn, "textContent") ?? "";
            }

            let h: u32 = 2166136261;
            const cached_ht = rwGetStrProp(ctx, alloc, sn, "_cachedHashText");
            if (cached_ht != null && std.mem.eql(u8, cached_ht.?, t)) {
                h = @intFromFloat(rwGetFloatProp(ctx, sn, "_cachedHashVal", 2166136261.0));
                if (!sheets_has_style_attr && rwGetBoolProp(ctx, sn, "_cachedHasStyleAttrSel", false)) {
                    sheets_has_style_attr = true;
                }
                if (!sheets_has_dom_dep_sel && rwGetBoolProp(ctx, sn, "_cachedHasDomDepSel", false)) {
                    sheets_has_dom_dep_sel = true;
                }
            } else {
                for (ch of t) {
                    h = (h ^ @as(u32, ch)) *% 16777619;
                }
                const has_sa = rwIndexOfIgnoreCase(t, "[style") != null;
                const has_dd = rwSheetTextHasDomDepSel(t);
                * = JS_SetPropertyStr(ctx, sn, "_cachedHashText", jsNewString(ctx, t));
                * = JS_SetPropertyStr(ctx, sn, "_cachedHashVal", jsFloat(@floatFromInt(h)));
                * = JS_SetPropertyStr(ctx, sn, "_cachedHasStyleAttrSel", jsBool(has_sa));
                * = JS_SetPropertyStr(ctx, sn, "_cachedHasDomDepSel", jsBool(has_dd));
                if (has_sa) sheets_has_style_attr = true;
                if (has_dd) sheets_has_dom_dep_sel = true;
            }
            const len_str = unsafe { std.fmt.allocPrint(alloc, "{d}", .{t.len}) } catch "0";
            sk_buf.appendSlice(len_str) catch {};
            sk_buf.appendByte(':') catch {};
            sk_buf.appendSlice(rwU32ToBase36(alloc, h)) catch {};
            sk_buf.appendByte('|') catch {};
        }
        sheet_key = sk_buf.toOwnedSlice() catch "";

        const cur_vp = rwGetElementViewDims(ctx, global_obj, element);
        if (can_use_full_cache && rwIsValidObj(element)) {
            const f_cache = rwGetPropStr(ctx, element, full_cache_prop_opt.?);
            defer JS_FreeValue(ctx, f_cache);
            if (rwIsValidObj(f_cache)) {
                const f_ae = rwGetPropStr(ctx, f_cache, "activeEl");
                defer JS_FreeValue(ctx, f_ae);
                const same_ae = (rwIsNullOrUndef(f_ae) && rwIsNullOrUndef(cur_active_el)) || (rwIsValidObj(f_ae) && rwIsValidObj(cur_active_el) && rwSameJsValue(f_ae, cur_active_el));
                const same_sk = std.mem.eql(u8, rwGetStrProp(ctx, alloc, f_cache, "sheetKey") ?? "", sheet_key);
                const same_in = std.mem.eql(u8, rwGetStrProp(ctx, alloc, f_cache, "elInline") ?? "", el_inline_self);
                const f_base_ok = same_sk && same_ae &&
                    rwGetIntProp(ctx, f_cache, "hoveredNid", -999) == cur_hovered_nid &&
                    rwGetIntProp(ctx, f_cache, "styleCount", -1) == @as(i32, @intCast(sn_len)) &&
                    rwGetFloatProp(ctx, f_cache, "vw", -1.0) == cur_vp.vw &&
                    rwGetFloatProp(ctx, f_cache, "vh", -1.0) == cur_vp.vh &&
                    same_in;
                let f_hit = false;
                if (f_base_ok) {
                    if (rwGetFloatProp(ctx, f_cache, "domEpoch", -1.0) == cur_dom_epoch &&
                        rwGetFloatProp(ctx, f_cache, "cssomEpoch", -1.0) == cur_cssom_epoch) {
                        f_hit = true;
                    } else if (rwGetFloatProp(ctx, f_cache, "effCssomEpoch", -1.0) == cur_eff_cssom_epoch && !sheets_has_style_attr) {
                        if (rwGetFloatProp(ctx, f_cache, "treeDomEpoch", -1.0) == cur_tree_dom_epoch) {
                            const cached_ais = rwGetFloatProp(ctx, f_cache, "ancInlineSig", -1.0);
                            if (cached_ais >= 0.0) {
                                if (!has_cur_anc_inline_sig) {
                                    cur_anc_inline_sig = rwComputeAncInlineSig(ctx, alloc, element) & @as(u64, 0x1fffffffffffff);
                                    has_cur_anc_inline_sig = true;
                                }
                                if (cached_ais == @as(f64, @floatFromInt(cur_anc_inline_sig))) {
                                    f_hit = true;
                                }
                            }
                        }
                        if (!f_hit && normalized_pseudo.len == 0 && !sheets_has_dom_dep_sel) {
                            const cached_ads = rwGetFloatProp(ctx, f_cache, "ancDomSig", -1.0);
                            if (cached_ads >= 0.0) {
                                if (!has_static_tag_chk) {
                                    is_static_cacheable_tag = rwIsStaticCacheableTag(ctx, element);
                                    has_static_tag_chk = true;
                                }
                                if (is_static_cacheable_tag) {
                                    if (!has_cur_anc_dom_sig) {
                                        cur_anc_dom_sig = rwComputeAncDomSig(ctx, alloc, element) & @as(u64, 0x1fffffffffffff);
                                        has_cur_anc_dom_sig = true;
                                    }
                                    if (cached_ads == @as(f64, @floatFromInt(cur_anc_dom_sig))) {
                                        f_hit = true;
                                    }
                                }
                            }
                        }
                    }
                }
                if (f_hit) {
                    const fm = rwGetPropStr(ctx, f_cache, "map");
                    if (readonly_mode && rwIsValidObj(fm)) {
                        return fm;
                    }
                    defer JS_FreeValue(ctx, fm);
                    const cloned = rwNewJsMap(ctx, global_obj, fm);
                    const f_imp = rwGetPropStr(ctx, f_cache, "impKeys");
                    defer JS_FreeValue(ctx, f_imp);
                    if (rwIsValidObj(f_imp) && rwGetIntProp(ctx, f_imp, "size", 0) > 0) {
                        * = JS_SetPropertyStr(ctx, cloned, "_importantKeys", rwNewJsSet(ctx, global_obj, f_imp));
                    }
                    const f_tpl = rwGetPropStr(ctx, f_cache, "varTemplates");
                    defer JS_FreeValue(ctx, f_tpl);
                    if (rwIsValidObj(f_tpl) && rwGetIntProp(ctx, f_tpl, "size", 0) > 0) {
                        * = JS_SetPropertyStr(ctx, cloned, "_varTemplates", rwNewJsMap(ctx, global_obj, f_tpl));
                    }
                    const f_taint = rwGetPropStr(ctx, f_cache, "attrTaintedProps");
                    defer JS_FreeValue(ctx, f_taint);
                    if (JS_IsArray(f_taint)) {
                        * = JS_SetPropertyStr(ctx, cloned, "_attrTaintedProps", JS_DupValue(ctx, f_taint));
                    }
                    const f_fr = rwGetPropStr(ctx, f_cache, "fontRelCustomProps");
                    defer JS_FreeValue(ctx, f_fr);
                    if (JS_IsArray(f_fr)) {
                        * = JS_SetPropertyStr(ctx, cloned, "_fontRelCustomProps", JS_DupValue(ctx, f_fr));
                    }
                    const f_cmw = rwGetPropStr(ctx, f_cache, "calcMixWidth");
                    if (JS_ToBool(ctx, f_cmw) > 0) {
                        * = JS_SetPropertyStr(ctx, cloned, "_calcMixWidth", jsBool(true));
                    }
                    JS_FreeValue(ctx, f_cmw);
                    const f_arw = rwGetPropStr(ctx, f_cache, "attrResolvedWidth");
                    if (JS_ToBool(ctx, f_arw) > 0) {
                        * = JS_SetPropertyStr(ctx, cloned, "_attrResolvedWidth", jsBool(true));
                    }
                    JS_FreeValue(ctx, f_arw);
                    const f_lvh = rwGetPropStr(ctx, f_cache, "linkVarSheetHref");
                    if (f_lvh.tag == JS_TAG_STRING) {
                        * = JS_SetPropertyStr(ctx, cloned, "_linkVarSheetHref", f_lvh);
                    } else {
                        JS_FreeValue(ctx, f_lvh);
                    }
                    return cloned;
                }
            }
        }

        if (can_use_raw_cache && rwIsValidObj(element)) {
            const b_cache = rwGetPropStr(ctx, element, cache_prop_opt.?);
            defer JS_FreeValue(ctx, b_cache);
            if (rwIsValidObj(b_cache)) {
                const b_ae = rwGetPropStr(ctx, b_cache, "activeEl");
                defer JS_FreeValue(ctx, b_ae);
                const same_ae = (rwIsNullOrUndef(b_ae) && rwIsNullOrUndef(cur_active_el)) || (rwIsValidObj(b_ae) && rwIsValidObj(cur_active_el) && rwSameJsValue(b_ae, cur_active_el));
                const same_sk = std.mem.eql(u8, rwGetStrProp(ctx, alloc, b_cache, "sheetKey") ?? "", sheet_key);
                const same_in = !is_before_or_after || std.mem.eql(u8, rwGetStrProp(ctx, alloc, b_cache, "elInline") ?? "", el_inline_self);
                const b_base_ok = same_sk && same_ae &&
                    rwGetIntProp(ctx, b_cache, "hoveredNid", -999) == cur_hovered_nid &&
                    rwGetIntProp(ctx, b_cache, "styleCount", -1) == @as(i32, @intCast(sn_len)) &&
                    same_in;
                let b_hit = false;
                if (b_base_ok) {
                    if (rwGetFloatProp(ctx, b_cache, "domEpoch", -1.0) == cur_dom_epoch &&
                        rwGetFloatProp(ctx, b_cache, "cssomEpoch", -1.0) == cur_cssom_epoch) {
                        b_hit = true;
                    } else if (rwGetFloatProp(ctx, b_cache, "effCssomEpoch", -1.0) == cur_eff_cssom_epoch &&
                               rwGetFloatProp(ctx, b_cache, "treeDomEpoch", -1.0) == cur_tree_dom_epoch &&
                               !sheets_has_style_attr) {
                        const cached_ais = rwGetFloatProp(ctx, b_cache, "ancInlineSig", -1.0);
                        if (cached_ais >= 0.0) {
                            if (!has_cur_anc_inline_sig) {
                                cur_anc_inline_sig = rwComputeAncInlineSig(ctx, alloc, element) & @as(u64, 0x1fffffffffffff);
                                has_cur_anc_inline_sig = true;
                            }
                            if (cached_ais == @as(f64, @floatFromInt(cur_anc_inline_sig))) {
                                b_hit = true;
                            }
                        }
                    }
                }
                if (b_hit) {
                    const bm = rwGetPropStr(ctx, b_cache, "baseMap");
                    defer JS_FreeValue(ctx, bm);
                    computed_map = rwNewJsMap(ctx, global_obj, bm);
                    const b_imp = rwGetPropStr(ctx, b_cache, "impKeys");
                    defer JS_FreeValue(ctx, b_imp);
                    if (rwIsValidObj(b_imp) && rwGetIntProp(ctx, b_imp, "size", 0) > 0) {
                        * = JS_SetPropertyStr(ctx, computed_map, "_importantKeys", rwNewJsSet(ctx, global_obj, b_imp));
                    }
                    const b_lvh = rwGetPropStr(ctx, b_cache, "linkVarSheetHref");
                    if (b_lvh.tag == JS_TAG_STRING) {
                        * = JS_SetPropertyStr(ctx, computed_map, "_linkVarSheetHref", b_lvh);
                    } else {
                        JS_FreeValue(ctx, b_lvh);
                    }
                    if (raw_inline_self.len > 0) {
                        rwParseDeclarationsBlockInto(ctx, global_obj, element, raw_inline_self, computed_map, null);
                    }
                    hit_base_cache = true;
                }
            }
        }
    }

    if (!rwIsValidObj(computed_map)) {
        computed_map = rwNewJsMap(ctx, global_obj, null);
        if (can_use_raw_cache) {
            * = JS_SetPropertyStr(ctx, computed_map, "_skipInline", jsBool(true));
        }
    }

    let ancestors = ManagedVec<JSValue>.init(alloc);
    defer {
        for (anc of ancestors.items) JS_FreeValue(ctx, anc);
    }

    if (!hit_base_cache) {
        const p = rwGetFlatParent(ctx, element);
        let anc_cur = if (rwIsValidObj(p)) JS_DupValue(ctx, p) else jsNull();
        let has_details_anc = false;
        while (rwIsValidObj(anc_cur) && rwGetIntProp(ctx, anc_cur, "nodeType", 0) == 1) {
            ancestors.push(anc_cur) catch { JS_FreeValue(ctx, anc_cur); break; };
            if (!has_details_anc && std.mem.eql(u8, rwGetTagLower(ctx, alloc, anc_cur), "details")) {
                has_details_anc = true;
            }
            anc_cur = rwGetFlatParent(ctx, anc_cur);
        }
        JS_FreeValue(ctx, anc_cur);

        const el_root_for_anc = rwGetRootNode(ctx, element);
        defer JS_FreeValue(ctx, el_root_for_anc);
        const is_hl_pseudo = rwIsHighlightPseudo(normalized_pseudo);

        if (!is_hl_pseudo && !has_details_anc && rwIsValidObj(p) && rwGetIntProp(ctx, p, "nodeType", 0) == 1) {
            const p_raw_map = collectRawComputedMapReadonlyImpl(ctx, global_obj, alloc, p, "");
            defer JS_FreeValue(ctx, p_raw_map);
            let p_tpl = rwGetPropStr(ctx, p_raw_map, "_varTemplates");
            if (!rwIsValidObj(p_tpl)) {
                JS_FreeValue(ctx, p_tpl);
                if (fp := rwGetFullCacheProp("")) {
                    const p_fc = rwGetPropStr(ctx, p, fp);
                    defer JS_FreeValue(ctx, p_fc);
                    if (rwIsValidObj(p_fc)) {
                        p_tpl = rwGetPropStr(ctx, p_fc, "varTemplates");
                    } else {
                        p_tpl = jsNull();
                    }
                } else {
                    p_tpl = jsNull();
                }
            }
            defer JS_FreeValue(ctx, p_tpl);
            const has_p_tpl = rwIsValidObj(p_tpl);
            const p_entries = rwMapEntriesArray(ctx, global_obj, p_raw_map);
            defer JS_FreeValue(ctx, p_entries);
            const plen = rwGetArrayLen(ctx, p_entries);
            let pi: u32 = 0;
            while (pi < plen) : (pi += 1) {
                const pair = JS_GetPropertyUint32(ctx, p_entries, pi);
                defer JS_FreeValue(ctx, pair);
                const kv = JS_GetPropertyUint32(ctx, pair, 0);
                const vv = JS_GetPropertyUint32(ctx, pair, 1);
                defer JS_FreeValue(ctx, kv);
                defer JS_FreeValue(ctx, vv);
                const ks = rwToStringOrEmpty(ctx, alloc, kv);
                if (rwStartsWith(ks, "--")) {
                    const reg = rwGetRegisteredProp(ctx, global_obj, ks);
                    defer JS_FreeValue(ctx, reg);
                    const is_reg = rwIsValidObj(reg);
                    if (is_reg) {
                        const inh_v = rwGetPropStr(ctx, reg, "inherits");
                        const is_false = inh_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, inh_v) == 0;
                        JS_FreeValue(ctx, inh_v);
                        if (is_false) continue;
                    }
                    let used_tpl = false;
                    if (!is_reg && has_p_tpl && rwMapHas(ctx, p_tpl, ks)) {
                        if (tv := rwMapGetStr(ctx, alloc, p_tpl, ks)) {
                            if (rwHasDeferredRandomCall(tv)) {
                                rwMapSetStr(ctx, computed_map, ks, tv);
                                used_tpl = true;
                            }
                        }
                    }
                    if (!used_tpl) {
                        rwMapSetVal(ctx, computed_map, ks, vv);
                    }
                } else if (rwIsInheritedCssProp(ks)) {
                    rwMapSetVal(ctx, computed_map, ks, vv);
                }
            }
        } else {
            let ai: i64 = @as(i64, ancestors.items.len) - 1;
            while (ai >= 0) : (ai -= 1) {
                const u_ai: usize = @intCast(ai);
                const anc = ancestors.items[u_ai];
                const anc_root = rwGetRootNode(ctx, anc);
                defer JS_FreeValue(ctx, anc_root);
                const same_root = (rwIsNullOrUndef(anc_root) && rwIsNullOrUndef(el_root_for_anc)) || (rwIsValidObj(anc_root) && rwIsValidObj(el_root_for_anc) && rwSameJsValue(anc_root, el_root_for_anc));
                const anc_style_nodes = if (same_root) JS_DupValue(ctx, style_nodes) else getStyleNodesForElementImpl(ctx, global_obj, alloc, anc);
                defer JS_FreeValue(ctx, anc_style_nodes);

                const anc_map = rwNewJsMap(ctx, global_obj, null);
                defer JS_FreeValue(ctx, anc_map);
                collectElementOwnDeclarationsImpl(ctx, global_obj, alloc, anc, anc_style_nodes, "", anc_map);
                const a_entries = rwMapEntriesArray(ctx, global_obj, anc_map);
                defer JS_FreeValue(ctx, a_entries);
                const alen = rwGetArrayLen(ctx, a_entries);
                let aei: u32 = 0;
                while (aei < alen) : (aei += 1) {
                    const pair = JS_GetPropertyUint32(ctx, a_entries, aei);
                    defer JS_FreeValue(ctx, pair);
                    const kv = JS_GetPropertyUint32(ctx, pair, 0);
                    const vv = JS_GetPropertyUint32(ctx, pair, 1);
                    defer JS_FreeValue(ctx, kv);
                    defer JS_FreeValue(ctx, vv);
                    const ks = rwToStringOrEmpty(ctx, alloc, kv);
                    if (rwStartsWith(ks, "--")) {
                        const reg = rwGetRegisteredProp(ctx, global_obj, ks);
                        defer JS_FreeValue(ctx, reg);
                        if (rwIsValidObj(reg)) {
                            const inh_v = rwGetPropStr(ctx, reg, "inherits");
                            const is_false = inh_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, inh_v) == 0;
                            JS_FreeValue(ctx, inh_v);
                            if (is_false) continue;
                        }
                        rwMapSetVal(ctx, computed_map, ks, vv);
                    } else if (rwIsInheritedCssProp(ks)) {
                        rwMapSetVal(ctx, computed_map, ks, vv);
                    }
                }

                if (is_hl_pseudo) {
                    const hl_anc_map = rwNewJsMap(ctx, global_obj, null);
                    defer JS_FreeValue(ctx, hl_anc_map);
                    collectElementOwnDeclarationsImpl(ctx, global_obj, alloc, anc, anc_style_nodes, normalized_pseudo, hl_anc_map);
                    const hl_entries = rwMapEntriesArray(ctx, global_obj, hl_anc_map);
                    defer JS_FreeValue(ctx, hl_entries);
                    const hlen = rwGetArrayLen(ctx, hl_entries);
                    let hi: u32 = 0;
                    while (hi < hlen) : (hi += 1) {
                        const pair = JS_GetPropertyUint32(ctx, hl_entries, hi);
                        defer JS_FreeValue(ctx, pair);
                        const hkv = JS_GetPropertyUint32(ctx, pair, 0);
                        const hvv = JS_GetPropertyUint32(ctx, pair, 1);
                        defer JS_FreeValue(ctx, hkv);
                        defer JS_FreeValue(ctx, hvv);
                        const hks = rwToStringOrEmpty(ctx, alloc, hkv);
                        if (!rwStartsWith(hks, "--")) rwMapSetVal(ctx, computed_map, hks, hvv);
                    }
                    if (rwMapHas(ctx, hl_anc_map, "text-shadow")) {
                        const anc_used = rwNewJsMap(ctx, global_obj, null);
                        defer JS_FreeValue(ctx, anc_used);
                        collectElementOwnDeclarationsImpl(ctx, global_obj, alloc, anc, anc_style_nodes, "", anc_used);
                        const fs_str = rwMapGetStr(ctx, alloc, anc_used, "font-size") ?? (rwMapGetStr(ctx, alloc, computed_map, "font-size") ?? "16px");
                        const anc_fs = rwEvalCssLengthExpr(ctx, global_obj, fs_str, 16.0, 16.0, null) ?? 16.0;
                        const col_raw = rwMapGetStr(ctx, alloc, anc_used, "color") ?? "rgb(0, 0, 0)";
                        const nsc_fn = rwGetPropStr(ctx, global_obj, "__capsurf_normalizeSingleColor");
                        defer JS_FreeValue(ctx, nsc_fn);
                        let anc_col: JSValue = jsNewString(ctx, col_raw);
                        if (JS_IsFunction(ctx, nsc_fn)) {
                            let cargs: [1]JSValue = [anc_col];
                            const nc = JS_Call(ctx, nsc_fn, global_obj, 1, unsafe { @ptrCast(&cargs[0]) });
                            if (!jsIsException(nc)) {
                                JS_FreeValue(ctx, anc_col);
                                anc_col = nc;
                            } else {
                                rwClearEx(ctx);
                            }
                        }
                        defer JS_FreeValue(ctx, anc_col);
                        const tsh_raw = rwMapGet(ctx, hl_anc_map, "text-shadow");
                        defer JS_FreeValue(ctx, tsh_raw);
                        let tsh_args: [3]JSValue = [tsh_raw, jsFloat(anc_fs), anc_col];
                        const tsh_v = rwCallWinHelper(ctx, global_obj, "__capsurf_win_resolveTextShadowValue", "resolveTextShadowValue", 3, unsafe { @ptrCast(&tsh_args[0]) });
                        defer JS_FreeValue(ctx, tsh_v);
                        if (JS_ToBool(ctx, tsh_v) > 0) {
                            rwMapSetVal(ctx, computed_map, "text-shadow", tsh_v);
                        }
                    }
                }

                if (std.mem.eql(u8, rwGetTagLower(ctx, alloc, anc), "details")) {
                    const direct_child = if (ai > 0) blk: {
                        const u_ai1: usize = @intCast(ai - 1);
                        break :blk ancestors.items[u_ai1];
                    } else element;
                    if (!std.mem.eql(u8, rwGetTagLower(ctx, alloc, direct_child), "summary")) {
                        const dc_map = rwNewJsMap(ctx, global_obj, null);
                        defer JS_FreeValue(ctx, dc_map);
                        collectElementOwnDeclarationsImpl(ctx, global_obj, alloc, anc, anc_style_nodes, "::details-content", dc_map);
                        const dc_entries = rwMapEntriesArray(ctx, global_obj, dc_map);
                        defer JS_FreeValue(ctx, dc_entries);
                        const dlen = rwGetArrayLen(ctx, dc_entries);
                        let di: u32 = 0;
                        while (di < dlen) : (di += 1) {
                            const pair = JS_GetPropertyUint32(ctx, dc_entries, di);
                            defer JS_FreeValue(ctx, pair);
                            const kv = JS_GetPropertyUint32(ctx, pair, 0);
                            const vv = JS_GetPropertyUint32(ctx, pair, 1);
                            defer JS_FreeValue(ctx, kv);
                            defer JS_FreeValue(ctx, vv);
                            const ks = rwToStringOrEmpty(ctx, alloc, kv);
                            if (rwIsInheritedCssProp(ks)) rwMapSetVal(ctx, computed_map, ks, vv);
                        }
                    }
                }
            }
        }
        JS_FreeValue(ctx, p);
    }

    if (!hit_base_cache && normalized_pseudo.len > 0) {
        const el_map = collectRawComputedMapReadonlyImpl(ctx, global_obj, alloc, element, "");
        defer JS_FreeValue(ctx, el_map);
        const e_entries = rwMapEntriesArray(ctx, global_obj, el_map);
        defer JS_FreeValue(ctx, e_entries);
        const elen = rwGetArrayLen(ctx, e_entries);
        let ei: u32 = 0;
        while (ei < elen) : (ei += 1) {
            const pair = JS_GetPropertyUint32(ctx, e_entries, ei);
            defer JS_FreeValue(ctx, pair);
            const kv = JS_GetPropertyUint32(ctx, pair, 0);
            const vv = JS_GetPropertyUint32(ctx, pair, 1);
            defer JS_FreeValue(ctx, kv);
            defer JS_FreeValue(ctx, vv);
            const ks = rwToStringOrEmpty(ctx, alloc, kv);
            if (rwStartsWith(ks, "--")) {
                const reg = rwGetRegisteredProp(ctx, global_obj, ks);
                defer JS_FreeValue(ctx, reg);
                if (rwIsValidObj(reg)) {
                    const inh_v = rwGetPropStr(ctx, reg, "inherits");
                    const is_false = inh_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, inh_v) == 0;
                    JS_FreeValue(ctx, inh_v);
                    if (is_false) continue;
                }
                rwMapSetVal(ctx, computed_map, ks, vv);
            } else if (rwIsInheritedCssProp(ks)) {
                rwMapSetVal(ctx, computed_map, ks, vv);
            }
        }
    }

    const pre_own = rwNewJsMap(ctx, global_obj, null);
    defer JS_FreeValue(ctx, pre_own);
    for (vp of VAL_CHECK_PROPS) {
        if (rwMapHas(ctx, computed_map, vp)) {
            const pv = rwMapGet(ctx, computed_map, vp);
            rwMapSetVal(ctx, pre_own, vp, pv);
            JS_FreeValue(ctx, pv);
        }
    }

    if (hit_base_cache) {
        const b_cache = rwGetPropStr(ctx, element, cache_prop_opt.?);
        defer JS_FreeValue(ctx, b_cache);
        if (rwIsValidObj(b_cache)) {
            const b_anc = rwGetPropStr(ctx, b_cache, "ancestors");
            defer JS_FreeValue(ctx, b_anc);
            if (rwIsValidObj(b_anc)) {
                const blen = rwGetArrayLen(ctx, b_anc);
                let bi: u32 = 0;
                while (bi < blen) : (bi += 1) {
                    const av = JS_GetPropertyUint32(ctx, b_anc, bi);
                    ancestors.push(av) catch { JS_FreeValue(ctx, av); };
                }
            }
        }
    } else if (std.mem.eql(u8, normalized_pseudo, "::marker")) {
        const list_props: [3][]const u8 = ["list-style-image", "list-style-position", "list-style-type"];
        let saved_has: [3]bool = [false, false, false];
        let saved_vals: [3]JSValue = [jsUndefined(), jsUndefined(), jsUndefined()];
        let li: usize = 0;
        while (li < 3) : (li += 1) {
            if (rwMapHas(ctx, computed_map, list_props[li])) {
                saved_has[li] = true;
                saved_vals[li] = rwMapGet(ctx, computed_map, list_props[li]);
            }
        }
        collectElementOwnDeclarationsImpl(ctx, global_obj, alloc, element, style_nodes, normalized_pseudo, computed_map);
        li = 0;
        while (li < 3) : (li += 1) {
            if (saved_has[li]) {
                rwMapSetVal(ctx, computed_map, list_props[li], saved_vals[li]);
                JS_FreeValue(ctx, saved_vals[li]);
            } else {
                rwMapDelete(ctx, computed_map, list_props[li]);
            }
        }
    } else {
        let saved_inh_ts: JSValue = jsUndefined();
        let has_saved_inh_ts = false;
        if (rwMapHas(ctx, computed_map, "tab-size")) {
            saved_inh_ts = rwMapGet(ctx, computed_map, "tab-size");
            has_saved_inh_ts = true;
            rwMapDelete(ctx, computed_map, "tab-size");
        }
        collectElementOwnDeclarationsImpl(ctx, global_obj, alloc, element, style_nodes, normalized_pseudo, computed_map);
        if (rwMapHas(ctx, computed_map, "tab-size")) {
            const own_ts_s = rwTrim(rwMapGetStr(ctx, alloc, computed_map, "tab-size") ?? "");
            if (rwEqlIgnoreCase(own_ts_s, "inherit") || rwEqlIgnoreCase(own_ts_s, "unset") || rwEqlIgnoreCase(own_ts_s, "revert")) {
                rwMapSetStr(ctx, computed_map, "__tabSizeInherited", "1");
            }
        } else if (has_saved_inh_ts) {
            rwMapSetVal(ctx, computed_map, "tab-size", saved_inh_ts);
            rwMapSetStr(ctx, computed_map, "__tabSizeInherited", "1");
        }
        JS_FreeValue(ctx, saved_inh_ts);
    }

    rwValidateValCheckProps(ctx, global_obj, alloc, computed_map, pre_own);
    rwResolveCssWideKeywordsInMap(ctx, global_obj, alloc, computed_map, element, normalized_pseudo, ancestors.items);

    if (rwGetBoolProp(ctx, computed_map, "_skipInline", false) && cache_prop_opt != null) {
        rwDeletePropStr(ctx, computed_map, "_skipInline");
        const base_snap = rwNewJsMap(ctx, global_obj, computed_map);
        const c_imp = rwGetPropStr(ctx, computed_map, "_importantKeys");
        defer JS_FreeValue(ctx, c_imp);
        const imp_snap = if (rwIsValidObj(c_imp)) rwNewJsSet(ctx, global_obj, c_imp) else jsNull();

        const anc_js_arr = JS_NewArray(ctx);
        let a_idx: u32 = 0;
        for (anc of ancestors.items) rwArrayPush(ctx, anc_js_arr, &a_idx, anc);

        if (!has_cur_anc_inline_sig) {
            cur_anc_inline_sig = rwComputeAncInlineSig(ctx, alloc, element) & @as(u64, 0x1fffffffffffff);
            has_cur_anc_inline_sig = true;
        }
        const b_obj = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, b_obj, "domEpoch", jsFloat(cur_dom_epoch));
        * = JS_SetPropertyStr(ctx, b_obj, "cssomEpoch", jsFloat(cur_cssom_epoch));
        * = JS_SetPropertyStr(ctx, b_obj, "treeDomEpoch", jsFloat(cur_tree_dom_epoch));
        * = JS_SetPropertyStr(ctx, b_obj, "effCssomEpoch", jsFloat(cur_eff_cssom_epoch));
        * = JS_SetPropertyStr(ctx, b_obj, "ancInlineSig", jsFloat(@as(f64, @floatFromInt(cur_anc_inline_sig))));
        * = JS_SetPropertyStr(ctx, b_obj, "sheetKey", jsNewString(ctx, sheet_key));
        * = JS_SetPropertyStr(ctx, b_obj, "activeEl", JS_DupValue(ctx, cur_active_el));
        * = JS_SetPropertyStr(ctx, b_obj, "hoveredNid", jsInt(cur_hovered_nid));
        * = JS_SetPropertyStr(ctx, b_obj, "styleCount", jsInt(@intCast(sn_len)));
        * = JS_SetPropertyStr(ctx, b_obj, "elInline", jsNewString(ctx, el_inline_self));
        * = JS_SetPropertyStr(ctx, b_obj, "baseMap", JS_DupValue(ctx, base_snap));
        * = JS_SetPropertyStr(ctx, b_obj, "impKeys", imp_snap);
        * = JS_SetPropertyStr(ctx, b_obj, "ancestors", anc_js_arr);
        const b_lvh_save = rwGetPropStr(ctx, computed_map, "_linkVarSheetHref");
        if (b_lvh_save.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, b_obj, "linkVarSheetHref", b_lvh_save);
        } else {
            JS_FreeValue(ctx, b_lvh_save);
        }
        * = JS_SetPropertyStr(ctx, element, cache_prop_opt.?, b_obj);

        if (raw_inline_self.len > 0) {
            rwParseDeclarationsBlockIntoWithSnap(ctx, global_obj, element, raw_inline_self, computed_map, null, base_snap, base_snap);
            rwValidateValCheckProps(ctx, global_obj, alloc, computed_map, base_snap);
            if (rwContainsCssWideWord(raw_inline_self)) {
                rwResolveCssWideKeywordsInMap(ctx, global_obj, alloc, computed_map, element, normalized_pseudo, ancestors.items);
            }
        }
        JS_FreeValue(ctx, base_snap);
    } else if (hit_base_cache && raw_inline_self.len > 0 && rwContainsCssWideWord(raw_inline_self)) {
        rwResolveCssWideKeywordsInMap(ctx, global_obj, alloc, computed_map, element, normalized_pseudo, ancestors.items);
    }
    if (raw_inline_self.len > 0 && rwIndexOfIgnoreCase(raw_inline_self, "calc-mix(") != null) {
        rwRestoreInlineCalcMixDecls(ctx, global_obj, alloc, raw_inline_self, computed_map);
    }

    // Record custom properties that reference attr() before animation/transition overlay
    {
        const pre_entries = rwMapEntriesArray(ctx, global_obj, computed_map);
        defer JS_FreeValue(ctx, pre_entries);
        const pre_len = rwGetArrayLen(ctx, pre_entries);
        let t_arr: JSValue = jsUndefined();
        let t_idx: u32 = 0;
        let pi: u32 = 0;
        while (pi < pre_len) : (pi += 1) {
            const pair = JS_GetPropertyUint32(ctx, pre_entries, pi);
            defer JS_FreeValue(ctx, pair);
            const kv = JS_GetPropertyUint32(ctx, pair, 0);
            const vv = JS_GetPropertyUint32(ctx, pair, 1);
            defer JS_FreeValue(ctx, kv);
            defer JS_FreeValue(ctx, vv);
            const ks = rwToStringOrEmpty(ctx, alloc, kv);
            if (rwStartsWith(ks, "--") && vv.tag == JS_TAG_STRING) {
                const vs = rwToAllocStr(ctx, alloc, vv) ?? "";
                if (rwIndexOfIgnoreCase(vs, "attr(") != null) {
                    if (t_arr.tag == JS_TAG_UNDEFINED) t_arr = JS_NewArray(ctx);
                    * = JS_SetPropertyUint32(ctx, t_arr, t_idx, jsNewString(ctx, ks));
                    t_idx += 1;
                }
            }
        }
        if (t_arr.tag != JS_TAG_UNDEFINED) {
            * = JS_SetPropertyStr(ctx, computed_map, "_attrTaintedProps", t_arr);
        }
    }

    // Overlay inheritable animated custom properties from ancestors
    const get_anim_fn = rwGetPropStr(ctx, global_obj, "__capsurf_getAnimatedStyles");
    defer JS_FreeValue(ctx, get_anim_fn);
    const get_css_anim_fn = rwGetPropStr(ctx, global_obj, "__capsurf_getCssAnimAndTransStyles");
    defer JS_FreeValue(ctx, get_css_anim_fn);
    const has_get_anim = JS_IsFunction(ctx, get_anim_fn);
    const has_get_css_anim = JS_IsFunction(ctx, get_css_anim_fn);

    const obj_ctor = rwGetPropStr(ctx, global_obj, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const keys_fn = rwGetPropStr(ctx, obj_ctor, "keys");
    defer JS_FreeValue(ctx, keys_fn);
    const has_keys_fn = JS_IsFunction(ctx, keys_fn);

    let has_anc_anim_overlay = false;
    if (has_get_anim || has_get_css_anim) {
        let ai: i64 = @as(i64, ancestors.items.len) - 1;
        while (ai >= 0) : (ai -= 1) {
            const u_ai: usize = @intCast(ai);
            const anc = ancestors.items[u_ai];
            let anc_sources: [2]JSValue = [jsUndefined(), jsUndefined()];
            if (has_get_anim) {
                const j_empty = jsNewString(ctx, "");
                let args: [3]JSValue = [anc, j_empty, jsNull()];
                const r = JS_Call(ctx, get_anim_fn, global_obj, 3, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, j_empty);
                if (jsIsException(r)) rwClearEx(ctx) else anc_sources[0] = r;
            }
            if (has_get_css_anim) {
                let args: [1]JSValue = [anc];
                const r = JS_Call(ctx, get_css_anim_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
                if (jsIsException(r)) rwClearEx(ctx) else anc_sources[1] = r;
            }
            for (anc_anim of anc_sources) {
                defer JS_FreeValue(ctx, anc_anim);
                if (!rwIsValidObj(anc_anim) || !has_keys_fn) continue;
                has_anc_anim_overlay = true;
                let kargs: [1]JSValue = [anc_anim];
                const karr = JS_Call(ctx, keys_fn, obj_ctor, 1, unsafe { @ptrCast(&kargs[0]) });
                if (jsIsException(karr)) { rwClearEx(ctx); continue; }
                defer JS_FreeValue(ctx, karr);
                const klen = rwGetArrayLen(ctx, karr);
                let ki: u32 = 0;
                while (ki < klen) : (ki += 1) {
                    const kv = JS_GetPropertyUint32(ctx, karr, ki);
                    const ks = rwToStringOrEmpty(ctx, alloc, kv);
                    JS_FreeValue(ctx, kv);
                    if (rwStartsWith(ks, "--")) {
                        const reg = rwGetRegisteredProp(ctx, global_obj, ks);
                        defer JS_FreeValue(ctx, reg);
                        if (rwIsValidObj(reg)) {
                            const inh_v = rwGetPropStr(ctx, reg, "inherits");
                            const is_false = inh_v.tag == JS_TAG_BOOL && JS_ToBool(ctx, inh_v) == 0;
                            JS_FreeValue(ctx, inh_v);
                            if (is_false) continue;
                        }
                        const kz = rwDupeZ(alloc, ks);
                        const val_v = rwGetPropStr(ctx, anc_anim, kz.ptr);
                        rwMapSetVal(ctx, computed_map, ks, val_v);
                        JS_FreeValue(ctx, val_v);
                    }
                }
            }
        }
    }

    // Resolve var() in timing/animation properties before sampling CSS animations
    for (anim_k of TIMING_ANIM_PROPS) {
        const av = rwMapGet(ctx, computed_map, anim_k);
        defer JS_FreeValue(ctx, av);
        if (av.tag == JS_TAG_STRING) {
            const av_s = rwToAllocStr(ctx, alloc, av) ?? "";
            if (rwIndexOf(av_s, "var(") != null) {
                let vis = ManagedStringMap<u8>.init(alloc);
                vis.put(anim_k, 1) catch {};
                const res = rwResolveVarStringQuick(ctx, alloc, av_s, computed_map, &vis);
                rwMapSetStr(ctx, computed_map, anim_k, res);
            }
        }
    }

    // Overlay active/paused Web Animations values after static base caching
    if (has_get_anim && has_keys_fn) {
        const j_np = jsNewString(ctx, normalized_pseudo);
        let args: [3]JSValue = [element, j_np, computed_map];
        const anim_styles = JS_Call(ctx, get_anim_fn, global_obj, 3, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, j_np);
        if (jsIsException(anim_styles)) {
            rwClearEx(ctx);
        } else {
            defer JS_FreeValue(ctx, anim_styles);
            if (rwIsValidObj(anim_styles)) {
                let anim_keys = rwGetPropStr(ctx, computed_map, "_animatedKeys");
                if (!rwIsValidObj(anim_keys)) {
                    JS_FreeValue(ctx, anim_keys);
                    anim_keys = rwNewJsSet(ctx, global_obj, null);
                    * = JS_SetPropertyStr(ctx, computed_map, "_animatedKeys", JS_DupValue(ctx, anim_keys));
                }
                defer JS_FreeValue(ctx, anim_keys);

                let kargs: [1]JSValue = [anim_styles];
                const karr = JS_Call(ctx, keys_fn, obj_ctor, 1, unsafe { @ptrCast(&kargs[0]) });
                if (!jsIsException(karr)) {
                    defer JS_FreeValue(ctx, karr);
                    const klen = rwGetArrayLen(ctx, karr);
                    let ki: u32 = 0;
                    while (ki < klen) : (ki += 1) {
                        const kv = JS_GetPropertyUint32(ctx, karr, ki);
                        const ks = rwToStringOrEmpty(ctx, alloc, kv);
                        const kz = rwDupeZ(alloc, ks);
                        const vv = rwGetPropStr(ctx, anim_styles, kz.ptr);
                        rwMapSetVal(ctx, computed_map, ks, vv);
                        rwSetAdd(ctx, anim_keys, kv);
                        JS_FreeValue(ctx, kv);
                        JS_FreeValue(ctx, vv);
                    }
                } else {
                    rwClearEx(ctx);
                }
            }
        }
    }

    // Save unexpanded var() templates
    {
        const entries = rwMapEntriesArray(ctx, global_obj, computed_map);
        defer JS_FreeValue(ctx, entries);
        const elen = rwGetArrayLen(ctx, entries);
        let var_templates: JSValue = jsNull();
        let ei: u32 = 0;
        while (ei < elen) : (ei += 1) {
            const pair = JS_GetPropertyUint32(ctx, entries, ei);
            defer JS_FreeValue(ctx, pair);
            const kv = JS_GetPropertyUint32(ctx, pair, 0);
            const vv = JS_GetPropertyUint32(ctx, pair, 1);
            defer JS_FreeValue(ctx, kv);
            defer JS_FreeValue(ctx, vv);
            if (vv.tag == JS_TAG_STRING) {
                const vs = rwToAllocStr(ctx, alloc, vv) ?? "";
                if (rwHasVarOrEnvCall(vs)) {
                    if (!rwIsValidObj(var_templates)) var_templates = rwNewJsMap(ctx, global_obj, null);
                    const ks = rwToStringOrEmpty(ctx, alloc, kv);
                    rwMapSetVal(ctx, var_templates, ks, vv);
                }
            }
        }
        if (rwIsValidObj(var_templates)) {
            * = JS_SetPropertyStr(ctx, computed_map, "_varTemplates", var_templates);
        }
    }

    // Pre-validate non-var registered custom properties
    const is_valid_reg_fn = rwGetPropStr(ctx, global_obj, "__capsurf_isValidRegisteredPropertyValue");
    defer JS_FreeValue(ctx, is_valid_reg_fn);
    const has_is_valid_reg = JS_IsFunction(ctx, is_valid_reg_fn);
    if (has_is_valid_reg) {
        const entries = rwMapEntriesArray(ctx, global_obj, computed_map);
        defer JS_FreeValue(ctx, entries);
        const elen = rwGetArrayLen(ctx, entries);
        let ei: u32 = 0;
        while (ei < elen) : (ei += 1) {
            const pair = JS_GetPropertyUint32(ctx, entries, ei);
            defer JS_FreeValue(ctx, pair);
            const kv = JS_GetPropertyUint32(ctx, pair, 0);
            const vv = JS_GetPropertyUint32(ctx, pair, 1);
            defer JS_FreeValue(ctx, kv);
            defer JS_FreeValue(ctx, vv);
            const ks = rwToStringOrEmpty(ctx, alloc, kv);
            if (!rwStartsWith(ks, "--")) continue;
            const raw_str = rwTrim(rwToStringOrEmpty(ctx, alloc, vv));
            if (raw_str.len == 0 || rwHasVarOrEnvCall(raw_str)) continue;
            const reg = rwGetRegisteredProp(ctx, global_obj, ks);
            defer JS_FreeValue(ctx, reg);
            if (!rwIsValidObj(reg)) continue;
            const syn = rwTrim(rwGetStrProp(ctx, alloc, reg, "syntax") ?? "*");
            if (!std.mem.eql(u8, syn, "*")) {
                const j_syn = jsNewString(ctx, syn);
                const j_raw = jsNewString(ctx, raw_str);
                let args: [3]JSValue = [j_syn, j_raw, jsBool(false)];
                const vr = JS_Call(ctx, is_valid_reg_fn, global_obj, 3, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, j_syn);
                JS_FreeValue(ctx, j_raw);
                const ok = if (jsIsException(vr)) blk: { rwClearEx(ctx); break :blk true; } else JS_ToBool(ctx, vr) > 0;
                JS_FreeValue(ctx, vr);
                if (!ok) {
                    const iv = rwGetPropStr(ctx, reg, "initialValue");
                    defer JS_FreeValue(ctx, iv);
                    if (!rwIsNullOrUndef(iv)) {
                        rwMapSetStr(ctx, computed_map, ks, rwToStringOrEmpty(ctx, alloc, iv));
                    } else {
                        rwMapDelete(ctx, computed_map, ks);
                    }
                }
            }
        }
    }

    // Set _inheritedSnap if any property in computed_map has var()/env()/ident()
    if (rwIsValidObj(element)) {
        let needs_inh_snap = false;
        const snap_entries = rwMapEntriesArray(ctx, global_obj, computed_map);
        defer JS_FreeValue(ctx, snap_entries);
        const snap_len = rwGetArrayLen(ctx, snap_entries);
        let si: u32 = 0;
        while (si < snap_len) : (si += 1) {
            const pair = JS_GetPropertyUint32(ctx, snap_entries, si);
            defer JS_FreeValue(ctx, pair);
            const vv = JS_GetPropertyUint32(ctx, pair, 1);
            defer JS_FreeValue(ctx, vv);
            if (vv.tag == JS_TAG_STRING) {
                const vs = rwToAllocStr(ctx, alloc, vv) ?? "";
                if (rwHasVarOrEnvCall(vs)) {
                    needs_inh_snap = true;
                    break;
                }
            }
        }
        if (needs_inh_snap) {
            let pe = rwGetPropStr(ctx, element, "parentElement");
            if (!rwIsValidObj(pe)) {
                JS_FreeValue(ctx, pe);
                pe = rwGetPropStr(ctx, element, "parentNode");
            }
            defer JS_FreeValue(ctx, pe);
            if (rwIsValidObj(pe) && rwGetIntProp(ctx, pe, "nodeType", 0) == 1) {
                const p_inh = collectRawComputedMapReadonlyImpl(ctx, global_obj, alloc, pe, "");
                * = JS_SetPropertyStr(ctx, computed_map, "_inheritedSnap", p_inh);
            }
        }
    }

    if (rwIsValidObj(element)) {
        * = JS_SetPropertyStr(ctx, computed_map, "_element", JS_DupValue(ctx, element));
    }
    resolveVarsInMapImpl(ctx, global_obj, alloc, computed_map);
    rwDeletePropStr(ctx, computed_map, "_fontRelCustomProps");
    rwDeletePropStr(ctx, computed_map, "_element");
    rwDeletePropStr(ctx, computed_map, "_inheritedSnap");
    rwDeletePropStr(ctx, computed_map, "_prevLayerSnap");
    rwDeletePropStr(ctx, computed_map, "_prevRuleSnap");
    rwDeletePropStr(ctx, computed_map, "_varDeclSeq");
    rwDeletePropStr(ctx, computed_map, "_varDeclSeqCounter");

    let computed_fs_px: f64 = 16.0;
    // Canonicalize & validate registered custom properties at computed-value time
    {
        let parent_el_fs = if (rwIsValidObj(element)) rwGetPropStr(ctx, element, "parentElement") else jsNull();
        if (!rwIsValidObj(parent_el_fs) && rwIsValidObj(element)) {
            JS_FreeValue(ctx, parent_el_fs);
            parent_el_fs = rwGetPropStr(ctx, element, "parentNode");
        }
        defer JS_FreeValue(ctx, parent_el_fs);

        const HelperFs = struct {
            static fn getParentFs(c: *JSContext, g: JSValue, a: std.mem.Allocator, p_el: JSValue): f64 {
                if (rwIsValidObj(p_el) && rwGetIntProp(c, p_el, "nodeType", 0) == 1) {
                    const pm = collectRawComputedMapReadonlyImpl(c, g, a, p_el, "");
                    defer JS_FreeValue(c, pm);
                    const pfs = if (rwIsValidObj(pm)) rwTrim(rwMapGetStr(c, a, pm, "font-size") ?? "") else "";
                    if (ppx := rwEvalCssLengthExpr(c, g, if (pfs.len > 0) pfs else "16px", 16.0, 16.0, null)) {
                        if (ppx > 0.0) return ppx;
                    }
                }
                return 16.0;
            }
            static fn hasRelFsUnit(s: []const u8): bool {
                const units: [9][]const u8 = ["em", "ex", "cap", "ch", "ic", "rem", "lh", "rlh", "var("];
                for (u of units) {
                    if (rwIndexOfIgnoreCase(s, u) != null) return true;
                }
                return false;
            }
        };

        const raw_fs_str = rwTrim(rwMapGetStr(ctx, alloc, computed_map, "font-size") ?? "");
        const fs_px: f64 = if (raw_fs_str.len == 0 || HelperFs.hasRelFsUnit(raw_fs_str))
            HelperFs.getParentFs(ctx, global_obj, alloc, parent_el_fs)
        else
            (rwEvalCssLengthExpr(ctx, global_obj, raw_fs_str, 16.0, 16.0, null) ?? 16.0);
        computed_fs_px = fs_px;

        let lh_for_canon: f64 = @round(fs_px * (17.0 / 16.0)) + @round(fs_px * (5.0 / 16.0));
        const raw_lh_str = rwTrim(rwMapGetStr(ctx, alloc, computed_map, "line-height") ?? "");
        if (raw_lh_str.len > 0 && !rwEqlIgnoreCase(raw_lh_str, "normal")) {
            if (num_lh := std.fmt.parseFloat(f64, raw_lh_str) catch null) {
                lh_for_canon = num_lh * fs_px;
            } else if (lpx := rwEvalCssLengthExpr(ctx, global_obj, raw_lh_str, fs_px, fs_px, null)) {
                if (lpx > 0.0) lh_for_canon = lpx;
            }
        }

        const prev_el_canon = rwGetPropStr(ctx, global_obj, "__capsurf_activeComputedEl");
        * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl", JS_DupValue(ctx, element));
        defer {
            * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl", prev_el_canon);
        }

        const entries = rwMapEntriesArray(ctx, global_obj, computed_map);
        defer JS_FreeValue(ctx, entries);
        const elen = rwGetArrayLen(ctx, entries);
        let ei: u32 = 0;
        while (ei < elen) : (ei += 1) {
            const pair = JS_GetPropertyUint32(ctx, entries, ei);
            defer JS_FreeValue(ctx, pair);
            const kv = JS_GetPropertyUint32(ctx, pair, 0);
            const vv = JS_GetPropertyUint32(ctx, pair, 1);
            defer JS_FreeValue(ctx, kv);
            defer JS_FreeValue(ctx, vv);
            const ks = rwToStringOrEmpty(ctx, alloc, kv);
            if (!rwStartsWith(ks, "--")) continue;
            const reg = rwGetRegisteredProp(ctx, global_obj, ks);
            defer JS_FreeValue(ctx, reg);
            if (!rwIsValidObj(reg)) continue;

            const val = rwTrim(rwToStringOrEmpty(ctx, alloc, vv));
            let prop_fs_px = fs_px;
            let is_font_cycle = false;
            let ci: u32 = 0;
            while (ci < elen) : (ci += 1) {
                const cpair = JS_GetPropertyUint32(ctx, entries, ci);
                defer JS_FreeValue(ctx, cpair);
                const ckv = JS_GetPropertyUint32(ctx, cpair, 0);
                const cvv = JS_GetPropertyUint32(ctx, cpair, 1);
                defer JS_FreeValue(ctx, ckv);
                defer JS_FreeValue(ctx, cvv);
                const cks = rwToStringOrEmpty(ctx, alloc, ckv);
                if (std.mem.eql(u8, cks, "font") || rwStartsWith(cks, "font-")) {
                    const cvs = rwToStringOrEmpty(ctx, alloc, cvv);
                    if (rwIndexOf(cvs, ks) != null && rwIndexOf(cvs, "var(") != null) {
                        if ((std.mem.eql(u8, cks, "font") || std.mem.eql(u8, cks, "font-size")) && rwHasFontRelativeUnit(val)) {
                            is_font_cycle = true;
                            break;
                        }
                        prop_fs_px = HelperFs.getParentFs(ctx, global_obj, alloc, parent_el_fs);
                        break;
                    }
                }
            }
            if (is_font_cycle) {
                rwMapDelete(ctx, computed_map, ks);
                continue;
            }

            const syn = rwTrim(rwGetStrProp(ctx, alloc, reg, "syntax") ?? "*");
            if (!std.mem.eql(u8, syn, "*") && has_is_valid_reg) {
                const j_syn = jsNewString(ctx, syn);
                const j_val = jsNewString(ctx, val);
                let args: [3]JSValue = [j_syn, j_val, jsBool(false)];
                const vr = JS_Call(ctx, is_valid_reg_fn, global_obj, 3, unsafe { @ptrCast(&args[0]) });
                JS_FreeValue(ctx, j_syn);
                JS_FreeValue(ctx, j_val);
                const ok = if (jsIsException(vr)) blk: { rwClearEx(ctx); break :blk true; } else JS_ToBool(ctx, vr) > 0;
                JS_FreeValue(ctx, vr);
                if (!ok) {
                    rwMapDelete(ctx, computed_map, ks);
                    const iv = rwGetPropStr(ctx, reg, "initialValue");
                    defer JS_FreeValue(ctx, iv);
                    if (!rwIsNullOrUndef(iv)) {
                        const iv_s = rwToStringOrEmpty(ctx, alloc, iv);
                        const c_iv = canonicalizeRegisteredPropValImpl(ctx, global_obj, alloc, syn, iv_s, prop_fs_px, jsUndefined(), lh_for_canon, computed_map, element);
                        rwMapSetStr(ctx, computed_map, ks, c_iv);
                    }
                    continue;
                }
            }
            const c_val = canonicalizeRegisteredPropValImpl(ctx, global_obj, alloc, syn, val, prop_fs_px, jsUndefined(), lh_for_canon, computed_map, element);
            rwMapSetStr(ctx, computed_map, ks, c_val);
        }
    }

    // Normalize grid-template-areas
    if (rwMapHas(ctx, computed_map, "grid-template-areas")) {
        const ncv_fn = rwGetPropStr(ctx, global_obj, "__capsurf_normalizeCssValue");
        defer JS_FreeValue(ctx, ncv_fn);
        if (JS_IsFunction(ctx, ncv_fn)) {
            const gta = rwMapGet(ctx, computed_map, "grid-template-areas");
            defer JS_FreeValue(ctx, gta);
            if (JS_ToBool(ctx, gta) > 0) {
                const j_p = jsNewString(ctx, "grid-template-areas");
                defer JS_FreeValue(ctx, j_p);
                let args: [2]JSValue = [j_p, gta];
                const ng = JS_Call(ctx, ncv_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
                if (jsIsException(ng)) rwClearEx(ctx) else {
                    rwMapSetVal(ctx, computed_map, "grid-template-areas", ng);
                    JS_FreeValue(ctx, ng);
                }
            }
        }
    }

    // Decode CSS string escapes in content
    if (rwMapHas(ctx, computed_map, "content")) {
        const c_raw = rwTrim(rwMapGetStr(ctx, alloc, computed_map, "content") ?? "");
        const split_fn = rwGetPropStr(ctx, global_obj, "__capsurf_splitCssTokens");
        defer JS_FreeValue(ctx, split_fn);
        let out_content = OwnedBytes.init(alloc);
        if (JS_IsFunction(ctx, split_fn)) {
            const j_cr = jsNewString(ctx, c_raw);
            let args: [1]JSValue = [j_cr];
            const toks = JS_Call(ctx, split_fn, global_obj, 1, unsafe { @ptrCast(&args[0]) });
            JS_FreeValue(ctx, j_cr);
            if (!jsIsException(toks)) {
                defer JS_FreeValue(ctx, toks);
                const tlen = rwGetArrayLen(ctx, toks);
                let ti: u32 = 0;
                while (ti < tlen) : (ti += 1) {
                    if (ti > 0) out_content.appendByte(' ') catch {};
                    const tv = JS_GetPropertyUint32(ctx, toks, ti);
                    const ts = rwToStringOrEmpty(ctx, alloc, tv);
                    JS_FreeValue(ctx, tv);
                    out_content.appendSlice(rwDecodeCssStringToken(alloc, ts)) catch {};
                }
                rwMapSetStr(ctx, computed_map, "content", out_content.items);
            } else {
                rwClearEx(ctx);
                rwMapSetStr(ctx, computed_map, "content", rwDecodeCssStringToken(alloc, c_raw));
            }
        } else {
            rwMapSetStr(ctx, computed_map, "content", rwDecodeCssStringToken(alloc, c_raw));
        }
    }

    // Simplify infinity/NaN/calc-mix math expressions in computed_map
    rwSimplifyCssMathInComputedMap(ctx, global_obj, alloc, element, computed_map, computed_fs_px);

    // Pseudo-element defaults
    if (is_before_or_after && !rwMapHas(ctx, computed_map, "display")) {
        rwMapSetStr(ctx, computed_map, "display", "inline");
    }

    // Update full cache
    if (can_use_full_cache && !has_anc_anim_overlay && rwIsValidObj(element) && rwGetIntProp(ctx, element, "nodeType", 0) == 1) {
        const full_snap = rwNewJsMap(ctx, global_obj, computed_map);
        const c_imp = rwGetPropStr(ctx, computed_map, "_importantKeys");
        defer JS_FreeValue(ctx, c_imp);
        const full_imp = if (rwIsValidObj(c_imp)) rwNewJsSet(ctx, global_obj, c_imp) else jsNull();
        const c_tpl = rwGetPropStr(ctx, computed_map, "_varTemplates");
        defer JS_FreeValue(ctx, c_tpl);
        const full_tpl = if (rwIsValidObj(c_tpl)) rwNewJsMap(ctx, global_obj, c_tpl) else jsNull();
        const c_taint = rwGetPropStr(ctx, computed_map, "_attrTaintedProps");
        const full_taint = if (JS_IsArray(c_taint)) c_taint else blk_ft: {
            JS_FreeValue(ctx, c_taint);
            break :blk_ft jsNull();
        };
        const c_fr = rwGetPropStr(ctx, computed_map, "_fontRelCustomProps");
        const full_fr = if (JS_IsArray(c_fr)) c_fr else blk_fr: {
            JS_FreeValue(ctx, c_fr);
            break :blk_fr jsNull();
        };
        const c_cmw = rwGetPropStr(ctx, computed_map, "_calcMixWidth");
        const has_cmw = JS_ToBool(ctx, c_cmw) > 0;
        JS_FreeValue(ctx, c_cmw);
        const c_arw = rwGetPropStr(ctx, computed_map, "_attrResolvedWidth");
        const has_arw = JS_ToBool(ctx, c_arw) > 0;
        JS_FreeValue(ctx, c_arw);
        const f_vp = rwGetElementViewDims(ctx, global_obj, element);

        if (!has_cur_anc_inline_sig) {
            cur_anc_inline_sig = rwComputeAncInlineSig(ctx, alloc, element) & @as(u64, 0x1fffffffffffff);
            has_cur_anc_inline_sig = true;
        }
        const f_obj = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, f_obj, "domEpoch", jsFloat(cur_dom_epoch));
        * = JS_SetPropertyStr(ctx, f_obj, "cssomEpoch", jsFloat(cur_cssom_epoch));
        * = JS_SetPropertyStr(ctx, f_obj, "treeDomEpoch", jsFloat(cur_tree_dom_epoch));
        * = JS_SetPropertyStr(ctx, f_obj, "effCssomEpoch", jsFloat(cur_eff_cssom_epoch));
        * = JS_SetPropertyStr(ctx, f_obj, "ancInlineSig", jsFloat(@as(f64, @floatFromInt(cur_anc_inline_sig))));
        if (normalized_pseudo.len == 0 && !sheets_has_dom_dep_sel && !sheets_has_style_attr) {
            if (!has_static_tag_chk) {
                is_static_cacheable_tag = rwIsStaticCacheableTag(ctx, element);
                has_static_tag_chk = true;
            }
            if (is_static_cacheable_tag) {
                if (!has_cur_anc_dom_sig) {
                    cur_anc_dom_sig = rwComputeAncDomSig(ctx, alloc, element) & @as(u64, 0x1fffffffffffff);
                    has_cur_anc_dom_sig = true;
                }
                * = JS_SetPropertyStr(ctx, f_obj, "ancDomSig", jsFloat(@as(f64, @floatFromInt(cur_anc_dom_sig))));
            }
        }
        * = JS_SetPropertyStr(ctx, f_obj, "sheetKey", jsNewString(ctx, sheet_key));
        * = JS_SetPropertyStr(ctx, f_obj, "activeEl", JS_DupValue(ctx, cur_active_el));
        * = JS_SetPropertyStr(ctx, f_obj, "hoveredNid", jsInt(cur_hovered_nid));
        * = JS_SetPropertyStr(ctx, f_obj, "styleCount", jsInt(@intCast(sn_len)));
        * = JS_SetPropertyStr(ctx, f_obj, "vw", jsFloat(f_vp.vw));
        * = JS_SetPropertyStr(ctx, f_obj, "vh", jsFloat(f_vp.vh));
        * = JS_SetPropertyStr(ctx, f_obj, "elInline", jsNewString(ctx, el_inline_self));
        * = JS_SetPropertyStr(ctx, f_obj, "map", full_snap);
        * = JS_SetPropertyStr(ctx, f_obj, "impKeys", full_imp);
        * = JS_SetPropertyStr(ctx, f_obj, "varTemplates", full_tpl);
        * = JS_SetPropertyStr(ctx, f_obj, "attrTaintedProps", full_taint);
        * = JS_SetPropertyStr(ctx, f_obj, "fontRelCustomProps", full_fr);
        * = JS_SetPropertyStr(ctx, f_obj, "calcMixWidth", jsBool(has_cmw));
        * = JS_SetPropertyStr(ctx, f_obj, "attrResolvedWidth", jsBool(has_arw));
        const f_lvh_save = rwGetPropStr(ctx, computed_map, "_linkVarSheetHref");
        if (f_lvh_save.tag == JS_TAG_STRING) {
            * = JS_SetPropertyStr(ctx, f_obj, "linkVarSheetHref", f_lvh_save);
        } else {
            JS_FreeValue(ctx, f_lvh_save);
        }
        * = JS_SetPropertyStr(ctx, element, full_cache_prop_opt.?, f_obj);
    } else if (full_cache_prop_opt != null && rwIsValidObj(element) && rwGetIntProp(ctx, element, "nodeType", 0) == 1) {
        rwDeletePropStr(ctx, element, full_cache_prop_opt.?);
    }

    return computed_map;
}

// =========================================================================
// 10. QuickJS Bridge Entrypoints & Registration
// =========================================================================

@c fn qjs_win_getStyleNodesForElement(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let arena_inst = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena_inst.deinit();
    const alloc = arena_inst.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const element = if (argc >= 1) unsafe { argv[0] } else jsNull();
    return getStyleNodesForElementImpl(ctx, global_obj, alloc, element);
}

@c fn qjs_win_resolveVarsInMap(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let arena_inst = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena_inst.deinit();
    const alloc = arena_inst.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const computed_map = if (argc >= 1) unsafe { argv[0] } else jsNull();
    resolveVarsInMapImpl(ctx, global_obj, alloc, computed_map);
    rwDeletePropStr(ctx, computed_map, "_attrTaintedProps");
    rwDeletePropStr(ctx, computed_map, "_fontRelCustomProps");
    return jsUndefined();
}

@c fn qjs_win_collectElementOwnDeclarations(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let arena_inst = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena_inst.deinit();
    const alloc = arena_inst.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const element = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const style_nodes = if (argc >= 2) unsafe { argv[1] } else jsNull();
    const normalized_pseudo = if (argc >= 3) rwToStringOrEmpty(ctx, alloc, unsafe { argv[2] }) else "";
    const target_map = if (argc >= 4) unsafe { argv[3] } else jsNull();
    collectElementOwnDeclarationsImpl(ctx, global_obj, alloc, element, style_nodes, normalized_pseudo, target_map);
    return jsUndefined();
}

@c fn qjs_win_collectRawComputedMapReadonly(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let arena_inst = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena_inst.deinit();
    const alloc = arena_inst.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const element = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const normalized_pseudo = if (argc >= 2) rwToStringOrEmpty(ctx, alloc, unsafe { argv[1] }) else "";
    return collectRawComputedMapReadonlyImpl(ctx, global_obj, alloc, element, normalized_pseudo);
}

@c fn qjs_win_collectRawComputedMap(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let arena_inst = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena_inst.deinit();
    const alloc = arena_inst.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const element = if (argc >= 1) unsafe { argv[0] } else jsNull();
    const normalized_pseudo = if (argc >= 2) rwToStringOrEmpty(ctx, alloc, unsafe { argv[1] }) else "";
    return collectRawComputedMapImpl(ctx, global_obj, alloc, element, normalized_pseudo);
}

@c fn qjs_win_canonicalizeRegisteredPropVal(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    let arena_inst = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena_inst.deinit();
    const alloc = arena_inst.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const syn_raw = if (argc >= 1) rwToStringOrEmpty(ctx, alloc, unsafe { argv[0] }) else "*";
    const raw_val = if (argc >= 2) rwToStringOrEmpty(ctx, alloc, unsafe { argv[1] }) else "";
    let fs_px: f64 = 16.0;
    if (argc >= 3) {
        let f_tmp: f64 = 16.0;
        if (JS_ToFloat64(ctx, &f_tmp, unsafe { argv[2] }) == 0 && !std.math.isNan(f_tmp)) fs_px = f_tmp
        else rwClearEx(ctx);
    }
    const el_opt = if (argc >= 4) unsafe { argv[3] } else jsUndefined();
    let lh_px_opt: f64? = null;
    if (argc >= 5 && !rwIsNullOrUndef(unsafe { argv[4] })) {
        let l_tmp: f64 = 0.0;
        if (JS_ToFloat64(ctx, &l_tmp, unsafe { argv[4] }) == 0 && !std.math.isNan(l_tmp)) lh_px_opt = l_tmp
        else rwClearEx(ctx);
    }
    const res = canonicalizeRegisteredPropValImpl(ctx, global_obj, alloc, syn_raw, raw_val, fs_px, el_opt, lh_px_opt, jsUndefined(), jsUndefined());
    return jsNewString(ctx, res);
}

pub fn registerWindowCssRawMap(ctx: *JSContext, global: JSValue) {
    defineMethod(ctx, global, "__capsurf_win_getStyleNodesForElement", qjs_win_getStyleNodesForElement, 1);
    defineMethod(ctx, global, "__capsurf_win_resolveVarsInMap", qjs_win_resolveVarsInMap, 1);
    defineMethod(ctx, global, "__capsurf_win_collectElementOwnDeclarations", qjs_win_collectElementOwnDeclarations, 4);
    defineMethod(ctx, global, "__capsurf_win_collectRawComputedMapReadonly", qjs_win_collectRawComputedMapReadonly, 2);
    defineMethod(ctx, global, "__capsurf_win_collectRawComputedMap", qjs_win_collectRawComputedMap, 2);
    defineMethod(ctx, global, "__capsurf_canonicalizeRegisteredPropVal", qjs_win_canonicalizeRegisteredPropVal, 5);
}
