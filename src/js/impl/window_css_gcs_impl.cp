// src/js/impl/window_css_gcs_impl.cp
// Pure CP implementation of getComputedStyle(element, pseudoElt) and its Proxy wrapper
// (STANDARD_COMPUTED_LONGHANDS, tryFastShapeOutsideComputed, KNOWN_COMPUTED_SHORTHAND_SET,
//  ALIGN_FAST_PROPS, getComputedStyle, and global/window/globalThis registration).
// Sunk from src/js/shim/window.js (lines 9755..11055, 11723..11731).

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    JSRuntime,
    JSContext,
    JSValue,
    JSClassDef,
    JS_TAG_STRING,
    JS_TAG_OBJECT,
    JS_TAG_INT,
    JS_TAG_FLOAT64,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_PROP_CONFIGURABLE,
    JS_PROP_WRITABLE,
    JS_PROP_ENUMERABLE,
    JS_PROP_C_W_E,
    JS_CFUNC_generic,
    JS_NewClassID,
    JS_NewClass,
    JS_NewObjectClass,
    JS_SetOpaque,
    JS_GetOpaque,
    JS_GetRuntime,
    JS_DupValue,
    JS_FreeValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_GetProperty,
    JS_GetPropertyUint32,
    JS_SetPropertyUint32,
    JS_DefinePropertyGetSet,
    JS_NewAtom,
    JS_ValueToAtom,
    JS_FreeAtom,
    JS_NewObject,
    JS_NewArray,
    JS_SetPrototype,
    JS_NewCFunction2,
    JS_NewCFunctionData2,
    JS_Call,
    JS_CallConstructor,
    JS_Throw,
    JS_GetException,
    JS_IsArray,
    JS_IsFunction,
    JS_ToInt32,
    JS_ToFloat64,
    JS_ToBool,
    jsUndefined,
    jsNull,
    jsTrue,
    jsFalse,
    jsBool,
    jsInt,
    jsFloat,
    jsIsException,
    jsNewString,
} from "../qjs_engine.cp";

@c {
    fn JS_HasProperty(ctx: *JSContext, this_obj: JSValue, prop: u32): i32;
}

const JS_TAG_SYMBOL_VAL: i64 = -8;

// =========================================================================
// 1. Static Property Tables
// =========================================================================

const STANDARD_COMPUTED_LONGHANDS: [443][]const u8 = [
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
    "content", "content-visibility", "continue", "container-name", "container-type", "corner-bottom-left-shape", "corner-bottom-right-shape", "corner-shape", "corner-top-left-shape", "corner-top-right-shape", "counter-increment", "counter-reset", "counter-set", "cursor", "direction", "display", "initial-letter", "margin-trim",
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
    "position", "position-anchor", "position-area", "position-try-fallbacks", "position-try-order", "position-visibility", "quotes", "reading-flow", "reading-order", "resize", "right", "rotate", "row-gap",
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
    "color-interpolation", "dominant-baseline", "glyph-orientation-vertical", "kerning", "marker-start", "marker-mid", "marker-end",
    "paint-order", "shape-rendering", "stop-color", "stop-opacity", "text-anchor", "text-rendering", "vector-effect", "font-variant-alternates", "dynamic-range-limit", "interpolate-size"
];

const KNOWN_COMPUTED_SHORTHANDS: [80][]const u8 = [
    "margin", "padding", "border-width", "border-style", "border-color", "border-radius",
    "border-top-radius", "border-bottom-radius", "border-left-radius", "border-right-radius",
    "border-block-start-radius", "border-block-end-radius", "border-inline-start-radius", "border-inline-end-radius",
    "gap", "grid-gap", "grid-row-gap", "grid-column-gap", "grid-row", "grid-column", "grid-area", "grid-lanes", "mask",
    "outline", "contain-intrinsic-size", "scroll-margin", "scroll-padding",
    "scroll-margin-block", "scroll-margin-inline", "scroll-padding-block", "scroll-padding-inline",
    "inset", "inset-block", "inset-inline", "margin-block", "margin-inline", "padding-block", "padding-inline",
    "border-block-width", "border-block-style", "border-block-color",
    "border-inline-width", "border-inline-style", "border-inline-color",
    "border-top", "border-right", "border-bottom", "border-left",
    "border-block-start", "border-block-end", "border-inline-start", "border-inline-end",
    "border-block", "border-inline",
    "place-content", "place-items", "place-self", "flex-flow", "background-position", "flex",
    "animation", "transition", "white-space", "text-spacing", "text-wrap", "overflow",
    "font", "font-variant", "animation-range", "text-decoration", "text-emphasis", "list-style",
    "column-rule", "row-rule", "rule", "columns", "container", "position-try", "marker", "offset"
];

const ALIGN_FAST_PROPS: [6][]const u8 = [
    "align-content", "align-items", "align-self", "justify-content", "justify-items", "justify-self"
];

const REPLACED_INLINE_TAGS: [12][]const u8 = [
    "img", "input", "button", "select", "textarea", "canvas", "svg", "video", "audio", "iframe", "object", "embed"
];

@tls let g_std_lh_table_init: bool = false;
@tls let g_std_lh_table: [1024]u16 = undefined;
@tls let g_known_sh_table_init: bool = false;
@tls let g_known_sh_table: [256]u16 = undefined;

fn gcsPropFnv1a(s: []const u8): u32 {
    let h: u32 = 2166136261;
    for (c of s) {
        h ^= u32(c);
        h *%= 16777619;
    }
    return h;
}

fn ensureStdLonghandTable() {
    if (g_std_lh_table_init) return;
    let k: usize = 0;
    while (k < 1024) : (k += 1) {
        g_std_lh_table[k] = 0;
    }
    let i: usize = 0;
    while (i < STANDARD_COMPUTED_LONGHANDS.len) : (i += 1) {
        let slot: usize = usize(gcsPropFnv1a(STANDARD_COMPUTED_LONGHANDS[i]) & 1023);
        while (g_std_lh_table[slot] != 0) {
            slot = (slot + 1) & 1023;
        }
        g_std_lh_table[slot] = u16(i + 1);
    }
    g_std_lh_table_init = true;
}

fn ensureKnownShorthandTable() {
    if (g_known_sh_table_init) return;
    let k: usize = 0;
    while (k < 256) : (k += 1) {
        g_known_sh_table[k] = 0;
    }
    let i: usize = 0;
    while (i < KNOWN_COMPUTED_SHORTHANDS.len) : (i += 1) {
        let slot: usize = usize(gcsPropFnv1a(KNOWN_COMPUTED_SHORTHANDS[i]) & 255);
        while (g_known_sh_table[slot] != 0) {
            slot = (slot + 1) & 255;
        }
        g_known_sh_table[slot] = u16(i + 1);
    }
    g_known_sh_table_init = true;
}

fn isStandardComputedLonghand(s: []const u8): bool {
    ensureStdLonghandTable();
    let slot: usize = usize(gcsPropFnv1a(s) & 1023);
    while (true) {
        const entry = g_std_lh_table[slot];
        if (entry == 0) return false;
        if (std.mem.eql(u8, STANDARD_COMPUTED_LONGHANDS[usize(entry - 1)], s)) return true;
        slot = (slot + 1) & 1023;
    }
}

fn isKnownComputedShorthand(s: []const u8): bool {
    ensureKnownShorthandTable();
    let slot: usize = usize(gcsPropFnv1a(s) & 255);
    while (true) {
        const entry = g_known_sh_table[slot];
        if (entry == 0) return false;
        if (std.mem.eql(u8, KNOWN_COMPUTED_SHORTHANDS[usize(entry - 1)], s)) return true;
        slot = (slot + 1) & 255;
    }
}

fn isAlignFastProp(s: []const u8): bool {
    for (item of ALIGN_FAST_PROPS) {
        if (std.mem.eql(u8, item, s)) return true;
    }
    return false;
}

fn isReplacedInlineTag(s: []const u8): bool {
    for (item of REPLACED_INLINE_TAGS) {
        if (std.mem.eql(u8, item, s)) return true;
    }
    return false;
}

fn isAlignBaselineProp(s: []const u8): bool {
    return std.mem.eql(u8, s, "align-content") ||
        std.mem.eql(u8, s, "align-items") ||
        std.mem.eql(u8, s, "align-self") ||
        std.mem.eql(u8, s, "justify-items") ||
        std.mem.eql(u8, s, "justify-self") ||
        std.mem.eql(u8, s, "alignContent") ||
        std.mem.eql(u8, s, "alignItems") ||
        std.mem.eql(u8, s, "alignSelf") ||
        std.mem.eql(u8, s, "justifyItems") ||
        std.mem.eql(u8, s, "justifySelf");
}

// =========================================================================
// 2. Pure CP ASCII & CSS String Helpers
// =========================================================================

fn gcsIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn gcsTrim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn gcsToLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

fn gcsToLowerAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let out = unsafe { alloc.alloc(u8, s.len) } catch return "";
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = gcsToLowerAscii(s[i]);
    }
    return out;
}

fn gcsToKebabAlloc(alloc: std.mem.Allocator, s: []const u8): []const u8 {
    let extra: usize = 0;
    for (c of s) {
        if (c >= 'A' && c <= 'Z') extra += 1;
    }
    if (extra == 0) return unsafe { alloc.dupe(u8, s) } catch "";
    let out = unsafe { alloc.alloc(u8, s.len + extra) } catch return "";
    let j: usize = 0;
    for (c of s) {
        if (c >= 'A' && c <= 'Z') {
            out[j] = '-';
            j += 1;
            out[j] = c + 32;
            j += 1;
        } else {
            out[j] = c;
            j += 1;
        }
    }
    return out;
}

fn gcsContainsAsciiCI(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    const limit = hay.len - needle.len;
    while (i <= limit) : (i += 1) {
        let ok = true;
        let j: usize = 0;
        while (j < needle.len) : (j += 1) {
            if (gcsToLowerAscii(hay[i + j]) != gcsToLowerAscii(needle[j])) {
                ok = false;
                break;
            }
        }
        if (ok) return true;
    }
    return false;
}

fn gcsIsIdentChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

fn gcsContainsFuncAsciiCI(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    const limit = hay.len - needle.len;
    while (i <= limit) : (i += 1) {
        if (i > 0 && gcsIsIdentChar(hay[i - 1])) continue;
        let ok = true;
        let j: usize = 0;
        while (j < needle.len) : (j += 1) {
            if (gcsToLowerAscii(hay[i + j]) != gcsToLowerAscii(needle[j])) {
                ok = false;
                break;
            }
        }
        if (ok) return true;
    }
    return false;
}

fn gcsStartsWithCI(s: []const u8, prefix: []const u8): bool {
    if (s.len < prefix.len) return false;
    let i: usize = 0;
    while (i < prefix.len) : (i += 1) {
        if (gcsToLowerAscii(s[i]) != gcsToLowerAscii(prefix[i])) return false;
    }
    return true;
}

fn gcsEqlCI(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) return false;
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (gcsToLowerAscii(a[i]) != gcsToLowerAscii(b[i])) return false;
    }
    return true;
}

fn gcsIsNonNegIntStr(s: []const u8): bool {
    if (s.len == 0) return false;
    if (s.len == 1) return s[0] >= '0' && s[0] <= '9';
    if (s[0] < '1' || s[0] > '9') return false;
    let i: usize = 1;
    while (i < s.len) : (i += 1) {
        if (s[i] < '0' || s[i] > '9') return false;
    }
    return true;
}

fn gcsParseNonNegInt(s: []const u8): usize {
    return std.fmt.parseInt(usize, s, 10) catch 0;
}

fn gcsHasWordCI(s: []const u8, word: []const u8): bool {
    if (word.len == 0 || s.len < word.len) return false;
    let i: usize = 0;
    while (i + word.len <= s.len) : (i += 1) {
        let match_ok = true;
        let j: usize = 0;
        while (j < word.len) : (j += 1) {
            if (gcsToLowerAscii(s[i + j]) != gcsToLowerAscii(word[j])) {
                match_ok = false;
                break;
            }
        }
        if (match_ok) {
            const left_ok = (i == 0) || !((s[i - 1] >= 'a' && s[i - 1] <= 'z') || (s[i - 1] >= 'A' && s[i - 1] <= 'Z') || (s[i - 1] >= '0' && s[i - 1] <= '9') || s[i - 1] == '_');
            const end_idx = i + word.len;
            const right_ok = (end_idx == s.len) || !((s[end_idx] >= 'a' && s[end_idx] <= 'z') || (s[end_idx] >= 'A' && s[end_idx] <= 'Z') || (s[end_idx] >= '0' && s[end_idx] <= '9') || s[end_idx] == '_');
            if (left_ok && right_ok) return true;
        }
    }
    return false;
}

fn gcsSplitTopLevelWs(alloc: std.mem.Allocator, str: []const u8): [][]const u8 {
    let parts = ManagedVec<[]const u8>.init(alloc);
    let depth: i32 = 0;
    let quote: u8 = 0;
    let cur = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < str.len) : (i += 1) {
        const ch = str[i];
        if (quote != 0) {
            cur.appendByte(ch) catch {};
            if (ch == '\\' && i + 1 < str.len) {
                i += 1;
                cur.appendByte(str[i]) catch {};
            } else if (ch == quote) {
                quote = 0;
            }
            continue;
        }
        if (ch == '\'' || ch == '"') {
            quote = ch;
            cur.appendByte(ch) catch {};
            continue;
        }
        if (ch == '(') {
            depth += 1;
            cur.appendByte(ch) catch {};
            continue;
        }
        if (ch == ')') {
            if (depth > 0) depth -= 1;
            cur.appendByte(ch) catch {};
            continue;
        }
        if (depth == 0 && gcsIsWs(ch)) {
            if (cur.items.len > 0) {
                const s = unsafe { alloc.dupe(u8, cur.items) } catch "";
                parts.push(s) catch {};
                cur.clearRetainingCapacity();
            }
            continue;
        }
        cur.appendByte(ch) catch {};
    }
    if (cur.items.len > 0) {
        const s = unsafe { alloc.dupe(u8, cur.items) } catch "";
        parts.push(s) catch {};
    }
    return parts.toOwnedSlice() catch [];
}

fn gcsSplitWs(alloc: std.mem.Allocator, str: []const u8): [][]const u8 {
    let parts = ManagedVec<[]const u8>.init(alloc);
    let i: usize = 0;
    while (i < str.len) {
        while (i < str.len && gcsIsWs(str[i])) : (i += 1) {}
        if (i >= str.len) break;
        const start = i;
        while (i < str.len && !gcsIsWs(str[i])) : (i += 1) {}
        parts.push(str[start..i]) catch {};
    }
    return parts.toOwnedSlice() catch [];
}

fn gcsSplitCommaTrim(alloc: std.mem.Allocator, str: []const u8): [][]const u8 {
    let parts = ManagedVec<[]const u8>.init(alloc);
    let start: usize = 0;
    let i: usize = 0;
    while (i <= str.len) : (i += 1) {
        if (i == str.len || str[i] == ',') {
            parts.push(gcsTrim(str[start..i])) catch {};
            start = i + 1;
        }
    }
    return parts.toOwnedSlice() catch [];
}

// =========================================================================
// 3. QuickJS Helpers & Bridge Wrappers
// =========================================================================

fn gcsClearEx(ctx: *JSContext) {
    const ex = JS_GetException(ctx);
    JS_FreeValue(ctx, ex);
}

fn gcsIsObj(v: JSValue): bool {
    return v.tag == JS_TAG_OBJECT;
}

fn gcsIsNullOrUndef(v: JSValue): bool {
    return v.tag == JS_TAG_NULL || v.tag == JS_TAG_UNDEFINED;
}

fn gcsToStr(ctx_raw: *JSContext!, alloc: std.mem.Allocator, val: JSValue): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        gcsClearEx(ctx);
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, slice) } catch "";
}

fn gcsToStrOpt(ctx_raw: *JSContext!, alloc: std.mem.Allocator, val: JSValue): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (val.tag != JS_TAG_STRING) return null;
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) {
        gcsClearEx(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, slice) } catch null;
}

fn gcsGetStrProp(ctx_raw: *JSContext!, alloc: std.mem.Allocator, obj: JSValue, name: [*c]const u8): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (!gcsIsObj(obj)) return "";
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (gcsIsNullOrUndef(v)) return "";
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
    if (ptr == null) {
        gcsClearEx(ctx);
        return "";
    }
    defer JS_FreeCString(ctx, ptr);
    const slice = unsafe { ptr.?[0..len] };
    return unsafe { alloc.dupe(u8, slice) } catch "";
}

fn gcsGetNumProp(ctx: *JSContext, obj: JSValue, name: [*c]const u8): f64 {
    if (!gcsIsObj(obj)) return 0.0;
    const v = JS_GetPropertyStr(ctx, obj, name);
    defer JS_FreeValue(ctx, v);
    if (v.tag == JS_TAG_INT) {
        let iv: i32 = 0;
        if (JS_ToInt32(ctx, &iv, v) == 0) return f64(iv);
        return 0.0;
    }
    if (v.tag == JS_TAG_FLOAT64) {
        let fv: f64 = 0.0;
        if (JS_ToFloat64(ctx, &fv, v) == 0) return fv;
        return 0.0;
    }
    let fv: f64 = 0.0;
    if (JS_ToFloat64(ctx, &fv, v) == 0) {
        if (std.math.isNan(fv)) return 0.0;
        return fv;
    }
    gcsClearEx(ctx);
    return 0.0;
}

fn gcsGetAttrStr(ctx_raw: *JSContext!, alloc: std.mem.Allocator, el: JSValue, attr_name: []const u8): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (!gcsIsObj(el)) return "";
    const fn_val = JS_GetPropertyStr(ctx, el, "getAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return "";
    const j_name = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, j_name);
    let args: [1]JSValue = [j_name];
    const res = JS_Call(ctx, fn_val, el, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        gcsClearEx(ctx);
        return "";
    }
    defer JS_FreeValue(ctx, res);
    if (gcsIsNullOrUndef(res)) return "";
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, res, 0);
    if (sptr == null) {
        gcsClearEx(ctx);
        return "";
    }
    defer JS_FreeCString(ctx, sptr);
    const sslice = unsafe { sptr.?[0..slen] };
    return unsafe { alloc.dupe(u8, sslice) } catch "";
}

fn gcsHasAttr(ctx: *JSContext, el: JSValue, attr_name: []const u8): bool {
    if (!gcsIsObj(el)) return false;
    const fn_val = JS_GetPropertyStr(ctx, el, "hasAttribute");
    defer JS_FreeValue(ctx, fn_val);
    if (!JS_IsFunction(ctx, fn_val)) return false;
    const j_name = jsNewString(ctx, attr_name);
    defer JS_FreeValue(ctx, j_name);
    let args: [1]JSValue = [j_name];
    const res = JS_Call(ctx, fn_val, el, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(res)) {
        gcsClearEx(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, res);
    return JS_ToBool(ctx, res) != 0;
}

fn gcsGetNodeType(ctx: *JSContext, el: JSValue): i32 {
    if (!gcsIsObj(el)) return 0;
    const v = JS_GetPropertyStr(ctx, el, "nodeType");
    defer JS_FreeValue(ctx, v);
    let nt: i32 = 0;
    if (JS_ToInt32(ctx, &nt, v) != 0) {
        gcsClearEx(ctx);
        return 0;
    }
    return nt;
}

fn gcsGetNid(ctx: *JSContext, el: JSValue): i32 {
    if (!gcsIsObj(el)) return 0;
    const v1 = JS_GetPropertyStr(ctx, el, "_nid");
    defer JS_FreeValue(ctx, v1);
    if (v1.tag == JS_TAG_INT || v1.tag == JS_TAG_FLOAT64) {
        let n1: i32 = 0;
        if (JS_ToInt32(ctx, &n1, v1) == 0 && n1 > 0) return n1;
    }
    const v2 = JS_GetPropertyStr(ctx, el, "__nid");
    defer JS_FreeValue(ctx, v2);
    if (v2.tag == JS_TAG_INT || v2.tag == JS_TAG_FLOAT64) {
        let n2: i32 = 0;
        if (JS_ToInt32(ctx, &n2, v2) == 0 && n2 > 0) return n2;
    }
    return 0;
}

fn gcsIsConnected(ctx: *JSContext, el: JSValue): bool {
    if (!gcsIsObj(el)) return true;
    const v = JS_GetPropertyStr(ctx, el, "isConnected");
    const has_bool = v.tag == JS_TAG_BOOL;
    const b = if (has_bool) JS_ToBool(ctx, v) != 0 else true;
    JS_FreeValue(ctx, v);
    if (has_bool && !b) return false;
    if (gcsGetNodeType(ctx, el) == 0) return b;
    let curr = JS_DupValue(ctx, el);
    let guard: i32 = 0;
    while (gcsIsObj(curr) && guard < 10000) : (guard += 1) {
        const nt = gcsGetNodeType(ctx, curr);
        if (nt == 9) {
            JS_FreeValue(ctx, curr);
            return true;
        }
        if (nt == 11) {
            const host = JS_GetPropertyStr(ctx, curr, "host");
            if (gcsIsObj(host)) {
                JS_FreeValue(ctx, curr);
                curr = host;
                continue;
            }
            JS_FreeValue(ctx, host);
            JS_FreeValue(ctx, curr);
            return false;
        }
        const next = JS_GetPropertyStr(ctx, curr, "parentNode");
        JS_FreeValue(ctx, curr);
        curr = next;
    }
    JS_FreeValue(ctx, curr);
    return false;
}

fn gcsGetArrayLen(ctx: *JSContext, arr: JSValue): usize {
    if (!gcsIsObj(arr)) return 0;
    const v = JS_GetPropertyStr(ctx, arr, "length");
    defer JS_FreeValue(ctx, v);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, v) != 0) {
        gcsClearEx(ctx);
        return 0;
    }
    if (n < 0) return 0;
    return usize(n);
}

fn gcsCallWinHelper(
    ctx: *JSContext,
    global_obj: JSValue,
    primary_name: [*c]const u8,
    fallback_name: [*c]const u8,
    argc: i32,
    argv: [*]const JSValue!,
): JSValue {
    let f = JS_GetPropertyStr(ctx, global_obj, primary_name);
    if (!JS_IsFunction(ctx, f)) {
        JS_FreeValue(ctx, f);
        f = JS_GetPropertyStr(ctx, global_obj, fallback_name);
    }
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return jsUndefined();
    const res = JS_Call(ctx, f, global_obj, argc, argv);
    if (jsIsException(res)) {
        gcsClearEx(ctx);
        return jsUndefined();
    }
    return res;
}

fn gcsNewMap(ctx: *JSContext, global_obj: JSValue, init_val: JSValue): JSValue {
    const map_ctor = JS_GetPropertyStr(ctx, global_obj, "Map");
    defer JS_FreeValue(ctx, map_ctor);
    if (!JS_IsFunction(ctx, map_ctor)) return jsNull();
    if (gcsIsNullOrUndef(init_val)) {
        const m = JS_CallConstructor(ctx, map_ctor, 0, unsafe { @ptrCast(&init_val) });
        if (jsIsException(m)) {
            gcsClearEx(ctx);
            return jsNull();
        }
        return m;
    }
    let args: [1]JSValue = [init_val];
    const m = JS_CallConstructor(ctx, map_ctor, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(m)) {
        gcsClearEx(ctx);
        return jsNull();
    }
    return m;
}

fn gcsMapHas(ctx: *JSContext, map_obj: JSValue, key: []const u8): bool {
    if (!gcsIsObj(map_obj)) return false;
    const f = JS_GetPropertyStr(ctx, map_obj, "has");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return false;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    let args: [1]JSValue = [jk];
    const r = JS_Call(ctx, f, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
        return false;
    }
    defer JS_FreeValue(ctx, r);
    return JS_ToBool(ctx, r) != 0;
}

fn gcsMapGetOpt(ctx_raw: *JSContext!, alloc: std.mem.Allocator, map_obj: JSValue, key: []const u8): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (!gcsIsObj(map_obj)) return null;
    const f = JS_GetPropertyStr(ctx, map_obj, "get");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    let args: [1]JSValue = [jk];
    const r = JS_Call(ctx, f, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, r);
    if (gcsIsNullOrUndef(r)) return null;
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, r, 0);
    if (sptr == null) {
        gcsClearEx(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, sptr);
    const sslice = unsafe { sptr.?[0..slen] };
    return unsafe { alloc.dupe(u8, sslice) } catch null;
}

fn gcsMapGetDef(ctx_raw: *JSContext!, alloc: std.mem.Allocator, map_obj: JSValue, key: []const u8, def_val: []const u8): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const opt = gcsMapGetOpt(ctx, alloc, map_obj, key);
    if (opt != null && opt.?.len > 0) return opt.?;
    return def_val;
}

fn gcsMapSetStr(ctx: *JSContext, map_obj: JSValue, key: []const u8, val: []const u8) {
    if (!gcsIsObj(map_obj)) return;
    const f = JS_GetPropertyStr(ctx, map_obj, "set");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    const jv = jsNewString(ctx, val);
    defer JS_FreeValue(ctx, jv);
    let args: [2]JSValue = [jk, jv];
    const r = JS_Call(ctx, f, map_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn gcsMapSetVal(ctx: *JSContext, map_obj: JSValue, key: []const u8, val: JSValue) {
    if (!gcsIsObj(map_obj)) return;
    const f = JS_GetPropertyStr(ctx, map_obj, "set");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    let args: [2]JSValue = [jk, val];
    const r = JS_Call(ctx, f, map_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn gcsMapDelete(ctx: *JSContext, map_obj: JSValue, key: []const u8) {
    if (!gcsIsObj(map_obj)) return;
    const f = JS_GetPropertyStr(ctx, map_obj, "delete");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return;
    const jk = jsNewString(ctx, key);
    defer JS_FreeValue(ctx, jk);
    let args: [1]JSValue = [jk];
    const r = JS_Call(ctx, f, map_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn gcsMapSize(ctx: *JSContext, map_obj: JSValue): usize {
    if (!gcsIsObj(map_obj)) return 0;
    const v = JS_GetPropertyStr(ctx, map_obj, "size");
    defer JS_FreeValue(ctx, v);
    let n: i32 = 0;
    if (JS_ToInt32(ctx, &n, v) != 0) {
        gcsClearEx(ctx);
        return 0;
    }
    if (n < 0) return 0;
    return usize(n);
}

fn gcsArrayFromMapKeys(ctx: *JSContext, global_obj: JSValue, map_obj: JSValue): JSValue {
    const arr_ctor = JS_GetPropertyStr(ctx, global_obj, "Array");
    defer JS_FreeValue(ctx, arr_ctor);
    const from_fn = JS_GetPropertyStr(ctx, arr_ctor, "from");
    defer JS_FreeValue(ctx, from_fn);
    const keys_fn = JS_GetPropertyStr(ctx, map_obj, "keys");
    defer JS_FreeValue(ctx, keys_fn);
    if (!JS_IsFunction(ctx, from_fn) || !JS_IsFunction(ctx, keys_fn)) return JS_NewArray(ctx);
    let dummy: [1]JSValue = [jsUndefined()];
    const it = JS_Call(ctx, keys_fn, map_obj, 0, unsafe { @ptrCast(&dummy[0]) });
    if (jsIsException(it)) {
        gcsClearEx(ctx);
        return JS_NewArray(ctx);
    }
    defer JS_FreeValue(ctx, it);
    let args: [1]JSValue = [it];
    const arr = JS_Call(ctx, from_fn, arr_ctor, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(arr)) {
        gcsClearEx(ctx);
        return JS_NewArray(ctx);
    }
    return arr;
}

fn gcsThrowTypeError(ctx: *JSContext, msg: []const u8): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const ctor = JS_GetPropertyStr(ctx, g, "TypeError");
    defer JS_FreeValue(ctx, ctor);
    const j_msg = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, j_msg);
    if (JS_IsFunction(ctx, ctor)) {
        let args: [1]JSValue = [j_msg];
        const err_obj = JS_CallConstructor(ctx, ctor, 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(err_obj)) return JS_Throw(ctx, err_obj);
        gcsClearEx(ctx);
    }
    const base_err = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, base_err, "message", JS_DupValue(ctx, j_msg));
    return JS_Throw(ctx, base_err);
}

fn gcsThrowReadOnly(ctx: *JSContext): JSValue {
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const msg = "These styles are computed, and therefore the properties are read-only.";
    const dom_ex = JS_GetPropertyStr(ctx, g, "DOMException");
    defer JS_FreeValue(ctx, dom_ex);
    const j_msg = jsNewString(ctx, msg);
    defer JS_FreeValue(ctx, j_msg);
    if (JS_IsFunction(ctx, dom_ex)) {
        const j_name = jsNewString(ctx, "NoModificationAllowedError");
        defer JS_FreeValue(ctx, j_name);
        let args: [2]JSValue = [j_msg, j_name];
        const err_obj = JS_CallConstructor(ctx, dom_ex, 2, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(err_obj)) return JS_Throw(ctx, err_obj);
        gcsClearEx(ctx);
    }
    const err_ctor = JS_GetPropertyStr(ctx, g, "Error");
    defer JS_FreeValue(ctx, err_ctor);
    if (JS_IsFunction(ctx, err_ctor)) {
        let args: [1]JSValue = [j_msg];
        const err_obj = JS_CallConstructor(ctx, err_ctor, 1, unsafe { @ptrCast(&args[0]) });
        if (!jsIsException(err_obj)) {
            * = JS_SetPropertyStr(ctx, err_obj, "name", jsNewString(ctx, "NoModificationAllowedError"));
            return JS_Throw(ctx, err_obj);
        }
        gcsClearEx(ctx);
    }
    const fallback = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, fallback, "name", jsNewString(ctx, "NoModificationAllowedError"));
    * = JS_SetPropertyStr(ctx, fallback, "message", JS_DupValue(ctx, j_msg));
    return JS_Throw(ctx, fallback);
}

fn gcsMarkNative(ctx: *JSContext, global: JSValue, fn_val: JSValue, name: []const u8) {
    let mark_fn = JS_GetPropertyStr(ctx, global, "markNative");
    if (!JS_IsFunction(ctx, mark_fn)) {
        JS_FreeValue(ctx, mark_fn);
        mark_fn = JS_GetPropertyStr(ctx, global, "__capsurf_markNative");
    }
    defer JS_FreeValue(ctx, mark_fn);
    if (!JS_IsFunction(ctx, mark_fn)) return;
    const j_name = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, j_name);
    let args: [2]JSValue = [fn_val, j_name];
    const r = JS_Call(ctx, mark_fn, global, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn gcsEvalCssLengthExpr(ctx: *JSContext, global_obj: JSValue, expr: []const u8, pct_base: f64, fs_px: f64): f64? {
    const j_expr = jsNewString(ctx, expr);
    defer JS_FreeValue(ctx, j_expr);
    let args: [3]JSValue = [j_expr, jsFloat(pct_base), jsFloat(fs_px)];
    const r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_evalCssLengthExpr", "evalCssLengthExpr", 3, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, r);
    if (gcsIsNullOrUndef(r)) return null;
    let fv: f64 = 0.0;
    if (JS_ToFloat64(ctx, &fv, r) != 0) {
        gcsClearEx(ctx);
        return null;
    }
    if (std.math.isNan(fv) || !std.math.isFinite(fv)) return null;
    return fv;
}

fn gcsFormatCssPx(ctx_raw: *JSContext!, alloc: std.mem.Allocator, global_obj: JSValue, px: f64): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    let args: [1]JSValue = [jsFloat(px)];
    const r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_formatCssPx", "formatCssPx", 1, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, r);
    if (gcsIsNullOrUndef(r)) return "0px";
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, r, 0);
    if (sptr == null) {
        gcsClearEx(ctx);
        return "0px";
    }
    defer JS_FreeCString(ctx, sptr);
    const sslice = unsafe { sptr.?[0..slen] };
    return unsafe { alloc.dupe(u8, sslice) } catch "0px";
}

fn gcsComputeUsedWidthPx(ctx: *JSContext, global_obj: JSValue, el: JSValue, fallback: f64): f64 {
    let args: [2]JSValue = [el, jsFloat(fallback)];
    const r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_computeElementUsedWidthPx", "computeElementUsedWidthPx", 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, r);
    let fv: f64 = fallback;
    if (JS_ToFloat64(ctx, &fv, r) != 0 || std.math.isNan(fv)) {
        gcsClearEx(ctx);
        return fallback;
    }
    return fv;
}

fn gcsComputeUsedHeightPx(ctx: *JSContext, global_obj: JSValue, el: JSValue, fallback: f64): f64 {
    let args: [2]JSValue = [el, jsFloat(fallback)];
    const r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_computeElementUsedHeightPx", "computeElementUsedHeightPx", 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, r);
    let fv: f64 = fallback;
    if (JS_ToFloat64(ctx, &fv, r) != 0 || std.math.isNan(fv)) {
        gcsClearEx(ctx);
        return fallback;
    }
    return fv;
}

// =========================================================================
// 4. Per-Instance GcsState & Class Registration
// =========================================================================

let g_gcs_state_class_id: u32 = 0;

struct GcsState {
    normalized_pseudo: []const u8,
    last_style_attr: []const u8,
    last_dom_epoch: f64,
    last_cssom_epoch: f64,
    last_hovered_nid: i32,
    last_anim_tick: f64,
    last_vw: f64,
    last_vh: f64,
}

struct GcsVpDims {
    vw: f64,
    vh: f64,
}

struct GcsIframeVpCacheEntry {
    valid: bool = false,
    ctx_ptr: usize = 0,
    global_ptr: u64 = 0,
    doc_ptr: u64 = 0,
    fe_ptr: u64 = 0,
    fe_nid: i32 = 0,
    parent_css_sig: u64 = 0,
    vw: f64 = 0.0,
    vh: f64 = 0.0,
}

@tls let g_in_gcs_vp_dims: bool = false;
@tls let g_gcs_cached_vw: f64 = 0.0;
@tls let g_gcs_cached_vh: f64 = 0.0;
@tls let g_gcs_iframe_vp_cache: [8]GcsIframeVpCacheEntry = [
    GcsIframeVpCacheEntry{}, GcsIframeVpCacheEntry{}, GcsIframeVpCacheEntry{}, GcsIframeVpCacheEntry{},
    GcsIframeVpCacheEntry{}, GcsIframeVpCacheEntry{}, GcsIframeVpCacheEntry{}, GcsIframeVpCacheEntry{},
];

struct GcsProxyGetDescCache {
    valid: bool = false,
    ctx_ptr: usize = 0,
    state_u64: u64 = 0,
    target_u64: u64 = 0,
    dom_epoch: f64 = 0.0,
    cssom_epoch: f64 = 0.0,
    prop_len: u16 = 0,
    val_len: u16 = 0,
    prop_buf: [64]u8 = undefined,
    val_buf: [256]u8 = undefined,
}

@tls let g_gcs_proxy_get_desc_cache: GcsProxyGetDescCache = GcsProxyGetDescCache{};

fn gcsProxyGetDescCacheStore(
    ctx: *JSContext,
    global_obj: JSValue,
    state_obj: JSValue,
    target: JSValue,
    prop: []const u8,
    val: []const u8,
) {
    if (prop.len == 0 || prop.len > 64 || val.len > 256) {
        g_gcs_proxy_get_desc_cache.valid = false;
        return;
    }
    if (prop[0] == '_' || std.mem.startsWith(u8, prop, "--")) {
        g_gcs_proxy_get_desc_cache.valid = false;
        return;
    }
    g_gcs_proxy_get_desc_cache.ctx_ptr = unsafe { @intFromPtr(ctx) };
    g_gcs_proxy_get_desc_cache.state_u64 = unsafe { state_obj.u.uint64 };
    g_gcs_proxy_get_desc_cache.target_u64 = unsafe { target.u.uint64 };
    g_gcs_proxy_get_desc_cache.dom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_domMutationEpoch");
    g_gcs_proxy_get_desc_cache.cssom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_cssom_epoch");
    g_gcs_proxy_get_desc_cache.prop_len = u16(prop.len);
    g_gcs_proxy_get_desc_cache.val_len = u16(val.len);
    let pi: usize = 0;
    while (pi < prop.len) : (pi += 1) {
        g_gcs_proxy_get_desc_cache.prop_buf[pi] = prop[pi];
    }
    let vi: usize = 0;
    while (vi < val.len) : (vi += 1) {
        g_gcs_proxy_get_desc_cache.val_buf[vi] = val[vi];
    }
    g_gcs_proxy_get_desc_cache.valid = true;
}

fn gcsReturnAndCacheProxyGet(
    ctx: *JSContext,
    global_obj: JSValue,
    state_obj: JSValue,
    target: JSValue,
    prop: []const u8,
    val: []const u8,
): JSValue {
    gcsProxyGetDescCacheStore(ctx, global_obj, state_obj, target, prop, val);
    return jsNewString(ctx, val);
}

fn gcsProxyGetDescCacheTake(
    ctx: *JSContext,
    state_obj: JSValue,
    target: JSValue,
    prop_val: JSValue,
): JSValue {
    if (!g_gcs_proxy_get_desc_cache.valid) return jsUndefined();
    if (prop_val.tag != JS_TAG_STRING) return jsUndefined();
    const ctx_ptr = unsafe { @intFromPtr(ctx) };
    const state_u64 = unsafe { state_obj.u.uint64 };
    const target_u64 = unsafe { target.u.uint64 };
    if (g_gcs_proxy_get_desc_cache.ctx_ptr != ctx_ptr ||
        g_gcs_proxy_get_desc_cache.state_u64 != state_u64 ||
        g_gcs_proxy_get_desc_cache.target_u64 != target_u64) {
        return jsUndefined();
    }
    let plen: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &plen, prop_val, 0);
    if (ptr == null) {
        gcsClearEx(ctx);
        return jsUndefined();
    }
    defer JS_FreeCString(ctx, ptr);
    const cached_plen = usize(g_gcs_proxy_get_desc_cache.prop_len);
    if (plen != cached_plen) return jsUndefined();
    const p_slice = unsafe { ptr.?[0..plen] };
    if (!std.mem.eql(u8, g_gcs_proxy_get_desc_cache.prop_buf[0..cached_plen], p_slice)) {
        return jsUndefined();
    }
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const cur_dom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_domMutationEpoch");
    const cur_cssom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_cssom_epoch");
    if (cur_dom_epoch != g_gcs_proxy_get_desc_cache.dom_epoch ||
        cur_cssom_epoch != g_gcs_proxy_get_desc_cache.cssom_epoch) {
        g_gcs_proxy_get_desc_cache.valid = false;
        return jsUndefined();
    }
    g_gcs_proxy_get_desc_cache.valid = false;
    const vlen = usize(g_gcs_proxy_get_desc_cache.val_len);
    const val_js = if (vlen > 0)
        jsNewString(ctx, g_gcs_proxy_get_desc_cache.val_buf[0..vlen])
    else
        jsNewString(ctx, "");
    const desc = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, desc, "value", val_js);
    * = JS_SetPropertyStr(ctx, desc, "writable", jsFalse());
    * = JS_SetPropertyStr(ctx, desc, "enumerable", jsFalse());
    * = JS_SetPropertyStr(ctx, desc, "configurable", jsTrue());
    return desc;
}

fn gcsGetPropStrSafe(ctx: *JSContext, obj: JSValue, prop: [*c]const u8): JSValue {
    if (!gcsIsObj(obj)) return jsUndefined();
    const v = JS_GetPropertyStr(ctx, obj, prop);
    if (jsIsException(v)) {
        gcsClearEx(ctx);
        return jsUndefined();
    }
    return v;
}

fn gcsVpHashMixU64(h_in: u64, v: u64): u64 {
    let h = h_in ^ v;
    h *%= 0x100000001b3;
    return h;
}

fn gcsVpHashMixBytes(h_in: u64, s: []const u8): u64 {
    let h = h_in;
    for (b of s) {
        h ^= @as(u64, b);
        h *%= 0x100000001b3;
    }
    return gcsVpHashMixU64(h, @as(u64, s.len));
}

fn gcsVpHashJsVal(ctx: *JSContext, v: JSValue, h_in: u64): u64 {
    if (v.tag == JS_TAG_STRING) {
        let len: usize = 0;
        const ptr = JS_ToCStringLen2(ctx, &len, v, 0);
        if (ptr != null) {
            defer JS_FreeCString(ctx, ptr);
            return gcsVpHashMixBytes(h_in, unsafe { ptr.?[0..len] });
        }
        gcsClearEx(ctx);
    } else if (v.tag == JS_TAG_INT || v.tag == JS_TAG_FLOAT64) {
        return gcsVpHashMixU64(h_in, unsafe { v.u.uint64 });
    } else if (v.tag == JS_TAG_NULL || v.tag == JS_TAG_UNDEFINED) {
        return gcsVpHashMixU64(h_in, 0x9e3779b97f4a7c15);
    }
    return gcsVpHashMixU64(h_in, @as(u64, @bitCast(@as(i64, v.tag))));
}

fn gcsVpHashJsProp(ctx: *JSContext, obj: JSValue, prop: [*c]const u8, h_in: u64): u64 {
    const v = gcsGetPropStrSafe(ctx, obj, prop);
    defer JS_FreeValue(ctx, v);
    return gcsVpHashJsVal(ctx, v, h_in);
}

fn gcsVpHashContainerStyleChildren(ctx: *JSContext, container: JSValue, h_in: u64): u64 {
    if (!gcsIsObj(container)) return gcsVpHashMixU64(h_in, 0);
    const ch = gcsGetPropStrSafe(ctx, container, "_children");
    defer JS_FreeValue(ctx, ch);
    if (!gcsIsObj(ch)) return gcsVpHashMixU64(h_in, 0);
    const clen = gcsGetArrayLen(ctx, ch);
    let h = gcsVpHashMixU64(h_in, @as(u64, clen));
    if (clen > 128) return 0;
    let i: u32 = 0;
    while (@as(usize, i) < clen) : (i += 1) {
        const node = JS_GetPropertyUint32(ctx, ch, i);
        defer JS_FreeValue(ctx, node);
        if (!gcsIsObj(node)) continue;
        h = gcsVpHashMixU64(h, unsafe { node.u.uint64 });
        let tn_v = gcsGetPropStrSafe(ctx, node, "_tagName");
        if (tn_v.tag != JS_TAG_STRING) {
            JS_FreeValue(ctx, tn_v);
            tn_v = gcsGetPropStrSafe(ctx, node, "_localName");
        }
        defer JS_FreeValue(ctx, tn_v);
        if (tn_v.tag == JS_TAG_STRING) {
            let tlen: usize = 0;
            const tptr = JS_ToCStringLen2(ctx, &tlen, tn_v, 0);
            if (tptr != null) {
                defer JS_FreeCString(ctx, tptr);
                const tslice = unsafe { tptr.?[0..tlen] };
                if (gcsEqlCI(tslice, "STYLE")) {
                    const sh = gcsGetPropStrSafe(ctx, node, "_sheet");
                    defer JS_FreeValue(ctx, sh);
                    if (gcsIsObj(sh)) {
                        h = gcsVpHashJsProp(ctx, sh, "_hasCssomMutation", h);
                        h = gcsVpHashJsProp(ctx, sh, "_cascadeCssText", h);
                    }
                    h = gcsVpHashJsProp(ctx, node, "textContent", h);
                } else if (gcsEqlCI(tslice, "LINK")) {
                    const l_attrs = gcsGetPropStrSafe(ctx, node, "_attrs");
                    defer JS_FreeValue(ctx, l_attrs);
                    if (gcsIsObj(l_attrs)) {
                        h = gcsVpHashJsProp(ctx, l_attrs, "href", h);
                        h = gcsVpHashJsProp(ctx, l_attrs, "rel", h);
                        h = gcsVpHashJsProp(ctx, l_attrs, "media", h);
                        h = gcsVpHashJsProp(ctx, l_attrs, "disabled", h);
                    }
                    h = gcsVpHashJsProp(ctx, node, "_disabled", h);
                }
            } else {
                gcsClearEx(ctx);
            }
        }
    }
    return h;
}

fn gcsComputeIframeParentCssSig(ctx: *JSContext, fe: JSValue): u64 {
    let h: u64 = 0xcbf29ce484222325;
    h = gcsVpHashJsProp(ctx, fe, "_styleCascadeText", h);
    h = gcsVpHashJsProp(ctx, fe, "width", h);
    h = gcsVpHashJsProp(ctx, fe, "height", h);
    const attrs = gcsGetPropStrSafe(ctx, fe, "_attrs");
    defer JS_FreeValue(ctx, attrs);
    if (gcsIsObj(attrs)) {
        h = gcsVpHashMixU64(h, 1);
        h = gcsVpHashJsProp(ctx, attrs, "style", h);
        h = gcsVpHashJsProp(ctx, attrs, "width", h);
        h = gcsVpHashJsProp(ctx, attrs, "height", h);
        h = gcsVpHashJsProp(ctx, attrs, "class", h);
        h = gcsVpHashJsProp(ctx, attrs, "id", h);
    } else {
        h = gcsVpHashMixU64(h, 0);
    }
    const pdoc = gcsGetPropStrSafe(ctx, fe, "ownerDocument");
    defer JS_FreeValue(ctx, pdoc);
    if (!gcsIsObj(pdoc)) return h;
    h = gcsVpHashMixU64(h, unsafe { pdoc.u.uint64 });
    const head = gcsGetPropStrSafe(ctx, pdoc, "head");
    defer JS_FreeValue(ctx, head);
    const hh = gcsVpHashContainerStyleChildren(ctx, head, h);
    if (hh == 0) return 0;
    h = hh;
    const body = gcsGetPropStrSafe(ctx, pdoc, "body");
    defer JS_FreeValue(ctx, body);
    const bh = gcsVpHashContainerStyleChildren(ctx, body, h);
    if (bh == 0) return 0;
    h = bh;
    const sn_cache = gcsGetPropStrSafe(ctx, pdoc, "_cachedStyleNodes");
    defer JS_FreeValue(ctx, sn_cache);
    if (gcsIsObj(sn_cache)) {
        const nodes = gcsGetPropStrSafe(ctx, sn_cache, "nodes");
        defer JS_FreeValue(ctx, nodes);
        if (gcsIsObj(nodes)) {
            const nlen = gcsGetArrayLen(ctx, nodes);
            h = gcsVpHashMixU64(h, @as(u64, nlen));
            let ni: u32 = 0;
            while (@as(usize, ni) < nlen) : (ni += 1) {
                const sn = JS_GetPropertyUint32(ctx, nodes, ni);
                defer JS_FreeValue(ctx, sn);
                if (gcsIsObj(sn)) {
                    h = gcsVpHashMixU64(h, unsafe { sn.u.uint64 });
                    h = gcsVpHashJsProp(ctx, sn, "_cachedHashVal", h);
                    h = gcsVpHashJsProp(ctx, sn, "_cachedHashText", h);
                }
            }
        }
    }
    return h;
}

fn gcsGetIframeElementForWin(ctx: *JSContext, win: JSValue, doc: JSValue): JSValue {
    if (gcsIsObj(win)) {
        const fe1 = gcsGetPropStrSafe(ctx, win, "_frameElement");
        if (gcsIsObj(fe1)) return fe1;
        JS_FreeValue(ctx, fe1);
        const fe2 = gcsGetPropStrSafe(ctx, win, "frameElement");
        if (gcsIsObj(fe2)) return fe2;
        JS_FreeValue(ctx, fe2);
    }
    if (gcsIsObj(doc)) {
        const fe3 = gcsGetPropStrSafe(ctx, doc, "_iframeElement");
        if (gcsIsObj(fe3)) return fe3;
        JS_FreeValue(ctx, fe3);
    }
    return jsNull();
}

fn gcsGetViewportDims(ctx: *JSContext, global_obj: JSValue, live_doc: JSValue): GcsVpDims {
    if (g_in_gcs_vp_dims) {
        return GcsVpDims{
            vw: if (g_gcs_cached_vw > 0.0) g_gcs_cached_vw else 800.0,
            vh: if (g_gcs_cached_vh > 0.0) g_gcs_cached_vh else 600.0,
        };
    }

    let view = jsNull();
    if (gcsIsObj(live_doc)) {
        view = JS_GetPropertyStr(ctx, live_doc, "defaultView");
        if (jsIsException(view)) {
            gcsClearEx(ctx);
            view = jsNull();
        }
    }
    defer JS_FreeValue(ctx, view);

    g_in_gcs_vp_dims = true;
    if (gcsIsObj(global_obj)) {
        * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_in_vp_dims", jsBool(true));
    }
    defer {
        g_in_gcs_vp_dims = false;
        if (gcsIsObj(global_obj)) {
            * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_in_vp_dims", jsBool(false));
        }
    }

    let has_fe = false;
    let ctx_ptr: usize = 0;
    let global_ptr: u64 = 0;
    let doc_ptr: u64 = 0;
    let fe_ptr: u64 = 0;
    let fe_nid: i32 = 0;
    let parent_css_sig: u64 = 0;
    let slot: usize = 0;
    const is_top_win = gcsIsObj(view) && gcsIsObj(global_obj) &&
        unsafe { view.u.uint64 } == unsafe { global_obj.u.uint64 };
    if (!is_top_win && (gcsIsObj(view) || gcsIsObj(live_doc))) {
        const fe = gcsGetIframeElementForWin(ctx, view, live_doc);
        defer JS_FreeValue(ctx, fe);
        if (gcsIsObj(fe)) {
            has_fe = true;
            ctx_ptr = unsafe { @intFromPtr(ctx) };
            global_ptr = unsafe { global_obj.u.uint64 };
            doc_ptr = if (gcsIsObj(live_doc)) unsafe { live_doc.u.uint64 } else 0;
            fe_ptr = unsafe { fe.u.uint64 };
            fe_nid = gcsGetNid(ctx, fe);
            parent_css_sig = gcsComputeIframeParentCssSig(ctx, fe);
            slot = @as(usize, @intCast((doc_ptr ^ fe_ptr) & 7));
            if (parent_css_sig != 0) {
                const ent = g_gcs_iframe_vp_cache[slot];
                if (ent.valid &&
                    ent.ctx_ptr == ctx_ptr &&
                    ent.global_ptr == global_ptr &&
                    ent.doc_ptr == doc_ptr &&
                    ent.fe_ptr == fe_ptr &&
                    ent.fe_nid == fe_nid &&
                    ent.parent_css_sig == parent_css_sig) {
                    if (ent.vw > 0.0) g_gcs_cached_vw = ent.vw;
                    if (ent.vh > 0.0) g_gcs_cached_vh = ent.vh;
                    return GcsVpDims{ vw: ent.vw, vh: ent.vh };
                }
            }
        }
    }

    let vw: f64 = 0.0;
    let vh: f64 = 0.0;
    const target = if (gcsIsObj(view)) view else global_obj;
    if (gcsIsObj(target)) {
        vw = gcsGetNumProp(ctx, target, "innerWidth");
        vh = gcsGetNumProp(ctx, target, "innerHeight");
        if (std.math.isNan(vw)) vw = 0.0;
        if (std.math.isNan(vh)) vh = 0.0;
        if (vw > 0.0) g_gcs_cached_vw = vw;
        if (vh > 0.0) g_gcs_cached_vh = vh;
        if (has_fe && parent_css_sig != 0) {
            g_gcs_iframe_vp_cache[slot] = GcsIframeVpCacheEntry{
                valid: true,
                ctx_ptr: ctx_ptr,
                global_ptr: global_ptr,
                doc_ptr: doc_ptr,
                fe_ptr: fe_ptr,
                fe_nid: fe_nid,
                parent_css_sig: parent_css_sig,
                vw: vw,
                vh: vh,
            };
        }
    }
    return GcsVpDims{ vw: vw, vh: vh };
}

@c fn qjs_gcs_state_finalizer(rt: *JSRuntime, val: JSValue) {
    * = rt;
    if (g_gcs_proxy_get_desc_cache.valid && g_gcs_proxy_get_desc_cache.state_u64 == unsafe { val.u.uint64 }) {
        g_gcs_proxy_get_desc_cache.valid = false;
    }
    const raw = JS_GetOpaque(val, g_gcs_state_class_id);
    if (raw == null) return;
    const st: *GcsState! = unsafe { @ptrCast(@alignCast(raw.?)) };
    if (st.normalized_pseudo.len > 0) {
        unsafe { std.heap.c_allocator.free(st.normalized_pseudo); }
    }
    if (st.last_style_attr.len > 0) {
        unsafe { std.heap.c_allocator.free(st.last_style_attr); }
    }
    unsafe { std.heap.c_allocator.destroy(st); }
}

fn gcsGetNativeState(state_obj: JSValue): (*GcsState!)? {
    if (!gcsIsObj(state_obj) || g_gcs_state_class_id == 0) return null;
    const raw = JS_GetOpaque(state_obj, g_gcs_state_class_id);
    if (raw == null) return null;
    return unsafe { @ptrCast(@alignCast(raw.?)) };
}

fn gcsReplaceOwnedStr(dst: *[]const u8, new_s: []const u8) {
    if (dst.*.len > 0) {
        unsafe { std.heap.c_allocator.free(dst.*); }
        dst.* = "";
    }
    if (new_s.len > 0) {
        dst.* = unsafe { std.heap.c_allocator.dupe(u8, new_s) } catch "";
    }
}

// =========================================================================
// 5. Scroll-Button, Fast Shape-Outside, Native Prop & Align Fast Paths
// =========================================================================

fn gcsResolveScrollButtonDir(ctx_raw: *JSContext!, alloc: std.mem.Allocator, global_obj: JSValue, p_str: []const u8, el: JSValue): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const trimmed = gcsTrim(p_str);
    if (!gcsStartsWithCI(trimmed, "::scroll-button(") || !std.mem.endsWith(u8, trimmed, ")")) return null;
    const inner = gcsTrim(trimmed[16..trimmed.len - 1]);
    if (inner.len == 0) return null;
    for (c of inner) {
        const ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '*' || c == '-';
        if (!ok) return null;
    }
    const arg = gcsToLowerAlloc(alloc, inner);
    if (std.mem.eql(u8, arg, "*")) return "*";
    if (std.mem.eql(u8, arg, "up")) return "up";
    if (std.mem.eql(u8, arg, "down")) return "down";
    if (std.mem.eql(u8, arg, "left")) return "left";
    if (std.mem.eql(u8, arg, "right")) return "right";
    if (!std.mem.eql(u8, arg, "block-start") && !std.mem.eql(u8, arg, "block-end") &&
        !std.mem.eql(u8, arg, "inline-start") && !std.mem.eql(u8, arg, "inline-end")) {
        return null;
    }
    let wm: []const u8 = "horizontal-tb";
    let dir: []const u8 = "ltr";
    const nid = gcsGetNid(ctx, el);
    if (nid > 0) {
        const get_prop_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_get_computed_prop");
        defer JS_FreeValue(ctx, get_prop_fn);
        if (JS_IsFunction(ctx, get_prop_fn)) {
            const j_wm = jsNewString(ctx, "writing-mode");
            defer JS_FreeValue(ctx, j_wm);
            let a1: [2]JSValue = [jsInt(nid), j_wm];
            const wv = JS_Call(ctx, get_prop_fn, global_obj, 2, unsafe { @ptrCast(&a1[0]) });
            if (!jsIsException(wv)) {
                if (!gcsIsNullOrUndef(wv)) {
                    const s = gcsToLowerAlloc(alloc, gcsTrim(gcsToStr(ctx, alloc, wv)));
                    if (s.len > 0) wm = s;
                }
                JS_FreeValue(ctx, wv);
            } else gcsClearEx(ctx);

            const j_dir = jsNewString(ctx, "direction");
            defer JS_FreeValue(ctx, j_dir);
            let a2: [2]JSValue = [jsInt(nid), j_dir];
            const dv = JS_Call(ctx, get_prop_fn, global_obj, 2, unsafe { @ptrCast(&a2[0]) });
            if (!jsIsException(dv)) {
                if (!gcsIsNullOrUndef(dv)) {
                    const s = gcsToLowerAlloc(alloc, gcsTrim(gcsToStr(ctx, alloc, dv)));
                    if (s.len > 0) dir = s;
                }
                JS_FreeValue(ctx, dv);
            } else gcsClearEx(ctx);
        }
    }
    const st_attr = gcsToLowerAlloc(alloc, gcsGetAttrStr(ctx, alloc, el, "style"));
    if (st_attr.len > 0) {
        let start: usize = 0;
        while (start <= st_attr.len) {
            const semi = std.mem.indexOfScalarPos(u8, st_attr, start, ';') ?? st_attr.len;
            const decl = gcsTrim(st_attr[start..semi]);
            if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                const k = gcsTrim(decl[0..colon]);
                const v = gcsTrim(decl[colon + 1..]);
                if (std.mem.eql(u8, k, "writing-mode")) {
                    let end: usize = 0;
                    while (end < v.len && ((v[end] >= 'a' && v[end] <= 'z') || v[end] == '-')) : (end += 1) {}
                    if (end > 0) wm = v[0..end];
                } else if (std.mem.eql(u8, k, "direction")) {
                    if (std.mem.startsWith(u8, v, "ltr") && (v.len == 3 || gcsIsWs(v[3]) || v[3] == '!')) dir = "ltr";
                    else if (std.mem.startsWith(u8, v, "rtl") && (v.len == 3 || gcsIsWs(v[3]) || v[3] == '!')) dir = "rtl";
                }
            }
            if (semi == st_attr.len) break;
            start = semi + 1;
        }
    }
    const dir_attr = gcsToLowerAlloc(alloc, gcsGetAttrStr(ctx, alloc, el, "dir"));
    if (std.mem.eql(u8, dir_attr, "ltr") || std.mem.eql(u8, dir_attr, "rtl")) {
        dir = dir_attr;
    }
    const is_rtl = std.mem.eql(u8, dir, "rtl");
    if (std.mem.eql(u8, wm, "vertical-rl") || std.mem.eql(u8, wm, "sideways-rl")) {
        if (std.mem.eql(u8, arg, "block-start")) return "right";
        if (std.mem.eql(u8, arg, "block-end")) return "left";
        if (std.mem.eql(u8, arg, "inline-start")) return if (is_rtl) "down" else "up";
        return if (is_rtl) "up" else "down";
    }
    if (std.mem.eql(u8, wm, "vertical-lr")) {
        if (std.mem.eql(u8, arg, "block-start")) return "left";
        if (std.mem.eql(u8, arg, "block-end")) return "right";
        if (std.mem.eql(u8, arg, "inline-start")) return if (is_rtl) "down" else "up";
        return if (is_rtl) "up" else "down";
    }
    if (std.mem.eql(u8, wm, "sideways-lr")) {
        if (std.mem.eql(u8, arg, "block-start")) return "left";
        if (std.mem.eql(u8, arg, "block-end")) return "right";
        if (std.mem.eql(u8, arg, "inline-start")) return if (is_rtl) "up" else "down";
        return if (is_rtl) "down" else "up";
    }
    if (std.mem.eql(u8, arg, "block-start")) return "up";
    if (std.mem.eql(u8, arg, "block-end")) return "down";
    if (std.mem.eql(u8, arg, "inline-start")) return if (is_rtl) "right" else "left";
    return if (is_rtl) "left" else "right";
}

fn gcsTryFastShapeOutsideComputed(
    ctx_raw: *JSContext!,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    normalized_pseudo: []const u8,
    live_doc: JSValue,
    p_low: []const u8,
): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (!std.mem.eql(u8, p_low, "shape-outside") || normalized_pseudo.len > 0 || gcsGetNodeType(ctx, element) != 1) return null;

    let sn_args: [1]JSValue = [element];
    const style_nodes = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_getStyleNodesForElement", "getStyleNodesForElement", 1, unsafe { @ptrCast(&sn_args[0]) });
    defer JS_FreeValue(ctx, style_nodes);
    if (gcsGetArrayLen(ctx, style_nodes) > 0) return null;

    if (gcsIsObj(live_doc)) {
        const adopted = JS_GetPropertyStr(ctx, live_doc, "adoptedStyleSheets");
        defer JS_FreeValue(ctx, adopted);
        if (gcsGetArrayLen(ctx, adopted) > 0) return null;
    }

    const has_anim_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_hasCssAnimState");
    defer JS_FreeValue(ctx, has_anim_fn);
    if (JS_IsFunction(ctx, has_anim_fn)) {
        let a_args: [1]JSValue = [element];
        const r = JS_Call(ctx, has_anim_fn, global_obj, 1, unsafe { @ptrCast(&a_args[0]) });
        if (!jsIsException(r)) {
            const b = JS_ToBool(ctx, r) != 0;
            JS_FreeValue(ctx, r);
            if (b) return null;
        } else gcsClearEx(ctx);
    }

    const el_inline = gcsGetAttrStr(ctx, alloc, element, "style");
    if (gcsContainsAsciiCI(el_inline, "var(") || gcsContainsAsciiCI(el_inline, "font") ||
        gcsContainsAsciiCI(el_inline, "line-height") || std.mem.indexOf(u8, el_inline, "--") != null) {
        return null;
    }

    let anc = JS_GetPropertyStr(ctx, element, "parentElement");
    while (gcsIsObj(anc) && gcsGetNodeType(ctx, anc) == 1) {
        const a_style = gcsGetAttrStr(ctx, alloc, anc, "style");
        if (gcsContainsAsciiCI(a_style, "font") || gcsContainsAsciiCI(a_style, "line-height") || std.mem.indexOf(u8, a_style, "--") != null) {
            JS_FreeValue(ctx, anc);
            return null;
        }
        const next_anc = JS_GetPropertyStr(ctx, anc, "parentElement");
        JS_FreeValue(ctx, anc);
        anc = next_anc;
    }
    JS_FreeValue(ctx, anc);

    let sv: []const u8 = "";
    const el_style = JS_GetPropertyStr(ctx, element, "style");
    defer JS_FreeValue(ctx, el_style);
    if (gcsIsObj(el_style)) {
        const gpv = JS_GetPropertyStr(ctx, el_style, "getPropertyValue");
        defer JS_FreeValue(ctx, gpv);
        if (JS_IsFunction(ctx, gpv)) {
            const j_so = jsNewString(ctx, "shape-outside");
            defer JS_FreeValue(ctx, j_so);
            let g_args: [1]JSValue = [j_so];
            const sv_val = JS_Call(ctx, gpv, el_style, 1, unsafe { @ptrCast(&g_args[0]) });
            if (!jsIsException(sv_val)) {
                if (!gcsIsNullOrUndef(sv_val)) {
                    sv = gcsTrim(gcsToStr(ctx, alloc, sv_val));
                }
                JS_FreeValue(ctx, sv_val);
            } else gcsClearEx(ctx);
        }
    }

    if (sv.len == 0 || std.mem.eql(u8, sv, "none") || std.mem.eql(u8, sv, "initial") ||
        std.mem.eql(u8, sv, "unset") || std.mem.eql(u8, sv, "revert") || std.mem.eql(u8, sv, "revert-layer")) {
        return if (std.mem.eql(u8, sv, "inherit")) null else "none";
    }

    const is_shape_fn = gcsStartsWithCI(sv, "inset(") || gcsStartsWithCI(sv, "circle(") ||
        gcsStartsWithCI(sv, "ellipse(") || gcsStartsWithCI(sv, "polygon(") ||
        gcsStartsWithCI(sv, "shape(") || gcsStartsWithCI(sv, "rect(") ||
        gcsStartsWithCI(sv, "xywh(") || gcsStartsWithCI(sv, "path(");
    if (!is_shape_fn) return null;
    if (gcsContainsAsciiCI(sv, "sign(") || gcsContainsAsciiCI(sv, "sibling-index(") || gcsContainsAsciiCI(sv, "sibling-count(")) {
        return null;
    }

    const tty_w = gcsGetNumProp(ctx, global_obj, "__capsurf_tty_cell_w");
    const ch_unit_fast: f64 = if (tty_w > 0.0) tty_w else 8.0;
    let lin_args: [3]JSValue = [jsFloat(16.0), jsFloat(ch_unit_fast), jsFloat(8.0)];
    const eval_lin_fast = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_makeEvalLinLenPctTok", "makeEvalLinLenPctTok", 3, unsafe { @ptrCast(&lin_args[0]) });
    defer JS_FreeValue(ctx, eval_lin_fast);

    const j_sv = jsNewString(ctx, sv);
    defer JS_FreeValue(ctx, j_sv);
    let bs_args: [6]JSValue = [j_sv, element, jsFloat(16.0), jsFloat(ch_unit_fast), jsFloat(8.0), eval_lin_fast];
    const ev = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_evalBasicShapeComputedWithCtx", "evalBasicShapeComputedWithCtx", 6, unsafe { @ptrCast(&bs_args[0]) });
    defer JS_FreeValue(ctx, ev);
    if (!gcsIsObj(ev)) return null;
    const res_s = gcsGetStrProp(ctx, alloc, ev, "res");
    const tail_s = gcsTrim(gcsGetStrProp(ctx, alloc, ev, "tail"));
    if (tail_s.len > 0 && !gcsEqlCI(tail_s, "margin-box")) {
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ res_s, tail_s }) catch "";
    }
    return std.fmt.allocPrint(alloc, "{s}", .{ res_s }) catch "";
}

fn gcsCheckAnimState(ctx: *JSContext, global_obj: JSValue, el: JSValue, pseudo: []const u8, use_pseudo: bool): bool {
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_hasCssAnimState");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return false;
    if (use_pseudo) {
        const jp = jsNewString(ctx, pseudo);
        defer JS_FreeValue(ctx, jp);
        let args: [2]JSValue = [el, jp];
        const r = JS_Call(ctx, f, global_obj, 2, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(r)) { gcsClearEx(ctx); return false; }
        defer JS_FreeValue(ctx, r);
        return JS_ToBool(ctx, r) != 0;
    }
    let args: [1]JSValue = [el];
    const r = JS_Call(ctx, f, global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) { gcsClearEx(ctx); return false; }
    defer JS_FreeValue(ctx, r);
    return JS_ToBool(ctx, r) != 0;
}

fn gcsCallCanonicalizeDisplay(ctx_raw: *JSContext!, alloc: std.mem.Allocator, global_obj: JSValue, disp: []const u8): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (disp.len == 0) return "";
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_canonicalizeDisplay");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return disp;
    const jd = jsNewString(ctx, disp);
    defer JS_FreeValue(ctx, jd);
    let args: [1]JSValue = [jd];
    const r = JS_Call(ctx, f, global_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
        return disp;
    }
    defer JS_FreeValue(ctx, r);
    if (gcsIsNullOrUndef(r)) return disp;
    const s = gcsToStr(ctx, alloc, r);
    return if (s.len > 0) s else disp;
}

fn gcsBlockifyNativeDisplay(res: []const u8): ([]const u8)? {
    if (std.mem.eql(u8, res, "inline") || std.mem.eql(u8, res, "inline-block") || std.mem.eql(u8, res, "run-in") ||
        std.mem.eql(u8, res, "table-row-group") || std.mem.eql(u8, res, "table-header-group") ||
        std.mem.eql(u8, res, "table-footer-group") || std.mem.eql(u8, res, "table-row") ||
        std.mem.eql(u8, res, "table-column-group") || std.mem.eql(u8, res, "table-column") ||
        std.mem.eql(u8, res, "table-cell") || std.mem.eql(u8, res, "table-caption") ||
        std.mem.eql(u8, res, "ruby") || std.mem.eql(u8, res, "ruby-base") ||
        std.mem.eql(u8, res, "ruby-text") || std.mem.eql(u8, res, "ruby-base-container") ||
        std.mem.eql(u8, res, "ruby-text-container")) return "block";
    if (std.mem.eql(u8, res, "inline-flex")) return "flex";
    if (std.mem.eql(u8, res, "inline-grid")) return "grid";
    if (std.mem.eql(u8, res, "inline-grid-lanes") || std.mem.eql(u8, res, "inline grid-lanes")) return "grid-lanes";
    if (std.mem.eql(u8, res, "inline-table")) return "table";
    if (std.mem.eql(u8, res, "inline list-item")) return "list-item";
    if (std.mem.eql(u8, res, "inline flow-root list-item")) return "flow-root list-item";
    return null;
}

fn gcsGetNativePropStr(ctx_raw: *JSContext!, alloc: std.mem.Allocator, get_prop_fn: JSValue, global_obj: JSValue, nid: i32, prop: []const u8): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const jp = jsNewString(ctx, prop);
    defer JS_FreeValue(ctx, jp);
    let args: [2]JSValue = [jsInt(nid), jp];
    const r = JS_Call(ctx, get_prop_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, r);
    return gcsToStrOpt(ctx, alloc, r);
}

fn gcsHasDashedFuncCall(s: []const u8): bool {
    let i: usize = 0;
    while (i + 3 < s.len) : (i += 1) {
        if (s[i] == '-' && s[i + 1] == '-') {
            if (i == 0 || !(std.ascii.isAlphanumeric(s[i - 1]) || s[i - 1] == '-' || s[i - 1] == '_')) {
                let k = i + 2;
                while (k < s.len && (std.ascii.isAlphanumeric(s[k]) || s[k] == '-' || s[k] == '_')) : (k += 1) {}
                if (k > i + 2 && k < s.len && s[k] == '(') return true;
            }
        }
    }
    return false;
}

fn gcsTryNativeComputedProp(
    ctx_raw: *JSContext!,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    normalized_pseudo: []const u8,
    live_doc: JSValue,
    prop_name: []const u8,
): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (normalized_pseudo.len > 0) return null;
    if (!gcsIsObj(element) || !gcsIsConnected(ctx, element)) return null;
    const tty_ua_css = gcsGetStrProp(ctx, alloc, global_obj, "__capsurf_tty_ua_css_text");
    if (tty_ua_css.len > 0) return null;
    const g_doc = JS_GetPropertyStr(ctx, global_obj, "document");
    defer JS_FreeValue(ctx, g_doc);
    if (gcsIsObj(live_doc) && gcsIsObj(g_doc)) {
        if (live_doc.u.uint64 != g_doc.u.uint64) return null;
    }

    // Native computed prop lookup only sees document-tree styles; fall back to
    // rawmap for Shadow DOM elements, shadow hosts (:host), and slotted elements (::slotted).
    const grn_fn = JS_GetPropertyStr(ctx, element, "getRootNode");
    defer JS_FreeValue(ctx, grn_fn);
    if (JS_IsFunction(ctx, grn_fn)) {
        let empty_grn: [1]JSValue = [jsUndefined()];
        const rn = JS_Call(ctx, grn_fn, element, 0, unsafe { @ptrCast(&empty_grn[0]) });
        if (jsIsException(rn)) {
            gcsClearEx(ctx);
        } else {
            defer JS_FreeValue(ctx, rn);
            if (gcsIsObj(rn) && gcsGetNodeType(ctx, rn) == 11) {
                const sr_host = JS_GetPropertyStr(ctx, rn, "host");
                const has_sr_host = gcsIsObj(sr_host);
                JS_FreeValue(ctx, sr_host);
                if (has_sr_host) return null;
            }
        }
    }

    const own_shadow = JS_GetPropertyStr(ctx, element, "_shadowRoot");
    const has_own_shadow = gcsIsObj(own_shadow);
    JS_FreeValue(ctx, own_shadow);
    if (has_own_shadow) return null;

    const assigned_slot = JS_GetPropertyStr(ctx, element, "assignedSlot");
    const has_assigned_slot = gcsIsObj(assigned_slot);
    JS_FreeValue(ctx, assigned_slot);
    if (has_assigned_slot) return null;
    if (prop_name.len == 0 || std.mem.startsWith(u8, prop_name, "--")) return null;
    const nid = gcsGetNid(ctx, element);
    if (nid <= 0) return null;

    const get_prop_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_get_computed_prop");
    defer JS_FreeValue(ctx, get_prop_fn);
    if (!JS_IsFunction(ctx, get_prop_fn)) return null;

    if (std.mem.eql(u8, prop_name, "math-depth") || std.mem.eql(u8, prop_name, "math-style")) return null;
    if (std.mem.eql(u8, prop_name, "width") || std.mem.eql(u8, prop_name, "height")) {
        let anc = JS_GetPropertyStr(ctx, element, "parentElement");
        if (gcsIsNullOrUndef(anc)) {
            JS_FreeValue(ctx, anc);
            anc = JS_GetPropertyStr(ctx, element, "parentNode");
        }
        while (gcsIsObj(anc) && gcsGetNodeType(ctx, anc) == 1) {
            const anc_style = JS_GetPropertyStr(ctx, anc, "style");
            if (gcsIsObj(anc_style)) {
                const gpv = JS_GetPropertyStr(ctx, anc_style, "getPropertyValue");
                if (JS_IsFunction(ctx, gpv)) {
                    const jc = jsNewString(ctx, "content");
                    let ga: [1]JSValue = [jc];
                    const cv = JS_Call(ctx, gpv, anc_style, 1, unsafe { @ptrCast(&ga[0]) });
                    JS_FreeValue(ctx, jc);
                    if (!jsIsException(cv)) {
                        const cs = gcsToLowerAlloc(alloc, gcsTrim(gcsToStr(ctx, alloc, cv)));
                        JS_FreeValue(ctx, cv);
                        if (gcsStartsWithCI(cs, "url(") || gcsStartsWithCI(cs, "linear-gradient(") ||
                            gcsStartsWithCI(cs, "radial-gradient(") || gcsStartsWithCI(cs, "conic-gradient(") ||
                            gcsStartsWithCI(cs, "repeating-linear-gradient(") || gcsStartsWithCI(cs, "repeating-radial-gradient(") ||
                            gcsStartsWithCI(cs, "repeating-conic-gradient(") || gcsStartsWithCI(cs, "image-set(")) {
                            JS_FreeValue(ctx, gpv);
                            JS_FreeValue(ctx, anc_style);
                            JS_FreeValue(ctx, anc);
                            return "auto";
                        }
                    } else gcsClearEx(ctx);
                }
                JS_FreeValue(ctx, gpv);
            }
            JS_FreeValue(ctx, anc_style);
            let next_anc = JS_GetPropertyStr(ctx, anc, "parentElement");
            if (gcsIsNullOrUndef(next_anc)) {
                JS_FreeValue(ctx, next_anc);
                next_anc = JS_GetPropertyStr(ctx, anc, "parentNode");
            }
            JS_FreeValue(ctx, anc);
            anc = next_anc;
        }
        JS_FreeValue(ctx, anc);
    }

    const cap_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_capturingBeforeChange");
    defer JS_FreeValue(ctx, cap_val);
    if (JS_ToBool(ctx, cap_val) != 0) return null;

    const has_any_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_hasAnyCssAnimState");
    defer JS_FreeValue(ctx, has_any_fn);
    if (JS_IsFunction(ctx, has_any_fn)) {
        let ha: [1]JSValue = [element];
        const r = JS_Call(ctx, has_any_fn, global_obj, 1, unsafe { @ptrCast(&ha[0]) });
        if (!jsIsException(r)) {
            const b = JS_ToBool(ctx, r) != 0;
            JS_FreeValue(ctx, r);
            if (b) return null;
        } else gcsClearEx(ctx);
    }
    if (gcsCheckAnimState(ctx, global_obj, element, "", false)) return null;
    if (gcsIsObj(live_doc)) {
        const doc_el = JS_GetPropertyStr(ctx, live_doc, "documentElement");
        defer JS_FreeValue(ctx, doc_el);
        if (gcsIsObj(doc_el) && gcsCheckAnimState(ctx, global_obj, doc_el, "", false)) return null;
    }

    const anim_style_attr = gcsGetAttrStr(ctx, alloc, element, "style");
    if (anim_style_attr.len > 0) {
        if (gcsContainsAsciiCI(anim_style_attr, "animation") || gcsContainsAsciiCI(anim_style_attr, "transition") ||
            gcsContainsAsciiCI(anim_style_attr, "var(") || gcsContainsAsciiCI(anim_style_attr, "env(") ||
            gcsContainsAsciiCI(anim_style_attr, "attr(") || gcsContainsAsciiCI(anim_style_attr, "calc-mix(") ||
            gcsContainsAsciiCI(anim_style_attr, "if(") ||
            gcsContainsAsciiCI(anim_style_attr, "sibling-index(") || gcsContainsAsciiCI(anim_style_attr, "sibling-count(") ||
            gcsContainsAsciiCI(anim_style_attr, "anchor(") || gcsContainsAsciiCI(anim_style_attr, "anchor-size(") ||
            gcsHasWordCI(anim_style_attr, "inherit") || gcsHasWordCI(anim_style_attr, "unset") ||
            gcsContainsAsciiCI(anim_style_attr, "revert") ||
            gcsContainsAsciiCI(anim_style_attr, "calc-size(") ||
            ((std.mem.eql(u8, prop_name, "height") || std.mem.eql(u8, prop_name, "width")) &&
             (gcsHasWordCI(anim_style_attr, "auto") || gcsContainsAsciiCI(anim_style_attr, "-content") || gcsContainsAsciiCI(anim_style_attr, "stretch")))) {
            return null;
        }
    }

    const at_props = JS_GetPropertyStr(ctx, global_obj, "__capsurf_atProperties");
    const has_at_props = gcsIsObj(at_props) && gcsMapSize(ctx, at_props) > 0;
    JS_FreeValue(ctx, at_props);
    if (has_at_props) return null;

    const reg_props = JS_GetPropertyStr(ctx, global_obj, "__capsurf_registeredProperties");
    const has_reg_props = gcsIsObj(reg_props) && gcsMapSize(ctx, reg_props) > 0;
    JS_FreeValue(ctx, reg_props);
    if (has_reg_props) return null;

    let has_important_color = false;
    let has_ld_or_cc = false;
    if (gcsIsObj(live_doc)) {
        const adopted = JS_GetPropertyStr(ctx, live_doc, "adoptedStyleSheets");
        defer JS_FreeValue(ctx, adopted);
        if (gcsGetArrayLen(ctx, adopted) > 0) return null;

        const det = JS_GetPropertyStr(ctx, live_doc, "_hasDetachedStyleOrLink");
        defer JS_FreeValue(ctx, det);
        if (JS_ToBool(ctx, det) != 0) return null;

        const inline_only = gcsGetNumProp(ctx, global_obj, "__capsurf_inlineStyleEpoch");
        const ce = gcsGetNumProp(ctx, global_obj, "__capsurf_cssom_epoch") - inline_only;
        const de = gcsGetNumProp(ctx, global_obj, "__capsurf_domMutationEpoch") - inline_only;

        let cache = JS_GetPropertyStr(ctx, live_doc, "_layerCheckCache");
        let need_rebuild = !gcsIsObj(cache);
        if (!need_rebuild) {
            const c_ce = gcsGetNumProp(ctx, cache, "ce");
            const c_de = gcsGetNumProp(ctx, cache, "de");
            if (c_ce != ce || c_de != de) need_rebuild = true;
        }
        if (need_rebuild) {
            JS_FreeValue(ctx, cache);
            let has_layer = false;
            let has_anim_css = false;
            let has_data_link = false;
            let has_imp_col = false;
            let has_cssom_sheet = false;
            let has_ld_or_cc_scan = false;
            let sn_args: [1]JSValue = [element];
            const sns = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_getStyleNodesForElement", "getStyleNodesForElement", 1, unsafe { @ptrCast(&sn_args[0]) });
            defer JS_FreeValue(ctx, sns);
            const sn_len = gcsGetArrayLen(ctx, sns);
            let si: usize = 0;
            while (si < sn_len) : (si += 1) {
                const sn = JS_GetPropertyUint32(ctx, sns, u32(si));
                defer JS_FreeValue(ctx, sn);
                let s_tag = gcsGetStrProp(ctx, alloc, sn, "tagName");
                if (s_tag.len == 0) s_tag = gcsGetStrProp(ctx, alloc, sn, "localName");
                if (gcsEqlCI(s_tag, "link")) {
                    const href_val = gcsTrim(gcsGetAttrStr(ctx, alloc, sn, "href"));
                    if (gcsStartsWithCI(href_val, "data:") || gcsStartsWithCI(href_val, "blob:")) {
                        has_data_link = true;
                    }
                }
                let txt: []const u8 = "";
                const sheet = JS_GetPropertyStr(ctx, sn, "_sheet");
                defer JS_FreeValue(ctx, sheet);
                if (gcsIsObj(sheet)) {
                    const hcm = JS_GetPropertyStr(ctx, sheet, "_hasCssomMutation");
                    const is_mut = JS_ToBool(ctx, hcm) != 0;
                    JS_FreeValue(ctx, hcm);
                    if (is_mut) has_cssom_sheet = true;
                    const ct = JS_GetPropertyStr(ctx, sheet, "_cascadeCssText");
                    defer JS_FreeValue(ctx, ct);
                    if (t_opt := gcsToStrOpt(ctx, alloc, ct)) {
                        if (is_mut || t_opt.len > 0) {
                            if (t_opt.len > 0) has_cssom_sheet = true;
                            txt = t_opt;
                        } else {
                            txt = gcsGetStrProp(ctx, alloc, sn, "textContent");
                        }
                    } else {
                        txt = gcsGetStrProp(ctx, alloc, sn, "textContent");
                    }
                } else {
                    txt = gcsGetStrProp(ctx, alloc, sn, "textContent");
                }
                if (!has_layer && std.mem.indexOf(u8, txt, "@layer") != null) has_layer = true;
                if (!has_anim_css && (std.mem.indexOf(u8, txt, "animation") != null ||
                    std.mem.indexOf(u8, txt, "transition") != null ||
                    gcsContainsAsciiCI(txt, "env(") ||
                    gcsContainsFuncAsciiCI(txt, "attr(") ||
                    gcsContainsFuncAsciiCI(txt, "if(") ||
                    gcsContainsAsciiCI(txt, "sibling-index(") ||
                    gcsContainsAsciiCI(txt, "sibling-count(") ||
                    gcsContainsAsciiCI(txt, "anchor(") ||
                    gcsContainsAsciiCI(txt, "anchor-size(") ||
                    (std.mem.indexOf(u8, txt, "@container") != null && gcsContainsFuncAsciiCI(txt, "style(")) ||
                    gcsContainsAsciiCI(txt, "@property") ||
                    gcsContainsAsciiCI(txt, "revert") ||
                    gcsContainsAsciiCI(txt, ":visited") ||
                    gcsContainsAsciiCI(txt, ":link") ||
                    gcsContainsAsciiCI(txt, ":state("))) {
                    has_anim_css = true;
                }
                if (!has_imp_col && std.mem.indexOf(u8, txt, "!important") != null && std.mem.indexOf(u8, txt, "color") != null) {
                    has_imp_col = true;
                }
                if (!has_ld_or_cc_scan && (gcsContainsAsciiCI(txt, "light-dark(") || gcsContainsAsciiCI(txt, "currentcolor"))) {
                    has_ld_or_cc_scan = true;
                }
                if (has_layer && has_anim_css && has_data_link && has_imp_col && has_ld_or_cc_scan) break;
            }
            cache = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, cache, "ce", jsFloat(ce));
            * = JS_SetPropertyStr(ctx, cache, "de", jsFloat(de));
            * = JS_SetPropertyStr(ctx, cache, "hasLayer", jsBool(has_layer));
            * = JS_SetPropertyStr(ctx, cache, "hasAnimOrTransCss", jsBool(has_anim_css));
            * = JS_SetPropertyStr(ctx, cache, "hasDataLink", jsBool(has_data_link));
            * = JS_SetPropertyStr(ctx, cache, "hasImportantColor", jsBool(has_imp_col));
            * = JS_SetPropertyStr(ctx, cache, "hasCssomSheet", jsBool(has_cssom_sheet));
            * = JS_SetPropertyStr(ctx, cache, "hasLdOrCc", jsBool(has_ld_or_cc_scan));
            * = JS_SetPropertyStr(ctx, live_doc, "_layerCheckCache", JS_DupValue(ctx, cache));
        }
        defer JS_FreeValue(ctx, cache);
        const hl = JS_GetPropertyStr(ctx, cache, "hasLayer");
        const ha = JS_GetPropertyStr(ctx, cache, "hasAnimOrTransCss");
        const hd = JS_GetPropertyStr(ctx, cache, "hasDataLink");
        const hi = JS_GetPropertyStr(ctx, cache, "hasImportantColor");
        const hc = JS_GetPropertyStr(ctx, cache, "hasCssomSheet");
        const hld = JS_GetPropertyStr(ctx, cache, "hasLdOrCc");
        const blocked = (JS_ToBool(ctx, hl) != 0) || (JS_ToBool(ctx, ha) != 0) || (JS_ToBool(ctx, hd) != 0) || (JS_ToBool(ctx, hc) != 0);
        has_important_color = JS_ToBool(ctx, hi) != 0;
        has_ld_or_cc = JS_ToBool(ctx, hld) != 0;
        JS_FreeValue(ctx, hl);
        JS_FreeValue(ctx, ha);
        JS_FreeValue(ctx, hd);
        JS_FreeValue(ctx, hi);
        JS_FreeValue(ctx, hc);
        JS_FreeValue(ctx, hld);
        if (blocked) return null;
    }

    const kebab_prop = gcsToKebabAlloc(alloc, prop_name);

    if (std.mem.eql(u8, kebab_prop, "color") && anim_style_attr.len > 0 && !has_important_color) {
        const norm_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_normalizeCssColor");
        defer JS_FreeValue(ctx, norm_fn);
        if (JS_IsFunction(ctx, norm_fn)) {
            let last_inline_color: []const u8 = "";
            let pos: usize = 0;
            while (pos <= anim_style_attr.len) {
                const semi = std.mem.indexOfScalarPos(u8, anim_style_attr, pos, ';') ?? anim_style_attr.len;
                const decl = gcsTrim(anim_style_attr[pos..semi]);
                if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                    const k = gcsTrim(decl[0..colon]);
                    if (gcsEqlCI(k, "color")) {
                        last_inline_color = gcsTrim(decl[colon + 1..]);
                    }
                }
                if (semi == anim_style_attr.len) break;
                pos = semi + 1;
            }
            if (last_inline_color.len > 0) {
                let clean_col = last_inline_color;
                if (gcsContainsAsciiCI(clean_col, "!")) {
                    if (bang := std.mem.lastIndexOfScalar(u8, clean_col, '!')) {
                        const after_bang = gcsTrim(clean_col[bang + 1..]);
                        if (gcsEqlCI(after_bang, "important")) {
                            clean_col = gcsTrim(clean_col[0..bang]);
                        }
                    }
                }
                const low_col = gcsToLowerAlloc(alloc, clean_col);
                if (clean_col.len > 0 &&
                    !std.mem.eql(u8, low_col, "inherit") && !std.mem.eql(u8, low_col, "initial") &&
                    !std.mem.eql(u8, low_col, "unset") && !std.mem.eql(u8, low_col, "revert") &&
                    !std.mem.eql(u8, low_col, "revert-layer") && !std.mem.eql(u8, low_col, "currentcolor") &&
                    std.mem.indexOf(u8, low_col, "var(") == null && std.mem.indexOf(u8, low_col, "env(") == null &&
                    std.mem.indexOf(u8, low_col, "currentcolor") == null && std.mem.indexOf(u8, low_col, "from ") == null &&
                    std.mem.indexOf(u8, low_col, "color-mix(") == null && std.mem.indexOf(u8, low_col, "contrast-color(") == null &&
                    std.mem.indexOf(u8, low_col, "light-dark(") == null && std.mem.indexOf(u8, low_col, "none") == null &&
                    std.mem.indexOf(u8, low_col, "sign(") == null &&
                    std.mem.indexOf(u8, low_col, "clamp(") == null && std.mem.indexOf(u8, low_col, "min(") == null &&
                    std.mem.indexOf(u8, low_col, "max(") == null && std.mem.indexOf(u8, low_col, "calc(") == null) {
                    const jc = jsNewString(ctx, clean_col);
                    defer JS_FreeValue(ctx, jc);
                    let na: [1]JSValue = [jc];
                    const nr = JS_Call(ctx, norm_fn, global_obj, 1, unsafe { @ptrCast(&na[0]) });
                    if (!jsIsException(nr)) {
                        defer JS_FreeValue(ctx, nr);
                        if (nc := gcsToStrOpt(ctx, alloc, nr)) {
                            if (gcsStartsWithCI(nc, "rgb(") || gcsStartsWithCI(nc, "rgba(") ||
                                gcsStartsWithCI(nc, "color(") || gcsStartsWithCI(nc, "lab(") ||
                                gcsStartsWithCI(nc, "lch(") || gcsStartsWithCI(nc, "oklab(") ||
                                gcsStartsWithCI(nc, "oklch(")) {
                                return nc;
                            }
                        }
                    } else gcsClearEx(ctx);
                }
            }
        }
    }

    if (std.mem.eql(u8, kebab_prop, "flex-grow") || std.mem.eql(u8, kebab_prop, "flex-shrink") ||
        std.mem.eql(u8, kebab_prop, "grid-template-columns") || std.mem.eql(u8, kebab_prop, "grid-template-rows") ||
        std.mem.eql(u8, kebab_prop, "background-image") || std.mem.eql(u8, kebab_prop, "cursor") ||
        std.mem.eql(u8, kebab_prop, "text-combine-upright") ||
        std.mem.eql(u8, kebab_prop, "white-space") || std.mem.eql(u8, kebab_prop, "white-space-collapse") ||
        std.mem.eql(u8, kebab_prop, "text-wrap-mode") || std.mem.eql(u8, kebab_prop, "text-wrap-style") || std.mem.eql(u8, kebab_prop, "text-wrap") ||
        std.mem.eql(u8, kebab_prop, "outline") || std.mem.eql(u8, kebab_prop, "outline-width") ||
        std.mem.eql(u8, kebab_prop, "outline-style") || std.mem.eql(u8, kebab_prop, "outline-color") ||
        std.mem.eql(u8, kebab_prop, "interactivity") ||
        std.mem.eql(u8, kebab_prop, "overflow-x") || std.mem.eql(u8, kebab_prop, "overflow-y") ||
        std.mem.eql(u8, kebab_prop, "border-block-color") || std.mem.eql(u8, kebab_prop, "border-inline-color") ||
        std.mem.eql(u8, kebab_prop, "border-color") ||
        std.mem.eql(u8, kebab_prop, "border-top-color") || std.mem.eql(u8, kebab_prop, "border-right-color") ||
        std.mem.eql(u8, kebab_prop, "border-bottom-color") || std.mem.eql(u8, kebab_prop, "border-left-color") ||
        std.mem.eql(u8, kebab_prop, "container-name") || std.mem.eql(u8, kebab_prop, "container-type") ||
        std.mem.eql(u8, kebab_prop, "line-height") || std.mem.eql(u8, kebab_prop, "visibility") ||
        std.mem.eql(u8, kebab_prop, "letter-spacing") || std.mem.eql(u8, kebab_prop, "word-spacing") ||
        std.mem.eql(u8, kebab_prop, "opacity")) {
        return null;
    }

    if (gcsIsObj(live_doc) &&
        (std.mem.eql(u8, kebab_prop, "background-color") || std.mem.eql(u8, kebab_prop, "color") || std.mem.eql(u8, kebab_prop, "background-position"))) {
        const cm_v = JS_GetPropertyStr(ctx, live_doc, "compatMode");
        defer JS_FreeValue(ctx, cm_v);
        const cm_s = gcsToStr(ctx, alloc, cm_v);
        if (std.mem.eql(u8, cm_s, "BackCompat")) return null;
    }

    if (std.mem.eql(u8, kebab_prop, "rotate") && anim_style_attr.len > 0 &&
        (gcsContainsAsciiCI(anim_style_attr, "sibling-") || gcsContainsAsciiCI(anim_style_attr, "sin(") ||
         gcsContainsAsciiCI(anim_style_attr, "cos(") || gcsContainsAsciiCI(anim_style_attr, "tan(") ||
         gcsContainsAsciiCI(anim_style_attr, "atan"))) {
        return null;
    }

    if (std.mem.eql(u8, kebab_prop, "color") || std.mem.endsWith(u8, kebab_prop, "-color") ||
        std.mem.eql(u8, kebab_prop, "fill") || std.mem.eql(u8, kebab_prop, "stroke")) {
        if (has_ld_or_cc && (std.mem.eql(u8, kebab_prop, "color") || gcsContainsAsciiCI(anim_style_attr, "light-dark("))) {
            return null;
        }
        if (anim_style_attr.len > 0) {
            if (gcsContainsAsciiCI(anim_style_attr, "color-mix") || gcsContainsAsciiCI(anim_style_attr, "contrast-color") ||
                gcsContainsAsciiCI(anim_style_attr, "color(") || gcsContainsAsciiCI(anim_style_attr, "from ") ||
                gcsHasWordCI(anim_style_attr, "none") || gcsContainsAsciiCI(anim_style_attr, "sign(") ||
                gcsContainsAsciiCI(anim_style_attr, "clamp(") || gcsContainsAsciiCI(anim_style_attr, "min(") ||
                gcsContainsAsciiCI(anim_style_attr, "max(") || gcsContainsAsciiCI(anim_style_attr, "calc(") ||
                gcsContainsAsciiCI(anim_style_attr, "var(") ||
                gcsContainsAsciiCI(anim_style_attr, "currentcolor") || gcsContainsAsciiCI(anim_style_attr, "light-dark(")) {
                return null;
            }
        }
    }

    const res = gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, nid, prop_name) ?? return null;
    if (gcsContainsAsciiCI(res, "currentcolor") || gcsContainsAsciiCI(res, "light-dark(")) {
        return null;
    }
    if (gcsContainsAsciiCI(res, "var(") || gcsContainsAsciiCI(res, "env(") ||
        gcsContainsAsciiCI(res, "attr(") || gcsContainsAsciiCI(res, "calc-mix(") ||
        gcsContainsAsciiCI(res, "calc(") || gcsContainsAsciiCI(res, "min(") ||
        gcsContainsAsciiCI(res, "max(") || gcsContainsAsciiCI(res, "clamp(") ||
        gcsContainsAsciiCI(res, "round(") || gcsContainsAsciiCI(res, "mod(") ||
        gcsContainsAsciiCI(res, "rem(") || gcsContainsAsciiCI(res, "abs(") ||
        gcsContainsAsciiCI(res, "sign(") || gcsContainsAsciiCI(res, "sibling-") ||
        gcsContainsAsciiCI(res, "calc-size(") ||
        gcsContainsAsciiCI(res, "anchor(") || gcsContainsAsciiCI(res, "anchor-size(") ||
        gcsContainsAsciiCI(res, "if(") || gcsContainsAsciiCI(res, "ident(") ||
        gcsContainsAsciiCI(res, "inherit(") || gcsContainsAsciiCI(res, "random-item(") || gcsContainsAsciiCI(res, "random(") ||
        gcsHasDashedFuncCall(res)) {
        return null;
    }
    if (gcsIsSvgPresentationDefaultOverride(ctx, alloc, element, normalized_pseudo, kebab_prop, res)) {
        return null;
    }
    if (gcsIsSvgElement(ctx, alloc, element) &&
        ((std.mem.eql(u8, kebab_prop, "stroke-width") && std.mem.eql(u8, res, "1px")) ||
         (std.mem.eql(u8, kebab_prop, "clip") && std.mem.eql(u8, res, "auto")))) {
        return null;
    }
    if (std.mem.eql(u8, kebab_prop, "perspective-origin") && std.mem.indexOfScalar(u8, res, '%') != null) return null;
    if ((std.mem.eql(u8, kebab_prop, "float") || std.mem.eql(u8, kebab_prop, "clear")) &&
        (std.mem.eql(u8, res, "left") || std.mem.eql(u8, res, "right"))) {
        return null;
    }
    if (std.mem.endsWith(u8, kebab_prop, "-radius") && std.mem.indexOf(u8, res, "calc(") != null) return null;
    if ((std.mem.eql(u8, kebab_prop, "min-width") || std.mem.eql(u8, kebab_prop, "min-height") ||
         std.mem.eql(u8, kebab_prop, "min-block-size") || std.mem.eql(u8, kebab_prop, "min-inline-size") ||
         std.mem.eql(u8, kebab_prop, "z-index")) &&
        std.mem.eql(u8, res, "auto")) {
        unsafe { alloc.free(res); }
        return null;
    }
    if (std.mem.eql(u8, kebab_prop, "rotate") && std.mem.eql(u8, res, "none")) {
        unsafe { alloc.free(res); }
        return null;
    }

    if (std.mem.eql(u8, kebab_prop, "background-color") && std.mem.eql(u8, res, "rgba(0, 0, 0, 0)")) {
        const p_el = JS_GetPropertyStr(ctx, element, "parentElement");
        defer JS_FreeValue(ctx, p_el);
        const p_nid = gcsGetNid(ctx, p_el);
        let p_is_contents = false;
        if (p_nid > 0) {
            if (pd := gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, p_nid, "display")) {
                p_is_contents = std.mem.eql(u8, pd, "contents");
            }
        }
        if (p_is_contents || std.mem.indexOf(u8, anim_style_attr, "inherit") != null) return null;
    }

    if (std.mem.eql(u8, kebab_prop, "padding-left")) {
        const tag_pl = gcsGetStrProp(ctx, alloc, element, "tagName");
        if (gcsEqlCI(tag_pl, "permission") || gcsEqlCI(tag_pl, "usermedia") || gcsEqlCI(tag_pl, "geolocation") || gcsEqlCI(tag_pl, "install")) {
            unsafe { alloc.free(res); }
            return null;
        }
    }

    const is_box_geom = std.mem.eql(u8, kebab_prop, "width") || std.mem.eql(u8, kebab_prop, "height") ||
        std.mem.eql(u8, kebab_prop, "min-width") || std.mem.eql(u8, kebab_prop, "max-width") ||
        std.mem.eql(u8, kebab_prop, "min-height") || std.mem.eql(u8, kebab_prop, "max-height") ||
        std.mem.eql(u8, kebab_prop, "block-size") || std.mem.eql(u8, kebab_prop, "inline-size") ||
        std.mem.eql(u8, kebab_prop, "min-block-size") || std.mem.eql(u8, kebab_prop, "max-block-size") ||
        std.mem.eql(u8, kebab_prop, "min-inline-size") || std.mem.eql(u8, kebab_prop, "max-inline-size") ||
        std.mem.eql(u8, kebab_prop, "top") || std.mem.eql(u8, kebab_prop, "right") ||
        std.mem.eql(u8, kebab_prop, "bottom") || std.mem.eql(u8, kebab_prop, "left") ||
        std.mem.eql(u8, kebab_prop, "padding-top") || std.mem.eql(u8, kebab_prop, "padding-right") ||
        std.mem.eql(u8, kebab_prop, "padding-bottom") || std.mem.eql(u8, kebab_prop, "padding-left") ||
        std.mem.eql(u8, kebab_prop, "margin-top") || std.mem.eql(u8, kebab_prop, "margin-right") ||
        std.mem.eql(u8, kebab_prop, "margin-bottom") || std.mem.eql(u8, kebab_prop, "margin-left") ||
        std.mem.startsWith(u8, kebab_prop, "padding-block-") || std.mem.startsWith(u8, kebab_prop, "padding-inline-") ||
        std.mem.startsWith(u8, kebab_prop, "margin-block-") || std.mem.startsWith(u8, kebab_prop, "margin-inline-") ||
        std.mem.startsWith(u8, kebab_prop, "inset-block-") || std.mem.startsWith(u8, kebab_prop, "inset-inline-");

    if (is_box_geom) {
        {
            const ahem_tbl = JS_GetPropertyStr(ctx, global_obj, "__capsurf_loaded_ahem_families");
            const has_ahem_tbl = gcsIsObj(ahem_tbl);
            JS_FreeValue(ctx, ahem_tbl);
            if (has_ahem_tbl) return null;
        }
        if (anim_style_attr.len > 0) {
            if (gcsContainsAsciiCI(anim_style_attr, "calc(") || gcsContainsAsciiCI(anim_style_attr, "calc-mix(") || gcsContainsAsciiCI(anim_style_attr, "min(") ||
                gcsContainsAsciiCI(anim_style_attr, "max(") || gcsContainsAsciiCI(anim_style_attr, "clamp(") ||
                gcsContainsAsciiCI(anim_style_attr, "round(") || gcsContainsAsciiCI(anim_style_attr, "mod(") ||
                gcsContainsAsciiCI(anim_style_attr, "rem(") || gcsContainsAsciiCI(anim_style_attr, "abs(") ||
                gcsContainsAsciiCI(anim_style_attr, "sign(") ||
                gcsContainsAsciiCI(anim_style_attr, "sibling-index(") || gcsContainsAsciiCI(anim_style_attr, "sibling-count(") ||
                gcsContainsAsciiCI(anim_style_attr, "fit-content(") ||
                gcsHasWordCI(anim_style_attr, "lh") || gcsHasWordCI(anim_style_attr, "rlh") ||
                gcsHasWordCI(anim_style_attr, "cap") || gcsHasWordCI(anim_style_attr, "rcap") ||
                gcsHasWordCI(anim_style_attr, "ic") || gcsHasWordCI(anim_style_attr, "ric") ||
                gcsHasWordCI(anim_style_attr, "rex") || gcsHasWordCI(anim_style_attr, "rch") ||
                (std.mem.startsWith(u8, kebab_prop, "padding-") && std.mem.indexOfScalar(u8, anim_style_attr, '%') != null)) {
                return null;
            }
        }
        const el_disp = gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, nid, "display") ?? "";
        let is_doc_el = false;
        if (gcsIsObj(live_doc)) {
            const de = JS_GetPropertyStr(ctx, live_doc, "documentElement");
            defer JS_FreeValue(ctx, de);
            if (gcsIsObj(de) && de.u.uint64 == element.u.uint64) is_doc_el = true;
        }
        if (is_doc_el) {
            return null;
        }
        if (std.mem.eql(u8, el_disp, "none") || (std.mem.eql(u8, el_disp, "contents") && !is_doc_el)) {
            return null;
        }
        if (std.mem.eql(u8, el_disp, "inline") &&
            (std.mem.eql(u8, kebab_prop, "width") || std.mem.eql(u8, kebab_prop, "height") ||
             std.mem.eql(u8, kebab_prop, "block-size") || std.mem.eql(u8, kebab_prop, "inline-size") ||
             std.mem.eql(u8, kebab_prop, "margin-left") || std.mem.eql(u8, kebab_prop, "margin-right") ||
             std.mem.eql(u8, kebab_prop, "margin-top") || std.mem.eql(u8, kebab_prop, "margin-bottom") ||
             std.mem.eql(u8, kebab_prop, "margin-block-start") || std.mem.eql(u8, kebab_prop, "margin-block-end") ||
             std.mem.eql(u8, kebab_prop, "margin-inline-start") || std.mem.eql(u8, kebab_prop, "margin-inline-end"))) {
            let el_tag = gcsGetStrProp(ctx, alloc, element, "localName");
            if (el_tag.len == 0) el_tag = gcsGetStrProp(ctx, alloc, element, "tagName");
            el_tag = gcsToLowerAlloc(alloc, el_tag);
            if (!isReplacedInlineTag(el_tag)) {
                const el_float = gcsToLowerAlloc(alloc, gcsTrim(gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, nid, "float") ?? "none"));
                const el_pos = gcsToLowerAlloc(alloc, gcsTrim(gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, nid, "position") ?? "static"));
                if (std.mem.eql(u8, el_float, "none") && !std.mem.eql(u8, el_pos, "absolute") && !std.mem.eql(u8, el_pos, "fixed")) {
                    return null;
                }
            }
        }
        if (std.mem.eql(u8, kebab_prop, "left") || std.mem.eql(u8, kebab_prop, "right") ||
            std.mem.eql(u8, kebab_prop, "top") || std.mem.eql(u8, kebab_prop, "bottom") ||
            std.mem.eql(u8, kebab_prop, "margin-left") || std.mem.eql(u8, kebab_prop, "margin-right") ||
            std.mem.eql(u8, kebab_prop, "margin-top") || std.mem.eql(u8, kebab_prop, "margin-bottom")) {
            const el_pos_a = gcsToLowerAlloc(alloc, gcsTrim(gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, nid, "position") ?? "static"));
            if (std.mem.eql(u8, el_pos_a, "absolute") || std.mem.eql(u8, el_pos_a, "fixed")) {
                return null;
            }
        }
    }

    if (std.mem.eql(u8, kebab_prop, "display")) {
        let self_inline_disp: []const u8 = "";
        const st_obj = JS_GetPropertyStr(ctx, element, "style");
        defer JS_FreeValue(ctx, st_obj);
        if (gcsIsObj(st_obj)) {
            self_inline_disp = gcsToLowerAlloc(alloc, gcsTrim(gcsGetStrProp(ctx, alloc, st_obj, "display")));
        }
        if (std.mem.eql(u8, self_inline_disp, "-webkit-box") || std.mem.eql(u8, self_inline_disp, "-webkit-inline-box")) {
            return null;
        }
        const canon_inline = if (self_inline_disp.len > 0) gcsCallCanonicalizeDisplay(ctx, alloc, global_obj, self_inline_disp) else "";
        if (canon_inline.len > 0 && !std.mem.eql(u8, res, canon_inline)) {
            return null;
        }
        if (!std.mem.eql(u8, res, "none") && !std.mem.eql(u8, res, "contents")) {
            const el_pos = gcsToLowerAlloc(alloc, gcsTrim(gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, nid, "position") ?? "static"));
            if (std.mem.eql(u8, el_pos, "absolute") || std.mem.eql(u8, el_pos, "fixed")) return null;
            const el_float = gcsToLowerAlloc(alloc, gcsTrim(gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, nid, "float") ?? "none"));
            if (!std.mem.eql(u8, el_float, "none") && el_float.len > 0) return null;
        }
        const raw_disp = if (self_inline_disp.len > 0) self_inline_disp else anim_style_attr;
        const is_block_math = gcsContainsAsciiCI(raw_disp, "block math") || gcsContainsAsciiCI(raw_disp, "math block");
        const maybe_math_disp = (std.mem.eql(u8, res, "block") && gcsHasWordCI(raw_disp, "math") && !is_block_math) ||
            (std.mem.eql(u8, res, "inline") && is_block_math);
        if (maybe_math_disp) {
            const ns_uri = gcsGetStrProp(ctx, alloc, element, "namespaceURI");
            if (std.mem.indexOf(u8, ns_uri, "MathML") == null) {
                return null;
            }
        }
        if (!std.mem.eql(u8, res, "none") && !std.mem.eql(u8, res, "contents")) {
            let lp = JS_GetPropertyStr(ctx, element, "parentElement");
            while (gcsIsObj(lp) && gcsGetNodeType(ctx, lp) == 1) {
                let lp_inline: []const u8 = "";
                const lp_st = JS_GetPropertyStr(ctx, lp, "style");
                if (gcsIsObj(lp_st)) {
                    lp_inline = gcsToLowerAlloc(alloc, gcsTrim(gcsGetStrProp(ctx, alloc, lp_st, "display")));
                }
                JS_FreeValue(ctx, lp_st);
                const lp_nid = gcsGetNid(ctx, lp);
                let lp_disp = lp_inline;
                if (lp_disp.len == 0 && lp_nid > 0) {
                    lp_disp = gcsToLowerAlloc(alloc, gcsTrim(gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, lp_nid, "display") ?? ""));
                }
                if (lp_disp.len > 0) {
                    lp_disp = gcsCallCanonicalizeDisplay(ctx, alloc, global_obj, lp_disp);
                }
                if (std.mem.eql(u8, lp_disp, "contents")) {
                    const next_lp = JS_GetPropertyStr(ctx, lp, "parentElement");
                    JS_FreeValue(ctx, lp);
                    lp = next_lp;
                    continue;
                }
                if (std.mem.eql(u8, lp_disp, "flex") || std.mem.eql(u8, lp_disp, "inline-flex") ||
                    std.mem.eql(u8, lp_disp, "grid") || std.mem.eql(u8, lp_disp, "inline-grid") ||
                    std.mem.eql(u8, lp_disp, "grid-lanes") || std.mem.eql(u8, lp_disp, "inline-grid-lanes") ||
                    std.mem.eql(u8, lp_disp, "inline grid-lanes")) {
                    if (blk := gcsBlockifyNativeDisplay(res)) {
                        JS_FreeValue(ctx, lp);
                        return blk;
                    }
                }
                break;
            }
            JS_FreeValue(ctx, lp);
        }
    }

    return res;
}

fn gcsTryFastAlignComputed(
    ctx_raw: *JSContext!,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    normalized_pseudo: []const u8,
    p_low: []const u8,
): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (!isAlignFastProp(p_low)) return null;
    if (gcsGetNodeType(ctx, element) != 1) return null;
    if (gcsCheckAnimState(ctx, global_obj, element, "", false)) return null;

    const is_self = std.mem.eql(u8, p_low, "align-self") || std.mem.eql(u8, p_low, "justify-self");
    const def_align: []const u8 = if (is_self) "auto" else "normal";

    if (!std.mem.eql(u8, p_low, "justify-items") && normalized_pseudo.len == 0) {
        let sn_args: [1]JSValue = [element];
        const style_nodes = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_getStyleNodesForElement", "getStyleNodesForElement", 1, unsafe { @ptrCast(&sn_args[0]) });
        defer JS_FreeValue(ctx, style_nodes);
        const own_map = gcsNewMap(ctx, global_obj, jsNull());
        defer JS_FreeValue(ctx, own_map);

        if (gcsGetArrayLen(ctx, style_nodes) > 0) {
            const j_empty = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, j_empty);
            let ce_args: [4]JSValue = [element, style_nodes, j_empty, own_map];
            const r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_collectElementOwnDeclarations", "collectElementOwnDeclarations", 4, unsafe { @ptrCast(&ce_args[0]) });
            JS_FreeValue(ctx, r);
        }
        const el_inline_self = gcsGetAttrStr(ctx, alloc, element, "style");
        if (el_inline_self.len > 0) {
            const j_inl = jsNewString(ctx, el_inline_self);
            defer JS_FreeValue(ctx, j_inl);
            let pd_args: [3]JSValue = [element, j_inl, own_map];
            const r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_parseDeclarationsBlockInto", "parseDeclarationsBlockInto", 3, unsafe { @ptrCast(&pd_args[0]) });
            JS_FreeValue(ctx, r);
        }

        if (av := gcsMapGetOpt(ctx, alloc, own_map, p_low)) {
            if (av.len > 0) {
                const low = gcsToLowerAlloc(alloc, gcsTrim(av));
                if (std.mem.eql(u8, low, "inherit") || std.mem.eql(u8, low, "initial") ||
                    std.mem.eql(u8, low, "unset") || std.mem.eql(u8, low, "revert") ||
                    std.mem.eql(u8, low, "revert-layer") || std.mem.indexOf(u8, low, "var(") != null) {
                    const jp = jsNewString(ctx, normalized_pseudo);
                    defer JS_FreeValue(ctx, jp);
                    let rm_args: [2]JSValue = [element, jp];
                    const r_map = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_collectRawComputedMapReadonly", "collectRawComputedMapReadonly", 2, unsafe { @ptrCast(&rm_args[0]) });
                    defer JS_FreeValue(ctx, r_map);
                    if (rv := gcsMapGetOpt(ctx, alloc, r_map, p_low)) {
                        if (rv.len > 0) {
                            const r_low = gcsToLowerAlloc(alloc, gcsTrim(rv));
                            if (std.mem.eql(u8, r_low, "first baseline")) return "baseline";
                            return std.fmt.allocPrint(alloc, "{s}", .{ rv }) catch "";
                        }
                    }
                    return def_align;
                }
                const valid_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_isValidCssValue");
                defer JS_FreeValue(ctx, valid_fn);
                if (JS_IsFunction(ctx, valid_fn)) {
                    const jk = jsNewString(ctx, p_low);
                    const jv = jsNewString(ctx, gcsTrim(av));
                    defer JS_FreeValue(ctx, jk);
                    defer JS_FreeValue(ctx, jv);
                    let va: [2]JSValue = [jk, jv];
                    const vr = JS_Call(ctx, valid_fn, global_obj, 2, unsafe { @ptrCast(&va[0]) });
                    if (!jsIsException(vr)) {
                        const ok = JS_ToBool(ctx, vr) != 0;
                        JS_FreeValue(ctx, vr);
                        if (!ok) return def_align;
                    } else gcsClearEx(ctx);
                }
                return if (std.mem.eql(u8, low, "first baseline")) "baseline" else av;
            }
        }
        return def_align;
    }

    const jp = jsNewString(ctx, normalized_pseudo);
    defer JS_FreeValue(ctx, jp);
    let rm_args: [2]JSValue = [element, jp];
    const r_map = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_collectRawComputedMapReadonly", "collectRawComputedMapReadonly", 2, unsafe { @ptrCast(&rm_args[0]) });
    defer JS_FreeValue(ctx, r_map);

    const av_opt = gcsMapGetOpt(ctx, alloc, r_map, p_low);
    if (std.mem.eql(u8, p_low, "justify-items")) {
        const av = av_opt ?? "";
        const low = gcsToLowerAlloc(alloc, gcsTrim(av));
        if (std.mem.eql(u8, low, "left legacy")) return "legacy left";
        if (std.mem.eql(u8, low, "right legacy")) return "legacy right";
        if (std.mem.eql(u8, low, "center legacy")) return "legacy center";
        if (low.len == 0 || std.mem.eql(u8, low, "legacy") || std.mem.eql(u8, low, "initial") || std.mem.eql(u8, low, "unset")) {
            let resolved_ji: []const u8 = "normal";
            let cur = JS_GetPropertyStr(ctx, element, "parentElement");
            while (gcsIsObj(cur) && gcsGetNodeType(ctx, cur) == 1) {
                const j_empty = jsNewString(ctx, "");
                let pm_args: [2]JSValue = [cur, j_empty];
                const p_map = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_collectRawComputedMapReadonly", "collectRawComputedMapReadonly", 2, unsafe { @ptrCast(&pm_args[0]) });
                JS_FreeValue(ctx, j_empty);
                const p_ji = gcsToLowerAlloc(alloc, gcsTrim(gcsMapGetOpt(ctx, alloc, p_map, "justify-items") ?? ""));
                JS_FreeValue(ctx, p_map);
                if (std.mem.eql(u8, p_ji, "legacy")) {
                    const next_cur = JS_GetPropertyStr(ctx, cur, "parentElement");
                    JS_FreeValue(ctx, cur);
                    cur = next_cur;
                    continue;
                }
                if (std.mem.startsWith(u8, p_ji, "legacy ")) {
                    resolved_ji = p_ji;
                } else if (std.mem.eql(u8, p_ji, "left legacy")) {
                    resolved_ji = "legacy left";
                } else if (std.mem.eql(u8, p_ji, "right legacy")) {
                    resolved_ji = "legacy right";
                } else if (std.mem.eql(u8, p_ji, "center legacy")) {
                    resolved_ji = "legacy center";
                }
                break;
            }
            JS_FreeValue(ctx, cur);
            return resolved_ji;
        }
        if (std.mem.eql(u8, low, "first baseline")) return "baseline";
        return std.fmt.allocPrint(alloc, "{s}", .{ av }) catch "";
    }

    if (av := av_opt) {
        if (av.len > 0) {
            const low = gcsToLowerAlloc(alloc, gcsTrim(av));
            if (std.mem.eql(u8, low, "first baseline")) return "baseline";
            return std.fmt.allocPrint(alloc, "{s}", .{ av }) catch "";
        }
    }
    return def_align;
}

// =========================================================================
// 6. Live Computed Map Construction & Caching
// =========================================================================

fn gcsSyncAnimStateAfterUsed(
    ctx: *JSContext,
    global_obj: JSValue,
    el: JSValue,
    cmap: JSValue,
    n_pseudo: []const u8,
    raw_map: JSValue,
) {
    const sync_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_syncCssTransitionsAndAnimations");
    defer JS_FreeValue(ctx, sync_fn);
    if (!JS_IsFunction(ctx, sync_fn)) return;

    const has_anim_or_trans = gcsMapHas(ctx, cmap, "transition-property") ||
        gcsMapHas(ctx, cmap, "transition-duration") ||
        gcsMapHas(ctx, cmap, "transition") ||
        gcsMapHas(ctx, cmap, "animation-name") ||
        gcsMapHas(ctx, cmap, "animation");
    const has_state = gcsCheckAnimState(ctx, global_obj, el, n_pseudo, true);
    const cap_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_capturingBeforeChange");
    defer JS_FreeValue(ctx, cap_val);
    const is_capturing = JS_ToBool(ctx, cap_val) != 0;

    if (has_anim_or_trans || has_state || is_capturing) {
        let sn_args: [1]JSValue = [el];
        const sns = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_getStyleNodesForElement", "getStyleNodesForElement", 1, unsafe { @ptrCast(&sn_args[0]) });
        defer JS_FreeValue(ctx, sns);
        const jp = jsNewString(ctx, n_pseudo);
        defer JS_FreeValue(ctx, jp);
        let args: [5]JSValue = [el, cmap, sns, jp, raw_map];
        const r = JS_Call(ctx, sync_fn, global_obj, 5, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
    }
}

fn gcsHasFontRelativeUnit(v: []const u8): bool {
    const units: [12][]const u8 = ["lh", "rlh", "em", "rem", "ex", "rex", "ch", "rch", "cap", "rcap", "ic", "ric"];
    for (u of units) {
        if (gcsHasWordCI(v, u)) return true;
        // Also match numeric prefix like 2em or 1.5rem
        if (gcsContainsAsciiCI(v, u)) {
            let pos: usize = 0;
            while (pos + u.len <= v.len) : (pos += 1) {
                if (gcsEqlCI(v[pos..pos + u.len], u)) {
                    const after_ok = (pos + u.len == v.len) || !((v[pos + u.len] >= 'a' && v[pos + u.len] <= 'z') || (v[pos + u.len] >= 'A' && v[pos + u.len] <= 'Z') || (v[pos + u.len] >= '0' && v[pos + u.len] <= '9') || v[pos + u.len] == '_' || v[pos + u.len] == '-');
                    const before_ok = (pos == 0) || (v[pos - 1] >= '0' && v[pos - 1] <= '9') || v[pos - 1] == '.' || !((v[pos - 1] >= 'a' && v[pos - 1] <= 'z') || (v[pos - 1] >= 'A' && v[pos - 1] <= 'Z') || v[pos - 1] == '_' || v[pos - 1] == '-');
                    if (after_ok && before_ok) return true;
                }
            }
        }
    }
    return false;
}

const GcsSubgridPlacementTok = struct {
    is_span: bool,
    has_int: bool,
    val: i64,
};

fn gcsIsSubgridTrackList(raw: []const u8): bool {
    const t = gcsTrim(raw);
    if (t.len < 7) return false;
    if (!gcsEqlCI(t[0..7], "subgrid")) return false;
    if (t.len == 7) return true;
    if (!gcsIsWs(t[7]) && t[7] != '[') return false;
    let i: usize = 7;
    while (i < t.len) {
        while (i < t.len && gcsIsWs(t[i])) : (i += 1) {}
        if (i >= t.len) break;
        if (t[i] == '[') {
            i += 1;
            while (i < t.len && t[i] != ']') : (i += 1) {}
            if (i >= t.len) return false;
            i += 1;
        } else if (i + 7 <= t.len && gcsEqlCI(t[i .. i + 7], "repeat(")) {
            i += 7;
            let depth: usize = 1;
            while (i < t.len && depth > 0) : (i += 1) {
                if (t[i] == '(') depth += 1
                else if (t[i] == ')') depth -= 1;
            }
            if (depth != 0) return false;
        } else {
            return false;
        }
    }
    return true;
}

fn gcsParseSubgridPlacementTok(raw: []const u8): GcsSubgridPlacementTok {
    const t = gcsTrim(raw);
    if (t.len == 0 || gcsEqlCI(t, "auto")) {
        return GcsSubgridPlacementTok{ is_span: false, has_int: false, val: 0 };
    }
    if (t.len >= 4 && gcsEqlCI(t[0..4], "span") && (t.len == 4 || gcsIsWs(t[4]))) {
        const rest = gcsTrim(t[4..]);
        const toks = gcsSplitWs(std.heap.c_allocator, rest);
        defer unsafe { std.heap.c_allocator.free(toks); }
        for (tk of toks) {
            if (n := std.fmt.parseInt(i64, tk, 10) catch null) {
                if (n > 0) return GcsSubgridPlacementTok{ is_span: true, has_int: true, val: n };
            }
        }
        return GcsSubgridPlacementTok{ is_span: true, has_int: false, val: 1 };
    }
    const toks = gcsSplitWs(std.heap.c_allocator, t);
    defer unsafe { std.heap.c_allocator.free(toks); }
    for (tk of toks) {
        if (n := std.fmt.parseInt(i64, tk, 10) catch null) {
            if (n != 0) return GcsSubgridPlacementTok{ is_span: false, has_int: true, val: n };
        }
    }
    return GcsSubgridPlacementTok{ is_span: false, has_int: false, val: 0 };
}

fn gcsComputeSubgridSpan(start_str: []const u8, end_str: []const u8): usize {
    const s = gcsParseSubgridPlacementTok(start_str);
    const e = gcsParseSubgridPlacementTok(end_str);
    if (s.is_span && s.val > 0) return @intCast(s.val);
    if (e.is_span && e.val > 0) return @intCast(e.val);
    if (!s.is_span && s.has_int && s.val > 0 && !e.is_span && e.has_int && e.val > 0) {
        const diff = if (e.val > s.val) e.val - s.val else s.val - e.val;
        return if (diff > 0) @intCast(diff) else 1;
    }
    return 1;
}

fn gcsNormalizeSubgridLineGroup(alloc: std.mem.Allocator, inner: []const u8): []const u8 {
    const toks = gcsSplitWs(alloc, inner);
    if (toks.len == 0) return "[]";
    let out = OwnedBytes.init(alloc);
    * = out.appendByte('[') catch {};
    let idx: usize = 0;
    for (tk of toks) {
        if (idx > 0) * = out.appendByte(' ') catch {};
        * = out.appendSlice(tk) catch {};
        idx += 1;
    }
    * = out.appendByte(']') catch {};
    return out.toOwnedSlice() catch "[]";
}

fn gcsAppendSubgridBracketGroups(alloc: std.mem.Allocator, src: []const u8, dst: *ManagedVec<[]const u8>) {
    let i: usize = 0;
    while (i < src.len) {
        while (i < src.len && gcsIsWs(src[i])) : (i += 1) {}
        if (i >= src.len) break;
        if (src[i] == '[') {
            const start = i + 1;
            let j = start;
            while (j < src.len && src[j] != ']') : (j += 1) {}
            const norm = gcsNormalizeSubgridLineGroup(alloc, src[start..j]);
            * = dst.push(norm) catch {};
            i = if (j < src.len) j + 1 else src.len;
        } else {
            i += 1;
        }
    }
}

fn gcsSerializeSubgridTrackList(alloc: std.mem.Allocator, raw_val: []const u8, span: usize): []const u8 {
    const target_lines: usize = span + 1;
    const t = gcsTrim(raw_val);
    const rest = if (t.len > 7) gcsTrim(t[7..]) else "";

    let before_auto = ManagedVec<[]const u8>.init(alloc);
    let auto_pattern = ManagedVec<[]const u8>.init(alloc);
    let after_auto = ManagedVec<[]const u8>.init(alloc);
    let has_auto_fill = false;

    let i: usize = 0;
    while (i < rest.len) {
        while (i < rest.len && gcsIsWs(rest[i])) : (i += 1) {}
        if (i >= rest.len) break;
        if (rest[i] == '[') {
            const start = i + 1;
            let j = start;
            while (j < rest.len && rest[j] != ']') : (j += 1) {}
            const norm = gcsNormalizeSubgridLineGroup(alloc, rest[start..j]);
            if (has_auto_fill) {
                * = after_auto.push(norm) catch {};
            } else {
                * = before_auto.push(norm) catch {};
            }
            i = if (j < rest.len) j + 1 else rest.len;
        } else if (i + 7 <= rest.len && gcsEqlCI(rest[i .. i + 7], "repeat(")) {
            const open_idx = i + 6;
            let j = open_idx + 1;
            let depth_p: usize = 1;
            while (j < rest.len && depth_p > 0) : (j += 1) {
                if (rest[j] == '(') {
                    depth_p += 1;
                } else if (rest[j] == ')') {
                    depth_p -= 1;
                }
            }
            const close_idx = if (depth_p == 0 && j > 0) j - 1 else rest.len;
            const args = rest[open_idx + 1 .. close_idx];
            if (comma := std.mem.indexOfScalar(u8, args, ',')) {
                const cnt_str = gcsTrim(args[0..comma]);
                const body_str = gcsTrim(args[comma + 1 ..]);
                let body_groups = ManagedVec<[]const u8>.init(alloc);
                gcsAppendSubgridBracketGroups(alloc, body_str, *body_groups);
                if (gcsEqlCI(cnt_str, "auto-fill")) {
                    has_auto_fill = true;
                    for (bg of body_groups.items) {
                        * = auto_pattern.push(bg) catch {};
                    }
                } else if (n := std.fmt.parseInt(usize, cnt_str, 10) catch null) {
                    const cap_n = @min(n, target_lines + 16);
                    let r_i: usize = 0;
                    while (r_i < cap_n) : (r_i += 1) {
                        for (bg of body_groups.items) {
                            if (has_auto_fill) {
                                * = after_auto.push(bg) catch {};
                            } else {
                                * = before_auto.push(bg) catch {};
                            }
                        }
                    }
                }
            }
            i = if (close_idx < rest.len) close_idx + 1 else rest.len;
        } else {
            i += 1;
        }
    }

    let lines = ManagedVec<[]const u8>.init(alloc);
    if (!has_auto_fill) {
        for (bg of before_auto.items) {
            if (lines.items.len >= target_lines) break;
            * = lines.push(bg) catch {};
        }
        while (lines.items.len < target_lines) {
            * = lines.push("[]") catch {};
        }
    } else {
        const fixed_len = before_auto.items.len + after_auto.items.len;
        if (fixed_len >= target_lines) {
            for (bg of before_auto.items) {
                if (lines.items.len >= target_lines) break;
                * = lines.push(bg) catch {};
            }
            for (bg of after_auto.items) {
                if (lines.items.len >= target_lines) break;
                * = lines.push(bg) catch {};
            }
        } else {
            for (bg of before_auto.items) {
                * = lines.push(bg) catch {};
            }
            const rem = target_lines - fixed_len;
            if (auto_pattern.items.len > 0) {
                const reps = rem / auto_pattern.items.len;
                let r_i: usize = 0;
                while (r_i < reps) : (r_i += 1) {
                    for (bg of auto_pattern.items) {
                        * = lines.push(bg) catch {};
                    }
                }
            }
            for (bg of after_auto.items) {
                if (lines.items.len >= target_lines) break;
                * = lines.push(bg) catch {};
            }
            while (lines.items.len < target_lines) {
                * = lines.push("[]") catch {};
            }
        }
    }

    let out = OwnedBytes.init(alloc);
    * = out.appendSlice("subgrid") catch {};
    for (ln of lines.items) {
        * = out.appendByte(' ') catch {};
        * = out.appendSlice(ln) catch {};
    }
    return out.toOwnedSlice() catch "subgrid";
}

fn gcsIsVerticalWritingMode(wm: []const u8): bool {
    const t = gcsTrim(wm);
    return gcsStartsWithCI(t, "vertical-") || gcsStartsWithCI(t, "sideways-");
}

fn gcsFixSubgridComputedAxes(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    raw_map: JSValue,
    map: JSValue,
) {
    const disp = gcsTrim(gcsMapGetOpt(ctx, alloc, map, "display") ?? "");
    if (!std.mem.eql(u8, disp, "grid") && !std.mem.eql(u8, disp, "inline-grid")) return;

    const raw_cols_opt = gcsMapGetOpt(ctx, alloc, raw_map, "grid-template-columns");
    const raw_rows_opt = gcsMapGetOpt(ctx, alloc, raw_map, "grid-template-rows");
    const cols_is_sg = if (rc := raw_cols_opt) gcsIsSubgridTrackList(rc) else false;
    const rows_is_sg = if (rr := raw_rows_opt) gcsIsSubgridTrackList(rr) else false;
    if (!cols_is_sg && !rows_is_sg) return;

    // A grid container is only a subgrid if its parent element is also a grid container.
    let parent_is_grid = false;
    let parent_is_vert = false;
    if (gcsIsObj(element)) {
        const parent_el = JS_GetPropertyStr(ctx, element, "parentElement");
        defer JS_FreeValue(ctx, parent_el);
        if (gcsIsObj(parent_el)) {
            const empty_p = jsNewString(ctx, "");
            defer JS_FreeValue(ctx, empty_p);
            let prc_args: [2]JSValue = [parent_el, empty_p];
            const p_raw = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_collectRawComputedMap", "collectRawComputedMap", 2, unsafe { @ptrCast(&prc_args[0]) });
            defer JS_FreeValue(ctx, p_raw);
            if (gcsIsObj(p_raw)) {
                const pd = gcsTrim(gcsMapGetOpt(ctx, alloc, p_raw, "display") ?? "");
                if (std.mem.eql(u8, pd, "grid") || std.mem.eql(u8, pd, "inline-grid")) {
                    parent_is_grid = true;
                }
                if (pwm := gcsMapGetOpt(ctx, alloc, p_raw, "writing-mode")) {
                    parent_is_vert = gcsIsVerticalWritingMode(pwm);
                }
            }
        }
    }
    if (!parent_is_grid) return;

    const self_is_vert = gcsIsVerticalWritingMode(gcsMapGetOpt(ctx, alloc, map, "writing-mode") ?? "");
    const is_ortho = (self_is_vert != parent_is_vert);

    if (cols_is_sg) {
        const raw_cols = raw_cols_opt.?;
        const s_prop = if (is_ortho) "grid-row-start" else "grid-column-start";
        const e_prop = if (is_ortho) "grid-row-end" else "grid-column-end";
        const cs = gcsMapGetOpt(ctx, alloc, map, s_prop) ?? "auto";
        const ce = gcsMapGetOpt(ctx, alloc, map, e_prop) ?? "auto";
        const span = gcsComputeSubgridSpan(cs, ce);
        gcsMapSetStr(ctx, map, "grid-template-columns", gcsSerializeSubgridTrackList(alloc, raw_cols, span));
    }
    if (rows_is_sg) {
        const raw_rows = raw_rows_opt.?;
        const s_prop = if (is_ortho) "grid-column-start" else "grid-row-start";
        const e_prop = if (is_ortho) "grid-column-end" else "grid-row-end";
        const rs = gcsMapGetOpt(ctx, alloc, map, s_prop) ?? "auto";
        const re = gcsMapGetOpt(ctx, alloc, map, e_prop) ?? "auto";
        const span = gcsComputeSubgridSpan(rs, re);
        gcsMapSetStr(ctx, map, "grid-template-rows", gcsSerializeSubgridTrackList(alloc, raw_rows, span));
    }
}

fn gcsHasRelativeUrlCall(s: []const u8): bool {
    if (s.len < 5 || !gcsContainsAsciiCI(s, "url(")) return false;
    let i: usize = 0;
    while (i + 4 <= s.len) : (i += 1) {
        if (gcsStartsWithCI(s[i..], "url(") && (i == 0 || !gcsIsIdentChar(s[i - 1]))) {
            let p = i + 4;
            while (p < s.len && (s[p] == ' ' || s[p] == '\t' || s[p] == '\n' || s[p] == '\r')) : (p += 1) {}
            if (p >= s.len) break;
            let u_start = p;
            let quote: u8 = 0;
            if (s[p] == '"' || s[p] == '\'') {
                quote = s[p];
                u_start = p + 1;
                p += 1;
            }
            let u_end = u_start;
            while (p < s.len) : (p += 1) {
                if (quote != 0) {
                    if (s[p] == '\\' && p + 1 < s.len) { p += 1; continue; }
                    if (s[p] == quote) { u_end = p; break; }
                } else {
                    if (s[p] == ')') { u_end = p; break; }
                }
            }
            const inner = gcsTrim(s[u_start..u_end]);
            if (inner.len > 0 && inner[0] != '#' &&
                !gcsStartsWithCI(inner, "http://") && !gcsStartsWithCI(inner, "https://") &&
                !gcsStartsWithCI(inner, "data:") && !gcsStartsWithCI(inner, "blob:") &&
                !gcsStartsWithCI(inner, "about:"))
            {
                return true;
            }
        }
    }
    return false;
}

fn gcsResolveUrlBaseHref(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    live_doc: JSValue,
    element: JSValue,
    raw_map: JSValue,
): []const u8 {
    let doc_base: []const u8 = "";
    if (gcsIsObj(live_doc)) {
        doc_base = gcsGetStrProp(ctx, alloc, live_doc, "baseURI");
        if (gcsEqlCI(doc_base, "about:blank")) doc_base = "";
    }
    const od = if (doc_base.len == 0 && gcsIsObj(element)) JS_GetPropertyStr(ctx, element, "ownerDocument") else jsNull();
    defer JS_FreeValue(ctx, od);
    if (doc_base.len == 0 && gcsIsObj(od)) {
        doc_base = gcsGetStrProp(ctx, alloc, od, "baseURI");
        if (gcsEqlCI(doc_base, "about:blank")) doc_base = "";
    }
    const loc = if (doc_base.len == 0) JS_GetPropertyStr(ctx, global_obj, "location") else jsNull();
    defer JS_FreeValue(ctx, loc);
    if (doc_base.len == 0 && gcsIsObj(loc)) {
        doc_base = gcsGetStrProp(ctx, alloc, loc, "href");
        if (gcsEqlCI(doc_base, "about:blank")) doc_base = "";
    }

    let sheet_href = gcsGetStrProp(ctx, alloc, raw_map, "_linkVarSheetHref");
    if (gcsEqlCI(sheet_href, "about:blank")) sheet_href = "";
    if (sheet_href.len == 0 && gcsIsObj(element)) {
        let sn_args: [1]JSValue = [element];
        const sns = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_getStyleNodesForElement", "getStyleNodesForElement", 1, unsafe { @ptrCast(&sn_args[0]) });
        defer JS_FreeValue(ctx, sns);
        const sn_len = gcsGetArrayLen(ctx, sns);
        let si: usize = 0;
        while (si < sn_len) : (si += 1) {
            const sn = JS_GetPropertyUint32(ctx, sns, u32(si));
            defer JS_FreeValue(ctx, sn);
            let s_tag = gcsGetStrProp(ctx, alloc, sn, "localName");
            if (s_tag.len == 0) s_tag = gcsGetStrProp(ctx, alloc, sn, "tagName");
            if (gcsEqlCI(s_tag, "link")) {
                const sh = JS_GetPropertyStr(ctx, sn, "sheet");
                defer JS_FreeValue(ctx, sh);
                let h = if (gcsIsObj(sh)) gcsGetStrProp(ctx, alloc, sh, "href") else "";
                if (h.len == 0) h = gcsGetStrProp(ctx, alloc, sn, "href");
                if (h.len == 0) h = gcsGetAttrStr(ctx, alloc, sn, "href");
                if (h.len > 0 && !gcsEqlCI(h, "about:blank")) {
                    sheet_href = unsafe { alloc.dupe(u8, h) } catch "";
                    break;
                }
            }
        }
    }

    if (sheet_href.len > 0) {
        if (!gcsStartsWithCI(sheet_href, "http://") && !gcsStartsWithCI(sheet_href, "https://") && doc_base.len > 0) {
            const url_ctor = JS_GetPropertyStr(ctx, global_obj, "URL");
            defer JS_FreeValue(ctx, url_ctor);
            if (JS_IsFunction(ctx, url_ctor)) {
                const j_sh = jsNewString(ctx, sheet_href);
                const j_db = jsNewString(ctx, doc_base);
                defer JS_FreeValue(ctx, j_sh);
                defer JS_FreeValue(ctx, j_db);
                let args: [2]JSValue = [j_sh, j_db];
                const uo = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&args[0]) });
                if (jsIsException(uo)) {
                    gcsClearEx(ctx);
                } else {
                    defer JS_FreeValue(ctx, uo);
                    const abs_h = gcsGetStrProp(ctx, alloc, uo, "href");
                    if (abs_h.len > 0) return unsafe { alloc.dupe(u8, abs_h) } catch "";
                }
            }
        }
        return sheet_href;
    }
    return doc_base;
}

fn gcsResolveUrlsDirect(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    css_s: []const u8,
    base_href: []const u8,
): []const u8 {
    if (base_href.len == 0 || !gcsContainsAsciiCI(css_s, "url(")) return css_s;
    const url_ctor = JS_GetPropertyStr(ctx, global_obj, "URL");
    defer JS_FreeValue(ctx, url_ctor);
    if (!JS_IsFunction(ctx, url_ctor)) return css_s;
    const j_base = jsNewString(ctx, base_href);
    defer JS_FreeValue(ctx, j_base);

    let out = OwnedBytes.init(alloc);
    let i: usize = 0;
    while (i < css_s.len) {
        if (i + 4 <= css_s.len && gcsStartsWithCI(css_s[i..], "url(") && (i == 0 || !gcsIsIdentChar(css_s[i - 1]))) {
            let j = i + 4;
            while (j < css_s.len && (css_s[j] == ' ' || css_s[j] == '\t' || css_s[j] == '\r' || css_s[j] == '\n')) : (j += 1) {}
            let q: u8 = 0;
            let raw_start = j;
            let raw_end = j;
            let close_at = j;
            let ok = false;
            if (j < css_s.len && (css_s[j] == '"' || css_s[j] == '\'')) {
                q = css_s[j];
                j += 1;
                raw_start = j;
                while (j < css_s.len && css_s[j] != q) : (j += 1) {
                    if (css_s[j] == '\\' && j + 1 < css_s.len) j += 1;
                }
                if (j < css_s.len) {
                    raw_end = j;
                    j += 1;
                    while (j < css_s.len && (css_s[j] == ' ' || css_s[j] == '\t' || css_s[j] == '\r' || css_s[j] == '\n')) : (j += 1) {}
                    if (j < css_s.len && css_s[j] == ')') {
                        close_at = j + 1;
                        ok = true;
                    }
                }
            } else {
                raw_start = j;
                while (j < css_s.len && css_s[j] != ')' && css_s[j] != ' ' && css_s[j] != '\t' && css_s[j] != '"' && css_s[j] != '\'') : (j += 1) {}
                raw_end = j;
                while (j < css_s.len && (css_s[j] == ' ' || css_s[j] == '\t' || css_s[j] == '\r' || css_s[j] == '\n')) : (j += 1) {}
                if (j < css_s.len && css_s[j] == ')') {
                    close_at = j + 1;
                    ok = true;
                }
            }
            if (ok) {
                const raw = gcsTrim(css_s[raw_start..raw_end]);
                if (raw.len > 0 && raw[0] != '#' &&
                    !gcsStartsWithCI(raw, "http://") && !gcsStartsWithCI(raw, "https://") &&
                    !gcsStartsWithCI(raw, "data:") && !gcsStartsWithCI(raw, "blob:") &&
                    !gcsStartsWithCI(raw, "about:") && !gcsStartsWithCI(raw, "javascript:"))
                {
                    const j_raw = jsNewString(ctx, raw);
                    defer JS_FreeValue(ctx, j_raw);
                    let args: [2]JSValue = [j_raw, j_base];
                    const uo = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&args[0]) });
                    if (jsIsException(uo)) {
                        gcsClearEx(ctx);
                    } else {
                        defer JS_FreeValue(ctx, uo);
                        const abs_h = gcsGetStrProp(ctx, alloc, uo, "href");
                        if (abs_h.len > 0) {
                            const qch: u8 = if (q == '\'') '\'' else '"';
                            * = out.appendSlice("url(") catch {};
                            * = out.appendByte(qch) catch {};
                            * = out.appendSlice(abs_h) catch {};
                            * = out.appendByte(qch) catch {};
                            * = out.appendByte(')') catch {};
                            i = close_at;
                            continue;
                        }
                    }
                }
            }
        }
        * = out.appendByte(css_s[i]) catch {};
        i += 1;
    }
    const owned = out.toOwnedSlice() catch return css_s;
    return owned;
}

fn gcsCanonicalizeUrlWithModifiers(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    live_doc: JSValue,
    raw_val: []const u8,
): ([]const u8)? {
    const t = gcsTrim(raw_val);
    if (t.len < 6 || !gcsStartsWithCI(t, "url(") || t[t.len - 1] != ')') return null;
    if (!gcsContainsAsciiCI(t, "cross-origin(") && !gcsContainsAsciiCI(t, "integrity(") && !gcsContainsAsciiCI(t, "referrer-policy(")) {
        return null;
    }

    let inner = gcsTrim(t[4 .. t.len - 1]);
    let unesc = OwnedBytes.init(alloc);
    // Unwrap cssom_norm outer quote wrapper if present: url("\"http://...\" cross-origin(...)")
    if (inner.len >= 4 && inner[0] == '"' && inner[inner.len - 1] == '"') {
        const unwrapped = inner[1 .. inner.len - 1];
        if (unwrapped.len >= 2 && (unwrapped[0] == '"' || unwrapped[0] == '\'' || (unwrapped[0] == '\\' && (unwrapped[1] == '"' || unwrapped[1] == '\'')))) {
            let ui: usize = 0;
            while (ui < unwrapped.len) : (ui += 1) {
                if (unwrapped[ui] == '\\' && ui + 1 < unwrapped.len && (unwrapped[ui + 1] == '"' || unwrapped[ui + 1] == '\\')) {
                    ui += 1;
                }
                unesc.appendByte(unwrapped[ui]) catch return null;
            }
            inner = gcsTrim(unesc.asSlice());
        }
    }

    if (inner.len < 2 || (inner[0] != '"' && inner[0] != '\'')) return null;
    const q = inner[0];
    let i: usize = 1;
    let url_start: usize = 1;
    let url_end: usize = 1;
    let closed_q = false;
    while (i < inner.len) : (i += 1) {
        if (inner[i] == '\\' && i + 1 < inner.len) {
            i += 1;
            continue;
        }
        if (inner[i] == q) {
            url_end = i;
            i += 1;
            closed_q = true;
            break;
        }
    }
    if (!closed_q) return null;
    const raw_url = inner[url_start..url_end];

    let co_mod: []const u8 = "";
    let int_mod: []const u8 = "";
    let rp_mod: []const u8 = "";

    while (i < inner.len) {
        while (i < inner.len && (inner[i] == ' ' || inner[i] == '\t' || inner[i] == '\r' || inner[i] == '\n')) : (i += 1) {}
        if (i >= inner.len) break;
        const ns = i;
        while (i < inner.len && ((inner[i] >= 'a' && inner[i] <= 'z') || (inner[i] >= 'A' && inner[i] <= 'Z') || (inner[i] >= '0' && inner[i] <= '9') || inner[i] == '-' || inner[i] == '_')) : (i += 1) {}
        const mname = inner[ns..i];
        if (mname.len == 0) break;
        if (i < inner.len && inner[i] == '(') {
            const arg_s = i + 1;
            let pd: i32 = 1;
            let in_q: u8 = 0;
            i += 1;
            while (i < inner.len && pd > 0) : (i += 1) {
                const ch = inner[i];
                if (in_q != 0) {
                    if (ch == '\\' && i + 1 < inner.len) { i += 1; } else if (ch == in_q) { in_q = 0; }
                    continue;
                }
                if (ch == '"' || ch == '\'') { in_q = ch; } else if (ch == '(') { pd += 1; } else if (ch == ')') {
                    pd -= 1;
                    if (pd == 0) break;
                }
            }
            if (pd != 0 || i >= inner.len) break;
            const arg = gcsTrim(inner[arg_s..i]);
            i += 1;
            if (gcsEqlCI(mname, "cross-origin")) {
                co_mod = std.fmt.allocPrint(alloc, "cross-origin({s})", .{ gcsToLowerAlloc(alloc, arg) }) catch co_mod;
            } else if (gcsEqlCI(mname, "integrity")) {
                if (arg.len >= 2 && (arg[0] == '"' || arg[0] == '\'') && arg[arg.len - 1] == arg[0]) {
                    int_mod = std.fmt.allocPrint(alloc, "integrity(\"{s}\")", .{ arg[1 .. arg.len - 1] }) catch int_mod;
                }
            } else if (gcsEqlCI(mname, "referrer-policy")) {
                rp_mod = std.fmt.allocPrint(alloc, "referrer-policy({s})", .{ gcsToLowerAlloc(alloc, arg) }) catch rp_mod;
            }
        }
    }

    // Resolve URL against document baseURI if relative
    let resolved_url = raw_url;
    if (raw_url.len > 0 && raw_url[0] != '#' &&
        !gcsStartsWithCI(raw_url, "http://") && !gcsStartsWithCI(raw_url, "https://") &&
        !gcsStartsWithCI(raw_url, "data:") && !gcsStartsWithCI(raw_url, "blob:"))
    {
        const url_ctor = JS_GetPropertyStr(ctx, global_obj, "URL");
        defer JS_FreeValue(ctx, url_ctor);
        if (JS_IsFunction(ctx, url_ctor)) {
            let base_s: []const u8 = "";
            if (gcsIsObj(live_doc)) {
                base_s = gcsGetStrProp(ctx, alloc, live_doc, "baseURI");
            }
            const loc = if (base_s.len == 0) JS_GetPropertyStr(ctx, global_obj, "location") else jsUndefined();
            defer JS_FreeValue(ctx, loc);
            if (base_s.len == 0 && gcsIsObj(loc)) {
                base_s = gcsGetStrProp(ctx, alloc, loc, "href");
            }
            if (base_s.len > 0) {
                const j_u = jsNewString(ctx, raw_url);
                const j_b = jsNewString(ctx, base_s);
                defer JS_FreeValue(ctx, j_u);
                defer JS_FreeValue(ctx, j_b);
                let uargs: [2]JSValue = [j_u, j_b];
                const uobj = JS_CallConstructor(ctx, url_ctor, 2, unsafe { @ptrCast(&uargs[0]) });
                if (jsIsException(uobj)) {
                    gcsClearEx(ctx);
                } else {
                    defer JS_FreeValue(ctx, uobj);
                    const href_s = gcsGetStrProp(ctx, alloc, uobj, "href");
                    if (href_s.len > 0) resolved_url = unsafe { alloc.dupe(u8, href_s) } catch resolved_url;
                }
            }
        }
    }

    let out = OwnedBytes.init(alloc);
    out.appendSlice("url(\"") catch return null;
    out.appendSlice(resolved_url) catch return null;
    out.appendByte('"') catch return null;
    if (co_mod.len > 0) {
        out.appendByte(' ') catch return null;
        out.appendSlice(co_mod) catch return null;
    }
    if (int_mod.len > 0) {
        out.appendByte(' ') catch return null;
        out.appendSlice(int_mod) catch return null;
    }
    if (rp_mod.len > 0) {
        out.appendByte(' ') catch return null;
        out.appendSlice(rp_mod) catch return null;
    }
    out.appendByte(')') catch return null;
    return out.toOwnedSlice() catch null;
}

struct GcsBuildResult {
    map: JSValue,
    base_map: JSValue,
    raw_map: JSValue,
    web_anim_keys: JSValue,
    has_base: bool,
}

fn gcsObjectKeys(ctx: *JSContext, global_obj: JSValue, obj: JSValue): JSValue {
    if (!gcsIsObj(obj)) return JS_NewArray(ctx);
    const obj_ctor = JS_GetPropertyStr(ctx, global_obj, "Object");
    defer JS_FreeValue(ctx, obj_ctor);
    const keys_fn = JS_GetPropertyStr(ctx, obj_ctor, "keys");
    defer JS_FreeValue(ctx, keys_fn);
    if (!JS_IsFunction(ctx, keys_fn)) return JS_NewArray(ctx);
    let args: [1]JSValue = [obj];
    const arr = JS_Call(ctx, keys_fn, obj_ctor, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(arr)) {
        gcsClearEx(ctx);
        return JS_NewArray(ctx);
    }
    return arr;
}

fn gcsNewSet(ctx: *JSContext, global_obj: JSValue): JSValue {
    const set_ctor = JS_GetPropertyStr(ctx, global_obj, "Set");
    defer JS_FreeValue(ctx, set_ctor);
    if (!JS_IsFunction(ctx, set_ctor)) return jsNull();
    let dummy: [1]JSValue = [jsUndefined()];
    const s = JS_CallConstructor(ctx, set_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
    if (jsIsException(s)) {
        gcsClearEx(ctx);
        return jsNull();
    }
    return s;
}

fn gcsSetAddVal(ctx: *JSContext, set_obj: JSValue, val: JSValue) {
    if (!gcsIsObj(set_obj)) return;
    const add_fn = JS_GetPropertyStr(ctx, set_obj, "add");
    defer JS_FreeValue(ctx, add_fn);
    if (!JS_IsFunction(ctx, add_fn)) return;
    let args: [1]JSValue = [val];
    const r = JS_Call(ctx, add_fn, set_obj, 1, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
    } else {
        JS_FreeValue(ctx, r);
    }
}

fn gcsHasCssAnimOrTransProps(ctx: *JSContext, map: JSValue): bool {
    return gcsMapHas(ctx, map, "transition-property") ||
        gcsMapHas(ctx, map, "transition-duration") ||
        gcsMapHas(ctx, map, "transition") ||
        gcsMapHas(ctx, map, "animation-name") ||
        gcsMapHas(ctx, map, "animation");
}

fn gcsIsSizingOnlyProp(k: []const u8): bool {
    return std.mem.eql(u8, k, "width") ||
        std.mem.eql(u8, k, "height") ||
        std.mem.eql(u8, k, "block-size") ||
        std.mem.eql(u8, k, "inline-size") ||
        std.mem.eql(u8, k, "min-width") ||
        std.mem.eql(u8, k, "max-width") ||
        std.mem.eql(u8, k, "min-height") ||
        std.mem.eql(u8, k, "max-height") ||
        std.mem.eql(u8, k, "min-block-size") ||
        std.mem.eql(u8, k, "max-block-size") ||
        std.mem.eql(u8, k, "min-inline-size") ||
        std.mem.eql(u8, k, "max-inline-size") ||
        std.mem.eql(u8, k, "flex-basis");
}

fn gcsIsFastSinglePart1Prop(k: []const u8): bool {
    return gcsIsSizingOnlyProp(k) || std.mem.eql(u8, k, "display");
}

fn gcsSizingPropNeedsMid(k: []const u8): bool {
    return std.mem.eql(u8, k, "min-width") ||
        std.mem.eql(u8, k, "max-width") ||
        std.mem.eql(u8, k, "min-height") ||
        std.mem.eql(u8, k, "max-height") ||
        std.mem.eql(u8, k, "flex-basis");
}

fn gcsSizingPropNeedsCsNorm(k: []const u8): bool {
    return std.mem.eql(u8, k, "min-width") ||
        std.mem.eql(u8, k, "max-width") ||
        std.mem.eql(u8, k, "min-height") ||
        std.mem.eql(u8, k, "max-height") ||
        std.mem.eql(u8, k, "min-block-size") ||
        std.mem.eql(u8, k, "max-block-size") ||
        std.mem.eql(u8, k, "min-inline-size") ||
        std.mem.eql(u8, k, "max-inline-size");
}

fn gcsHasLoadedAhemFamilies(ctx: *JSContext, global_obj: JSValue): bool {
    const tbl = JS_GetPropertyStr(ctx, global_obj, "__capsurf_loaded_ahem_families");
    const has_tbl = gcsIsObj(tbl);
    JS_FreeValue(ctx, tbl);
    return has_tbl;
}

fn gcsHasComplexTimingProp(ctx: *JSContext, alloc: std.mem.Allocator, raw_map: JSValue): bool {
    const time_props: [4][]const u8 = ["transition-delay", "transition-duration", "animation-delay", "animation-duration"];
    for (tk of time_props) {
        if (tv := gcsMapGetOpt(ctx, alloc, raw_map, tk)) {
            if (tv.len > 0) {
                if (gcsContainsAsciiCI(tv, "calc(") || gcsContainsAsciiCI(tv, "sign(") ||
                    gcsContainsAsciiCI(tv, "min(") || gcsContainsAsciiCI(tv, "max(") ||
                    gcsContainsAsciiCI(tv, "clamp(") || gcsContainsAsciiCI(tv, "ms")) {
                    return true;
                }
                if (std.mem.eql(u8, tk, "animation-duration") && gcsEqlCI(gcsTrim(tv), "auto")) {
                    return true;
                }
            }
        }
    }
    const tf_props: [2][]const u8 = ["transition-timing-function", "animation-timing-function"];
    for (tfk of tf_props) {
        if (tfv := gcsMapGetOpt(ctx, alloc, raw_map, tfk)) {
            if (tfv.len > 0) {
                if (gcsContainsAsciiCI(tfv, "calc(") || gcsContainsAsciiCI(tfv, "sign(") ||
                    gcsContainsAsciiCI(tfv, "step-start") || gcsContainsAsciiCI(tfv, "step-end")) {
                    return true;
                }
            }
        }
    }
    if (tp := gcsMapGetOpt(ctx, alloc, raw_map, "transition-property")) {
        if (std.mem.indexOfScalar(u8, tp, ',') != null) return true;
    }
    if (an := gcsMapGetOpt(ctx, alloc, raw_map, "animation-name")) {
        if (std.mem.indexOfAny(u8, an, "\"'()") != null) return true;
    }
    return false;
}

fn gcsApplySizingUsedValuesOnly(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    cmap: JSValue,
    jp: JSValue,
    needs_mid: bool,
    needs_cs_norm: bool,
) {
    const prev_active = JS_GetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl");
    * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl", JS_DupValue(ctx, element));

    const state_obj = JS_NewObject(ctx);
    let args: [4]JSValue = [element, cmap, jp, state_obj];

    const f1 = JS_GetPropertyStr(ctx, global_obj, "__capsurf_win_applyUsedValuesPart1");
    let done = false;
    if (JS_IsFunction(ctx, f1)) {
        const r1 = JS_Call(ctx, f1, global_obj, 4, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(r1)) {
            gcsClearEx(ctx);
        } else {
            done = JS_ToBool(ctx, r1) != 0;
            JS_FreeValue(ctx, r1);
        }
    }
    JS_FreeValue(ctx, f1);

    if (!done && needs_mid) {
        const fmid = JS_GetPropertyStr(ctx, global_obj, "__capsurf_win_applyUsedValuesMid");
        if (JS_IsFunction(ctx, fmid)) {
            const rmid = JS_Call(ctx, fmid, global_obj, 4, unsafe { @ptrCast(&args[0]) });
            if (jsIsException(rmid)) {
                gcsClearEx(ctx);
            } else {
                JS_FreeValue(ctx, rmid);
            }
        }
        JS_FreeValue(ctx, fmid);
    }

    if (!done && needs_cs_norm) {
        const norm_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_normalizeCssValue");
        if (JS_IsFunction(ctx, norm_fn)) {
            const cs_props: [8][]const u8 = [
                "min-width", "min-height", "max-width", "max-height",
                "min-block-size", "min-inline-size", "max-block-size", "max-inline-size",
            ];
            for (ck of cs_props) {
                if (cv_raw := gcsMapGetOpt(ctx, alloc, cmap, ck)) {
                    const cv = gcsTrim(cv_raw);
                    if (cv.len >= 12 && gcsStartsWithCI(cv, "calc-size(")) {
                        const jk = jsNewString(ctx, ck);
                        const jv = jsNewString(ctx, cv);
                        let nargs: [2]JSValue = [jk, jv];
                        const res = JS_Call(ctx, norm_fn, global_obj, 2, unsafe { @ptrCast(&nargs[0]) });
                        JS_FreeValue(ctx, jk);
                        JS_FreeValue(ctx, jv);
                        if (jsIsException(res)) {
                            gcsClearEx(ctx);
                        } else {
                            const ns = gcsToStr(ctx, alloc, res);
                            JS_FreeValue(ctx, res);
                            if (ns.len > 0) gcsMapSetStr(ctx, cmap, ck, ns);
                        }
                    }
                }
            }
        }
        JS_FreeValue(ctx, norm_fn);
    }

    JS_FreeValue(ctx, state_obj);
    * = JS_SetPropertyStr(ctx, global_obj, "__capsurf_activeComputedEl", prev_active);
}

fn gcsTryFastSingleSizingComputed(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    normalized_pseudo: []const u8,
    live_doc: JSValue,
    prop_kebab: []const u8,
): ([]const u8)? {
    if (!gcsIsFastSinglePart1Prop(prop_kebab)) return null;
    if (normalized_pseudo.len != 0) return null;
    if (!gcsIsObj(element) || gcsGetNodeType(ctx, element) != 1 || !gcsIsConnected(ctx, element)) return null;
    if (g_in_gcs_vp_dims) return null;
    if (gcsHasLoadedAhemFamilies(ctx, global_obj)) return null;
    if (gcsIsSvgElement(ctx, alloc, element)) return null;

    const cap_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_capturingBeforeChange");
    const is_capturing = JS_ToBool(ctx, cap_val) != 0;
    JS_FreeValue(ctx, cap_val);
    if (is_capturing) return null;

    const flush_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_flushPendingStyleChecks");
    if (JS_IsFunction(ctx, flush_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = JS_Call(ctx, flush_fn, global_obj, 0, unsafe { @ptrCast(&dummy[0]) });
        if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, flush_fn);

    const sync_at_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_syncAtProperties");
    if (JS_IsFunction(ctx, sync_at_fn)) {
        let sa: [1]JSValue = [live_doc];
        const r = JS_Call(ctx, sync_at_fn, global_obj, 1, unsafe { @ptrCast(&sa[0]) });
        if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, sync_at_fn);

    const jp = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, jp);
    let rc_args: [2]JSValue = [element, jp];
    const raw_map = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_collectRawComputedMap", "collectRawComputedMap", 2, unsafe { @ptrCast(&rc_args[0]) });
    defer JS_FreeValue(ctx, raw_map);
    if (!gcsIsObj(raw_map)) return null;

    if (gcsHasComplexTimingProp(ctx, alloc, raw_map)) return null;

    const anim_keys = JS_GetPropertyStr(ctx, raw_map, "_animatedKeys");
    defer JS_FreeValue(ctx, anim_keys);
    const has_anim_or_trans = gcsHasCssAnimOrTransProps(ctx, raw_map);
    const has_anim_state = gcsCheckAnimState(ctx, global_obj, element, "", true);
    const has_web_anim_keys = gcsIsObj(anim_keys) && gcsMapSize(ctx, anim_keys) > 0;
    const has_any_anim_work = has_anim_or_trans || has_anim_state || has_web_anim_keys;

    if (has_any_anim_work) {
        const var_tpls = JS_GetPropertyStr(ctx, raw_map, "_varTemplates");
        const has_var_tpls = gcsIsObj(var_tpls) && gcsMapSize(ctx, var_tpls) > 0;
        JS_FreeValue(ctx, var_tpls);
        if (has_var_tpls) return null;
    }

    const map = gcsNewMap(ctx, global_obj, raw_map);
    defer JS_FreeValue(ctx, map);
    if (!gcsIsObj(map)) return null;

    const raw_cmw = JS_GetPropertyStr(ctx, raw_map, "_calcMixWidth");
    if (JS_ToBool(ctx, raw_cmw) != 0) {
        * = JS_SetPropertyStr(ctx, map, "_calcMixWidth", jsTrue());
    }
    JS_FreeValue(ctx, raw_cmw);
    const raw_arw = JS_GetPropertyStr(ctx, raw_map, "_attrResolvedWidth");
    if (JS_ToBool(ctx, raw_arw) != 0) {
        * = JS_SetPropertyStr(ctx, map, "_attrResolvedWidth", jsTrue());
    }
    JS_FreeValue(ctx, raw_arw);

    const needs_mid = gcsSizingPropNeedsMid(prop_kebab);
    const needs_cs_norm = gcsSizingPropNeedsCsNorm(prop_kebab);
    gcsApplySizingUsedValuesOnly(ctx, alloc, global_obj, element, map, jp, needs_mid, needs_cs_norm);

    const is_sizing_used = std.mem.eql(u8, prop_kebab, "width") || std.mem.eql(u8, prop_kebab, "height") ||
        std.mem.eql(u8, prop_kebab, "inline-size") || std.mem.eql(u8, prop_kebab, "block-size");

    if (has_any_anim_work) {
        const pre_val = gcsMapGetOpt(ctx, alloc, map, prop_kebab);
        const pre_fs = gcsMapGetOpt(ctx, alloc, map, "font-size");
        const pre_lh = gcsMapGetOpt(ctx, alloc, map, "line-height");

        gcsSyncAnimStateAfterUsed(ctx, global_obj, element, map, "", raw_map);

        const post_fs = gcsMapGetOpt(ctx, alloc, map, "font-size");
        const post_lh = gcsMapGetOpt(ctx, alloc, map, "line-height");
        const fs_changed = (post_fs == null) != (pre_fs == null) || (post_fs != null && pre_fs != null && !std.mem.eql(u8, post_fs.?, pre_fs.?));
        const lh_changed = (post_lh == null) != (pre_lh == null) || (post_lh != null && pre_lh != null && !std.mem.eql(u8, post_lh.?, pre_lh.?));

        if (fs_changed || lh_changed) {
            const raw_v = gcsMapGetOpt(ctx, alloc, raw_map, prop_kebab);
            const cur_v = gcsMapGetOpt(ctx, alloc, map, prop_kebab);
            let font_rel_v: ([]const u8)? = null;
            if (rv := raw_v) {
                if (gcsHasFontRelativeUnit(rv)) font_rel_v = rv;
            }
            if (font_rel_v == null && fs_changed) {
                if (cv := cur_v) {
                    if (gcsHasFontRelativeUnit(cv)) font_rel_v = cv;
                }
            }
            if (frv := font_rel_v) {
                const same_pre = (cur_v == null && pre_val == null) || (cur_v != null && pre_val != null && std.mem.eql(u8, cur_v.?, pre_val.?));
                if (same_pre) {
                    const re_map = gcsNewMap(ctx, global_obj, jsNull());
                    defer JS_FreeValue(ctx, re_map);
                    gcsMapSetStr(ctx, re_map, prop_kebab, frv);
                    if (pfs := post_fs) { if (pfs.len > 0) gcsMapSetStr(ctx, re_map, "font-size", pfs); }
                    if (plh := post_lh) { if (plh.len > 0) gcsMapSetStr(ctx, re_map, "line-height", plh); }
                    const re_ctx_props: [5][]const u8 = ["display", "position", "box-sizing", "writing-mode", "interpolate-size"];
                    for (rk of re_ctx_props) {
                        if (rv2 := gcsMapGetOpt(ctx, alloc, map, rk)) gcsMapSetStr(ctx, re_map, rk, rv2);
                    }
                    gcsApplySizingUsedValuesOnly(ctx, alloc, global_obj, element, re_map, jp, needs_mid, needs_cs_norm);
                    if (uv := gcsMapGetOpt(ctx, alloc, re_map, prop_kebab)) {
                        gcsMapSetStr(ctx, map, prop_kebab, uv);
                    }
                }
            }
        }

        if (mv := gcsMapGetOpt(ctx, alloc, map, prop_kebab)) {
            const mv_trim = gcsTrim(mv);
            const is_intrinsic_kw = is_sizing_used &&
                (std.ascii.eqlIgnoreCase(mv_trim, "auto") ||
                 std.ascii.eqlIgnoreCase(mv_trim, "min-content") ||
                 std.ascii.eqlIgnoreCase(mv_trim, "max-content") ||
                 std.ascii.eqlIgnoreCase(mv_trim, "fit-content") ||
                 std.ascii.eqlIgnoreCase(mv_trim, "stretch"));
            const is_min_auto = (std.mem.eql(u8, prop_kebab, "min-width") ||
                std.mem.eql(u8, prop_kebab, "min-height") ||
                std.mem.eql(u8, prop_kebab, "min-inline-size") ||
                std.mem.eql(u8, prop_kebab, "min-block-size")) &&
                std.ascii.eqlIgnoreCase(mv_trim, "auto");
            const is_calc_size_used = (is_sizing_used || needs_cs_norm) && gcsContainsAsciiCI(mv, "calc-size(");
            const is_math = gcsContainsAsciiCI(mv, "calc(") || gcsContainsAsciiCI(mv, "sibling-") ||
                gcsContainsAsciiCI(mv, "min(") || gcsContainsAsciiCI(mv, "max(") ||
                gcsContainsAsciiCI(mv, "clamp(");
            if (is_math || is_calc_size_used || is_intrinsic_kw || is_min_auto) {
                const changed_by_anim = (pre_val == null) || !std.mem.eql(u8, mv, pre_val.?);
                const in_ak = gcsIsObj(anim_keys) && gcsMapHas(ctx, anim_keys, prop_kebab);
                let non_lazy_sizing = false;
                if (is_sizing_used && (is_calc_size_used || is_intrinsic_kw)) {
                    const lazy_prop = if (std.mem.eql(u8, prop_kebab, "width")) "_lazyWidth"
                        else if (std.mem.eql(u8, prop_kebab, "height")) "_lazyHeight"
                        else if (std.mem.eql(u8, prop_kebab, "block-size")) "_lazyBlockSize"
                        else "_lazyInlineSize";
                    const lf = JS_GetPropertyStr(ctx, map, lazy_prop);
                    const is_explicit_false = (lf.tag == JS_TAG_BOOL && JS_ToBool(ctx, lf) == 0);
                    JS_FreeValue(ctx, lf);
                    if (is_explicit_false) non_lazy_sizing = true;
                }
                if (changed_by_anim || in_ak || non_lazy_sizing) {
                    const anim_re_map = gcsNewMap(ctx, global_obj, jsNull());
                    defer JS_FreeValue(ctx, anim_re_map);
                    if (pfs := post_fs) { if (pfs.len > 0) gcsMapSetStr(ctx, anim_re_map, "font-size", pfs); }
                    if (plh := post_lh) { if (plh.len > 0) gcsMapSetStr(ctx, anim_re_map, "line-height", plh); }
                    const re_ctx_props: [5][]const u8 = ["display", "position", "box-sizing", "writing-mode", "interpolate-size"];
                    for (rk of re_ctx_props) {
                        if (rv2 := gcsMapGetOpt(ctx, alloc, map, rk)) gcsMapSetStr(ctx, anim_re_map, rk, rv2);
                    }
                    if (is_intrinsic_kw) {
                        const wrapped = std.fmt.allocPrint(alloc, "calc-size({s}, size)", .{mv_trim}) catch mv;
                        gcsMapSetStr(ctx, anim_re_map, prop_kebab, wrapped);
                    } else {
                        gcsMapSetStr(ctx, anim_re_map, prop_kebab, mv);
                    }
                    gcsApplySizingUsedValuesOnly(ctx, alloc, global_obj, element, anim_re_map, jp, needs_mid, needs_cs_norm);
                    if (uv := gcsMapGetOpt(ctx, alloc, anim_re_map, prop_kebab)) {
                        if (!is_intrinsic_kw || !gcsContainsAsciiCI(uv, "calc-size(")) {
                            gcsMapSetStr(ctx, map, prop_kebab, uv);
                            if (std.mem.eql(u8, prop_kebab, "width")) {
                                * = JS_SetPropertyStr(ctx, map, "_lazyWidth", jsFalse());
                            } else if (std.mem.eql(u8, prop_kebab, "height")) {
                                * = JS_SetPropertyStr(ctx, map, "_lazyHeight", jsFalse());
                            } else if (std.mem.eql(u8, prop_kebab, "block-size")) {
                                * = JS_SetPropertyStr(ctx, map, "_lazyBlockSize", jsFalse());
                            } else if (std.mem.eql(u8, prop_kebab, "inline-size")) {
                                * = JS_SetPropertyStr(ctx, map, "_lazyInlineSize", jsFalse());
                            }
                        }
                    }
                }
            }
        }
    } else if (is_sizing_used) {
        const lazy_prop = if (std.mem.eql(u8, prop_kebab, "width")) "_lazyWidth"
            else if (std.mem.eql(u8, prop_kebab, "height")) "_lazyHeight"
            else if (std.mem.eql(u8, prop_kebab, "block-size")) "_lazyBlockSize"
            else "_lazyInlineSize";
        const lf = JS_GetPropertyStr(ctx, map, lazy_prop);
        const is_explicit_false = (lf.tag == JS_TAG_BOOL && JS_ToBool(ctx, lf) == 0);
        JS_FreeValue(ctx, lf);
        if (is_explicit_false) {
            if (mv := gcsMapGetOpt(ctx, alloc, map, prop_kebab)) {
                const mv_trim = gcsTrim(mv);
                const is_intrinsic_kw = std.ascii.eqlIgnoreCase(mv_trim, "auto") ||
                    std.ascii.eqlIgnoreCase(mv_trim, "min-content") ||
                    std.ascii.eqlIgnoreCase(mv_trim, "max-content") ||
                    std.ascii.eqlIgnoreCase(mv_trim, "fit-content") ||
                    std.ascii.eqlIgnoreCase(mv_trim, "stretch");
                const is_calc_size_used = gcsContainsAsciiCI(mv, "calc-size(");
                if (is_calc_size_used || is_intrinsic_kw) {
                    const anim_re_map = gcsNewMap(ctx, global_obj, jsNull());
                    defer JS_FreeValue(ctx, anim_re_map);
                    const re_ctx_props: [7][]const u8 = ["font-size", "line-height", "display", "position", "box-sizing", "writing-mode", "interpolate-size"];
                    for (rk of re_ctx_props) {
                        if (rv2 := gcsMapGetOpt(ctx, alloc, map, rk)) gcsMapSetStr(ctx, anim_re_map, rk, rv2);
                    }
                    if (is_intrinsic_kw) {
                        const wrapped = std.fmt.allocPrint(alloc, "calc-size({s}, size)", .{mv_trim}) catch mv;
                        gcsMapSetStr(ctx, anim_re_map, prop_kebab, wrapped);
                    } else {
                        gcsMapSetStr(ctx, anim_re_map, prop_kebab, mv);
                    }
                    gcsApplySizingUsedValuesOnly(ctx, alloc, global_obj, element, anim_re_map, jp, false, false);
                    if (uv := gcsMapGetOpt(ctx, alloc, anim_re_map, prop_kebab)) {
                        if (!is_intrinsic_kw || !gcsContainsAsciiCI(uv, "calc-size(")) {
                            gcsMapSetStr(ctx, map, prop_kebab, uv);
                            * = JS_SetPropertyStr(ctx, map, lazy_prop, jsFalse());
                        }
                    }
                }
            }
        }
    }

    gcsApplyLazyDim(ctx, alloc, global_obj, element, map, prop_kebab);

    if (gcsMapHas(ctx, map, prop_kebab)) {
        if (cv := gcsMapGetOpt(ctx, alloc, map, prop_kebab)) {
            if (cv.len > 0) return cv;
        }
    }
    return gcsGetComputedDefaultValue(ctx, alloc, global_obj, element, map, "", prop_kebab);
}

fn gcsIsFastSizingLengthKey(k: []const u8): bool {
    if (gcsIsSizingOnlyProp(k)) return true;
    return std.mem.eql(u8, k, "display") ||
        std.mem.eql(u8, k, "position") ||
        std.mem.eql(u8, k, "box-sizing") ||
        std.mem.eql(u8, k, "writing-mode") ||
        std.mem.eql(u8, k, "direction") ||
        std.mem.eql(u8, k, "interpolate-size") ||
        std.mem.eql(u8, k, "font-size") ||
        std.mem.eql(u8, k, "line-height") ||
        std.mem.eql(u8, k, "transition-property") ||
        std.mem.eql(u8, k, "transition-duration") ||
        std.mem.eql(u8, k, "transition-delay") ||
        std.mem.eql(u8, k, "transition-timing-function") ||
        std.mem.eql(u8, k, "transition-behavior") ||
        std.mem.eql(u8, k, "animation-name") ||
        std.mem.eql(u8, k, "animation-duration") ||
        std.mem.eql(u8, k, "animation-delay") ||
        std.mem.eql(u8, k, "animation-timing-function") ||
        std.mem.eql(u8, k, "animation-composition") ||
        std.mem.eql(u8, k, "animation-fill-mode") ||
        std.mem.eql(u8, k, "animation-iteration-count") ||
        std.mem.eql(u8, k, "animation-direction") ||
        std.mem.eql(u8, k, "animation-play-state");
}

fn gcsTryFastSizingLengthSync(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    state_obj: JSValue,
): i32? {
    const st = gcsGetNativeState(state_obj) ?? return null;
    if (st.normalized_pseudo.len != 0) return null;

    const existing_cmap = JS_GetPropertyStr(ctx, state_obj, "cmap");
    const has_cmap = !gcsIsNullOrUndef(existing_cmap);
    JS_FreeValue(ctx, existing_cmap);
    if (has_cmap) return null;

    const existing_plist = JS_GetPropertyStr(ctx, state_obj, "plist");
    const has_plist = JS_IsArray(existing_plist);
    JS_FreeValue(ctx, existing_plist);
    if (has_plist) return null;

    const element = JS_GetPropertyStr(ctx, state_obj, "el");
    defer JS_FreeValue(ctx, element);
    const live_doc = JS_GetPropertyStr(ctx, state_obj, "doc");
    defer JS_FreeValue(ctx, live_doc);

    if (!gcsIsObj(element) || gcsGetNodeType(ctx, element) != 1 || !gcsIsConnected(ctx, element)) return null;
    if (g_in_gcs_vp_dims) return null;
    if (gcsHasLoadedAhemFamilies(ctx, global_obj)) return null;
    if (gcsIsSvgElement(ctx, alloc, element)) return null;

    const cap_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_capturingBeforeChange");
    const is_capturing = JS_ToBool(ctx, cap_val) != 0;
    JS_FreeValue(ctx, cap_val);

    if (!is_capturing) {
        const flush_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_flushPendingStyleChecks");
        if (JS_IsFunction(ctx, flush_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = JS_Call(ctx, flush_fn, global_obj, 0, unsafe { @ptrCast(&dummy[0]) });
            if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, flush_fn);
    }

    const sync_at_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_syncAtProperties");
    if (JS_IsFunction(ctx, sync_at_fn)) {
        let sa: [1]JSValue = [live_doc];
        const r = JS_Call(ctx, sync_at_fn, global_obj, 1, unsafe { @ptrCast(&sa[0]) });
        if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, sync_at_fn);

    const reg_props = JS_GetPropertyStr(ctx, global_obj, "__capsurf_registeredProperties");
    const has_reg = gcsIsObj(reg_props) && gcsMapSize(ctx, reg_props) > 0;
    JS_FreeValue(ctx, reg_props);
    if (has_reg) return null;

    const at_props = JS_GetPropertyStr(ctx, global_obj, "__capsurf_atProperties");
    const has_at = gcsIsObj(at_props) && gcsMapSize(ctx, at_props) > 0;
    JS_FreeValue(ctx, at_props);
    if (has_at) return null;

    const jp = jsNewString(ctx, "");
    defer JS_FreeValue(ctx, jp);
    let rc_args: [2]JSValue = [element, jp];
    const raw_map = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_collectRawComputedMap", "collectRawComputedMap", 2, unsafe { @ptrCast(&rc_args[0]) });
    defer JS_FreeValue(ctx, raw_map);
    if (!gcsIsObj(raw_map)) return null;

    const var_tpls = JS_GetPropertyStr(ctx, raw_map, "_varTemplates");
    const has_var_tpls = gcsIsObj(var_tpls) && gcsMapSize(ctx, var_tpls) > 0;
    JS_FreeValue(ctx, var_tpls);
    if (has_var_tpls) return null;

    if (gcsHasComplexTimingProp(ctx, alloc, raw_map)) return null;

    if (tp_raw := gcsMapGetOpt(ctx, alloc, raw_map, "transition-property")) {
        const tp = gcsToLowerAlloc(alloc, gcsTrim(tp_raw));
        if (tp.len > 0 && !std.mem.eql(u8, tp, "all") && !std.mem.eql(u8, tp, "none") && !gcsIsSizingOnlyProp(tp)) {
            return null;
        }
    }

    let needs_mid = false;
    let needs_cs_norm = false;
    const raw_keys = gcsArrayFromMapKeys(ctx, global_obj, raw_map);
    defer JS_FreeValue(ctx, raw_keys);
    const rk_len = gcsGetArrayLen(ctx, raw_keys);
    let rki: usize = 0;
    while (rki < rk_len) : (rki += 1) {
        const kv = JS_GetPropertyUint32(ctx, raw_keys, u32(rki));
        const ks = gcsToStr(ctx, alloc, kv);
        JS_FreeValue(ctx, kv);
        if (!gcsIsFastSizingLengthKey(ks)) return null;
        if (gcsSizingPropNeedsMid(ks)) needs_mid = true;
        if (gcsSizingPropNeedsCsNorm(ks)) needs_cs_norm = true;
    }

    const anim_keys = JS_GetPropertyStr(ctx, raw_map, "_animatedKeys");
    defer JS_FreeValue(ctx, anim_keys);
    const has_web_anim_keys = gcsIsObj(anim_keys) && gcsMapSize(ctx, anim_keys) > 0;
    if (has_web_anim_keys) {
        const akeys = gcsArrayFromMapKeys(ctx, global_obj, anim_keys);
        defer JS_FreeValue(ctx, akeys);
        const ak_len = gcsGetArrayLen(ctx, akeys);
        let aki: usize = 0;
        while (aki < ak_len) : (aki += 1) {
            const kv = JS_GetPropertyUint32(ctx, akeys, u32(aki));
            const ks = gcsToStr(ctx, alloc, kv);
            JS_FreeValue(ctx, kv);
            if (!gcsIsFastSizingLengthKey(ks)) return null;
            if (gcsSizingPropNeedsMid(ks)) needs_mid = true;
            if (gcsSizingPropNeedsCsNorm(ks)) needs_cs_norm = true;
        }
    }

    const map = gcsNewMap(ctx, global_obj, raw_map);
    defer JS_FreeValue(ctx, map);
    if (!gcsIsObj(map)) return null;

    const raw_cmw = JS_GetPropertyStr(ctx, raw_map, "_calcMixWidth");
    if (JS_ToBool(ctx, raw_cmw) != 0) {
        * = JS_SetPropertyStr(ctx, map, "_calcMixWidth", jsTrue());
    }
    JS_FreeValue(ctx, raw_cmw);
    const raw_arw = JS_GetPropertyStr(ctx, raw_map, "_attrResolvedWidth");
    if (JS_ToBool(ctx, raw_arw) != 0) {
        * = JS_SetPropertyStr(ctx, map, "_attrResolvedWidth", jsTrue());
    }
    JS_FreeValue(ctx, raw_arw);

    gcsApplySizingUsedValuesOnly(ctx, alloc, global_obj, element, map, jp, needs_mid, needs_cs_norm);

    const has_anim_or_trans = gcsHasCssAnimOrTransProps(ctx, raw_map);
    const has_anim_state = gcsCheckAnimState(ctx, global_obj, element, "", true);
    if (has_anim_or_trans || has_anim_state || has_web_anim_keys || is_capturing) {
        gcsSyncAnimStateAfterUsed(ctx, global_obj, element, map, "", raw_map);
    }

    let extra_keys: usize = 0;
    const mkeys = gcsArrayFromMapKeys(ctx, global_obj, map);
    defer JS_FreeValue(ctx, mkeys);
    const mk_len = gcsGetArrayLen(ctx, mkeys);
    let mki: usize = 0;
    while (mki < mk_len) : (mki += 1) {
        const kv = JS_GetPropertyUint32(ctx, mkeys, u32(mki));
        const ks = gcsToStr(ctx, alloc, kv);
        JS_FreeValue(ctx, kv);
        if (!isStandardComputedLonghand(ks)) extra_keys += 1;
    }
    return i32(STANDARD_COMPUTED_LONGHANDS.len + extra_keys);
}

fn gcsIsAnimFastPathBlockedProp(ks: []const u8): bool {
    if (ks.len == 0) return true;
    if (std.mem.startsWith(u8, ks, "--")) return true;
    if (std.mem.startsWith(u8, ks, "transition") || std.mem.startsWith(u8, ks, "animation")) return true;
    return std.mem.eql(u8, ks, "font-size") ||
        std.mem.eql(u8, ks, "line-height") ||
        std.mem.eql(u8, ks, "display") ||
        std.mem.eql(u8, ks, "position") ||
        std.mem.eql(u8, ks, "writing-mode") ||
        std.mem.eql(u8, ks, "direction") ||
        std.mem.eql(u8, ks, "box-sizing") ||
        std.mem.eql(u8, ks, "zoom") ||
        std.mem.eql(u8, ks, "color") ||
        std.mem.eql(u8, ks, "interpolate-size");
}

fn gcsCopyMapMetaFlags(ctx: *JSContext, dst: JSValue, src: JSValue) {
    let fi: usize = 0;
    while (fi < 6) : (fi += 1) {
        const fl = if (fi == 0) "_calcMixWidth"
            else if (fi == 1) "_attrResolvedWidth"
            else if (fi == 2) "_lazyWidth"
            else if (fi == 3) "_lazyHeight"
            else if (fi == 4) "_lazyBlockSize"
            else "_lazyInlineSize";
        const v = JS_GetPropertyStr(ctx, src, fl);
        if (v.tag != JS_TAG_UNDEFINED) {
            * = JS_SetPropertyStr(ctx, dst, fl, v);
        } else {
            JS_FreeValue(ctx, v);
        }
    }
}

fn gcsFinalizeLiveComputedMap(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    normalized_pseudo: []const u8,
    live_doc: JSValue,
    jp: JSValue,
    raw_map: JSValue,
    map: JSValue,
    pre_snapshot: JSValue,
    anim_keys: JSValue,
    has_any_anim_work: bool,
    run_anim_sync: bool,
) {
    const b_width_keys: [4][]const u8 = ["border-top-width", "border-right-width", "border-bottom-width", "border-left-width"];
    const b_style_keys: [4][]const u8 = ["border-top-style", "border-right-style", "border-bottom-style", "border-left-style"];

    if (has_any_anim_work && run_anim_sync) {
        gcsSyncAnimStateAfterUsed(ctx, global_obj, element, map, normalized_pseudo, raw_map);
    }

    let bi: usize = 0;
    while (bi < 4) : (bi += 1) {
        const bk = b_width_keys[bi];
        if (bv := gcsMapGetOpt(ctx, alloc, map, bk)) {
            if (bv.len > 0) {
                const prev_bv = if (gcsIsObj(pre_snapshot)) (gcsMapGetOpt(ctx, alloc, pre_snapshot, bk) ?? "") else bv;
                if (has_any_anim_work && !std.mem.eql(u8, bv, prev_bv)) {
                    const fs_str = gcsMapGetDef(ctx, alloc, map, "font-size", "16px");
                    const fs_px = gcsEvalCssLengthExpr(ctx, global_obj, fs_str, 16.0, 16.0) ?? 16.0;
                    if (px := gcsEvalCssLengthExpr(ctx, global_obj, bv, 0.0, fs_px)) {
                        const clamped = if (px > 0.0) px else 0.0;
                        const snapped: f64 = if (px > 0.0 && px < 1.0) 1.0 else @floor(clamped + 1.0e-3);
                        gcsMapSetStr(ctx, map, bk, gcsFormatCssPx(ctx, alloc, global_obj, snapped));
                    }
                } else {
                    const raw_bv = gcsMapGetOpt(ctx, alloc, raw_map, bk) ?? "";
                    let is_anim_bk = false;
                    if (gcsIsObj(anim_keys)) {
                        is_anim_bk = gcsMapHas(ctx, anim_keys, bk);
                    }
                    if (std.mem.eql(u8, bv, raw_bv) && !is_anim_bk) {
                        const bs = gcsToLowerAlloc(alloc, gcsTrim(gcsMapGetDef(ctx, alloc, map, b_style_keys[bi], "none")));
                        if (std.mem.eql(u8, bs, "none") || std.mem.eql(u8, bs, "hidden")) {
                            gcsMapSetStr(ctx, map, bk, "0px");
                        }
                    }
                }
            }
        }
    }

    if (has_any_anim_work && run_anim_sync) {
        const pos_after = gcsToLowerAlloc(alloc, gcsTrim(gcsMapGetDef(ctx, alloc, map, "position", "static")));
        if (std.mem.eql(u8, pos_after, "absolute") || std.mem.eql(u8, pos_after, "fixed")) {
            const anim_inset_props: [8][]const u8 = [
                "top", "right", "bottom", "left",
                "inset-block-start", "inset-block-end", "inset-inline-start", "inset-inline-end",
            ];
            let inset_re_map = jsNull();
            let has_inset_re = false;
            for (ik of anim_inset_props) {
                if (iv := gcsMapGetOpt(ctx, alloc, map, ik)) {
                    if (iv.len > 0 && !std.mem.eql(u8, iv, "auto") &&
                        (std.mem.indexOfScalar(u8, iv, '%') != null || gcsContainsAsciiCI(iv, "calc(")))
                    {
                        const prev_iv = gcsMapGetOpt(ctx, alloc, pre_snapshot, ik) ?? "";
                        if (!std.mem.eql(u8, iv, prev_iv)) {
                            if (!has_inset_re) {
                                inset_re_map = gcsNewMap(ctx, global_obj, jsNull());
                                gcsMapSetStr(ctx, inset_re_map, "position", pos_after);
                                if (dv := gcsMapGetOpt(ctx, alloc, map, "display")) gcsMapSetStr(ctx, inset_re_map, "display", dv);
                                if (fsv := gcsMapGetOpt(ctx, alloc, map, "font-size")) gcsMapSetStr(ctx, inset_re_map, "font-size", fsv);
                                if (lhv := gcsMapGetOpt(ctx, alloc, map, "line-height")) gcsMapSetStr(ctx, inset_re_map, "line-height", lhv);
                                has_inset_re = true;
                            }
                            gcsMapSetStr(ctx, inset_re_map, ik, iv);
                        }
                    }
                }
            }
            if (has_inset_re) {
                defer JS_FreeValue(ctx, inset_re_map);
                let ap_inset_args: [3]JSValue = [element, inset_re_map, jp];
                const ap_inset_r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_applyUsedValuesToComputedMap", "applyUsedValuesToComputedMap", 3, unsafe { @ptrCast(&ap_inset_args[0]) });
                JS_FreeValue(ctx, ap_inset_r);
                for (ik of anim_inset_props) {
                    if (rv := gcsMapGetOpt(ctx, alloc, inset_re_map, ik)) {
                        if (rv.len > 0) gcsMapSetStr(ctx, map, ik, rv);
                    }
                }
            }
        }
    }

    const post_lh = gcsMapGetOpt(ctx, alloc, map, "line-height");
    const post_fs = gcsMapGetOpt(ctx, alloc, map, "font-size");

    if (has_any_anim_work && run_anim_sync) {
        const pre_lh = gcsMapGetOpt(ctx, alloc, pre_snapshot, "line-height");
        const pre_fs = gcsMapGetOpt(ctx, alloc, pre_snapshot, "font-size");

        let custom_prop_changed = false;
        const map_keys = gcsArrayFromMapKeys(ctx, global_obj, map);
        defer JS_FreeValue(ctx, map_keys);
        const mk_len = gcsGetArrayLen(ctx, map_keys);
        let mki: usize = 0;
        while (mki < mk_len) : (mki += 1) {
            const kv = JS_GetPropertyUint32(ctx, map_keys, u32(mki));
            const ks = gcsToStr(ctx, alloc, kv);
            JS_FreeValue(ctx, kv);
            if (std.mem.startsWith(u8, ks, "--")) {
                const mv = gcsMapGetOpt(ctx, alloc, map, ks);
                const pv = gcsMapGetOpt(ctx, alloc, pre_snapshot, ks);
                if ((mv == null) != (pv == null) || (mv != null && pv != null && !std.mem.eql(u8, mv.?, pv.?))) {
                    custom_prop_changed = true;
                    break;
                }
            }
        }

        const lh_changed = (post_lh == null) != (pre_lh == null) || (post_lh != null && pre_lh != null && !std.mem.eql(u8, post_lh.?, pre_lh.?));
        const fs_changed = (post_fs == null) != (pre_fs == null) || (post_fs != null && pre_fs != null && !std.mem.eql(u8, post_fs.?, pre_fs.?));

        if (lh_changed || fs_changed || custom_prop_changed) {
            const re_map = gcsNewMap(ctx, global_obj, jsNull());
            defer JS_FreeValue(ctx, re_map);

            const raw_keys = gcsArrayFromMapKeys(ctx, global_obj, raw_map);
            defer JS_FreeValue(ctx, raw_keys);
            const rk_len = gcsGetArrayLen(ctx, raw_keys);
            let rki: usize = 0;
            while (rki < rk_len) : (rki += 1) {
                const kv = JS_GetPropertyUint32(ctx, raw_keys, u32(rki));
                const ks = gcsToStr(ctx, alloc, kv);
                JS_FreeValue(ctx, kv);
                if (!std.mem.eql(u8, ks, "line-height") && !std.mem.eql(u8, ks, "font-size")) {
                    if (rv := gcsMapGetOpt(ctx, alloc, raw_map, ks)) {
                        if (gcsHasFontRelativeUnit(rv) || (custom_prop_changed && std.mem.indexOf(u8, rv, "var(") != null)) {
                            gcsMapSetStr(ctx, re_map, ks, rv);
                        }
                    }
                }
            }

            if (fs_changed) {
                mki = 0;
                while (mki < mk_len) : (mki += 1) {
                    const kv = JS_GetPropertyUint32(ctx, map_keys, u32(mki));
                    const ks = gcsToStr(ctx, alloc, kv);
                    JS_FreeValue(ctx, kv);
                    if (!std.mem.eql(u8, ks, "line-height") && !std.mem.eql(u8, ks, "font-size") && !std.mem.startsWith(u8, ks, "--")) {
                        if (mv := gcsMapGetOpt(ctx, alloc, map, ks)) {
                            if (gcsHasFontRelativeUnit(mv)) {
                                gcsMapSetStr(ctx, re_map, ks, mv);
                            }
                        }
                    }
                }
            }

            const var_tpls = JS_GetPropertyStr(ctx, raw_map, "_varTemplates");
            defer JS_FreeValue(ctx, var_tpls);
            if (custom_prop_changed && gcsIsObj(var_tpls)) {
                const vt_keys = gcsArrayFromMapKeys(ctx, global_obj, var_tpls);
                defer JS_FreeValue(ctx, vt_keys);
                const vtk_len = gcsGetArrayLen(ctx, vt_keys);
                let vti: usize = 0;
                while (vti < vtk_len) : (vti += 1) {
                    const kv = JS_GetPropertyUint32(ctx, vt_keys, u32(vti));
                    const ks = gcsToStr(ctx, alloc, kv);
                    JS_FreeValue(ctx, kv);
                    if (!std.mem.eql(u8, ks, "line-height") && !std.mem.eql(u8, ks, "font-size")) {
                        if (tv := gcsMapGetOpt(ctx, alloc, var_tpls, ks)) {
                            gcsMapSetStr(ctx, re_map, ks, tv);
                        }
                    }
                }
            }

            if (gcsMapSize(ctx, re_map) > 0) {
                if (pfs := post_fs) { if (pfs.len > 0) gcsMapSetStr(ctx, re_map, "font-size", pfs); }
                if (plh := post_lh) { if (plh.len > 0) gcsMapSetStr(ctx, re_map, "line-height", plh); }
                if (gcsMapHas(ctx, map, "display")) {
                    if (dv := gcsMapGetOpt(ctx, alloc, map, "display")) {
                        gcsMapSetStr(ctx, re_map, "display", dv);
                    }
                }
                if (custom_prop_changed) {
                    mki = 0;
                    while (mki < mk_len) : (mki += 1) {
                        const kv = JS_GetPropertyUint32(ctx, map_keys, u32(mki));
                        const ks = gcsToStr(ctx, alloc, kv);
                        JS_FreeValue(ctx, kv);
                        if (std.mem.startsWith(u8, ks, "--")) {
                            const in_vt = gcsIsObj(var_tpls) && gcsMapHas(ctx, var_tpls, ks);
                            const in_ak = gcsIsObj(anim_keys) && gcsMapHas(ctx, anim_keys, ks);
                            if (!(in_vt && !in_ak)) {
                                if (mv := gcsMapGetOpt(ctx, alloc, map, ks)) {
                                    gcsMapSetStr(ctx, re_map, ks, mv);
                                }
                            }
                        }
                    }
                    if (gcsIsObj(element)) {
                        * = JS_SetPropertyStr(ctx, re_map, "_element", JS_DupValue(ctx, element));
                    }
                    const raw_taint = JS_GetPropertyStr(ctx, raw_map, "_attrTaintedProps");
                    if (JS_IsArray(raw_taint)) {
                        * = JS_SetPropertyStr(ctx, re_map, "_attrTaintedProps", raw_taint);
                    } else {
                        JS_FreeValue(ctx, raw_taint);
                    }
                    let rv_args: [1]JSValue = [re_map];
                    const rv_r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_resolveVarsInMap", "resolveVarsInMap", 1, unsafe { @ptrCast(&rv_args[0]) });
                    JS_FreeValue(ctx, rv_r);
                    * = JS_SetPropertyStr(ctx, re_map, "_element", jsUndefined());
                    if (gcsIsObj(var_tpls)) {
                        const vt_keys2 = gcsArrayFromMapKeys(ctx, global_obj, var_tpls);
                        defer JS_FreeValue(ctx, vt_keys2);
                        const vtk_len2 = gcsGetArrayLen(ctx, vt_keys2);
                        let vti2: usize = 0;
                        while (vti2 < vtk_len2) : (vti2 += 1) {
                            const kv2 = JS_GetPropertyUint32(ctx, vt_keys2, u32(vti2));
                            const ks2 = gcsToStr(ctx, alloc, kv2);
                            JS_FreeValue(ctx, kv2);
                            if (!std.mem.eql(u8, ks2, "line-height") && !std.mem.eql(u8, ks2, "font-size") && !std.mem.startsWith(u8, ks2, "--")) {
                                if (!gcsMapHas(ctx, re_map, ks2) && gcsMapHas(ctx, map, ks2)) {
                                    const mv2 = gcsMapGetOpt(ctx, alloc, map, ks2);
                                    const pv2 = gcsMapGetOpt(ctx, alloc, pre_snapshot, ks2);
                                    const same_pre2 = (mv2 == null && pv2 == null) || (mv2 != null && pv2 != null && std.mem.eql(u8, mv2.?, pv2.?));
                                    if (same_pre2) {
                                        gcsMapDelete(ctx, map, ks2);
                                    }
                                }
                            }
                        }
                    }
                }
                let ap2_args: [3]JSValue = [element, re_map, jp];
                const ap2_r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_applyUsedValuesToComputedMap", "applyUsedValuesToComputedMap", 3, unsafe { @ptrCast(&ap2_args[0]) });
                JS_FreeValue(ctx, ap2_r);

                const re_keys = gcsArrayFromMapKeys(ctx, global_obj, re_map);
                defer JS_FreeValue(ctx, re_keys);
                const rek_len = gcsGetArrayLen(ctx, re_keys);
                let rki2: usize = 0;
                while (rki2 < rek_len) : (rki2 += 1) {
                    const kv = JS_GetPropertyUint32(ctx, re_keys, u32(rki2));
                    const ks = gcsToStr(ctx, alloc, kv);
                    JS_FreeValue(ctx, kv);
                    if (std.mem.eql(u8, ks, "font-size") || std.mem.eql(u8, ks, "line-height") || std.mem.eql(u8, ks, "display")) continue;
                    const rv = gcsMapGetOpt(ctx, alloc, re_map, ks) ?? "";
                    const mv = gcsMapGetOpt(ctx, alloc, map, ks);
                    const pv = gcsMapGetOpt(ctx, alloc, pre_snapshot, ks);
                    const same_pre = (mv == null && pv == null) || (mv != null && pv != null && std.mem.eql(u8, mv.?, pv.?));
                    if (std.mem.startsWith(u8, ks, "--")) {
                        const in_ak = gcsIsObj(anim_keys) && gcsMapHas(ctx, anim_keys, ks);
                        if (!in_ak && same_pre) {
                            gcsMapSetStr(ctx, map, ks, rv);
                        }
                    } else if (same_pre) {
                        gcsMapSetStr(ctx, map, ks, rv);
                    }
                }

                if (fs_changed) {
                    const post_fs_px = gcsEvalCssLengthExpr(ctx, global_obj, post_fs ?? "16px", 16.0, 16.0) ?? 16.0;
                    const dim_keys: [4][]const u8 = ["width", "height", "inline-size", "block-size"];
                    for (dk of dim_keys) {
                        if (dv := gcsMapGetOpt(ctx, alloc, map, dk)) {
                            if (gcsHasFontRelativeUnit(dv)) {
                                if (px := gcsEvalCssLengthExpr(ctx, global_obj, dv, 0.0, post_fs_px)) {
                                    gcsMapSetStr(ctx, map, dk, gcsFormatCssPx(ctx, alloc, global_obj, px));
                                }
                            }
                        }
                    }
                }
            }
        }

        const anim_re_map = gcsNewMap(ctx, global_obj, jsNull());
        defer JS_FreeValue(ctx, anim_re_map);
        let pre_used_cs_map = jsNull();
        defer JS_FreeValue(ctx, pre_used_cs_map);
        let anim_re_keys = ManagedVec<[]const u8>.init(alloc);
        let anim_re_wrapped = ManagedVec<bool>.init(alloc);
        let mki_anim: usize = 0;
        while (mki_anim < mk_len) : (mki_anim += 1) {
            const kv = JS_GetPropertyUint32(ctx, map_keys, u32(mki_anim));
            const ks = gcsToStr(ctx, alloc, kv);
            JS_FreeValue(ctx, kv);
            if (ks.len == 0) continue;
            const mv_opt = gcsMapGetOpt(ctx, alloc, map, ks);
            if (mv_opt == null) continue;
            const mv = mv_opt.?;
            const is_sizing_used = std.mem.eql(u8, ks, "width") || std.mem.eql(u8, ks, "height") ||
                std.mem.eql(u8, ks, "inline-size") || std.mem.eql(u8, ks, "block-size");
            const is_minmax_sizing = std.mem.eql(u8, ks, "min-width") || std.mem.eql(u8, ks, "max-width") ||
                std.mem.eql(u8, ks, "min-height") || std.mem.eql(u8, ks, "max-height") ||
                std.mem.eql(u8, ks, "min-inline-size") || std.mem.eql(u8, ks, "max-inline-size") ||
                std.mem.eql(u8, ks, "min-block-size") || std.mem.eql(u8, ks, "max-block-size");
            const mv_trim = gcsTrim(mv);
            const is_intrinsic_kw = is_sizing_used &&
                (std.ascii.eqlIgnoreCase(mv_trim, "auto") ||
                 std.ascii.eqlIgnoreCase(mv_trim, "min-content") ||
                 std.ascii.eqlIgnoreCase(mv_trim, "max-content") ||
                 std.ascii.eqlIgnoreCase(mv_trim, "fit-content") ||
                 std.ascii.eqlIgnoreCase(mv_trim, "stretch"));
            const is_min_auto = (std.mem.eql(u8, ks, "min-width") ||
                std.mem.eql(u8, ks, "min-height") ||
                std.mem.eql(u8, ks, "min-inline-size") ||
                std.mem.eql(u8, ks, "min-block-size")) &&
                std.ascii.eqlIgnoreCase(mv_trim, "auto");
            const is_calc_size_used = (is_sizing_used || is_minmax_sizing) && gcsContainsAsciiCI(mv, "calc-size(");
            const is_math_or_shape = gcsContainsAsciiCI(mv, "calc(") || gcsContainsAsciiCI(mv, "sibling-") ||
                gcsContainsAsciiCI(mv, "min(") || gcsContainsAsciiCI(mv, "max(") ||
                gcsContainsAsciiCI(mv, "clamp(") ||
                ((std.mem.eql(u8, ks, "clip-path") || std.mem.eql(u8, ks, "shape-outside")) && gcsContainsAsciiCI(mv, "round "));
            if (!is_math_or_shape && !is_calc_size_used && !is_intrinsic_kw && !is_min_auto) continue;
            const pv_opt = gcsMapGetOpt(ctx, alloc, pre_snapshot, ks);
            const changed_by_anim = (pv_opt == null) || !std.mem.eql(u8, mv, pv_opt.?);
            const in_ak = gcsIsObj(anim_keys) && gcsMapHas(ctx, anim_keys, ks);
            let non_lazy_sizing = false;
            if (is_sizing_used && (is_calc_size_used || is_intrinsic_kw)) {
                const lazy_prop = if (std.mem.eql(u8, ks, "width")) "_lazyWidth"
                    else if (std.mem.eql(u8, ks, "height")) "_lazyHeight"
                    else if (std.mem.eql(u8, ks, "block-size")) "_lazyBlockSize"
                    else "_lazyInlineSize";
                const lf = JS_GetPropertyStr(ctx, map, lazy_prop);
                const is_explicit_false = (lf.tag == JS_TAG_BOOL && JS_ToBool(ctx, lf) == 0);
                JS_FreeValue(ctx, lf);
                if (is_explicit_false) non_lazy_sizing = true;
            }
            if (changed_by_anim || in_ak || non_lazy_sizing) {
                if (is_intrinsic_kw) {
                    const wrapped = std.fmt.allocPrint(alloc, "calc-size({s}, size)", .{mv_trim}) catch mv;
                    gcsMapSetStr(ctx, anim_re_map, ks, wrapped);
                    * = anim_re_keys.push(ks) catch {};
                    * = anim_re_wrapped.push(true) catch {};
                } else {
                    if (is_calc_size_used) {
                        if (gcsIsNullOrUndef(pre_used_cs_map)) {
                            pre_used_cs_map = gcsNewMap(ctx, global_obj, jsNull());
                        }
                        gcsMapSetStr(ctx, pre_used_cs_map, ks, mv);
                    }
                    gcsMapSetStr(ctx, anim_re_map, ks, mv);
                    * = anim_re_keys.push(ks) catch {};
                    * = anim_re_wrapped.push(false) catch {};
                }
            }
        }
        if (anim_re_keys.items.len > 0) {
            if (pfs := post_fs) { if (pfs.len > 0) gcsMapSetStr(ctx, anim_re_map, "font-size", pfs); }
            if (plh := post_lh) { if (plh.len > 0) gcsMapSetStr(ctx, anim_re_map, "line-height", plh); }
            if (gcsMapHas(ctx, map, "display")) {
                if (dv := gcsMapGetOpt(ctx, alloc, map, "display")) {
                    gcsMapSetStr(ctx, anim_re_map, "display", dv);
                }
            }
            let all_sizing_only = !gcsHasLoadedAhemFamilies(ctx, global_obj);
            let any_needs_mid = false;
            let any_needs_cs_norm = false;
            if (all_sizing_only) {
                let aki: usize = 0;
                while (aki < anim_re_keys.items.len) : (aki += 1) {
                    const ks_chk = anim_re_keys.items[aki];
                    if (!gcsIsSizingOnlyProp(ks_chk)) {
                        all_sizing_only = false;
                        break;
                    }
                    if (gcsSizingPropNeedsMid(ks_chk)) any_needs_mid = true;
                    if (gcsSizingPropNeedsCsNorm(ks_chk)) any_needs_cs_norm = true;
                }
            }
            if (all_sizing_only) {
                gcsApplySizingUsedValuesOnly(ctx, alloc, global_obj, element, anim_re_map, jp, any_needs_mid, any_needs_cs_norm);
            } else {
                let ap3_args: [3]JSValue = [element, anim_re_map, jp];
                const ap3_r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_applyUsedValuesToComputedMap", "applyUsedValuesToComputedMap", 3, unsafe { @ptrCast(&ap3_args[0]) });
                JS_FreeValue(ctx, ap3_r);
            }
            if (!gcsIsNullOrUndef(pre_used_cs_map)) {
                * = JS_SetPropertyStr(ctx, map, "_preUsedCalcSize", JS_DupValue(ctx, pre_used_cs_map));
            }
            let ari: usize = 0;
            while (ari < anim_re_keys.items.len) : (ari += 1) {
                const ks = anim_re_keys.items[ari];
                const was_wrapped = anim_re_wrapped.items[ari];
                if (uv := gcsMapGetOpt(ctx, alloc, anim_re_map, ks)) {
                    if (!was_wrapped || !gcsContainsAsciiCI(uv, "calc-size(")) {
                        gcsMapSetStr(ctx, map, ks, uv);
                        if (std.mem.eql(u8, ks, "width")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyWidth", jsFalse());
                        } else if (std.mem.eql(u8, ks, "height")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyHeight", jsFalse());
                        } else if (std.mem.eql(u8, ks, "block-size")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyBlockSize", jsFalse());
                        } else if (std.mem.eql(u8, ks, "inline-size")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyInlineSize", jsFalse());
                        }
                    }
                }
            }
        }
    } else if (!has_any_anim_work) {
        // Static fast path: only 4 sizing properties can trigger non_lazy_sizing without animations
        const sizing_keys: [4][]const u8 = ["width", "height", "inline-size", "block-size"];
        let anim_re_map = jsNull();
        let pre_used_cs_map = jsNull();
        defer JS_FreeValue(ctx, anim_re_map);
        defer JS_FreeValue(ctx, pre_used_cs_map);
        let anim_re_keys = ManagedVec<[]const u8>.init(alloc);
        let anim_re_wrapped = ManagedVec<bool>.init(alloc);
        let si_nl: usize = 0;
        while (si_nl < 4) : (si_nl += 1) {
            const lazy_prop = if (si_nl == 0) "_lazyWidth"
                else if (si_nl == 1) "_lazyHeight"
                else if (si_nl == 2) "_lazyInlineSize"
                else "_lazyBlockSize";
            const lf = JS_GetPropertyStr(ctx, map, lazy_prop);
            const is_explicit_false = (lf.tag == JS_TAG_BOOL && JS_ToBool(ctx, lf) == 0);
            JS_FreeValue(ctx, lf);
            if (!is_explicit_false) continue;
            const ks = sizing_keys[si_nl];
            const mv_opt = gcsMapGetOpt(ctx, alloc, map, ks);
            if (mv_opt == null) continue;
            const mv = mv_opt.?;
            const mv_trim = gcsTrim(mv);
            const is_intrinsic_kw = std.ascii.eqlIgnoreCase(mv_trim, "auto") ||
                std.ascii.eqlIgnoreCase(mv_trim, "min-content") ||
                std.ascii.eqlIgnoreCase(mv_trim, "max-content") ||
                std.ascii.eqlIgnoreCase(mv_trim, "fit-content") ||
                std.ascii.eqlIgnoreCase(mv_trim, "stretch");
            const is_calc_size_used = gcsContainsAsciiCI(mv, "calc-size(");
            if (!is_calc_size_used && !is_intrinsic_kw) continue;
            if (gcsIsNullOrUndef(anim_re_map)) {
                anim_re_map = gcsNewMap(ctx, global_obj, jsNull());
            }
            if (is_intrinsic_kw) {
                const wrapped = std.fmt.allocPrint(alloc, "calc-size({s}, size)", .{mv_trim}) catch mv;
                gcsMapSetStr(ctx, anim_re_map, ks, wrapped);
                * = anim_re_keys.push(ks) catch {};
                * = anim_re_wrapped.push(true) catch {};
            } else {
                if (gcsIsNullOrUndef(pre_used_cs_map)) {
                    pre_used_cs_map = gcsNewMap(ctx, global_obj, jsNull());
                }
                gcsMapSetStr(ctx, pre_used_cs_map, ks, mv);
                gcsMapSetStr(ctx, anim_re_map, ks, mv);
                * = anim_re_keys.push(ks) catch {};
                * = anim_re_wrapped.push(false) catch {};
            }
        }
        if (anim_re_keys.items.len > 0) {
            if (pfs := post_fs) { if (pfs.len > 0) gcsMapSetStr(ctx, anim_re_map, "font-size", pfs); }
            if (plh := post_lh) { if (plh.len > 0) gcsMapSetStr(ctx, anim_re_map, "line-height", plh); }
            if (gcsMapHas(ctx, map, "display")) {
                if (dv := gcsMapGetOpt(ctx, alloc, map, "display")) {
                    gcsMapSetStr(ctx, anim_re_map, "display", dv);
                }
            }
            let all_sizing_only = !gcsHasLoadedAhemFamilies(ctx, global_obj);
            let any_needs_mid = false;
            let any_needs_cs_norm = false;
            if (all_sizing_only) {
                let aki: usize = 0;
                while (aki < anim_re_keys.items.len) : (aki += 1) {
                    const ks_chk = anim_re_keys.items[aki];
                    if (!gcsIsSizingOnlyProp(ks_chk)) {
                        all_sizing_only = false;
                        break;
                    }
                    if (gcsSizingPropNeedsMid(ks_chk)) any_needs_mid = true;
                    if (gcsSizingPropNeedsCsNorm(ks_chk)) any_needs_cs_norm = true;
                }
            }
            if (all_sizing_only) {
                gcsApplySizingUsedValuesOnly(ctx, alloc, global_obj, element, anim_re_map, jp, any_needs_mid, any_needs_cs_norm);
            } else {
                let ap3_args: [3]JSValue = [element, anim_re_map, jp];
                const ap3_r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_applyUsedValuesToComputedMap", "applyUsedValuesToComputedMap", 3, unsafe { @ptrCast(&ap3_args[0]) });
                JS_FreeValue(ctx, ap3_r);
            }
            if (!gcsIsNullOrUndef(pre_used_cs_map)) {
                * = JS_SetPropertyStr(ctx, map, "_preUsedCalcSize", JS_DupValue(ctx, pre_used_cs_map));
            }
            let ari: usize = 0;
            while (ari < anim_re_keys.items.len) : (ari += 1) {
                const ks = anim_re_keys.items[ari];
                const was_wrapped = anim_re_wrapped.items[ari];
                if (uv := gcsMapGetOpt(ctx, alloc, anim_re_map, ks)) {
                    if (!was_wrapped || !gcsContainsAsciiCI(uv, "calc-size(")) {
                        gcsMapSetStr(ctx, map, ks, uv);
                        if (std.mem.eql(u8, ks, "width")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyWidth", jsFalse());
                        } else if (std.mem.eql(u8, ks, "height")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyHeight", jsFalse());
                        } else if (std.mem.eql(u8, ks, "block-size")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyBlockSize", jsFalse());
                        } else if (std.mem.eql(u8, ks, "inline-size")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyInlineSize", jsFalse());
                        }
                    }
                }
            }
        }
    }

    const rel_url_props: [7][]const u8 = [
        "background-image",
        "mask-image",
        "list-style-image",
        "border-image-source",
        "cursor",
        "shape-outside",
        "clip-path",
    ];
    let rel_base_href: []const u8 = "";
    let rel_base_computed = false;
    for (rup of rel_url_props) {
        if (cur_u := gcsMapGetOpt(ctx, alloc, map, rup)) {
            if (gcsHasRelativeUrlCall(cur_u)) {
                if (!rel_base_computed) {
                    rel_base_computed = true;
                    rel_base_href = gcsResolveUrlBaseHref(ctx, alloc, global_obj, live_doc, element, raw_map);
                }
                if (rel_base_href.len > 0) {
                    let next_u: []const u8 = "";
                    const res_url_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_resolveUrlsInCssText");
                    defer JS_FreeValue(ctx, res_url_fn);
                    if (JS_IsFunction(ctx, res_url_fn)) {
                        const j_cur = jsNewString(ctx, cur_u);
                        const j_base = jsNewString(ctx, rel_base_href);
                        defer JS_FreeValue(ctx, j_cur);
                        defer JS_FreeValue(ctx, j_base);
                        let u_args: [2]JSValue = [j_cur, j_base];
                        const u_res = JS_Call(ctx, res_url_fn, global_obj, 2, unsafe { @ptrCast(&u_args[0]) });
                        if (jsIsException(u_res)) {
                            gcsClearEx(ctx);
                        } else {
                            defer JS_FreeValue(ctx, u_res);
                            if (resolved_s := gcsToStrOpt(ctx, alloc, u_res)) {
                                if (resolved_s.len > 0 && !std.mem.eql(u8, resolved_s, cur_u)) {
                                    next_u = resolved_s;
                                }
                            }
                        }
                    }
                    if (next_u.len == 0) {
                        const fb_u = gcsResolveUrlsDirect(ctx, alloc, global_obj, cur_u, rel_base_href);
                        if (fb_u.len > 0 && !std.mem.eql(u8, fb_u, cur_u)) {
                            next_u = fb_u;
                        }
                    }
                    if (next_u.len > 0) {
                        gcsMapSetStr(ctx, map, rup, next_u);
                    }
                }
            }
        }
    }
    gcsFixSubgridComputedAxes(ctx, alloc, global_obj, element, raw_map, map);
}

fn gcsTryFastAnimRefresh(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    normalized_pseudo: []const u8,
    live_doc: JSValue,
    base_entry: JSValue,
): JSValue {
    const base_map = JS_GetPropertyStr(ctx, base_entry, "baseMap");
    defer JS_FreeValue(ctx, base_map);
    const raw_map = JS_GetPropertyStr(ctx, base_entry, "rawMap");
    defer JS_FreeValue(ctx, raw_map);
    const prev_web_anim_keys = JS_GetPropertyStr(ctx, base_entry, "webAnimKeys");
    defer JS_FreeValue(ctx, prev_web_anim_keys);
    if (!gcsIsObj(base_map) || !gcsIsObj(raw_map)) return jsNull();

    const cap_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_capturingBeforeChange");
    const is_capturing = JS_ToBool(ctx, cap_val) != 0;
    JS_FreeValue(ctx, cap_val);
    if (is_capturing) return jsNull();

    const flush_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_flushPendingStyleChecks");
    if (JS_IsFunction(ctx, flush_fn)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const r = JS_Call(ctx, flush_fn, global_obj, 0, unsafe { @ptrCast(&dummy[0]) });
        if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, flush_fn);

    const sync_at_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_syncAtProperties");
    if (JS_IsFunction(ctx, sync_at_fn)) {
        let sa: [1]JSValue = [live_doc];
        const r = JS_Call(ctx, sync_at_fn, global_obj, 1, unsafe { @ptrCast(&sa[0]) });
        if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, sync_at_fn);

    const jp = jsNewString(ctx, normalized_pseudo);
    defer JS_FreeValue(ctx, jp);

    // Sample current Web Animations values for this element
    let anim_styles = jsNull();
    const get_anim_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_getAnimatedStyles");
    defer JS_FreeValue(ctx, get_anim_fn);
    if (JS_IsFunction(ctx, get_anim_fn)) {
        let ga_args: [3]JSValue = [element, jp, base_map];
        const r = JS_Call(ctx, get_anim_fn, global_obj, 3, unsafe { @ptrCast(&ga_args[0]) });
        if (jsIsException(r)) {
            gcsClearEx(ctx);
        } else {
            anim_styles = r;
        }
    }
    defer JS_FreeValue(ctx, anim_styles);

    let anim_style_keys = jsNull();
    let wa_key_len: usize = 0;
    if (gcsIsObj(anim_styles)) {
        anim_style_keys = gcsObjectKeys(ctx, global_obj, anim_styles);
        wa_key_len = gcsGetArrayLen(ctx, anim_style_keys);
    }
    defer JS_FreeValue(ctx, anim_style_keys);

    // Safety guard 1: every previously Web-Animation-overridden key must still be overridden now
    // (otherwise we need full static rebuild to restore its base value).
    if (gcsIsObj(prev_web_anim_keys) && gcsMapSize(ctx, prev_web_anim_keys) > 0) {
        if (wa_key_len == 0) return jsNull();
        const prev_keys = gcsArrayFromMapKeys(ctx, global_obj, prev_web_anim_keys);
        defer JS_FreeValue(ctx, prev_keys);
        const pk_len = gcsGetArrayLen(ctx, prev_keys);
        let pki: usize = 0;
        while (pki < pk_len) : (pki += 1) {
            const pkv = JS_GetPropertyUint32(ctx, prev_keys, u32(pki));
            const pks = gcsToStr(ctx, alloc, pkv);
            JS_FreeValue(ctx, pkv);
            if (pks.len == 0) return jsNull();
            let found = false;
            let wi: usize = 0;
            while (wi < wa_key_len) : (wi += 1) {
                const wkv = JS_GetPropertyUint32(ctx, anim_style_keys, u32(wi));
                const wks = gcsToStr(ctx, alloc, wkv);
                JS_FreeValue(ctx, wkv);
                if (std.mem.eql(u8, pks, wks)) {
                    found = true;
                    break;
                }
            }
            if (!found) return jsNull();
        }
    }

    // Safety guard 2: block fast path if any Web Animation property has global dependencies
    // or mixes with CSS transitions/animations or var() templates.
    if (wa_key_len > 0) {
        if (gcsHasCssAnimOrTransProps(ctx, base_map)) return jsNull();
        const var_tpls = JS_GetPropertyStr(ctx, raw_map, "_varTemplates");
        const has_var_tpls = gcsIsObj(var_tpls) && gcsMapSize(ctx, var_tpls) > 0;
        JS_FreeValue(ctx, var_tpls);
        if (has_var_tpls) return jsNull();

        let wi: usize = 0;
        while (wi < wa_key_len) : (wi += 1) {
            const wkv = JS_GetPropertyUint32(ctx, anim_style_keys, u32(wi));
            const wks = gcsToStr(ctx, alloc, wkv);
            JS_FreeValue(ctx, wkv);
            if (gcsIsAnimFastPathBlockedProp(wks)) return jsNull();
        }
    }

    // Clone base map (skipping collectRawComputedMap + full 500-prop applyUsedValuesToComputedMap)
    const map = gcsNewMap(ctx, global_obj, base_map);
    if (!gcsIsObj(map)) return jsNull();
    gcsCopyMapMetaFlags(ctx, map, base_map);

    if (wa_key_len > 0) {
        // Pure Web Animations incremental update: only recompute used values for animated keys (typically 1-2 props)
        const wa_re_map = gcsNewMap(ctx, global_obj, jsNull());
        defer JS_FreeValue(ctx, wa_re_map);
        const cur_anim_keys = gcsNewSet(ctx, global_obj);
        defer JS_FreeValue(ctx, cur_anim_keys);
        let pre_used_cs_map = jsNull();
        defer JS_FreeValue(ctx, pre_used_cs_map);

        const ctx_props: [9][]const u8 = [
            "font-size", "line-height", "display", "position",
            "box-sizing", "writing-mode", "direction", "color", "interpolate-size",
        ];
        for (cp_k of ctx_props) {
            if (cv := gcsMapGetOpt(ctx, alloc, base_map, cp_k)) {
                gcsMapSetStr(ctx, wa_re_map, cp_k, cv);
            }
        }

        let wa_keys_list = ManagedVec<[]const u8>.init(alloc);
        let wi: usize = 0;
        while (wi < wa_key_len) : (wi += 1) {
            const wkv = JS_GetPropertyUint32(ctx, anim_style_keys, u32(wi));
            const wks = gcsToStr(ctx, alloc, wkv);
            if (wks.len == 0) {
                JS_FreeValue(ctx, wkv);
                continue;
            }
            const atom = JS_ValueToAtom(ctx, wkv);
            const wvv = JS_GetProperty(ctx, anim_styles, atom);
            JS_FreeAtom(ctx, atom);
            const wvs = gcsToStr(ctx, alloc, wvv);
            JS_FreeValue(ctx, wvv);
            gcsSetAddVal(ctx, cur_anim_keys, wkv);
            JS_FreeValue(ctx, wkv);

            const is_sizing_used = std.mem.eql(u8, wks, "width") || std.mem.eql(u8, wks, "height") ||
                std.mem.eql(u8, wks, "inline-size") || std.mem.eql(u8, wks, "block-size");
            const is_minmax_sizing = std.mem.eql(u8, wks, "min-width") || std.mem.eql(u8, wks, "max-width") ||
                std.mem.eql(u8, wks, "min-height") || std.mem.eql(u8, wks, "max-height") ||
                std.mem.eql(u8, wks, "min-inline-size") || std.mem.eql(u8, wks, "max-inline-size") ||
                std.mem.eql(u8, wks, "min-block-size") || std.mem.eql(u8, wks, "max-block-size");
            if ((is_sizing_used || is_minmax_sizing) && gcsContainsAsciiCI(wvs, "calc-size(")) {
                if (gcsIsNullOrUndef(pre_used_cs_map)) {
                    pre_used_cs_map = gcsNewMap(ctx, global_obj, jsNull());
                }
                gcsMapSetStr(ctx, pre_used_cs_map, wks, wvs);
            }
            gcsMapSetStr(ctx, wa_re_map, wks, wvs);
            * = wa_keys_list.push(wks) catch {};
        }

        if (gcsIsObj(cur_anim_keys)) {
            * = JS_SetPropertyStr(ctx, wa_re_map, "_animatedKeys", JS_DupValue(ctx, cur_anim_keys));
        }

        let wa_all_sizing = !gcsHasLoadedAhemFamilies(ctx, global_obj);
        let wa_needs_mid = false;
        let wa_needs_cs_norm = false;
        if (wa_all_sizing) {
            let wsi: usize = 0;
            while (wsi < wa_keys_list.items.len) : (wsi += 1) {
                const wks_chk = wa_keys_list.items[wsi];
                if (!gcsIsSizingOnlyProp(wks_chk)) {
                    wa_all_sizing = false;
                    break;
                }
                if (gcsSizingPropNeedsMid(wks_chk)) wa_needs_mid = true;
                if (gcsSizingPropNeedsCsNorm(wks_chk)) wa_needs_cs_norm = true;
            }
        }
        if (wa_all_sizing) {
            gcsApplySizingUsedValuesOnly(ctx, alloc, global_obj, element, wa_re_map, jp, wa_needs_mid, wa_needs_cs_norm);
        } else {
            let ap_wa_args: [3]JSValue = [element, wa_re_map, jp];
            const ap_wa_r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_applyUsedValuesToComputedMap", "applyUsedValuesToComputedMap", 3, unsafe { @ptrCast(&ap_wa_args[0]) });
            JS_FreeValue(ctx, ap_wa_r);
        }

        // If any animated sizing property remained an intrinsic keyword, wrap in calc-size(kw, size) as in full path
        let wrap_map = jsNull();
        defer JS_FreeValue(ctx, wrap_map);
        let wrap_keys = ManagedVec<[]const u8>.init(alloc);
        let wli: usize = 0;
        while (wli < wa_keys_list.items.len) : (wli += 1) {
            const ks = wa_keys_list.items[wli];
            if (uv := gcsMapGetOpt(ctx, alloc, wa_re_map, ks)) {
                gcsMapSetStr(ctx, map, ks, uv);
                const is_sizing_used = std.mem.eql(u8, ks, "width") || std.mem.eql(u8, ks, "height") ||
                    std.mem.eql(u8, ks, "inline-size") || std.mem.eql(u8, ks, "block-size");
                if (is_sizing_used) {
                    const uv_trim = gcsTrim(uv);
                    const is_intrinsic_kw = std.ascii.eqlIgnoreCase(uv_trim, "auto") ||
                        std.ascii.eqlIgnoreCase(uv_trim, "min-content") ||
                        std.ascii.eqlIgnoreCase(uv_trim, "max-content") ||
                        std.ascii.eqlIgnoreCase(uv_trim, "fit-content") ||
                        std.ascii.eqlIgnoreCase(uv_trim, "stretch");
                    if (is_intrinsic_kw) {
                        if (gcsIsNullOrUndef(wrap_map)) {
                            wrap_map = gcsNewMap(ctx, global_obj, jsNull());
                            for (cp_k of ctx_props) {
                                if (cv := gcsMapGetOpt(ctx, alloc, base_map, cp_k)) {
                                    gcsMapSetStr(ctx, wrap_map, cp_k, cv);
                                }
                            }
                        }
                        const wrapped = std.fmt.allocPrint(alloc, "calc-size({s}, size)", .{uv_trim}) catch uv;
                        gcsMapSetStr(ctx, wrap_map, ks, wrapped);
                        * = wrap_keys.push(ks) catch {};
                    } else {
                        if (std.mem.eql(u8, ks, "width")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyWidth", jsFalse());
                        } else if (std.mem.eql(u8, ks, "height")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyHeight", jsFalse());
                        } else if (std.mem.eql(u8, ks, "block-size")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyBlockSize", jsFalse());
                        } else if (std.mem.eql(u8, ks, "inline-size")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyInlineSize", jsFalse());
                        }
                    }
                }
            }
        }
        if (wrap_keys.items.len > 0) {
            if (!gcsHasLoadedAhemFamilies(ctx, global_obj)) {
                gcsApplySizingUsedValuesOnly(ctx, alloc, global_obj, element, wrap_map, jp, false, false);
            } else {
                let ap_w_args: [3]JSValue = [element, wrap_map, jp];
                const ap_w_r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_applyUsedValuesToComputedMap", "applyUsedValuesToComputedMap", 3, unsafe { @ptrCast(&ap_w_args[0]) });
                JS_FreeValue(ctx, ap_w_r);
            }
            let wki2: usize = 0;
            while (wki2 < wrap_keys.items.len) : (wki2 += 1) {
                const ks = wrap_keys.items[wki2];
                if (uv := gcsMapGetOpt(ctx, alloc, wrap_map, ks)) {
                    if (!gcsContainsAsciiCI(uv, "calc-size(")) {
                        gcsMapSetStr(ctx, map, ks, uv);
                        if (std.mem.eql(u8, ks, "width")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyWidth", jsFalse());
                        } else if (std.mem.eql(u8, ks, "height")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyHeight", jsFalse());
                        } else if (std.mem.eql(u8, ks, "block-size")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyBlockSize", jsFalse());
                        } else if (std.mem.eql(u8, ks, "inline-size")) {
                            * = JS_SetPropertyStr(ctx, map, "_lazyInlineSize", jsFalse());
                        }
                    }
                }
            }
        }
        if (!gcsIsNullOrUndef(pre_used_cs_map)) {
            * = JS_SetPropertyStr(ctx, map, "_preUsedCalcSize", JS_DupValue(ctx, pre_used_cs_map));
        }

        gcsFinalizeLiveComputedMap(
            ctx,
            alloc,
            global_obj,
            element,
            normalized_pseudo,
            live_doc,
            jp,
            raw_map,
            map,
            base_map,
            cur_anim_keys,
            true,
            false,
        );
        return map;
    }

    // Pure CSS Transitions / CSS Animations incremental refresh
    gcsFinalizeLiveComputedMap(
        ctx,
        alloc,
        global_obj,
        element,
        normalized_pseudo,
        live_doc,
        jp,
        raw_map,
        map,
        base_map,
        prev_web_anim_keys,
        true,
        true,
    );
    return map;
}

fn gcsBuildLiveComputedMapEx(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    normalized_pseudo: []const u8,
    live_doc: JSValue,
    capture_base: bool,
): GcsBuildResult {
    const cap_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_capturingBeforeChange");
    const is_capturing = JS_ToBool(ctx, cap_val) != 0;
    JS_FreeValue(ctx, cap_val);
    const dbg_io = std.c.getenv("WPT_DEBUG_IO") != null;

    if (!is_capturing) {
        if (dbg_io) std.debug.print("[WPT_IO] gcs build: before flushPendingStyleChecks\n", .{});
        const flush_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_flushPendingStyleChecks");
        if (JS_IsFunction(ctx, flush_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = JS_Call(ctx, flush_fn, global_obj, 0, unsafe { @ptrCast(&dummy[0]) });
            if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
        }
        JS_FreeValue(ctx, flush_fn);
    }
    if (dbg_io) std.debug.print("[WPT_IO] gcs build: before syncAtProperties\n", .{});
    const sync_at_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_syncAtProperties");
    if (JS_IsFunction(ctx, sync_at_fn)) {
        let sa: [1]JSValue = [live_doc];
        const r = JS_Call(ctx, sync_at_fn, global_obj, 1, unsafe { @ptrCast(&sa[0]) });
        if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
    }
    JS_FreeValue(ctx, sync_at_fn);

    if (dbg_io) std.debug.print("[WPT_IO] gcs build: before collectRawComputedMap\n", .{});
    const jp = jsNewString(ctx, normalized_pseudo);
    defer JS_FreeValue(ctx, jp);
    let rc_args: [2]JSValue = [element, jp];
    const raw_map = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_collectRawComputedMap", "collectRawComputedMap", 2, unsafe { @ptrCast(&rc_args[0]) });
    defer JS_FreeValue(ctx, raw_map);
    if (dbg_io) std.debug.print("[WPT_IO] gcs build: after collectRawComputedMap\n", .{});

    const map = gcsNewMap(ctx, global_obj, raw_map);
    const raw_cmw = JS_GetPropertyStr(ctx, raw_map, "_calcMixWidth");
    if (JS_ToBool(ctx, raw_cmw) != 0) {
        * = JS_SetPropertyStr(ctx, map, "_calcMixWidth", jsTrue());
    }
    JS_FreeValue(ctx, raw_cmw);
    const raw_arw = JS_GetPropertyStr(ctx, raw_map, "_attrResolvedWidth");
    if (JS_ToBool(ctx, raw_arw) != 0) {
        * = JS_SetPropertyStr(ctx, map, "_attrResolvedWidth", jsTrue());
    }
    JS_FreeValue(ctx, raw_arw);

    if (dbg_io) std.debug.print("[WPT_IO] gcs build: before applyUsedValues\n", .{});
    let ap_args: [3]JSValue = [element, map, jp];
    const ap_r = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_applyUsedValuesToComputedMap", "applyUsedValuesToComputedMap", 3, unsafe { @ptrCast(&ap_args[0]) });
    JS_FreeValue(ctx, ap_r);
    if (dbg_io) std.debug.print("[WPT_IO] gcs build: after applyUsedValues\n", .{});

    const url_mod_props: [2][]const u8 = ["background-image", "mask-image"];
    for (ump of url_mod_props) {
        if (raw_u := gcsMapGetOpt(ctx, alloc, raw_map, ump)) {
            if (canon_u := gcsCanonicalizeUrlWithModifiers(ctx, alloc, global_obj, live_doc, raw_u)) {
                gcsMapSetStr(ctx, map, ump, canon_u);
            }
        }
    }

    const b_width_keys: [4][]const u8 = ["border-top-width", "border-right-width", "border-bottom-width", "border-left-width"];
    for (bk of b_width_keys) {
        if (gcsMapHas(ctx, raw_map, bk)) {
            const mv = gcsMapGetOpt(ctx, alloc, map, bk) ?? "";
            const rv = gcsMapGetOpt(ctx, alloc, raw_map, bk) ?? "";
            if (std.mem.eql(u8, mv, "0px") && !std.mem.eql(u8, rv, "0px") && !std.mem.eql(u8, rv, "0")) {
                gcsMapSetStr(ctx, map, bk, rv);
            }
        }
    }

    const anim_keys = JS_GetPropertyStr(ctx, raw_map, "_animatedKeys");
    defer JS_FreeValue(ctx, anim_keys);
    const has_anim_or_trans = gcsHasCssAnimOrTransProps(ctx, map);
    const has_anim_state = gcsCheckAnimState(ctx, global_obj, element, normalized_pseudo, true);
    const has_web_anim_keys = gcsIsObj(anim_keys) && gcsMapSize(ctx, anim_keys) > 0;
    const has_any_anim_work = has_anim_or_trans || has_anim_state || is_capturing || has_web_anim_keys;

    let pre_snapshot = jsNull();
    defer JS_FreeValue(ctx, pre_snapshot);
    if (has_any_anim_work) {
        pre_snapshot = gcsNewMap(ctx, global_obj, map);
    }

    if (normalized_pseudo.len == 0 &&
        (gcsMapHas(ctx, map, "transition-property") ||
         gcsMapHas(ctx, map, "transition-duration") ||
         gcsMapHas(ctx, map, "transition") ||
         has_anim_state))
    {
        const cq_nid = gcsGetNid(ctx, element);
        if (cq_nid > 0) {
            let has_cq_rule = false;
            let has_cq_style_or_fn = false;
            let cq_sn_args: [1]JSValue = [element];
            const cq_sns = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_getStyleNodesForElement", "getStyleNodesForElement", 1, unsafe { @ptrCast(&cq_sn_args[0]) });
            defer JS_FreeValue(ctx, cq_sns);
            const cq_sn_len = gcsGetArrayLen(ctx, cq_sns);
            let cq_si: usize = 0;
            while (cq_si < cq_sn_len) : (cq_si += 1) {
                const sn = JS_GetPropertyUint32(ctx, cq_sns, u32(cq_si));
                defer JS_FreeValue(ctx, sn);
                const txt = gcsGetStrProp(ctx, alloc, sn, "textContent");
                if (std.mem.indexOf(u8, txt, "@container") != null) {
                    has_cq_rule = true;
                    if (gcsContainsAsciiCI(txt, "style(") ||
                        gcsContainsFuncAsciiCI(txt, "attr(") ||
                        gcsContainsFuncAsciiCI(txt, "if(")) {
                        has_cq_style_or_fn = true;
                        break;
                    }
                }
            }
            if (has_cq_rule) {
                const get_prop_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_get_computed_prop");
                defer JS_FreeValue(ctx, get_prop_fn);
                if (JS_IsFunction(ctx, get_prop_fn)) {
                    if (!has_cq_style_or_fn || !gcsMapHas(ctx, map, "color")) {
                        if (cv := gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, cq_nid, "color")) {
                            if (cv.len > 0) gcsMapSetStr(ctx, map, "color", cv);
                        }
                    }
                    if (!has_cq_style_or_fn || !gcsMapHas(ctx, map, "background-color")) {
                        if (bgv := gcsGetNativePropStr(ctx, alloc, get_prop_fn, global_obj, cq_nid, "background-color")) {
                            if (bgv.len > 0) gcsMapSetStr(ctx, map, "background-color", bgv);
                        }
                    }
                }
            }
        }
    }

    let out_base_map = jsNull();
    let out_raw_map = jsNull();
    let out_web_anim_keys = jsNull();
    let out_has_base = false;
    if (capture_base && has_any_anim_work && gcsIsObj(map) && gcsIsObj(raw_map)) {
        out_base_map = gcsNewMap(ctx, global_obj, map);
        if (gcsIsObj(out_base_map)) {
            gcsCopyMapMetaFlags(ctx, out_base_map, map);
            out_raw_map = JS_DupValue(ctx, raw_map);
            out_web_anim_keys = if (gcsIsObj(anim_keys)) JS_DupValue(ctx, anim_keys) else jsNull();
            out_has_base = true;
        }
    }

    gcsFinalizeLiveComputedMap(
        ctx,
        alloc,
        global_obj,
        element,
        normalized_pseudo,
        live_doc,
        jp,
        raw_map,
        map,
        pre_snapshot,
        anim_keys,
        has_any_anim_work,
        has_any_anim_work,
    );

    return GcsBuildResult{
        map: map,
        base_map: out_base_map,
        raw_map: out_raw_map,
        web_anim_keys: out_web_anim_keys,
        has_base: out_has_base,
    };
}

fn gcsGetPerfNow(ctx: *JSContext, global_obj: JSValue): f64 {
    const perf = JS_GetPropertyStr(ctx, global_obj, "performance");
    defer JS_FreeValue(ctx, perf);
    if (gcsIsObj(perf)) {
        const now_fn = JS_GetPropertyStr(ctx, perf, "now");
        defer JS_FreeValue(ctx, now_fn);
        if (JS_IsFunction(ctx, now_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = JS_Call(ctx, now_fn, perf, 0, unsafe { @ptrCast(&dummy[0]) });
            if (!jsIsException(r)) {
                defer JS_FreeValue(ctx, r);
                let fv: f64 = 0.0;
                if (JS_ToFloat64(ctx, &fv, r) == 0 && !std.math.isNan(fv)) return fv;
            } else gcsClearEx(ctx);
        }
    }
    const date_ctor = JS_GetPropertyStr(ctx, global_obj, "Date");
    defer JS_FreeValue(ctx, date_ctor);
    if (JS_IsFunction(ctx, date_ctor)) {
        const now_fn = JS_GetPropertyStr(ctx, date_ctor, "now");
        defer JS_FreeValue(ctx, now_fn);
        if (JS_IsFunction(ctx, now_fn)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const r = JS_Call(ctx, now_fn, date_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
            if (!jsIsException(r)) {
                defer JS_FreeValue(ctx, r);
                let fv: f64 = 0.0;
                if (JS_ToFloat64(ctx, &fv, r) == 0 && !std.math.isNan(fv)) return fv;
            } else gcsClearEx(ctx);
        }
    }
    return 0.0;
}

fn gcsEnsureLiveComputed(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, state_obj: JSValue): JSValue {
    const st = gcsGetNativeState(state_obj) ?? return jsNull();
    const element = JS_GetPropertyStr(ctx, state_obj, "el");
    defer JS_FreeValue(ctx, element);
    const live_doc = JS_GetPropertyStr(ctx, state_obj, "doc");
    defer JS_FreeValue(ctx, live_doc);

    let computed_map = JS_GetPropertyStr(ctx, state_obj, "cmap");
    const vp_reentrant = g_in_gcs_vp_dims;
    if (vp_reentrant) {
        if (!gcsIsNullOrUndef(computed_map)) return computed_map;
        JS_FreeValue(ctx, computed_map);
        return jsNull();
    }
    const dbg_io = std.c.getenv("WPT_DEBUG_IO") != null;
    if (dbg_io) std.debug.print("[WPT_IO] gcs ensure: before vp_dims\n", .{});
    const cur_style_attr = gcsGetAttrStr(ctx, alloc, element, "style");
    const cur_active_el = if (gcsIsObj(live_doc)) JS_GetPropertyStr(ctx, live_doc, "activeElement") else jsNull();
    defer JS_FreeValue(ctx, cur_active_el);
    const last_active_el = JS_GetPropertyStr(ctx, state_obj, "act");
    defer JS_FreeValue(ctx, last_active_el);

    const cur_dom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_domMutationEpoch");
    const cur_cssom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_cssom_epoch");
    const cur_hovered_nid = @as(i32, @intFromFloat(@trunc(gcsGetNumProp(ctx, global_obj, "__capsurf_hovered_nid"))));
    const has_active_anim = gcsCheckAnimState(ctx, global_obj, element, st.normalized_pseudo, true);
    const cur_anim_tick: f64 = if (has_active_anim) gcsGetPerfNow(ctx, global_obj) else -1.0;
    const vp = gcsGetViewportDims(ctx, global_obj, live_doc);
    if (dbg_io) std.debug.print("[WPT_IO] gcs ensure: after vp_dims vw={d:.0} vh={d:.0}\n", .{ vp.vw, vp.vh });
    const cur_vw = vp.vw;
    const cur_vh = vp.vh;

    const active_changed = (cur_active_el.u.uint64 != last_active_el.u.uint64) || (cur_active_el.tag != last_active_el.tag);
    const vp_changed = !vp_reentrant && (cur_vw != st.last_vw || cur_vh != st.last_vh);
    const struct_changed = gcsIsNullOrUndef(computed_map) || !std.mem.eql(u8, cur_style_attr, st.last_style_attr) ||
        active_changed || cur_dom_epoch != st.last_dom_epoch || cur_cssom_epoch != st.last_cssom_epoch ||
        cur_hovered_nid != st.last_hovered_nid || vp_changed;
    const anim_changed = cur_anim_tick != st.last_anim_tick;
    if (struct_changed || anim_changed) {
        JS_FreeValue(ctx, computed_map);
        gcsReplaceOwnedStr(&st.last_style_attr, cur_style_attr);
        * = JS_SetPropertyStr(ctx, state_obj, "act", JS_DupValue(ctx, cur_active_el));
        st.last_dom_epoch = cur_dom_epoch;
        st.last_cssom_epoch = cur_cssom_epoch;
        st.last_hovered_nid = cur_hovered_nid;
        st.last_anim_tick = cur_anim_tick;
        if (!vp_reentrant) {
            st.last_vw = cur_vw;
            st.last_vh = cur_vh;
        }
        if (struct_changed) {
            * = JS_SetPropertyStr(ctx, state_obj, "plist", jsNull());
        }

        const cap_val = JS_GetPropertyStr(ctx, global_obj, "__capsurf_capturingBeforeChange");
        const is_cap = JS_ToBool(ctx, cap_val) != 0;
        JS_FreeValue(ctx, cap_val);

        const can_share = !has_active_anim && !is_cap && gcsIsObj(element) && gcsGetNodeType(ctx, element) == 1;
        const can_anim_base = has_active_anim && !is_cap && gcsIsObj(element) && gcsGetNodeType(ctx, element) == 1;
        let cache_map = jsNull();
        if (can_share) {
            cache_map = JS_GetPropertyStr(ctx, element, "_liveComputedCache");
            if (!gcsIsObj(cache_map)) {
                JS_FreeValue(ctx, cache_map);
                cache_map = JS_NewObject(ctx);
                * = JS_SetPrototype(ctx, cache_map, jsNull());
                * = JS_SetPropertyStr(ctx, element, "_liveComputedCache", JS_DupValue(ctx, cache_map));
            }
        }
        defer JS_FreeValue(ctx, cache_map);

        let anim_base_cache = jsNull();
        if (can_anim_base) {
            anim_base_cache = JS_GetPropertyStr(ctx, element, "_liveAnimBaseCache");
            if (!gcsIsObj(anim_base_cache)) {
                JS_FreeValue(ctx, anim_base_cache);
                anim_base_cache = JS_NewObject(ctx);
                * = JS_SetPrototype(ctx, anim_base_cache, jsNull());
                * = JS_SetPropertyStr(ctx, element, "_liveAnimBaseCache", JS_DupValue(ctx, anim_base_cache));
            }
        }
        defer JS_FreeValue(ctx, anim_base_cache);

        let c_key_z = unsafe { alloc.allocSentinel(u8, st.normalized_pseudo.len, 0) } catch return jsNull();
        if (c_key_z.len > 0) unsafe { @memcpy(c_key_z[0..st.normalized_pseudo.len], st.normalized_pseudo); }
        let hit_map = jsNull();
        if (gcsIsObj(cache_map) && c_key_z.len >= 0) {
            const entry = JS_GetPropertyStr(ctx, cache_map, unsafe { @ptrCast(c_key_z.ptr) });
            defer JS_FreeValue(ctx, entry);
            if (gcsIsObj(entry)) {
                const e_style = gcsGetStrProp(ctx, alloc, entry, "styleAttr");
                const e_act = JS_GetPropertyStr(ctx, entry, "activeEl");
                defer JS_FreeValue(ctx, e_act);
                const e_de = gcsGetNumProp(ctx, entry, "domEpoch");
                const e_ce = gcsGetNumProp(ctx, entry, "cssomEpoch");
                const e_hn = @as(i32, @intFromFloat(@trunc(gcsGetNumProp(ctx, entry, "hoveredNid"))));
                const e_vw = gcsGetNumProp(ctx, entry, "vw");
                const e_vh = gcsGetNumProp(ctx, entry, "vh");
                if (std.mem.eql(u8, e_style, cur_style_attr) &&
                    e_act.u.uint64 == cur_active_el.u.uint64 && e_act.tag == cur_active_el.tag &&
                    e_de == cur_dom_epoch && e_ce == cur_cssom_epoch && e_hn == cur_hovered_nid &&
                    e_vw == cur_vw && e_vh == cur_vh) {
                    const sync_at = JS_GetPropertyStr(ctx, global_obj, "__capsurf_syncAtProperties");
                    if (JS_IsFunction(ctx, sync_at)) {
                        let sa: [1]JSValue = [live_doc];
                        const r = JS_Call(ctx, sync_at, global_obj, 1, unsafe { @ptrCast(&sa[0]) });
                        if (jsIsException(r)) gcsClearEx(ctx) else JS_FreeValue(ctx, r);
                    }
                    JS_FreeValue(ctx, sync_at);
                    hit_map = JS_GetPropertyStr(ctx, entry, "map");
                }
            }
        }
        if (!gcsIsObj(hit_map) && gcsIsObj(anim_base_cache) && c_key_z.len >= 0) {
            const b_entry = JS_GetPropertyStr(ctx, anim_base_cache, unsafe { @ptrCast(c_key_z.ptr) });
            defer JS_FreeValue(ctx, b_entry);
            if (gcsIsObj(b_entry)) {
                const e_style = gcsGetStrProp(ctx, alloc, b_entry, "styleAttr");
                const e_act = JS_GetPropertyStr(ctx, b_entry, "activeEl");
                defer JS_FreeValue(ctx, e_act);
                const e_de = gcsGetNumProp(ctx, b_entry, "domEpoch");
                const e_ce = gcsGetNumProp(ctx, b_entry, "cssomEpoch");
                const e_hn = @as(i32, @intFromFloat(@trunc(gcsGetNumProp(ctx, b_entry, "hoveredNid"))));
                const e_vw = gcsGetNumProp(ctx, b_entry, "vw");
                const e_vh = gcsGetNumProp(ctx, b_entry, "vh");
                if (std.mem.eql(u8, e_style, cur_style_attr) &&
                    e_act.u.uint64 == cur_active_el.u.uint64 && e_act.tag == cur_active_el.tag &&
                    e_de == cur_dom_epoch && e_ce == cur_cssom_epoch && e_hn == cur_hovered_nid &&
                    e_vw == cur_vw && e_vh == cur_vh) {
                    const fast_map = gcsTryFastAnimRefresh(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, b_entry);
                    if (gcsIsObj(fast_map)) {
                        JS_FreeValue(ctx, hit_map);
                        hit_map = fast_map;
                    } else {
                        JS_FreeValue(ctx, fast_map);
                    }
                }
            }
        }
        if (gcsIsObj(hit_map)) {
            computed_map = hit_map;
        } else {
            JS_FreeValue(ctx, hit_map);
            const built = gcsBuildLiveComputedMapEx(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, can_anim_base);
            computed_map = built.map;
            if (gcsIsObj(anim_base_cache) && built.has_base) {
                const b_entry = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, b_entry, "styleAttr", jsNewString(ctx, cur_style_attr));
                * = JS_SetPropertyStr(ctx, b_entry, "activeEl", JS_DupValue(ctx, cur_active_el));
                * = JS_SetPropertyStr(ctx, b_entry, "domEpoch", jsFloat(cur_dom_epoch));
                * = JS_SetPropertyStr(ctx, b_entry, "cssomEpoch", jsFloat(cur_cssom_epoch));
                * = JS_SetPropertyStr(ctx, b_entry, "hoveredNid", jsInt(cur_hovered_nid));
                * = JS_SetPropertyStr(ctx, b_entry, "vw", jsFloat(cur_vw));
                * = JS_SetPropertyStr(ctx, b_entry, "vh", jsFloat(cur_vh));
                * = JS_SetPropertyStr(ctx, b_entry, "baseMap", built.base_map);
                * = JS_SetPropertyStr(ctx, b_entry, "rawMap", built.raw_map);
                * = JS_SetPropertyStr(ctx, b_entry, "webAnimKeys", built.web_anim_keys);
                * = JS_SetPropertyStr(ctx, anim_base_cache, unsafe { @ptrCast(c_key_z.ptr) }, b_entry);
            } else {
                JS_FreeValue(ctx, built.base_map);
                JS_FreeValue(ctx, built.raw_map);
                JS_FreeValue(ctx, built.web_anim_keys);
            }
            if (gcsIsObj(cache_map)) {
                const entry = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, entry, "styleAttr", jsNewString(ctx, cur_style_attr));
                * = JS_SetPropertyStr(ctx, entry, "activeEl", JS_DupValue(ctx, cur_active_el));
                * = JS_SetPropertyStr(ctx, entry, "domEpoch", jsFloat(cur_dom_epoch));
                * = JS_SetPropertyStr(ctx, entry, "cssomEpoch", jsFloat(cur_cssom_epoch));
                * = JS_SetPropertyStr(ctx, entry, "hoveredNid", jsInt(cur_hovered_nid));
                * = JS_SetPropertyStr(ctx, entry, "vw", jsFloat(cur_vw));
                * = JS_SetPropertyStr(ctx, entry, "vh", jsFloat(cur_vh));
                * = JS_SetPropertyStr(ctx, entry, "map", JS_DupValue(ctx, computed_map));
                * = JS_SetPropertyStr(ctx, cache_map, unsafe { @ptrCast(c_key_z.ptr) }, entry);
            }
        }
        * = JS_SetPropertyStr(ctx, state_obj, "cmap", JS_DupValue(ctx, computed_map));
    }
    return computed_map;
}

// =========================================================================
// 7. Property List, Shorthands & Default Values
// =========================================================================

fn gcsAddRegMapProps(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, prop_set: JSValue, reg_map: JSValue) {
    if (!gcsIsObj(reg_map)) return;
    const keys = gcsArrayFromMapKeys(ctx, global_obj, reg_map);
    defer JS_FreeValue(ctx, keys);
    const len = gcsGetArrayLen(ctx, keys);
    const get_fn = JS_GetPropertyStr(ctx, reg_map, "get");
    defer JS_FreeValue(ctx, get_fn);
    if (!JS_IsFunction(ctx, get_fn)) return;
    let i: usize = 0;
    while (i < len) : (i += 1) {
        const kv = JS_GetPropertyUint32(ctx, keys, u32(i));
        defer JS_FreeValue(ctx, kv);
        let args: [1]JSValue = [kv];
        const reg = JS_Call(ctx, get_fn, reg_map, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(reg)) {
            gcsClearEx(ctx);
            continue;
        }
        defer JS_FreeValue(ctx, reg);
        if (gcsIsObj(reg)) {
            const iv = JS_GetPropertyStr(ctx, reg, "initialValue");
            defer JS_FreeValue(ctx, iv);
            if (!gcsIsNullOrUndef(iv)) {
                const name = gcsToStr(ctx, alloc, kv);
                gcsMapSetVal(ctx, prop_set, name, jsTrue());
            }
        }
    }
}

fn gcsGetPropList(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, state_obj: JSValue): JSValue {
    const cached = JS_GetPropertyStr(ctx, state_obj, "plist");
    if (JS_IsArray(cached)) {
        if (st := gcsGetNativeState(state_obj)) {
            const vp_reentrant = g_in_gcs_vp_dims;
            const cmap_chk = JS_GetPropertyStr(ctx, state_obj, "cmap");
            const has_cmap = !gcsIsNullOrUndef(cmap_chk);
            JS_FreeValue(ctx, cmap_chk);
            if (vp_reentrant && has_cmap) return cached;
            if (has_cmap) {
                const element = JS_GetPropertyStr(ctx, state_obj, "el");
                defer JS_FreeValue(ctx, element);
                const live_doc = JS_GetPropertyStr(ctx, state_obj, "doc");
                defer JS_FreeValue(ctx, live_doc);
                const cur_style_attr = gcsGetAttrStr(ctx, alloc, element, "style");
                const cur_active_el = if (gcsIsObj(live_doc)) JS_GetPropertyStr(ctx, live_doc, "activeElement") else jsNull();
                defer JS_FreeValue(ctx, cur_active_el);
                const last_active_el = JS_GetPropertyStr(ctx, state_obj, "act");
                defer JS_FreeValue(ctx, last_active_el);
                const cur_dom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_domMutationEpoch");
                const cur_cssom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_cssom_epoch");
                const cur_hovered_nid = @as(i32, @intFromFloat(@trunc(gcsGetNumProp(ctx, global_obj, "__capsurf_hovered_nid"))));
                const vp = gcsGetViewportDims(ctx, global_obj, live_doc);
                const active_changed = (cur_active_el.u.uint64 != last_active_el.u.uint64) || (cur_active_el.tag != last_active_el.tag);
                const vp_changed = !vp_reentrant && (vp.vw != st.last_vw || vp.vh != st.last_vh);
                const struct_changed = !std.mem.eql(u8, cur_style_attr, st.last_style_attr) ||
                    active_changed || cur_dom_epoch != st.last_dom_epoch || cur_cssom_epoch != st.last_cssom_epoch ||
                    cur_hovered_nid != st.last_hovered_nid || vp_changed;
                if (!struct_changed) return cached;
            }
        }
    }
    JS_FreeValue(ctx, cached);

    const cmap = gcsEnsureLiveComputed(ctx, alloc, global_obj, state_obj);
    defer JS_FreeValue(ctx, cmap);

    const cached2 = JS_GetPropertyStr(ctx, state_obj, "plist");
    if (JS_IsArray(cached2)) return cached2;
    JS_FreeValue(ctx, cached2);

    const prop_set = gcsNewMap(ctx, global_obj, jsNull());
    defer JS_FreeValue(ctx, prop_set);

    const ckeys = gcsArrayFromMapKeys(ctx, global_obj, cmap);
    defer JS_FreeValue(ctx, ckeys);
    const ck_len = gcsGetArrayLen(ctx, ckeys);
    let i: usize = 0;
    while (i < ck_len) : (i += 1) {
        const kv = JS_GetPropertyUint32(ctx, ckeys, u32(i));
        const ks = gcsToStr(ctx, alloc, kv);
        JS_FreeValue(ctx, kv);
        gcsMapSetVal(ctx, prop_set, ks, jsTrue());
    }

    const reg_props = JS_GetPropertyStr(ctx, global_obj, "__capsurf_registeredProperties");
    defer JS_FreeValue(ctx, reg_props);
    gcsAddRegMapProps(ctx, alloc, global_obj, prop_set, reg_props);

    const at_props = JS_GetPropertyStr(ctx, global_obj, "__capsurf_atProperties");
    defer JS_FreeValue(ctx, at_props);
    gcsAddRegMapProps(ctx, alloc, global_obj, prop_set, at_props);

    for (std_lh of STANDARD_COMPUTED_LONGHANDS) {
        gcsMapSetVal(ctx, prop_set, std_lh, jsTrue());
    }

    const arr = gcsArrayFromMapKeys(ctx, global_obj, prop_set);
    * = JS_SetPropertyStr(ctx, state_obj, "plist", JS_DupValue(ctx, arr));
    return arr;
}

fn gcsHasKnownComputedProp(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, state_obj: JSValue, p: []const u8): bool {
    if (isStandardComputedLonghand(p)) return true;
    const cmap = gcsEnsureLiveComputed(ctx, alloc, global_obj, state_obj);
    defer JS_FreeValue(ctx, cmap);
    return gcsMapHas(ctx, cmap, p);
}

fn gcsShorten4(alloc: std.mem.Allocator, tl: []const u8, tr: []const u8, br: []const u8, bl: []const u8): []const u8 {
    if (std.mem.eql(u8, tl, tr) && std.mem.eql(u8, tr, br) && std.mem.eql(u8, br, bl)) return tl;
    if (std.mem.eql(u8, tr, bl)) {
        if (std.mem.eql(u8, tl, br)) {
            return std.fmt.allocPrint(alloc, "{s} {s}", .{ tl, tr }) catch tl;
        }
        return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ tl, tr, br }) catch tl;
    }
    return std.fmt.allocPrint(alloc, "{s} {s} {s} {s}", .{ tl, tr, br, bl }) catch tl;
}

fn gcsResolveBoxSide(ctx_raw: *JSContext!, alloc: std.mem.Allocator, cmap: JSValue, key: []const u8, def_val: []const u8, is_color: bool): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const v = gcsMapGetDef(ctx, alloc, cmap, key, def_val);
    if (is_color && gcsEqlCI(v, "currentcolor")) return def_val;
    return v;
}

fn gcsSerializeBoxShorthand(ctx_raw: *JSContext!, alloc: std.mem.Allocator, cmap: JSValue, prefix: []const u8, suffix: []const u8): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const sfx = if (suffix.len > 0) (std.fmt.allocPrint(alloc, "-{s}", .{ suffix }) catch "") else "";
    const is_color = std.mem.eql(u8, suffix, "color");
    const def_val: []const u8 = if (std.mem.eql(u8, suffix, "style")) "none" else if (is_color) gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)") else "0px";
    const kt = std.fmt.allocPrint(alloc, "{s}-top{s}", .{ prefix, sfx }) catch "";
    const kr = std.fmt.allocPrint(alloc, "{s}-right{s}", .{ prefix, sfx }) catch "";
    const kb = std.fmt.allocPrint(alloc, "{s}-bottom{s}", .{ prefix, sfx }) catch "";
    const kl = std.fmt.allocPrint(alloc, "{s}-left{s}", .{ prefix, sfx }) catch "";
    return gcsShorten4(
        alloc,
        gcsResolveBoxSide(ctx, alloc, cmap, kt, def_val, is_color),
        gcsResolveBoxSide(ctx, alloc, cmap, kr, def_val, is_color),
        gcsResolveBoxSide(ctx, alloc, cmap, kb, def_val, is_color),
        gcsResolveBoxSide(ctx, alloc, cmap, kl, def_val, is_color),
    );
}

fn gcsSerializeBorderRadius(ctx_raw: *JSContext!, alloc: std.mem.Allocator, cmap: JSValue): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const corners: [4][]const u8 = [
        "border-top-left-radius",
        "border-top-right-radius",
        "border-bottom-right-radius",
        "border-bottom-left-radius",
    ];
    let hx: [4][]const u8 = ["0px", "0px", "0px", "0px"];
    let hy: [4][]const u8 = ["0px", "0px", "0px", "0px"];
    let diff = false;
    let i: usize = 0;
    while (i < 4) : (i += 1) {
        const raw = gcsTrim(gcsMapGetDef(ctx, alloc, cmap, corners[i], "0px"));
        const parts = gcsSplitTopLevelWs(alloc, raw);
        hx[i] = if (parts.len > 0 && parts[0].len > 0) parts[0] else "0px";
        hy[i] = if (parts.len > 1 && parts[1].len > 0) parts[1] else hx[i];
        if (!std.mem.eql(u8, hy[i], hx[i])) diff = true;
    }
    const left = gcsShorten4(alloc, hx[0], hx[1], hx[2], hx[3]);
    if (!diff) return left;
    const right = gcsShorten4(alloc, hy[0], hy[1], hy[2], hy[3]);
    return std.fmt.allocPrint(alloc, "{s} / {s}", .{ left, right }) catch left;
}

@c fn qjs_gcs_shorthand_lookup_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    * = magic;
    if (argc < 1) return jsNewString(ctx, "");
    const cmap = unsafe { func_data[0] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) {
        gcsClearEx(ctx);
        return jsNewString(ctx, "");
    }
    defer JS_FreeCString(ctx, ptr);
    const lh = unsafe { ptr.?[0..len] };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const s = gcsMapGetDef(ctx, arena.allocator(), cmap, lh, "");
    return jsNewString(ctx, s);
}

@c fn qjs_gcs_shorthand_def_cb(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val;
    if (argc < 1) return jsNewString(ctx, "");
    const cmap = unsafe { func_data[0] };
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, unsafe { argv[0] }, 0);
    if (ptr == null) {
        gcsClearEx(ctx);
        return jsNewString(ctx, "");
    }
    defer JS_FreeCString(ctx, ptr);
    const lh = unsafe { ptr.?[0..len] };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const v_opt = gcsMapGetOpt(ctx, alloc, cmap, lh);
    if (magic == 1) {
        // animation defaults
        if (v_opt != null) {
            const val_s = v_opt.?;
            if (val_s.len > 0 && !std.mem.eql(u8, val_s, "initial") && !std.mem.eql(u8, val_s, "unset")) {
                return jsNewString(ctx, val_s);
            }
        }
        if (std.mem.eql(u8, lh, "animation-duration") || std.mem.eql(u8, lh, "animation-timeline")) return jsNewString(ctx, "auto");
        if (std.mem.eql(u8, lh, "animation-timing-function")) return jsNewString(ctx, "ease");
        if (std.mem.eql(u8, lh, "animation-delay")) return jsNewString(ctx, "0s");
        if (std.mem.eql(u8, lh, "animation-iteration-count")) return jsNewString(ctx, "1");
        if (std.mem.eql(u8, lh, "animation-direction") || std.mem.eql(u8, lh, "animation-range-start") || std.mem.eql(u8, lh, "animation-range-end")) return jsNewString(ctx, "normal");
        if (std.mem.eql(u8, lh, "animation-fill-mode") || std.mem.eql(u8, lh, "animation-name")) return jsNewString(ctx, "none");
        if (std.mem.eql(u8, lh, "animation-play-state")) return jsNewString(ctx, "running");
        return jsNewString(ctx, "");
    }
    if (magic == 2) {
        // transition defaults
        if (v_opt != null) {
            const val_s = v_opt.?;
            if (val_s.len > 0 && !std.mem.eql(u8, val_s, "initial") && !std.mem.eql(u8, val_s, "unset")) {
                return jsNewString(ctx, val_s);
            }
        }
        if (std.mem.eql(u8, lh, "transition-property")) return jsNewString(ctx, "all");
        if (std.mem.eql(u8, lh, "transition-duration") || std.mem.eql(u8, lh, "transition-delay")) return jsNewString(ctx, "0s");
        if (std.mem.eql(u8, lh, "transition-timing-function")) return jsNewString(ctx, "ease");
        if (std.mem.eql(u8, lh, "transition-behavior")) return jsNewString(ctx, "normal");
        return jsNewString(ctx, "");
    }
    if (magic == 3) {
        // white-space
        if (v_opt != null && v_opt.?.len > 0) return jsNewString(ctx, v_opt.?);
        return jsNewString(ctx, if (std.mem.eql(u8, lh, "white-space-collapse")) "collapse" else "wrap");
    }
    if (magic == 4) {
        // text-spacing / font-variant
        if (v_opt != null && v_opt.?.len > 0) return jsNewString(ctx, v_opt.?);
        return jsNewString(ctx, "normal");
    }
    if (magic == 5) {
        // text-wrap
        if (v_opt != null && v_opt.?.len > 0) return jsNewString(ctx, v_opt.?);
        return jsNewString(ctx, if (std.mem.eql(u8, lh, "text-wrap-mode")) "wrap" else "auto");
    }
    return jsNewString(ctx, "");
}

fn gcsCallSerializeShorthand(ctx_raw: *JSContext!, alloc: std.mem.Allocator, global_obj: JSValue, cmap: JSValue, name: []const u8, magic: i32): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const ser_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_serializeShorthand");
    defer JS_FreeValue(ctx, ser_fn);
    if (!JS_IsFunction(ctx, ser_fn)) return null;
    let fdata: [1]JSValue = [cmap];
    const cb = if (magic == 0)
        JS_NewCFunctionData2(ctx, qjs_gcs_shorthand_lookup_cb, "", 1, 0, 1, unsafe { @ptrCast(&fdata[0]) })
    else
        JS_NewCFunctionData2(ctx, qjs_gcs_shorthand_def_cb, "", 1, magic, 1, unsafe { @ptrCast(&fdata[0]) });
    defer JS_FreeValue(ctx, cb);
    const jn = jsNewString(ctx, name);
    defer JS_FreeValue(ctx, jn);
    let args: [2]JSValue = [jn, cb];
    const r = JS_Call(ctx, ser_fn, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    if (jsIsException(r)) {
        gcsClearEx(ctx);
        return null;
    }
    defer JS_FreeValue(ctx, r);
    if (gcsIsNullOrUndef(r)) return null;
    let slen: usize = 0;
    const sptr = JS_ToCStringLen2(ctx, &slen, r, 0);
    if (sptr == null) {
        gcsClearEx(ctx);
        return null;
    }
    defer JS_FreeCString(ctx, sptr);
    const sslice = unsafe { sptr.?[0..slen] };
    return unsafe { alloc.dupe(u8, sslice) } catch null;
}

fn gcsIsRangeKeyword(s: []const u8): bool {
    return gcsEqlCI(s, "cover") || gcsEqlCI(s, "contain") || gcsEqlCI(s, "entry") ||
        gcsEqlCI(s, "exit") || gcsEqlCI(s, "entry-crossing") || gcsEqlCI(s, "exit-crossing");
}

fn gcsMapFontWidthKw(raw_low: []const u8): []const u8 {
    if (std.mem.eql(u8, raw_low, "50%")) return "ultra-condensed";
    if (std.mem.eql(u8, raw_low, "62.5%")) return "extra-condensed";
    if (std.mem.eql(u8, raw_low, "75%")) return "condensed";
    if (std.mem.eql(u8, raw_low, "87.5%")) return "semi-condensed";
    if (std.mem.eql(u8, raw_low, "100%")) return "normal";
    if (std.mem.eql(u8, raw_low, "112.5%")) return "semi-expanded";
    if (std.mem.eql(u8, raw_low, "125%")) return "expanded";
    if (std.mem.eql(u8, raw_low, "150%")) return "extra-expanded";
    if (std.mem.eql(u8, raw_low, "200%")) return "ultra-expanded";
    return raw_low;
}

fn gcsGetShorthandComputed(ctx_raw: *JSContext!, alloc: std.mem.Allocator, global_obj: JSValue, cmap: JSValue, name: []const u8): ([]const u8)? {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };

    if (std.mem.eql(u8, name, "margin") || std.mem.eql(u8, name, "padding")) {
        return gcsSerializeBoxShorthand(ctx, alloc, cmap, name, "");
    }
    if (std.mem.eql(u8, name, "border-width")) return gcsSerializeBoxShorthand(ctx, alloc, cmap, "border", "width");
    if (std.mem.eql(u8, name, "border-style")) return gcsSerializeBoxShorthand(ctx, alloc, cmap, "border", "style");
    if (std.mem.eql(u8, name, "border-color")) return gcsSerializeBoxShorthand(ctx, alloc, cmap, "border", "color");
    if (std.mem.eql(u8, name, "border-radius")) return gcsSerializeBorderRadius(ctx, alloc, cmap);

    let c0: []const u8 = "";
    let c1: []const u8 = "";
    if (std.mem.eql(u8, name, "border-top-radius") || std.mem.eql(u8, name, "border-block-start-radius")) {
        c0 = "border-top-left-radius"; c1 = "border-top-right-radius";
    } else if (std.mem.eql(u8, name, "border-bottom-radius") || std.mem.eql(u8, name, "border-block-end-radius")) {
        c0 = "border-bottom-left-radius"; c1 = "border-bottom-right-radius";
    } else if (std.mem.eql(u8, name, "border-left-radius") || std.mem.eql(u8, name, "border-inline-start-radius")) {
        c0 = "border-top-left-radius"; c1 = "border-bottom-left-radius";
    } else if (std.mem.eql(u8, name, "border-right-radius") || std.mem.eql(u8, name, "border-inline-end-radius")) {
        c0 = "border-top-right-radius"; c1 = "border-bottom-right-radius";
    }
    if (c0.len > 0) {
        const p0 = gcsSplitWs(alloc, gcsTrim(gcsMapGetDef(ctx, alloc, cmap, c0, "0px")));
        const p1 = gcsSplitWs(alloc, gcsTrim(gcsMapGetDef(ctx, alloc, cmap, c1, "0px")));
        const h0 = if (p0.len > 0 && p0[0].len > 0) p0[0] else "0px";
        const v0 = if (p0.len > 1 && p0[1].len > 0) p0[1] else h0;
        const h1 = if (p1.len > 0 && p1[0].len > 0) p1[0] else "0px";
        const v1 = if (p1.len > 1 && p1[1].len > 0) p1[1] else h1;
        const hs = if (std.mem.eql(u8, h0, h1)) h0 else (std.fmt.allocPrint(alloc, "{s} {s}", .{ h0, h1 }) catch h0);
        const vs = if (std.mem.eql(u8, v0, v1)) v0 else (std.fmt.allocPrint(alloc, "{s} {s}", .{ v0, v1 }) catch v0);
        return if (std.mem.eql(u8, hs, vs)) hs else (std.fmt.allocPrint(alloc, "{s} / {s}", .{ hs, vs }) catch hs);
    }

    if (std.mem.eql(u8, name, "gap") || std.mem.eql(u8, name, "grid-gap")) {
        const rg = gcsMapGetDef(ctx, alloc, cmap, "row-gap", "normal");
        const cg = gcsMapGetDef(ctx, alloc, cmap, "column-gap", "normal");
        return if (std.mem.eql(u8, rg, cg)) rg else (std.fmt.allocPrint(alloc, "{s} {s}", .{ rg, cg }) catch rg);
    }
    if (std.mem.eql(u8, name, "grid-row-gap")) return gcsMapGetDef(ctx, alloc, cmap, "row-gap", "normal");
    if (std.mem.eql(u8, name, "grid-column-gap")) return gcsMapGetDef(ctx, alloc, cmap, "column-gap", "normal");
    if (std.mem.eql(u8, name, "grid-row") || std.mem.eql(u8, name, "grid-column") ||
        std.mem.eql(u8, name, "grid-area") || std.mem.eql(u8, name, "mask")) {
        if (res := gcsCallSerializeShorthand(ctx, alloc, global_obj, cmap, name, 0)) return res;
    }
    if (std.mem.eql(u8, name, "outline")) {
        const ow = gcsMapGetDef(ctx, alloc, cmap, "outline-width", "3px");
        const os = gcsMapGetDef(ctx, alloc, cmap, "outline-style", "none");
        const oc = gcsMapGetDef(ctx, alloc, cmap, "outline-color", "invert");
        return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ ow, os, oc }) catch ow;
    }
    if (std.mem.eql(u8, name, "contain-intrinsic-size")) {
        const w = gcsMapGetDef(ctx, alloc, cmap, "contain-intrinsic-width", "none");
        const h = gcsMapGetDef(ctx, alloc, cmap, "contain-intrinsic-height", "none");
        return if (std.mem.eql(u8, w, h)) w else (std.fmt.allocPrint(alloc, "{s} {s}", .{ w, h }) catch w);
    }
    if (std.mem.eql(u8, name, "scroll-margin")) {
        return gcsShorten4(
            alloc,
            gcsMapGetDef(ctx, alloc, cmap, "scroll-margin-top", "0px"),
            gcsMapGetDef(ctx, alloc, cmap, "scroll-margin-right", "0px"),
            gcsMapGetDef(ctx, alloc, cmap, "scroll-margin-bottom", "0px"),
            gcsMapGetDef(ctx, alloc, cmap, "scroll-margin-left", "0px"),
        );
    }
    if (std.mem.eql(u8, name, "scroll-padding")) {
        return gcsShorten4(
            alloc,
            gcsMapGetDef(ctx, alloc, cmap, "scroll-padding-top", "auto"),
            gcsMapGetDef(ctx, alloc, cmap, "scroll-padding-right", "auto"),
            gcsMapGetDef(ctx, alloc, cmap, "scroll-padding-bottom", "auto"),
            gcsMapGetDef(ctx, alloc, cmap, "scroll-padding-left", "auto"),
        );
    }
    if (std.mem.eql(u8, name, "scroll-margin-block") || std.mem.eql(u8, name, "scroll-margin-inline") ||
        std.mem.eql(u8, name, "margin-block") || std.mem.eql(u8, name, "margin-inline") ||
        std.mem.eql(u8, name, "padding-block") || std.mem.eql(u8, name, "padding-inline")) {
        const ks = std.fmt.allocPrint(alloc, "{s}-start", .{ name }) catch "";
        const ke = std.fmt.allocPrint(alloc, "{s}-end", .{ name }) catch "";
        const s = gcsMapGetDef(ctx, alloc, cmap, ks, "0px");
        const e = gcsMapGetDef(ctx, alloc, cmap, ke, "0px");
        return if (std.mem.eql(u8, s, e)) s else (std.fmt.allocPrint(alloc, "{s} {s}", .{ s, e }) catch s);
    }
    if (std.mem.eql(u8, name, "scroll-padding-block") || std.mem.eql(u8, name, "scroll-padding-inline") ||
        std.mem.eql(u8, name, "inset-block") || std.mem.eql(u8, name, "inset-inline")) {
        const ks = std.fmt.allocPrint(alloc, "{s}-start", .{ name }) catch "";
        const ke = std.fmt.allocPrint(alloc, "{s}-end", .{ name }) catch "";
        const s = gcsMapGetDef(ctx, alloc, cmap, ks, "auto");
        const e = gcsMapGetDef(ctx, alloc, cmap, ke, "auto");
        return if (std.mem.eql(u8, s, e)) s else (std.fmt.allocPrint(alloc, "{s} {s}", .{ s, e }) catch s);
    }
    if (std.mem.eql(u8, name, "inset")) {
        return gcsShorten4(
            alloc,
            gcsMapGetDef(ctx, alloc, cmap, "top", "auto"),
            gcsMapGetDef(ctx, alloc, cmap, "right", "auto"),
            gcsMapGetDef(ctx, alloc, cmap, "bottom", "auto"),
            gcsMapGetDef(ctx, alloc, cmap, "left", "auto"),
        );
    }
    if (std.mem.startsWith(u8, name, "border-block-") || std.mem.startsWith(u8, name, "border-inline-")) {
        const is_block = std.mem.startsWith(u8, name, "border-block-");
        const base: []const u8 = if (is_block) "border-block" else "border-inline";
        const kind = name[base.len + 1..];
        if (std.mem.eql(u8, kind, "width") || std.mem.eql(u8, kind, "style") || std.mem.eql(u8, kind, "color")) {
            const def_v: []const u8 = if (std.mem.eql(u8, kind, "style")) "none" else if (std.mem.eql(u8, kind, "color")) gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)") else "0px";
            const ks = std.fmt.allocPrint(alloc, "{s}-start-{s}", .{ base, kind }) catch "";
            const ke = std.fmt.allocPrint(alloc, "{s}-end-{s}", .{ base, kind }) catch "";
            const s = gcsMapGetDef(ctx, alloc, cmap, ks, def_v);
            const e = gcsMapGetDef(ctx, alloc, cmap, ke, def_v);
            return if (std.mem.eql(u8, s, e)) s else (std.fmt.allocPrint(alloc, "{s} {s}", .{ s, e }) catch s);
        }
    }
    if (std.mem.eql(u8, name, "border-top") || std.mem.eql(u8, name, "border-right") ||
        std.mem.eql(u8, name, "border-bottom") || std.mem.eql(u8, name, "border-left") ||
        std.mem.eql(u8, name, "border-block-start") || std.mem.eql(u8, name, "border-block-end") ||
        std.mem.eql(u8, name, "border-inline-start") || std.mem.eql(u8, name, "border-inline-end")) {
        const kw = std.fmt.allocPrint(alloc, "{s}-width", .{ name }) catch "";
        const ks = std.fmt.allocPrint(alloc, "{s}-style", .{ name }) catch "";
        const kc = std.fmt.allocPrint(alloc, "{s}-color", .{ name }) catch "";
        const w = gcsMapGetDef(ctx, alloc, cmap, kw, "0px");
        const st = gcsMapGetDef(ctx, alloc, cmap, ks, "none");
        const def_c = gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)");
        const c = gcsMapGetDef(ctx, alloc, cmap, kc, def_c);
        return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ w, st, c }) catch w;
    }
    if (std.mem.eql(u8, name, "border-block") || std.mem.eql(u8, name, "border-inline")) {
        const def_c = gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)");
        const sw = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "{s}-start-width", .{ name }) catch "", "0px");
        const ss = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "{s}-start-style", .{ name }) catch "", "none");
        const sc = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "{s}-start-color", .{ name }) catch "", def_c);
        const ew = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "{s}-end-width", .{ name }) catch "", "0px");
        const es = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "{s}-end-style", .{ name }) catch "", "none");
        const ec = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "{s}-end-color", .{ name }) catch "", def_c);
        if (std.mem.eql(u8, sw, ew) && std.mem.eql(u8, ss, es) && std.mem.eql(u8, sc, ec)) {
            return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ sw, ss, sc }) catch sw;
        }
        return "";
    }
    if (std.mem.eql(u8, name, "place-content") || std.mem.eql(u8, name, "place-items") || std.mem.eql(u8, name, "place-self")) {
        const kind = name[6..];
        const def_v: []const u8 = if (std.mem.eql(u8, kind, "self")) "auto" else "normal";
        const a = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "align-{s}", .{ kind }) catch "", def_v);
        const j = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "justify-{s}", .{ kind }) catch "", def_v);
        return if (std.mem.eql(u8, a, j)) a else (std.fmt.allocPrint(alloc, "{s} {s}", .{ a, j }) catch a);
    }
    if (std.mem.eql(u8, name, "flex-flow")) {
        const fd = gcsMapGetDef(ctx, alloc, cmap, "flex-direction", "row");
        const fw = gcsMapGetDef(ctx, alloc, cmap, "flex-wrap", "nowrap");
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ fd, fw }) catch fd;
    }
    if (std.mem.eql(u8, name, "grid-lanes")) {
        const gr = gcsMapGetDef(ctx, alloc, cmap, "grid-template-rows", "none");
        const gc = gcsMapGetDef(ctx, alloc, cmap, "grid-template-columns", "none");
        const ga = gcsMapGetDef(ctx, alloc, cmap, "grid-template-areas", "none");
        const gd = gcsCanonicalizeGridLanesDirection(alloc, gcsMapGetDef(ctx, alloc, cmap, "grid-lanes-direction", "normal"));
        return gcsSerializeGridLanes(alloc, gr, gc, ga, gd);
    }
    if (std.mem.eql(u8, name, "background-position")) {
        if (gcsMapHas(ctx, cmap, "background-position")) return gcsMapGetDef(ctx, alloc, cmap, "background-position", "0% 0%");
        const x = gcsMapGetDef(ctx, alloc, cmap, "background-position-x", "0%");
        const y = gcsMapGetDef(ctx, alloc, cmap, "background-position-y", "0%");
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ x, y }) catch x;
    }
    if (std.mem.eql(u8, name, "flex")) {
        const fg = gcsMapGetDef(ctx, alloc, cmap, "flex-grow", "0");
        const fs = gcsMapGetDef(ctx, alloc, cmap, "flex-shrink", "1");
        const fb = gcsMapGetDef(ctx, alloc, cmap, "flex-basis", "auto");
        return std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ fg, fs, fb }) catch fg;
    }
    if (std.mem.eql(u8, name, "animation")) {
        if (res := gcsCallSerializeShorthand(ctx, alloc, global_obj, cmap, "animation", 1)) return res;
    }
    if (std.mem.eql(u8, name, "transition")) {
        if (res := gcsCallSerializeShorthand(ctx, alloc, global_obj, cmap, "transition", 2)) return res;
    }
    if (std.mem.eql(u8, name, "white-space")) {
        if (res := gcsCallSerializeShorthand(ctx, alloc, global_obj, cmap, "white-space", 3)) return res;
    }
    if (std.mem.eql(u8, name, "text-spacing")) {
        if (res := gcsCallSerializeShorthand(ctx, alloc, global_obj, cmap, "text-spacing", 4)) return res;
    }
    if (std.mem.eql(u8, name, "text-wrap")) {
        if (res := gcsCallSerializeShorthand(ctx, alloc, global_obj, cmap, "text-wrap", 5)) return res;
    }
    if (std.mem.eql(u8, name, "overflow")) {
        const ox = gcsMapGetDef(ctx, alloc, cmap, "overflow-x", "visible");
        const oy = gcsMapGetDef(ctx, alloc, cmap, "overflow-y", "visible");
        return if (std.mem.eql(u8, ox, oy)) ox else (std.fmt.allocPrint(alloc, "{s} {s}", .{ ox, oy }) catch ox);
    }
    if (std.mem.eql(u8, name, "font")) {
        const fst = gcsMapGetDef(ctx, alloc, cmap, "font-style", "normal");
        const fvc = gcsMapGetDef(ctx, alloc, cmap, "font-variant-caps", "normal");
        const fwt = gcsMapGetDef(ctx, alloc, cmap, "font-weight", "400");
        const fwd_raw = gcsMapGetOpt(ctx, alloc, cmap, "font-width") ?? gcsMapGetOpt(ctx, alloc, cmap, "font-stretch") ?? "100%";
        const fwd = gcsMapFontWidthKw(gcsToLowerAlloc(alloc, fwd_raw));
        const fsz = gcsMapGetDef(ctx, alloc, cmap, "font-size", "16px");
        const lh = gcsMapGetDef(ctx, alloc, cmap, "line-height", "normal");
        const ff = gcsMapGetDef(ctx, alloc, cmap, "font-family", "sans-serif");
        let buf = OwnedBytes.init(alloc);
        if (!std.mem.eql(u8, fst, "normal")) { buf.appendSlice(fst) catch {}; buf.appendByte(' ') catch {}; }
        if (std.mem.eql(u8, fvc, "small-caps")) { buf.appendSlice("small-caps ") catch {}; }
        if (!std.mem.eql(u8, fwt, "400") && !std.mem.eql(u8, fwt, "normal")) { buf.appendSlice(fwt) catch {}; buf.appendByte(' ') catch {}; }
        if (!std.mem.eql(u8, fwd, "100%") && !std.mem.eql(u8, fwd, "normal")) { buf.appendSlice(fwd) catch {}; buf.appendByte(' ') catch {}; }
        if (!std.mem.eql(u8, lh, "normal")) {
            buf.appendSlice(fsz) catch {};
            buf.appendSlice(" / ") catch {};
            buf.appendSlice(lh) catch {};
        } else {
            buf.appendSlice(fsz) catch {};
        }
        buf.appendByte(' ') catch {};
        buf.appendSlice(ff) catch {};
        const owned = buf.toOwnedSlice() catch return fsz;
    return owned;
    }
    if (std.mem.eql(u8, name, "font-variant")) {
        if (res := gcsCallSerializeShorthand(ctx, alloc, global_obj, cmap, "font-variant", 4)) return res;
    }
    if (std.mem.eql(u8, name, "animation-range")) {
        const rs_arr = gcsSplitCommaTrim(alloc, gcsMapGetDef(ctx, alloc, cmap, "animation-range-start", "normal"));
        const re_arr = gcsSplitCommaTrim(alloc, gcsMapGetDef(ctx, alloc, cmap, "animation-range-end", "normal"));
        const n = if (rs_arr.len > re_arr.len) rs_arr.len else re_arr.len;
        let out = OwnedBytes.init(alloc);
        let i: usize = 0;
        while (i < n) : (i += 1) {
            if (i > 0) out.appendSlice(", ") catch {};
            const rs = if (rs_arr.len > 0 && rs_arr[i % rs_arr.len].len > 0) rs_arr[i % rs_arr.len] else "normal";
            const re = if (re_arr.len > 0 && re_arr[i % re_arr.len].len > 0) re_arr[i % re_arr.len] else "normal";
            const rs_toks = gcsSplitWs(alloc, rs);
            const re_toks = gcsSplitWs(alloc, re);
            const rs_range = if (rs_toks.len >= 1 && gcsIsRangeKeyword(rs_toks[0])) gcsToLowerAlloc(alloc, rs_toks[0]) else "";
            if (std.mem.eql(u8, rs, "normal") && std.mem.eql(u8, re, "normal")) {
                out.appendSlice("normal") catch {};
            } else if (std.mem.eql(u8, re, "normal") && rs_range.len == 0 && rs_toks.len == 1) {
                out.appendSlice(rs) catch {};
            } else if (rs_range.len > 0 && rs_toks.len == 1 &&
                       ((re_toks.len == 1 && gcsEqlCI(re_toks[0], rs_range)) ||
                        (re_toks.len == 2 && gcsEqlCI(re_toks[0], rs_range) && std.mem.eql(u8, re_toks[1], "100%")))) {
                out.appendSlice(rs) catch {};
            } else {
                out.appendSlice(rs) catch {};
                out.appendByte(' ') catch {};
                out.appendSlice(re) catch {};
            }
        }
        return out.toOwnedSlice() catch "normal";
    }
    if (std.mem.eql(u8, name, "text-decoration")) {
        const el_col = gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)");
        const tdl = gcsMapGetDef(ctx, alloc, cmap, "text-decoration-line", "none");
        const tds = gcsMapGetDef(ctx, alloc, cmap, "text-decoration-style", "solid");
        const tdt = gcsMapGetDef(ctx, alloc, cmap, "text-decoration-thickness", "auto");
        const tdc = gcsMapGetDef(ctx, alloc, cmap, "text-decoration-color", el_col);
        let out = OwnedBytes.init(alloc);
        if (!std.mem.eql(u8, tdl, "none")) out.appendSlice(tdl) catch {};
        if (!std.mem.eql(u8, tds, "solid")) { if (out.items.len > 0) out.appendByte(' ') catch {}; out.appendSlice(tds) catch {}; }
        if (!std.mem.eql(u8, tdt, "auto")) { if (out.items.len > 0) out.appendByte(' ') catch {}; out.appendSlice(tdt) catch {}; }
        if (!std.mem.eql(u8, tdc, "currentcolor") && !std.mem.eql(u8, tdc, el_col)) {
            if (out.items.len > 0) out.appendByte(' ') catch {};
            out.appendSlice(tdc) catch {};
        }
        return if (out.items.len > 0) (out.toOwnedSlice() catch "none") else "none";
    }
    if (std.mem.eql(u8, name, "text-emphasis")) {
        const el_col = gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)");
        const tes = gcsMapGetDef(ctx, alloc, cmap, "text-emphasis-style", "none");
        let tec = gcsMapGetDef(ctx, alloc, cmap, "text-emphasis-color", el_col);
        if (std.mem.eql(u8, tec, "currentcolor")) tec = el_col;
        return std.fmt.allocPrint(alloc, "{s} {s}", .{ tes, tec }) catch tes;
    }
    if (std.mem.eql(u8, name, "list-style")) {
        const pos = gcsMapGetDef(ctx, alloc, cmap, "list-style-position", "outside");
        const img = gcsMapGetDef(ctx, alloc, cmap, "list-style-image", "none");
        const typ = gcsMapGetDef(ctx, alloc, cmap, "list-style-type", "disc");
        let out = OwnedBytes.init(alloc);
        if (!std.mem.eql(u8, pos, "outside")) out.appendSlice(pos) catch {};
        if (!std.mem.eql(u8, img, "none")) { if (out.items.len > 0) out.appendByte(' ') catch {}; out.appendSlice(img) catch {}; }
        if (!std.mem.eql(u8, typ, "disc")) { if (out.items.len > 0) out.appendByte(' ') catch {}; out.appendSlice(typ) catch {}; }
        return if (out.items.len > 0) (out.toOwnedSlice() catch "outside none disc") else "outside none disc";
    }
    if (std.mem.eql(u8, name, "column-rule") || std.mem.eql(u8, name, "row-rule") || std.mem.eql(u8, name, "rule")) {
        const w = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "{s}-width", .{ name }) catch "", "0px");
        const st = gcsMapGetDef(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "{s}-style", .{ name }) catch "", "none");
        const def_c = gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)");
        const raw_c = gcsMapGetOpt(ctx, alloc, cmap, std.fmt.allocPrint(alloc, "{s}-color", .{ name }) catch "");
        const c = if (raw_c == null || gcsEqlCI(raw_c.?, "currentcolor")) def_c else raw_c.?;
        return if (std.mem.eql(u8, st, "none")) (std.fmt.allocPrint(alloc, "{s} {s}", .{ w, c }) catch w) else (std.fmt.allocPrint(alloc, "{s} {s} {s}", .{ w, st, c }) catch w);
    }
    if (std.mem.eql(u8, name, "columns")) {
        const w = gcsMapGetDef(ctx, alloc, cmap, "column-width", "auto");
        const c = gcsMapGetDef(ctx, alloc, cmap, "column-count", "auto");
        const h = gcsMapGetDef(ctx, alloc, cmap, "column-height", "auto");
        const left = if (std.mem.eql(u8, w, "auto") && std.mem.eql(u8, c, "auto")) "auto" else if (std.mem.eql(u8, w, "auto")) c else if (std.mem.eql(u8, c, "auto")) w else (std.fmt.allocPrint(alloc, "{s} {s}", .{ w, c }) catch w);
        return if (std.mem.eql(u8, h, "auto")) left else (std.fmt.allocPrint(alloc, "{s} / {s}", .{ left, h }) catch left);
    }
    if (std.mem.eql(u8, name, "container")) {
        const cn = gcsMapGetDef(ctx, alloc, cmap, "container-name", "none");
        const ct = gcsMapGetDef(ctx, alloc, cmap, "container-type", "normal");
        return if (std.mem.eql(u8, ct, "normal")) cn else (std.fmt.allocPrint(alloc, "{s} / {s}", .{ cn, ct }) catch cn);
    }
    if (std.mem.eql(u8, name, "position-try")) {
        const o = gcsMapGetDef(ctx, alloc, cmap, "position-try-order", "normal");
        const f = gcsMapGetDef(ctx, alloc, cmap, "position-try-fallbacks", "none");
        return if (std.mem.eql(u8, o, "normal")) f else (std.fmt.allocPrint(alloc, "{s} {s}", .{ o, f }) catch f);
    }
    return null;
}

fn gcsGetDefaultOriginComputed(ctx_raw: *JSContext!, alloc: std.mem.Allocator, global_obj: JSValue, element: JSValue, cmap: JSValue): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const box_w = gcsComputeUsedWidthPx(ctx, global_obj, element, 0.0);
    const fs_s = gcsMapGetDef(ctx, alloc, cmap, "font-size", "16px");
    const fs = gcsEvalCssLengthExpr(ctx, global_obj, fs_s, 16.0, 16.0) ?? 16.0;
    const h_s = gcsMapGetDef(ctx, alloc, cmap, "height", "0px");
    const box_h = gcsEvalCssLengthExpr(ctx, global_obj, h_s, 0.0, fs) ?? 0.0;
    const ox = gcsFormatCssPx(ctx, alloc, global_obj, box_w * 0.5);
    const oy = gcsFormatCssPx(ctx, alloc, global_obj, box_h * 0.5);
    return std.fmt.allocPrint(alloc, "{s} {s}", .{ ox, oy }) catch "0px 0px";
}

fn gcsIsSvgElement(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue): bool {
    if (!gcsIsObj(element)) return false;
    let tag = gcsGetStrProp(ctx, alloc, element, "localName");
    if (tag.len == 0) tag = gcsGetStrProp(ctx, alloc, element, "tagName");
    const tlen = tag.len;
    if (tlen == 0 || tlen > 14) return false;
    const c0 = std.ascii.toLower(tag[0]);
    switch (c0) {
        'c', 'd', 'e', 'f', 'g', 'i', 'l', 'm', 'p', 'r', 's', 't', 'u' => {},
        * => return false,
    }
    if (tlen == 1) return c0 == 'g';
    if (tlen == 2) return false;
    const low = gcsToLowerAlloc(alloc, tag);
    return switch (c0) {
        'c' => std.mem.eql(u8, low, "circle") || std.mem.eql(u8, low, "clippath"),
        'd' => std.mem.eql(u8, low, "defs"),
        'e' => std.mem.eql(u8, low, "ellipse"),
        'f' => std.mem.eql(u8, low, "foreignobject"),
        'i' => std.mem.eql(u8, low, "image"),
        'l' => std.mem.eql(u8, low, "line") || std.mem.eql(u8, low, "lineargradient"),
        'm' => std.mem.eql(u8, low, "marker") || std.mem.eql(u8, low, "mask"),
        'p' => std.mem.eql(u8, low, "path") || std.mem.eql(u8, low, "polygon") || std.mem.eql(u8, low, "polyline") || std.mem.eql(u8, low, "pattern"),
        'r' => std.mem.eql(u8, low, "rect") || std.mem.eql(u8, low, "radialgradient"),
        's' => std.mem.eql(u8, low, "svg") || std.mem.eql(u8, low, "stop") || std.mem.eql(u8, low, "symbol") || std.mem.eql(u8, low, "switch"),
        't' => std.mem.eql(u8, low, "text") || std.mem.eql(u8, low, "tspan"),
        'u' => std.mem.eql(u8, low, "use"),
        * => false,
    };
}

fn gcsIsSvgPresentationProp(lower: []const u8): bool {
    const props: [44][]const u8 = [
        "alignment-baseline", "baseline-shift", "clip", "clip-path", "clip-rule", "color",
        "color-interpolation-filters", "cursor", "direction", "display", "dominant-baseline",
        "fill", "fill-opacity", "fill-rule", "filter", "flood-color", "flood-opacity",
        "font-family", "font-size", "font-size-adjust", "font-stretch", "font-style", "font-weight",
        "glyph-orientation-vertical", "kerning", "letter-spacing", "lighting-color", "opacity",
        "overflow", "pointer-events", "stop-color", "stop-opacity", "stroke", "stroke-dasharray",
        "stroke-dashoffset", "stroke-linecap", "stroke-linejoin", "stroke-miterlimit",
        "stroke-opacity", "stroke-width", "text-anchor", "visibility", "word-spacing", "writing-mode",
    ];
    for (p of props) {
        if (std.mem.eql(u8, lower, p)) return true;
    }
    return false;
}

fn gcsLookupInlineStyleCustomProp(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue, vname: []const u8): ([]const u8)? {
    if (!gcsIsObj(element)) return null;
    const el_style = JS_GetPropertyStr(ctx, element, "style");
    defer JS_FreeValue(ctx, el_style);
    if (gcsIsObj(el_style)) {
        const gpv = JS_GetPropertyStr(ctx, el_style, "getPropertyValue");
        defer JS_FreeValue(ctx, gpv);
        if (JS_IsFunction(ctx, gpv)) {
            const j_vn = jsNewString(ctx, vname);
            defer JS_FreeValue(ctx, j_vn);
            let g_args: [1]JSValue = [j_vn];
            const sv_val = JS_Call(ctx, gpv, el_style, 1, unsafe { @ptrCast(&g_args[0]) });
            if (!jsIsException(sv_val)) {
                defer JS_FreeValue(ctx, sv_val);
                if (!gcsIsNullOrUndef(sv_val)) {
                    const sv = gcsTrim(gcsToStr(ctx, alloc, sv_val));
                    if (sv.len > 0) return sv;
                }
            } else {
                gcsClearEx(ctx);
            }
        }
    }
    let raw_style = gcsGetAttrStr(ctx, alloc, element, "style");
    if (raw_style.len == 0) {
        raw_style = gcsGetStrProp(ctx, alloc, element, "_styleCascadeText");
    }
    if (raw_style.len == 0 && gcsIsObj(el_style)) {
        raw_style = gcsGetStrProp(ctx, alloc, el_style, "cssText");
    }
    if (raw_style.len == 0) return null;
    let found: ([]const u8)? = null;
    let it = std.mem.splitScalar(u8, raw_style, ';');
    while (decl := it.next()) {
        const d = gcsTrim(decl);
        if (d.len == 0) continue;
        if (colon := std.mem.indexOfScalar(u8, d, ':')) {
            const prop = gcsTrim(d[0..colon]);
            if (std.mem.eql(u8, prop, vname)) {
                let val = gcsTrim(d[colon + 1 ..]);
                if (bang := std.mem.lastIndexOfScalar(u8, val, '!')) {
                    if (gcsEqlCI(gcsTrim(val[bang + 1 ..]), "important")) {
                        val = gcsTrim(val[0..bang]);
                    }
                }
                if (val.len > 0) found = val;
            }
        }
    }
    return found;
}

fn gcsResolveVarInAttrDepth(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue, cmap: JSValue, raw: []const u8, depth_pass: usize): ([]const u8)? {
    const cur = gcsTrim(raw);
    if (depth_pass >= 8) return cur;
    let var_pos: usize? = null;
    let i: usize = 0;
    while (i + 4 <= cur.len) : (i += 1) {
        if (gcsEqlCI(cur[i .. i + 4], "var(")) {
            var_pos = i;
            break;
        }
    }
    if (var_pos == null) return cur;
    const vp = var_pos.?;
    let depth: usize = 1;
    let j: usize = vp + 4;
    let comma_pos: usize? = null;
    while (j < cur.len && depth > 0) : (j += 1) {
        const c = cur[j];
        if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            depth -= 1;
            if (depth == 0) break;
        } else if (c == ',' && depth == 1 && comma_pos == null) {
            comma_pos = j;
        }
    }
    if (depth != 0) return null;
    const name_end = comma_pos ?? j;
    const vname = gcsTrim(cur[vp + 4 .. name_end]);
    if (!std.mem.startsWith(u8, vname, "--")) return null;
    let rep_opt = gcsMapGetOpt(ctx, alloc, cmap, vname);
    if (rep_opt != null && gcsTrim(rep_opt.?).len == 0) rep_opt = null;
    if (rep_opt == null) {
        rep_opt = gcsLookupInlineStyleCustomProp(ctx, alloc, element, vname);
    }
    if (rep_opt == null) {
        if (cp := comma_pos) {
            rep_opt = gcsTrim(cur[cp + 1 .. j]);
        } else {
            return null;
        }
    }
    const rep = rep_opt.?;
    const next_s = std.fmt.allocPrint(alloc, "{s}{s}{s}", .{ cur[0..vp], rep, cur[j + 1 ..] }) catch return null;
    return gcsResolveVarInAttrDepth(ctx, alloc, element, cmap, next_s, depth_pass + 1);
}

fn gcsResolveVarInAttr(ctx: *JSContext, alloc: std.mem.Allocator, element: JSValue, cmap: JSValue, raw: []const u8): ([]const u8)? {
    return gcsResolveVarInAttrDepth(ctx, alloc, element, cmap, raw, 0);
}

fn gcsFormatClipLengthPx(alloc: std.mem.Allocator, tok: []const u8, fs_px: f64): ([]const u8)? {
    const t = gcsTrim(tok);
    if (gcsEqlCI(t, "auto")) return "auto";
    if (std.mem.eql(u8, t, "0")) return "0px";
    let unit_len: usize = 0;
    let mult: f64 = 1.0;
    if (std.ascii.endsWithIgnoreCase(t, "px")) {
        unit_len = 2;
        mult = 1.0;
    } else if (std.ascii.endsWithIgnoreCase(t, "rem")) {
        unit_len = 3;
        mult = 16.0;
    } else if (std.ascii.endsWithIgnoreCase(t, "em")) {
        unit_len = 2;
        mult = fs_px;
    } else if (std.ascii.endsWithIgnoreCase(t, "ch")) {
        unit_len = 2;
        mult = fs_px * 0.5;
    } else {
        return null;
    }
    if (t.len <= unit_len) return null;
    const num_s = t[0 .. t.len - unit_len];
    const num_v = std.fmt.parseFloat(f64, num_s) catch return null;
    const px = num_v * mult;
    const rounded = @round(px);
    if (@abs(px - rounded) < 1e-4) {
        const iv: i64 = @intFromFloat(rounded);
        return std.fmt.allocPrint(alloc, "{d}px", .{iv}) catch null;
    }
    return std.fmt.allocPrint(alloc, "{d}px", .{px}) catch null;
}

fn gcsNormalizeClipRectStr(alloc: std.mem.Allocator, val: []const u8, fs_px: f64): ([]const u8)? {
    const s = gcsTrim(val);
    if (s.len < 6 || !gcsStartsWithCI(s, "rect(") || s[s.len - 1] != ')') return null;
    const inner = gcsTrim(s[5 .. s.len - 1]);
    let parts: [4][]const u8 = ["", "", "", ""];
    let cnt: usize = 0;
    if (std.mem.indexOfScalar(u8, inner, ',') != null) {
        let it = std.mem.splitScalar(u8, inner, ',');
        while (seg := it.next()) {
            const ts = gcsTrim(seg);
            if (ts.len == 0 || cnt >= 4) return null;
            parts[cnt] = ts;
            cnt += 1;
        }
    } else {
        let it = std.mem.tokenizeAny(u8, inner, " \t\r\n");
        while (seg := it.next()) {
            if (cnt >= 4) return null;
            parts[cnt] = seg;
            cnt += 1;
        }
    }
    if (cnt != 4) return null;
    const p0 = gcsFormatClipLengthPx(alloc, parts[0], fs_px) ?? return null;
    const p1 = gcsFormatClipLengthPx(alloc, parts[1], fs_px) ?? return null;
    const p2 = gcsFormatClipLengthPx(alloc, parts[2], fs_px) ?? return null;
    const p3 = gcsFormatClipLengthPx(alloc, parts[3], fs_px) ?? return null;
    return std.fmt.allocPrint(alloc, "rect({s}, {s}, {s}, {s})", .{ p0, p1, p2, p3 }) catch null;
}

fn gcsGetComputedDefaultValue(
    ctx_raw: *JSContext!,
    alloc: std.mem.Allocator,
    global_obj: JSValue,
    element: JSValue,
    cmap: JSValue,
    normalized_pseudo: []const u8,
    lower: []const u8,
): []const u8 {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    if (std.mem.eql(u8, lower, "filter") || std.mem.eql(u8, lower, "backdrop-filter") ||
        std.mem.eql(u8, lower, "background-image") ||
        std.mem.eql(u8, lower, "contain") || std.mem.eql(u8, lower, "anchor-name") || std.mem.eql(u8, lower, "position-area") ||
        std.mem.eql(u8, lower, "text-combine-upright") || std.mem.eql(u8, lower, "bookmark-level") ||
        std.mem.eql(u8, lower, "scroll-snap-type") || std.mem.eql(u8, lower, "scroll-snap-align") ||
        std.mem.eql(u8, lower, "counter-set") || std.mem.eql(u8, lower, "offset-path") ||
        std.mem.eql(u8, lower, "d") ||
        std.mem.eql(u8, lower, "marker-start") || std.mem.eql(u8, lower, "marker-mid") ||
        std.mem.eql(u8, lower, "marker-end") || std.mem.eql(u8, lower, "vector-effect")) return "none";
    if (std.mem.eql(u8, lower, "flood-opacity") || std.mem.eql(u8, lower, "fill-opacity") ||
        std.mem.eql(u8, lower, "stroke-opacity") || std.mem.eql(u8, lower, "stop-opacity")) return "1";
    if (std.mem.eql(u8, lower, "content-visibility") || std.mem.eql(u8, lower, "visibility")) return "visible";
    if (std.mem.startsWith(u8, lower, "contain-intrinsic-")) {
        if (std.mem.eql(u8, lower, "contain-intrinsic-size")) {
            return gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, "contain-intrinsic-size") ?? "none";
        }
        return "none";
    }
    if (std.mem.eql(u8, lower, "color-scheme") ||
        std.mem.eql(u8, lower, "background-blend-mode") || std.mem.eql(u8, lower, "mix-blend-mode") ||
        std.mem.eql(u8, lower, "scroll-snap-stop") || std.mem.eql(u8, lower, "offset-position") ||
        std.mem.eql(u8, lower, "font-variant-alternates") || std.mem.eql(u8, lower, "paint-order")) return "normal";
    if (std.mem.eql(u8, lower, "position-anchor") || std.mem.eql(u8, lower, "text-box-edge") || std.mem.eql(u8, lower, "quotes") ||
        std.mem.eql(u8, lower, "overflow-anchor") || std.mem.eql(u8, lower, "forced-color-adjust") ||
        std.mem.eql(u8, lower, "isolation") || std.mem.eql(u8, lower, "scroll-axis-lock") ||
        std.mem.eql(u8, lower, "offset-anchor") || std.mem.eql(u8, lower, "offset-rotate") ||
        std.mem.eql(u8, lower, "scroll-behavior") || std.mem.eql(u8, lower, "text-rendering") ||
        std.mem.eql(u8, lower, "text-size-adjust") || std.mem.eql(u8, lower, "rx") ||
        std.mem.eql(u8, lower, "ry") || std.mem.eql(u8, lower, "shape-rendering")) return "auto";
    if (std.mem.eql(u8, lower, "text-orientation")) return "mixed";
    if (std.mem.eql(u8, lower, "perspective-origin") || std.mem.eql(u8, lower, "transform-origin")) {
        return gcsGetDefaultOriginComputed(ctx, alloc, global_obj, element, cmap);
    }
    if (std.mem.eql(u8, lower, "image-orientation")) return "from-image";
    if (std.mem.eql(u8, lower, "color-adjust") || std.mem.eql(u8, lower, "print-color-adjust")) return "economy";
    if (std.mem.eql(u8, lower, "content")) {
        return if (std.mem.eql(u8, normalized_pseudo, "::before") || std.mem.eql(u8, normalized_pseudo, "::after")) "none" else "normal";
    }
    if (std.mem.eql(u8, lower, "bookmark-state")) return "open";
    if (std.mem.eql(u8, lower, "color-interpolation")) return "srgb";
    if (std.mem.eql(u8, lower, "color-interpolation-filters")) return "linearrgb";
    if (std.mem.eql(u8, lower, "fill")) return "rgb(0, 0, 0)";
    if (std.mem.eql(u8, lower, "shape-image-threshold")) return "0";
    if (std.mem.eql(u8, lower, "shape-margin") || std.mem.eql(u8, lower, "offset-distance") ||
        std.mem.startsWith(u8, lower, "scroll-margin") ||
        std.mem.eql(u8, lower, "cx") || std.mem.eql(u8, lower, "cy") ||
        std.mem.eql(u8, lower, "x") || std.mem.eql(u8, lower, "y") || std.mem.eql(u8, lower, "r") ||
        std.mem.eql(u8, lower, "padding-top") || std.mem.eql(u8, lower, "padding-right") ||
        std.mem.eql(u8, lower, "padding-bottom") || std.mem.eql(u8, lower, "padding-left") ||
        std.mem.startsWith(u8, lower, "margin-block-") || std.mem.startsWith(u8, lower, "margin-inline-") ||
        std.mem.startsWith(u8, lower, "padding-block-") || std.mem.startsWith(u8, lower, "padding-inline-")) return "0px";
    if (std.mem.eql(u8, lower, "font-family")) return "sans-serif";
    if (std.mem.eql(u8, lower, "block-size") || std.mem.eql(u8, lower, "inline-size") ||
        std.mem.startsWith(u8, lower, "scroll-padding") || std.mem.startsWith(u8, lower, "inset-")) return "auto";
    if (std.mem.eql(u8, lower, "min-block-size") || std.mem.eql(u8, lower, "min-inline-size")) return "auto";
    if (std.mem.eql(u8, lower, "max-width") || std.mem.eql(u8, lower, "max-height") ||
        std.mem.eql(u8, lower, "max-block-size") || std.mem.eql(u8, lower, "max-inline-size")) return "none";
    if (std.mem.eql(u8, lower, "fill-rule")) return "nonzero";
    if (std.mem.eql(u8, lower, "vertical-align") || std.mem.eql(u8, lower, "alignment-baseline") ||
        std.mem.eql(u8, lower, "baseline-shift")) return "baseline";
    if (std.mem.eql(u8, lower, "clip-rule")) return "nonzero";
    if (std.mem.eql(u8, lower, "dominant-baseline") || std.mem.eql(u8, lower, "glyph-orientation-vertical") ||
        std.mem.eql(u8, lower, "kerning")) return "auto";
    if (std.mem.eql(u8, lower, "font-size-adjust") || std.mem.eql(u8, lower, "stroke-dasharray")) return "none";
    if (std.mem.eql(u8, lower, "stroke-dashoffset")) return "0px";
    if (std.mem.eql(u8, lower, "stroke-linejoin")) return "miter";
    if (std.mem.eql(u8, lower, "stroke-width")) return "1px";
    if (std.mem.eql(u8, lower, "text-anchor")) return "start";
    if (std.mem.eql(u8, lower, "pointer-events") && gcsIsSvgElement(ctx, alloc, element)) return "visiblePainted";
    if (std.mem.eql(u8, lower, "dynamic-range-limit")) return "no-limit";
    if (std.mem.eql(u8, lower, "interpolate-size")) return "numeric-only";
    if (std.mem.eql(u8, lower, "stroke-linecap")) return "butt";
    if (std.mem.eql(u8, lower, "stroke-miterlimit")) return "4";
    if (std.mem.eql(u8, lower, "border-top-color") || std.mem.eql(u8, lower, "border-right-color") ||
        std.mem.eql(u8, lower, "border-bottom-color") || std.mem.eql(u8, lower, "border-left-color")) {
        return gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)");
    }
    if (std.mem.startsWith(u8, lower, "border-block-") || std.mem.startsWith(u8, lower, "border-inline-")) {
        if (std.mem.endsWith(u8, lower, "-style")) return "none";
        if (std.mem.endsWith(u8, lower, "-width")) return "0px";
        if (std.mem.endsWith(u8, lower, "-color")) return gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)");
    }
    return "";
}

// =========================================================================
// 8. Core getPropertyValue & declTarget Methods
// =========================================================================

fn gcsApplyLazyDim(ctx: *JSContext, alloc: std.mem.Allocator, global_obj: JSValue, element: JSValue, cmap: JSValue, p_low: []const u8) {
    if (std.mem.eql(u8, p_low, "width")) {
        const f = JS_GetPropertyStr(ctx, cmap, "_lazyWidth");
        const is_lazy = JS_ToBool(ctx, f) != 0;
        JS_FreeValue(ctx, f);
        if (is_lazy) {
            * = JS_SetPropertyStr(ctx, cmap, "_lazyWidth", jsFalse());
            gcsMapSetStr(ctx, cmap, "width", gcsFormatCssPx(ctx, alloc, global_obj, gcsComputeUsedWidthPx(ctx, global_obj, element, 0.0)));
        }
    } else if (std.mem.eql(u8, p_low, "height")) {
        const f = JS_GetPropertyStr(ctx, cmap, "_lazyHeight");
        const is_lazy = JS_ToBool(ctx, f) != 0;
        JS_FreeValue(ctx, f);
        if (is_lazy) {
            * = JS_SetPropertyStr(ctx, cmap, "_lazyHeight", jsFalse());
            gcsMapSetStr(ctx, cmap, "height", gcsFormatCssPx(ctx, alloc, global_obj, gcsComputeUsedHeightPx(ctx, global_obj, element, 0.0)));
        }
    } else if (std.mem.eql(u8, p_low, "block-size")) {
        const f = JS_GetPropertyStr(ctx, cmap, "_lazyBlockSize");
        const is_lazy = JS_ToBool(ctx, f) != 0;
        JS_FreeValue(ctx, f);
        if (is_lazy) {
            * = JS_SetPropertyStr(ctx, cmap, "_lazyBlockSize", jsFalse());
            gcsMapSetStr(ctx, cmap, "block-size", gcsFormatCssPx(ctx, alloc, global_obj, gcsComputeUsedHeightPx(ctx, global_obj, element, 0.0)));
        }
    } else if (std.mem.eql(u8, p_low, "inline-size")) {
        const f = JS_GetPropertyStr(ctx, cmap, "_lazyInlineSize");
        const is_lazy = JS_ToBool(ctx, f) != 0;
        JS_FreeValue(ctx, f);
        if (is_lazy) {
            * = JS_SetPropertyStr(ctx, cmap, "_lazyInlineSize", jsFalse());
            let p_el = JS_GetPropertyStr(ctx, element, "parentElement");
            if (gcsIsNullOrUndef(p_el)) {
                JS_FreeValue(ctx, p_el);
                p_el = JS_GetPropertyStr(ctx, element, "parentNode");
            }
            defer JS_FreeValue(ctx, p_el);
            let px: f64 = 0.0;
            if (gcsIsObj(p_el) && gcsGetNodeType(ctx, p_el) == 1) {
                px = gcsComputeUsedWidthPx(ctx, global_obj, p_el, 0.0);
            } else {
                let vm_args: [1]JSValue = [element];
                const vm = gcsCallWinHelper(ctx, global_obj, "__capsurf_win_getViewportMetricsForElement", "getViewportMetricsForElement", 1, unsafe { @ptrCast(&vm_args[0]) });
                px = gcsGetNumProp(ctx, vm, "vw");
                JS_FreeValue(ctx, vm);
            }
            gcsMapSetStr(ctx, cmap, "inline-size", gcsFormatCssPx(ctx, alloc, global_obj, px));
        }
    }
}

fn gcsIsSvgPresentationDefaultOverride(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    element: JSValue,
    normalized_pseudo: []const u8,
    prop_low: []const u8,
    cv: []const u8,
): bool {
    if (normalized_pseudo.len != 0) return false;
    if (!gcsIsSvgPresentationProp(prop_low)) return false;
    if (!gcsIsSvgElement(ctx, alloc, element)) return false;
    const attr_v = gcsTrim(gcsGetAttrStr(ctx, alloc, element, prop_low));
    if (attr_v.len == 0) return false;
    if (gcsContainsAsciiCI(attr_v, "var(")) return true;
    return (std.mem.eql(u8, prop_low, "clip") && std.mem.eql(u8, cv, "auto")) ||
        (std.mem.eql(u8, prop_low, "stroke-width") && std.mem.eql(u8, cv, "1px"));
}

fn gcsValidateAndNormSvgPaintAttr(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    raw: []const u8,
): ([]const u8)? {
    const t = gcsTrim(raw);
    if (t.len == 0) return null;
    const low = gcsToLowerAlloc(alloc, t);
    if (std.mem.eql(u8, low, "none") ||
        std.mem.eql(u8, low, "currentcolor") ||
        std.mem.eql(u8, low, "context-fill") ||
        std.mem.eql(u8, low, "context-stroke") ||
        std.mem.eql(u8, low, "initial") ||
        std.mem.eql(u8, low, "inherit") ||
        std.mem.eql(u8, low, "unset") ||
        std.mem.eql(u8, low, "revert") ||
        std.mem.eql(u8, low, "revert-layer"))
    {
        return low;
    }
    if (gcsStartsWithCI(t, "url(")) {
        if (close_p := std.mem.indexOfScalar(u8, t, ')')) {
            let inner = gcsTrim(t[4..close_p]);
            if (inner.len >= 2 && ((inner[0] == '\'' && inner[inner.len - 1] == '\'') || (inner[0] == '"' && inner[inner.len - 1] == '"'))) {
                inner = inner[1 .. inner.len - 1];
            }
            const rest = gcsTrim(t[close_p + 1 ..]);
            if (rest.len == 0) {
                return std.fmt.allocPrint(alloc, "url(\"{s}\")", .{ inner }) catch t;
            }
            if (fb := gcsValidateAndNormSvgPaintAttr(ctx, alloc, rest)) {
                return std.fmt.allocPrint(alloc, "url(\"{s}\") {s}", .{ inner, fb }) catch t;
            }
            return null;
        }
        return null;
    }
    if (t.len == 0 || (t[0] >= '0' && t[0] <= '9') || (t.len > 200 && std.mem.indexOfScalar(u8, t, '(') == null)) {
        return null;
    }
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    const valid_fn = JS_GetPropertyStr(ctx, g, "__capsurf_isValidColor");
    defer JS_FreeValue(ctx, valid_fn);
    if (JS_IsFunction(ctx, valid_fn)) {
        const jv = jsNewString(ctx, t);
        defer JS_FreeValue(ctx, jv);
        let args: [1]JSValue = [jv];
        const ok = JS_Call(ctx, valid_fn, g, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(ok)) {
            gcsClearEx(ctx);
            return null;
        }
        const is_ok = JS_ToBool(ctx, ok) != 0;
        JS_FreeValue(ctx, ok);
        if (!is_ok) return null;
    }
    const norm_fn = JS_GetPropertyStr(ctx, g, "__capsurf_normalizeSingleColor");
    defer JS_FreeValue(ctx, norm_fn);
    if (JS_IsFunction(ctx, norm_fn)) {
        const jv = jsNewString(ctx, t);
        defer JS_FreeValue(ctx, jv);
        let args: [1]JSValue = [jv];
        const nr = JS_Call(ctx, norm_fn, g, 1, unsafe { @ptrCast(&args[0]) });
        if (jsIsException(nr)) {
            gcsClearEx(ctx);
            return t;
        }
        const ns = gcsToStr(ctx, alloc, nr);
        JS_FreeValue(ctx, nr);
        if (ns.len > 0) return unsafe { alloc.dupe(u8, ns) } catch t;
    }
    return t;
}

fn gcsTryResolveSvgPresentationAttr(
    ctx: *JSContext,
    alloc: std.mem.Allocator,
    element: JSValue,
    cmap: JSValue,
    normalized_pseudo: []const u8,
    lower: []const u8,
): ([]const u8)? {
    if (normalized_pseudo.len != 0) return null;
    if (!gcsIsSvgElement(ctx, alloc, element)) return null;
    if (!gcsIsSvgPresentationProp(lower)) return null;
    const attr_v = gcsTrim(gcsGetAttrStr(ctx, alloc, element, lower));
    if (attr_v.len == 0) return null;
    if (resolved_attr := gcsResolveVarInAttr(ctx, alloc, element, cmap, attr_v)) {
        if (std.mem.eql(u8, lower, "fill") || std.mem.eql(u8, lower, "stroke")) {
            return gcsValidateAndNormSvgPaintAttr(ctx, alloc, resolved_attr);
        }
        if (std.mem.eql(u8, lower, "clip")) {
            let fs_px: f64 = 16.0;
            if (fs_s := gcsMapGetOpt(ctx, alloc, cmap, "font-size")) {
                if (std.ascii.endsWithIgnoreCase(fs_s, "px") && fs_s.len > 2) {
                    fs_px = std.fmt.parseFloat(f64, fs_s[0 .. fs_s.len - 2]) catch 16.0;
                }
            }
            if (norm_clip := gcsNormalizeClipRectStr(alloc, resolved_attr, fs_px)) {
                return norm_clip;
            }
        }
        return resolved_attr;
    }
    return null;
}

fn gcsCanonicalizeGridLanesDirection(alloc: std.mem.Allocator, raw: []const u8): []const u8 {
    const low = gcsToLowerAlloc(alloc, gcsTrim(raw));
    if (low.len == 0 || std.mem.eql(u8, low, "normal")) return "normal";
    const toks = gcsSplitWs(alloc, low);
    let axis: []const u8 = "";
    let has_fill_rev = false;
    let has_track_rev = false;
    for (tk of toks) {
        if (std.mem.eql(u8, tk, "row") || std.mem.eql(u8, tk, "column")) axis = tk
        else if (std.mem.eql(u8, tk, "fill-reverse")) has_fill_rev = true
        else if (std.mem.eql(u8, tk, "track-reverse")) has_track_rev = true;
    }
    if (axis.len == 0) return low;
    if (has_fill_rev && has_track_rev) {
        return std.fmt.allocPrint(alloc, "{s} fill-reverse track-reverse", .{ axis }) catch low;
    }
    if (has_fill_rev) {
        return std.fmt.allocPrint(alloc, "{s} fill-reverse", .{ axis }) catch low;
    }
    if (has_track_rev) {
        return std.fmt.allocPrint(alloc, "{s} track-reverse", .{ axis }) catch low;
    }
    return axis;
}

fn gcsSerializeGridLanes(alloc: std.mem.Allocator, r: []const u8, c: []const u8, a: []const u8, d: []const u8): []const u8 {
    const is_row = std.mem.eql(u8, d, "row") || std.mem.startsWith(u8, d, "row ");
    const tracks = if (is_row) r else c;
    let out = OwnedBytes.init(alloc);
    if (a.len > 0 && !std.mem.eql(u8, a, "none")) {
        let cells = ManagedVec<[]const u8>.init(alloc);
        let i: usize = 0;
        while (i < a.len) {
            while (i < a.len && (a[i] == ' ' || a[i] == '\t' || a[i] == '\n' || a[i] == '\r')) : (i += 1) {}
            if (i >= a.len) break;
            if (a[i] == '"' || a[i] == '\'') {
                const q = a[i];
                i += 1;
                const start = i;
                while (i < a.len && a[i] != q) : (i += 1) {}
                const inner = gcsTrim(a[start..i]);
                if (i < a.len) i += 1;
                for (cell of gcsSplitWs(alloc, inner)) {
                    cells.push(cell) catch {};
                }
            } else {
                i += 1;
            }
        }
        if (cells.items.len > 0) {
            out.appendByte('"') catch {};
            let idx: usize = 0;
            for (ci of cells.items) {
                if (idx > 0) out.appendByte(' ') catch {};
                out.appendSlice(ci) catch {};
                idx += 1;
            }
            out.appendByte('"') catch {};
        }
    }
    if (tracks.len > 0 && !std.mem.eql(u8, tracks, "none")) {
        if (out.items.len > 0) out.appendByte(' ') catch {};
        out.appendSlice(tracks) catch {};
    }
    if (d.len > 0) {
        if (out.items.len > 0) out.appendByte(' ') catch {};
        out.appendSlice(d) catch {};
    }
    const owned = out.toOwnedSlice() catch return d;
    return owned;
}

fn gcsGetPropertyValueCore(ctx_raw: *JSContext!, alloc: std.mem.Allocator, global_obj: JSValue, state_obj: JSValue, prop_raw: []const u8): JSValue {
    let ctx: *JSContext = unsafe { @ptrFromInt(@intFromPtr(ctx_raw)) };
    const st = gcsGetNativeState(state_obj) ?? return jsNewString(ctx, "");
    const element = JS_GetPropertyStr(ctx, state_obj, "el");
    defer JS_FreeValue(ctx, element);
    const live_doc = JS_GetPropertyStr(ctx, state_obj, "doc");
    defer JS_FreeValue(ctx, live_doc);

    if (gcsIsObj(element) && !gcsIsConnected(ctx, element)) return jsNewString(ctx, "");
    const p = gcsTrim(prop_raw);
    const p_low = gcsToLowerAlloc(alloc, p);

    const existing_cmap = JS_GetPropertyStr(ctx, state_obj, "cmap");
    const cmap_is_null = gcsIsNullOrUndef(existing_cmap);
    JS_FreeValue(ctx, existing_cmap);

    if (cmap_is_null) {
        if (fast_shape := gcsTryFastShapeOutsideComputed(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, p_low)) {
            return jsNewString(ctx, fast_shape);
        }
    }
    const native_key = if (std.mem.startsWith(u8, p, "--")) p else p_low;
    if (native_val := gcsTryNativeComputedProp(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, native_key)) {
        if (std.mem.eql(u8, p_low, "grid-lanes-direction")) {
            return jsNewString(ctx, gcsCanonicalizeGridLanesDirection(alloc, native_val));
        }
        if (std.mem.eql(u8, native_val, "first baseline") && isAlignBaselineProp(p_low)) return jsNewString(ctx, "baseline");
        return jsNewString(ctx, native_val);
    }
    if (cmap_is_null) {
        if (fast_align := gcsTryFastAlignComputed(ctx, alloc, global_obj, element, st.normalized_pseudo, p_low)) {
            return jsNewString(ctx, fast_align);
        }
    }
    if (gcsIsFastSinglePart1Prop(p_low) && (cmap_is_null || gcsCheckAnimState(ctx, global_obj, element, st.normalized_pseudo, true))) {
        if (fast_sz := gcsTryFastSingleSizingComputed(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, p_low)) {
            return jsNewString(ctx, fast_sz);
        }
    }

    const cmap = gcsEnsureLiveComputed(ctx, alloc, global_obj, state_obj);
    defer JS_FreeValue(ctx, cmap);

    gcsApplyLazyDim(ctx, alloc, global_obj, element, cmap, p_low);

    if (std.mem.eql(u8, p_low, "size") || std.mem.eql(u8, p_low, "page-orientation")) return jsNewString(ctx, "");
    if (std.mem.eql(u8, p_low, "-webkit-transform") || std.mem.eql(u8, p_low, "-moz-transform")) {
        return jsNewString(ctx, gcsMapGetDef(ctx, alloc, cmap, "transform", "none"));
    }
    if (std.mem.eql(u8, p_low, "-webkit-appearance")) {
        return jsNewString(ctx, gcsMapGetDef(ctx, alloc, cmap, "appearance", "none"));
    }
    if (std.mem.eql(u8, p_low, "-webkit-animation-delay")) {
        return jsNewString(ctx, gcsMapGetDef(ctx, alloc, cmap, "animation-delay", "0s"));
    }
    if (std.mem.eql(u8, p_low, "font-stretch")) {
        return jsNewString(ctx, gcsMapGetOpt(ctx, alloc, cmap, "font-width") ?? gcsMapGetOpt(ctx, alloc, cmap, "font-stretch") ?? "100%");
    }
    if (std.mem.eql(u8, p_low, "word-wrap") || std.mem.eql(u8, p_low, "overflow-wrap")) {
        return jsNewString(ctx, gcsMapGetOpt(ctx, alloc, cmap, "overflow-wrap") ?? gcsMapGetOpt(ctx, alloc, cmap, "word-wrap") ?? "normal");
    }
    if (std.mem.eql(u8, p_low, "-webkit-border-radius")) {
        return jsNewString(ctx, gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, "border-radius") ?? "0px");
    }
    if (sh := gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, p)) return jsNewString(ctx, sh);
    if (gcsMapHas(ctx, cmap, p)) {
        const cv = gcsMapGetOpt(ctx, alloc, cmap, p) ?? "";
        if (std.mem.eql(u8, p_low, "grid-lanes-direction")) {
            return jsNewString(ctx, gcsCanonicalizeGridLanesDirection(alloc, cv));
        }
        if (std.mem.eql(u8, cv, "first baseline") && isAlignBaselineProp(p_low)) return jsNewString(ctx, "baseline");
        if (gcsEqlCI(cv, "currentcolor") &&
            (std.mem.eql(u8, p_low, "border-top-color") || std.mem.eql(u8, p_low, "border-right-color") ||
             std.mem.eql(u8, p_low, "border-bottom-color") || std.mem.eql(u8, p_low, "border-left-color"))) {
            return jsNewString(ctx, gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)"));
        }
        if (!gcsIsSvgPresentationDefaultOverride(ctx, alloc, element, st.normalized_pseudo, p_low, cv)) {
            return jsNewString(ctx, cv);
        }
    }
    if (std.mem.startsWith(u8, p, "--")) {
        let reg = jsNull();
        const r1 = JS_GetPropertyStr(ctx, global_obj, "__capsurf_registeredProperties");
        if (gcsIsObj(r1)) {
            const gf = JS_GetPropertyStr(ctx, r1, "get");
            if (JS_IsFunction(ctx, gf)) {
                const jp = jsNewString(ctx, p);
                let a: [1]JSValue = [jp];
                const rv = JS_Call(ctx, gf, r1, 1, unsafe { @ptrCast(&a[0]) });
                if (!jsIsException(rv)) reg = rv else gcsClearEx(ctx);
                JS_FreeValue(ctx, jp);
            }
            JS_FreeValue(ctx, gf);
        }
        JS_FreeValue(ctx, r1);
        if (!gcsIsObj(reg)) {
            JS_FreeValue(ctx, reg);
            reg = jsNull();
            const r2 = JS_GetPropertyStr(ctx, global_obj, "__capsurf_atProperties");
            if (gcsIsObj(r2)) {
                const gf = JS_GetPropertyStr(ctx, r2, "get");
                if (JS_IsFunction(ctx, gf)) {
                    const jp = jsNewString(ctx, p);
                    let a: [1]JSValue = [jp];
                    const rv = JS_Call(ctx, gf, r2, 1, unsafe { @ptrCast(&a[0]) });
                    if (!jsIsException(rv)) reg = rv else gcsClearEx(ctx);
                    JS_FreeValue(ctx, jp);
                }
                JS_FreeValue(ctx, gf);
            }
            JS_FreeValue(ctx, r2);
        }
        defer JS_FreeValue(ctx, reg);
        if (!gcsIsObj(reg)) return jsNewString(ctx, "");
        const init_v = JS_GetPropertyStr(ctx, reg, "initialValue");
        defer JS_FreeValue(ctx, init_v);
        if (gcsIsNullOrUndef(init_v)) return jsNewString(ctx, "");
        const init_s = gcsToStr(ctx, alloc, init_v);
        const canon_fn = JS_GetPropertyStr(ctx, global_obj, "__capsurf_canonicalizeRegisteredPropVal");
        defer JS_FreeValue(ctx, canon_fn);
        if (JS_IsFunction(ctx, canon_fn)) {
            const syn_s = gcsGetStrProp(ctx, alloc, reg, "syntax");
            const j_syn = jsNewString(ctx, if (syn_s.len > 0) syn_s else "*");
            const j_ini = jsNewString(ctx, init_s);
            defer JS_FreeValue(ctx, j_syn);
            defer JS_FreeValue(ctx, j_ini);
            let ca: [3]JSValue = [j_syn, j_ini, jsInt(16)];
            const cr = JS_Call(ctx, canon_fn, global_obj, 3, unsafe { @ptrCast(&ca[0]) });
            if (!jsIsException(cr)) {
                defer JS_FreeValue(ctx, cr);
                let slen: usize = 0;
                const sptr = JS_ToCStringLen2(ctx, &slen, cr, 0);
                if (sptr == null) {
                    gcsClearEx(ctx);
                    return jsNewString(ctx, "");
                }
                defer JS_FreeCString(ctx, sptr);
                const sslice = unsafe { sptr.?[0..slen] };
                return jsNewString(ctx, sslice);
            } else gcsClearEx(ctx);
        }
        return jsNewString(ctx, init_s);
    }

    const lower = if (std.mem.startsWith(u8, p_low, "scroll-snap-margin"))
        (std.fmt.allocPrint(alloc, "scroll-margin{s}", .{ p_low[18..] }) catch p_low)
    else
        p_low;

    if (sh_l := gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, lower)) return jsNewString(ctx, sh_l);
    if (gcsMapHas(ctx, cmap, lower)) {
        const cv = gcsMapGetOpt(ctx, alloc, cmap, lower) ?? "";
        if (cv.len > 0) {
            if (std.mem.eql(u8, lower, "grid-lanes-direction")) {
                return jsNewString(ctx, gcsCanonicalizeGridLanesDirection(alloc, cv));
            }
            if (std.mem.eql(u8, cv, "first baseline") && isAlignBaselineProp(lower)) return jsNewString(ctx, "baseline");
            if (gcsEqlCI(cv, "currentcolor") &&
                (std.mem.eql(u8, lower, "border-top-color") || std.mem.eql(u8, lower, "border-right-color") ||
                 std.mem.eql(u8, lower, "border-bottom-color") || std.mem.eql(u8, lower, "border-left-color"))) {
                return jsNewString(ctx, gcsMapGetDef(ctx, alloc, cmap, "color", "rgb(0, 0, 0)"));
            }
            if (!gcsIsSvgPresentationDefaultOverride(ctx, alloc, element, st.normalized_pseudo, lower, cv)) {
                return jsNewString(ctx, cv);
            }
        }
    }
    if (svg_attr_v := gcsTryResolveSvgPresentationAttr(ctx, alloc, element, cmap, st.normalized_pseudo, lower)) {
        return jsNewString(ctx, svg_attr_v);
    }
    return jsNewString(ctx, gcsGetComputedDefaultValue(ctx, alloc, global_obj, element, cmap, st.normalized_pseudo, lower));
}

@c fn qjs_gcs_length_getter(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = argc; * = argv; * = magic;
    const state_obj = unsafe { func_data[0] };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    if (fast_len := gcsTryFastSizingLengthSync(ctx, alloc, global_obj, state_obj)) {
        return jsInt(fast_len);
    }
    const list = gcsGetPropList(ctx, alloc, global_obj, state_obj);
    defer JS_FreeValue(ctx, list);
    return jsInt(i32(gcsGetArrayLen(ctx, list)));
}

@c fn qjs_gcs_item(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    const state_obj = unsafe { func_data[0] };
    let idx: f64 = 0.0;
    if (argc >= 1) {
        if (JS_ToFloat64(ctx, &idx, unsafe { argv[0] }) != 0) {
            gcsClearEx(ctx);
            idx = 0.0;
        }
    }
    if (std.math.isNan(idx)) idx = 0.0 else idx = @floor(idx);
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const list = gcsGetPropList(ctx, arena.allocator(), global_obj, state_obj);
    defer JS_FreeValue(ctx, list);
    const len = gcsGetArrayLen(ctx, list);
    if (idx < 0.0 || idx >= f64(len)) return jsNewString(ctx, "");
    return JS_GetPropertyUint32(ctx, list, u32(idx));
}

@c fn qjs_gcs_getPropertyValue(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    const state_obj = unsafe { func_data[0] };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop_raw = if (argc >= 1) gcsToStr(ctx, alloc, unsafe { argv[0] }) else "undefined";
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    return gcsGetPropertyValueCore(ctx, alloc, global_obj, state_obj, prop_raw);
}

@c fn qjs_gcs_getPreUsedCalcSize(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return jsNull();
    const state_obj = unsafe { func_data[0] };
    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const prop_raw = gcsToStr(ctx, alloc, unsafe { argv[0] });
    const kebab = gcsToLowerAlloc(alloc, gcsToKebabAlloc(alloc, prop_raw));
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);
    const cmap = gcsEnsureLiveComputed(ctx, alloc, global_obj, state_obj);
    defer JS_FreeValue(ctx, cmap);
    if (gcsIsNullOrUndef(cmap)) return jsNull();
    const pucs = JS_GetPropertyStr(ctx, cmap, "_preUsedCalcSize");
    defer JS_FreeValue(ctx, pucs);
    if (!gcsIsObj(pucs)) return jsNull();
    if (pv := gcsMapGetOpt(ctx, alloc, pucs, kebab)) {
        if (pv.len > 0) return jsNewString(ctx, pv);
    }
    return jsNull();
}

@c fn qjs_gcs_getPropertyPriority(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsNewString(ctx, "");
}

@c fn qjs_gcs_throwReadOnly(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return gcsThrowReadOnly(ctx);
}

@c fn qjs_gcs_cssText_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsNewString(ctx, "");
}

// =========================================================================
// 9. Proxy Traps
// =========================================================================

@c fn qjs_gcs_proxy_get(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const state_obj = unsafe { func_data[0] };
    g_gcs_proxy_get_desc_cache.valid = false;

    if (prop.tag == JS_TAG_SYMBOL_VAL) {
        const atom = JS_ValueToAtom(ctx, prop);
        defer JS_FreeAtom(ctx, atom);
        return JS_GetProperty(ctx, target, atom);
    }

    const atom = JS_ValueToAtom(ctx, prop);
    const has = JS_HasProperty(ctx, target, atom);
    if (has > 0) {
        defer JS_FreeAtom(ctx, atom);
        return JS_GetProperty(ctx, target, atom);
    }
    JS_FreeAtom(ctx, atom);

    if (prop.tag != JS_TAG_STRING) return jsUndefined();

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const p = gcsToStr(ctx, alloc, prop);

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    if (gcsIsNonNegIntStr(p)) {
        const idx = gcsParseNonNegInt(p);
        const list = gcsGetPropList(ctx, alloc, global_obj, state_obj);
        defer JS_FreeValue(ctx, list);
        if (idx < gcsGetArrayLen(ctx, list)) {
            return JS_GetPropertyUint32(ctx, list, u32(idx));
        }
        return jsUndefined();
    }

    const st = gcsGetNativeState(state_obj) ?? return jsUndefined();
    const element = JS_GetPropertyStr(ctx, state_obj, "el");
    defer JS_FreeValue(ctx, element);
    const live_doc = JS_GetPropertyStr(ctx, state_obj, "doc");
    defer JS_FreeValue(ctx, live_doc);

    if (gcsIsObj(element) && !gcsIsConnected(ctx, element)) return jsNewString(ctx, "");

    if (std.mem.eql(u8, p, "cssFloat")) {
        if (nf := gcsTryNativeComputedProp(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, "float")) {
            return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, nf);
        }
    } else if (!std.mem.eql(u8, p, "size") && !std.mem.eql(u8, p, "page-orientation") && !std.mem.eql(u8, p, "pageOrientation")) {
        if (nv := gcsTryNativeComputedProp(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, p)) {
            const final_nv = if (std.mem.eql(u8, p, "gridLanesDirection") || std.mem.eql(u8, p, "grid-lanes-direction"))
                gcsCanonicalizeGridLanesDirection(alloc, nv)
            else if (std.mem.eql(u8, nv, "first baseline") && isAlignBaselineProp(p))
                "baseline"
            else
                nv;
            return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, final_nv);
        }
    }

    const existing_cmap = JS_GetPropertyStr(ctx, state_obj, "cmap");
    const cmap_is_null = gcsIsNullOrUndef(existing_cmap);
    JS_FreeValue(ctx, existing_cmap);

    const kebab = gcsToKebabAlloc(alloc, p);
    const kebab_low_fast = gcsToLowerAlloc(alloc, kebab);
    if (cmap_is_null) {
        if (fast_align := gcsTryFastAlignComputed(ctx, alloc, global_obj, element, st.normalized_pseudo, kebab_low_fast)) {
            return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, fast_align);
        }
    }
    if (gcsIsFastSinglePart1Prop(kebab_low_fast) && (cmap_is_null || gcsCheckAnimState(ctx, global_obj, element, st.normalized_pseudo, true))) {
        if (fast_sz := gcsTryFastSingleSizingComputed(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, kebab_low_fast)) {
            return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, fast_sz);
        }
    }

    const cmap = gcsEnsureLiveComputed(ctx, alloc, global_obj, state_obj);
    defer JS_FreeValue(ctx, cmap);

    if (std.mem.eql(u8, p, "size") || std.mem.eql(u8, p, "page-orientation") || std.mem.eql(u8, p, "pageOrientation")) {
        return jsNewString(ctx, "");
    }
    if (std.mem.eql(u8, p, "-webkit-transform") || std.mem.eql(u8, p, "-moz-transform") ||
        std.mem.eql(u8, p, "webkitTransform") || std.mem.eql(u8, p, "MozTransform")) {
        return jsNewString(ctx, gcsMapGetDef(ctx, alloc, cmap, "transform", "none"));
    }
    if (std.mem.eql(u8, p, "-webkit-appearance") || std.mem.eql(u8, p, "webkitAppearance") || std.mem.eql(u8, p, "WebkitAppearance")) {
        return jsNewString(ctx, gcsMapGetDef(ctx, alloc, cmap, "appearance", "none"));
    }
    if (std.mem.eql(u8, p, "-webkit-animation-delay") || std.mem.eql(u8, p, "webkitAnimationDelay") || std.mem.eql(u8, p, "WebkitAnimationDelay")) {
        return jsNewString(ctx, gcsMapGetDef(ctx, alloc, cmap, "animation-delay", "0s"));
    }
    if (std.mem.eql(u8, p, "font-stretch") || std.mem.eql(u8, p, "fontStretch")) {
        return jsNewString(ctx, gcsMapGetOpt(ctx, alloc, cmap, "font-width") ?? gcsMapGetOpt(ctx, alloc, cmap, "font-stretch") ?? "100%");
    }
    if (std.mem.eql(u8, p, "word-wrap") || std.mem.eql(u8, p, "wordWrap") ||
        std.mem.eql(u8, p, "overflow-wrap") || std.mem.eql(u8, p, "overflowWrap")) {
        return jsNewString(ctx, gcsMapGetOpt(ctx, alloc, cmap, "overflow-wrap") ?? gcsMapGetOpt(ctx, alloc, cmap, "word-wrap") ?? "normal");
    }
    if (sh_d := gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, p)) return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, sh_d);

    if (std.mem.eql(u8, p, "width") || std.mem.eql(u8, p, "height")) {
        gcsApplyLazyDim(ctx, alloc, global_obj, element, cmap, p);
    } else if (std.mem.eql(u8, p, "block-size") || std.mem.eql(u8, p, "blockSize")) {
        gcsApplyLazyDim(ctx, alloc, global_obj, element, cmap, "block-size");
    } else if (std.mem.eql(u8, p, "inline-size") || std.mem.eql(u8, p, "inlineSize")) {
        gcsApplyLazyDim(ctx, alloc, global_obj, element, cmap, "inline-size");
    }

    const lower = gcsToLowerAlloc(alloc, p);
    const kebab_low = gcsToLowerAlloc(alloc, kebab);

    if (std.mem.eql(u8, p, "cssFloat")) return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, gcsMapGetDef(ctx, alloc, cmap, "float", ""));
    if (gcsMapHas(ctx, cmap, p)) {
        const cv_p = gcsMapGetOpt(ctx, alloc, cmap, p) ?? "";
        if (std.mem.eql(u8, lower, "grid-lanes-direction")) {
            return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, gcsCanonicalizeGridLanesDirection(alloc, cv_p));
        }
        if (!gcsIsSvgPresentationDefaultOverride(ctx, alloc, element, st.normalized_pseudo, lower, cv_p)) {
            return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, cv_p);
        }
    }
    if (std.mem.startsWith(u8, p, "--")) return jsNewString(ctx, "");

    if (sh_k := gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, kebab)) return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, sh_k);
    if (gcsMapHas(ctx, cmap, kebab)) {
        const cv = gcsMapGetOpt(ctx, alloc, cmap, kebab) ?? "";
        if (cv.len > 0) {
            if (std.mem.eql(u8, kebab_low, "grid-lanes-direction")) {
                return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, gcsCanonicalizeGridLanesDirection(alloc, cv));
            }
            if (std.mem.eql(u8, cv, "first baseline") && isAlignBaselineProp(kebab)) return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, "baseline");
            if (!gcsIsSvgPresentationDefaultOverride(ctx, alloc, element, st.normalized_pseudo, kebab_low, cv)) {
                return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, cv);
            }
        }
    }
    if (std.mem.startsWith(u8, kebab, "scroll-snap-margin")) {
        const sm_k = std.fmt.allocPrint(alloc, "scroll-margin{s}", .{ kebab[18..] }) catch kebab;
        return jsNewString(ctx, gcsMapGetDef(ctx, alloc, cmap, sm_k, "0px"));
    }
    if (gcsMapHas(ctx, cmap, lower)) {
        const cv_l = gcsMapGetOpt(ctx, alloc, cmap, lower) ?? "";
        if (std.mem.eql(u8, lower, "grid-lanes-direction")) {
            return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, gcsCanonicalizeGridLanesDirection(alloc, cv_l));
        }
        if (!gcsIsSvgPresentationDefaultOverride(ctx, alloc, element, st.normalized_pseudo, lower, cv_l)) {
            return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, cv_l);
        }
    }

    if (svg_attr_v := gcsTryResolveSvgPresentationAttr(ctx, alloc, element, cmap, st.normalized_pseudo, kebab_low)) {
        return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, svg_attr_v);
    }

    if (!gcsHasKnownComputedProp(ctx, alloc, global_obj, state_obj, p) &&
        !gcsHasKnownComputedProp(ctx, alloc, global_obj, state_obj, kebab) &&
        gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, p) == null &&
        gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, kebab) == null &&
        !std.mem.startsWith(u8, p, "--")) {
        return jsUndefined();
    }
    return gcsReturnAndCacheProxyGet(ctx, global_obj, state_obj, target, p, gcsGetComputedDefaultValue(ctx, alloc, global_obj, element, cmap, st.normalized_pseudo, kebab));
}

@c fn qjs_gcs_proxy_set(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return gcsThrowReadOnly(ctx);
}

@c fn qjs_gcs_proxy_has(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 2) return jsFalse();
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const state_obj = unsafe { func_data[0] };

    const atom = JS_ValueToAtom(ctx, prop);
    const has_t = JS_HasProperty(ctx, target, atom);
    JS_FreeAtom(ctx, atom);
    if (has_t > 0) return jsTrue();

    if (prop.tag != JS_TAG_STRING) return jsFalse();

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const p = gcsToStr(ctx, alloc, prop);
    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    if (gcsIsNonNegIntStr(p)) {
        const idx = gcsParseNonNegInt(p);
        const list = gcsGetPropList(ctx, alloc, global_obj, state_obj);
        defer JS_FreeValue(ctx, list);
        return jsBool(idx < gcsGetArrayLen(ctx, list));
    }
    if (std.mem.eql(u8, p, "size") || std.mem.eql(u8, p, "page-orientation") || std.mem.eql(u8, p, "pageOrientation")) return jsFalse();
    if (std.mem.eql(u8, p, "cssFloat") || std.mem.eql(u8, p, "fontStretch") || std.mem.eql(u8, p, "font-stretch") ||
        std.mem.eql(u8, p, "-webkit-appearance") || std.mem.eql(u8, p, "webkitAppearance") || std.mem.eql(u8, p, "WebkitAppearance") ||
        isKnownComputedShorthand(p)) return jsTrue();
    if (gcsHasKnownComputedProp(ctx, alloc, global_obj, state_obj, p)) return jsTrue();
    const kebab = gcsToKebabAlloc(alloc, p);
    if (isKnownComputedShorthand(kebab)) return jsTrue();
    if (gcsHasKnownComputedProp(ctx, alloc, global_obj, state_obj, kebab)) return jsTrue();
    return jsFalse();
}

@c fn qjs_gcs_proxy_getOwnPropertyDescriptor(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const state_obj = unsafe { func_data[0] };

    const cached_desc = gcsProxyGetDescCacheTake(ctx, state_obj, target, prop);
    if (cached_desc.tag != JS_TAG_UNDEFINED) return cached_desc;

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    const reflect_obj = JS_GetPropertyStr(ctx, global_obj, "Reflect");
    defer JS_FreeValue(ctx, reflect_obj);
    if (gcsIsObj(reflect_obj)) {
        const gopd = JS_GetPropertyStr(ctx, reflect_obj, "getOwnPropertyDescriptor");
        defer JS_FreeValue(ctx, gopd);
        if (JS_IsFunction(ctx, gopd)) {
            let args: [2]JSValue = [target, prop];
            const own_desc = JS_Call(ctx, gopd, reflect_obj, 2, unsafe { @ptrCast(&args[0]) });
            if (!jsIsException(own_desc)) {
                if (!gcsIsNullOrUndef(own_desc)) return own_desc;
                JS_FreeValue(ctx, own_desc);
            } else gcsClearEx(ctx);
        }
    }

    if (prop.tag != JS_TAG_STRING) return jsUndefined();

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();
    const p = gcsToStr(ctx, alloc, prop);

    if (gcsIsNonNegIntStr(p)) {
        const idx = gcsParseNonNegInt(p);
        const list = gcsGetPropList(ctx, alloc, global_obj, state_obj);
        defer JS_FreeValue(ctx, list);
        if (idx < gcsGetArrayLen(ctx, list)) {
            const val = JS_GetPropertyUint32(ctx, list, u32(idx));
            const desc = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, desc, "value", val);
            * = JS_SetPropertyStr(ctx, desc, "writable", jsFalse());
            * = JS_SetPropertyStr(ctx, desc, "enumerable", jsTrue());
            * = JS_SetPropertyStr(ctx, desc, "configurable", jsTrue());
            return desc;
        }
        return jsUndefined();
    }

    if (std.mem.eql(u8, p, "size") || std.mem.eql(u8, p, "page-orientation") || std.mem.eql(u8, p, "pageOrientation")) return jsUndefined();
    const kebab = gcsToKebabAlloc(alloc, p);
    if (std.mem.eql(u8, p, "-webkit-appearance") || std.mem.eql(u8, p, "webkitAppearance") || std.mem.eql(u8, p, "WebkitAppearance")) {
        const val = gcsGetPropertyValueCore(ctx, alloc, global_obj, state_obj, "appearance");
        const desc = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, desc, "value", val);
        * = JS_SetPropertyStr(ctx, desc, "writable", jsFalse());
        * = JS_SetPropertyStr(ctx, desc, "enumerable", jsFalse());
        * = JS_SetPropertyStr(ctx, desc, "configurable", jsTrue());
        return desc;
    }

    if (st := gcsGetNativeState(state_obj)) {
        const element = JS_GetPropertyStr(ctx, state_obj, "el");
        defer JS_FreeValue(ctx, element);
        const live_doc = JS_GetPropertyStr(ctx, state_obj, "doc");
        defer JS_FreeValue(ctx, live_doc);
        if (gcsIsObj(element) && gcsIsConnected(ctx, element)) {
            const nat_prop = if (std.mem.eql(u8, p, "cssFloat")) "float" else p;
            if (nv := gcsTryNativeComputedProp(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, nat_prop)) {
                const final_v = if (std.mem.eql(u8, p, "gridLanesDirection") || std.mem.eql(u8, p, "grid-lanes-direction"))
                    gcsCanonicalizeGridLanesDirection(alloc, nv)
                else if (std.mem.eql(u8, nv, "first baseline") && isAlignBaselineProp(p))
                    "baseline"
                else
                    nv;
                const desc = JS_NewObject(ctx);
                * = JS_SetPropertyStr(ctx, desc, "value", jsNewString(ctx, final_v));
                * = JS_SetPropertyStr(ctx, desc, "writable", jsFalse());
                * = JS_SetPropertyStr(ctx, desc, "enumerable", jsFalse());
                * = JS_SetPropertyStr(ctx, desc, "configurable", jsTrue());
                return desc;
            }
            const kebab_low_fast = gcsToLowerAlloc(alloc, kebab);
            if (gcsIsFastSinglePart1Prop(kebab_low_fast)) {
                const existing_cmap_d = JS_GetPropertyStr(ctx, state_obj, "cmap");
                const cmap_is_null_d = gcsIsNullOrUndef(existing_cmap_d);
                JS_FreeValue(ctx, existing_cmap_d);
                if (cmap_is_null_d || gcsCheckAnimState(ctx, global_obj, element, st.normalized_pseudo, true)) {
                    if (fast_sz := gcsTryFastSingleSizingComputed(ctx, alloc, global_obj, element, st.normalized_pseudo, live_doc, kebab_low_fast)) {
                        const desc = JS_NewObject(ctx);
                        * = JS_SetPropertyStr(ctx, desc, "value", jsNewString(ctx, fast_sz));
                        * = JS_SetPropertyStr(ctx, desc, "writable", jsFalse());
                        * = JS_SetPropertyStr(ctx, desc, "enumerable", jsFalse());
                        * = JS_SetPropertyStr(ctx, desc, "configurable", jsTrue());
                        return desc;
                    }
                }
            }
        }
    }

    const cmap = gcsEnsureLiveComputed(ctx, alloc, global_obj, state_obj);
    defer JS_FreeValue(ctx, cmap);

    if (std.mem.eql(u8, p, "cssFloat") || std.mem.eql(u8, p, "fontStretch") || std.mem.eql(u8, p, "font-stretch") ||
        gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, p) != null ||
        gcsHasKnownComputedProp(ctx, alloc, global_obj, state_obj, p) ||
        gcsGetShorthandComputed(ctx, alloc, global_obj, cmap, kebab) != null ||
        gcsHasKnownComputedProp(ctx, alloc, global_obj, state_obj, kebab)) {
        const val = gcsGetPropertyValueCore(ctx, alloc, global_obj, state_obj, kebab);
        const desc = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, desc, "value", val);
        * = JS_SetPropertyStr(ctx, desc, "writable", jsFalse());
        * = JS_SetPropertyStr(ctx, desc, "enumerable", jsFalse());
        * = JS_SetPropertyStr(ctx, desc, "configurable", jsTrue());
        return desc;
    }
    return jsUndefined();
}

@c fn qjs_gcs_proxy_ownKeys(
    ctx: *JSContext,
    this_val: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    magic: i32,
    func_data: [*]JSValue!,
): JSValue {
    * = this_val; * = magic;
    if (argc < 1) return JS_NewArray(ctx);
    const target = unsafe { argv[0] };
    const state_obj = unsafe { func_data[0] };

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    let base = JS_NewArray(ctx);
    const reflect_obj = JS_GetPropertyStr(ctx, global_obj, "Reflect");
    defer JS_FreeValue(ctx, reflect_obj);
    if (gcsIsObj(reflect_obj)) {
        const ok_fn = JS_GetPropertyStr(ctx, reflect_obj, "ownKeys");
        defer JS_FreeValue(ctx, ok_fn);
        if (JS_IsFunction(ctx, ok_fn)) {
            let args: [1]JSValue = [target];
            const res = JS_Call(ctx, ok_fn, reflect_obj, 1, unsafe { @ptrCast(&args[0]) });
            if (!jsIsException(res)) {
                if (JS_IsArray(res)) {
                    JS_FreeValue(ctx, base);
                    base = res;
                } else JS_FreeValue(ctx, res);
            } else gcsClearEx(ctx);
        }
    }

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const seen = gcsNewMap(ctx, global_obj, jsNull());
    defer JS_FreeValue(ctx, seen);

    let base_len = gcsGetArrayLen(ctx, base);
    let bi: usize = 0;
    while (bi < base_len) : (bi += 1) {
        const kv = JS_GetPropertyUint32(ctx, base, u32(bi));
        defer JS_FreeValue(ctx, kv);
        if (kv.tag == JS_TAG_STRING) {
            gcsMapSetVal(ctx, seen, gcsToStr(ctx, alloc, kv), jsTrue());
        }
    }

    const list = gcsGetPropList(ctx, alloc, global_obj, state_obj);
    defer JS_FreeValue(ctx, list);
    const list_len = gcsGetArrayLen(ctx, list);
    let li: usize = 0;
    while (li < list_len) : (li += 1) {
        const pv = JS_GetPropertyUint32(ctx, list, u32(li));
        const ps = gcsToStr(ctx, alloc, pv);
        if (!gcsMapHas(ctx, seen, ps)) {
            gcsMapSetVal(ctx, seen, ps, jsTrue());
            * = JS_SetPropertyUint32(ctx, base, u32(base_len), pv);
            base_len += 1;
        } else {
            JS_FreeValue(ctx, pv);
        }
    }
    return base;
}

@c fn qjs_gcs_proxy_preventExtensions(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsFalse();
}

// =========================================================================
// 10. Empty Scroll-Button Proxy & Main getComputedStyle Entrypoint
// =========================================================================

@c fn qjs_gcs_empty_fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val; * = argc; * = argv;
    return jsNewString(ctx, "");
}

@c fn qjs_gcs_noop_fn(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = ctx; * = this_val; * = argc; * = argv;
    return jsUndefined();
}

@c fn qjs_gcs_empty_proxy_get(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 2) return jsUndefined();
    const target = unsafe { argv[0] };
    const prop = unsafe { argv[1] };
    const atom = JS_ValueToAtom(ctx, prop);
    const has = JS_HasProperty(ctx, target, atom);
    if (has > 0) {
        defer JS_FreeAtom(ctx, atom);
        return JS_GetProperty(ctx, target, atom);
    }
    JS_FreeAtom(ctx, atom);
    if (prop.tag == JS_TAG_STRING) return jsNewString(ctx, "");
    return jsUndefined();
}

fn gcsCreateEmptyScrollProxy(ctx: *JSContext, global_obj: JSValue): JSValue {
    const empty_decl = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, empty_decl);
    * = JS_SetPropertyStr(ctx, empty_decl, "length", jsInt(0));
    * = JS_SetPropertyStr(ctx, empty_decl, "cssText", jsNewString(ctx, ""));
    * = JS_SetPropertyStr(ctx, empty_decl, "getPropertyValue", JS_NewCFunction2(ctx, qjs_gcs_empty_fn, "getPropertyValue", 0, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, empty_decl, "getPropertyPriority", JS_NewCFunction2(ctx, qjs_gcs_empty_fn, "getPropertyPriority", 0, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, empty_decl, "setProperty", JS_NewCFunction2(ctx, qjs_gcs_noop_fn, "setProperty", 0, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, empty_decl, "removeProperty", JS_NewCFunction2(ctx, qjs_gcs_empty_fn, "removeProperty", 0, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, empty_decl, "item", JS_NewCFunction2(ctx, qjs_gcs_empty_fn, "item", 0, JS_CFUNC_generic, 0));

    const handler = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, handler);
    * = JS_SetPropertyStr(ctx, handler, "get", JS_NewCFunction2(ctx, qjs_gcs_empty_proxy_get, "get", 2, JS_CFUNC_generic, 0));

    const proxy_ctor = JS_GetPropertyStr(ctx, global_obj, "Proxy");
    defer JS_FreeValue(ctx, proxy_ctor);
    let args: [2]JSValue = [empty_decl, handler];
    return JS_CallConstructor(ctx, proxy_ctor, 2, unsafe { @ptrCast(&args[0]) });
}

@c fn qjs_getComputedStyle(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) {
        return gcsThrowTypeError(ctx, "Failed to execute 'getComputedStyle' on 'Window': parameter 1 is not of type 'Element'.");
    }
    const element = unsafe { argv[0] };
    if (element.tag != JS_TAG_OBJECT || JS_IsFunction(ctx, element)) {
        return gcsThrowTypeError(ctx, "Failed to execute 'getComputedStyle' on 'Window': parameter 1 is not of type 'Element'.");
    }

    let arena = std.heap.ArenaAllocator.init(std.heap.c_allocator);
    defer arena.deinit();
    const alloc = arena.allocator();

    const global_obj = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, global_obj);

    let normalized_pseudo: []const u8 = "";
    if (argc >= 2) {
        const pseudo_elt = unsafe { argv[1] };
        if (JS_ToBool(ctx, pseudo_elt) != 0) {
            let p = gcsToLowerAlloc(alloc, gcsTrim(gcsToStr(ctx, alloc, pseudo_elt)));
            if (std.mem.startsWith(u8, p, ":") && !std.mem.startsWith(u8, p, "::")) {
                p = std.fmt.allocPrint(alloc, ":{s}", .{ p }) catch p;
            }
            normalized_pseudo = p;
            if (std.mem.startsWith(u8, normalized_pseudo, "::scroll-button(")) {
                if (gcsResolveScrollButtonDir(ctx, alloc, global_obj, normalized_pseudo, element) == null) {
                    return gcsCreateEmptyScrollProxy(ctx, global_obj);
                }
            }
        }
    }

    let live_doc = jsUndefined();
    const grn_fn = JS_GetPropertyStr(ctx, element, "getRootNode");
    if (JS_IsFunction(ctx, grn_fn)) {
        let empty_grn: [1]JSValue = [jsUndefined()];
        const rn = JS_Call(ctx, grn_fn, element, 0, unsafe { @ptrCast(&empty_grn[0]) });
        if (jsIsException(rn)) {
            gcsClearEx(ctx);
        } else {
            if (gcsIsObj(rn)) {
                const rnt_v = JS_GetPropertyStr(ctx, rn, "nodeType");
                let rnt: i32 = 0;
                * = JS_ToInt32(ctx, &rnt, rnt_v);
                JS_FreeValue(ctx, rnt_v);
                if (rnt == 9) {
                    live_doc = JS_DupValue(ctx, rn);
                }
            }
            JS_FreeValue(ctx, rn);
        }
    }
    JS_FreeValue(ctx, grn_fn);
    if (gcsIsNullOrUndef(live_doc)) {
        JS_FreeValue(ctx, live_doc);
        live_doc = JS_GetPropertyStr(ctx, element, "ownerDocument");
    }
    if (gcsIsNullOrUndef(live_doc)) {
        JS_FreeValue(ctx, live_doc);
        live_doc = JS_GetPropertyStr(ctx, global_obj, "document");
    }
    defer JS_FreeValue(ctx, live_doc);

    const last_style_attr = gcsGetAttrStr(ctx, alloc, element, "style");
    const last_active_el = if (gcsIsObj(live_doc)) JS_GetPropertyStr(ctx, live_doc, "activeElement") else jsNull();
    defer JS_FreeValue(ctx, last_active_el);
    const last_dom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_domMutationEpoch");
    const last_cssom_epoch = gcsGetNumProp(ctx, global_obj, "__capsurf_cssom_epoch");
    const last_hovered_nid = @as(i32, @intFromFloat(@trunc(gcsGetNumProp(ctx, global_obj, "__capsurf_hovered_nid"))));
    const init_vp = gcsGetViewportDims(ctx, global_obj, live_doc);

    const state_obj = JS_NewObjectClass(ctx, g_gcs_state_class_id);
    if (jsIsException(state_obj)) return state_obj;
    defer JS_FreeValue(ctx, state_obj);

    let native_st = unsafe { std.heap.c_allocator.create(GcsState) } catch return jsNull();
    native_st.* = GcsState{
        normalized_pseudo: if (normalized_pseudo.len > 0) (unsafe { std.heap.c_allocator.dupe(u8, normalized_pseudo) } catch "") else "",
        last_style_attr: if (last_style_attr.len > 0) (unsafe { std.heap.c_allocator.dupe(u8, last_style_attr) } catch "") else "",
        last_dom_epoch: last_dom_epoch,
        last_cssom_epoch: last_cssom_epoch,
        last_hovered_nid: last_hovered_nid,
        last_anim_tick: -1.0,
        last_vw: init_vp.vw,
        last_vh: init_vp.vh,
    };
    * = JS_SetOpaque(state_obj, native_st);

    * = JS_SetPropertyStr(ctx, state_obj, "el", JS_DupValue(ctx, element));
    * = JS_SetPropertyStr(ctx, state_obj, "doc", JS_DupValue(ctx, live_doc));
    * = JS_SetPropertyStr(ctx, state_obj, "act", JS_DupValue(ctx, last_active_el));
    * = JS_SetPropertyStr(ctx, state_obj, "cmap", jsNull());
    * = JS_SetPropertyStr(ctx, state_obj, "plist", jsNull());

    const decl_target = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, decl_target);
    const css_decl_ctor = JS_GetPropertyStr(ctx, global_obj, "CSSStyleDeclaration");
    if (gcsIsObj(css_decl_ctor)) {
        const css_decl_proto = JS_GetPropertyStr(ctx, css_decl_ctor, "prototype");
        if (gcsIsObj(css_decl_proto)) {
            * = JS_SetPrototype(ctx, decl_target, css_decl_proto);
        }
        JS_FreeValue(ctx, css_decl_proto);
    }
    JS_FreeValue(ctx, css_decl_ctor);

    let s_data: [1]JSValue = [state_obj];
    const len_getter = JS_NewCFunctionData2(ctx, qjs_gcs_length_getter, "get length", 0, 0, 1, unsafe { @ptrCast(&s_data[0]) });
    const len_atom = JS_NewAtom(ctx, "length");
    * = JS_DefinePropertyGetSet(ctx, decl_target, len_atom, len_getter, jsUndefined(), JS_PROP_CONFIGURABLE);
    JS_FreeAtom(ctx, len_atom);

    * = JS_SetPropertyStr(ctx, decl_target, "parentRule", jsNull());

    const item_fn = JS_NewCFunctionData2(ctx, qjs_gcs_item, "item", 1, 0, 1, unsafe { @ptrCast(&s_data[0]) });
    gcsMarkNative(ctx, global_obj, item_fn, "item");
    * = JS_SetPropertyStr(ctx, decl_target, "item", item_fn);

    const gpv_fn = JS_NewCFunctionData2(ctx, qjs_gcs_getPropertyValue, "getPropertyValue", 1, 0, 1, unsafe { @ptrCast(&s_data[0]) });
    gcsMarkNative(ctx, global_obj, gpv_fn, "getPropertyValue");
    * = JS_SetPropertyStr(ctx, decl_target, "getPropertyValue", gpv_fn);

    const pucs_fn = JS_NewCFunctionData2(ctx, qjs_gcs_getPreUsedCalcSize, "__capsurf_getPreUsedCalcSize", 1, 0, 1, unsafe { @ptrCast(&s_data[0]) });
    * = JS_SetPropertyStr(ctx, decl_target, "__capsurf_getPreUsedCalcSize", pucs_fn);

    const gpp_fn = JS_NewCFunction2(ctx, qjs_gcs_getPropertyPriority, "getPropertyPriority", 0, JS_CFUNC_generic, 0);
    gcsMarkNative(ctx, global_obj, gpp_fn, "getPropertyPriority");
    * = JS_SetPropertyStr(ctx, decl_target, "getPropertyPriority", gpp_fn);

    const sp_fn = JS_NewCFunction2(ctx, qjs_gcs_throwReadOnly, "setProperty", 0, JS_CFUNC_generic, 0);
    gcsMarkNative(ctx, global_obj, sp_fn, "setProperty");
    * = JS_SetPropertyStr(ctx, decl_target, "setProperty", sp_fn);

    const rp_fn = JS_NewCFunction2(ctx, qjs_gcs_throwReadOnly, "removeProperty", 0, JS_CFUNC_generic, 0);
    gcsMarkNative(ctx, global_obj, rp_fn, "removeProperty");
    * = JS_SetPropertyStr(ctx, decl_target, "removeProperty", rp_fn);

    const css_text_get = JS_NewCFunction2(ctx, qjs_gcs_cssText_get, "get cssText", 0, JS_CFUNC_generic, 0);
    const css_text_set = JS_NewCFunction2(ctx, qjs_gcs_throwReadOnly, "set cssText", 1, JS_CFUNC_generic, 0);
    gcsMarkNative(ctx, global_obj, css_text_set, "set cssText");
    const ct_atom = JS_NewAtom(ctx, "cssText");
    * = JS_DefinePropertyGetSet(ctx, decl_target, ct_atom, css_text_get, css_text_set, JS_PROP_CONFIGURABLE);
    JS_FreeAtom(ctx, ct_atom);

    const handler = JS_NewObject(ctx);
    defer JS_FreeValue(ctx, handler);
    * = JS_SetPropertyStr(ctx, handler, "get", JS_NewCFunctionData2(ctx, qjs_gcs_proxy_get, "get", 3, 0, 1, unsafe { @ptrCast(&s_data[0]) }));
    * = JS_SetPropertyStr(ctx, handler, "set", JS_NewCFunction2(ctx, qjs_gcs_throwReadOnly, "set", 0, JS_CFUNC_generic, 0));
    * = JS_SetPropertyStr(ctx, handler, "has", JS_NewCFunctionData2(ctx, qjs_gcs_proxy_has, "has", 2, 0, 1, unsafe { @ptrCast(&s_data[0]) }));
    * = JS_SetPropertyStr(ctx, handler, "getOwnPropertyDescriptor", JS_NewCFunctionData2(ctx, qjs_gcs_proxy_getOwnPropertyDescriptor, "getOwnPropertyDescriptor", 2, 0, 1, unsafe { @ptrCast(&s_data[0]) }));
    * = JS_SetPropertyStr(ctx, handler, "ownKeys", JS_NewCFunctionData2(ctx, qjs_gcs_proxy_ownKeys, "ownKeys", 1, 0, 1, unsafe { @ptrCast(&s_data[0]) }));
    * = JS_SetPropertyStr(ctx, handler, "preventExtensions", JS_NewCFunction2(ctx, qjs_gcs_proxy_preventExtensions, "preventExtensions", 0, JS_CFUNC_generic, 0));

    const proxy_ctor = JS_GetPropertyStr(ctx, global_obj, "Proxy");
    defer JS_FreeValue(ctx, proxy_ctor);
    let p_args: [2]JSValue = [decl_target, handler];
    return JS_CallConstructor(ctx, proxy_ctor, 2, unsafe { @ptrCast(&p_args[0]) });
}

// =========================================================================
// 11. Public Registration
// =========================================================================

pub fn registerWindowCssGcs(ctx: *JSContext, global: JSValue) {
    const rt = JS_GetRuntime(ctx);
    if (g_gcs_state_class_id == 0) {
        * = JS_NewClassID(rt, &g_gcs_state_class_id);
    }
    let def = JSClassDef{
        class_name: "CapSurfGcsState",
        finalizer: qjs_gcs_state_finalizer,
        gc_mark: null,
        call_fn: null,
        exotic: null,
    };
    * = JS_NewClass(rt, g_gcs_state_class_id, &def);

    const gcs_fn = JS_NewCFunction2(ctx, qjs_getComputedStyle, "getComputedStyle", 2, JS_CFUNC_generic, 0);
    gcsMarkNative(ctx, global, gcs_fn, "getComputedStyle");

    * = JS_SetPropertyStr(ctx, global, "getComputedStyle", JS_DupValue(ctx, gcs_fn));

    const win_obj = JS_GetPropertyStr(ctx, global, "window");
    if (gcsIsObj(win_obj)) {
        * = JS_SetPropertyStr(ctx, win_obj, "getComputedStyle", JS_DupValue(ctx, gcs_fn));
    }
    JS_FreeValue(ctx, win_obj);

    const gt_obj = JS_GetPropertyStr(ctx, global, "globalThis");
    if (gcsIsObj(gt_obj)) {
        * = JS_SetPropertyStr(ctx, gt_obj, "getComputedStyle", JS_DupValue(ctx, gcs_fn));
    }
    JS_FreeValue(ctx, gt_obj);

    JS_FreeValue(ctx, gcs_fn);
}
