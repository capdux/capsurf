// src/js/impl/cssom_props_impl.cp
// Native CP implementation for CSSOM property support, color validation,
// @supports condition evaluation, declaration splitting, @property syntax
// validation, CSS.supports, and CSS.escape.

import { CssColor } from "cap:css";
import { cssEvalSupports, cssEvalSupportsDecl } from "../../css/cascade.cp";
import {
    JSRuntime,
    JSContext,
    JSValue,
    JS_TAG_STRING,
    JS_TAG_OBJECT,
    JS_TAG_BOOL,
    JS_TAG_NULL,
    JS_TAG_UNDEFINED,
    JS_GetGlobalObject,
    JS_GetPropertyStr,
    JS_SetPropertyStr,
    JS_NewObject,
    JS_NewArray,
    JS_SetPropertyUint32,
    JS_IsFunction,
    JS_Call,
    JS_CallConstructor,
    JS_NewCFunctionData2,
    JS_DupValue,
    JS_FreeValue,
    JS_ToCStringLen2,
    JS_FreeCString,
    JS_ToFloat64,
    JS_Throw,
    JS_DefinePropertyValue,
    JS_DefinePropertyValueStr,
    JS_FreeAtom,
    JS_GetProperty,
    JS_PROP_CONFIGURABLE,
    jsBool,
    jsToBool,
    jsFloat,
    jsNull,
    jsUndefined,
    jsNewString,
    jsIsException,
    defineMethod,
} from "../qjs_engine.cp";

// =========================================================================
// 1. Common String & QJS Helpers
// =========================================================================

fn isCssWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\x0c' || c == '\x0b';
}

fn trimCss(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\n\r\x0c\x0b");
}

fn isAlpha(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

fn isDigit(c: u8): bool {
    return c >= '0' && c <= '9';
}

fn isHexDigit(c: u8): bool {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

fn isIdentChar(c: u8): bool {
    return isAlpha(c) || isDigit(c) || c == '_' || c == '-';
}

fn toLowerAscii(c: u8): u8 {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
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

fn containsWordIgnoreCase(hay: []const u8, word: []const u8): bool {
    if (word.len == 0 || hay.len < word.len) return false;
    let i: usize = 0;
    while (i + word.len <= hay.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(hay[i .. i + word.len], word)) {
            const left_ok = i == 0 || !isIdentChar(hay[i - 1]);
            const right_ok = i + word.len == hay.len || !isIdentChar(hay[i + word.len]);
            if (left_ok && right_ok) return true;
        }
    }
    return false;
}

fn containsFuncIgnoreCase(hay: []const u8, fn_name: []const u8): bool {
    if (hay.len < fn_name.len + 1) return false;
    let i: usize = 0;
    while (i + fn_name.len < hay.len) : (i += 1) {
        if (hay[i + fn_name.len] == '(' && std.ascii.eqlIgnoreCase(hay[i .. i + fn_name.len], fn_name)) {
            if (i == 0 || !isIdentChar(hay[i - 1])) return true;
        }
    }
    return false;
}

fn jsValToAllocSlice(ctx: *JSContext, val: JSValue, alloc: std.mem.Allocator): ([]u8)? {
    let len: usize = 0;
    const ptr = JS_ToCStringLen2(ctx, &len, val, 0);
    if (ptr == null) return null;
    defer JS_FreeCString(ctx, ptr);
    const s = unsafe { ptr.?[0..len] };
    return alloc.dupe(u8, s) catch null;
}

fn toLowerAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    let out = alloc.alloc(u8, s.len) catch return null;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        out[i] = toLowerAscii(s[i]);
    }
    return out;
}

fn callGlobalBool2(
    ctx: *JSContext,
    global_obj: JSValue,
    fn_name: [*c]const u8,
    a0: []const u8,
    a1: []const u8,
): bool? {
    const f = JS_GetPropertyStr(ctx, global_obj, fn_name);
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    let args: [2]JSValue = [jsNewString(ctx, a0), jsNewString(ctx, a1)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return jsToBool(ctx, res);
}

fn callGlobalCanonicalizeSelector(ctx: *JSContext, global_obj: JSValue, sel: []const u8): bool? {
    const f = JS_GetPropertyStr(ctx, global_obj, "__capsurf_canonicalizeSelector");
    defer JS_FreeValue(ctx, f);
    if (!JS_IsFunction(ctx, f)) return null;
    let args: [2]JSValue = [jsNewString(ctx, sel), jsBool(false)];
    defer {
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
    }
    const res = JS_Call(ctx, f, global_obj, 2, unsafe { @ptrCast(&args[0]) });
    defer JS_FreeValue(ctx, res);
    if (jsIsException(res)) return false;
    return res.tag != JS_TAG_NULL && res.tag != JS_TAG_UNDEFINED;
}

// =========================================================================
// 2. Standard CSS Properties & Property Name Support
// =========================================================================

const STANDARD_CSS_PROPERTIES: [571][]const u8 = [
    "accent-color", "align-content", "align-items", "align-self", "alignment-baseline", "all",
    "anchor-scope",
    "animation", "animation-composition", "animation-delay", "animation-direction",
    "anchor-name", "animation-duration", "animation-fill-mode", "animation-iteration-count",
    "animation-name", "animation-play-state", "animation-range", "animation-range-end", "animation-range-start",
    "animation-timeline", "animation-timing-function",
    "appearance", "aspect-ratio", "backdrop-filter", "backface-visibility",
    "background", "background-attachment", "background-blend-mode", "background-clip",
    "background-color", "background-image", "background-origin", "background-position",
    "background-position-x", "background-position-y", "background-repeat", "background-size",
    "base-palette", "baseline-shift", "block-ellipsis", "block-size", "bookmark-level", "bookmark-state",
    "border", "border-block", "border-block-color", "border-block-end", "border-block-end-color",
    "border-block-end-style", "border-block-end-width", "border-block-start", "border-block-start-color",
    "border-block-start-style", "border-block-start-width", "border-block-style", "border-block-width",
    "border-bottom", "border-bottom-color", "border-bottom-left-radius", "border-bottom-right-radius",
    "border-bottom-style", "border-bottom-width", "border-clip", "border-collapse", "border-color",
    "border-end-end-radius", "border-end-start-radius", "border-image", "border-image-outset",
    "border-image-repeat", "border-image-slice", "border-image-source", "border-image-width",
    "border-inline", "border-inline-color", "border-inline-end", "border-inline-end-color",
    "border-inline-end-style", "border-inline-end-width", "border-inline-start",
    "border-inline-start-color", "border-inline-start-style", "border-inline-start-width",
    "border-inline-style", "border-inline-width", "border-left", "border-left-color",
    "border-left-style", "border-left-width", "border-radius", "border-right",
    "border-right-color", "border-right-style", "border-right-width", "border-shape", "border-spacing",
    "border-start-end-radius", "border-start-start-radius", "border-style", "border-top",
    "border-top-color", "border-top-left-radius", "border-top-radius", "border-top-right-radius", "border-top-style",
    "border-top-width", "border-bottom-radius", "border-left-radius", "border-right-radius",
    "border-block-start-radius", "border-block-end-radius", "border-inline-start-radius", "border-inline-end-radius",
    "border-width", "bottom", "box-decoration-break", "box-shadow", "box-shadow-blur", "box-shadow-color",
    "box-shadow-offset", "box-shadow-position", "box-shadow-spread",
    "box-sizing", "break-after", "break-before", "break-inside", "caption-side", "caret-color", "caret-shape",
    "dynamic-range-limit", "math-depth", "math-style",
    "clear", "clip", "clip-path", "clip-rule", "color", "color-adjust", "color-interpolation-filters", "color-scheme",
    "column-count", "column-fill",
    "column-gap", "column-height", "column-rule", "column-rule-color", "column-rule-style", "column-rule-width",
    "column-span", "column-width", "column-wrap", "columns", "contain", "contain-intrinsic-block-size",
    "contain-intrinsic-height", "contain-intrinsic-inline-size", "contain-intrinsic-size",
    "contain-intrinsic-width", "container", "container-name", "container-type", "content",
    "content-visibility", "continue", "corner-bottom-left-shape", "corner-bottom-right-shape",
    "corner-shape", "corner-top-left-shape", "corner-top-right-shape",
    "counter-increment", "counter-reset", "counter-set", "cursor",
    "direction", "display", "dominant-baseline", "empty-cells", "field-sizing", "filter", "flex",
    "flex-basis", "flex-direction", "flood-color", "flood-opacity",
    "flex-flow", "flex-grow", "flex-shrink", "flex-wrap", "float", "flow-tolerance", "font", "font-family",
    "font-feature-settings", "font-kerning", "font-language-override", "font-optical-sizing", "font-palette",
    "font-size", "font-size-adjust", "font-stretch", "font-style", "font-synthesis",
    "font-synthesis-position", "font-synthesis-small-caps", "font-synthesis-style", "font-synthesis-weight",
    "font-variant", "font-variant-alternates", "font-variant-caps", "font-variant-east-asian", "font-variant-emoji",
    "font-variant-ligatures", "font-variant-numeric", "font-variant-position",
    "font-variation-settings", "font-weight", "font-width", "font-display", "forced-color-adjust", "gap",
    "grid", "grid-area", "grid-auto-columns", "grid-auto-flow", "grid-auto-rows",
    "grid-column", "grid-column-end", "grid-column-gap", "grid-column-start", "grid-gap",
    "grid-row", "grid-row-end", "grid-row-gap", "grid-row-start", "grid-lanes", "grid-lanes-direction", "grid-lanes-pack", "grid-template",
    "grid-template-areas", "grid-template-columns", "grid-template-rows", "hanging-punctuation", "height",
    "hyphenate-character", "hyphenate-limit-chars", "hyphens", "image-orientation", "image-rendering", "image-resolution",
    "initial-letter", "inline-size", "inset", "inset-block", "inset-block-end", "inset-block-start",
    "inset-inline", "inset-inline-end", "inset-inline-start", "interactivity", "interpolate-size", "isolation", "justify-content",
    "justify-items", "justify-self", "left", "letter-spacing", "lighting-color", "line-break", "line-clamp", "line-height",
    "list-style", "list-style-image", "list-style-position", "list-style-type", "margin",
    "margin-block", "margin-block-end", "margin-block-start", "margin-bottom",
    "margin-inline", "margin-inline-end", "margin-inline-start", "margin-left",
    "margin-right", "margin-top", "margin-trim", "mask",
    "mask-border-mode", "mask-border-outset", "mask-border-repeat", "mask-border-slice", "mask-border-source", "mask-border-width",
    "mask-clip", "mask-composite", "mask-image",
    "mask-mode", "mask-origin", "mask-position", "mask-repeat", "mask-size", "mask-type", "max-lines",
    "nav-down", "nav-left", "nav-right", "nav-up",
    "max-block-size", "max-height", "max-inline-size", "max-width", "min-block-size",
    "min-height", "min-inline-size", "min-width", "mix-blend-mode", "object-fit", "object-view-box",
    "object-position", "offset", "offset-anchor", "offset-distance", "offset-path",
    "offset-position", "offset-rotate", "opacity", "order", "orphans", "outline",
    "outline-color", "outline-offset", "outline-style", "outline-width", "overflow",
    "overflow-anchor", "overflow-block", "overflow-clip-margin", "overflow-inline",
    "overflow-wrap", "overflow-x", "overflow-y", "overlay", "overscroll-behavior",
    "overscroll-behavior-block", "overscroll-behavior-inline", "overscroll-behavior-x",
    "overscroll-behavior-y", "override-colors", "padding", "padding-block",
    "padding-block-end", "padding-block-start", "padding-bottom", "padding-inline",
    "padding-inline-end", "padding-inline-start", "padding-left", "padding-right",
    "padding-top", "page", "page-break-after", "page-break-before", "page-break-inside",
    "paint-order", "perspective", "perspective-origin", "place-content", "place-items", "print-color-adjust",
    "place-self", "pointer-events", "position", "position-anchor", "position-try", "position-try-fallbacks",
    "position-try-order", "position-visibility", "quotes", "reading-flow", "reading-order", "resize", "right", "rotate",
    "row-gap", "row-rule", "row-rule-color", "row-rule-style", "row-rule-width", "ruby-align", "ruby-merge",
    "ruby-overhang", "ruby-position", "rule", "rule-color", "rule-style", "rule-width", "scale", "scroll-behavior",
    "scroll-margin", "scroll-margin-block",
    "scroll-margin-block-end", "scroll-margin-block-start", "scroll-margin-bottom",
    "scroll-margin-inline", "scroll-margin-inline-end", "scroll-margin-inline-start",
    "scroll-margin-left", "scroll-margin-right", "scroll-margin-top", "scroll-padding",
    "scroll-padding-block", "scroll-padding-block-end", "scroll-padding-block-start",
    "scroll-padding-bottom", "scroll-padding-inline", "scroll-padding-inline-end",
    "scroll-padding-inline-start", "scroll-padding-left", "scroll-padding-right",
    "scroll-initial-target", "scroll-axis-lock", "scroll-marker-group", "scroll-target-group",
    "scroll-padding-top", "scroll-snap-align", "scroll-snap-stop", "scroll-snap-type",
    "scrollbar-color", "scrollbar-gutter", "scrollbar-width", "shape-image-threshold",
    "shape-margin", "shape-outside", "size", "tab-size", "table-layout",
    "text-align", "text-align-all", "text-align-last", "text-autospace", "text-combine-upright", "text-decoration",
    "text-box-edge", "text-decoration-color", "text-decoration-inset", "text-decoration-line", "text-decoration-skip-ink",
    "text-decoration-skip-spaces", "text-decoration-style", "text-decoration-thickness", "text-emphasis",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-fit", "text-group-align", "text-indent",
    "text-justify", "text-orientation", "text-overflow", "text-rendering", "text-shadow", "text-spacing", "text-spacing-trim",
    "text-transform", "text-underline-offset", "text-underline-position",
    "text-wrap", "text-wrap-mode", "text-wrap-style", "top",
    "touch-action", "transform", "transform-box", "transform-origin", "transform-style",
    "transition", "transition-behavior", "transition-delay", "transition-duration", "transition-property",
    "transition-timing-function", "translate", "unicode-bidi", "unicode-range",
    "user-select", "vertical-align", "view-transition-class", "view-transition-group", "view-transition-name",
    "visibility", "white-space", "white-space-collapse", "widows", "width",
    "will-change", "word-break", "word-space-transform", "word-spacing", "word-wrap", "writing-mode", "z-index", "zoom",
    "text-size-adjust", "text-box-trim",
    "cx", "cy", "x", "y", "r", "rx", "ry", "d", "fill", "fill-opacity", "fill-rule",
    "stroke", "stroke-dasharray", "stroke-dashoffset", "stroke-linecap", "stroke-linejoin", "stroke-miterlimit",
    "stroke-opacity", "stroke-width",
    "color-interpolation", "glyph-orientation-vertical", "kerning", "marker", "marker-start", "marker-mid", "marker-end",
    "shape-rendering", "stop-color", "stop-opacity", "text-anchor", "vector-effect",
    "position-area",
    "-webkit-border-radius", "-webkit-border-top-left-radius", "-webkit-border-top-right-radius",
    "-webkit-border-bottom-right-radius", "-webkit-border-bottom-left-radius",
    "-webkit-transform", "-webkit-transform-origin", "-webkit-perspective", "-webkit-transition", "-webkit-animation",
    "-webkit-user-select", "-webkit-box-sizing", "-webkit-appearance", "-webkit-line-clamp",
    "-webkit-align-content", "-webkit-align-items", "-webkit-align-self", "-webkit-flex",
    "-webkit-flex-basis", "-webkit-flex-direction", "-webkit-flex-flow", "-webkit-flex-grow",
    "-webkit-flex-shrink", "-webkit-flex-wrap", "-webkit-justify-content", "-webkit-order",
    "-webkit-box-orient", "-webkit-box-direction", "-webkit-background-clip",
    "-moz-animation", "-moz-transform", "-moz-box-sizing", "-moz-appearance",
];

fn isStandardCssProperty(s: []const u8): bool {
    for (p of STANDARD_CSS_PROPERTIES) {
        if (std.mem.eql(u8, s, p)) return true;
    }
    return false;
}

fn isStandardCssPropertyLower(s: []const u8): bool {
    for (p of STANDARD_CSS_PROPERTIES) {
        if (std.ascii.eqlIgnoreCase(s, p)) return true;
    }
    return false;
}

fn cssPropCamelToKebab(alloc: std.mem.Allocator, str: []const u8): ([]u8)? {
    if (str.len == 0 || std.mem.startsWith(u8, str, "--")) {
        return alloc.dupe(u8, str) catch null;
    }
    if (str[0] == '-') {
        return toLowerAlloc(alloc, str);
    }
    let body = str;
    let prefix: []const u8 = "";
    if (std.mem.startsWith(u8, str, "webkit") || std.mem.startsWith(u8, str, "Webkit")) {
        prefix = "-webkit-";
        body = str[6..];
    } else if (std.mem.startsWith(u8, str, "Moz")) {
        prefix = "-moz-";
        body = str[3..];
    }
    let out: std.ArrayListUnmanaged(u8) = .empty;
    out.appendSlice(alloc, prefix) catch {
        out.deinit(alloc);
        return null;
    };
    if (body.len > 0) {
        out.append(alloc, toLowerAscii(body[0])) catch {
            out.deinit(alloc);
            return null;
        };
        let i: usize = 1;
        while (i < body.len) : (i += 1) {
            const c = body[i];
            if (c >= 'A' && c <= 'Z') {
                out.append(alloc, '-') catch {
                    out.deinit(alloc);
                    return null;
                };
                out.append(alloc, c + 32) catch {
                    out.deinit(alloc);
                    return null;
                };
            } else {
                out.append(alloc, c) catch {
                    out.deinit(alloc);
                    return null;
                };
            }
        }
    }
    return out.toOwnedSlice(alloc) catch null;
}

fn isCssPropertySupportedStr(alloc: std.mem.Allocator, prop: []const u8): bool {
    if (prop.len == 0) return false;
    if (trimCss(prop).len != prop.len) return false;
    if (std.mem.startsWith(u8, prop, "--")) return prop.len > 2;
    if (isStandardCssProperty(prop) || isStandardCssPropertyLower(prop)) return true;
    const kebab = cssPropCamelToKebab(alloc, prop) orelse return false;
    defer alloc.free(kebab);
    return isStandardCssProperty(kebab);
}

// =========================================================================
// 3. Color Validation, Tokenization, env(), calc()
// =========================================================================

const NAMED_COLORS: [189][]const u8 = [
    "black", "silver", "gray", "white", "maroon", "red", "purple", "fuchsia",
    "green", "lime", "olive", "yellow", "navy", "blue", "teal", "aqua",
    "orange", "aliceblue", "antiquewhite", "aquamarine", "azure", "beige",
    "bisque", "blanchedalmond", "blueviolet", "brown", "burlywood", "cadetblue",
    "chartreuse", "chocolate", "coral", "cornflowerblue", "cornsilk", "crimson",
    "cyan", "darkblue", "darkcyan", "darkgoldenrod", "darkgray", "darkgreen",
    "darkgrey", "darkkhaki", "darkmagenta", "darkolivegreen", "darkorange",
    "darkorchid", "darkred", "darksalmon", "darkseagreen", "darkslateblue",
    "darkslategray", "darkslategrey", "darkturquoise", "darkviolet", "deeppink",
    "deepskyblue", "dimgray", "dimgrey", "dodgerblue", "firebrick", "floralwhite",
    "forestgreen", "gainsboro", "ghostwhite", "gold", "goldenrod", "greenyellow",
    "grey", "honeydew", "hotpink", "indianred", "indigo", "ivory", "khaki",
    "lavender", "lavenderblush", "lawngreen", "lemonchiffon", "lightblue",
    "lightcoral", "lightcyan", "lightgoldenrodyellow", "lightgray", "lightgreen",
    "lightgrey", "lightpink", "lightsalmon", "lightseagreen", "lightskyblue",
    "lightslategray", "lightslategrey", "lightsteelblue", "lightyellow", "limegreen",
    "linen", "magenta", "mediumaquamarine", "mediumblue", "mediumorchid",
    "mediumpurple", "mediumseagreen", "mediumslateblue", "mediumspringgreen",
    "mediumturquoise", "mediumvioletred", "midnightblue", "mintcream", "mistyrose",
    "moccasin", "navajowhite", "oldlace", "olivedrab", "orangered", "orchid",
    "palegoldenrod", "palegreen", "paleturquoise", "palevioletred", "papayawhip",
    "peachpuff", "peru", "pink", "plum", "powderblue", "rosybrown", "royalblue",
    "activetext", "buttonborder", "buttonface", "buttontext", "canvas", "canvastext",
    "field", "fieldtext", "graytext", "highlight", "highlighttext", "linktext",
    "mark", "marktext", "selecteditem", "selecteditemtext", "visitedtext",
    "accentcolor", "accentcolortext", "activeborder", "activecaption", "appworkspace",
    "background", "buttonhighlight", "buttonshadow", "captiontext", "inactiveborder",
    "inactivecaption", "inactivecaptiontext", "infobackground", "infotext", "menu",
    "menutext", "scrollbar", "threeddarkshadow", "threedface", "threedhighlight",
    "threedlightshadow", "threedshadow", "window", "windowframe", "windowtext",
    "saddlebrown", "salmon", "sandybrown", "seagreen", "seashell", "sienna",
    "skyblue", "slateblue", "slategray", "slategrey", "snow", "springgreen",
    "steelblue", "tan", "thistle", "tomato", "turquoise", "violet", "wheat",
    "whitesmoke", "yellowgreen",
];

fn isNamedOrSystemColor(s: []const u8): bool {
    if (s.len == 0) return false;
    for (ch of s) {
        if (!isAlpha(ch)) return false;
    }
    for (nc of NAMED_COLORS) {
        if (std.ascii.eqlIgnoreCase(s, nc)) return true;
    }
    return false;
}

const VALID_CALC_UNITS: [62][]const u8 = [
    "px", "em", "rem", "ex", "rex", "cap", "rcap", "ch", "rch", "ic", "ric", "lh", "rlh",
    "vw", "vh", "vi", "vb", "vmin", "vmax", "svw", "svh", "svi", "svb", "svmin", "svmax",
    "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax", "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax",
    "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax", "cm", "mm", "q", "in", "pt", "pc", "%",
    "deg", "rad", "grad", "turn", "s", "ms", "hz", "khz", "dpi", "dpcm", "dppx", "x",
];

fn isValidCalcUnit(u: []const u8): bool {
    for (cu of VALID_CALC_UNITS) {
        if (std.ascii.eqlIgnoreCase(u, cu)) return true;
    }
    return false;
}

const CALC_FUNCS: [26][]const u8 = [
    "calc", "min", "max", "clamp", "round", "mod", "rem",
    "sin", "cos", "tan", "asin", "acos", "atan", "atan2",
    "pow", "sqrt", "hypot", "log", "exp", "abs", "sign",
    "sibling-index", "sibling-count", "progress", "media-progress", "container-progress",
];

fn isCalcFuncName(s: []const u8): bool {
    for (f of CALC_FUNCS) {
        if (std.ascii.eqlIgnoreCase(s, f)) return true;
    }
    return false;
}

const CALC_CONSTS: [9][]const u8 = [
    "e", "pi", "infinity", "-infinity", "nan", "nearest", "up", "down", "to-zero",
];

fn isCalcConst(s: []const u8): bool {
    for (c of CALC_CONSTS) {
        if (std.ascii.eqlIgnoreCase(s, c)) return true;
    }
    return false;
}

fn parseNumberPrefix(s: []const u8): usize? {
    if (s.len == 0) return null;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    let has_digit = false;
    while (i < s.len && isDigit(s[i])) : (i += 1) {
        has_digit = true;
    }
    if (i < s.len && s[i] == '.') {
        i += 1;
        while (i < s.len && isDigit(s[i])) : (i += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return null;
    if (i < s.len && (s[i] == 'e' || s[i] == 'E')) {
        let j = i + 1;
        if (j < s.len && (s[j] == '+' || s[j] == '-')) j += 1;
        let has_exp = false;
        while (j < s.len && isDigit(s[j])) : (j += 1) {
            has_exp = true;
        }
        if (has_exp) i = j;
    }
    return i;
}

fn isPureNumber(s: []const u8): bool {
    if (nlen := parseNumberPrefix(s)) {
        return nlen == s.len;
    }
    return false;
}

fn isPureInt(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (s[i] == '+' || s[i] == '-') i += 1;
    if (i >= s.len) return false;
    while (i < s.len) : (i += 1) {
        if (!isDigit(s[i])) return false;
    }
    return true;
}

fn isNumberWithExactUnit(s: []const u8, unit: []const u8): bool {
    if (nlen := parseNumberPrefix(s)) {
        return std.ascii.eqlIgnoreCase(s[nlen..], unit);
    }
    return false;
}

fn isNumberWithAngleUnit(s: []const u8): bool {
    if (nlen := parseNumberPrefix(s)) {
        const u = s[nlen..];
        return std.ascii.eqlIgnoreCase(u, "deg") ||
            std.ascii.eqlIgnoreCase(u, "rad") ||
            std.ascii.eqlIgnoreCase(u, "grad") ||
            std.ascii.eqlIgnoreCase(u, "turn");
    }
    return false;
}

fn isNumberWithTimeUnit(s: []const u8): bool {
    if (nlen := parseNumberPrefix(s)) {
        const u = s[nlen..];
        return std.ascii.eqlIgnoreCase(u, "s") || std.ascii.eqlIgnoreCase(u, "ms");
    }
    return false;
}

fn isNumberWithResUnit(s: []const u8): bool {
    if (s.len == 0 || s[0] == '-') return false;
    if (nlen := parseNumberPrefix(s)) {
        const u = s[nlen..];
        return std.ascii.eqlIgnoreCase(u, "dpi") ||
            std.ascii.eqlIgnoreCase(u, "dpcm") ||
            std.ascii.eqlIgnoreCase(u, "dppx") ||
            std.ascii.eqlIgnoreCase(u, "x");
    }
    return false;
}

const LENGTH_UNITS: [49][]const u8 = [
    "px", "cm", "mm", "q", "in", "pt", "pc", "em", "rem", "ex", "ch", "cap", "ic", "lh", "rlh",
    "vw", "vh", "vi", "vb", "vmin", "vmax", "svw", "svh", "svi", "svb", "svmin", "svmax",
    "lvw", "lvh", "lvi", "lvb", "lvmin", "lvmax", "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax",
    "cqw", "cqh", "cqi", "cqb", "cqmin", "cqmax", "rex", "rcap", "rch", "ric",
];

fn isLengthUnit(u: []const u8): bool {
    for (lu of LENGTH_UNITS) {
        if (std.ascii.eqlIgnoreCase(u, lu)) return true;
    }
    return false;
}

fn isNumberWithLengthUnit(s: []const u8): bool {
    if (nlen := parseNumberPrefix(s)) {
        return isLengthUnit(s[nlen..]);
    }
    return false;
}

fn isValidEnvCalls(val: []const u8): bool {
    let i: usize = 0;
    while (i < val.len) {
        // Find next env( not preceded by [a-z0-9_-]
        let found_open: usize? = null;
        let k = i;
        while (k + 4 <= val.len) : (k += 1) {
            if (std.ascii.eqlIgnoreCase(val[k .. k + 4], "env(")) {
                if (k == 0 || !isIdentChar(val[k - 1])) {
                    found_open = k + 3;
                    break;
                }
            }
        }
        if (found_open == null) break;
        const open_idx = found_open.?;
        let j = open_idx + 1;
        let stack: [64]u8 = undefined;
        let sp: usize = 1;
        stack[0] = '(';
        let comma_idx: usize? = null;
        let in_str: u8 = 0;
        while (j < val.len && sp > 0) {
            const ch = val[j];
            if (in_str != 0) {
                if (ch == '\\' && j + 1 < val.len) {
                    j += 2;
                    continue;
                }
                if (ch == in_str) in_str = 0;
                j += 1;
                continue;
            }
            if (ch == '/' && j + 1 < val.len && val[j + 1] == '*') {
                if (end_rel := std.mem.indexOf(u8, val[j + 2 ..], "*/")) {
                    j = j + 2 + end_rel + 2;
                    continue;
                }
                return false;
            }
            if (ch == '"' || ch == '\'') {
                in_str = ch;
                j += 1;
                continue;
            }
            if (ch == '(' || ch == '[' || ch == '{') {
                if (sp >= 64) return false;
                stack[sp] = ch;
                sp += 1;
            } else if (ch == ')' || ch == ']' || ch == '}') {
                if (sp == 0) return false;
                sp -= 1;
                const top = stack[sp];
                if ((ch == ')' && top != '(') || (ch == ']' && top != '[') || (ch == '}' && top != '{')) return false;
            } else if (ch == ',' && sp == 1 && comma_idx == null) {
                comma_idx = j;
            }
            j += 1;
        }
        if (sp > 0 || in_str != 0) return false;
        const arg_end = if (comma_idx != null) comma_idx.? else (j - 1);
        const first_raw = val[open_idx + 1 .. arg_end];
        const first_trimmed = trimCss(first_raw);
        if (first_trimmed.len == 0) return false;
        // Validate first token as CSS ident and remaining tokens as digits
        let ti: usize = 0;
        let tok_idx: usize = 0;
        while (ti < first_trimmed.len) {
            while (ti < first_trimmed.len && isCssWs(first_trimmed[ti])) ti += 1;
            if (ti >= first_trimmed.len) break;
            const ts = ti;
            while (ti < first_trimmed.len && !isCssWs(first_trimmed[ti])) ti += 1;
            const tok = first_trimmed[ts..ti];
            if (tok_idx == 0) {
                // /^(?:--|-?[a-z_\\])[a-z0-9_\\-]*$/i
                let ok_start = false;
                if (std.mem.startsWith(u8, tok, "--")) ok_start = true;
                else if (tok[0] == '-' && tok.len >= 2 && (isAlpha(tok[1]) || tok[1] == '_' || tok[1] == '\\')) ok_start = true;
                else if (isAlpha(tok[0]) || tok[0] == '_' || tok[0] == '\\') ok_start = true;
                if (!ok_start) return false;
                for (tc of tok) {
                    if (!(isIdentChar(tc) || tc == '\\')) return false;
                }
            } else {
                for (tc of tok) {
                    if (!isDigit(tc)) return false;
                }
            }
            tok_idx += 1;
        }
        if (tok_idx == 0) return false;
        if (comma_idx != null) {
            const fb = val[comma_idx.? + 1 .. j - 1];
            if (containsFuncIgnoreCase(fb, "env") && !isValidEnvCalls(fb)) return false;
        }
        i = j;
    }
    return true;
}

fn isMathFuncCall(s: []const u8): bool {
    return (s.len >= 5 && std.ascii.eqlIgnoreCase(s[0..5], "calc(")) ||
        (s.len >= 4 && std.ascii.eqlIgnoreCase(s[0..4], "min(")) ||
        (s.len >= 4 && std.ascii.eqlIgnoreCase(s[0..4], "max(")) ||
        (s.len >= 6 && std.ascii.eqlIgnoreCase(s[0..6], "clamp("));
}

fn isUnitlessCalcFn(id: []const u8): bool {
    return std.ascii.eqlIgnoreCase(id, "sin") ||
        std.ascii.eqlIgnoreCase(id, "cos") ||
        std.ascii.eqlIgnoreCase(id, "tan") ||
        std.ascii.eqlIgnoreCase(id, "asin") ||
        std.ascii.eqlIgnoreCase(id, "acos") ||
        std.ascii.eqlIgnoreCase(id, "atan") ||
        std.ascii.eqlIgnoreCase(id, "sqrt") ||
        std.ascii.eqlIgnoreCase(id, "pow") ||
        std.ascii.eqlIgnoreCase(id, "log") ||
        std.ascii.eqlIgnoreCase(id, "exp") ||
        std.ascii.eqlIgnoreCase(id, "sign");
}

struct CalcDims {
    pct: i8 = 0;
    angle: i8 = 0;
    length: i8 = 0;

    static fn fromKind(kind: u8): CalcDims {
        if (kind == 1) return CalcDims{ pct: 1 };
        if (kind == 2) return CalcDims{ angle: 1 };
        if (kind == 3) return CalcDims{ length: 1 };
        return CalcDims{};
    }

    fn eql(other: CalcDims): bool {
        return _.pct == other.pct && _.angle == other.angle && _.length == other.length;
    }

    fn mul(other: CalcDims): CalcDims {
        return CalcDims{
            pct: _.pct +| other.pct,
            angle: _.angle +| other.angle,
            length: _.length +| other.length,
        };
    }

    fn div(other: CalcDims): CalcDims {
        return CalcDims{
            pct: _.pct -| other.pct,
            angle: _.angle -| other.angle,
            length: _.length -| other.length,
        };
    }

    fn isSimple(): bool {
        if (_.pct < 0 || _.angle < 0 || _.length < 0) return false;
        const total = @as(i32, _.pct) + @as(i32, _.angle) + @as(i32, _.length);
        return total <= 1;
    }
}

fn calcUnitKind(u: []const u8): u8 {
    if (u.len == 0) return 0;
    if (std.mem.eql(u8, u, "%")) return 1;
    if (std.ascii.eqlIgnoreCase(u, "deg") || std.ascii.eqlIgnoreCase(u, "rad") ||
        std.ascii.eqlIgnoreCase(u, "grad") || std.ascii.eqlIgnoreCase(u, "turn")) return 2;
    return 3;
}

fn isValidCalcSyntax(tok: []const u8): bool {
    if (containsFuncIgnoreCase(tok, "env")) return isValidEnvCalls(tok);
    if (containsFuncIgnoreCase(tok, "var") || containsFuncIgnoreCase(tok, "attr") ||
        containsFuncIgnoreCase(tok, "anchor") || containsFuncIgnoreCase(tok, "anchor-size")) return true;

    let fn_name: []const u8 = "";
    let body_start: usize = 0;
    if (tok.len >= 6 && std.ascii.eqlIgnoreCase(tok[0..5], "calc(") && tok[tok.len - 1] == ')') {
        fn_name = "calc";
        body_start = 5;
    } else if (tok.len >= 5 && std.ascii.eqlIgnoreCase(tok[0..4], "min(") && tok[tok.len - 1] == ')') {
        fn_name = "min";
        body_start = 4;
    } else if (tok.len >= 5 && std.ascii.eqlIgnoreCase(tok[0..4], "max(") && tok[tok.len - 1] == ')') {
        fn_name = "max";
        body_start = 4;
    } else if (tok.len >= 7 && std.ascii.eqlIgnoreCase(tok[0..6], "clamp(") && tok[tok.len - 1] == ')') {
        fn_name = "clamp";
        body_start = 6;
    } else {
        return true;
    }

    const body = trimCss(tok[body_start .. tok.len - 1]);
    if (body.len == 0) return false;
    if (std.mem.indexOf(u8, body, "/*") != null || std.mem.indexOf(u8, body, "*/") != null) return false;

    let i: usize = 0;
    let expect_val = true;
    let depth: usize = 0;
    let top_commas: usize = 0;
    let term_dims: [64]CalcDims = [CalcDims{}; 64];
    let expr_dims: [64]CalcDims = [CalcDims{}; 64];
    let expr_has_term: [64]bool = [false; 64];
    let pending_op: [64]u8 = [0; 64];
    let is_unitless_fn: [64]bool = [false; 64];
    while (i < body.len) {
        const ch = body[i];
        if (isCssWs(ch)) {
            i += 1;
            continue;
        }
        if (ch == '(') {
            if (!expect_val || depth + 1 >= 64) return false;
            depth += 1;
            term_dims[depth] = CalcDims{};
            expr_dims[depth] = CalcDims{};
            expr_has_term[depth] = false;
            pending_op[depth] = 0;
            is_unitless_fn[depth] = false;
            i += 1;
            continue;
        }
        if (ch == ')') {
            if (expect_val || depth == 0) return false;
            if (expr_has_term[depth] && !expr_dims[depth].eql(term_dims[depth])) return false;
            const final_dims: CalcDims = if (expr_has_term[depth]) expr_dims[depth] else term_dims[depth];
            const sub_dims: CalcDims = if (is_unitless_fn[depth]) CalcDims{} else final_dims;
            depth -= 1;
            const op = pending_op[depth];
            if (op == '*') {
                term_dims[depth] = term_dims[depth].mul(sub_dims);
            } else if (op == '/') {
                term_dims[depth] = term_dims[depth].div(sub_dims);
            } else {
                term_dims[depth] = sub_dims;
            }
            pending_op[depth] = 0;
            i += 1;
            continue;
        }
        if (ch == ',') {
            if (expect_val || (std.mem.eql(u8, fn_name, "calc") && depth == 0)) return false;
            if (expr_has_term[depth] && !expr_dims[depth].eql(term_dims[depth])) return false;
            if (depth == 0) top_commas += 1;
            term_dims[depth] = CalcDims{};
            expr_dims[depth] = CalcDims{};
            expr_has_term[depth] = false;
            pending_op[depth] = 0;
            expect_val = true;
            i += 1;
            continue;
        }
        if ((ch == '+' || ch == '-') && !expect_val) {
            if (expr_has_term[depth]) {
                if (!expr_dims[depth].eql(term_dims[depth])) return false;
            } else {
                expr_has_term[depth] = true;
                expr_dims[depth] = term_dims[depth];
            }
            term_dims[depth] = CalcDims{};
            pending_op[depth] = 0;
            expect_val = true;
            i += 1;
            continue;
        }
        if ((ch == '*' || ch == '/') && !expect_val) {
            pending_op[depth] = ch;
            expect_val = true;
            i += 1;
            continue;
        }
        if (!expect_val) return false;

        const rest = body[i..];
        if (nlen := parseNumberPrefix(rest)) {
            let uend = nlen;
            while (uend < rest.len && (isAlpha(rest[uend]) || rest[uend] == '%')) uend += 1;
            const unit_str = rest[nlen..uend];
            if (unit_str.len > 0) {
                if (!isValidCalcUnit(unit_str)) return false;
            }
            const val_dims = CalcDims.fromKind(calcUnitKind(unit_str));
            const op = pending_op[depth];
            if (op == '*') {
                term_dims[depth] = term_dims[depth].mul(val_dims);
            } else if (op == '/') {
                term_dims[depth] = term_dims[depth].div(val_dims);
            } else {
                term_dims[depth] = val_dims;
            }
            pending_op[depth] = 0;
            i += uend;
            expect_val = false;
            continue;
        }
        if (isAlpha(rest[0]) || rest[0] == '_' || rest[0] == '-') {
            let id_end: usize = 1;
            while (id_end < rest.len && isIdentChar(rest[id_end])) id_end += 1;
            const id = rest[0..id_end];
            if (i + id_end < body.len && body[i + id_end] == '(') {
                if (!isCalcFuncName(id)) return false;
                if (std.ascii.eqlIgnoreCase(id, "sibling-index") || std.ascii.eqlIgnoreCase(id, "sibling-count")) {
                    let k = i + id_end + 1;
                    while (k < body.len && isCssWs(body[k])) k += 1;
                    if (k >= body.len || body[k] != ')') return false;
                    if (pending_op[depth] == 0) term_dims[depth] = CalcDims{};
                    pending_op[depth] = 0;
                    i = k + 1;
                    expect_val = false;
                    continue;
                }
                if (depth + 1 >= 64) return false;
                depth += 1;
                term_dims[depth] = CalcDims{};
                expr_dims[depth] = CalcDims{};
                expr_has_term[depth] = false;
                pending_op[depth] = 0;
                is_unitless_fn[depth] = isUnitlessCalcFn(id);
                i += id_end + 1;
                expect_val = true;
                continue;
            }
            if (!isCalcConst(id) || std.ascii.eqlIgnoreCase(id, "up")) return false;
            if (pending_op[depth] == 0) term_dims[depth] = CalcDims{};
            pending_op[depth] = 0;
            i += id_end;
            expect_val = false;
            continue;
        }
        return false;
    }
    if (depth != 0 || expect_val) return false;
    if (expr_has_term[0] && !expr_dims[0].eql(term_dims[0])) return false;
    const out_dims: CalcDims = if (expr_has_term[0]) expr_dims[0] else term_dims[0];
    if (!out_dims.isSimple()) return false;
    if (std.mem.eql(u8, fn_name, "clamp") && top_commas != 2) return false;
    return true;
}

fn splitTopLevelComma(alloc: std.mem.Allocator, s: []const u8): std.ArrayListUnmanaged([]const u8) {
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    let depth: usize = 0;
    let quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 2;
                continue;
            }
            if (ch == quote) quote = 0;
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            i += 1;
            continue;
        }
        if (ch == '(') depth += 1;
        else if (ch == ')' && depth > 0) depth -= 1;
        else if (depth == 0 && ch == ',') {
            out.append(alloc, trimCss(s[start..i])) catch {};
            start = i + 1;
        }
        i += 1;
    }
    const tail = trimCss(s[start..]);
    if (tail.len > 0 || out.items.len > 0) {
        out.append(alloc, tail) catch {};
    }
    return out;
}

fn splitCssTokens(alloc: std.mem.Allocator, s: []const u8): std.ArrayListUnmanaged([]const u8) {
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    let depth: usize = 0;
    let quote: u8 = 0;
    let tok_start: usize? = null;
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (quote != 0) {
            if (tok_start == null) tok_start = i;
            if (ch == '\\' && i + 1 < s.len) {
                i += 2;
                continue;
            }
            if (ch == quote) quote = 0;
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            if (tok_start == null) tok_start = i;
            quote = ch;
            i += 1;
            continue;
        }
        if (ch == '\\' && i + 1 < s.len) {
            if (tok_start == null) tok_start = i;
            i += 2;
            continue;
        }
        if (ch == '(') {
            if (tok_start == null) tok_start = i;
            depth += 1;
            i += 1;
            continue;
        }
        if (ch == ')' && depth > 0) {
            depth -= 1;
            i += 1;
            continue;
        }
        if (depth == 0 && isCssWs(ch)) {
            if (st := tok_start) {
                out.append(alloc, s[st..i]) catch {};
                tok_start = null;
            }
        } else {
            if (tok_start == null) tok_start = i;
        }
        i += 1;
    }
    if (st := tok_start) {
        out.append(alloc, s[st..]) catch {};
    }
    return out;
}

fn splitTopLevelSlash(alloc: std.mem.Allocator, s: []const u8): std.ArrayListUnmanaged([]const u8) {
    let out: std.ArrayListUnmanaged([]const u8) = .empty;
    let depth: usize = 0;
    let quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < s.len) {
        const ch = s[i];
        if (quote != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 2;
                continue;
            }
            if (ch == quote) quote = 0;
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            quote = ch;
            i += 1;
            continue;
        }
        if (ch == '(') depth += 1;
        else if (ch == ')' && depth > 0) depth -= 1;
        else if (depth == 0 && ch == '/') {
            out.append(alloc, trimCss(s[start..i])) catch {};
            start = i + 1;
        }
        i += 1;
    }
    out.append(alloc, trimCss(s[start..])) catch {};
    return out;
}

fn stripCssCommentsAndUnescapeAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    const trimmed = trimCss(raw);
    let no_comments: std.ArrayListUnmanaged(u8) = .empty;
    defer no_comments.deinit(alloc);
    let i: usize = 0;
    while (i < trimmed.len) {
        if (trimmed[i] == '/' && i + 1 < trimmed.len && trimmed[i + 1] == '*') {
            if (end_rel := std.mem.indexOf(u8, trimmed[i + 2 ..], "*/")) {
                no_comments.append(alloc, ' ') catch return null;
                i = i + 2 + end_rel + 2;
                continue;
            }
        }
        no_comments.append(alloc, trimmed[i]) catch return null;
        i += 1;
    }
    const clean = trimCss(no_comments.items);
    if (std.mem.indexOfScalar(u8, clean, '\\') == null) {
        return alloc.dupe(u8, clean) catch null;
    }
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let j: usize = 0;
    while (j < clean.len) {
        if (clean[j] == '\\' && j + 1 < clean.len) {
            j += 1;
            if (isHexDigit(clean[j])) {
                let cp: u32 = 0;
                let count: usize = 0;
                while (j < clean.len && count < 6 && isHexDigit(clean[j])) : (j += 1) {
                    const d: u32 = if (clean[j] >= '0' && clean[j] <= '9') (clean[j] - '0')
                        else if (clean[j] >= 'a' && clean[j] <= 'f') (clean[j] - 'a' + 10)
                        else (clean[j] - 'A' + 10);
                    cp = cp * 16 + d;
                    count += 1;
                }
                if (j < clean.len && isCssWs(clean[j])) j += 1;
                if (cp > 0 && cp <= 0x10FFFF) {
                    let utf8_buf: [4]u8 = undefined;
                    const n = std.unicode.utf8Encode(@intCast(cp), &utf8_buf) catch 0;
                    if (n > 0) {
                        out.appendSlice(alloc, utf8_buf[0..n]) catch {
                            out.deinit(alloc);
                            return null;
                        };
                    } else {
                        out.appendSlice(alloc, "\xEF\xBF\xBD") catch {
                            out.deinit(alloc);
                            return null;
                        };
                    }
                } else {
                    out.appendSlice(alloc, "\xEF\xBF\xBD") catch {
                        out.deinit(alloc);
                        return null;
                    };
                }
            } else {
                out.append(alloc, clean[j]) catch {
                    out.deinit(alloc);
                    return null;
                };
                j += 1;
            }
        } else {
            out.append(alloc, clean[j]) catch {
                out.deinit(alloc);
                return null;
            };
            j += 1;
        }
    }
    return out.toOwnedSlice(alloc) catch null;
}

fn isValidCalcColorArg(s: []const u8): bool {
    return isMathFuncCall(s) && isValidCalcSyntax(s);
}

fn hasTopLevelComma(s: []const u8): bool {
    let depth: usize = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (q != 0) {
            if (ch == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (ch == q) q = 0;
            continue;
        }
        if (ch == '"' || ch == '\'') {
            q = ch;
        } else if (ch == '(') {
            depth += 1;
        } else if (ch == ')') {
            if (depth > 0) depth -= 1;
        } else if (ch == ',' && depth == 0) {
            return true;
        }
    }
    return false;
}

fn isValidRelCalcColorArgImpl(alloc: std.mem.Allocator, s: []const u8, allow_channel_letters: bool): bool {
    if (!isMathFuncCall(s)) return false;
    // Replace allowed channel keywords / alpha with "1" for calc syntax check
    let out: std.ArrayListUnmanaged(u8) = .empty;
    defer out.deinit(alloc);
    let i: usize = 0;
    while (i < s.len) {
        if (isAlpha(s[i])) {
            const prev_ok = i == 0 || !isIdentChar(s[i - 1]);
            if (prev_ok) {
                if (i + 5 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 5], "alpha") &&
                    (i + 5 == s.len || !isIdentChar(s[i + 5]))) {
                    out.append(alloc, '1') catch return false;
                    i += 5;
                    continue;
                }
                if (allow_channel_letters) {
                    const ch_low = toLowerAscii(s[i]);
                    if ((ch_low == 'r' || ch_low == 'g' || ch_low == 'b' || ch_low == 'h' ||
                        ch_low == 's' || ch_low == 'l' || ch_low == 'w' || ch_low == 'a' ||
                        ch_low == 'c' || ch_low == 'x' || ch_low == 'y' || ch_low == 'z') &&
                        (i + 1 == s.len || !isIdentChar(s[i + 1]))) {
                        out.append(alloc, '1') catch return false;
                        i += 1;
                        continue;
                    }
                }
            }
        }
        out.append(alloc, s[i]) catch return false;
        i += 1;
    }
    return isValidCalcSyntax(out.items);
}

fn isValidRelCalcColorArg(alloc: std.mem.Allocator, s: []const u8): bool {
    return isValidRelCalcColorArgImpl(alloc, s, true);
}

fn isSiblingFuncCall(s: []const u8): bool {
    const t = trimCss(s);
    if (t.len < 2 || t[t.len - 1] != ')') return false;
    const lp = std.mem.indexOfScalar(u8, t, '(') orelse return false;
    const name = trimCss(t[0..lp]);
    const inner = trimCss(t[lp + 1 .. t.len - 1]);
    if (inner.len != 0) return false;
    return std.ascii.eqlIgnoreCase(name, "sibling-index") ||
        std.ascii.eqlIgnoreCase(name, "sibling-count");
}

fn isValidRelAlphaCalcColorArg(alloc: std.mem.Allocator, s: []const u8): bool {
    return isValidRelCalcColorArgImpl(alloc, s, false);
}

fn isRelChannelKw(t: []const u8, k1: []const u8, k2: []const u8, k3: []const u8): bool {
    return std.ascii.eqlIgnoreCase(t, k1) ||
        std.ascii.eqlIgnoreCase(t, k2) ||
        std.ascii.eqlIgnoreCase(t, k3) ||
        std.ascii.eqlIgnoreCase(t, "alpha");
}

fn isValidHexColor(v: []const u8): bool {
    if (v.len < 4 || v[0] != '#') return false;
    const hex_len = v.len - 1;
    if (hex_len != 3 && hex_len != 4 && hex_len != 6 && hex_len != 8) return false;
    for (ch of v[1..]) {
        if (!isHexDigit(ch)) return false;
    }
    return true;
}

fn isRectMixSpace(sp: []const u8): bool {
    return std.ascii.eqlIgnoreCase(sp, "srgb") ||
        std.ascii.eqlIgnoreCase(sp, "srgb-linear") ||
        std.ascii.eqlIgnoreCase(sp, "display-p3") ||
        std.ascii.eqlIgnoreCase(sp, "display-p3-linear") ||
        std.ascii.eqlIgnoreCase(sp, "a98-rgb") ||
        std.ascii.eqlIgnoreCase(sp, "prophoto-rgb") ||
        std.ascii.eqlIgnoreCase(sp, "rec2020") ||
        std.ascii.eqlIgnoreCase(sp, "lab") ||
        std.ascii.eqlIgnoreCase(sp, "oklab") ||
        std.ascii.eqlIgnoreCase(sp, "xyz") ||
        std.ascii.eqlIgnoreCase(sp, "xyz-d50") ||
        std.ascii.eqlIgnoreCase(sp, "xyz-d65");
}

fn isPolarMixSpace(sp: []const u8): bool {
    return std.ascii.eqlIgnoreCase(sp, "hsl") ||
        std.ascii.eqlIgnoreCase(sp, "hwb") ||
        std.ascii.eqlIgnoreCase(sp, "lch") ||
        std.ascii.eqlIgnoreCase(sp, "oklch");
}

fn isHueMethod(m: []const u8): bool {
    return std.ascii.eqlIgnoreCase(m, "shorter") ||
        std.ascii.eqlIgnoreCase(m, "longer") ||
        std.ascii.eqlIgnoreCase(m, "increasing") ||
        std.ascii.eqlIgnoreCase(m, "decreasing");
}

fn isColorFunctionSpace(sp: []const u8): bool {
    return std.ascii.eqlIgnoreCase(sp, "srgb") ||
        std.ascii.eqlIgnoreCase(sp, "srgb-linear") ||
        std.ascii.eqlIgnoreCase(sp, "display-p3") ||
        std.ascii.eqlIgnoreCase(sp, "display-p3-linear") ||
        std.ascii.eqlIgnoreCase(sp, "a98-rgb") ||
        std.ascii.eqlIgnoreCase(sp, "prophoto-rgb") ||
        std.ascii.eqlIgnoreCase(sp, "rec2020") ||
        std.ascii.eqlIgnoreCase(sp, "xyz") ||
        std.ascii.eqlIgnoreCase(sp, "xyz-d50") ||
        std.ascii.eqlIgnoreCase(sp, "xyz-d65");
}

fn isValidColorStr(alloc: std.mem.Allocator, val: []const u8): bool {
    const clean = stripCssCommentsAndUnescapeAlloc(alloc, val) orelse return false;
    defer alloc.free(clean);
    if (clean.len == 0) return false;

    if (containsFuncIgnoreCase(clean, "env")) {
        return isValidEnvCalls(clean);
    }

    if (std.ascii.eqlIgnoreCase(clean, "bogus")) return false;
    if (std.ascii.eqlIgnoreCase(clean, "currentcolor") || std.ascii.eqlIgnoreCase(clean, "transparent")) return true;
    if (std.ascii.startsWithIgnoreCase(clean, "var(") && clean[clean.len - 1] == ')') return true;
    if (clean[0] == '#') return isValidHexColor(clean);

    // Fast path via cap:css when no CSS4 relative/mix/calc/none expressions are present
    const has_complex = containsWordIgnoreCase(clean, "from") ||
        containsWordIgnoreCase(clean, "none") ||
        containsFuncIgnoreCase(clean, "contrast-color") ||
        containsFuncIgnoreCase(clean, "color-mix") ||
        containsFuncIgnoreCase(clean, "light-dark") ||
        containsFuncIgnoreCase(clean, "device-cmyk") ||
        containsFuncIgnoreCase(clean, "calc") ||
        containsFuncIgnoreCase(clean, "min") ||
        containsFuncIgnoreCase(clean, "max") ||
        containsFuncIgnoreCase(clean, "clamp") ||
        ((std.ascii.startsWithIgnoreCase(clean, "rgb(") || std.ascii.startsWithIgnoreCase(clean, "rgba(") ||
            std.ascii.startsWithIgnoreCase(clean, "hsl(") || std.ascii.startsWithIgnoreCase(clean, "hsla(") ||
            std.ascii.startsWithIgnoreCase(clean, "color(") || std.ascii.startsWithIgnoreCase(clean, "hwb(") ||
            std.ascii.startsWithIgnoreCase(clean, "lab(") || std.ascii.startsWithIgnoreCase(clean, "lch(") ||
            std.ascii.startsWithIgnoreCase(clean, "oklab(") || std.ascii.startsWithIgnoreCase(clean, "oklch(")) &&
            std.mem.indexOfScalar(u8, clean, ',') != null);

    if (!has_complex) {
        if (CssColor.parse(clean) != null) return true;
    }

    // Check function syntax: fn(inner)
    if (open_p := std.mem.indexOfScalar(u8, clean, '(')) {
        if (clean[clean.len - 1] != ')') return false;
        const fn_raw = clean[0..open_p];
        const inner = trimCss(clean[open_p + 1 .. clean.len - 1]);
        if (inner.len == 0) return false;

        if (std.ascii.eqlIgnoreCase(fn_raw, "contrast-color")) {
            return isValidColorStr(alloc, inner);
        }

        if (std.ascii.eqlIgnoreCase(fn_raw, "light-dark")) {
            let parts = splitTopLevelComma(alloc, inner);
            defer parts.deinit(alloc);
            return parts.items.len == 2 &&
                isValidColorStr(alloc, parts.items[0]) &&
                isValidColorStr(alloc, parts.items[1]);
        }

        if (std.ascii.eqlIgnoreCase(fn_raw, "color-mix")) {
            let parts = splitTopLevelComma(alloc, inner);
            defer parts.deinit(alloc);
            if (parts.items.len < 2) return false;
            let start_idx: usize = 0;
            if (parts.items[0].len >= 3 &&
                std.ascii.eqlIgnoreCase(parts.items[0][0..2], "in") && isCssWs(parts.items[0][2])) {
                const sp_rest = trimCss(parts.items[0][3..]);
                let sp_toks = splitCssTokens(alloc, sp_rest);
                defer sp_toks.deinit(alloc);
                if (sp_toks.items.len == 0) return false;
                const sp = sp_toks.items[0];
                if (isRectMixSpace(sp)) {
                    if (sp_toks.items.len != 1) return false;
                } else if (isPolarMixSpace(sp)) {
                    if (sp_toks.items.len != 1 &&
                        !(sp_toks.items.len == 3 && isHueMethod(sp_toks.items[1]) &&
                        std.ascii.eqlIgnoreCase(sp_toks.items[2], "hue"))) return false;
                } else {
                    return false;
                }
                start_idx = 1;
            }

            let item_idx: usize = start_idx;
            while (item_idx < parts.items.len) : (item_idx += 1) {
                const item_s = parts.items[item_idx];
                let toks = splitCssTokens(alloc, trimCss(item_s));
                defer toks.deinit(alloc);
                if (toks.items.len == 1) {
                    if (!isValidColorStr(alloc, toks.items[0])) return false;
                } else if (toks.items.len == 2) {
                    let pct_tok: []const u8 = "";
                    const t0 = toks.items[0];
                    const t1 = toks.items[1];
                    const t0_pct = isNumberWithExactUnit(t0, "%") || isValidCalcColorArg(t0);
                    const t1_pct = isNumberWithExactUnit(t1, "%") || isValidCalcColorArg(t1);
                    if (t0_pct && isValidColorStr(alloc, t1)) {
                        pct_tok = t0;
                    } else if (isValidColorStr(alloc, t0) && t1_pct) {
                        pct_tok = t1;
                    } else {
                        return false;
                    }
                    if (isNumberWithExactUnit(pct_tok, "%")) {
                        const pv = std.fmt.parseFloat(f64, pct_tok[0 .. pct_tok.len - 1]) catch return false;
                        if (std.math.isNan(pv) || std.math.isInf(pv) || pv < 0.0 || pv > 100.0) return false;
                    }
                } else {
                    return false;
                }
            }
            return true;
        }

        const is_rgb = std.ascii.eqlIgnoreCase(fn_raw, "rgb") || std.ascii.eqlIgnoreCase(fn_raw, "rgba");
        const is_hsl = std.ascii.eqlIgnoreCase(fn_raw, "hsl") || std.ascii.eqlIgnoreCase(fn_raw, "hsla");
        if (is_rgb || is_hsl) {
            const starts_from = inner.len >= 5 && std.ascii.eqlIgnoreCase(inner[0..4], "from") && isCssWs(inner[4]);
            if (!starts_from && hasTopLevelComma(inner)) {
                let parts = splitTopLevelComma(alloc, inner);
                defer parts.deinit(alloc);
                if (parts.items.len != 3 && parts.items.len != 4) return false;
                if (is_rgb) {
                    const p0 = parts.items[0];
                    const p1 = parts.items[1];
                    const p2 = parts.items[2];
                    const has_pct0 = std.mem.indexOfScalar(u8, p0, '%') != null;
                    const has_pct1 = std.mem.indexOfScalar(u8, p1, '%') != null;
                    const has_pct2 = std.mem.indexOfScalar(u8, p2, '%') != null;
                    if ((has_pct0 != has_pct1) || (has_pct1 != has_pct2)) return false;
                    const all_num = (isPureNumber(p0) || (isValidCalcColorArg(p0) && !has_pct0)) &&
                        (isPureNumber(p1) || (isValidCalcColorArg(p1) && !has_pct1)) &&
                        (isPureNumber(p2) || (isValidCalcColorArg(p2) && !has_pct2));
                    const all_pct = (isNumberWithExactUnit(p0, "%") || (isValidCalcColorArg(p0) && has_pct0)) &&
                        (isNumberWithExactUnit(p1, "%") || (isValidCalcColorArg(p1) && has_pct1)) &&
                        (isNumberWithExactUnit(p2, "%") || (isValidCalcColorArg(p2) && has_pct2));
                    if (!all_num && !all_pct && !(isValidCalcColorArg(p0) || isValidCalcColorArg(p1) || isValidCalcColorArg(p2))) return false;
                } else {
                    const p0 = parts.items[0];
                    const p1 = parts.items[1];
                    const p2 = parts.items[2];
                    if (!(isPureNumber(p0) || isNumberWithAngleUnit(p0) || isValidCalcColorArg(p0))) return false;
                    if (!(isNumberWithExactUnit(p1, "%") || isValidCalcColorArg(p1))) return false;
                    if (!(isNumberWithExactUnit(p2, "%") || isValidCalcColorArg(p2))) return false;
                }
                if (parts.items.len == 4) {
                    const p3 = parts.items[3];
                    if (!(isPureNumber(p3) || isNumberWithExactUnit(p3, "%") || isValidCalcColorArg(p3))) return false;
                }
                return true;
            }

            let slash_parts = splitTopLevelSlash(alloc, inner);
            defer slash_parts.deinit(alloc);
            if (slash_parts.items.len > 2) return false;
            let main_toks = splitCssTokens(alloc, slash_parts.items[0]);
            defer main_toks.deinit(alloc);
            if (main_toks.items.len == 0) return false;
            const is_from = std.ascii.eqlIgnoreCase(main_toks.items[0], "from");
            if (is_from) {
                if (main_toks.items.len != 5 || !isValidColorStr(alloc, main_toks.items[1])) return false;
                if (is_rgb) {
                    let ti: usize = 2;
                    while (ti < 5) : (ti += 1) {
                        const t = main_toks.items[ti];
                        const ok = std.ascii.eqlIgnoreCase(t, "none") ||
                            isRelChannelKw(t, "r", "g", "b") ||
                            isValidRelCalcColorArg(alloc, t) ||
                            isPureNumber(t) ||
                            isNumberWithExactUnit(t, "%");
                        if (!ok) return false;
                    }
                } else {
                    const t2 = main_toks.items[2];
                    const ok_h = std.ascii.eqlIgnoreCase(t2, "none") ||
                        isRelChannelKw(t2, "h", "s", "l") ||
                        isValidRelCalcColorArg(alloc, t2) ||
                        isPureNumber(t2) ||
                        isNumberWithAngleUnit(t2);
                    if (!ok_h) return false;
                    let ti: usize = 3;
                    while (ti < 5) : (ti += 1) {
                        const t = main_toks.items[ti];
                        const ok = std.ascii.eqlIgnoreCase(t, "none") ||
                            isRelChannelKw(t, "h", "s", "l") ||
                            isValidRelCalcColorArg(alloc, t) ||
                            isPureNumber(t) ||
                            isNumberWithExactUnit(t, "%");
                        if (!ok) return false;
                    }
                }
            } else if (main_toks.items.len != 3) {
                return false;
            } else {
                // Space-separated rgb/hsl without from
                if (is_rgb) {
                    let ti: usize = 0;
                    while (ti < 3) : (ti += 1) {
                        const t = main_toks.items[ti];
                        if (!(std.ascii.eqlIgnoreCase(t, "none") || isPureNumber(t) || isNumberWithExactUnit(t, "%") || isValidCalcColorArg(t))) return false;
                    }
                } else {
                    const t0 = main_toks.items[0];
                    if (!(std.ascii.eqlIgnoreCase(t0, "none") || isPureNumber(t0) || isNumberWithAngleUnit(t0) || isValidCalcColorArg(t0))) return false;
                    let ti: usize = 1;
                    while (ti < 3) : (ti += 1) {
                        const t = main_toks.items[ti];
                        if (!(std.ascii.eqlIgnoreCase(t, "none") || isPureNumber(t) || isNumberWithExactUnit(t, "%") || isValidCalcColorArg(t))) return false;
                    }
                }
            }
            if (slash_parts.items.len == 2) {
                let a_toks = splitCssTokens(alloc, slash_parts.items[1]);
                defer a_toks.deinit(alloc);
                if (a_toks.items.len != 1) return false;
                const at = a_toks.items[0];
                const ok_calc = if (is_from) isValidRelCalcColorArg(alloc, at) else isValidCalcColorArg(at);
                const ok_rel_kw = is_from && (if (is_rgb) isRelChannelKw(at, "r", "g", "b") else isRelChannelKw(at, "h", "s", "l"));
                const ok_a = std.ascii.eqlIgnoreCase(at, "none") ||
                    ok_rel_kw ||
                    isPureNumber(at) ||
                    isNumberWithExactUnit(at, "%") ||
                    ok_calc;
                if (!ok_a) return false;
            }
            return true;
        }

        if (std.ascii.eqlIgnoreCase(fn_raw, "hwb")) {
            if (hasTopLevelComma(inner)) return false;
            let slash_parts = splitTopLevelSlash(alloc, inner);
            defer slash_parts.deinit(alloc);
            if (slash_parts.items.len > 2) return false;
            let main_toks = splitCssTokens(alloc, slash_parts.items[0]);
            defer main_toks.deinit(alloc);
            if (main_toks.items.len == 0) return false;
            const is_from = std.ascii.eqlIgnoreCase(main_toks.items[0], "from");
            if (is_from) {
                if (main_toks.items.len != 5 || !isValidColorStr(alloc, main_toks.items[1])) return false;
            } else if (main_toks.items.len != 3) {
                return false;
            }
            const off: usize = if (is_from) 2 else 0;
            let ti: usize = 0;
            while (ti < 3) : (ti += 1) {
                const t = main_toks.items[off + ti];
                const ok_ch = std.ascii.eqlIgnoreCase(t, "none") ||
                    (is_from && isRelChannelKw(t, "h", "w", "b")) ||
                    (if (isMathFuncCall(t)) (if (is_from) isValidRelCalcColorArg(alloc, t) else isValidCalcColorArg(t)) else false) ||
                    isPureNumber(t) ||
                    (if (ti == 0) isNumberWithAngleUnit(t) else isNumberWithExactUnit(t, "%"));
                if (!ok_ch) return false;
            }
            if (slash_parts.items.len == 2) {
                let a_toks = splitCssTokens(alloc, slash_parts.items[1]);
                defer a_toks.deinit(alloc);
                if (a_toks.items.len != 1) return false;
                const at = a_toks.items[0];
                const ok_a = std.ascii.eqlIgnoreCase(at, "none") ||
                    (is_from && isRelChannelKw(at, "h", "w", "b")) ||
                    (if (isMathFuncCall(at)) (if (is_from) isValidRelCalcColorArg(alloc, at) else isValidCalcColorArg(at)) else false) ||
                    isPureNumber(at) ||
                    isNumberWithExactUnit(at, "%");
                if (!ok_a) return false;
            }
            return true;
        }

        const is_lab = std.ascii.eqlIgnoreCase(fn_raw, "lab") || std.ascii.eqlIgnoreCase(fn_raw, "oklab");
        const is_lch = std.ascii.eqlIgnoreCase(fn_raw, "lch") || std.ascii.eqlIgnoreCase(fn_raw, "oklch");
        if (is_lab || is_lch) {
            if (hasTopLevelComma(inner)) return false;
            let slash_parts = splitTopLevelSlash(alloc, inner);
            defer slash_parts.deinit(alloc);
            if (slash_parts.items.len > 2) return false;
            let main_toks = splitCssTokens(alloc, slash_parts.items[0]);
            defer main_toks.deinit(alloc);
            if (main_toks.items.len == 0) return false;
            const is_from = std.ascii.eqlIgnoreCase(main_toks.items[0], "from");
            if (is_from) {
                if (main_toks.items.len != 5 || !isValidColorStr(alloc, main_toks.items[1])) return false;
            } else if (main_toks.items.len != 3) {
                return false;
            }
            const off: usize = if (is_from) 2 else 0;
            let ti: usize = 0;
            while (ti < 3) : (ti += 1) {
                const t = main_toks.items[off + ti];
                const allow_pct = if (ti == 2) !is_lch else true;
                const allow_ang = if (ti == 2) is_lch else false;
                const ok_rel_kw = is_from && (if (is_lch) isRelChannelKw(t, "l", "c", "h") else isRelChannelKw(t, "l", "a", "b"));
                const ok = std.ascii.eqlIgnoreCase(t, "none") ||
                    ok_rel_kw ||
                    (if (isMathFuncCall(t)) (if (is_from) isValidRelCalcColorArg(alloc, t) else true) else false) ||
                    isPureNumber(t) ||
                    (allow_pct && isNumberWithExactUnit(t, "%")) ||
                    (allow_ang && isNumberWithAngleUnit(t));
                if (!ok) return false;
            }
            if (slash_parts.items.len == 2) {
                let a_toks = splitCssTokens(alloc, slash_parts.items[1]);
                defer a_toks.deinit(alloc);
                if (a_toks.items.len != 1) return false;
                const at = a_toks.items[0];
                const ok_rel_kw = is_from && (if (is_lch) isRelChannelKw(at, "l", "c", "h") else isRelChannelKw(at, "l", "a", "b"));
                const ok_a = std.ascii.eqlIgnoreCase(at, "none") ||
                    ok_rel_kw ||
                    (if (isMathFuncCall(at)) (if (is_from) isValidRelCalcColorArg(alloc, at) else true) else false) ||
                    isPureNumber(at) ||
                    isNumberWithExactUnit(at, "%");
                if (!ok_a) return false;
            }
            return true;
        }

        if (std.ascii.eqlIgnoreCase(fn_raw, "color")) {
            if (hasTopLevelComma(inner)) return false;
            let slash_parts = splitTopLevelSlash(alloc, inner);
            defer slash_parts.deinit(alloc);
            if (slash_parts.items.len > 2) return false;
            let main_toks = splitCssTokens(alloc, slash_parts.items[0]);
            defer main_toks.deinit(alloc);
            if (main_toks.items.len == 0) return false;
            const is_from = std.ascii.eqlIgnoreCase(main_toks.items[0], "from");
            const sp_idx: usize = if (is_from) 2 else 0;
            if (is_from) {
                if (main_toks.items.len != 6 || !isValidColorStr(alloc, main_toks.items[1])) return false;
            } else if (main_toks.items.len != 4) {
                return false;
            }
            if (!isColorFunctionSpace(main_toks.items[sp_idx])) return false;
            const is_xyz = main_toks.items[sp_idx].len >= 3 && std.ascii.eqlIgnoreCase(main_toks.items[sp_idx][0..3], "xyz");
            let ti: usize = 1;
            while (ti <= 3) : (ti += 1) {
                const t = main_toks.items[sp_idx + ti];
                const ok_rel_id = is_from && (if (is_xyz) isRelChannelKw(t, "x", "y", "z") else isRelChannelKw(t, "r", "g", "b"));
                const ok_calc = if (isMathFuncCall(t)) (if (is_from) isValidRelCalcColorArg(alloc, t) else isValidCalcColorArg(t)) else false;
                const ok_num = isPureNumber(t) || isNumberWithExactUnit(t, "%");
                if (!(std.ascii.eqlIgnoreCase(t, "none") || ok_rel_id || ok_calc || ok_num)) return false;
            }
            if (slash_parts.items.len == 2) {
                let a_toks = splitCssTokens(alloc, slash_parts.items[1]);
                defer a_toks.deinit(alloc);
                if (a_toks.items.len != 1) return false;
                const at = a_toks.items[0];
                const ok_rel_id = is_from && (if (is_xyz) isRelChannelKw(at, "x", "y", "z") else isRelChannelKw(at, "r", "g", "b"));
                const ok_a = std.ascii.eqlIgnoreCase(at, "none") ||
                    ok_rel_id ||
                    (if (isMathFuncCall(at)) (if (is_from) isValidRelCalcColorArg(alloc, at) else isValidCalcColorArg(at)) else false) ||
                    isPureNumber(at) ||
                    isNumberWithExactUnit(at, "%");
                if (!ok_a) return false;
            }
            return true;
        }

        if (std.ascii.eqlIgnoreCase(fn_raw, "alpha")) {
            if (hasTopLevelComma(inner)) return false;
            let slash_parts = splitTopLevelSlash(alloc, inner);
            defer slash_parts.deinit(alloc);
            if (slash_parts.items.len != 2) return false;
            let main_toks = splitCssTokens(alloc, slash_parts.items[0]);
            defer main_toks.deinit(alloc);
            if (main_toks.items.len != 2) return false;
            if (!std.ascii.eqlIgnoreCase(main_toks.items[0], "from")) return false;
            if (!isValidColorStr(alloc, main_toks.items[1])) return false;
            if (slash_parts.items.len == 2) {
                let a_toks = splitCssTokens(alloc, slash_parts.items[1]);
                defer a_toks.deinit(alloc);
                if (a_toks.items.len != 1) return false;
                const at = a_toks.items[0];
                const ok_a = std.ascii.eqlIgnoreCase(at, "none") ||
                    std.ascii.eqlIgnoreCase(at, "alpha") ||
                    isSiblingFuncCall(at) ||
                    isValidRelAlphaCalcColorArg(alloc, at) ||
                    isPureNumber(at) ||
                    isNumberWithExactUnit(at, "%");
                if (!ok_a) return false;
            }
            return true;
        }

        return false;
    }

    return isNamedOrSystemColor(clean);
}

// =========================================================================
// 4. @supports Condition Evaluator & CSS.supports
// =========================================================================

enum SupportsEvalResult {
    invalid_val,
    false_val,
    true_val,
    unknown_val,
}

fn declSupportedNative(ctx: *JSContext, global_obj: JSValue, alloc: std.mem.Allocator, name: []const u8, value: []const u8): bool {
    if (name.len == 0) return false;
    if (std.mem.startsWith(u8, name, "--")) {
        return name.len > 2 && trimCss(value).len > 0;
    }
    if (trimCss(name).len != name.len) return false;

    const kebab = if (isStandardCssPropertyLower(name))
        (toLowerAlloc(alloc, name) orelse return false)
    else
        (cssPropCamelToKebab(alloc, name) orelse return false);
    defer alloc.free(kebab);

    if (!isCssPropertySupportedStr(alloc, kebab)) return false;

    if (js_ok := callGlobalBool2(ctx, global_obj, "__capsurf_isValidCssValue", kebab, value)) {
        return js_ok;
    }
    let empty_ns: [0][]const u8 = [];
    return cssEvalSupportsDecl(kebab, value, empty_ns[0..0]);
}

fn selectorSupportedNative(ctx: *JSContext, global_obj: JSValue, selector: []const u8): bool {
    if (containsIgnoreCase(selector, "::slotted(") &&
        (containsIgnoreCase(selector, ":is(") || containsIgnoreCase(selector, ":where("))) {
        return false;
    }
    if (containsIgnoreCase(selector, "::part(") &&
        (containsIgnoreCase(selector, ":is(") || containsIgnoreCase(selector, ":where(")) &&
        (containsIgnoreCase(selector, ":empty") || containsIgnoreCase(selector, ":first-child") ||
        containsIgnoreCase(selector, ":first-of-type") || containsIgnoreCase(selector, ":last-child") ||
        containsIgnoreCase(selector, ":last-of-type") || containsIgnoreCase(selector, ":nth-") ||
        containsIgnoreCase(selector, ":only-") || containsIgnoreCase(selector, ":host") ||
        containsIgnoreCase(selector, ":has") || containsIgnoreCase(selector, ":scope") ||
        containsIgnoreCase(selector, ":left") || containsIgnoreCase(selector, ":right") ||
        containsIgnoreCase(selector, ":first"))) {
        return false;
    }
    // Reject top-level commas outside () and []
    let p_depth: usize = 0;
    let b_depth: usize = 0;
    let q: u8 = 0;
    let i: usize = 0;
    while (i < selector.len) {
        const ch = selector[i];
        if (q != 0) {
            if (ch == '\\' && i + 1 < selector.len) {
                i += 2;
                continue;
            }
            if (ch == q) q = 0;
            i += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') q = ch;
        else if (ch == '(') p_depth += 1;
        else if (ch == ')' && p_depth > 0) p_depth -= 1;
        else if (ch == '[') b_depth += 1;
        else if (ch == ']' && b_depth > 0) b_depth -= 1;
        else if (ch == ',' && p_depth == 0 && b_depth == 0) return false;
        i += 1;
    }
    if (ok := callGlobalCanonicalizeSelector(ctx, global_obj, selector)) {
        return ok;
    }
    return trimCss(selector).len > 0;
}

fn matchParen(text: []const u8, open_idx: usize): usize? {
    let depth: usize = 0;
    let quote: u8 = 0;
    let idx = open_idx;
    while (idx < text.len) {
        const ch = text[idx];
        if (quote != 0) {
            if (ch == '\\' && idx + 1 < text.len) {
                idx += 2;
                continue;
            }
            if (ch == quote) quote = 0;
            idx += 1;
            continue;
        }
        if (ch == '"' || ch == '\'') quote = ch;
        else if (ch == '(') depth += 1;
        else if (ch == ')') {
            if (depth == 0) return null;
            depth -= 1;
            if (depth == 0) return idx + 1;
        }
        idx += 1;
    }
    return null;
}

fn isValidSupportsPropIdent(name: []const u8): bool {
    if (name.len == 0) return false;
    let i: usize = 0;
    if (name[0] == '-') {
        i += 1;
        if (i < name.len && name[i] == '-') i += 1;
    }
    if (i >= name.len) return false;
    if (!(isAlpha(name[i]) || name[i] == '_')) return false;
    i += 1;
    while (i < name.len) : (i += 1) {
        if (!isIdentChar(name[i])) return false;
    }
    return true;
}

fn parseSupportsInParens(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    condition: []const u8,
    cursor: *usize,
): SupportsEvalResult {
    while (cursor.* < condition.len && isCssWs(condition[cursor.*])) cursor.* += 1;
    if (cursor.* >= condition.len) return .invalid_val;

    // Check function syntax: ident(...)
    if (isAlpha(condition[cursor.*])) {
        let fn_end = cursor.* + 1;
        while (fn_end < condition.len && (isAlpha(condition[fn_end]) || isDigit(condition[fn_end]) || condition[fn_end] == '-')) {
            fn_end += 1;
        }
        if (fn_end < condition.len && condition[fn_end] == '(') {
            const end_idx = matchParen(condition, fn_end) orelse return .invalid_val;
            const inner = condition[fn_end + 1 .. end_idx - 1];
            const fn_name = condition[cursor.*..fn_end];
            cursor.* = end_idx;
            if (std.ascii.eqlIgnoreCase(fn_name, "selector")) {
                return if (selectorSupportedNative(ctx, global_obj, inner)) .true_val else .false_val;
            }
            if (std.ascii.eqlIgnoreCase(fn_name, "named-feature")) {
                const feat = trimCss(inner);
                if (std.ascii.eqlIgnoreCase(feat, "single-axis-scroll-container")) return .true_val;
                return .false_val;
            }
            return .unknown_val;
        }
    }

    if (condition[cursor.*] != '(') return .invalid_val;
    const end_idx = matchParen(condition, cursor.*) orelse return .invalid_val;
    const inner = condition[cursor.* + 1 .. end_idx - 1];
    cursor.* = end_idx;

    const nested = evalSupportsConditionNative(ctx, global_obj, alloc, inner);
    if (nested != .invalid_val) return nested;

    if (colon := std.mem.indexOfScalar(u8, inner, ':')) {
        if (colon > 0) {
            const name = trimCss(inner[0..colon]);
            if (isValidSupportsPropIdent(name)) {
                const val = trimCss(inner[colon + 1 ..]);
                return if (declSupportedNative(ctx, global_obj, alloc, name, val)) .true_val else .false_val;
            }
        }
    }
    return .unknown_val;
}

fn evalSupportsConditionNative(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    condition: []const u8,
): SupportsEvalResult {
    let cursor: usize = 0;
    while (cursor < condition.len && isCssWs(condition[cursor])) cursor += 1;

    // Check leading "not"
    if (cursor + 3 <= condition.len && std.ascii.eqlIgnoreCase(condition[cursor .. cursor + 3], "not") &&
        (cursor + 3 == condition.len || !isIdentChar(condition[cursor + 3]))) {
        cursor += 3;
        const cond_val = parseSupportsInParens(ctx, global_obj, alloc, condition, &cursor);
        if (cond_val == .invalid_val) return .invalid_val;
        while (cursor < condition.len && isCssWs(condition[cursor])) cursor += 1;
        if (cursor < condition.len) return .invalid_val;
        if (cond_val == .unknown_val) return .unknown_val;
        return if (cond_val == .true_val) .false_val else .true_val;
    }

    let result = parseSupportsInParens(ctx, global_obj, alloc, condition, &cursor);
    if (result == .invalid_val) return .invalid_val;
    while (cursor < condition.len && isCssWs(condition[cursor])) cursor += 1;

    // combinator: 0 = none, 1 = and, 2 = or
    let combinator: u8 = 0;
    while (cursor < condition.len) {
        let kw: u8 = 0;
        let kw_len: usize = 0;
        if (cursor + 3 <= condition.len && std.ascii.eqlIgnoreCase(condition[cursor .. cursor + 3], "and") &&
            (cursor + 3 == condition.len || !isIdentChar(condition[cursor + 3]))) {
            kw = 1;
            kw_len = 3;
        } else if (cursor + 2 <= condition.len && std.ascii.eqlIgnoreCase(condition[cursor .. cursor + 2], "or") &&
            (cursor + 2 == condition.len || !isIdentChar(condition[cursor + 2]))) {
            kw = 2;
            kw_len = 2;
        } else {
            return .invalid_val;
        }
        if (combinator != 0 && combinator != kw) return .invalid_val;
        combinator = kw;
        cursor += kw_len;

        const cond_val = parseSupportsInParens(ctx, global_obj, alloc, condition, &cursor);
        if (cond_val == .invalid_val) return .invalid_val;
        if (kw == 1) {
            if (result == .false_val || cond_val == .false_val) result = .false_val
            else if (result == .unknown_val || cond_val == .unknown_val) result = .unknown_val;
        } else {
            if (result == .true_val || cond_val == .true_val) result = .true_val
            else if (result == .unknown_val || cond_val == .unknown_val) result = .unknown_val;
        }
        while (cursor < condition.len && isCssWs(condition[cursor])) cursor += 1;
    }
    return result;
}

// =========================================================================
// 5. splitCssDeclarations
// =========================================================================

fn splitCssDeclarationsNative(alloc: std.mem.Allocator, block: []const u8): std.ArrayListUnmanaged([]const u8) {
    let parts: std.ArrayListUnmanaged([]const u8) = .empty;
    let depth: usize = 0;
    let brace_depth: usize = 0;
    let in_at_block = false;
    let in_quote: u8 = 0;
    let start: usize = 0;
    let i: usize = 0;
    while (i < block.len) : (i += 1) {
        const c = block[i];
        if (in_quote != 0) {
            if (c == in_quote && (i == 0 || block[i - 1] != '\\')) {
                in_quote = 0;
            }
        } else if (c == '"' || c == '\'') {
            in_quote = c;
        } else if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth > 0) depth -= 1;
        } else if (c == '{' && depth == 0) {
            if (brace_depth == 0) {
                const seg = std.mem.trimStart(u8, block[start..i], " \t\n\r\x0c\x0b");
                if (seg.len > 0 && seg[0] == '@') in_at_block = true;
            }
            brace_depth += 1;
        } else if (c == '}' && depth == 0 && brace_depth > 0) {
            brace_depth -= 1;
            if (in_at_block && brace_depth == 0) {
                in_at_block = false;
                start = i + 1;
            }
        } else if (c == ';' && depth == 0 && brace_depth == 0) {
            parts.append(alloc, block[start..i]) catch {};
            start = i + 1;
        }
    }
    if (start < block.len) {
        parts.append(alloc, block[start..]) catch {};
    }
    return parts;
}

// =========================================================================
// 6. @property Syntax Validation (isValidRegisteredPropertyValue)
// =========================================================================

const PROP_DATA_TYPES: [15][]const u8 = [
    "<length>", "<number>", "<percentage>", "<length-percentage>", "<color>",
    "<image>", "<url>", "<integer>", "<angle>", "<time>", "<resolution>",
    "<transform-function>", "<transform-list>", "<custom-ident>", "<string>",
];

fn isPropDataType(s: []const u8): bool {
    for (dt of PROP_DATA_TYPES) {
        if (std.mem.eql(u8, s, dt)) return true;
    }
    return false;
}

fn isCssWideKeyword(s: []const u8): bool {
    return std.ascii.eqlIgnoreCase(s, "initial") ||
        std.ascii.eqlIgnoreCase(s, "inherit") ||
        std.ascii.eqlIgnoreCase(s, "unset") ||
        std.ascii.eqlIgnoreCase(s, "revert") ||
        std.ascii.eqlIgnoreCase(s, "revert-layer");
}

struct SyntaxComponent {
    is_type: bool,
    name: []const u8,
    mult: u8,
}

fn unescapeCssIdentAlloc(alloc: std.mem.Allocator, s: []const u8): ([]u8)? {
    if (std.mem.indexOfScalar(u8, s, '\\') == null) {
        return alloc.dupe(u8, s) catch null;
    }
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '\\' && i + 1 < s.len) {
            i += 1;
            if (isHexDigit(s[i])) {
                let cp: u32 = 0;
                let count: usize = 0;
                while (i < s.len && count < 6 && isHexDigit(s[i])) : (i += 1) {
                    const d: u32 = if (s[i] >= '0' && s[i] <= '9') (s[i] - '0')
                        else if (s[i] >= 'a' && s[i] <= 'f') (s[i] - 'a' + 10)
                        else (s[i] - 'A' + 10);
                    cp = cp * 16 + d;
                    count += 1;
                }
                if (i < s.len && isCssWs(s[i])) i += 1;
                if (cp > 0 && cp <= 0x10FFFF) {
                    let utf8_buf: [4]u8 = undefined;
                    const n = std.unicode.utf8Encode(@intCast(cp), &utf8_buf) catch 0;
                    if (n > 0) {
                        out.appendSlice(alloc, utf8_buf[0..n]) catch {
                            out.deinit(alloc);
                            return null;
                        };
                    } else {
                        out.appendSlice(alloc, "\xEF\xBF\xBD") catch {
                            out.deinit(alloc);
                            return null;
                        };
                    }
                } else {
                    out.appendSlice(alloc, "\xEF\xBF\xBD") catch {
                        out.deinit(alloc);
                        return null;
                    };
                }
            } else {
                out.append(alloc, s[i]) catch {
                    out.deinit(alloc);
                    return null;
                };
                i += 1;
            }
        } else {
            out.append(alloc, s[i]) catch {
                out.deinit(alloc);
                return null;
            };
            i += 1;
        }
    }
    return out.toOwnedSlice(alloc) catch null;
}

fn isValidCssIdentEscaped(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    if (std.mem.startsWith(u8, s, "--")) {
        i = 2;
    } else {
        if (s[i] == '-') i += 1;
        if (i >= s.len) return false;
        if (s[i] == '\\') {
            if (i + 1 >= s.len || s[i + 1] == '\r' || s[i + 1] == '\n' || s[i + 1] == '\x0c') return false;
            i += 2;
        } else if (isAlpha(s[i]) || s[i] == '_' || s[i] >= 0x80) {
            i += 1;
        } else {
            return false;
        }
    }
    while (i < s.len) {
        if (s[i] == '\\') {
            if (i + 1 >= s.len || s[i + 1] == '\r' || s[i + 1] == '\n' || s[i + 1] == '\x0c') return false;
            i += 2;
        } else if (isIdentChar(s[i]) || s[i] >= 0x80) {
            i += 1;
        } else {
            return false;
        }
    }
    return true;
}

fn isComputationallyIndependentValue(val_str: []const u8): bool {
    if (containsFuncIgnoreCase(val_str, "var") || containsFuncIgnoreCase(val_str, "env") || containsFuncIgnoreCase(val_str, "random") || containsFuncIgnoreCase(val_str, "random-item")) return false;
    if (containsWordIgnoreCase(val_str, "currentcolor")) return false;
    // Check relative length units attached to numbers
    let i: usize = 0;
    while (i < val_str.len) : (i += 1) {
        if (isDigit(val_str[i])) {
            let j = i + 1;
            while (j < val_str.len && isDigit(val_str[j])) j += 1;
            if (j < val_str.len && val_str[j] == '.') {
                j += 1;
                while (j < val_str.len && isDigit(val_str[j])) j += 1;
            }
            if (j < val_str.len && (val_str[j] == 'e' || val_str[j] == 'E')) {
                let k = j + 1;
                if (k < val_str.len && (val_str[k] == '+' || val_str[k] == '-')) k += 1;
                if (k < val_str.len && isDigit(val_str[k])) {
                    while (k < val_str.len && isDigit(val_str[k])) k += 1;
                    j = k;
                }
            }
            let uend = j;
            while (uend < val_str.len && isAlpha(val_str[uend])) uend += 1;
            if (uend > j) {
                const u = val_str[j..uend];
                if (std.ascii.eqlIgnoreCase(u, "em") || std.ascii.eqlIgnoreCase(u, "ex") ||
                    std.ascii.eqlIgnoreCase(u, "cap") || std.ascii.eqlIgnoreCase(u, "ch") ||
                    std.ascii.eqlIgnoreCase(u, "ic") || std.ascii.eqlIgnoreCase(u, "rem") ||
                    std.ascii.eqlIgnoreCase(u, "lh") || std.ascii.eqlIgnoreCase(u, "rlh") ||
                    std.ascii.eqlIgnoreCase(u, "cqw") || std.ascii.eqlIgnoreCase(u, "cqh") ||
                    std.ascii.eqlIgnoreCase(u, "cqi") || std.ascii.eqlIgnoreCase(u, "cqb") ||
                    std.ascii.eqlIgnoreCase(u, "cqmin") || std.ascii.eqlIgnoreCase(u, "cqmax")) {
                    return false;
                }
            }
            i = if (uend > i) uend - 1 else i;
        }
    }
    return true;
}

fn isValidDeclarationValue(val_str: []const u8): bool {
    let stack: [128]u8 = undefined;
    let sp: usize = 0;
    let i: usize = 0;
    while (i < val_str.len) : (i += 1) {
        const ch = val_str[i];
        if (ch == '/' && i + 1 < val_str.len && val_str[i + 1] == '*') {
            if (end_rel := std.mem.indexOf(u8, val_str[i + 2 ..], "*/")) {
                i = i + 2 + end_rel + 1;
                continue;
            }
            return true;
        }
        if (ch == '"' || ch == '\'') {
            const q = ch;
            i += 1;
            while (i < val_str.len) {
                const c = val_str[i];
                if (c == '\\') {
                    i += 1;
                    if (i + 1 < val_str.len && val_str[i] == '\r' && val_str[i + 1] == '\n') i += 1;
                } else if (c == '\n' || c == '\r' || c == '\x0c') {
                    return false;
                } else if (c == q) {
                    break;
                }
                i += 1;
            }
            continue;
        }
        if (ch == '(' || ch == '[' || ch == '{') {
            if (ch == '(' && i >= 3 && std.ascii.eqlIgnoreCase(val_str[i - 3 .. i], "url") &&
                (i == 3 || (!isIdentChar(val_str[i - 4]) && val_str[i - 4] < 0x80))) {
                let j = i + 1;
                while (j < val_str.len && isCssWs(val_str[j])) j += 1;
                if (j < val_str.len && val_str[j] != '"' && val_str[j] != '\'') {
                    let saw_ws_after = false;
                    let saw_non_ws = false;
                    while (j < val_str.len) {
                        const uc = val_str[j];
                        if (uc == ')') break;
                        if (uc == '"' || uc == '\'' || uc == '(' || uc <= 0x08 || uc == 0x0b ||
                            (uc >= 0x0e && uc <= 0x1f) || uc == 0x7f) {
                            return false;
                        }
                        if (isCssWs(uc)) {
                            if (saw_non_ws) saw_ws_after = true;
                        } else {
                            if (saw_ws_after) return false;
                            saw_non_ws = true;
                            if (uc == '\\') {
                                if (j + 1 >= val_str.len || val_str[j + 1] == '\n' ||
                                    val_str[j + 1] == '\r' || val_str[j + 1] == '\x0c') return false;
                                j += 1;
                            }
                        }
                        j += 1;
                    }
                    i = j;
                    continue;
                }
            }
            if (sp >= 128) return false;
            stack[sp] = if (ch == '(') ')' else if (ch == '[') ']' else '}';
            sp += 1;
        } else if (ch == ')' || ch == ']' || ch == '}') {
            if (sp == 0 || stack[sp - 1] != ch) return false;
            sp -= 1;
        } else if ((ch == ';' || ch == '!') && sp == 0) {
            return false;
        }
    }
    return true;
}

fn matchSingleSyntaxComponent(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    comp: SyntaxComponent,
    tok: []const u8,
): bool {
    const t = trimCss(tok);
    if (t.len == 0) return false;
    if (!comp.is_type) {
        const unesc = unescapeCssIdentAlloc(alloc, t) orelse return false;
        defer alloc.free(unesc);
        return std.mem.eql(u8, unesc, comp.name);
    }
    const ty = comp.name;
    if (std.mem.eql(u8, ty, "<length>")) {
        return isNumberWithLengthUnit(t) || std.mem.eql(u8, t, "0") ||
            (isMathFuncCall(t) && std.mem.indexOfScalar(u8, t, '%') == null && isValidCalcSyntax(t));
    }
    if (std.mem.eql(u8, ty, "<percentage>")) {
        return isNumberWithExactUnit(t, "%") || (isMathFuncCall(t) && isValidCalcSyntax(t));
    }
    if (std.mem.eql(u8, ty, "<length-percentage>")) {
        return isNumberWithLengthUnit(t) || isNumberWithExactUnit(t, "%") ||
            std.mem.eql(u8, t, "0") || (isMathFuncCall(t) && isValidCalcSyntax(t));
    }
    if (std.mem.eql(u8, ty, "<number>")) {
        return isPureNumber(t) || (isMathFuncCall(t) && isValidCalcSyntax(t));
    }
    if (std.mem.eql(u8, ty, "<integer>")) {
        return isPureInt(t) || (isMathFuncCall(t) && isValidCalcSyntax(t));
    }
    if (std.mem.eql(u8, ty, "<color>")) {
        return isValidColorStr(alloc, t);
    }
    if (std.mem.eql(u8, ty, "<angle>")) {
        return isNumberWithAngleUnit(t) || (isMathFuncCall(t) && isValidCalcSyntax(t));
    }
    if (std.mem.eql(u8, ty, "<time>")) {
        return isNumberWithTimeUnit(t) || (isMathFuncCall(t) && isValidCalcSyntax(t));
    }
    if (std.mem.eql(u8, ty, "<resolution>")) {
        return isNumberWithResUnit(t) || (isMathFuncCall(t) && isValidCalcSyntax(t));
    }
    if (std.mem.eql(u8, ty, "<custom-ident>")) {
        return isValidCssIdentEscaped(t) && !isCssWideKeyword(t) && !std.ascii.eqlIgnoreCase(t, "default");
    }
    if (std.mem.eql(u8, ty, "<url>")) {
        return t.len >= 4 && std.ascii.eqlIgnoreCase(t[0..4], "url(");
    }
    if (std.mem.eql(u8, ty, "<image>")) {
        return (t.len >= 4 && std.ascii.eqlIgnoreCase(t[0..4], "url(")) ||
            (t.len >= 11 && std.ascii.eqlIgnoreCase(t[0..11], "light-dark(")) ||
            (t.len >= 10 && std.ascii.eqlIgnoreCase(t[0..10], "image-set(")) ||
            (t.len >= 18 && std.ascii.eqlIgnoreCase(t[0..18], "-webkit-image-set(")) ||
            (t.len >= 11 && std.ascii.eqlIgnoreCase(t[0..11], "cross-fade(")) ||
            (t.len >= 8 && std.ascii.eqlIgnoreCase(t[0..8], "element(")) ||
            (t.len >= 6 && std.ascii.eqlIgnoreCase(t[0..6], "paint(")) ||
            (t.len >= 16 && std.ascii.eqlIgnoreCase(t[0..16], "linear-gradient(")) ||
            (t.len >= 16 && std.ascii.eqlIgnoreCase(t[0..16], "radial-gradient(")) ||
            (t.len >= 15 && std.ascii.eqlIgnoreCase(t[0..15], "conic-gradient(")) ||
            (t.len >= 26 && std.ascii.eqlIgnoreCase(t[0..26], "repeating-linear-gradient(")) ||
            (t.len >= 26 && std.ascii.eqlIgnoreCase(t[0..26], "repeating-radial-gradient(")) ||
            (t.len >= 25 && std.ascii.eqlIgnoreCase(t[0..25], "repeating-conic-gradient("));
    }
    if (std.mem.eql(u8, ty, "<string>")) {
        if (t.len < 1 || (t[0] != '"' && t[0] != '\'')) return false;
        const q = t[0];
        let k: usize = 1;
        while (k < t.len) : (k += 1) {
            if (t[k] == '\\' && k + 1 < t.len) {
                k += 1;
                continue;
            }
            if (t[k] == '\n' || t[k] == '\r' || t[k] == '\x0c') return false;
            if (t[k] == q) return k == t.len - 1;
        }
        return true;
    }
    if (std.mem.eql(u8, ty, "<transform-function>") || std.mem.eql(u8, ty, "<transform-list>")) {
        if (ok := callGlobalBool2(ctx, global_obj, "__capsurf_isValidCssValue", "transform", t)) {
            return ok;
        }
        return true;
    }
    return false;
}

fn stripCommentsKeepStringsAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    let i: usize = 0;
    while (i < raw.len) {
        const ch = raw[i];
        if (ch == '"' || ch == '\'') {
            const q = ch;
            out.append(alloc, ch) catch {
                out.deinit(alloc);
                return null;
            };
            i += 1;
            while (i < raw.len) {
                const sc = raw[i];
                out.append(alloc, sc) catch {
                    out.deinit(alloc);
                    return null;
                };
                if (sc == '\\' && i + 1 < raw.len) {
                    i += 1;
                    out.append(alloc, raw[i]) catch {
                        out.deinit(alloc);
                        return null;
                    };
                    i += 1;
                    continue;
                }
                i += 1;
                if (sc == q) break;
            }
            continue;
        }
        if (ch == '/' && i + 1 < raw.len && raw[i + 1] == '*') {
            if (end_rel := std.mem.indexOf(u8, raw[i + 2 ..], "*/")) {
                out.append(alloc, ' ') catch {
                    out.deinit(alloc);
                    return null;
                };
                i = i + 2 + end_rel + 2;
                continue;
            }
        }
        out.append(alloc, ch) catch {
            out.deinit(alloc);
            return null;
        };
        i += 1;
    }
    return out.toOwnedSlice(alloc) catch null;
}

struct ParsedPropSyntax {
    universal: bool,
    comps: std.ArrayListUnmanaged(SyntaxComponent),
}

fn freeParsedPropSyntax(alloc: std.mem.Allocator, p: *ParsedPropSyntax) {
    for (c of p.comps.items) {
        if (!c.is_type) alloc.free(c.name);
    }
    p.comps.deinit(alloc);
}

fn parsePropertySyntaxAlloc(alloc: std.mem.Allocator, syntax_str: []const u8): ParsedPropSyntax? {
    const s = trimCss(syntax_str);
    if (s.len == 0) return null;
    if (std.mem.eql(u8, s, "*")) {
        return ParsedPropSyntax{ universal: true, comps: .empty };
    }
    let comps: std.ArrayListUnmanaged(SyntaxComponent) = .empty;
    let pi: usize = 0;
    while (pi <= s.len) {
        const bar = std.mem.indexOfScalarPos(u8, s, pi, '|') orelse s.len;
        let comp = trimCss(s[pi..bar]);
        if (comp.len == 0) {
            for (c of comps.items) if (!c.is_type) alloc.free(c.name);
            comps.deinit(alloc);
            return null;
        }
        let mult: u8 = 0;
        if (comp[comp.len - 1] == '+' || comp[comp.len - 1] == '#') {
            mult = comp[comp.len - 1];
            comp = comp[0 .. comp.len - 1];
        }
        if (comp.len == 0 || std.mem.eql(u8, comp, "*")) {
            for (c of comps.items) if (!c.is_type) alloc.free(c.name);
            comps.deinit(alloc);
            return null;
        }
        if (comp[0] == '<' && comp[comp.len - 1] == '>') {
            if (!isPropDataType(comp) || (std.mem.eql(u8, comp, "<transform-list>") && mult != 0)) {
                for (c of comps.items) if (!c.is_type) alloc.free(c.name);
                comps.deinit(alloc);
                return null;
            }
            comps.append(alloc, SyntaxComponent{ is_type: true, name: comp, mult: mult }) catch {
                for (c of comps.items) if (!c.is_type) alloc.free(c.name);
                comps.deinit(alloc);
                return null;
            };
        } else {
            if (!isValidCssIdentEscaped(comp)) {
                for (c of comps.items) if (!c.is_type) alloc.free(c.name);
                comps.deinit(alloc);
                return null;
            }
            const unesc = unescapeCssIdentAlloc(alloc, comp) orelse {
                for (c of comps.items) if (!c.is_type) alloc.free(c.name);
                comps.deinit(alloc);
                return null;
            };
            if (unesc.len == 0 || isCssWideKeyword(unesc) || std.ascii.eqlIgnoreCase(unesc, "default")) {
                alloc.free(unesc);
                for (c of comps.items) if (!c.is_type) alloc.free(c.name);
                comps.deinit(alloc);
                return null;
            }
            comps.append(alloc, SyntaxComponent{ is_type: false, name: unesc, mult: mult }) catch {
                alloc.free(unesc);
                for (c of comps.items) if (!c.is_type) alloc.free(c.name);
                comps.deinit(alloc);
                return null;
            };
        }
        if (bar == s.len) break;
        pi = bar + 1;
    }
    return ParsedPropSyntax{ universal: false, comps: comps };
}

fn isValidRegisteredPropertyValueNative(
    ctx: *JSContext,
    global_obj: JSValue,
    alloc: std.mem.Allocator,
    syntax_str: []const u8,
    val_str: []const u8,
    val_is_string: bool,
    require_independent: bool,
): bool {
    let parsed = parsePropertySyntaxAlloc(alloc, syntax_str) orelse return false;
    defer freeParsedPropSyntax(alloc, &parsed);
    const raw_trimmed = trimCss(val_str);
    if (parsed.universal) {
        if (val_is_string && val_str.len > 0 && !isCssWideKeyword(raw_trimmed)) {
            if (!isValidDeclarationValue(val_str)) return false;
            return !require_independent || isComputationallyIndependentValue(val_str);
        }
        return false;
    }

    const comps = parsed.comps;

    const stripped_buf = stripCommentsKeepStringsAlloc(alloc, raw_trimmed) orelse return false;
    defer alloc.free(stripped_buf);
    const raw = trimCss(stripped_buf);
    if (raw.len == 0) return false;
    if (isCssWideKeyword(raw)) return false;
    if (require_independent && !isComputationallyIndependentValue(raw)) return false;

    for (comp of comps.items) {
        if (comp.mult == 0) {
            if (comp.is_type && std.mem.eql(u8, comp.name, "<transform-list>")) {
                if (matchSingleSyntaxComponent(ctx, global_obj, alloc, comp, raw)) return true;
            } else {
                let toks = splitCssTokens(alloc, raw);
                defer toks.deinit(alloc);
                if (toks.items.len == 1 && matchSingleSyntaxComponent(ctx, global_obj, alloc, comp, toks.items[0])) return true;
            }
        } else if (comp.mult == '+') {
            let toks = splitCssTokens(alloc, raw);
            defer toks.deinit(alloc);
            if (toks.items.len >= 1) {
                let all_ok = true;
                for (tk of toks.items) {
                    if (!matchSingleSyntaxComponent(ctx, global_obj, alloc, comp, tk)) {
                        all_ok = false;
                        break;
                    }
                }
                if (all_ok) return true;
            }
        } else if (comp.mult == '#') {
            let items = splitTopLevelComma(alloc, raw);
            defer items.deinit(alloc);
            if (items.items.len >= 1) {
                let all_ok = true;
                for (it of items.items) {
                    let toks = splitCssTokens(alloc, trimCss(it));
                    defer toks.deinit(alloc);
                    if (toks.items.len != 1 || !matchSingleSyntaxComponent(ctx, global_obj, alloc, comp, toks.items[0])) {
                        all_ok = false;
                        break;
                    }
                }
                if (all_ok) return true;
            }
        }
    }
    return false;
}

// =========================================================================
// 7. CSS.escape
// =========================================================================

fn cssEscapeAlloc(alloc: std.mem.Allocator, raw: []const u8): ([]u8)? {
    let out: std.ArrayListUnmanaged(u8) = .empty;
    // Replace NUL with U+FFFD
    let normalized: std.ArrayListUnmanaged(u8) = .empty;
    defer normalized.deinit(alloc);
    for (b of raw) {
        if (b == 0) {
            normalized.appendSlice(alloc, "\xEF\xBF\xBD") catch return null;
        } else {
            normalized.append(alloc, b) catch return null;
        }
    }
    const s = normalized.items;
    if (std.mem.eql(u8, s, "-")) {
        return alloc.dupe(u8, "\\-") catch null;
    }

    let i: usize = 0;
    if (s.len >= 1 && isDigit(s[0])) {
        out.appendSlice(alloc, "\\3") catch {
            out.deinit(alloc);
            return null;
        };
        out.append(alloc, s[0]) catch {
            out.deinit(alloc);
            return null;
        };
        out.append(alloc, ' ') catch {
            out.deinit(alloc);
            return null;
        };
        i = 1;
    } else if (s.len >= 2 && s[0] == '-' && isDigit(s[1])) {
        out.appendSlice(alloc, "-\\3") catch {
            out.deinit(alloc);
            return null;
        };
        out.append(alloc, s[1]) catch {
            out.deinit(alloc);
            return null;
        };
        out.append(alloc, ' ') catch {
            out.deinit(alloc);
            return null;
        };
        i = 2;
    }

    while (i < s.len) : (i += 1) {
        const b = s[i];
        if ((b >= 0x01 && b <= 0x1f) || b == 0x7f) {
            let hex_buf: [8]u8 = undefined;
            const hex_s = std.fmt.bufPrint(&hex_buf, "\\{x} ", .{b}) catch {
                out.deinit(alloc);
                return null;
            };
            out.appendSlice(alloc, hex_s) catch {
                out.deinit(alloc);
                return null;
            };
        } else if (b >= 0x80 || isAlpha(b) || isDigit(b) || b == '_' || b == '-') {
            out.append(alloc, b) catch {
                out.deinit(alloc);
                return null;
            };
        } else if (b == '\\' || b == ' ') {
            out.append(alloc, b) catch {
                out.deinit(alloc);
                return null;
            };
        } else {
            out.append(alloc, '\\') catch {
                out.deinit(alloc);
                return null;
            };
            out.append(alloc, b) catch {
                out.deinit(alloc);
                return null;
            };
        }
    }
    return out.toOwnedSlice(alloc) catch null;
}

// =========================================================================
// 8. QuickJS-NG Bindings & Registration
// =========================================================================

@c fn qjs_isCssPropertySupported(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    if (arg0.tag != JS_TAG_STRING) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const s = jsValToAllocSlice(ctx, arg0, alloc) orelse return jsBool(false);
    defer alloc.free(s);
    return jsBool(isCssPropertySupportedStr(alloc, s));
}

@c fn qjs_isValidColor(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    if (arg0.tag == JS_TAG_NULL || arg0.tag == JS_TAG_UNDEFINED) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const s = jsValToAllocSlice(ctx, arg0, alloc) orelse return jsBool(false);
    defer alloc.free(s);
    return jsBool(isValidColorStr(alloc, s));
}

@c fn qjs_evalSupportsCondition(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const s = if (argc >= 1) (jsValToAllocSlice(ctx, unsafe { argv[0] }, alloc) orelse return jsNull()) else return jsNull();
    defer alloc.free(s);
    const res = evalSupportsConditionNative(ctx, this_val, alloc, s);
    return switch (res) {
        .invalid_val => jsNull(),
        .false_val => jsBool(false),
        .true_val => jsBool(true),
        .unknown_val => jsNewString(ctx, "unknown"),
    };
}

@c fn qjs_splitCssDeclarations(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const arr = JS_NewArray(ctx);
    if (argc < 1) return arr;
    const alloc = std.heap.c_allocator;
    const s = jsValToAllocSlice(ctx, unsafe { argv[0] }, alloc) orelse return arr;
    defer alloc.free(s);
    let parts = splitCssDeclarationsNative(alloc, s);
    defer parts.deinit(alloc);
    let idx: u32 = 0;
    for (p of parts.items) {
        * = JS_SetPropertyUint32(ctx, arr, idx, jsNewString(ctx, p));
        idx += 1;
    }
    return arr;
}

@c fn qjs_isValidRegisteredPropertyValue(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 2) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    if (arg0.tag != JS_TAG_STRING) return jsBool(false);
    const arg1 = unsafe { argv[1] };
    const val_is_str = arg1.tag == JS_TAG_STRING;
    const req_indep = if (argc >= 3) jsToBool(ctx, unsafe { argv[2] }) else false;
    const alloc = std.heap.c_allocator;
    const syntax_s = jsValToAllocSlice(ctx, arg0, alloc) orelse return jsBool(false);
    defer alloc.free(syntax_s);
    const val_s = if (arg1.tag == JS_TAG_NULL || arg1.tag == JS_TAG_UNDEFINED)
        (alloc.dupe(u8, "") catch return jsBool(false))
    else
        (jsValToAllocSlice(ctx, arg1, alloc) orelse return jsBool(false));
    defer alloc.free(val_s);
    return jsBool(isValidRegisteredPropertyValueNative(ctx, this_val, alloc, syntax_s, val_s, val_is_str, req_indep));
}

@c fn qjs_css_supports(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    if (argc < 1) return jsBool(false);
    const arg0 = unsafe { argv[0] };
    if (arg0.tag != JS_TAG_STRING) return jsBool(false);
    const alloc = std.heap.c_allocator;
    const s0 = jsValToAllocSlice(ctx, arg0, alloc) orelse return jsBool(false);
    defer alloc.free(s0);

    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);

    if (argc >= 2 && unsafe { argv[1].tag } == JS_TAG_STRING) {
        const s1 = jsValToAllocSlice(ctx, unsafe { argv[1] }, alloc) orelse return jsBool(false);
        defer alloc.free(s1);
        return jsBool(declSupportedNative(ctx, g, alloc, s0, s1));
    }

    const res = evalSupportsConditionNative(ctx, g, alloc, s0);
    if (res != .invalid_val) {
        return jsBool(res == .true_val);
    }
    if (colon := std.mem.indexOfScalar(u8, s0, ':')) {
        if (colon > 0) {
            return jsBool(declSupportedNative(ctx, g, alloc, trimCss(s0[0..colon]), trimCss(s0[colon + 1 ..])));
        }
    }
    return jsBool(false);
}

@c fn qjs_css_escape(ctx: *JSContext, this_val: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    * = this_val;
    const alloc = std.heap.c_allocator;
    const s = if (argc >= 1)
        (jsValToAllocSlice(ctx, unsafe { argv[0] }, alloc) orelse return jsNewString(ctx, ""))
    else
        (alloc.dupe(u8, "undefined") catch return jsNewString(ctx, ""));
    defer alloc.free(s);
    const escaped = cssEscapeAlloc(alloc, s) orelse return jsNewString(ctx, "");
    defer alloc.free(escaped);
    return jsNewString(ctx, escaped);
}

fn throwTypeError(ctx: *JSContext, global_obj: JSValue, msg: []const u8): JSValue {
    const te_ctor = JS_GetPropertyStr(ctx, global_obj, "TypeError");
    defer JS_FreeValue(ctx, te_ctor);
    if (JS_IsFunction(ctx, te_ctor)) {
        let args: [1]JSValue = [jsNewString(ctx, msg)];
        const ex = JS_CallConstructor(ctx, te_ctor, 1, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, args[0]);
        return JS_Throw(ctx, ex);
    }
    return jsUndefined();
}

fn throwDomException(ctx: *JSContext, global_obj: JSValue, msg: []const u8, name: []const u8): JSValue {
    const dom_ex = JS_GetPropertyStr(ctx, global_obj, "DOMException");
    defer JS_FreeValue(ctx, dom_ex);
    if (JS_IsFunction(ctx, dom_ex)) {
        let args: [2]JSValue = [jsNewString(ctx, msg), jsNewString(ctx, name)];
        const ex = JS_CallConstructor(ctx, dom_ex, 2, unsafe { @ptrCast(&args[0]) });
        JS_FreeValue(ctx, args[0]);
        JS_FreeValue(ctx, args[1]);
        return JS_Throw(ctx, ex);
    }
    return throwTypeError(ctx, global_obj, msg);
}

fn ensureGlobalMap(ctx: *JSContext, global_obj: JSValue, prop_name: [*:0]const u8): JSValue {
    const existing = JS_GetPropertyStr(ctx, global_obj, prop_name);
    if (existing.tag == JS_TAG_OBJECT) return existing;
    JS_FreeValue(ctx, existing);
    const map_ctor = JS_GetPropertyStr(ctx, global_obj, "Map");
    defer JS_FreeValue(ctx, map_ctor);
    if (JS_IsFunction(ctx, map_ctor)) {
        let dummy: [1]JSValue = [jsUndefined()];
        const m = JS_CallConstructor(ctx, map_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
        if (!jsIsException(m) && m.tag == JS_TAG_OBJECT) {
            * = JS_SetPropertyStr(ctx, global_obj, prop_name, JS_DupValue(ctx, m));
            return m;
        }
        JS_FreeValue(ctx, m);
    }
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, global_obj, prop_name, JS_DupValue(ctx, obj));
    return obj;
}

@c fn qjs_parsePropertySyntax(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    if (argc < 1 || unsafe { argv[0].tag } != JS_TAG_STRING) return jsNull();
    const alloc = std.heap.c_allocator;
    const syntax_s = jsValToAllocSlice(ctx, unsafe { argv[0] }, alloc) orelse return jsNull();
    defer alloc.free(syntax_s);
    let parsed = parsePropertySyntaxAlloc(alloc, syntax_s) orelse return jsNull();
    defer freeParsedPropSyntax(alloc, &parsed);

    const out = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, out, "universal", jsBool(parsed.universal));
    const arr = JS_NewArray(ctx);
    let idx: u32 = 0;
    for (c of parsed.comps.items) {
        const item = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, item, "kind", jsNewString(ctx, if (c.is_type) "type" else "ident"));
        * = JS_SetPropertyStr(ctx, item, "name", jsNewString(ctx, c.name));
        let mbuf: [1]u8 = [c.mult];
        const mstr = if (c.mult != 0) mbuf[0..1] else "";
        * = JS_SetPropertyStr(ctx, item, "mult", jsNewString(ctx, mstr));
        * = JS_SetPropertyUint32(ctx, arr, idx, item);
        idx += 1;
    }
    * = JS_SetPropertyStr(ctx, out, "components", arr);
    return out;
}

@c fn qjs_css_registerProperty(ctx: *JSContext, _: JSValue, argc: i32, argv: [*]const JSValue!): JSValue {
    const alloc = std.heap.c_allocator;
    const g = JS_GetGlobalObject(ctx);
    defer JS_FreeValue(ctx, g);
    if (argc < 1 || unsafe { argv[0].tag } != JS_TAG_OBJECT) {
        return throwTypeError(ctx, g, "Failed to execute 'registerProperty' on 'CSS': parameter 1 is not of type 'PropertyDefinition'.");
    }
    const def = unsafe { argv[0] };
    const name_v = JS_GetPropertyStr(ctx, def, "name");
    defer JS_FreeValue(ctx, name_v);
    if (name_v.tag == JS_TAG_UNDEFINED) {
        return throwTypeError(ctx, g, "Failed to execute 'registerProperty' on 'CSS': Failed to read the 'name' property from 'PropertyDefinition': Required member is undefined.");
    }
    const name_s = if (name_v.tag == JS_TAG_NULL) (alloc.dupe(u8, "") catch return jsUndefined()) else (jsValToAllocSlice(ctx, name_v, alloc) orelse return jsUndefined());
    defer alloc.free(name_s);
    if (!std.mem.startsWith(u8, name_s, "--") || name_s.len <= 2) {
        const msg = std.fmt.allocPrint(alloc, "Failed to execute 'registerProperty' on 'CSS': The name provided ('{s}') is not a valid custom property name.", .{name_s}) catch "Invalid custom property name.";
        defer if (unsafe { @intFromPtr(msg.ptr) != @intFromPtr("Invalid custom property name.".ptr) }) alloc.free(msg);
        return throwDomException(ctx, g, msg, "SyntaxError");
    }

    const inherits_v = JS_GetPropertyStr(ctx, def, "inherits");
    defer JS_FreeValue(ctx, inherits_v);
    if (inherits_v.tag != JS_TAG_BOOL) {
        return throwTypeError(ctx, g, "Failed to execute 'registerProperty' on 'CSS': Failed to read the 'inherits' property from 'PropertyDefinition': The provided value is not of type 'boolean'.");
    }
    const inherits_b = jsToBool(ctx, inherits_v);

    const syntax_v = JS_GetPropertyStr(ctx, def, "syntax");
    defer JS_FreeValue(ctx, syntax_v);
    const syntax_s = if (syntax_v.tag == JS_TAG_UNDEFINED)
        (alloc.dupe(u8, "*") catch return jsUndefined())
    else
        (jsValToAllocSlice(ctx, syntax_v, alloc) orelse return jsUndefined());
    defer alloc.free(syntax_s);

    let parsed = parsePropertySyntaxAlloc(alloc, syntax_s) orelse {
        const msg = std.fmt.allocPrint(alloc, "Failed to execute 'registerProperty' on 'CSS': The syntax provided ('{s}') is not a valid syntax string.", .{syntax_s}) catch "Invalid syntax string.";
        defer if (unsafe { @intFromPtr(msg.ptr) != @intFromPtr("Invalid syntax string.".ptr) }) alloc.free(msg);
        return throwDomException(ctx, g, msg, "SyntaxError");
    };
    const is_universal = parsed.universal;
    freeParsedPropSyntax(alloc, &parsed);

    const init_v = JS_GetPropertyStr(ctx, def, "initialValue");
    defer JS_FreeValue(ctx, init_v);
    let init_js = jsNull();
    if (init_v.tag != JS_TAG_UNDEFINED) {
        const init_s = jsValToAllocSlice(ctx, init_v, alloc) orelse return jsUndefined();
        defer alloc.free(init_s);
        if (!isValidRegisteredPropertyValueNative(ctx, g, alloc, syntax_s, init_s, true, true)) {
            const msg = std.fmt.allocPrint(alloc, "Failed to execute 'registerProperty' on 'CSS': The initial value provided ('{s}') is not valid for the given syntax.", .{init_s}) catch "Invalid initialValue.";
            defer if (unsafe { @intFromPtr(msg.ptr) != @intFromPtr("Invalid initialValue.".ptr) }) alloc.free(msg);
            return throwDomException(ctx, g, msg, "SyntaxError");
        }
        init_js = jsNewString(ctx, init_s);
    } else if (!is_universal) {
        return throwDomException(ctx, g, "Failed to execute 'registerProperty' on 'CSS': An initialValue must be provided for non-universal syntax.", "SyntaxError");
    }

    const reg_map = ensureGlobalMap(ctx, g, "__capsurf_registeredProperties");
    defer JS_FreeValue(ctx, reg_map);
    const name_js = jsNewString(ctx, name_s);
    defer JS_FreeValue(ctx, name_js);

    const has_fn = JS_GetPropertyStr(ctx, reg_map, "has");
    defer JS_FreeValue(ctx, has_fn);
    if (JS_IsFunction(ctx, has_fn)) {
        let hargs: [1]JSValue = [name_js];
        const hr = JS_Call(ctx, has_fn, reg_map, 1, unsafe { @ptrCast(&hargs[0]) });
        const already = jsToBool(ctx, hr);
        JS_FreeValue(ctx, hr);
        if (already) {
            JS_FreeValue(ctx, init_js);
            const msg = std.fmt.allocPrint(alloc, "Failed to execute 'registerProperty' on 'CSS': The name provided ('{s}') has already been registered.", .{name_s}) catch "Property already registered.";
            defer if (unsafe { @intFromPtr(msg.ptr) != @intFromPtr("Property already registered.".ptr) }) alloc.free(msg);
            return throwDomException(ctx, g, msg, "InvalidModificationError");
        }
    }

    const entry = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, entry, "name", JS_DupValue(ctx, name_js));
    * = JS_SetPropertyStr(ctx, entry, "syntax", jsNewString(ctx, syntax_s));
    * = JS_SetPropertyStr(ctx, entry, "inherits", jsBool(inherits_b));
    * = JS_SetPropertyStr(ctx, entry, "initialValue", init_js);

    const set_fn = JS_GetPropertyStr(ctx, reg_map, "set");
    defer JS_FreeValue(ctx, set_fn);
    if (JS_IsFunction(ctx, set_fn)) {
        let sargs: [2]JSValue = [name_js, entry];
        const sr = JS_Call(ctx, set_fn, reg_map, 2, unsafe { @ptrCast(&sargs[0]) });
        JS_FreeValue(ctx, sr);
    }
    JS_FreeValue(ctx, entry);

    const ep_v = JS_GetPropertyStr(ctx, g, "__capsurf_cssom_epoch");
    let ep_n: f64 = 0.0;
    * = JS_ToFloat64(ctx, &ep_n, ep_v);
    JS_FreeValue(ctx, ep_v);
    if (std.math.isNan(ep_n)) ep_n = 0.0;
    * = JS_SetPropertyStr(ctx, g, "__capsurf_cssom_epoch", jsFloat(ep_n + 1.0));
    return jsUndefined();
}

@c fn qjs_css_unit_factory(
    ctx: *JSContext,
    _: JSValue,
    argc: i32,
    argv: [*]const JSValue!,
    _: i32,
    func_data: [*]JSValue!,
): JSValue {
    let num: f64 = std.math.nan(f64);
    if (argc >= 1) {
        if (JS_ToFloat64(ctx, &num, unsafe { argv[0] }) < 0) {
            return jsUndefined();
        }
    }
    const obj = JS_NewObject(ctx);
    * = JS_SetPropertyStr(ctx, obj, "value", jsFloat(num));
    * = JS_SetPropertyStr(ctx, obj, "unit", JS_DupValue(ctx, unsafe { func_data[0] }));
    return obj;
}

const CSS_UNIT_NAMES: [63][:0]const u8 = [
    "number", "percent", "px", "cm", "mm", "Q", "in", "pt", "pc",
    "em", "ex", "ch", "cap", "ic", "rem", "lh", "rlh", "rcap", "rch",
    "rex", "ric", "vw", "vh", "vi", "vb", "vmin", "vmax", "svw", "svh",
    "svi", "svb", "svmin", "svmax", "lvw", "lvh", "lvi", "lvb", "lvmin",
    "lvmax", "dvw", "dvh", "dvi", "dvb", "dvmin", "dvmax", "cqw", "cqh",
    "cqi", "cqb", "cqmin", "cqmax", "deg", "grad", "rad", "turn", "s",
    "ms", "Hz", "kHz", "dpi", "dpcm", "dppx", "fr",
];

pub fn registerCssomPropsHelpers(ctx: *JSContext, rt: *JSRuntime, global_obj: JSValue) {
    * = rt;
    defineMethod(ctx, global_obj, "__capsurf_isCssPropertySupported", qjs_isCssPropertySupported, 1);
    defineMethod(ctx, global_obj, "__isCssPropertySupported", qjs_isCssPropertySupported, 1);
    defineMethod(ctx, global_obj, "__capsurf_isValidColor", qjs_isValidColor, 1);
    defineMethod(ctx, global_obj, "__capsurf_evalSupportsCondition", qjs_evalSupportsCondition, 1);
    defineMethod(ctx, global_obj, "__capsurf_splitCssDeclarations", qjs_splitCssDeclarations, 1);
    defineMethod(ctx, global_obj, "__capsurf_isValidRegisteredPropertyValue", qjs_isValidRegisteredPropertyValue, 3);
    defineMethod(ctx, global_obj, "__capsurf_parsePropertySyntax", qjs_parsePropertySyntax, 1);

    const reg_m = ensureGlobalMap(ctx, global_obj, "__capsurf_registeredProperties");
    JS_FreeValue(ctx, reg_m);
    const at_m = ensureGlobalMap(ctx, global_obj, "__capsurf_atProperties");
    JS_FreeValue(ctx, at_m);

    let css_obj = JS_GetPropertyStr(ctx, global_obj, "CSS");
    if (css_obj.tag != JS_TAG_OBJECT) {
        JS_FreeValue(ctx, css_obj);
        css_obj = JS_NewObject(ctx);
        * = JS_SetPropertyStr(ctx, global_obj, "CSS", JS_DupValue(ctx, css_obj));
    }
    defineMethod(ctx, css_obj, "supports", qjs_css_supports, 2);
    defineMethod(ctx, css_obj, "escape", qjs_css_escape, 1);
    defineMethod(ctx, css_obj, "registerProperty", qjs_css_registerProperty, 1);

    for (u_name of CSS_UNIT_NAMES) {
        let udata: [1]JSValue = [jsNewString(ctx, u_name)];
        const ufn = unsafe { JS_NewCFunctionData2(ctx, qjs_css_unit_factory, u_name.ptr, 1, 0, 1, @ptrCast(&udata[0])) };
        JS_FreeValue(ctx, udata[0]);
        * = JS_SetPropertyStr(ctx, css_obj, u_name.ptr, ufn);
    }

    const es_v = JS_GetPropertyStr(ctx, css_obj, "elementSources");
    if (es_v.tag == JS_TAG_UNDEFINED) {
        const map_ctor = JS_GetPropertyStr(ctx, global_obj, "Map");
        if (JS_IsFunction(ctx, map_ctor)) {
            let dummy: [1]JSValue = [jsUndefined()];
            const m = JS_CallConstructor(ctx, map_ctor, 0, unsafe { @ptrCast(&dummy[0]) });
            * = JS_SetPropertyStr(ctx, css_obj, "elementSources", m);
        }
        JS_FreeValue(ctx, map_ctor);
    }
    JS_FreeValue(ctx, es_v);

    const obj_cls = JS_GetPropertyStr(ctx, global_obj, "Object");
    const sym_cls = JS_GetPropertyStr(ctx, global_obj, "Symbol");
    if (obj_cls.tag == JS_TAG_OBJECT && sym_cls.tag == JS_TAG_OBJECT) {
        const def_prop = JS_GetPropertyStr(ctx, obj_cls, "defineProperty");
        const to_str_tag = JS_GetPropertyStr(ctx, sym_cls, "toStringTag");
        if (JS_IsFunction(ctx, def_prop) && to_str_tag.tag != JS_TAG_UNDEFINED) {
            const desc = JS_NewObject(ctx);
            * = JS_SetPropertyStr(ctx, desc, "value", jsNewString(ctx, "CSS"));
            * = JS_SetPropertyStr(ctx, desc, "configurable", jsBool(true));
            let dargs: [3]JSValue = [css_obj, to_str_tag, desc];
            const dr = JS_Call(ctx, def_prop, obj_cls, 3, unsafe { @ptrCast(&dargs[0]) });
            JS_FreeValue(ctx, dr);
            JS_FreeValue(ctx, desc);
        }
        JS_FreeValue(ctx, def_prop);
        JS_FreeValue(ctx, to_str_tag);
    }
    JS_FreeValue(ctx, obj_cls);
    JS_FreeValue(ctx, sym_cls);
    JS_FreeValue(ctx, css_obj);
}
