// src/css/cascade/stylesheet.cp
// StyleSheet, CascadeLayerEntry, StyleRuleEntry, ContainerRuleEntry, CssPropertyRule, CssCounterStyleRule, @supports, nesting, @media, @keyframes.

import { ManagedVec, ManagedStringMap } from "cap:col";
import { NodeId, NULL_NODE } from "../../dom/dom.cp";
import { SelectorList, Selector, ComponentKind } from "../matcher.cp";
import { CssFontFaceRule } from "../font_face.cp";
import { PageMarginRule } from "../paged_media.cp";
import {
    CssColor,
    CssProperty,
    CssRule,
    CssRuleKind,
    CssStylesheetParser,
    MediaQueryList,
    MediaEnv,
    MediaType,
} from "cap:css";
import {
    isCssWideKeyword,
    ListStyleType,
    hasVarCallIgnoreCase,
    cssIsIdentChar,
    cssStripCollectorNewlineOnOpenString,
    cssEndsWithBadStringAtEof,
    parseViewportLength,
    resolveViewportUnitPx,
} from "./types.cp";
import { parseSystemOrLightDarkPair } from "./values.cp";
import { ComputedStyle } from "./computed_style.cp";

pub const UNLAYERED_ORDER: u16 = 1023;
pub const MAX_CASCADE_LAYERS: usize = 64;

pub struct CascadeLayerEntry {
    name_buf: [128]u8 = [0; 128];
    name_len: usize = 0;
    is_anonymous: bool = false;
    parent_idx: i16 = -1;
    order: u16 = 0;
}

pub struct MatchedDeclEntry {
    prop: CssProperty = CssProperty{};
    weight: u64 = 0;
    layer_order: u16 = UNLAYERED_ORDER;
    rule_id: u32 = 0;
    scope_shadow_root: NodeId = NULL_NODE;
    is_inline: bool = false;
    important: bool = false;
    cancelled: bool = false;
    is_visited_only: bool = false;
}

pub struct StyleRuleEntry {
    selectors: SelectorList = SelectorList{};
    // Separated normal declarations and !important declarations per LightningCSS DeclarationBlock
    declarations: [24]CssProperty = [CssProperty{}; 24];
    decl_count: usize = 0;
    important_declarations: [16]CssProperty = [CssProperty{}; 16];
    important_count: usize = 0;
    layer_order: u16 = UNLAYERED_ORDER;
    scope_shadow_root: NodeId = NULL_NODE;
}

pub struct ContainerRuleEntry {
    name: []const u8 = "";
    condition: []const u8 = "";
    nested_body: []const u8 = "";
}

pub struct CssPropertyRule {
    name: []const u8 = "",
    syntax: []const u8 = "",
    inherits: bool = true,
    has_initial: bool = false,
    initial_value: []const u8 = "",

    static fn parse(prelude_raw: []const u8, body: []const u8): CssPropertyRule? {
        const prel = std.mem.trim(u8, prelude_raw, " \t\r\n");
        if (prel.len < 12 || !std.ascii.startsWithIgnoreCase(prel, "@property")) return null;
        const after_kw = prel[9..];
        if (after_kw[0] != ' ' && after_kw[0] != '\t' && after_kw[0] != '\r' && after_kw[0] != '\n') return null;
        const name = std.mem.trim(u8, after_kw, " \t\r\n");
        if (!std.mem.startsWith(u8, name, "--") || name.len <= 2) return null;

        let rule = CssPropertyRule{ name: name };
        let has_syntax = false;
        let has_inherits = false;
        let i: usize = 0;
        while (i < body.len) {
            let semi = i;
            let in_sq = false;
            let in_dq = false;
            while (semi < body.len) : (semi += 1) {
                const ch = body[semi];
                if (ch == '\\' && semi + 1 < body.len) {
                    semi += 1;
                    continue;
                }
                if (ch == '\'' && !in_dq) {
                    in_sq = !in_sq;
                } else if (ch == '"' && !in_sq) {
                    in_dq = !in_dq;
                } else if (ch == ';' && !in_sq && !in_dq) {
                    break;
                }
            }
            const decl = std.mem.trim(u8, body[i..semi], " \t\r\n");
            i = if (semi < body.len) semi + 1 else body.len;
            if (decl.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                const dname = std.mem.trim(u8, decl[0..colon], " \t\r\n");
                const dval = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                if (std.ascii.eqlIgnoreCase(dname, "syntax")) {
                    const syn = CssCounterStyleRule.unquote(dval);
                    if (syn.len > 0) {
                        rule.syntax = syn;
                        has_syntax = true;
                    }
                } else if (std.ascii.eqlIgnoreCase(dname, "inherits")) {
                    if (std.ascii.eqlIgnoreCase(dval, "true")) {
                        rule.inherits = true;
                        has_inherits = true;
                    } else if (std.ascii.eqlIgnoreCase(dval, "false")) {
                        rule.inherits = false;
                        has_inherits = true;
                    }
                } else if (std.ascii.eqlIgnoreCase(dname, "initial-value")) {
                    rule.initial_value = dval;
                    rule.has_initial = true;
                }
            }
        }
        if (!has_syntax || !has_inherits) return null;
        const is_univ = std.mem.eql(u8, std.mem.trim(u8, rule.syntax, " \t\r\n"), "*");
        if (!is_univ && !rule.has_initial) return null;
        if (rule.has_initial && !rule.isValidValue(rule.initial_value)) return null;
        return rule;
    }

    fn isValidValue(val_raw: []const u8): bool {
        const syn = std.mem.trim(u8, _.syntax, " \t\r\n");
        const val = std.mem.trim(u8, val_raw, " \t\r\n");
        if (std.mem.eql(u8, syn, "*")) return true;
        if (val.len == 0) return false;
        if (std.ascii.eqlIgnoreCase(syn, "<color>")) {
            if (std.ascii.eqlIgnoreCase(val, "currentcolor")) return true;
            if (parseSystemOrLightDarkPair(val) != null) return true;
            return CssColor.parse(val) != null;
        }
        return true;
    }
}

pub struct CssCounterStyleRule {
    name: []const u8 = "",
    system: []const u8 = "",
    extends_name: []const u8 = "",
    prefix: []const u8 = "",
    has_prefix: bool = false,
    suffix: []const u8 = "",
    has_suffix: bool = false,
    symbols: []const u8 = "",

    static fn unquote(raw: []const u8): []const u8 {
        const t = std.mem.trim(u8, raw, " \t\r\n");
        if (t.len >= 2 && ((t[0] == '"' && t[t.len - 1] == '"') || (t[0] == '\'' && t[t.len - 1] == '\''))) {
            return t[1 .. t.len - 1];
        }
        return t;
    }

    static fn parse(prelude_raw: []const u8, body: []const u8): CssCounterStyleRule? {
        const prel = std.mem.trim(u8, prelude_raw, " \t\r\n");
        if (prel.len < 15 || !std.ascii.startsWithIgnoreCase(prel, "@counter-style")) return null;
        const after_kw = prel[14..];
        if (after_kw[0] != ' ' && after_kw[0] != '\t' && after_kw[0] != '\r' && after_kw[0] != '\n') return null;
        const name = std.mem.trim(u8, after_kw, " \t\r\n");
        if (name.len == 0) return null;

        let rule = CssCounterStyleRule{ name: name };
        let i: usize = 0;
        while (i < body.len) {
            let semi = i;
            let in_sq = false;
            let in_dq = false;
            while (semi < body.len) : (semi += 1) {
                const ch = body[semi];
                if (ch == '\\' && semi + 1 < body.len) {
                    semi += 1;
                    continue;
                }
                if (ch == '\'' && !in_dq) {
                    in_sq = !in_sq;
                } else if (ch == '"' && !in_sq) {
                    in_dq = !in_dq;
                } else if (ch == ';' && !in_sq && !in_dq) {
                    break;
                }
            }
            const decl = std.mem.trim(u8, body[i..semi], " \t\r\n");
            i = if (semi < body.len) semi + 1 else body.len;
            if (decl.len == 0) continue;
            if (colon := std.mem.indexOfScalar(u8, decl, ':')) {
                const dname = std.mem.trim(u8, decl[0..colon], " \t\r\n");
                const dval = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
                if (std.ascii.eqlIgnoreCase(dname, "system")) {
                    rule.system = dval;
                    if (dval.len > 7 && std.ascii.startsWithIgnoreCase(dval, "extends") &&
                        (dval[7] == ' ' || dval[7] == '\t' || dval[7] == '\r' || dval[7] == '\n'))
                    {
                        rule.extends_name = std.mem.trim(u8, dval[7..], " \t\r\n");
                    }
                } else if (std.ascii.eqlIgnoreCase(dname, "prefix")) {
                    rule.prefix = CssCounterStyleRule.unquote(dval);
                    rule.has_prefix = true;
                } else if (std.ascii.eqlIgnoreCase(dname, "suffix")) {
                    rule.suffix = CssCounterStyleRule.unquote(dval);
                    rule.has_suffix = true;
                } else if (std.ascii.eqlIgnoreCase(dname, "symbols")) {
                    rule.symbols = dval;
                }
            }
        }
        return rule;
    }
}

pub enum SupportsEvalState: u8 {
    True = 0,
    False = 1,
    Invalid = 2,
}

fn cssIsWs(c: u8): bool {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

fn cssSkipWs(s: []const u8, pos: *usize) {
    while (pos.* < s.len && cssIsWs(s[pos.*])) : (pos.* += 1) {}
}

fn cssIsValidPropIdent(s: []const u8): bool {
    if (s.len == 0) return false;
    let i: usize = 0;
    while (i < s.len) {
        if (s[i] == '\\') {
            if (i + 1 >= s.len) return false;
            const next = s[i + 1];
            if (next == '\n' || next == '\r' || next == 0x0C) return false;
            i += 1;
            const is_hex = (next >= '0' && next <= '9') || (next >= 'a' && next <= 'f') || (next >= 'A' && next <= 'F');
            if (is_hex) {
                let digits: usize = 0;
                while (i < s.len && digits < 6) : (digits += 1) {
                    const h = s[i];
                    if (!((h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F'))) break;
                    i += 1;
                }
                if (i < s.len && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r' || s[i] == '\n')) {
                    i += 1;
                }
            } else {
                i += 1;
            }
            continue;
        }
        if (!cssIsIdentChar(s[i])) return false;
        i += 1;
    }
    return true;
}

fn cssFindMatchingParen(s: []const u8, open_idx: usize): usize? {
    if (open_idx >= s.len || s[open_idx] != '(') return null;
    let depth: usize = 0;
    let in_quote: u8 = 0;
    let i = open_idx;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_quote = c;
        } else if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            if (depth == 0) return null;
            depth -= 1;
            if (depth == 0) return i;
        }
    }
    return null;
}

fn cssFindTopLevelColon(s: []const u8): usize? {
    let p_depth: usize = 0;
    let b_depth: usize = 0;
    let in_quote: u8 = 0;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const c = s[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < s.len) {
                i += 1;
                continue;
            }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_quote = c;
        } else if (c == '(') {
            p_depth += 1;
        } else if (c == ')' && p_depth > 0) {
            p_depth -= 1;
        } else if (c == '[') {
            b_depth += 1;
        } else if (c == ']' && b_depth > 0) {
            b_depth -= 1;
        } else if (c == ':' && p_depth == 0 && b_depth == 0) {
            return i;
        }
    }
    return null;
}

fn cssConsumeSupportsKw(s: []const u8, pos: *usize, kw: []const u8): bool {
    const start = pos.*;
    if (start + kw.len > s.len) return false;
    if (!std.ascii.eqlIgnoreCase(s[start .. start + kw.len], kw)) return false;
    if (start + kw.len >= s.len) return false;
    // CSS Conditional Rules: `not`, `and`, `or` must be followed by whitespace (never `(` or ident chars).
    if (!cssIsWs(s[start + kw.len])) return false;
    pos.* = start + kw.len;
    return true;
}

fn cssStartsWithSupportsKw(s: []const u8, kw: []const u8): bool {
    if (s.len <= kw.len) return false;
    if (!std.ascii.eqlIgnoreCase(s[0..kw.len], kw)) return false;
    return cssIsWs(s[kw.len]);
}

fn cssIsKnownCssProperty(name: []const u8): bool {
    const known: []const []const u8 = [
        "accent-color", "align-content", "align-items", "align-self", "all",
        "animation", "animation-delay", "animation-direction", "animation-duration",
        "animation-fill-mode", "animation-iteration-count", "animation-name",
        "animation-play-state", "animation-timing-function", "appearance",
        "aspect-ratio", "backdrop-filter", "backface-visibility", "background",
        "background-attachment", "background-blend-mode", "background-clip",
        "background-color", "background-image", "background-origin",
        "background-position", "background-repeat", "background-size",
        "block-size", "border", "border-block", "border-block-color",
        "border-block-end", "border-block-start", "border-block-style",
        "border-block-width", "border-bottom", "border-bottom-color",
        "border-bottom-left-radius", "border-bottom-right-radius",
        "border-bottom-style", "border-bottom-width", "border-collapse",
        "border-color", "border-image", "border-image-outset", "border-image-repeat",
        "border-image-slice", "border-image-source", "border-image-width",
        "border-inline", "border-inline-color",
        "border-inline-end", "border-inline-start", "border-inline-style",
        "border-inline-width", "border-left", "border-left-color",
        "border-left-style", "border-left-width", "border-radius",
        "border-right", "border-right-color", "border-right-style",
        "border-right-width", "border-spacing", "border-style", "border-top",
        "border-top-color", "border-top-left-radius", "border-top-right-radius",
        "border-top-style", "border-top-width", "border-width", "bottom",
        "box-decoration-break", "box-orient", "box-shadow", "box-sizing",
        "break-after", "break-before", "break-inside", "caption-side",
        "caret-color", "clear", "clip", "clip-path", "color",
        "color-interpolation-filters", "color-scheme",
        "column-count", "column-fill", "column-gap", "column-rule", "column-width", "columns",
        "contain", "container", "container-name", "container-type", "content",
        "content-visibility", "corner-shape", "counter-increment",
        "counter-reset", "counter-set", "css-float", "cssfloat", "cursor",
        "direction", "display", "empty-cells", "fill", "filter", "flex",
        "flex-basis", "flex-direction", "flex-flow", "flex-grow",
        "flex-shrink", "flex-wrap", "float", "flood-color", "flood-opacity",
        "font", "font-family",
        "font-feature-settings", "font-size", "font-stretch", "font-style",
        "font-variant", "font-variant-caps", "font-weight", "gap", "grid", "grid-area",
        "grid-auto-columns", "grid-auto-flow", "grid-auto-rows", "grid-column",
        "grid-column-end", "grid-column-gap", "grid-column-start", "grid-gap",
        "grid-row", "grid-row-end", "grid-row-gap", "grid-row-start",
        "grid-template", "grid-template-areas", "grid-template-columns",
        "grid-template-rows", "height", "hyphens", "image-rendering",
        "inline-size", "inset", "inset-block", "inset-block-end",
        "inset-block-start", "inset-inline", "inset-inline-end",
        "inset-inline-start", "isolation", "justify-content", "justify-items",
        "justify-self", "left", "letter-spacing", "lighting-color", "line-clamp", "line-height",
        "list-style", "list-style-image", "list-style-position",
        "list-style-type", "margin", "margin-block", "margin-block-end",
        "margin-block-start", "margin-bottom", "margin-inline",
        "margin-inline-end", "margin-inline-start", "margin-left",
        "margin-right", "margin-top", "mask", "max-block-size", "max-height",
        "max-inline-size", "max-width", "min-block-size", "min-height",
        "min-inline-size", "min-width", "mix-blend-mode", "object-fit",
        "object-position", "object-view-box", "opacity", "order", "orphans",
        "outline", "outline-color", "outline-offset", "outline-style",
        "outline-width", "overflow", "overflow-block", "overflow-inline",
        "overflow-wrap", "overflow-x", "overflow-y", "padding", "padding-block",
        "padding-block-end", "padding-block-start", "padding-bottom",
        "padding-inline", "padding-inline-end", "padding-inline-start",
        "padding-left", "padding-right", "padding-top", "page-break-after",
        "page-break-before", "page-break-inside", "perspective", "place-content",
        "place-items", "place-self", "pointer-events", "position", "quotes",
        "resize", "right", "rotate", "row-gap", "scale", "scroll-behavior",
        "stroke", "stroke-width", "tab-size", "table-layout", "text-align",
        "text-decoration", "text-decoration-color", "text-decoration-line",
        "text-decoration-style", "text-decoration-thickness", "text-fill-color",
        "text-indent", "text-orientation", "text-overflow", "text-shadow", "text-transform",
        "text-underline-offset", "top", "transform", "transform-origin",
        "transform-style", "transition", "transition-delay",
        "transition-duration", "transition-property",
        "transition-timing-function", "translate", "unicode-bidi",
        "user-select", "vertical-align", "visibility", "white-space", "widows",
        "width", "will-change", "word-break", "word-spacing", "word-wrap",
        "writing-mode", "z-index", "zoom",
        "-webkit-align-items", "-webkit-appearance", "-webkit-background-clip",
        "-webkit-border-radius", "-webkit-box-orient", "-webkit-box-sizing",
        "-webkit-flex", "-webkit-flex-basis", "-webkit-flex-direction",
        "-webkit-flex-grow", "-webkit-flex-shrink", "-webkit-flex-wrap",
        "-webkit-justify-content", "-webkit-line-clamp", "-webkit-opacity",
        "-webkit-text-fill-color", "-webkit-transform", "-webkit-user-select",
    ];
    for (p of known) {
        if (std.ascii.eqlIgnoreCase(name, p)) return true;
    }
    return false;
}

fn cssIsKnownCssFunction(name: []const u8): bool {
    const funcs: []const []const u8 = [
        "abs", "acos", "anchor", "anchor-size", "asin", "atan", "atan2", "attr",
        "blur", "brightness", "calc", "circle", "clamp", "color", "color-mix",
        "conic-gradient", "contrast", "cos", "counter", "counters", "cross-fade",
        "cubic-bezier", "drop-shadow", "ellipse", "env", "exp", "filter", "fit-content",
        "format", "grayscale", "hsl", "hsla", "hue-rotate", "hwb", "hypot",
        "image-set", "inset", "invert", "lab", "lch", "light-dark", "linear",
        "linear-gradient", "local", "log", "matrix", "matrix3d", "max", "min",
        "minmax", "mod", "oklab", "oklch", "opacity", "paint", "path",
        "perspective", "polygon", "pow", "radial-gradient", "ray", "rect", "rem",
        "repeat", "repeating-conic-gradient", "repeating-linear-gradient",
        "repeating-radial-gradient", "rgb", "rgba", "rotate", "rotate3d",
        "rotatex", "rotatey", "rotatez", "round", "saturate", "scale", "scale3d",
        "scalex", "scaley", "scalez", "sepia", "shape", "sign", "sin", "skew",
        "skewx", "skewy", "sqrt", "steps", "symbols", "tan", "translate",
        "translate3d", "translatex", "translatey", "translatez", "url", "var",
        "xywh",
    ];
    for (f of funcs) {
        if (std.ascii.eqlIgnoreCase(name, f)) return true;
    }
    return false;
}

fn cssContainsNsPrefix(prefix: []const u8, ns_prefixes: []const []const u8): bool {
    for (ns of ns_prefixes) {
        if (std.mem.eql(u8, ns, prefix)) return true;
    }
    return false;
}

fn cssHasAttrWithUndeclaredNs(val: []const u8, ns_prefixes: []const []const u8): bool {
    let i: usize = 0;
    let in_quote: u8 = 0;
    while (i < val.len) : (i += 1) {
        const c = val[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < val.len) { i += 1; continue; }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') { in_quote = c; continue; }
        if (i + 5 <= val.len && std.ascii.startsWithIgnoreCase(val[i..], "attr(")) {
            if (i == 0 || !cssIsIdentChar(val[i - 1])) {
                if (close_p := cssFindMatchingParen(val, i + 4)) {
                    const inner = std.mem.trim(u8, val[i + 5 .. close_p], " \t\r\n");
                    if (bar := std.mem.indexOfScalar(u8, inner, '|')) {
                        const pfx = std.mem.trim(u8, inner[0..bar], " \t\r\n");
                        if (pfx.len > 0 && !std.mem.eql(u8, pfx, "*")) {
                            if (!cssContainsNsPrefix(pfx, ns_prefixes)) return true;
                        }
                    }
                    i = close_p;
                    continue;
                }
            }
        }
    }
    return false;
}

fn cssHasInvalidValueTokens(val: []const u8): bool {
    let p_depth: usize = 0;
    let b_depth: usize = 0;
    let in_quote: u8 = 0;
    let i: usize = 0;
    while (i < val.len) : (i += 1) {
        const c = val[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < val.len) { i += 1; continue; }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') {
            in_quote = c;
            continue;
        }
        if (c == '(') {
            // Check function name immediately preceding `(`
            if (i > 0 && cssIsIdentChar(val[i - 1])) {
                let fn_start = i;
                while (fn_start > 0 && cssIsIdentChar(val[fn_start - 1])) : (fn_start -= 1) {}
                const fn_name = val[fn_start..i];
                if (!cssIsKnownCssFunction(fn_name)) return true;
            }
            p_depth += 1;
        } else if (c == ')') {
            if (p_depth == 0) return true;
            p_depth -= 1;
        } else if (c == '[') {
            b_depth += 1;
        } else if (c == ']') {
            if (b_depth == 0) return true;
            b_depth -= 1;
        } else if (p_depth == 0 && b_depth == 0) {
            if (c == ':' || c == '!' || c == ';' || c == '{' || c == '}') return true;
        }
    }
    return in_quote != 0 || p_depth != 0 || b_depth != 0;
}

pub fn cssEvalSupportsDecl(p_name: []const u8, p_val_raw: []const u8, ns_prefixes: []const []const u8): bool {
    let p_val = std.mem.trim(u8, p_val_raw, " \t\r\n");
    if (p_val.len >= 10 && std.ascii.endsWithIgnoreCase(p_val, "important")) {
        if (bang := std.mem.lastIndexOfScalar(u8, p_val, '!')) {
            const after_bang = std.mem.trim(u8, p_val[bang + 1 ..], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(after_bang, "important")) {
                p_val = std.mem.trim(u8, p_val[0..bang], " \t\r\n");
            }
        }
    }
    let name_unesc_buf: [128]u8 = undefined;
    const eff_name = if (std.mem.indexOfScalar(u8, p_name, '\\') != null)
        ComputedStyle.unescapeCssIdentBuf(p_name, &name_unesc_buf)
    else
        p_name;
    if (std.mem.eql(u8, eff_name, "--")) return false;
    if (std.mem.startsWith(u8, eff_name, "--") && eff_name.len > 2) {
        return ComputedStyle.isValidDeclValueInner(p_val, true);
    }
    if (std.ascii.startsWithIgnoreCase(eff_name, "var-") ||
        std.ascii.eqlIgnoreCase(eff_name, "user-modify") ||
        std.ascii.eqlIgnoreCase(eff_name, "-webkit-user-modify") ||
        std.ascii.eqlIgnoreCase(eff_name, "-moz-user-modify"))
    {
        return false;
    }
    if (p_val.len == 0) return false;
    if (!cssIsKnownCssProperty(eff_name)) return false;
    if (ComputedStyle.hasVarCallIgnoreCase(p_val)) {
        if (cssHasAttrWithUndeclaredNs(p_val, ns_prefixes)) return false;
        return ComputedStyle.isValidDeclValueInner(p_val, false);
    }
    if (cssHasInvalidValueTokens(p_val)) return false;
    if (cssHasAttrWithUndeclaredNs(p_val, ns_prefixes)) return false;
    return ComputedStyle.isValidCustomPropValue(p_val);
}

fn cssHasUndeclaredSelectorNs(sel: []const u8, ns_prefixes: []const []const u8): bool {
    let in_quote: u8 = 0;
    let b_depth: usize = 0;
    let i: usize = 0;
    while (i < sel.len) : (i += 1) {
        const c = sel[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < sel.len) { i += 1; continue; }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') { in_quote = c; continue; }
        if (c == '[') { b_depth += 1; continue; }
        if (c == ']' && b_depth > 0) { b_depth -= 1; continue; }
        if (b_depth > 0) continue;
        if (c == '|') {
            if (i + 1 < sel.len && (sel[i + 1] == '=' || sel[i + 1] == '|')) {
                i += 1;
                continue;
            }
            if (i > 0 && cssIsIdentChar(sel[i - 1])) {
                let p_start = i;
                while (p_start > 0 && cssIsIdentChar(sel[p_start - 1])) : (p_start -= 1) {}
                const pfx = sel[p_start..i];
                if (!std.mem.eql(u8, pfx, "*")) {
                    if (!cssContainsNsPrefix(pfx, ns_prefixes)) return true;
                }
            }
        }
    }
    return false;
}

fn cssIsKnownPseudoElement(name: []const u8): bool {
    const list: []const []const u8 = [
        "before", "after", "first-line", "first-letter", "marker",
        "selection", "placeholder", "backdrop", "file-selector-button",
        "part", "slotted", "details-content", "-webkit-scrollbar",
    ];
    for (p of list) {
        if (std.ascii.eqlIgnoreCase(name, p)) return true;
    }
    return false;
}

fn cssIsKnownPseudoClass(name: []const u8): bool {
    const list: []const []const u8 = [
        "hover", "active", "focus", "focus-within", "focus-visible",
        "visited", "link", "any-link", "target", "root", "empty",
        "first-child", "last-child", "only-child", "first-of-type",
        "last-of-type", "only-of-type", "nth-child", "nth-last-child",
        "nth-of-type", "nth-last-of-type", "not", "is", "where", "has",
        "lang", "dir", "enabled", "disabled", "checked", "indeterminate",
        "default", "valid", "invalid", "in-range", "out-of-range",
        "required", "optional", "read-only", "read-write",
        "placeholder-shown", "autofill", "defined", "scope", "host",
        "host-context", "fullscreen", "modal", "open", "popover-open",
        "user-valid", "user-invalid", "before", "after", "first-line",
        "first-letter",
    ];
    for (p of list) {
        if (std.ascii.eqlIgnoreCase(name, p)) return true;
    }
    return false;
}

fn cssValidateSupportsSelector(sel_in: []const u8, ns_prefixes: []const []const u8): bool {
    const sel = std.mem.trim(u8, sel_in, " \t\r\n");
    if (sel.len == 0) return false;
    if (cssHasUndeclaredSelectorNs(sel, ns_prefixes)) return false;

    let p_depth: usize = 0;
    let b_depth: usize = 0;
    let in_quote: u8 = 0;
    let i: usize = 0;
    while (i < sel.len) : (i += 1) {
        const c = sel[i];
        if (in_quote != 0) {
            if (c == '\\' && i + 1 < sel.len) { i += 1; continue; }
            if (c == in_quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '\'') { in_quote = c; continue; }
        if (c == '(') { p_depth += 1; continue; }
        if (c == ')') {
            if (p_depth == 0) return false;
            p_depth -= 1;
            continue;
        }
        if (c == '[') { b_depth += 1; continue; }
        if (c == ']') {
            if (b_depth == 0) return false;
            b_depth -= 1;
            continue;
        }
        if (c == ',' && p_depth == 0 && b_depth == 0) return false;
        if (c == ':' && b_depth == 0) {
            let is_elem = false;
            let name_start = i + 1;
            if (name_start < sel.len && sel[name_start] == ':') {
                is_elem = true;
                name_start += 1;
            }
            let name_end = name_start;
            while (name_end < sel.len && cssIsIdentChar(sel[name_end])) : (name_end += 1) {}
            if (name_end == name_start) return false;
            const pname = sel[name_start..name_end];
            if (is_elem) {
                if (!cssIsKnownPseudoElement(pname)) return false;
            } else {
                if (!cssIsKnownPseudoClass(pname)) return false;
            }
            i = name_end - 1;
        }
    }
    if (in_quote != 0 || p_depth != 0 || b_depth != 0) return false;
    return SelectorList.parse(sel).count == 1;
}

fn cssEvalSupportsInParens(s: []const u8, pos: *usize, ns_prefixes: []const []const u8): SupportsEvalState {
    cssSkipWs(s, pos);
    if (pos.* >= s.len) return SupportsEvalState.Invalid;

    // `selector(...)`
    if (pos.* + 9 <= s.len && std.ascii.startsWithIgnoreCase(s[pos.*..], "selector(")) {
        const open_p = pos.* + 8;
        const close_p = cssFindMatchingParen(s, open_p) ?? return SupportsEvalState.Invalid;
        const inner = std.mem.trim(u8, s[open_p + 1 .. close_p], " \t\r\n");
        pos.* = close_p + 1;
        if (inner.len == 0) return SupportsEvalState.Invalid;
        return if (cssValidateSupportsSelector(inner, ns_prefixes)) SupportsEvalState.True else SupportsEvalState.False;
    }

    // `named-feature(...)` (CSS Conditional 5 / single-axis-scroll-container)
    if (pos.* + 14 <= s.len && std.ascii.startsWithIgnoreCase(s[pos.*..], "named-feature(")) {
        const open_p = pos.* + 13;
        const close_p = cssFindMatchingParen(s, open_p) ?? return SupportsEvalState.Invalid;
        const inner = std.mem.trim(u8, s[open_p + 1 .. close_p], " \t\r\n");
        pos.* = close_p + 1;
        if (inner.len == 0) return SupportsEvalState.Invalid;
        if (std.ascii.eqlIgnoreCase(inner, "single-axis-scroll-container")) {
            return SupportsEvalState.True;
        }
        return SupportsEvalState.False;
    }

    // `(` ... `)`
    if (s[pos.*] == '(') {
        const open_p = pos.*;
        const close_p = cssFindMatchingParen(s, open_p) ?? return SupportsEvalState.Invalid;
        const inner = std.mem.trim(u8, s[open_p + 1 .. close_p], " \t\r\n");
        pos.* = close_p + 1;
        if (inner.len == 0) return SupportsEvalState.Invalid;

        // Nested supports-condition: `(not ...)`, `((...) ...)`, `(selector(...) ...)`
        if (cssStartsWithSupportsKw(inner, "not") || inner[0] == '(' ||
            (inner.len >= 9 && std.ascii.startsWithIgnoreCase(inner, "selector(")) ||
            (inner.len >= 14 && std.ascii.startsWithIgnoreCase(inner, "named-feature(")))
        {
            let sub_pos: usize = 0;
            const sub_res = cssEvalSupportsCond(inner, &sub_pos, ns_prefixes);
            cssSkipWs(inner, &sub_pos);
            if (sub_res != SupportsEvalState.Invalid && sub_pos == inner.len) {
                return sub_res;
            }
            return SupportsEvalState.Invalid;
        }

        // Declaration: `(prop: value)`
        if (colon := cssFindTopLevelColon(inner)) {
            const prop = std.mem.trim(u8, inner[0..colon], " \t\r\n");
            const raw_val = inner[colon + 1 ..];
            if (cssIsValidPropIdent(prop)) {
                return if (cssEvalSupportsDecl(prop, raw_val, ns_prefixes)) SupportsEvalState.True else SupportsEvalState.False;
            }
        }

        // General-enclosed `(...)`: valid syntax, evaluates to false unless it contains illegal top-level tokens
        return SupportsEvalState.False;
    }

    // General-enclosed function `ident(...)` (including `not(...)` / `or(...)` / `and(...)`)
    const ident_start = pos.*;
    while (pos.* < s.len && cssIsIdentChar(s[pos.*])) : (pos.* += 1) {}
    if (pos.* > ident_start && pos.* < s.len && s[pos.*] == '(') {
        const close_p = cssFindMatchingParen(s, pos.*) ?? return SupportsEvalState.Invalid;
        pos.* = close_p + 1;
        return SupportsEvalState.False;
    }

    return SupportsEvalState.Invalid;
}

fn cssEvalSupportsCond(s: []const u8, pos: *usize, ns_prefixes: []const []const u8): SupportsEvalState {
    cssSkipWs(s, pos);
    if (cssConsumeSupportsKw(s, pos, "not")) {
        cssSkipWs(s, pos);
        const child = cssEvalSupportsInParens(s, pos, ns_prefixes);
        return switch (child) {
            .True => SupportsEvalState.False,
            .False => SupportsEvalState.True,
            .Invalid => SupportsEvalState.Invalid,
        };
    }

    const first = cssEvalSupportsInParens(s, pos, ns_prefixes);
    if (first == SupportsEvalState.Invalid) return SupportsEvalState.Invalid;

    let op: u8 = 0; // 0=none, 1=and, 2=or
    let acc: bool = (first == SupportsEvalState.True);

    while (true) {
        const saved = pos.*;
        cssSkipWs(s, pos);
        let cur_op: u8 = 0;
        if (cssConsumeSupportsKw(s, pos, "and")) {
            cur_op = 1;
        } else if (cssConsumeSupportsKw(s, pos, "or")) {
            cur_op = 2;
        } else {
            pos.* = saved;
            break;
        }
        if (op != 0 && op != cur_op) return SupportsEvalState.Invalid;
        op = cur_op;
        cssSkipWs(s, pos);
        const rhs = cssEvalSupportsInParens(s, pos, ns_prefixes);
        if (rhs == SupportsEvalState.Invalid) return SupportsEvalState.Invalid;
        const rhs_b = (rhs == SupportsEvalState.True);
        if (op == 1) {
            acc = acc && rhs_b;
        } else {
            acc = acc || rhs_b;
        }
    }

    return if (acc) SupportsEvalState.True else SupportsEvalState.False;
}

pub fn cssEvalSupports(cond_raw: []const u8, ns_prefixes: []const []const u8): bool {
    let s = std.mem.trim(u8, cond_raw, " \t\r\n");
    if (s.len >= 9 && std.ascii.startsWithIgnoreCase(s, "@supports")) {
        if (s.len == 9 || cssIsWs(s[9]) || s[9] == '(') {
            s = std.mem.trim(u8, s[9..], " \t\r\n");
        }
    }
    if (s.len == 0) return false;
    let pos: usize = 0;
    const res = cssEvalSupportsCond(s, &pos, ns_prefixes);
    cssSkipWs(s, &pos);
    if (res == SupportsEvalState.Invalid || pos != s.len) return false;
    return res == SupportsEvalState.True;
}

@tls let g_nested_sel_pool: [65536]u8 = [0; 65536];
@tls let g_nested_sel_pos: usize = 0;

fn cssAppendBytes(dst: []u8, pos: *usize, src: []const u8): bool {
    if (pos.* + src.len > dst.len) return false;
    if (src.len > 0) {
        @memcpy(dst[pos.* .. pos.* + src.len], src);
        pos.* += src.len;
    }
    return true;
}

fn cssExpandNestedSelector(parent_sel: []const u8, child_sel: []const u8): []const u8 {
    const parent_trim = std.mem.trim(u8, parent_sel, " \t\r\n");
    const child_trim = std.mem.trim(u8, child_sel, " \t\r\n");
    if (parent_trim.len == 0 || child_trim.len == 0) return child_trim;

    let tmp: [2048]u8 = [0; 2048];
    let out_pos: usize = 0;
    let first_part = true;

    let i: usize = 0;
    let part_start: usize = 0;
    let p_depth: usize = 0;
    let b_depth: usize = 0;
    let in_q: u8 = 0;

    while (i <= child_trim.len) {
        let is_split = false;
        if (i == child_trim.len) {
            is_split = true;
        } else {
            const c = child_trim[i];
            if (in_q != 0) {
                if (c == '\\' && i + 1 < child_trim.len) {
                    i += 2;
                    continue;
                }
                if (c == in_q) in_q = 0;
            } else {
                if (c == '"' || c == '\'') { in_q = c; }
                else if (c == '(') { p_depth += 1; }
                else if (c == ')' && p_depth > 0) { p_depth -= 1; }
                else if (c == '[') { b_depth += 1; }
                else if (c == ']' && b_depth > 0) { b_depth -= 1; }
                else if (c == ',' && p_depth == 0 && b_depth == 0) { is_split = true; }
            }
        }
        if (is_split) {
            const part = std.mem.trim(u8, child_trim[part_start..i], " \t\r\n");
            if (part.len > 0) {
                if (!first_part) {
                    if (!cssAppendBytes(tmp[0..], &out_pos, ", ")) return child_trim;
                }
                first_part = false;

                // Detect whether `part` contains an unquoted '&'
                let has_amp = false;
                let k: usize = 0;
                let qk: u8 = 0;
                while (k < part.len) : (k += 1) {
                    const ch = part[k];
                    if (qk != 0) {
                        if (ch == '\\' && k + 1 < part.len) { k += 1; continue; }
                        if (ch == qk) qk = 0;
                    } else {
                        if (ch == '"' || ch == '\'') { qk = ch; }
                        else if (ch == '&') { has_amp = true; break; }
                    }
                }

                if (has_amp) {
                    let j: usize = 0;
                    let qj: u8 = 0;
                    while (j < part.len) : (j += 1) {
                        const ch = part[j];
                        if (qj != 0) {
                            if (!cssAppendBytes(tmp[0..], &out_pos, part[j .. j + 1])) return child_trim;
                            if (ch == '\\' && j + 1 < part.len) {
                                j += 1;
                                if (!cssAppendBytes(tmp[0..], &out_pos, part[j .. j + 1])) return child_trim;
                                continue;
                            }
                            if (ch == qj) qj = 0;
                        } else {
                            if (ch == '"' || ch == '\'') {
                                qj = ch;
                                if (!cssAppendBytes(tmp[0..], &out_pos, part[j .. j + 1])) return child_trim;
                            } else if (ch == '&') {
                                if (!cssAppendBytes(tmp[0..], &out_pos, ":is(")) return child_trim;
                                if (!cssAppendBytes(tmp[0..], &out_pos, parent_trim)) return child_trim;
                                if (!cssAppendBytes(tmp[0..], &out_pos, ")")) return child_trim;
                            } else {
                                if (!cssAppendBytes(tmp[0..], &out_pos, part[j .. j + 1])) return child_trim;
                            }
                        }
                    }
                } else {
                    if (!cssAppendBytes(tmp[0..], &out_pos, ":is(")) return child_trim;
                    if (!cssAppendBytes(tmp[0..], &out_pos, parent_trim)) return child_trim;
                    if (!cssAppendBytes(tmp[0..], &out_pos, ") ")) return child_trim;
                    if (!cssAppendBytes(tmp[0..], &out_pos, part)) return child_trim;
                }
            }
            part_start = i + 1;
        }
        i += 1;
    }

    if (out_pos == 0) return child_trim;
    if (g_nested_sel_pos + out_pos > g_nested_sel_pool.len) {
        return child_trim;
    }
    const start = g_nested_sel_pos;
    @memcpy(g_nested_sel_pool[start .. start + out_pos], tmp[0..out_pos]);
    g_nested_sel_pos += out_pos;
    return g_nested_sel_pool[start .. start + out_pos];
}

pub const MAX_SHEET_RULES: usize = 512;

pub struct KeyframeStop {
    offset: f32 = 0.0;
    properties: [16]CssProperty = [CssProperty{}; 16];
    prop_count: usize = 0;
}

pub struct KeyframesRuleEntry {
    name: []const u8 = "";
    layer_order: u16 = UNLAYERED_ORDER;
    scope_shadow_root: NodeId = NULL_NODE;
    stops: [12]KeyframeStop = [KeyframeStop{}; 12];
    stop_count: usize = 0;
}

pub struct StyleSheet {
    rules_ptr: (*[512]StyleRuleEntry)? = null;
    rule_count: usize = 0;
    container_rules: [64]ContainerRuleEntry = [ContainerRuleEntry{}; 64];
    container_rule_count: usize = 0;
    font_faces: [16]CssFontFaceRule = [CssFontFaceRule{}; 16];
    font_face_count: usize = 0;
    counter_styles: [16]CssCounterStyleRule = [CssCounterStyleRule{}; 16];
    counter_style_count: usize = 0;
    property_rules: [16]CssPropertyRule = [CssPropertyRule{}; 16];
    property_rule_count: usize = 0;
    keyframes: [16]KeyframesRuleEntry = [KeyframesRuleEntry{}; 16];
    keyframe_count: usize = 0;
    layers: [64]CascadeLayerEntry = [CascadeLayerEntry{}; 64];
    layer_count: usize = 0;
    page_margin: PageMarginRule = PageMarginRule{};
    viewport_w: f32 = 800.0;
    viewport_h: f32 = 600.0;
    is_print: bool = false;
    dpr: f32 = 1.0;

    fn ensureRules(*_): (*[512]StyleRuleEntry)? {
        if (p := _.rules_ptr) {
            return p;
        }
        let p = unsafe { std.heap.c_allocator.create([512]StyleRuleEntry) } catch return null;
        let ri: usize = 0;
        while (ri < MAX_SHEET_RULES) : (ri += 1) {
            p[ri] = StyleRuleEntry{};
        }
        _.rules_ptr = p;
        return p;
    }

    fn deinit(*_) {
        if (p := _.rules_ptr) {
            unsafe { std.heap.c_allocator.destroy(p); }
            _.rules_ptr = null;
        }
        _.rule_count = 0;
    }

    fn findPropertyRule(name: []const u8): CssPropertyRule? {
        let i: usize = 0;
        while (i < _.property_rule_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.property_rules[i].name, name)) {
                return _.property_rules[i];
            }
        }
        return null;
    }

    fn isCustomPropValueValid(name: []const u8, val: []const u8): bool {
        if (_.property_rule_count == 0) return true;
        const trimmed = std.mem.trim(u8, val, " \t\r\n");
        if (isCssWideKeyword(trimmed) || ComputedStyle.hasVarCallIgnoreCase(trimmed)) return true;
        if (pr := _.findPropertyRule(name)) {
            return pr.isValidValue(trimmed);
        }
        return true;
    }

    fn appendPropertyRule(*_, rule: CssPropertyRule) {
        let i: usize = 0;
        while (i < _.property_rule_count) : (i += 1) {
            if (ComputedStyle.eqlCssCustomPropName(_.property_rules[i].name, rule.name)) {
                _.property_rules[i] = rule;
                return;
            }
        }
        if (_.property_rule_count < 16) {
            _.property_rules[_.property_rule_count] = rule;
            _.property_rule_count += 1;
        }
    }

    fn findCounterStyle(name: []const u8): CssCounterStyleRule? {
        let i: usize = 0;
        while (i < _.counter_style_count) : (i += 1) {
            if (std.mem.eql(u8, _.counter_styles[i].name, name)) {
                return _.counter_styles[i];
            }
        }
        return null;
    }

    fn resolveCounterStyleExtends(name: []const u8): ListStyleType? {
        if (lt := ListStyleType.parse(name)) return lt;
        let cur = std.mem.trim(u8, name, " \t\r\n");
        let depth: usize = 0;
        while (depth < 8) : (depth += 1) {
            if (cs := _.findCounterStyle(cur)) {
                if (cs.extends_name.len > 0) {
                    if (lt := ListStyleType.parse(cs.extends_name)) return lt;
                    cur = cs.extends_name;
                    continue;
                }
                break;
            } else {
                break;
            }
        }
        return null;
    }

    static fn supportsDeclPredicate(p_name: []const u8, p_val_raw: []const u8): bool {
        let empty_ns: [0][]const u8 = [];
        return cssEvalSupportsDecl(p_name, p_val_raw, empty_ns[0..0]);
    }

    static fn supportsSelPredicate(sel_in: []const u8): bool {
        let empty_ns: [0][]const u8 = [];
        return cssValidateSupportsSelector(sel_in, empty_ns[0..0]);
    }

    static fn evalSupportsCondition(cond_raw: []const u8): bool {
        let empty_ns: [0][]const u8 = [];
        return cssEvalSupports(cond_raw, empty_ns[0..0]);
    }

    static fn evalSupportsConditionWithNs(cond_raw: []const u8, ns_prefixes: []const []const u8): bool {
        return cssEvalSupports(cond_raw, ns_prefixes);
    }

    static fn evalMediaPrelude(r: *const CssRule, viewport_w: f32, is_dark: bool): bool {
        return StyleSheet.evalMediaPreludeWithMediaAndDpr(r, viewport_w, is_dark, false, 1.0);
    }

    static fn evalMediaPreludeWithMedia(r: *const CssRule, viewport_w: f32, is_dark: bool, is_print: bool): bool {
        return StyleSheet.evalMediaPreludeWithMediaAndDpr(r, viewport_w, is_dark, is_print, 1.0);
    }

    static fn parseResolutionDpr(val_raw: []const u8): f32? {
        let s = std.mem.trim(u8, val_raw, " \t\r\n");
        if (s.len == 0) return null;
        let num_end: usize = 0;
        while (num_end < s.len && ((s[num_end] >= '0' && s[num_end] <= '9') || s[num_end] == '.')) : (num_end += 1) {}
        if (num_end == 0) return null;
        const num = std.fmt.parseFloat(f32, s[0..num_end]) catch return null;
        const unit = std.mem.trim(u8, s[num_end..], " \t\r\n");
        if (unit.len == 0 || std.ascii.eqlIgnoreCase(unit, "dppx") || std.ascii.eqlIgnoreCase(unit, "x")) return num;
        if (std.ascii.eqlIgnoreCase(unit, "dpi")) return num / 96.0;
        if (std.ascii.eqlIgnoreCase(unit, "dpcm")) return (num * 2.54) / 96.0;
        return null;
    }

    static fn evalResolutionMediaCond(cond: []const u8, dpr: f32): bool? {
        const lpos = std.mem.indexOfScalar(u8, cond, '(') orelse return null;
        const rpos = std.mem.indexOfScalarPos(u8, cond, lpos + 1, ')') orelse return null;
        if (std.mem.indexOfScalarPos(u8, cond, rpos + 1, '(') != null) return null;
        const inner = std.mem.trim(u8, cond[lpos + 1 .. rpos], " \t\r\n");
        const colon = std.mem.indexOfScalar(u8, inner, ':') orelse return null;
        const feat = std.mem.trim(u8, inner[0..colon], " \t\r\n");
        const val = std.mem.trim(u8, inner[colon + 1 ..], " \t\r\n");
        if (std.ascii.eqlIgnoreCase(feat, "min-resolution") ||
            std.ascii.eqlIgnoreCase(feat, "-webkit-min-device-pixel-ratio") ||
            std.ascii.eqlIgnoreCase(feat, "min-device-pixel-ratio"))
        {
            const target = StyleSheet.parseResolutionDpr(val) orelse return false;
            return dpr >= target;
        }
        if (std.ascii.eqlIgnoreCase(feat, "max-resolution") ||
            std.ascii.eqlIgnoreCase(feat, "-webkit-max-device-pixel-ratio") ||
            std.ascii.eqlIgnoreCase(feat, "max-device-pixel-ratio"))
        {
            const target = StyleSheet.parseResolutionDpr(val) orelse return false;
            return dpr <= target;
        }
        if (std.ascii.eqlIgnoreCase(feat, "resolution") ||
            std.ascii.eqlIgnoreCase(feat, "-webkit-device-pixel-ratio") ||
            std.ascii.eqlIgnoreCase(feat, "device-pixel-ratio"))
        {
            const target = StyleSheet.parseResolutionDpr(val) orelse return false;
            return @abs(dpr - target) < 0.001;
        }
        return null;
    }

    static fn evalMediaCalcExpr(expr_raw: []const u8, vw: f64, vh: f64): f64? {
        let s = std.mem.trim(u8, expr_raw, " \t\r\n");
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
            s = std.mem.trim(u8, s[1 .. s.len - 1], " \t\r\n");
        }
        if (s.len >= 5 && std.ascii.startsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
            return StyleSheet.evalMediaCalcExpr(s[5 .. s.len - 1], vw, vh);
        }
        let depth: i32 = 0;
        let i: usize = s.len;
        while (i > 0) {
            i -= 1;
            const c = s[i];
            if (c == ')') depth += 1
            else if (c == '(') depth -= 1
            else if (depth == 0 && (c == '+' || c == '-') && i > 0 && cssIsWs(s[i - 1]) && i + 1 < s.len && cssIsWs(s[i + 1])) {
                const lhs = StyleSheet.evalMediaCalcExpr(s[0..i], vw, vh) ?? return null;
                const rhs = StyleSheet.evalMediaCalcExpr(s[i + 1 ..], vw, vh) ?? return null;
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
                const lhs = StyleSheet.evalMediaCalcExpr(s[0..i], vw, vh) ?? return null;
                const rhs = StyleSheet.evalMediaCalcExpr(s[i + 1 ..], vw, vh) ?? return null;
                if (c == '*') return lhs * rhs;
                if (rhs == 0.0) return null;
                return lhs / rhs;
            }
        }
        let k: usize = 0;
        if (k < s.len && (s[k] == '+' || s[k] == '-')) k += 1;
        let has_d = false;
        while (k < s.len && std.ascii.isDigit(s[k])) : (k += 1) has_d = true;
        if (k < s.len && s[k] == '.') {
            k += 1;
            while (k < s.len && std.ascii.isDigit(s[k])) : (k += 1) has_d = true;
        }
        if (!has_d) return null;
        const num = std.fmt.parseFloat(f64, s[0..k]) catch return null;
        const unit = std.mem.trim(u8, s[k..], " \t\r\n");
        if (unit.len == 0 || std.ascii.eqlIgnoreCase(unit, "px")) return num;
        if (std.ascii.eqlIgnoreCase(unit, "em") || std.ascii.eqlIgnoreCase(unit, "rem")) return num * 16.0;
        if (std.ascii.eqlIgnoreCase(unit, "pt")) return num * (96.0 / 72.0);
        if (std.ascii.eqlIgnoreCase(unit, "pc")) return num * 16.0;
        if (std.ascii.eqlIgnoreCase(unit, "in")) return num * 96.0;
        if (std.ascii.eqlIgnoreCase(unit, "cm")) return num * (96.0 / 2.54);
        if (std.ascii.eqlIgnoreCase(unit, "mm")) return num * (96.0 / 25.4);
        if (std.ascii.eqlIgnoreCase(unit, "q")) return num * (96.0 / 101.6);
        if (std.ascii.eqlIgnoreCase(unit, "ch")) return num * 8.0;
        if (std.ascii.eqlIgnoreCase(unit, "ex")) return num * 8.0;
        if (std.ascii.eqlIgnoreCase(unit, "lh") || std.ascii.eqlIgnoreCase(unit, "rlh")) return num * 22.0;
        if (vp := parseViewportLength(s)) {
            return resolveViewportUnitPx(vp.value, vp.kind, @floatCast(vw), @floatCast(vh), false);
        }
        return null;
    }

    static fn rewriteDesktopMediaFeature(inner: []const u8): ([]const u8)? {
        if (colon := std.mem.indexOfScalar(u8, inner, ':')) {
            const feat = std.mem.trim(u8, inner[0..colon], " \t\r\n");
            const val = std.mem.trim(u8, inner[colon + 1 ..], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(feat, "any-pointer")) {
                if (std.ascii.eqlIgnoreCase(val, "fine")) return "(pointer: fine)";
                if (std.ascii.eqlIgnoreCase(val, "coarse")) return "(pointer: coarse)";
                if (std.ascii.eqlIgnoreCase(val, "none")) return "(pointer: none)";
                return null;
            }
            if (std.ascii.eqlIgnoreCase(feat, "any-hover")) {
                if (std.ascii.eqlIgnoreCase(val, "hover")) return "(hover: hover)";
                if (std.ascii.eqlIgnoreCase(val, "none")) return "(hover: none)";
                return null;
            }
            if (std.ascii.eqlIgnoreCase(feat, "color-gamut")) {
                if (std.ascii.eqlIgnoreCase(val, "srgb")) return "(hover: hover)";
                if (std.ascii.eqlIgnoreCase(val, "p3") || std.ascii.eqlIgnoreCase(val, "rec2020")) return "(hover: none)";
                return null;
            }
            if (std.ascii.eqlIgnoreCase(feat, "display-mode")) {
                if (std.ascii.eqlIgnoreCase(val, "browser")) return "(hover: hover)";
                if (std.ascii.eqlIgnoreCase(val, "fullscreen") ||
                    std.ascii.eqlIgnoreCase(val, "standalone") ||
                    std.ascii.eqlIgnoreCase(val, "minimal-ui") ||
                    std.ascii.eqlIgnoreCase(val, "window-controls-overlay") ||
                    std.ascii.eqlIgnoreCase(val, "picture-in-picture"))
                {
                    return "(hover: none)";
                }
                return null;
            }
            if (std.ascii.eqlIgnoreCase(feat, "update")) {
                if (std.ascii.eqlIgnoreCase(val, "fast")) return "(hover: hover)";
                if (std.ascii.eqlIgnoreCase(val, "slow") || std.ascii.eqlIgnoreCase(val, "none")) return "(hover: none)";
                return null;
            }
            return null;
        }
        if (std.mem.indexOfAny(u8, inner, "<>=") != null) return null;
        if (std.ascii.eqlIgnoreCase(inner, "hover") || std.ascii.eqlIgnoreCase(inner, "any-hover")) {
            return "(hover: hover)";
        }
        if (std.ascii.eqlIgnoreCase(inner, "pointer") || std.ascii.eqlIgnoreCase(inner, "any-pointer")) {
            return "(pointer: fine)";
        }
        if (std.ascii.eqlIgnoreCase(inner, "color-gamut") ||
            std.ascii.eqlIgnoreCase(inner, "display-mode") ||
            std.ascii.eqlIgnoreCase(inner, "update"))
        {
            return "(hover: hover)";
        }
        if (std.ascii.eqlIgnoreCase(inner, "prefers-reduced-motion")) {
            return "(prefers-reduced-motion: reduce)";
        }
        return null;
    }

    static fn normalizeMediaPreludeBuf(cond: []const u8, vw: f64, vh: f64, out_buf: *[1024]u8): []const u8 {
        let out_len: usize = 0;
        let paren_depth: i32 = 0;
        let i: usize = 0;
        while (i < cond.len) {
            if (cond[i] == '(') {
                let k: usize = i + 1;
                let has_nested = false;
                while (k < cond.len && cond[k] != ')') : (k += 1) {
                    if (cond[k] == '(') {
                        has_nested = true;
                        break;
                    }
                }
                if (!has_nested && k < cond.len && cond[k] == ')') {
                    const inner = std.mem.trim(u8, cond[i + 1 .. k], " \t\r\n");
                    if (repl := StyleSheet.rewriteDesktopMediaFeature(inner)) {
                        if (out_len + repl.len <= out_buf.len) {
                            @memcpy(out_buf[out_len .. out_len + repl.len], repl);
                            out_len += repl.len;
                            i = k + 1;
                            continue;
                        }
                    }
                }
            }
            if (i + 5 <= cond.len && std.ascii.startsWithIgnoreCase(cond[i..], "calc(")) {
                let j: usize = i + 5;
                let depth: i32 = 1;
                while (j < cond.len && depth > 0) : (j += 1) {
                    if (cond[j] == '(') depth += 1
                    else if (cond[j] == ')') depth -= 1;
                }
                if (depth == 0) {
                    if (px := StyleSheet.evalMediaCalcExpr(cond[i + 5 .. j - 1], vw, vh)) {
                        const clamped_px = @max(@as(f64, 0.0), px);
                        let tmp: [48]u8 = undefined;
                        const fs = std.fmt.bufPrint(&tmp, "{d:.4}px", .{clamped_px}) catch "";
                        if (fs.len > 0 && out_len + fs.len <= out_buf.len) {
                            @memcpy(out_buf[out_len .. out_len + fs.len], fs);
                            out_len += fs.len;
                            i = j;
                            continue;
                        }
                    }
                }
            }
            if (std.ascii.isDigit(cond[i]) || (cond[i] == '.' && i + 1 < cond.len && std.ascii.isDigit(cond[i + 1]))) {
                const prev_ok = (i == 0) || (!std.ascii.isAlphanumeric(cond[i - 1]) && cond[i - 1] != '-' && cond[i - 1] != '_');
                if (prev_ok) {
                    let j: usize = i;
                    while (j < cond.len && (std.ascii.isDigit(cond[j]) || cond[j] == '.')) : (j += 1) {}
                    const u_start = j;
                    while (j < cond.len && std.ascii.isAlphabetic(cond[j])) : (j += 1) {}
                    if (j > u_start) {
                        if (vp := parseViewportLength(cond[i..j])) {
                            const px = resolveViewportUnitPx(vp.value, vp.kind, @floatCast(vw), @floatCast(vh), false);
                            let tmp: [48]u8 = undefined;
                            const fs = std.fmt.bufPrint(&tmp, "{d:.4}px", .{px}) catch "";
                            if (fs.len > 0 && out_len + fs.len <= out_buf.len) {
                                @memcpy(out_buf[out_len .. out_len + fs.len], fs);
                                out_len += fs.len;
                                i = j;
                                continue;
                            }
                        }
                    }
                }
            }
            const ch = cond[i];
            if (ch == '(') {
                paren_depth += 1;
            } else if (ch == ')' && paren_depth > 0) {
                paren_depth -= 1;
            }
            if (out_len < out_buf.len) {
                if (ch == '=' && paren_depth > 0) {
                    const prev_is_cmp = (i > 0) && (cond[i - 1] == '<' || cond[i - 1] == '>' || cond[i - 1] == '!' || cond[i - 1] == '=');
                    const next_is_eq = (i + 1 < cond.len) && (cond[i + 1] == '=');
                    out_buf[out_len] = if (!prev_is_cmp && !next_is_eq) ':' else ch;
                } else {
                    out_buf[out_len] = ch;
                }
                out_len += 1;
            }
            i += 1;
        }
        return out_buf[0..out_len];
    }

    static fn evalMediaPreludeWithMediaAndDpr(r: *const CssRule, viewport_w: f32, is_dark: bool, is_print: bool, dpr: f32): bool {
        let cond = std.mem.trim(u8, r.prelude, " \t\r\n");
        if (cond.len >= 6 && std.ascii.startsWithIgnoreCase(cond, "@media")) {
            if (cond.len == 6 || cssIsWs(cond[6]) || cond[6] == '(') {
                cond = std.mem.trim(u8, cond[6..], " \t\r\n");
            }
        }
        if (cond.len == 0) return true;
        if (res_match := StyleSheet.evalResolutionMediaCond(cond, dpr)) {
            return res_match;
        }
        const env_h: f64 = if (viewport_w == 800.0) @as(f64, 600.0) else @as(f64, 720.0);
        let norm_buf: [1024]u8 = undefined;
        const eval_cond = if (cond.len <= 960) StyleSheet.normalizeMediaPreludeBuf(cond, @as(f64, viewport_w), env_h, &norm_buf) else cond;
        if (mql := MediaQueryList.parse(eval_cond) catch null) {
            const env = MediaEnv {
                media_type: if (is_print) MediaType.print else MediaType.screen,
                width: @as(f64, viewport_w),
                height: env_h,
                color_scheme: if (is_dark) .dark else .light,
            };
            return mql.evaluate(env);
        }
        if (std.mem.indexOfScalar(u8, cond, '%') != null) {
            return false;
        }
        if (std.mem.indexOf(u8, cond, "aspect-ratio") != null ||
            std.mem.indexOf(u8, cond, "device-pixel-ratio") != null ||
            std.mem.indexOf(u8, cond, "resolution") != null)
        {
            return r.media.matches(@as(f64, viewport_w), is_dark);
        }
        return false;
    }

    static fn parseNamespacePrefix(prelude: []const u8): ([]const u8)? {
        const s = std.mem.trim(u8, prelude, " \t\r\n");
        if (s.len == 0) return null;
        if (s[0] == '"' || s[0] == '\'') return null;
        if (s.len >= 4 && std.ascii.startsWithIgnoreCase(s, "url(")) return null;
        let i: usize = 0;
        while (i < s.len && cssIsIdentChar(s[i])) : (i += 1) {}
        if (i == 0 || i >= s.len || !cssIsWs(s[i])) return null;
        return s[0..i];
    }

    static fn trimTrailingWsAndComments(raw: []const u8): []const u8 {
        let s = std.mem.trim(u8, raw, " \t\r\n");
        while (s.len >= 4 && s[s.len - 2] == '*' && s[s.len - 1] == '/') {
            if (open_c := std.mem.lastIndexOf(u8, s[0 .. s.len - 2], "/*")) {
                s = std.mem.trim(u8, s[0..open_c], " \t\r\n");
            } else {
                break;
            }
        }
        return s;
    }

    static fn stripTrailingImportant(raw: []const u8): ([]const u8)? {
        const s = StyleSheet.trimTrailingWsAndComments(raw);
        if (s.len < 10) return null;
        if (!std.ascii.endsWithIgnoreCase(s, "important")) return null;
        const before_kw = StyleSheet.trimTrailingWsAndComments(s[0 .. s.len - 9]);
        if (before_kw.len == 0 || before_kw[before_kw.len - 1] != '!') return null;
        return StyleSheet.trimTrailingWsAndComments(before_kw[0 .. before_kw.len - 1]);
    }

    static fn normalizeImportantProp(p: CssProperty): CssProperty? {
        if (p.important) {
            if (StyleSheet.stripTrailingImportant(p.value) != null) return null;
            return p;
        }
        if (cleaned := StyleSheet.stripTrailingImportant(p.value)) {
            if (StyleSheet.stripTrailingImportant(cleaned) != null) return null;
            return CssProperty{
                name: p.name,
                value: cleaned,
                important: true,
            };
        }
        return p;
    }

    static fn parsePropertyNormalized(raw_decl: []const u8): CssProperty? {
        if (p := CssProperty.parse(raw_decl)) {
            return StyleSheet.normalizeImportantProp(p);
        }
        return null;
    }

    static fn parseDeclsFromBody(body: []const u8, rule: *CssRule) {
        let i: usize = 0;
        let start: usize = 0;
        let p_depth: usize = 0;
        let sq_depth: usize = 0;
        let b_depth: usize = 0;
        let in_q: u8 = 0;
        while (i <= body.len && rule.prop_count < 16) {
            let is_split = false;
            if (i == body.len) {
                is_split = true;
            } else {
                const c = body[i];
                if (in_q != 0) {
                    if (c == '\\' && i + 1 < body.len) {
                        i += 2;
                        continue;
                    }
                    if (c == in_q) in_q = 0;
                } else {
                    if (i + 1 < body.len && c == '/' && body[i + 1] == '*') {
                        const was_leading = (std.mem.trim(u8, body[start..i], " \t\r\n").len == 0);
                        i += 2;
                        while (i + 1 < body.len && !(body[i] == '*' && body[i + 1] == '/')) : (i += 1) {}
                        if (i + 1 < body.len) {
                            i += 2;
                        } else {
                            i = body.len;
                        }
                        if (was_leading) start = i;
                        continue;
                    }
                    if (c == '"' || c == '\'') { in_q = c; }
                    else if (c == '(') { p_depth += 1; }
                    else if (c == ')' && p_depth > 0) { p_depth -= 1; }
                    else if (c == '[') { sq_depth += 1; }
                    else if (c == ']' && sq_depth > 0) { sq_depth -= 1; }
                    else if (c == '{') { b_depth += 1; }
                    else if (c == '}' && b_depth > 0) { b_depth -= 1; }
                    else if (c == ';' && p_depth == 0 && sq_depth == 0 && b_depth == 0) { is_split = true; }
                }
            }
            if (is_split) {
                if (b_depth == 0) {
                    if (p := StyleSheet.parsePropertyNormalized(body[start..i])) {
                        rule.properties[rule.prop_count] = p;
                        rule.prop_count += 1;
                    }
                }
                start = i + 1;
            }
            i += 1;
        }
    }

    static fn appendNestedStyleConditionals(
        sheet: *StyleSheet,
        parent_sel: []const u8,
        nested_body: []const u8,
        ns_prefixes: []const []const u8,
        viewport_w: f32,
        is_dark: bool,
    ) {
        StyleSheet.appendNestedStyleConditionalsDepth(sheet, parent_sel, nested_body, ns_prefixes, viewport_w, is_dark, 0);
    }

    static fn appendNestedStyleConditionalsDepth(
        sheet: *StyleSheet,
        parent_sel: []const u8,
        nested_body: []const u8,
        ns_prefixes: []const []const u8,
        viewport_w: f32,
        is_dark: bool,
        depth: u8,
    ) {
        if (depth >= 8) return;
        if (std.mem.indexOfScalar(u8, nested_body, '{') == null) return;
        let nested_vec = ManagedVec<CssRule>.init(std.heap.page_allocator);
        nested_vec.reserve(32) catch return;
        let ni: usize = 0;
        while (ni < 32) : (ni += 1) {
            nested_vec.push(CssRule{}) catch return;
        }
        let nested_rules = nested_vec.asMutSlice();
        const n_cnt = CssStylesheetParser.parseStylesheet(nested_body, nested_rules);
        let j: usize = 0;
        while (j < n_cnt) : (j += 1) {
            const nr = &nested_rules[j];
            if (nr.kind == CssRuleKind.Style && sheet.rule_count < MAX_SHEET_RULES) {
                const expanded_sel = cssExpandNestedSelector(parent_sel, nr.prelude);
                if (!cssHasUndeclaredSelectorNs(expanded_sel, ns_prefixes)) {
                    let sr = CssRule{};
                    sr.kind = CssRuleKind.Style;
                    sr.prelude = expanded_sel;
                    sr.nested_body = nr.nested_body;
                    StyleSheet.parseDeclsFromBody(nr.nested_body, &sr);
                    if (sr.prop_count > 0) {
                        StyleSheet.appendStyleRule(sheet, &sr);
                    }
                    if (std.mem.indexOfScalar(u8, nr.nested_body, '{') != null) {
                        StyleSheet.appendNestedStyleConditionalsDepth(sheet, expanded_sel, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1);
                    }
                }
            } else {
                let matched = false;
                if (nr.kind == CssRuleKind.Supports) {
                    matched = StyleSheet.evalSupportsConditionWithNs(nr.prelude, ns_prefixes);
                } else if (nr.kind == CssRuleKind.Media) {
                    matched = StyleSheet.evalMediaPreludeWithMediaAndDpr(nr, viewport_w, is_dark, sheet.is_print, sheet.dpr);
                }
                if (matched && sheet.rule_count < MAX_SHEET_RULES) {
                    let sr = CssRule{};
                    sr.kind = CssRuleKind.Style;
                    sr.prelude = parent_sel;
                    sr.nested_body = nr.nested_body;
                    StyleSheet.parseDeclsFromBody(nr.nested_body, &sr);
                    if (sr.prop_count > 0) {
                        StyleSheet.appendStyleRule(sheet, &sr);
                    }
                    if (std.mem.indexOfScalar(u8, nr.nested_body, '{') != null) {
                        StyleSheet.appendNestedStyleConditionalsDepth(sheet, parent_sel, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1);
                    }
                }
            }
        }
    }

    static fn registerLayer(sheet: *StyleSheet, parent_layer: i16, raw_name: []const u8): i16 {
        const trimmed = std.mem.trim(u8, raw_name, " \t\r\n");
        if (trimmed.len == 0) {
            if (sheet.layer_count >= MAX_CASCADE_LAYERS) return parent_layer;
            const idx = sheet.layer_count;
            sheet.layers[idx] = CascadeLayerEntry {
                is_anonymous: true,
                parent_idx: parent_layer,
            };
            sheet.layer_count += 1;
            return @intCast(idx);
        }
        let cur_parent = parent_layer;
        let it = std.mem.splitScalar(u8, trimmed, '.');
        while (seg_raw := it.next()) {
            const seg = std.mem.trim(u8, seg_raw, " \t\r\n");
            if (seg.len == 0) continue;
            let found_idx: i16 = -1;
            let li: usize = 0;
            while (li < sheet.layer_count) : (li += 1) {
                const le = &sheet.layers[li];
                if (!le.is_anonymous && le.parent_idx == cur_parent && le.name_len == seg.len) {
                    if (std.mem.eql(u8, le.name_buf[0..le.name_len], seg)) {
                        found_idx = @intCast(li);
                        break;
                    }
                }
            }
            if (found_idx >= 0) {
                cur_parent = found_idx;
            } else if (sheet.layer_count < MAX_CASCADE_LAYERS) {
                const idx = sheet.layer_count;
                let entry = CascadeLayerEntry {
                    is_anonymous: false,
                    parent_idx: cur_parent,
                };
                const clen = @min(seg.len, 128);
                @memcpy(entry.name_buf[0..clen], seg[0..clen]);
                entry.name_len = clen;
                sheet.layers[idx] = entry;
                sheet.layer_count += 1;
                cur_parent = @intCast(idx);
            }
        }
        return cur_parent;
    }

    static fn assignLayerOrdersDfs(sheet: *StyleSheet, parent_idx: i16, next_order: *u16) {
        let li: usize = 0;
        while (li < sheet.layer_count) : (li += 1) {
            if (sheet.layers[li].parent_idx == parent_idx) {
                StyleSheet.assignLayerOrdersDfs(sheet, @intCast(li), next_order);
                sheet.layers[li].order = next_order.*;
                if (next_order.* < UNLAYERED_ORDER - 1) {
                    next_order.* += 1;
                }
            }
        }
    }

    static fn preScanLayerStatements(sheet: *StyleSheet, css_text: []const u8) {
        let i: usize = 0;
        let depth: usize = 0;
        let in_q: u8 = 0;
        while (i < css_text.len) {
            const c = css_text[i];
            if (in_q != 0) {
                if (c == '\\' && i + 1 < css_text.len) { i += 2; continue; }
                if (c == in_q) in_q = 0;
                i += 1;
                continue;
            }
            if (c == '/' && i + 1 < css_text.len && css_text[i + 1] == '*') {
                i += 2;
                while (i + 1 < css_text.len && !(css_text[i] == '*' && css_text[i + 1] == '/')) : (i += 1) {}
                if (i + 1 < css_text.len) i += 2;
                continue;
            }
            if (c == '"' || c == '\'') { in_q = c; i += 1; continue; }
            if (c == '{') { depth += 1; i += 1; continue; }
            if (c == '}' && depth > 0) { depth -= 1; i += 1; continue; }
            if (depth == 0 && c == '@' && i + 6 <= css_text.len && std.ascii.eqlIgnoreCase(css_text[i .. i + 6], "@layer")) {
                let j = i + 6;
                if (j < css_text.len && (css_text[j] == ' ' || css_text[j] == '\t' || css_text[j] == '\r' || css_text[j] == '\n')) {
                    while (j < css_text.len && css_text[j] != ';' && css_text[j] != '{') : (j += 1) {}
                    if (j < css_text.len && css_text[j] == ';') {
                        const names_raw = css_text[i + 6 .. j];
                        let nit = std.mem.splitScalar(u8, names_raw, ',');
                        while (npart := nit.next()) {
                            const np = std.mem.trim(u8, npart, " \t\r\n");
                            if (np.len > 0) {
                                * = StyleSheet.registerLayer(sheet, -1, np);
                            }
                        }
                        i = j + 1;
                        continue;
                    }
                }
            }
            i += 1;
        }
    }

    static fn appendStyleRuleWithNs(
        sheet: *StyleSheet,
        r: *const CssRule,
        ns_prefixes: []const []const u8,
        viewport_w: f32,
        is_dark: bool,
        layer_idx: i16,
    ) {
        if (cssHasUndeclaredSelectorNs(r.prelude, ns_prefixes)) return;
        const prev_cnt = sheet.rule_count;
        StyleSheet.appendStyleRule(sheet, r);
        if (sheet.rule_count > prev_cnt) {
            if (rules := sheet.rules_ptr) {
                rules[prev_cnt].layer_order = if (layer_idx >= 0) @as(u16, @intCast(layer_idx)) else UNLAYERED_ORDER;
            }
        }
        StyleSheet.appendNestedStyleConditionals(sheet, r.prelude, r.nested_body, ns_prefixes, viewport_w, is_dark);
    }

    static fn appendNestedRulesWithNs(
        sheet: *StyleSheet,
        nested_body: []const u8,
        ns_prefixes: []const []const u8,
        viewport_w: f32,
        is_dark: bool,
        depth: u8,
        current_layer: i16,
    ) {
        if (depth >= 16) return;
        let nested_vec = ManagedVec<CssRule>.init(std.heap.page_allocator);
        if ((nested_vec.reserve(32) catch null) != null) {
            let ni_init: usize = 0;
            while (ni_init < 32) : (ni_init += 1) {
                nested_vec.push(CssRule{}) catch break;
            }
            let nested_rules = nested_vec.asMutSlice();
            const n_cnt = CssStylesheetParser.parseStylesheet(nested_body, nested_rules);
            let j: usize = 0;
            while (j < n_cnt) : (j += 1) {
                const nr = &nested_rules[j];
                if (nr.kind == CssRuleKind.Style && sheet.rule_count < MAX_SHEET_RULES) {
                    StyleSheet.appendStyleRuleWithNs(sheet, nr, ns_prefixes, viewport_w, is_dark, current_layer);
                } else if (nr.kind == CssRuleKind.Layer) {
                    let lname = std.mem.trim(u8, nr.prelude, " \t\r\n");
                    if (lname.len >= 6 && std.ascii.startsWithIgnoreCase(lname, "@layer")) {
                        lname = std.mem.trim(u8, lname[6..], " \t\r\n");
                    }
                    const sub_layer = StyleSheet.registerLayer(sheet, current_layer, lname);
                    StyleSheet.appendNestedRulesWithNs(sheet, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1, sub_layer);
                } else if (nr.kind == CssRuleKind.Media) {
                    if (StyleSheet.evalMediaPreludeWithMediaAndDpr(nr, viewport_w, is_dark, sheet.is_print, sheet.dpr)) {
                        StyleSheet.appendNestedRulesWithNs(sheet, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1, current_layer);
                    }
                } else if (nr.kind == CssRuleKind.Supports) {
                    if (StyleSheet.evalSupportsConditionWithNs(nr.prelude, ns_prefixes)) {
                        StyleSheet.appendNestedRulesWithNs(sheet, nr.nested_body, ns_prefixes, viewport_w, is_dark, depth + 1, current_layer);
                    }
                } else if (nr.kind == CssRuleKind.Container && sheet.container_rule_count < 64) {
                    StyleSheet.appendContainerRule(sheet, nr);
                } else if (nr.kind == CssRuleKind.Keyframes) {
                    StyleSheet.appendKeyframesRule(sheet, nr, current_layer);
                } else if (nr.kind == CssRuleKind.Page) {
                    let pi: usize = 0;
                    while (pi < nr.prop_count) : (pi += 1) {
                        sheet.page_margin.applyDecl(&nr.properties[pi]);
                    }
                } else if (nr.kind == CssRuleKind.FontFace && sheet.font_face_count < 16) {
                    if (ff := CssFontFaceRule.parseBlock(nr.nested_body)) {
                        sheet.font_faces[sheet.font_face_count] = ff;
                        sheet.font_face_count += 1;
                    }
                } else if (nr.kind == CssRuleKind.Property || nr.kind == CssRuleKind.Unknown) {
                    if (pr := CssPropertyRule.parse(nr.prelude, nr.nested_body)) {
                        sheet.appendPropertyRule(pr);
                    } else if (sheet.counter_style_count < 16) {
                        if (cs_rule := CssCounterStyleRule.parse(nr.prelude, nr.nested_body)) {
                            sheet.counter_styles[sheet.counter_style_count] = cs_rule;
                            sheet.counter_style_count += 1;
                        }
                    }
                }
            }
        }
    }

    static fn appendNestedRules(sheet: *StyleSheet, nested_body: []const u8) {
        let empty_ns: [0][]const u8 = [];
        StyleSheet.appendNestedRulesWithNs(sheet, nested_body, empty_ns[0..0], 1280.0, false, 0, -1);
    }

    static fn parseInto(sheet: *StyleSheet, css_text: []const u8, viewport_w: f32, is_dark: bool) {
        StyleSheet.parseIntoWithMedia(sheet, css_text, viewport_w, is_dark, false);
    }

    static fn parseIntoWithMedia(sheet: *StyleSheet, css_text: []const u8, viewport_w: f32, is_dark: bool, is_print: bool) {
        if (g_nested_sel_pos > 49152) {
            g_nested_sel_pos = 0;
        }
        sheet.is_print = is_print;
        sheet.rule_count = 0;
        sheet.container_rule_count = 0;
        sheet.font_face_count = 0;
        sheet.counter_style_count = 0;
        sheet.property_rule_count = 0;
        sheet.keyframe_count = 0;
        sheet.layer_count = 0;
        sheet.page_margin = PageMarginRule{};
        const eff_vw: f32 = if (std.math.isFinite(viewport_w) && viewport_w > 0.0) viewport_w else 800.0;
        const eff_vh: f32 = if (eff_vw == 800.0) 600.0 else if (eff_vw == 1280.0) 720.0 else 600.0;
        sheet.viewport_w = eff_vw;
        sheet.viewport_h = eff_vh;
        StyleSheet.preScanLayerStatements(sheet, css_text);
        let raw_rules_vec = ManagedVec<CssRule>.init(std.heap.page_allocator);
        raw_rules_vec.reserve(MAX_SHEET_RULES) catch return;
        let ri_init: usize = 0;
        while (ri_init < MAX_SHEET_RULES) : (ri_init += 1) {
            raw_rules_vec.push(CssRule{}) catch return;
        }
        let raw_rules = raw_rules_vec.asMutSlice();
        const eff_css = cssStripCollectorNewlineOnOpenString(css_text);
        const parsed_count = CssStylesheetParser.parseStylesheet(eff_css, raw_rules);
        if (parsed_count > 0 && cssEndsWithBadStringAtEof(eff_css)) {
            if (raw_rules[parsed_count - 1].kind == CssRuleKind.Style && raw_rules[parsed_count - 1].prop_count > 0) {
                raw_rules[parsed_count - 1].prop_count -= 1;
            }
        }

        let ns_buf: [32][]const u8 = [""; 32];
        let ns_count: usize = 0;
        let seen_other_rule = false;

        let i: usize = 0;
        while (i < parsed_count) : (i += 1) {
            const r = &raw_rules[i];
            if (r.kind == CssRuleKind.Import) {
                continue;
            }
            if (r.kind == CssRuleKind.Namespace) {
                if (!seen_other_rule && ns_count < 32) {
                    if (pfx := StyleSheet.parseNamespacePrefix(r.prelude)) {
                        ns_buf[ns_count] = pfx;
                        ns_count += 1;
                    }
                }
                continue;
            }
            seen_other_rule = true;
            const ns_slice = ns_buf[0..ns_count];

            if (r.kind == CssRuleKind.Style) {
                if (sheet.rule_count < MAX_SHEET_RULES) {
                    StyleSheet.appendStyleRuleWithNs(sheet, r, ns_slice, viewport_w, is_dark, -1);
                }
            } else if (r.kind == CssRuleKind.Layer) {
                let lname = std.mem.trim(u8, r.prelude, " \t\r\n");
                if (lname.len >= 6 && std.ascii.startsWithIgnoreCase(lname, "@layer")) {
                    lname = std.mem.trim(u8, lname[6..], " \t\r\n");
                }
                const sub_layer = StyleSheet.registerLayer(sheet, -1, lname);
                StyleSheet.appendNestedRulesWithNs(sheet, r.nested_body, ns_slice, viewport_w, is_dark, 0, sub_layer);
            } else if (r.kind == CssRuleKind.Page) {
                let pi: usize = 0;
                while (pi < r.prop_count) : (pi += 1) {
                    sheet.page_margin.applyDecl(&r.properties[pi]);
                }
            } else if (r.kind == CssRuleKind.FontFace) {
                if (sheet.font_face_count < 16) {
                    if (ff := CssFontFaceRule.parseBlock(r.nested_body)) {
                        sheet.font_faces[sheet.font_face_count] = ff;
                        sheet.font_face_count += 1;
                    }
                }
            } else if (r.kind == CssRuleKind.Media) {
                if (StyleSheet.evalMediaPreludeWithMediaAndDpr(r, viewport_w, is_dark, sheet.is_print, sheet.dpr)) {
                    StyleSheet.appendNestedRulesWithNs(sheet, r.nested_body, ns_slice, viewport_w, is_dark, 0, -1);
                }
            } else if (r.kind == CssRuleKind.Supports) {
                if (StyleSheet.evalSupportsConditionWithNs(r.prelude, ns_slice)) {
                    StyleSheet.appendNestedRulesWithNs(sheet, r.nested_body, ns_slice, viewport_w, is_dark, 0, -1);
                }
            } else if (r.kind == CssRuleKind.Container && sheet.container_rule_count < 64) {
                StyleSheet.appendContainerRule(sheet, r);
            } else if (r.kind == CssRuleKind.Keyframes) {
                StyleSheet.appendKeyframesRule(sheet, r, -1);
            } else if (r.kind == CssRuleKind.Property || r.kind == CssRuleKind.Unknown) {
                if (pr := CssPropertyRule.parse(r.prelude, r.nested_body)) {
                    sheet.appendPropertyRule(pr);
                } else if (sheet.counter_style_count < 16) {
                    if (cs_rule := CssCounterStyleRule.parse(r.prelude, r.nested_body)) {
                        sheet.counter_styles[sheet.counter_style_count] = cs_rule;
                        sheet.counter_style_count += 1;
                    }
                }
            }
        }

        if (sheet.layer_count > 0) {
            let next_ord: u16 = 0;
            StyleSheet.assignLayerOrdersDfs(sheet, -1, &next_ord);
            if (rules := sheet.rules_ptr) {
                let ri_ord: usize = 0;
                while (ri_ord < sheet.rule_count) : (ri_ord += 1) {
                    const lidx = rules[ri_ord].layer_order;
                    if (lidx != UNLAYERED_ORDER && @as(usize, lidx) < sheet.layer_count) {
                        rules[ri_ord].layer_order = sheet.layers[@as(usize, lidx)].order;
                    }
                }
            }
            let ki_ord: usize = 0;
            while (ki_ord < sheet.keyframe_count && ki_ord < 16) : (ki_ord += 1) {
                const klidx = sheet.keyframes[ki_ord].layer_order;
                if (klidx != UNLAYERED_ORDER && @as(usize, klidx) < sheet.layer_count) {
                    sheet.keyframes[ki_ord].layer_order = sheet.layers[@as(usize, klidx)].order;
                }
            }
        }
    }

    static fn parse(css_text: []const u8, viewport_w: f32, is_dark: bool): StyleSheet {
        let sheet = StyleSheet{};
        StyleSheet.parseInto(&sheet, css_text, viewport_w, is_dark);
        return sheet;
    }

    static fn appendScopedCss(
        sheet: *StyleSheet,
        allocator: std.mem.Allocator,
        css_text: []const u8,
        viewport_w: f32,
        is_dark: bool,
        scope_shadow_root: NodeId,
    )! {
        if (css_text.len == 0 || sheet.rule_count >= MAX_SHEET_RULES) return;
        // StyleSheet is too large for the thread stack; allocate and destroy explicitly.
        let sub_sheet = unsafe { allocator.create(StyleSheet) }?;
        sub_sheet.* = StyleSheet{};
        defer {
            sub_sheet.deinit();
            unsafe { allocator.destroy(sub_sheet); }
        }
        StyleSheet.parseInto(sub_sheet, css_text, viewport_w, is_dark);
        if (sub_rules := sub_sheet.rules_ptr) {
            if (dst_rules_opt := sheet.ensureRules()) {
                let dst_rules = dst_rules_opt;
                let i: usize = 0;
                while (i < sub_sheet.rule_count && sheet.rule_count < MAX_SHEET_RULES) : (i += 1) {
                    let entry = sub_rules[i];
                    entry.scope_shadow_root = scope_shadow_root;
                    dst_rules[sheet.rule_count] = entry;
                    sheet.rule_count += 1;
                }
            }
        }
        let ki: usize = 0;
        while (ki < sub_sheet.keyframe_count && sheet.keyframe_count < 16) : (ki += 1) {
            let kf_entry = sub_sheet.keyframes[ki];
            kf_entry.scope_shadow_root = scope_shadow_root;
            sheet.keyframes[sheet.keyframe_count] = kf_entry;
            sheet.keyframe_count += 1;
        }
    }

    static fn fillStyleRuleEntry(entry: *StyleRuleEntry, r: *const CssRule) {
        entry.selectors = SelectorList.parse(r.prelude);
        entry.decl_count = 0;
        entry.important_count = 0;
        entry.layer_order = UNLAYERED_ORDER;
        entry.scope_shadow_root = NULL_NODE;
        let reparsed = CssRule{};
        const use_reparsed = (r.nested_body.len > 0 &&
            std.mem.indexOfScalar(u8, r.nested_body, '[') != null &&
            std.mem.indexOfScalar(u8, r.nested_body, ';') != null);
        if (use_reparsed) {
            StyleSheet.parseDeclsFromBody(r.nested_body, &reparsed);
        }
        const src_cnt = if (use_reparsed) reparsed.prop_count else r.prop_count;
        let p_i: usize = 0;
        while (p_i < src_cnt) : (p_i += 1) {
            const raw_prop = if (use_reparsed) reparsed.properties[p_i] else r.properties[p_i];
            const prop_opt = StyleSheet.normalizeImportantProp(raw_prop);
            if (prop_opt == null) continue;
            const prop = prop_opt.?;
            if (prop.important) {
                if (entry.important_count < 16) {
                    entry.important_declarations[entry.important_count] = prop;
                    entry.important_count += 1;
                }
            } else {
                if (entry.decl_count < 24) {
                    entry.declarations[entry.decl_count] = prop;
                    entry.decl_count += 1;
                }
            }
        }
    }

    static fn appendStyleRule(sheet: *StyleSheet, r: *const CssRule) {
        if (sheet.rule_count >= MAX_SHEET_RULES) return;
        const rules = sheet.ensureRules() ?? return;
        StyleSheet.fillStyleRuleEntry(&rules[sheet.rule_count], r);
        sheet.rule_count += 1;
    }

    static fn appendContainerRule(sheet: *StyleSheet, r: *const CssRule) {
        if (sheet.container_rule_count >= 64) return;
        let prel = std.mem.trim(u8, r.prelude, " \t\r\n");
        if (prel.len >= 10 && std.ascii.startsWithIgnoreCase(prel, "@container")) {
            prel = std.mem.trim(u8, prel[10..], " \t\r\n");
        }
        let cname: []const u8 = "";
        let cond: []const u8 = prel;
        if (lp := std.mem.indexOfScalar(u8, prel, '(')) {
            let cond_start: usize = lp;
            if (cond_start >= 5 && std.ascii.eqlIgnoreCase(prel[cond_start - 5 .. cond_start], "style") &&
                (cond_start == 5 || prel[cond_start - 6] == ' ' || prel[cond_start - 6] == '\t'))
            {
                cond_start -= 5;
            } else if (cond_start >= 8 && std.ascii.eqlIgnoreCase(prel[cond_start - 8 .. cond_start], "anchored") &&
                (cond_start == 8 || prel[cond_start - 9] == ' ' || prel[cond_start - 9] == '\t'))
            {
                cond_start -= 8;
            }
            const before = std.mem.trim(u8, prel[0..cond_start], " \t\r\n");
            if (before.len == 0) {
                cond = std.mem.trim(u8, prel[cond_start..], " \t\r\n");
            } else if (!std.ascii.eqlIgnoreCase(before, "not")) {
                if (before.len >= 4 && std.ascii.endsWithIgnoreCase(before, "not") &&
                    (before[before.len - 4] == ' ' || before[before.len - 4] == '\t'))
                {
                    cname = std.mem.trim(u8, before[0 .. before.len - 3], " \t\r\n");
                    const not_start = before.len - 3;
                    cond = std.mem.trim(u8, prel[not_start..], " \t\r\n");
                } else {
                    cname = before;
                    cond = std.mem.trim(u8, prel[cond_start..], " \t\r\n");
                }
            }
        }
        sheet.container_rules[sheet.container_rule_count] = ContainerRuleEntry {
            name: cname,
            condition: cond,
            nested_body: r.nested_body,
        };
        sheet.container_rule_count += 1;
    }

    static fn parseKeyframeOffset(tok_raw: []const u8): f32? {
        const tok = std.mem.trim(u8, tok_raw, " \t\r\n");
        if (tok.len == 0) return null;
        if (std.ascii.eqlIgnoreCase(tok, "from")) return 0.0;
        if (std.ascii.eqlIgnoreCase(tok, "to")) return 1.0;
        if (tok[tok.len - 1] == '%') {
            const num_s = std.mem.trim(u8, tok[0 .. tok.len - 1], " \t\r\n");
            if (pct := std.fmt.parseFloat(f32, num_s) catch null) {
                const off = pct / 100.0;
                if (off >= 0.0 && off <= 1.0) return off;
            }
        }
        return null;
    }

    static fn appendKeyframesRule(sheet: *StyleSheet, r: *const CssRule, layer_idx: i32) {
        let kname = std.mem.trim(u8, r.prelude, " \t\r\n");
        if (kname.len >= 18 && std.ascii.startsWithIgnoreCase(kname, "@-webkit-keyframes")) {
            kname = std.mem.trim(u8, kname[18..], " \t\r\n");
        } else if (kname.len >= 10 && std.ascii.startsWithIgnoreCase(kname, "@keyframes")) {
            kname = std.mem.trim(u8, kname[10..], " \t\r\n");
        }
        kname = std.mem.trim(u8, kname, "\"'");
        if (kname.len == 0 || std.ascii.eqlIgnoreCase(kname, "none")) return;

        let kf_vec = ManagedVec<CssRule>.init(std.heap.page_allocator);
        kf_vec.reserve(16) catch return;
        let ki: usize = 0;
        while (ki < 16) : (ki += 1) {
            kf_vec.push(CssRule{}) catch return;
        }
        let kf_rules = kf_vec.asMutSlice();
        const k_cnt = CssStylesheetParser.parseStylesheet(r.nested_body, kf_rules);
        if (k_cnt == 0) return;

        let entry = KeyframesRuleEntry {
            name: kname,
            layer_order: if (layer_idx >= 0) @as(u16, @intCast(layer_idx)) else UNLAYERED_ORDER,
        };
        let ri: usize = 0;
        while (ri < k_cnt) : (ri += 1) {
            const kr = &kf_rules[ri];
            if (kr.prop_count == 0) continue;
            let sel_it = std.mem.splitScalar(u8, kr.prelude, ',');
            while (sel_tok := sel_it.next()) {
                if (off := StyleSheet.parseKeyframeOffset(sel_tok)) {
                    if (entry.stop_count < 12) {
                        let stop = KeyframeStop { offset: off };
                        const p_take = @min(kr.prop_count, 16);
                        let pi: usize = 0;
                        while (pi < p_take) : (pi += 1) {
                            const kp_opt = StyleSheet.normalizeImportantProp(kr.properties[pi]);
                            if (kp_opt == null) continue;
                            const kp = kp_opt.?;
                            if (kp.important) continue;
                            stop.properties[stop.prop_count] = kp;
                            stop.prop_count += 1;
                        }
                        entry.stops[entry.stop_count] = stop;
                        entry.stop_count += 1;
                    }
                }
            }
        }
        if (entry.stop_count == 0) return;

        // Sort stops by offset ascending
        let i: usize = 1;
        while (i < entry.stop_count) : (i += 1) {
            const key = entry.stops[i];
            let j: usize = i;
            while (j > 0 && entry.stops[j - 1].offset > key.offset) : (j -= 1) {
                entry.stops[j] = entry.stops[j - 1];
            }
            entry.stops[j] = key;
        }

        // Overwrite existing @keyframes with the same name in the same layer, or append
        let ei: usize = 0;
        while (ei < sheet.keyframe_count && ei < 16) : (ei += 1) {
            if (std.mem.eql(u8, sheet.keyframes[ei].name, kname) && sheet.keyframes[ei].layer_order == entry.layer_order) {
                sheet.keyframes[ei] = entry;
                return;
            }
        }
        if (sheet.keyframe_count < 16) {
            sheet.keyframes[sheet.keyframe_count] = entry;
            sheet.keyframe_count += 1;
        }
    }

    static fn findKeyframes(sheet: *const StyleSheet, name: []const u8, scope_shadow_root: NodeId): (*const KeyframesRuleEntry)? {
        let best_scoped: (*const KeyframesRuleEntry)? = null;
        let best_scoped_order: u16 = 0;
        let best_doc: (*const KeyframesRuleEntry)? = null;
        let best_doc_order: u16 = 0;
        let i: usize = 0;
        while (i < sheet.keyframe_count && i < 16) : (i += 1) {
            if (std.mem.eql(u8, sheet.keyframes[i].name, name)) {
                const kf_sr = sheet.keyframes[i].scope_shadow_root;
                if (scope_shadow_root != NULL_NODE && kf_sr == scope_shadow_root) {
                    if (best_scoped == null || sheet.keyframes[i].layer_order >= best_scoped_order) {
                        best_scoped = &sheet.keyframes[i];
                        best_scoped_order = sheet.keyframes[i].layer_order;
                    }
                } else if (kf_sr == NULL_NODE) {
                    if (best_doc == null || sheet.keyframes[i].layer_order >= best_doc_order) {
                        best_doc = &sheet.keyframes[i];
                        best_doc_order = sheet.keyframes[i].layer_order;
                    }
                }
            }
        }
        return best_scoped ?? best_doc;
    }
}

pub const SELECTOR_MAP_NONE: u32 = 0xFFFF_FFFF;

pub struct SelectorMapNode {
    rule_idx: u16 = 0;
    next: u32 = SELECTOR_MAP_NONE;
}

pub enum SelectorBucketKind: u8 {
    Universal = 0,
    Id = 1,
    Class = 2,
    Tag = 3,
}

pub struct SelectorBucketKey {
    kind: SelectorBucketKind = SelectorBucketKind.Universal;
    raw: []const u8 = "";
}

fn selectorMapLowerAscii(src: []const u8, out_buf: *[128]u8): ([]const u8)? {
    if (src.len == 0 || src.len > 128) return null;
    let i: usize = 0;
    while (i < src.len) : (i += 1) {
        out_buf[i] = std.ascii.toLower(src[i]);
    }
    return out_buf[0..src.len];
}

fn selectorMapHasEscape(s: []const u8): bool {
    return std.mem.indexOfScalar(u8, s, '\\') != null;
}

fn selectorMapExtractKey(sel: *const Selector): SelectorBucketKey {
    if (sel.comp_count == 0) {
        return SelectorBucketKey{};
    }
    let best_id: []const u8 = "";
    let best_cls: []const u8 = "";
    let best_tag: []const u8 = "";

    let i: usize = 0;
    while (i < sel.comp_count) : (i += 1) {
        const comp = &sel.components[i];
        if (comp.kind == ComponentKind.CombinatorComp) {
            break;
        }
        if (comp.kind == ComponentKind.Id) {
            if (best_id.len == 0 && comp.ident.len > 0 && comp.ident.len <= 128 && !selectorMapHasEscape(comp.ident)) {
                best_id = comp.ident;
            }
        } else if (comp.kind == ComponentKind.Class) {
            if (best_cls.len == 0 && comp.ident.len > 0 && comp.ident.len <= 128 && !selectorMapHasEscape(comp.ident)) {
                best_cls = comp.ident;
            }
        } else if (comp.kind == ComponentKind.LocalName) {
            if (best_tag.len == 0 && comp.ident.len > 0 && comp.ident.len <= 128 && !selectorMapHasEscape(comp.ident)) {
                best_tag = comp.ident;
            }
        }
    }

    if (best_id.len > 0) {
        return SelectorBucketKey{ kind: SelectorBucketKind.Id, raw: best_id };
    }
    if (best_cls.len > 0) {
        return SelectorBucketKey{ kind: SelectorBucketKind.Class, raw: best_cls };
    }
    if (best_tag.len > 0) {
        return SelectorBucketKey{ kind: SelectorBucketKind.Tag, raw: best_tag };
    }
    return SelectorBucketKey{};
}

pub struct SelectorMap {
    id_heads: ManagedStringMap<u32>;
    class_heads: ManagedStringMap<u32>;
    tag_heads: ManagedStringMap<u32>;
    universal: ManagedVec<u16>;
    nodes: ManagedVec<SelectorMapNode>;
    valid: bool = true;

    static fn init(alloc: std.mem.Allocator): SelectorMap {
        return SelectorMap{
            id_heads: ManagedStringMap<u32>.init(alloc),
            class_heads: ManagedStringMap<u32>.init(alloc),
            tag_heads: ManagedStringMap<u32>.init(alloc),
            universal: ManagedVec<u16>.init(alloc),
            nodes: ManagedVec<SelectorMapNode>.init(alloc),
            valid: true,
        };
    }

    ~init() {
        _.id_heads.~init();
        _.class_heads.~init();
        _.tag_heads.~init();
        _.universal.~init();
        _.nodes.~init();
    }

    static fn insertBucket(
        nodes: *ManagedVec<SelectorMapNode>,
        map: *ManagedStringMap<u32>,
        raw_key: []const u8,
        rule_idx: u16,
    ): bool {
        let lower_buf: [128]u8 = undefined;
        const key = selectorMapLowerAscii(raw_key, &lower_buf) ?? return false;
        const prev_head = map.get(key) ?? SELECTOR_MAP_NONE;
        if (prev_head != SELECTOR_MAP_NONE) {
            const existing = nodes.asSlice()[@as(usize, prev_head)];
            if (existing.rule_idx == rule_idx) {
                return true;
            }
        }
        const new_idx: u32 = @intCast(nodes.len);
        nodes.push(SelectorMapNode{
            rule_idx: rule_idx,
            next: prev_head,
        }) catch return false;
        map.put(key, new_idx) catch return false;
        return true;
    }

    static fn build(sheet: *const StyleSheet, alloc: std.mem.Allocator): SelectorMap {
        let sm = SelectorMap.init(alloc);
        const rules = sheet.rules_ptr ?? return sm;
        if (sheet.rule_count == 0) return sm;

        sm.nodes.reserve(sheet.rule_count) catch {
            sm.valid = false;
            return sm;
        };

        // Reverse order so head-insertion yields strictly ascending rule_idx per bucket.
        let r_rev: usize = sheet.rule_count;
        while (r_rev > 0) {
            r_rev -= 1;
            const rule_idx_u16: u16 = @intCast(r_rev);
            const rule = &rules[r_rev];
            if (rule.selectors.count == 0) continue;

            if (rule.scope_shadow_root != NULL_NODE) {
                sm.universal.push(rule_idx_u16) catch {
                    sm.valid = false;
                    return sm;
                };
                continue;
            }

            let keys: [8]SelectorBucketKey = [SelectorBucketKey{}; 8];
            let needs_universal = false;
            let si: usize = 0;
            while (si < rule.selectors.count) : (si += 1) {
                const bk = selectorMapExtractKey(&rule.selectors.selectors[si]);
                if (bk.kind == SelectorBucketKind.Universal) {
                    needs_universal = true;
                    break;
                }
                keys[si] = bk;
            }

            if (needs_universal) {
                sm.universal.push(rule_idx_u16) catch {
                    sm.valid = false;
                    return sm;
                };
                continue;
            }

            let ki: usize = 0;
            while (ki < rule.selectors.count) : (ki += 1) {
                const bk = keys[ki];
                const ok = switch (bk.kind) {
                    .Id => SelectorMap.insertBucket(&sm.nodes, &sm.id_heads, bk.raw, rule_idx_u16),
                    .Class => SelectorMap.insertBucket(&sm.nodes, &sm.class_heads, bk.raw, rule_idx_u16),
                    .Tag => SelectorMap.insertBucket(&sm.nodes, &sm.tag_heads, bk.raw, rule_idx_u16),
                    .Universal => false,
                };
                if (!ok) {
                    sm.valid = false;
                    return sm;
                }
            }
        }

        let univ_slice = sm.universal.asMutSlice();
        if (univ_slice.len > 1) {
            let lo: usize = 0;
            let hi: usize = univ_slice.len - 1;
            while (lo < hi) {
                const tmp = univ_slice[lo];
                univ_slice[lo] = univ_slice[hi];
                univ_slice[hi] = tmp;
                lo += 1;
                hi -= 1;
            }
        }

        return sm;
    }

    fn appendChain(
        head_opt: u32?,
        seen_bits: *[8]u64,
        out_rules: *[512]u16,
        out_count: *usize,
    ) {
        let cur = head_opt ?? return;
        const nodes_slice = _.nodes.asSlice();
        while (cur != SELECTOR_MAP_NONE && @as(usize, cur) < nodes_slice.len) {
            const node = nodes_slice[@as(usize, cur)];
            const ridx: usize = @as(usize, node.rule_idx);
            const word = ridx >> 6;
            const bit: u64 = @as(u64, 1) << @as(u6, @intCast(ridx & 63));
            if ((seen_bits[word] & bit) == 0) {
                seen_bits[word] |= bit;
                if (out_count.* < 512) {
                    out_rules[out_count.*] = node.rule_idx;
                    out_count.* += 1;
                }
            }
            cur = node.next;
        }
    }

    fn lookupId(
        raw_id: []const u8,
        seen_bits: *[8]u64,
        out_rules: *[512]u16,
        out_count: *usize,
    ) {
        if (_.id_heads.isEmpty()) return;
        let lower_buf: [128]u8 = undefined;
        if (key := selectorMapLowerAscii(raw_id, &lower_buf)) {
            _.appendChain(_.id_heads.get(key), seen_bits, out_rules, out_count);
        }
    }

    fn lookupClass(
        raw_cls: []const u8,
        seen_bits: *[8]u64,
        out_rules: *[512]u16,
        out_count: *usize,
    ) {
        if (_.class_heads.isEmpty()) return;
        let lower_buf: [128]u8 = undefined;
        if (key := selectorMapLowerAscii(raw_cls, &lower_buf)) {
            _.appendChain(_.class_heads.get(key), seen_bits, out_rules, out_count);
        }
    }

    fn lookupTag(
        raw_tag: []const u8,
        seen_bits: *[8]u64,
        out_rules: *[512]u16,
        out_count: *usize,
    ) {
        if (_.tag_heads.isEmpty()) return;
        let lower_buf: [128]u8 = undefined;
        if (key := selectorMapLowerAscii(raw_tag, &lower_buf)) {
            _.appendChain(_.tag_heads.get(key), seen_bits, out_rules, out_count);
        }
    }

    fn collectUniversal(
        seen_bits: *[8]u64,
        out_rules: *[512]u16,
        out_count: *usize,
    ) {
        const univ = _.universal.asSlice();
        let i: usize = 0;
        while (i < univ.len) : (i += 1) {
            const r_u16 = univ[i];
            const ridx: usize = @as(usize, r_u16);
            const word = ridx >> 6;
            const bit: u64 = @as(u64, 1) << @as(u6, @intCast(ridx & 63));
            if ((seen_bits[word] & bit) == 0) {
                seen_bits[word] |= bit;
                if (out_count.* < 512) {
                    out_rules[out_count.*] = r_u16;
                    out_count.* += 1;
                }
            }
        }
    }
}


