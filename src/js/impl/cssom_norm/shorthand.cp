// src/js/impl/cssom_norm/shorthand.cp
// CSSOM Shorthand Longhand Registry, Expansion, and Serialization.
// Integrates cap:css shorthand.cp (`getCssShorthandLonghands`, `isCssShorthand`,
// `expandCssShorthand`, `serializeCssShorthand`, `CssLonghandList`, `CssLonghandSlice`)
// and keeps only incremental branches for WPT-extended or not-yet-upstreamed shorthands.

import { OwnedBytes, ManagedVec } from "cap:col";
import {
    CssLonghandList,
    CssLonghandSlice,
    getCssShorthandLonghands,
    isCssShorthand,
    expandCssShorthand,
    serializeCssShorthand,
} from "cap:css";

import {
    NormCtx,
    trimCss,
    toLowerAlloc,
    eqlIgnoreCase,
    startsWithIgnoreCase,
    endsWithIgnoreCase,
    containsIgnoreCase,
    indexOfChar,
    isZeroToken,
    isCssWideKw5,
    hasWordPrefixCI,
    dupeStr,
    callIsValidCssValue,
    callIsValidColor,
    joinSlices,
    joinNonEmpty,
    splitCssTokens,
    splitTopLevelComma,
    splitTopLevelSlash,
    parseNumberPrefix,
    parseFullNumber,
    formatJsNumber,
    normZeroPx,
    startsWithNumOrDot,
    isCalcMinMaxClampPrefix,
    hasUnitOutsideUnitlessFuncsNorm,
    isImgFuncPrefix,
} from "./common.cp";

import { canonicalizeCalcToken } from "./math.cp";

import {
    matchShapeFnPrefix,
    isCoordBoxKw,
    normalizePositionTryFallbacks,
} from "./color_shape.cp";

import {
    GridLineRes,
    parseGridLine,
    splitGridSlashParts,
    tokGridTemplate,
    parseGridLanesShorthand,
    serializeGridLanesFromLonghands,
    parseGridTemplateShorthand,
    parseGridShorthand,
    parseContainIntrinsicSize,
    isFontStretchKw,
    parseObliqueAngleDeg,
    parseAndNormalizeFontShorthand,
} from "./grid_font.cp";

import { normalizeCssSpecifiedValue } from "./specified.cp";

// ============================================================================
// Incremental Shorthand Tables (not in cap:css shorthand.cp or WPT superset)
// ============================================================================

const SH_BORDER_TOP_RADIUS: [2][]const u8 = [ "border-top-left-radius", "border-top-right-radius" ];
const SH_BORDER_BOTTOM_RADIUS: [2][]const u8 = [ "border-bottom-left-radius", "border-bottom-right-radius" ];
const SH_BORDER_LEFT_RADIUS: [2][]const u8 = [ "border-top-left-radius", "border-bottom-left-radius" ];
const SH_BORDER_RIGHT_RADIUS: [2][]const u8 = [ "border-top-right-radius", "border-bottom-right-radius" ];
const SH_OFFSET: [5][]const u8 = [ "offset-position", "offset-path", "offset-distance", "offset-rotate", "offset-anchor" ];
const SH_POSITION_TRY: [2][]const u8 = [ "position-try-order", "position-try-fallbacks" ];
const SH_BORDER_IMAGE: [5][]const u8 = [ "border-image-source", "border-image-slice", "border-image-width", "border-image-outset", "border-image-repeat" ];
const SH_TEXT_EMPHASIS: [2][]const u8 = [ "text-emphasis-style", "text-emphasis-color" ];
const SH_TEXT_WRAP: [2][]const u8 = [ "text-wrap-mode", "text-wrap-style" ];
const SH_WHITE_SPACE: [2][]const u8 = [ "white-space-collapse", "text-wrap-mode" ];
const SH_TEXT_SPACING: [2][]const u8 = [ "text-spacing-trim", "text-autospace" ];
const SH_ANIMATION_WPT: [11][]const u8 = [
    "animation-duration", "animation-timing-function", "animation-delay", "animation-iteration-count",
    "animation-direction", "animation-fill-mode", "animation-play-state", "animation-name",
    "animation-timeline", "animation-range-start", "animation-range-end",
];
const SH_ANIMATION_RANGE: [2][]const u8 = [ "animation-range-start", "animation-range-end" ];
const SH_ROW_RULE: [3][]const u8 = [ "row-rule-width", "row-rule-style", "row-rule-color" ];
const SH_RULE: [3][]const u8 = [ "rule-width", "rule-style", "rule-color" ];
const SH_COLUMNS_WPT: [4][]const u8 = [ "column-width", "column-count", "column-height", "column-wrap" ];
const SH_CONTAIN_INTRINSIC_SIZE: [2][]const u8 = [ "contain-intrinsic-width", "contain-intrinsic-height" ];
const SH_GRID_LANES: [4][]const u8 = [ "grid-template-rows", "grid-template-columns", "grid-template-areas", "grid-lanes-direction" ];
const SH_FONT_VARIANT: [7][]const u8 = [
    "font-variant-ligatures", "font-variant-caps", "font-variant-alternates",
    "font-variant-numeric", "font-variant-east-asian", "font-variant-position", "font-variant-emoji",
];
const SH_MASK_WPT: [13][]const u8 = [
    "mask-image", "mask-position", "mask-size", "mask-repeat", "mask-origin", "mask-clip",
    "mask-composite", "mask-mode", "mask-border-source", "mask-border-slice",
    "mask-border-width", "mask-border-outset", "mask-border-repeat",
];

/// Returns longhands for any CSS shorthand, delegating standard shorthands to `cap:css` `getCssShorthandLonghands`.
pub fn getShorthandLonghands(key: []const u8): ([]const []const u8)? {
    // WPT supersets (more longhands than cap:css shorthand.cp baseline)
    if (std.mem.eql(u8, key, "animation")) return SH_ANIMATION_WPT[0..];
    if (std.mem.eql(u8, key, "columns")) return SH_COLUMNS_WPT[0..];
    if (std.mem.eql(u8, key, "mask")) return SH_MASK_WPT[0..];
    // Shorthands not yet in cap:css shorthand.cp
    if (std.mem.eql(u8, key, "border-top-radius") || std.mem.eql(u8, key, "border-block-start-radius")) return SH_BORDER_TOP_RADIUS[0..];
    if (std.mem.eql(u8, key, "border-bottom-radius") || std.mem.eql(u8, key, "border-block-end-radius")) return SH_BORDER_BOTTOM_RADIUS[0..];
    if (std.mem.eql(u8, key, "border-left-radius") || std.mem.eql(u8, key, "border-inline-start-radius")) return SH_BORDER_LEFT_RADIUS[0..];
    if (std.mem.eql(u8, key, "border-right-radius") || std.mem.eql(u8, key, "border-inline-end-radius")) return SH_BORDER_RIGHT_RADIUS[0..];
    if (std.mem.eql(u8, key, "offset")) return SH_OFFSET[0..];
    if (std.mem.eql(u8, key, "position-try")) return SH_POSITION_TRY[0..];
    if (std.mem.eql(u8, key, "border-image")) return SH_BORDER_IMAGE[0..];
    if (std.mem.eql(u8, key, "text-emphasis")) return SH_TEXT_EMPHASIS[0..];
    if (std.mem.eql(u8, key, "text-wrap")) return SH_TEXT_WRAP[0..];
    if (std.mem.eql(u8, key, "white-space")) return SH_WHITE_SPACE[0..];
    if (std.mem.eql(u8, key, "text-spacing")) return SH_TEXT_SPACING[0..];
    if (std.mem.eql(u8, key, "animation-range")) return SH_ANIMATION_RANGE[0..];
    if (std.mem.eql(u8, key, "row-rule")) return SH_ROW_RULE[0..];
    if (std.mem.eql(u8, key, "rule")) return SH_RULE[0..];
    if (std.mem.eql(u8, key, "contain-intrinsic-size")) return SH_CONTAIN_INTRINSIC_SIZE[0..];
    if (std.mem.eql(u8, key, "grid-lanes")) return SH_GRID_LANES[0..];
    if (std.mem.eql(u8, key, "font-variant")) return SH_FONT_VARIANT[0..];
    // Delegate all 42+ standard CSS shorthands to `cap:css`
    if (isCssShorthand(key)) {
        const base = getCssShorthandLonghands(key);
        if (base.len > 0) return base;
    }
    return null;
}

const ALL_EXPAND_LONGHANDS: [447][]const u8 = [
    "accent-color", "align-content", "align-items", "align-self", "alignment-baseline", "anchor-scope",
    "animation-composition", "animation-delay", "animation-direction", "anchor-name", "animation-duration",
    "animation-fill-mode", "animation-iteration-count", "animation-name", "animation-play-state",
    "animation-range-end", "animation-range-start", "animation-timeline", "animation-timing-function",
    "appearance", "aspect-ratio", "backdrop-filter", "backface-visibility", "background-attachment",
    "background-blend-mode", "background-clip", "background-color", "background-image", "background-origin",
    "background-position", "background-position-x", "background-position-y", "background-repeat", "background-size",
    "base-palette", "baseline-shift", "block-ellipsis", "block-size", "bookmark-level", "bookmark-state",
    "border-block-end-color", "border-block-end-style", "border-block-end-width",
    "border-block-start-color", "border-block-start-style", "border-block-start-width",
    "border-bottom-color", "border-bottom-left-radius", "border-bottom-right-radius", "border-bottom-style", "border-bottom-width",
    "border-clip", "border-collapse", "border-end-end-radius", "border-end-start-radius",
    "border-image-outset", "border-image-repeat", "border-image-slice", "border-image-source", "border-image-width",
    "border-inline-end-color", "border-inline-end-style", "border-inline-end-width",
    "border-inline-start-color", "border-inline-start-style", "border-inline-start-width",
    "border-left-color", "border-left-style", "border-left-width",
    "border-right-color", "border-right-style", "border-right-width",
    "border-shape", "border-spacing", "border-start-end-radius", "border-start-start-radius",
    "border-top-color", "border-top-left-radius", "border-top-right-radius", "border-top-style", "border-top-width",
    "bottom", "box-decoration-break", "box-shadow", "box-shadow-blur", "box-shadow-color", "box-shadow-offset",
    "box-shadow-position", "box-shadow-spread", "box-sizing", "break-after", "break-before", "break-inside",
    "caption-side", "caret-color", "caret-shape", "dynamic-range-limit", "math-depth", "math-style",
    "clear", "clip", "clip-path", "clip-rule", "color", "color-adjust", "color-interpolation-filters", "color-scheme",
    "column-count", "column-fill", "column-gap", "column-height", "column-rule-color", "column-rule-style", "column-rule-width",
    "column-span", "column-width", "column-wrap", "contain", "contain-intrinsic-block-size", "contain-intrinsic-height",
    "contain-intrinsic-inline-size", "contain-intrinsic-width", "container-name", "container-type", "content",
    "content-visibility", "continue", "counter-increment", "counter-reset", "counter-set", "cursor", "display",
    "dominant-baseline", "empty-cells", "field-sizing", "filter", "flex-basis", "flex-direction", "flood-color", "flood-opacity",
    "flex-grow", "flex-shrink", "flex-wrap", "float", "flow-tolerance", "font-family", "font-feature-settings",
    "font-kerning", "font-language-override", "font-optical-sizing", "font-palette", "font-size", "font-size-adjust",
    "font-stretch", "font-style", "font-synthesis", "font-synthesis-position", "font-synthesis-small-caps",
    "font-synthesis-style", "font-synthesis-weight", "font-variant-alternates", "font-variant-caps",
    "font-variant-east-asian", "font-variant-emoji", "font-variant-ligatures", "font-variant-numeric",
    "font-variant-position", "font-variation-settings", "font-weight", "font-width", "font-display", "forced-color-adjust", "print-color-adjust",
    "grid-auto-columns", "grid-auto-flow", "grid-auto-rows", "grid-column-end", "grid-column-start",
    "grid-row-end", "grid-row-start", "grid-lanes-direction", "grid-lanes-pack", "grid-template-areas",
    "grid-template-columns", "grid-template-rows", "hanging-punctuation", "height", "hyphenate-character",
    "hyphenate-limit-chars", "hyphens", "image-orientation", "image-rendering", "image-resolution", "initial-letter",
    "inline-size", "inset-block-end", "inset-block-start", "inset-inline-end", "inset-inline-start", "interactivity", "interest-delay-end", "interest-delay-start", "interpolate-size",
    "isolation", "justify-content", "justify-items", "justify-self", "left", "letter-spacing", "lighting-color",
    "line-break", "line-clamp", "line-height", "list-style-image", "list-style-position", "list-style-type",
    "margin-block-end", "margin-block-start", "margin-bottom", "margin-inline-end", "margin-inline-start",
    "margin-left", "margin-right", "margin-top", "margin-trim", "mask-border-mode", "mask-border-outset",
    "mask-border-repeat", "mask-border-slice", "mask-border-source", "mask-border-width", "mask-clip",
    "mask-composite", "mask-image", "mask-mode", "mask-origin", "mask-position", "mask-repeat", "mask-size",
    "mask-type", "max-lines", "nav-down", "nav-left", "nav-right", "nav-up", "max-block-size", "max-height",
    "max-inline-size", "max-width", "min-block-size", "min-height", "min-inline-size", "min-width", "mix-blend-mode",
    "object-fit", "object-view-box", "object-position", "offset-anchor", "offset-distance", "offset-path",
    "offset-position", "offset-rotate", "opacity", "order", "orphans", "outline-color", "outline-offset",
    "outline-style", "outline-width", "overflow-anchor", "overflow-block", "overflow-clip-margin", "overflow-inline",
    "overflow-wrap", "overflow-x", "overflow-y", "overlay", "overscroll-behavior-block", "overscroll-behavior-inline",
    "overscroll-behavior-x", "overscroll-behavior-y", "override-colors", "padding-block-end", "padding-block-start",
    "padding-bottom", "padding-inline-end", "padding-inline-start", "padding-left", "padding-right", "padding-top",
    "page", "page-break-after", "page-break-before", "page-break-inside", "paint-order", "perspective",
    "perspective-origin", "pointer-events", "position", "position-anchor", "position-try-fallbacks", "position-try-order",
    "position-visibility", "quotes", "reading-flow", "reading-order", "resize", "right", "rotate", "row-gap",
    "row-rule-color", "row-rule-style", "row-rule-width", "ruby-align", "ruby-merge", "ruby-overhang", "ruby-position",
    "rule-color", "rule-style", "rule-width", "scale", "scroll-behavior", "scroll-margin-block-end",
    "scroll-margin-block-start", "scroll-margin-bottom", "scroll-margin-inline-end", "scroll-margin-inline-start",
    "scroll-margin-left", "scroll-margin-right", "scroll-margin-top", "scroll-padding-block-end",
    "scroll-padding-block-start", "scroll-padding-bottom", "scroll-padding-inline-end", "scroll-padding-inline-start",
    "scroll-padding-left", "scroll-padding-right", "scroll-initial-target", "scroll-axis-lock", "scroll-marker-group",
    "scroll-target-group", "scroll-padding-top", "scroll-snap-align", "scroll-snap-stop", "scroll-snap-type",
    "scrollbar-color", "scrollbar-gutter", "scrollbar-width", "shape-image-threshold", "shape-margin", "shape-outside",
    "size", "tab-size", "table-layout", "text-align", "text-align-all", "text-align-last", "text-autospace",
    "text-combine-upright", "text-box-edge", "text-decoration-color", "text-decoration-inset", "text-decoration-line",
    "text-decoration-skip-ink", "text-decoration-skip-spaces", "text-decoration-style", "text-decoration-thickness",
    "text-emphasis-color", "text-emphasis-position", "text-emphasis-style", "text-fit", "text-group-align",
    "text-indent", "text-justify", "text-orientation", "text-overflow", "text-rendering", "text-shadow",
    "text-spacing-trim", "text-transform", "text-underline-offset", "text-underline-position", "text-wrap-mode",
    "text-wrap-style", "top", "touch-action", "transform", "transform-box", "transform-origin", "transform-style",
    "transition-behavior", "transition-delay", "transition-duration", "transition-property", "transition-timing-function",
    "translate", "unicode-range", "user-select", "vertical-align", "view-transition-class", "view-transition-group",
    "view-transition-name", "visibility", "white-space-collapse", "widows", "width", "will-change", "word-break",
    "word-space-transform", "word-spacing", "writing-mode", "z-index", "zoom", "text-size-adjust", "text-box-trim",
    "cx", "cy", "x", "y", "r", "rx", "ry", "d", "fill", "fill-opacity", "fill-rule", "stroke", "stroke-dasharray",
    "stroke-dashoffset", "stroke-linecap", "stroke-linejoin", "stroke-miterlimit", "stroke-opacity", "stroke-width",
    "color-interpolation", "glyph-orientation-vertical", "kerning", "marker", "marker-start", "marker-mid", "marker-end", "shape-rendering", "stop-color",
    "stop-opacity", "text-anchor", "vector-effect", "position-area",
];

fn addKvPair(alloc: std.mem.Allocator, lst: *ManagedVec<[2][]const u8>, k: []const u8, v: []const u8) {
    * = alloc;
    const pair: [2][]const u8 = [ k, v ];
    lst.push(pair) catch {};
}

/// Delegates expansion to `cap:css` `expandCssShorthand` and copies pairs into `list`.
fn delegateCapExpand(alloc: std.mem.Allocator, key: []const u8, norm_v: []const u8, list: *ManagedVec<[2][]const u8>): bool {
    let lh_list = CssLonghandList.init(alloc);
    const ok = expandCssShorthand(alloc, key, norm_v, &lh_list) catch return false;
    if (!ok) return false;
    let i: usize = 0;
    while (i < lh_list.count()) : (i += 1) {
        if (sl := lh_list.sliceAt(i)) {
            addKvPair(alloc, list, dupeStr(alloc, sl.prop), dupeStr(alloc, sl.val));
        }
    }
    return true;
}

/// Delegates reverse-serialization to `cap:css` `serializeCssShorthand`.
fn delegateCapSerialize(alloc: std.mem.Allocator, key: []const u8, props: []const []const u8, vals: []const []const u8): ([]const u8)? {
    if (props.len != vals.len) return null;
    let slices = ManagedVec<CssLonghandSlice>.init(alloc);
    let i: usize = 0;
    while (i < props.len) : (i += 1) {
        slices.push(CssLonghandSlice{ prop: props[i], val: vals[i] }) catch return null;
    }
    const res_opt = serializeCssShorthand(alloc, key, slices.items) catch return null;
    if (res := res_opt) {
        return dupeStr(alloc, res.asSlice());
    }
    return null;
}

// ============================================================================
// Mask & Background Layer Parsers (for mask-border-* & border-area WPT support)
// ============================================================================

struct MaskLayer {
    img: []const u8,
    pos: []const u8,
    size: []const u8,
    rep: []const u8,
    origin: []const u8,
    clip: []const u8,
    comp: []const u8,
    mode: []const u8,
}

struct BgLayer {
    img: []const u8,
    pos: []const u8,
    size: []const u8,
    rep: []const u8,
    att: []const u8,
    origin: []const u8,
    clip: []const u8,
    color: []const u8,
}

fn isMaskPosTok(nc: NormCtx, t: []const u8): bool {
    return eqlIgnoreCase(t, "left") || eqlIgnoreCase(t, "center") || eqlIgnoreCase(t, "right") ||
        eqlIgnoreCase(t, "top") || eqlIgnoreCase(t, "bottom") || callIsValidCssValue(nc, "left", t);
}

fn isMaskGeo(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "content-box") || std.mem.eql(u8, tl, "padding-box") || std.mem.eql(u8, tl, "border-box") ||
        std.mem.eql(u8, tl, "fill-box") || std.mem.eql(u8, tl, "stroke-box") || std.mem.eql(u8, tl, "view-box");
}

fn isRep2Kw(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "repeat") || std.mem.eql(u8, tl, "space") || std.mem.eql(u8, tl, "round") || std.mem.eql(u8, tl, "no-repeat");
}

fn isMaskComp(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "add") || std.mem.eql(u8, tl, "subtract") || std.mem.eql(u8, tl, "intersect") || std.mem.eql(u8, tl, "exclude");
}

fn isMaskMode(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "alpha") || std.mem.eql(u8, tl, "luminance") || std.mem.eql(u8, tl, "match-source");
}

struct MaskParseState {
    st: MaskLayer,
    seen_img: bool,
    seen_pos: bool,
    seen_rep: bool,
    box_cnt: i32,
    seen_geo: bool,
    seen_no_clip: bool,
    seen_comp: bool,
    seen_mode: bool,
}

fn parseMaskLayerTokens(nc: NormCtx, toks: []const []const u8, start_idx: usize, ps: *MaskParseState): bool {
    let ti = start_idx;
    while (ti < toks.len) : (ti += 1) {
        const t = toks[ti];
        const tl = toLowerAlloc(nc.alloc, t);
        if (std.mem.eql(u8, tl, "none") || isImgFuncPrefix(t)) {
            if (ps.seen_img) return false;
            ps.seen_img = true;
            ps.st.img = if (std.mem.eql(u8, tl, "none")) "none" else normalizeCssSpecifiedValue(nc, "mask-image", t);
        } else if (std.mem.eql(u8, tl, "repeat-x") || std.mem.eql(u8, tl, "repeat-y")) {
            if (ps.seen_rep) return false;
            ps.seen_rep = true;
            ps.st.rep = tl;
        } else if (isRep2Kw(tl)) {
            if (ps.seen_rep) return false;
            ps.seen_rep = true;
            if (ti + 1 < toks.len && isRep2Kw(toLowerAlloc(nc.alloc, toks[ti + 1]))) {
                ti += 1;
                const r1 = toLowerAlloc(nc.alloc, toks[ti]);
                if (std.mem.eql(u8, tl, "repeat") && std.mem.eql(u8, r1, "no-repeat")) ps.st.rep = "repeat-x"
                else if (std.mem.eql(u8, tl, "no-repeat") && std.mem.eql(u8, r1, "repeat")) ps.st.rep = "repeat-y"
                else if (std.mem.eql(u8, tl, r1)) ps.st.rep = tl
                else ps.st.rep = std.fmt.allocPrint(nc.alloc, "{s} {s}", .{ tl, r1 }) catch tl;
            } else {
                ps.st.rep = tl;
            }
        } else if (isMaskGeo(tl)) {
            if (ps.box_cnt >= 2) return false;
            if (!ps.seen_geo) {
                ps.st.origin = tl;
                if (!ps.seen_no_clip) ps.st.clip = tl;
                ps.seen_geo = true;
            } else {
                ps.st.clip = tl;
            }
            ps.box_cnt += 1;
        } else if (std.mem.eql(u8, tl, "no-clip")) {
            if (ps.seen_no_clip || ps.box_cnt >= 2) return false;
            ps.seen_no_clip = true;
            ps.st.clip = "no-clip";
            ps.box_cnt += 1;
        } else if (isMaskComp(tl)) {
            if (ps.seen_comp) return false;
            ps.seen_comp = true;
            ps.st.comp = tl;
        } else if (isMaskMode(tl)) {
            if (ps.seen_mode) return false;
            ps.seen_mode = true;
            ps.st.mode = tl;
        } else if (isMaskPosTok(nc, t)) {
            if (ps.seen_pos) return false;
            let p_toks = ManagedVec<[]const u8>.init(nc.alloc);
            p_toks.push(t) catch {};
            while (ti + 1 < toks.len && isMaskPosTok(nc, toks[ti + 1])) {
                ti += 1;
                p_toks.push(toks[ti]) catch {};
            }
            const p_str = joinSlices(nc.alloc, p_toks.items, " ");
            if (!callIsValidCssValue(nc, "mask-position", p_str)) return false;
            ps.seen_pos = true;
            ps.st.pos = normalizeCssSpecifiedValue(nc, "mask-position", p_str);
        } else {
            return false;
        }
    }
    return true;
}

fn parseMaskLayers(nctx: NormCtx, raw: []const u8, out: *ManagedVec<MaskLayer>): bool {
    let s = trimCss(raw);
    if (s.len == 0) return false;
    {
        let pd: i32 = 0;
        let pq: u8 = 0;
        let pi: usize = 0;
        while (pi < s.len) : (pi += 1) {
            const ch = s[pi];
            if (pq != 0) {
                if (ch == '\\' && pi + 1 < s.len) { pi += 1; continue; }
                if (ch == pq) pq = 0;
                continue;
            }
            if (ch == '"' || ch == '\'') { pq = ch; continue; }
            if (ch == '(') pd += 1
            else if (ch == ')' && pd > 0) pd -= 1;
        }
        if (pd > 0) {
            let buf = OwnedBytes.init(nctx.alloc);
            buf.appendSlice(s) catch {};
            let k: i32 = 0;
            while (k < pd) : (k += 1) buf.appendByte(')') catch {};
            s = buf.toOwnedSlice() catch "";
        }
    }
    const layers = splitTopLevelComma(nctx.alloc, s);
    if (layers.len == 0) return false;

    for (layer_raw of layers) {
        const layer = trimCss(layer_raw);
        if (layer.len == 0) return false;
        const slashes = splitTopLevelSlash(nctx.alloc, layer);
        if (slashes.len > 2) return false;
        let ps = MaskParseState{
            st: MaskLayer{
                img: "none", pos: "0% 0%", size: "auto", rep: "repeat",
                origin: "border-box", clip: "border-box", comp: "add", mode: "match-source",
            },
            seen_img: false, seen_pos: false, seen_rep: false,
            box_cnt: 0, seen_geo: false, seen_no_clip: false, seen_comp: false, seen_mode: false,
        };

        if (slashes.len == 1) {
            if (!parseMaskLayerTokens(nctx, splitCssTokens(nctx.alloc, slashes[0]), 0, &ps)) return false;
        } else {
            const left_toks = splitCssTokens(nctx.alloc, slashes[0]);
            const right_toks = splitCssTokens(nctx.alloc, slashes[1]);
            if (left_toks.len == 0 || right_toks.len == 0) return false;
            const pos_end = left_toks.len;
            let pos_start = pos_end;
            while (pos_start > 0 && isMaskPosTok(nctx, left_toks[pos_start - 1])) : (pos_start -= 1) {}
            if (pos_start == pos_end) return false;
            const p_str = joinSlices(nctx.alloc, left_toks[pos_start..pos_end], " ");
            if (!callIsValidCssValue(nctx, "mask-position", p_str)) return false;
            ps.seen_pos = true;
            ps.st.pos = normalizeCssSpecifiedValue(nctx, "mask-position", p_str);
            if (!parseMaskLayerTokens(nctx, left_toks[0..pos_start], 0, &ps)) return false;

            const sz0 = toLowerAlloc(nctx.alloc, right_toks[0]);
            let sz_used: usize = 0;
            if (std.mem.eql(u8, sz0, "cover") || std.mem.eql(u8, sz0, "contain")) {
                sz_used = 1;
                ps.st.size = sz0;
            } else if (std.mem.eql(u8, sz0, "auto") || callIsValidCssValue(nctx, "mask-size", right_toks[0])) {
                sz_used = 1;
                const s0 = if (std.mem.eql(u8, sz0, "auto")) "auto" else normZeroPx(right_toks[0]);
                if (right_toks.len >= 2 && (eqlIgnoreCase(right_toks[1], "auto") || callIsValidCssValue(nctx, "mask-size", right_toks[1]))) {
                    sz_used = 2;
                    const s1 = if (eqlIgnoreCase(right_toks[1], "auto")) "auto" else normZeroPx(right_toks[1]);
                    ps.st.size = if (std.mem.eql(u8, s0, "auto") && std.mem.eql(u8, s1, "auto")) "auto"
                        else std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ s0, s1 }) catch s0;
                } else {
                    ps.st.size = if (std.mem.eql(u8, s0, "auto")) "auto" else std.fmt.allocPrint(nctx.alloc, "{s} auto", .{ s0 }) catch s0;
                }
            } else {
                return false;
            }
            if (!parseMaskLayerTokens(nctx, right_toks, sz_used, &ps)) return false;
        }
        out.push(ps.st) catch {};
    }
    return true;
}

fn isBgPosTok(nc: NormCtx, t: []const u8): bool {
    if (eqlIgnoreCase(t, "left") || eqlIgnoreCase(t, "center") || eqlIgnoreCase(t, "right") ||
        eqlIgnoreCase(t, "top") || eqlIgnoreCase(t, "bottom")) return true;
    return !eqlIgnoreCase(t, "auto") && callIsValidCssValue(nc, "margin-top", t);
}

fn isBgSizeLenPct(nc: NormCtx, t: []const u8): bool {
    if (eqlIgnoreCase(t, "auto") || eqlIgnoreCase(t, "cover") || eqlIgnoreCase(t, "contain")) return false;
    if (t.len > 0 && t[0] == '-') return false;
    return callIsValidCssValue(nc, "padding-top", t);
}

fn isBgBox(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "border-box") || std.mem.eql(u8, tl, "padding-box") || std.mem.eql(u8, tl, "content-box");
}

fn isBgAtt(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "scroll") || std.mem.eql(u8, tl, "fixed") || std.mem.eql(u8, tl, "local");
}

struct BgParseState {
    st: BgLayer,
    seen_img: bool,
    seen_pos: bool,
    seen_rep: bool,
    seen_att: bool,
    seen_col: bool,
    box_cnt: i32,
}

fn parseBgLayerTokens(nc: NormCtx, toks: []const []const u8, start_idx: usize, layer_idx: usize, total_layers: usize, ps: *BgParseState): bool {
    let i = start_idx;
    while (i < toks.len) : (i += 1) {
        const t = toks[i];
        const tl = toLowerAlloc(nc.alloc, t);
        if (isBgBox(tl)) {
            if (ps.box_cnt == 0) { ps.st.origin = tl; ps.st.clip = tl; ps.box_cnt = 1; }
            else if (ps.box_cnt == 1) {
                if (std.mem.eql(u8, ps.st.clip, "border-area") || std.mem.eql(u8, ps.st.clip, "text") || std.mem.eql(u8, ps.st.clip, "border-area text")) ps.st.origin = tl
                else ps.st.clip = tl;
                ps.box_cnt = 2;
            } else return false;
        } else if (std.mem.eql(u8, tl, "border-area") || std.mem.eql(u8, tl, "text")) {
            if (ps.box_cnt == 0) { ps.st.origin = "border-box"; ps.st.clip = tl; ps.box_cnt = 1; }
            else if (ps.box_cnt == 1) {
                if ((std.mem.eql(u8, ps.st.clip, "border-area") && std.mem.eql(u8, tl, "text")) || (std.mem.eql(u8, ps.st.clip, "text") && std.mem.eql(u8, tl, "border-area"))) {
                    ps.st.clip = "border-area text"; ps.box_cnt = 2;
                } else if (!std.mem.eql(u8, ps.st.clip, "border-area") && !std.mem.eql(u8, ps.st.clip, "text") && !std.mem.eql(u8, ps.st.clip, "border-area text")) {
                    ps.st.clip = tl; ps.box_cnt = 2;
                } else return false;
            } else if (ps.box_cnt == 2 && std.mem.eql(u8, ps.st.clip, "border-area") && std.mem.eql(u8, tl, "text")) {
                ps.st.clip = "border-area text";
            } else return false;
        } else if (isBgAtt(tl)) {
            if (ps.seen_att) return false;
            ps.seen_att = true; ps.st.att = tl;
        } else if (std.mem.eql(u8, tl, "repeat-x") || std.mem.eql(u8, tl, "repeat-y")) {
            if (ps.seen_rep) return false;
            ps.seen_rep = true; ps.st.rep = tl;
        } else if (isRep2Kw(tl)) {
            if (ps.seen_rep) return false;
            ps.seen_rep = true;
            if (i + 1 < toks.len && isRep2Kw(toLowerAlloc(nc.alloc, toks[i + 1]))) {
                i += 1;
                const pair = std.fmt.allocPrint(nc.alloc, "{s} {s}", .{ tl, toLowerAlloc(nc.alloc, toks[i]) }) catch tl;
                ps.st.rep = normalizeCssSpecifiedValue(nc, "background-repeat", pair);
            } else {
                ps.st.rep = tl;
            }
        } else if (eqlIgnoreCase(t, "none") || isImgFuncPrefix(t)) {
            if (ps.seen_img) return false;
            ps.seen_img = true; ps.st.img = normalizeCssSpecifiedValue(nc, "background-image", t);
        } else if (isBgPosTok(nc, t)) {
            if (ps.seen_pos) return false;
            ps.seen_pos = true;
            let p_toks = ManagedVec<[]const u8>.init(nc.alloc);
            p_toks.push(t) catch {};
            while (p_toks.items.len < 4 && i + 1 < toks.len && isBgPosTok(nc, toks[i + 1])) {
                i += 1;
                p_toks.push(toks[i]) catch {};
            }
            const p_str = joinSlices(nc.alloc, p_toks.items, " ");
            if (!callIsValidCssValue(nc, "background-position", p_str)) return false;
            ps.st.pos = normalizeCssSpecifiedValue(nc, "background-position", p_str);
        } else if (callIsValidColor(nc, t)) {
            if (layer_idx + 1 < total_layers || ps.seen_col) return false;
            ps.seen_col = true;
            ps.st.color = t;
        } else {
            return false;
        }
    }
    return true;
}

fn parseBackgroundLayers(nctx: NormCtx, raw: []const u8, out: *ManagedVec<BgLayer>): bool {
    const layers = splitTopLevelComma(nctx.alloc, trimCss(raw));
    if (layers.len == 0) return false;

    let li: usize = 0;
    while (li < layers.len) : (li += 1) {
        const layer = trimCss(layers[li]);
        if (layer.len == 0) return false;
        const slashes = splitTopLevelSlash(nctx.alloc, layer);
        if (slashes.len > 2) return false;
        let ps = BgParseState{
            st: BgLayer{
                img: "none", pos: "0% 0%", size: "auto", rep: "repeat", att: "scroll",
                origin: "padding-box", clip: "border-box", color: "transparent",
            },
            seen_img: false, seen_pos: false, seen_rep: false, seen_att: false, seen_col: false, box_cnt: 0,
        };

        if (slashes.len == 1) {
            if (!parseBgLayerTokens(nctx, splitCssTokens(nctx.alloc, slashes[0]), 0, li, layers.len, &ps)) return false;
        } else {
            const left_toks = splitCssTokens(nctx.alloc, slashes[0]);
            const right_toks = splitCssTokens(nctx.alloc, slashes[1]);
            if (left_toks.len == 0 || right_toks.len == 0) return false;
            const pos_end = left_toks.len;
            let pos_start = pos_end;
            while (pos_start > 0 && isBgPosTok(nctx, left_toks[pos_start - 1])) : (pos_start -= 1) {}
            if (pos_start == pos_end) return false;
            const p_str = joinSlices(nctx.alloc, left_toks[pos_start..pos_end], " ");
            if (!callIsValidCssValue(nctx, "background-position", p_str)) return false;
            ps.seen_pos = true;
            ps.st.pos = normalizeCssSpecifiedValue(nctx, "background-position", p_str);
            if (!parseBgLayerTokens(nctx, left_toks[0..pos_start], 0, li, layers.len, &ps)) return false;

            const sz0 = toLowerAlloc(nctx.alloc, right_toks[0]);
            let sz_used: usize = 0;
            if (std.mem.eql(u8, sz0, "cover") || std.mem.eql(u8, sz0, "contain")) {
                sz_used = 1;
                ps.st.size = sz0;
            } else if (std.mem.eql(u8, sz0, "auto") || isBgSizeLenPct(nctx, right_toks[0])) {
                sz_used = 1;
                const s0 = if (std.mem.eql(u8, sz0, "auto")) "auto" else normZeroPx(right_toks[0]);
                if (right_toks.len >= 2 && (eqlIgnoreCase(right_toks[1], "auto") || isBgSizeLenPct(nctx, right_toks[1]))) {
                    sz_used = 2;
                    const s1 = if (eqlIgnoreCase(right_toks[1], "auto")) "auto" else normZeroPx(right_toks[1]);
                    ps.st.size = if (std.mem.eql(u8, s0, "auto") && std.mem.eql(u8, s1, "auto")) "auto"
                        else std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ s0, s1 }) catch s0;
                } else {
                    ps.st.size = if (std.mem.eql(u8, s0, "auto")) "auto" else std.fmt.allocPrint(nctx.alloc, "{s} auto", .{ s0 }) catch s0;
                }
            } else {
                return false;
            }
            if (!parseBgLayerTokens(nctx, right_toks, sz_used, li, layers.len, &ps)) return false;
        }
        out.push(ps.st) catch {};
    }
    return true;
}

// ============================================================================
// Shorthand Expansion (delegates standard shorthands to cap:css shorthand.cp)
// ============================================================================

fn isBorderImageRepKw(t: []const u8): bool {
    return eqlIgnoreCase(t, "stretch") || eqlIgnoreCase(t, "repeat") || eqlIgnoreCase(t, "round") || eqlIgnoreCase(t, "space");
}

fn exp2Radius(alloc: std.mem.Allocator, str: []const u8): ([2][]const u8)? {
    const p = splitCssTokens(alloc, trimCss(str));
    if (p.len == 1) { const r: [2][]const u8 = [ p[0], p[0] ]; return r; }
    if (p.len == 2) { const r: [2][]const u8 = [ p[0], p[1] ]; return r; }
    return null;
}

fn isAnimRangeName(tl: []const u8): bool {
    return std.mem.eql(u8, tl, "cover") || std.mem.eql(u8, tl, "contain") || std.mem.eql(u8, tl, "entry") ||
        std.mem.eql(u8, tl, "exit") || std.mem.eql(u8, tl, "entry-crossing") || std.mem.eql(u8, tl, "exit-crossing");
}

fn takeAnimRangeTok(alloc: std.mem.Allocator, tks: []const []const u8, p_idx: *usize): ([]const u8)? {
    if (p_idx.* >= tks.len) return null;
    const t0_idx = p_idx.*;
    p_idx.* += 1;
    if (isAnimRangeName(toLowerAlloc(alloc, tks[t0_idx]))) {
        if (p_idx.* < tks.len && !isAnimRangeName(toLowerAlloc(alloc, tks[p_idx.*])) && !eqlIgnoreCase(tks[p_idx.*], "normal")) {
            const t2_idx = p_idx.*;
            p_idx.* += 1;
            return std.fmt.allocPrint(alloc, "{s} {s}", .{ tks[t0_idx], tks[t2_idx] }) catch tks[t0_idx];
        }
    }
    return tks[t0_idx];
}

fn isDirectCapExpandShorthand(key: []const u8): bool {
    return std.mem.eql(u8, key, "margin") || std.mem.eql(u8, key, "padding") || std.mem.eql(u8, key, "inset") ||
        std.mem.eql(u8, key, "scroll-margin") || std.mem.eql(u8, key, "scroll-padding") ||
        std.mem.eql(u8, key, "margin-block") || std.mem.eql(u8, key, "margin-inline") ||
        std.mem.eql(u8, key, "padding-block") || std.mem.eql(u8, key, "padding-inline") ||
        std.mem.eql(u8, key, "inset-block") || std.mem.eql(u8, key, "inset-inline") ||
        std.mem.eql(u8, key, "scroll-margin-block") || std.mem.eql(u8, key, "scroll-margin-inline") ||
        std.mem.eql(u8, key, "scroll-padding-block") || std.mem.eql(u8, key, "scroll-padding-inline") ||
        std.mem.eql(u8, key, "border-block-width") || std.mem.eql(u8, key, "border-block-style") || std.mem.eql(u8, key, "border-block-color") ||
        std.mem.eql(u8, key, "border-inline-width") || std.mem.eql(u8, key, "border-inline-style") || std.mem.eql(u8, key, "border-inline-color") ||
        std.mem.eql(u8, key, "border-radius") || std.mem.eql(u8, key, "overflow") || std.mem.eql(u8, key, "overscroll-behavior") ||
        std.mem.eql(u8, key, "flex-flow") || std.mem.eql(u8, key, "place-content") || std.mem.eql(u8, key, "place-items") ||
        std.mem.eql(u8, key, "place-self") || std.mem.eql(u8, key, "transition") || std.mem.eql(u8, key, "container") ||
        std.mem.eql(u8, key, "text-decoration");
}

fn isBorderLikeShorthand(key: []const u8): bool {
    return std.mem.eql(u8, key, "border") ||
        std.mem.eql(u8, key, "border-top") || std.mem.eql(u8, key, "border-right") ||
        std.mem.eql(u8, key, "border-bottom") || std.mem.eql(u8, key, "border-left") ||
        std.mem.eql(u8, key, "border-block") || std.mem.eql(u8, key, "border-inline") ||
        std.mem.eql(u8, key, "border-block-start") || std.mem.eql(u8, key, "border-block-end") ||
        std.mem.eql(u8, key, "border-inline-start") || std.mem.eql(u8, key, "border-inline-end") ||
        std.mem.eql(u8, key, "column-rule");
}

fn expandBorderLikeFallback(nctx: NormCtx, key: []const u8, norm_v: []const u8, list: *ManagedVec<[2][]const u8>): bool {
    const p = splitCssTokens(nctx.alloc, norm_v);
    const is_outline = std.mem.eql(u8, key, "outline");
    let w: []const u8 = "medium";
    let st: []const u8 = "none";
    let c: []const u8 = if (is_outline) "invert" else "currentcolor";
    for (t of p) {
        const tl = toLowerAlloc(nctx.alloc, t);
        const is_st_kw = std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "hidden") || std.mem.eql(u8, tl, "dotted") ||
            std.mem.eql(u8, tl, "dashed") || std.mem.eql(u8, tl, "solid") || std.mem.eql(u8, tl, "double") ||
            std.mem.eql(u8, tl, "groove") || std.mem.eql(u8, tl, "ridge") || std.mem.eql(u8, tl, "inset") ||
            std.mem.eql(u8, tl, "outset") || (is_outline && std.mem.eql(u8, tl, "auto"));
        if (is_st_kw) {
            st = tl;
        } else if (std.mem.eql(u8, tl, "thin") || std.mem.eql(u8, tl, "medium") || std.mem.eql(u8, tl, "thick") ||
            std.mem.eql(u8, tl, "hairline") || startsWithNumOrDot(tl) || isCalcMinMaxClampPrefix(tl)) {
            w = if (isZeroToken(tl)) "0px" else if (isCalcMinMaxClampPrefix(t)) canonicalizeCalcToken(nctx.alloc, t) else t;
        } else {
            c = if (is_outline && std.mem.eql(u8, tl, "invert")) "invert" else t;
        }
    }
    if (std.mem.eql(u8, key, "border")) {
        const sides: [4][]const u8 = [ "top", "right", "bottom", "left" ];
        for (sd of sides) {
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-{s}-width", .{ sd }) catch "", w);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-{s}-style", .{ sd }) catch "", st);
            addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "border-{s}-color", .{ sd }) catch "", c);
        }
        addKvPair(nctx.alloc, list, "border-image-source", "none");
        addKvPair(nctx.alloc, list, "border-image-slice", "100%");
        addKvPair(nctx.alloc, list, "border-image-width", "1");
        addKvPair(nctx.alloc, list, "border-image-outset", "0");
        addKvPair(nctx.alloc, list, "border-image-repeat", "stretch");
        return true;
    }
    if (std.mem.eql(u8, key, "border-block") || std.mem.eql(u8, key, "border-inline")) {
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start-width", .{ key }) catch "", w);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start-style", .{ key }) catch "", st);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start-color", .{ key }) catch "", c);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end-width", .{ key }) catch "", w);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end-style", .{ key }) catch "", st);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end-color", .{ key }) catch "", c);
        return true;
    }
    addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-width", .{ key }) catch "", w);
    addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-style", .{ key }) catch "", st);
    addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-color", .{ key }) catch "", c);
    return true;
}

pub fn expandCssShorthandLocal(nctx: NormCtx, key: []const u8, norm_v: []const u8, list: *ManagedVec<[2][]const u8>): bool {
    if (hasWordPrefixCI(norm_v, "var(")) return false;
    if (isCssWideKw5(norm_v)) {
        const kw = toLowerAlloc(nctx.alloc, norm_v);
        if (std.mem.eql(u8, key, "all")) {
            for (p of ALL_EXPAND_LONGHANDS) addKvPair(nctx.alloc, list, p, kw);
            return true;
        }
        if (lhs := getShorthandLonghands(key)) {
            for (lh of lhs) addKvPair(nctx.alloc, list, lh, kw);
            return true;
        }
        return false;
    }

    // 1. Direct delegation to `cap:css` `expandCssShorthand` for 100%-compatible standard shorthands.
    if (isDirectCapExpandShorthand(key)) {
        if (delegateCapExpand(nctx.alloc, key, norm_v, list)) return true;
        // Fallback for exotic/unvalidated tokens (e.g. border-radius with non-standard length units)
        if (std.mem.eql(u8, key, "border-radius")) {
            const si_opt = indexOfChar(norm_v, '/');
            const hp = splitCssTokens(nctx.alloc, if (si_opt != null) norm_v[0..si_opt.?] else norm_v);
            if (hp.len < 1 || hp.len > 4) return false;
            const h: [4][]const u8 = [ hp[0], if (hp.len >= 2) hp[1] else hp[0], if (hp.len >= 3) hp[2] else hp[0], if (hp.len >= 4) hp[3] else (if (hp.len >= 2) hp[1] else hp[0]) ];
            let v = h;
            if (si := si_opt) {
                const vp = splitCssTokens(nctx.alloc, norm_v[si + 1 ..]);
                if (vp.len < 1 || vp.len > 4) return false;
                v = [ vp[0], if (vp.len >= 2) vp[1] else vp[0], if (vp.len >= 3) vp[2] else vp[0], if (vp.len >= 4) vp[3] else (if (vp.len >= 2) vp[1] else vp[0]) ];
            }
            const r_lhs = getCssShorthandLonghands("border-radius");
            let idx: usize = 0;
            while (idx < 4) : (idx += 1) {
                const val = if (std.mem.eql(u8, h[idx], v[idx])) h[idx] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ h[idx], v[idx] }) catch h[idx]);
                addKvPair(nctx.alloc, list, r_lhs[idx], val);
            }
            return true;
        }
        return false;
    }

    if (std.mem.eql(u8, key, "border-color") || std.mem.eql(u8, key, "border-style") || std.mem.eql(u8, key, "border-width")) {
        if (!containsIgnoreCase(norm_v, "hairline")) {
            if (delegateCapExpand(nctx.alloc, key, norm_v, list)) return true;
        }
        const p = splitCssTokens(nctx.alloc, norm_v);
        if (p.len < 1 || p.len > 4) return false;
        const lhs = getCssShorthandLonghands(key);
        const t = p[0];
        const r = if (p.len >= 2) p[1] else t;
        const b = if (p.len >= 3) p[2] else t;
        const l = if (p.len >= 4) p[3] else r;
        addKvPair(nctx.alloc, list, lhs[0], t);
        addKvPair(nctx.alloc, list, lhs[1], r);
        addKvPair(nctx.alloc, list, lhs[2], b);
        addKvPair(nctx.alloc, list, lhs[3], l);
        return true;
    }

    if (isBorderLikeShorthand(key)) {
        if (!containsIgnoreCase(norm_v, "hairline") && !containsIgnoreCase(norm_v, "calc(") &&
            !containsIgnoreCase(norm_v, "min(") && !containsIgnoreCase(norm_v, "max(") && !containsIgnoreCase(norm_v, "clamp(")) {
            if (delegateCapExpand(nctx.alloc, key, norm_v, list)) return true;
        }
        return expandBorderLikeFallback(nctx, key, norm_v, list);
    }

    if (std.mem.eql(u8, key, "outline") || std.mem.eql(u8, key, "row-rule") || std.mem.eql(u8, key, "rule")) {
        return expandBorderLikeFallback(nctx, key, norm_v, list);
    }

    if (std.mem.eql(u8, key, "gap") || std.mem.eql(u8, key, "grid-gap")) {
        if (!hasWordPrefixCI(norm_v, "env(") && !callIsValidCssValue(nctx, key, norm_v)) return false;
        if (delegateCapExpand(nctx.alloc, key, norm_v, list)) return true;
        const p = splitCssTokens(nctx.alloc, norm_v);
        if (p.len == 1) { addKvPair(nctx.alloc, list, "row-gap", p[0]); addKvPair(nctx.alloc, list, "column-gap", p[0]); return true; }
        if (p.len == 2) { addKvPair(nctx.alloc, list, "row-gap", p[0]); addKvPair(nctx.alloc, list, "column-gap", p[1]); return true; }
        return false;
    }

    if (std.mem.eql(u8, key, "list-style")) {
        let tmp = ManagedVec<[2][]const u8>.init(nctx.alloc);
        if (delegateCapExpand(nctx.alloc, key, norm_v, &tmp) && tmp.items.len == 3) {
            addKvPair(nctx.alloc, list, "list-style-position", tmp.items[0][1]);
            const img = if (std.mem.eql(u8, tmp.items[1][1], "none")) "none" else normalizeCssSpecifiedValue(nctx, "list-style-image", tmp.items[1][1]);
            const typ = if (std.mem.eql(u8, tmp.items[2][1], "none") || std.mem.eql(u8, tmp.items[2][1], "disc")) tmp.items[2][1] else normalizeCssSpecifiedValue(nctx, "list-style-type", tmp.items[2][1]);
            addKvPair(nctx.alloc, list, "list-style-image", img);
            addKvPair(nctx.alloc, list, "list-style-type", typ);
            return true;
        }
        return false;
    }

    if (std.mem.eql(u8, key, "flex")) {
        if (!callIsValidCssValue(nctx, "flex", norm_v)) return false;
        if (!containsIgnoreCase(norm_v, "calc(") && !containsIgnoreCase(norm_v, "min(") &&
            !containsIgnoreCase(norm_v, "max(") && !containsIgnoreCase(norm_v, "clamp(")) {
            if (delegateCapExpand(nctx.alloc, key, norm_v, list)) return true;
        }
        const p = splitCssTokens(nctx.alloc, norm_v);
        if (p.len == 1 && eqlIgnoreCase(p[0], "none")) {
            addKvPair(nctx.alloc, list, "flex-grow", "0");
            addKvPair(nctx.alloc, list, "flex-shrink", "0");
            addKvPair(nctx.alloc, list, "flex-basis", "auto");
            return true;
        }
        let nums = ManagedVec<[]const u8>.init(nctx.alloc);
        let basis: []const u8 = "0%";
        let has_basis = false;
        for (tk of p) {
            const tl = toLowerAlloc(nctx.alloc, tk);
            if (tl.len > 0 && tl[0] != '-' && !std.mem.eql(u8, tl, "0")) {
                if (nv := parseFullNumber(tl)) { nums.push(formatJsNumber(nctx.alloc, nv)) catch {}; continue; }
            }
            if (std.mem.eql(u8, tl, "0") && nums.items.len < 2 && !has_basis) nums.push("0") catch {}
            else if (isCalcMinMaxClampPrefix(tl) && nums.items.len < 2 && !hasUnitOutsideUnitlessFuncsNorm(tl)) nums.push(tk) catch {}
            else { basis = if (std.mem.eql(u8, tl, "0")) "0px" else tk; has_basis = true; }
        }
        addKvPair(nctx.alloc, list, "flex-grow", if (nums.items.len >= 1) nums.items[0] else "1");
        addKvPair(nctx.alloc, list, "flex-shrink", if (nums.items.len >= 2) nums.items[1] else "1");
        addKvPair(nctx.alloc, list, "flex-basis", basis);
        return true;
    }

    if (std.mem.eql(u8, key, "grid-row") || std.mem.eql(u8, key, "grid-column")) {
        if (indexOfChar(norm_v, '\\') == null && indexOfChar(norm_v, '(') == null) {
            if (delegateCapExpand(nctx.alloc, key, norm_v, list)) return true;
        }
        let seg_list = ManagedVec<[]const u8>.init(nctx.alloc);
        if (!splitGridSlashParts(nctx.alloc, norm_v, &seg_list)) return false;
        const segs = seg_list.items;
        if (segs.len > 2) return false;
        const p0 = parseGridLine(nctx.alloc, segs[0]) ?? return false;
        const end_canon = if (segs.len == 2) (parseGridLine(nctx.alloc, segs[1]) ?? return false).canon else (if (p0.is_pure_ident) p0.canon else "auto");
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-start", .{ key }) catch "", p0.canon);
        addKvPair(nctx.alloc, list, std.fmt.allocPrint(nctx.alloc, "{s}-end", .{ key }) catch "", end_canon);
        return true;
    }

    if (std.mem.eql(u8, key, "grid-area")) {
        if (indexOfChar(norm_v, '\\') == null && indexOfChar(norm_v, '(') == null) {
            if (delegateCapExpand(nctx.alloc, key, norm_v, list)) return true;
        }
        let seg_list = ManagedVec<[]const u8>.init(nctx.alloc);
        if (!splitGridSlashParts(nctx.alloc, norm_v, &seg_list)) return false;
        const segs = seg_list.items;
        if (segs.len > 4) return false;
        let parsed: [4]GridLineRes = undefined;
        let idx: usize = 0;
        while (idx < segs.len) : (idx += 1) parsed[idx] = parseGridLine(nctx.alloc, segs[idx]) ?? return false;
        const r1 = parsed[0];
        const c1 = if (segs.len >= 2) parsed[1] else GridLineRes{ canon: if (r1.is_pure_ident) r1.canon else "auto", is_pure_ident: r1.is_pure_ident };
        const r2 = if (segs.len >= 3) parsed[2] else GridLineRes{ canon: if (r1.is_pure_ident) r1.canon else "auto", is_pure_ident: r1.is_pure_ident };
        const c2 = if (segs.len >= 4) parsed[3] else GridLineRes{ canon: if (c1.is_pure_ident) c1.canon else "auto", is_pure_ident: c1.is_pure_ident };
        addKvPair(nctx.alloc, list, "grid-row-start", r1.canon);
        addKvPair(nctx.alloc, list, "grid-column-start", c1.canon);
        addKvPair(nctx.alloc, list, "grid-row-end", r2.canon);
        addKvPair(nctx.alloc, list, "grid-column-end", c2.canon);
        return true;
    }

    // 2. WPT-extended / not-yet-upstreamed shorthand expansion branches.
    if (std.mem.eql(u8, key, "grid-template")) {
        const p = parseGridTemplateShorthand(nctx, norm_v) ?? return false;
        addKvPair(nctx.alloc, list, "grid-template-rows", p.rows);
        addKvPair(nctx.alloc, list, "grid-template-columns", p.columns);
        addKvPair(nctx.alloc, list, "grid-template-areas", p.areas);
        return true;
    }
    if (std.mem.eql(u8, key, "grid-lanes")) {
        const p = parseGridLanesShorthand(nctx, norm_v) ?? return false;
        addKvPair(nctx.alloc, list, "grid-template-rows", p.rows);
        addKvPair(nctx.alloc, list, "grid-template-columns", p.columns);
        addKvPair(nctx.alloc, list, "grid-template-areas", p.areas);
        addKvPair(nctx.alloc, list, "grid-lanes-direction", p.direction);
        return true;
    }
    if (std.mem.eql(u8, key, "grid")) {
        const p = parseGridShorthand(nctx, norm_v) ?? return false;
        addKvPair(nctx.alloc, list, "grid-template-rows", p.rows);
        addKvPair(nctx.alloc, list, "grid-template-columns", p.columns);
        addKvPair(nctx.alloc, list, "grid-template-areas", p.areas);
        addKvPair(nctx.alloc, list, "grid-auto-flow", p.auto_flow);
        addKvPair(nctx.alloc, list, "grid-auto-rows", p.auto_rows);
        addKvPair(nctx.alloc, list, "grid-auto-columns", p.auto_columns);
        return true;
    }
    if (std.mem.eql(u8, key, "position-try")) {
        const toks = splitCssTokens(nctx.alloc, norm_v);
        if (toks.len == 0) return false;
        const t0l = toLowerAlloc(nctx.alloc, toks[0]);
        let order: []const u8 = "normal";
        let rest = norm_v;
        if (std.mem.eql(u8, t0l, "normal") || std.mem.eql(u8, t0l, "most-width") || std.mem.eql(u8, t0l, "most-height") || std.mem.eql(u8, t0l, "most-block-size") || std.mem.eql(u8, t0l, "most-inline-size")) {
            order = t0l;
            rest = trimCss(norm_v[toks[0].len..]);
        }
        const fb = normalizePositionTryFallbacks(nctx.alloc, rest) ?? return false;
        addKvPair(nctx.alloc, list, "position-try-order", order);
        addKvPair(nctx.alloc, list, "position-try-fallbacks", fb);
        return true;
    }
    if (std.mem.eql(u8, key, "border-image")) {
        const slashes_raw = splitTopLevelSlash(nctx.alloc, norm_v);
        if (slashes_raw.len > 3) return false;
        let slashes_vec = ManagedVec<[]const u8>.init(nctx.alloc);
        for (sr of slashes_raw) slashes_vec.push(sr) catch return false;
        let slashes = slashes_vec.items;
        const last_toks = splitCssTokens(nctx.alloc, slashes[slashes.len - 1]);
        let last_end = last_toks.len;
        let rep_toks = ManagedVec<[]const u8>.init(nctx.alloc);
        while (last_end > 0 && isBorderImageRepKw(last_toks[last_end - 1])) {
            last_end -= 1;
            rep_toks.insert(0, toLowerAlloc(nctx.alloc, last_toks[last_end])) catch {};
        }
        if (rep_toks.items.len > 2) return false;
        slashes[slashes.len - 1] = joinSlices(nctx.alloc, last_toks[0..last_end], " ");
        if (slashes.len >= 2 && slashes[0].len == 0) return false;
        if (slashes.len == 2 && slashes[1].len == 0) return false;
        if (slashes.len == 3 && slashes[2].len == 0) return false;

        const seg0 = splitCssTokens(nctx.alloc, slashes[0]);
        let src_val: []const u8 = "none";
        let has_src = false;
        let slice_toks = ManagedVec<[]const u8>.init(nctx.alloc);
        let si: usize = 0;
        while (si < seg0.len) : (si += 1) {
            const t = seg0[si];
            if (!has_src && (eqlIgnoreCase(t, "none") || isImgFuncPrefix(t) || startsWithIgnoreCase(t, "-webkit-linear-gradient(") || startsWithIgnoreCase(t, "-webkit-radial-gradient("))) {
                src_val = t;
                has_src = true;
            } else if (slashes.len == 1 && rep_toks.items.len == 0 && slice_toks.items.len == 0 && isBorderImageRepKw(t)) {
                rep_toks.push(toLowerAlloc(nctx.alloc, t)) catch {};
                while (si + 1 < seg0.len && rep_toks.items.len < 2 && isBorderImageRepKw(seg0[si + 1])) {
                    si += 1;
                    rep_toks.push(toLowerAlloc(nctx.alloc, seg0[si])) catch {};
                }
            } else {
                slice_toks.push(t) catch {};
            }
        }
        if (!callIsValidCssValue(nctx, "border-image-source", src_val)) return false;
        const slice_raw = if (slice_toks.items.len > 0) joinSlices(nctx.alloc, slice_toks.items, " ") else "100%";
        if (!callIsValidCssValue(nctx, "border-image-slice", slice_raw)) return false;
        const width_raw = if (slashes.len >= 2 && slashes[1].len > 0) slashes[1] else "1";
        if (!callIsValidCssValue(nctx, "border-image-width", width_raw)) return false;
        const outset_raw = if (slashes.len == 3 && slashes[2].len > 0) slashes[2] else "0";
        if (!callIsValidCssValue(nctx, "border-image-outset", outset_raw)) return false;
        const rep_raw = if (rep_toks.items.len > 0) joinSlices(nctx.alloc, rep_toks.items, " ") else "stretch";
        if (!callIsValidCssValue(nctx, "border-image-repeat", rep_raw)) return false;
        addKvPair(nctx.alloc, list, "border-image-source", src_val);
        addKvPair(nctx.alloc, list, "border-image-slice", normalizeCssSpecifiedValue(nctx, "border-image-slice", slice_raw));
        addKvPair(nctx.alloc, list, "border-image-width", normalizeCssSpecifiedValue(nctx, "border-image-width", width_raw));
        addKvPair(nctx.alloc, list, "border-image-outset", normalizeCssSpecifiedValue(nctx, "border-image-outset", outset_raw));
        addKvPair(nctx.alloc, list, "border-image-repeat", normalizeCssSpecifiedValue(nctx, "border-image-repeat", rep_raw));
        return true;
    }
    if (std.mem.eql(u8, key, "border-top-radius") || std.mem.eql(u8, key, "border-bottom-radius") ||
        std.mem.eql(u8, key, "border-left-radius") || std.mem.eql(u8, key, "border-right-radius") ||
        std.mem.eql(u8, key, "border-block-start-radius") || std.mem.eql(u8, key, "border-block-end-radius") ||
        std.mem.eql(u8, key, "border-inline-start-radius") || std.mem.eql(u8, key, "border-inline-end-radius")) {
        const corners = getShorthandLonghands(key) ?? return false;
        const si_opt = indexOfChar(norm_v, '/');
        const h = exp2Radius(nctx.alloc, if (si_opt != null) norm_v[0..si_opt.?] else norm_v) ?? return false;
        const v = if (si_opt != null) (exp2Radius(nctx.alloc, norm_v[si_opt.? + 1 ..]) ?? return false) else h;
        let idx: usize = 0;
        while (idx < 2) : (idx += 1) {
            const val = if (std.mem.eql(u8, h[idx], v[idx])) h[idx] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ h[idx], v[idx] }) catch h[idx]);
            addKvPair(nctx.alloc, list, corners[idx], val);
        }
        return true;
    }
    if (std.mem.eql(u8, key, "text-emphasis")) {
        const p = splitCssTokens(nctx.alloc, norm_v);
        let style_toks = ManagedVec<[]const u8>.init(nctx.alloc);
        let col: []const u8 = "currentcolor";
        for (t of p) {
            const tl = toLowerAlloc(nctx.alloc, t);
            if (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "filled") || std.mem.eql(u8, tl, "open") ||
                std.mem.eql(u8, tl, "dot") || std.mem.eql(u8, tl, "circle") || std.mem.eql(u8, tl, "double-circle") ||
                std.mem.eql(u8, tl, "triangle") || std.mem.eql(u8, tl, "sesame") ||
                (t.len >= 2 && ((t[0] == '"' && t[t.len - 1] == '"') || (t[0] == '\'' && t[t.len - 1] == '\'')))) {
                style_toks.push(t) catch {};
            } else {
                col = t;
            }
        }
        const st = if (style_toks.items.len > 0) normalizeCssSpecifiedValue(nctx, "text-emphasis-style", joinSlices(nctx.alloc, style_toks.items, " ")) else "none";
        addKvPair(nctx.alloc, list, "text-emphasis-style", st);
        addKvPair(nctx.alloc, list, "text-emphasis-color", col);
        return true;
    }
    if (std.mem.eql(u8, key, "animation")) {
        const layers = splitTopLevelComma(nctx.alloc, norm_v);
        let durs = ManagedVec<[]const u8>.init(nctx.alloc);
        let tfs = ManagedVec<[]const u8>.init(nctx.alloc);
        let dels = ManagedVec<[]const u8>.init(nctx.alloc);
        let iters = ManagedVec<[]const u8>.init(nctx.alloc);
        let dirs = ManagedVec<[]const u8>.init(nctx.alloc);
        let fills = ManagedVec<[]const u8>.init(nctx.alloc);
        let plays = ManagedVec<[]const u8>.init(nctx.alloc);
        let names = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const p = splitCssTokens(nctx.alloc, layers[li]);
            let du: []const u8 = "auto";
            let tf: []const u8 = "ease";
            let dl: []const u8 = "0s";
            let it: []const u8 = "1";
            let dr: []const u8 = "normal";
            let fl: []const u8 = "none";
            let pl: []const u8 = "running";
            let nm: []const u8 = "none";
            let seen_time: i32 = 0;
            let seen_tf = false;
            let seen_it = false;
            let seen_dr = false;
            let seen_fl = false;
            let seen_pl = false;
            for (t of p) {
                const tl = toLowerAlloc(nctx.alloc, t);
                if (!seen_tf && (std.mem.eql(u8, tl, "linear") || std.mem.eql(u8, tl, "ease") || std.mem.eql(u8, tl, "ease-in") || std.mem.eql(u8, tl, "ease-out") || std.mem.eql(u8, tl, "ease-in-out") || std.mem.eql(u8, tl, "step-start") || std.mem.eql(u8, tl, "step-end") || startsWithIgnoreCase(tl, "cubic-bezier(") || startsWithIgnoreCase(tl, "steps(") || startsWithIgnoreCase(tl, "linear("))) {
                    tf = t; seen_tf = true;
                } else if (seen_time < 2 && (endsWithIgnoreCase(tl, "ms") || endsWithIgnoreCase(tl, "s")) && parseNumberPrefix(tl) != null) {
                    if (seen_time == 0) du = tl else dl = tl;
                    seen_time += 1;
                } else if (!seen_it && (std.mem.eql(u8, tl, "infinite") || (tl.len > 0 && tl[0] != '-' && parseFullNumber(tl) != null))) {
                    it = tl; seen_it = true;
                } else if (!seen_dr && (std.mem.eql(u8, tl, "normal") || std.mem.eql(u8, tl, "reverse") || std.mem.eql(u8, tl, "alternate") || std.mem.eql(u8, tl, "alternate-reverse"))) {
                    dr = tl; seen_dr = true;
                } else if (!seen_fl && (std.mem.eql(u8, tl, "none") || std.mem.eql(u8, tl, "forwards") || std.mem.eql(u8, tl, "backwards") || std.mem.eql(u8, tl, "both"))) {
                    fl = tl; seen_fl = true;
                } else if (!seen_pl && (std.mem.eql(u8, tl, "running") || std.mem.eql(u8, tl, "paused"))) {
                    pl = tl; seen_pl = true;
                } else if (std.mem.eql(u8, nm, "none")) {
                    nm = if (std.mem.eql(u8, tl, "none")) "none" else t;
                }
            }
            durs.push(du) catch {}; tfs.push(tf) catch {}; dels.push(dl) catch {};
            iters.push(it) catch {}; dirs.push(dr) catch {}; fills.push(fl) catch {};
            plays.push(pl) catch {}; names.push(nm) catch {};
        }
        addKvPair(nctx.alloc, list, "animation-duration", joinSlices(nctx.alloc, durs.items, ", "));
        addKvPair(nctx.alloc, list, "animation-timing-function", joinSlices(nctx.alloc, tfs.items, ", "));
        addKvPair(nctx.alloc, list, "animation-delay", joinSlices(nctx.alloc, dels.items, ", "));
        addKvPair(nctx.alloc, list, "animation-iteration-count", joinSlices(nctx.alloc, iters.items, ", "));
        addKvPair(nctx.alloc, list, "animation-direction", joinSlices(nctx.alloc, dirs.items, ", "));
        addKvPair(nctx.alloc, list, "animation-fill-mode", joinSlices(nctx.alloc, fills.items, ", "));
        addKvPair(nctx.alloc, list, "animation-play-state", joinSlices(nctx.alloc, plays.items, ", "));
        addKvPair(nctx.alloc, list, "animation-name", joinSlices(nctx.alloc, names.items, ", "));
        addKvPair(nctx.alloc, list, "animation-timeline", "auto");
        addKvPair(nctx.alloc, list, "animation-range-start", "normal");
        addKvPair(nctx.alloc, list, "animation-range-end", "normal");
        return true;
    }
    if (std.mem.eql(u8, key, "white-space")) {
        const canon = normalizeCssSpecifiedValue(nctx, "white-space", norm_v);
        let c0: []const u8 = "collapse";
        let c1: []const u8 = "wrap";
        if (std.mem.eql(u8, canon, "normal")) { c0 = "collapse"; c1 = "wrap"; }
        else if (std.mem.eql(u8, canon, "pre")) { c0 = "preserve"; c1 = "nowrap"; }
        else if (std.mem.eql(u8, canon, "nowrap")) { c0 = "collapse"; c1 = "nowrap"; }
        else if (std.mem.eql(u8, canon, "pre-wrap")) { c0 = "preserve"; c1 = "wrap"; }
        else if (std.mem.eql(u8, canon, "break-spaces")) { c0 = "break-spaces"; c1 = "wrap"; }
        else if (std.mem.eql(u8, canon, "pre-line")) { c0 = "preserve-breaks"; c1 = "wrap"; }
        else {
            const p = splitCssTokens(nctx.alloc, canon);
            if (p.len >= 1) c0 = p[0];
            if (p.len >= 2) c1 = p[1];
        }
        addKvPair(nctx.alloc, list, "white-space-collapse", c0);
        addKvPair(nctx.alloc, list, "text-wrap-mode", c1);
        return true;
    }
    if (std.mem.eql(u8, key, "text-spacing")) {
        const p_low = toLowerAlloc(nctx.alloc, norm_v);
        const p = splitCssTokens(nctx.alloc, p_low);
        if (p.len == 1 && std.mem.eql(u8, p[0], "none")) {
            addKvPair(nctx.alloc, list, "text-spacing-trim", "space-all");
            addKvPair(nctx.alloc, list, "text-autospace", "no-autospace");
            return true;
        }
        if (p.len == 1 && std.mem.eql(u8, p[0], "auto")) {
            addKvPair(nctx.alloc, list, "text-spacing-trim", "auto");
            addKvPair(nctx.alloc, list, "text-autospace", "auto");
            return true;
        }
        let trim_v: []const u8 = "normal";
        let auto_toks = ManagedVec<[]const u8>.init(nctx.alloc);
        for (t of p) {
            if (std.mem.eql(u8, t, "space-all") || std.mem.eql(u8, t, "trim-both") || std.mem.eql(u8, t, "trim-all") || std.mem.eql(u8, t, "trim-start") || std.mem.eql(u8, t, "space-first")) trim_v = t
            else if (!std.mem.eql(u8, t, "normal")) auto_toks.push(t) catch {};
        }
        const auto_v = if (auto_toks.items.len > 0) normalizeCssSpecifiedValue(nctx, "text-autospace", joinSlices(nctx.alloc, auto_toks.items, " ")) else "normal";
        addKvPair(nctx.alloc, list, "text-spacing-trim", trim_v);
        addKvPair(nctx.alloc, list, "text-autospace", auto_v);
        return true;
    }
    if (std.mem.eql(u8, key, "text-wrap")) {
        const p_low = toLowerAlloc(nctx.alloc, norm_v);
        const p = splitCssTokens(nctx.alloc, p_low);
        let m: []const u8 = "wrap";
        let st: []const u8 = "auto";
        for (t of p) {
            if (std.mem.eql(u8, t, "wrap") || std.mem.eql(u8, t, "nowrap")) m = t else st = t;
        }
        addKvPair(nctx.alloc, list, "text-wrap-mode", m);
        addKvPair(nctx.alloc, list, "text-wrap-style", st);
        return true;
    }
    if (std.mem.eql(u8, key, "font")) {
        const norm_f = parseAndNormalizeFontShorthand(nctx, norm_v) ?? return false;
        const sys_fonts: [6][]const u8 = [ "caption", "icon", "menu", "message-box", "small-caption", "status-bar" ];
        for (sf of sys_fonts) {
            if (std.mem.eql(u8, norm_f, sf)) {
                addKvPair(nctx.alloc, list, "font-style", "normal");
                addKvPair(nctx.alloc, list, "font-variant-caps", "normal");
                addKvPair(nctx.alloc, list, "font-weight", "normal");
                addKvPair(nctx.alloc, list, "font-stretch", "normal");
                addKvPair(nctx.alloc, list, "font-size", "");
                addKvPair(nctx.alloc, list, "line-height", "normal");
                addKvPair(nctx.alloc, list, "font-family", sf);
                addKvPair(nctx.alloc, list, "font-variant-ligatures", "normal");
                addKvPair(nctx.alloc, list, "font-variant-alternates", "normal");
                addKvPair(nctx.alloc, list, "font-variant-numeric", "normal");
                addKvPair(nctx.alloc, list, "font-variant-east-asian", "normal");
                addKvPair(nctx.alloc, list, "font-variant-position", "normal");
                addKvPair(nctx.alloc, list, "font-variant-emoji", "normal");
                return true;
            }
        }
        const ft = splitCssTokens(nctx.alloc, norm_f);
        let fi: usize = 0;
        let f_st: []const u8 = "normal";
        let f_var: []const u8 = "normal";
        let f_wt: []const u8 = "normal";
        let f_str: []const u8 = "normal";
        while (fi < ft.len) {
            const fl = toLowerAlloc(nctx.alloc, ft[fi]);
            if (std.mem.eql(u8, fl, "italic") || std.mem.eql(u8, fl, "oblique")) {
                f_st = fl;
                fi += 1;
                if (std.mem.eql(u8, fl, "oblique") && fi < ft.len) {
                    if (adeg := parseObliqueAngleDeg(ft[fi])) {
                        if (adeg < -90.0 || adeg > 90.0) return false;
                        if (adeg == 0.0) f_st = "normal"
                        else f_st = std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ f_st, ft[fi] }) catch f_st;
                        fi += 1;
                    }
                }
                continue;
            }
            if (std.mem.eql(u8, fl, "small-caps")) { f_var = "small-caps"; fi += 1; continue; }
            if (std.mem.eql(u8, fl, "bold") || std.mem.eql(u8, fl, "bolder") || std.mem.eql(u8, fl, "lighter") ||
                parseFullNumber(fl) != null || (isCalcMinMaxClampPrefix(fl) && callIsValidCssValue(nctx, "font-weight", ft[fi]))) {
                f_wt = if (isCalcMinMaxClampPrefix(fl)) canonicalizeCalcToken(nctx.alloc, ft[fi]) else fl;
                fi += 1;
                continue;
            }
            if (isFontStretchKw(fl)) { f_str = fl; fi += 1; continue; }
            break;
        }
        if (fi >= ft.len) return false;
        let f_sz = ft[fi];
        fi += 1;
        let f_lh: []const u8 = "normal";
        if (!startsWithIgnoreCase(f_sz, "calc(")) {
            if (sl := indexOfChar(f_sz, '/')) {
                const after = f_sz[sl + 1 ..];
                f_sz = f_sz[0..sl];
                if (after.len > 0) f_lh = after;
            } else if (fi < ft.len && std.mem.eql(u8, ft[fi], "/")) {
                fi += 1;
                if (fi < ft.len) { f_lh = ft[fi]; fi += 1; }
            }
        } else if (fi < ft.len && std.mem.eql(u8, ft[fi], "/")) {
            fi += 1;
            if (fi < ft.len) { f_lh = ft[fi]; fi += 1; }
        }
        if (fi >= ft.len) return false;
        const f_fam = joinSlices(nctx.alloc, ft[fi..], " ");
        addKvPair(nctx.alloc, list, "font-style", f_st);
        addKvPair(nctx.alloc, list, "font-variant-caps", f_var);
        addKvPair(nctx.alloc, list, "font-weight", f_wt);
        addKvPair(nctx.alloc, list, "font-stretch", f_str);
        addKvPair(nctx.alloc, list, "font-size", f_sz);
        addKvPair(nctx.alloc, list, "line-height", f_lh);
        addKvPair(nctx.alloc, list, "font-family", f_fam);
        addKvPair(nctx.alloc, list, "font-variant-ligatures", "normal");
        addKvPair(nctx.alloc, list, "font-variant-alternates", "normal");
        addKvPair(nctx.alloc, list, "font-variant-numeric", "normal");
        addKvPair(nctx.alloc, list, "font-variant-east-asian", "normal");
        addKvPair(nctx.alloc, list, "font-variant-position", "normal");
        addKvPair(nctx.alloc, list, "font-variant-emoji", "normal");
        return true;
    }
    if (std.mem.eql(u8, key, "columns")) {
        const si_opt = indexOfChar(norm_v, '/');
        const left_str = if (si_opt != null) norm_v[0..si_opt.?] else norm_v;
        const right_str = if (si_opt != null) trimCss(norm_v[si_opt.? + 1 ..]) else "";
        const p_low = toLowerAlloc(nctx.alloc, left_str);
        const p = splitCssTokens(nctx.alloc, p_low);
        let w: []const u8 = "auto";
        let c: []const u8 = "auto";
        for (tk of p) {
            if (std.mem.eql(u8, tk, "auto")) continue;
            if (isZeroToken(tk)) w = "0px"
            else if (iv := std.fmt.parseInt(i64, tk, 10) catch null) {
                if (iv > 0) c = tk else w = tk;
            } else w = tk;
        }
        const h: []const u8 = if (right_str.len > 0) normZeroPx(toLowerAlloc(nctx.alloc, right_str)) else "auto";
        addKvPair(nctx.alloc, list, "column-width", w);
        addKvPair(nctx.alloc, list, "column-count", c);
        addKvPair(nctx.alloc, list, "column-height", h);
        addKvPair(nctx.alloc, list, "column-wrap", "auto");
        return true;
    }
    if (std.mem.eql(u8, key, "contain-intrinsic-size")) {
        const p = parseContainIntrinsicSize(nctx.alloc, norm_v) ?? return false;
        addKvPair(nctx.alloc, list, "contain-intrinsic-width", p[0]);
        addKvPair(nctx.alloc, list, "contain-intrinsic-height", p[1]);
        return true;
    }
    if (std.mem.eql(u8, key, "mask")) {
        let layer_list = ManagedVec<MaskLayer>.init(nctx.alloc);
        if (!parseMaskLayers(nctx, norm_v, &layer_list)) return false;
        let imgs = ManagedVec<[]const u8>.init(nctx.alloc);
        let poss = ManagedVec<[]const u8>.init(nctx.alloc);
        let sizes = ManagedVec<[]const u8>.init(nctx.alloc);
        let reps = ManagedVec<[]const u8>.init(nctx.alloc);
        let origs = ManagedVec<[]const u8>.init(nctx.alloc);
        let clips = ManagedVec<[]const u8>.init(nctx.alloc);
        let comps = ManagedVec<[]const u8>.init(nctx.alloc);
        let modes = ManagedVec<[]const u8>.init(nctx.alloc);
        for (l of layer_list.items) {
            imgs.push(l.img) catch {}; poss.push(l.pos) catch {};
            sizes.push(l.size) catch {}; reps.push(l.rep) catch {};
            origs.push(l.origin) catch {}; clips.push(l.clip) catch {};
            comps.push(l.comp) catch {}; modes.push(l.mode) catch {};
        }
        addKvPair(nctx.alloc, list, "mask-image", joinSlices(nctx.alloc, imgs.items, ", "));
        addKvPair(nctx.alloc, list, "mask-position", joinSlices(nctx.alloc, poss.items, ", "));
        addKvPair(nctx.alloc, list, "mask-size", joinSlices(nctx.alloc, sizes.items, ", "));
        addKvPair(nctx.alloc, list, "mask-repeat", joinSlices(nctx.alloc, reps.items, ", "));
        addKvPair(nctx.alloc, list, "mask-origin", joinSlices(nctx.alloc, origs.items, ", "));
        addKvPair(nctx.alloc, list, "mask-clip", joinSlices(nctx.alloc, clips.items, ", "));
        addKvPair(nctx.alloc, list, "mask-composite", joinSlices(nctx.alloc, comps.items, ", "));
        addKvPair(nctx.alloc, list, "mask-mode", joinSlices(nctx.alloc, modes.items, ", "));
        addKvPair(nctx.alloc, list, "mask-border-source", "none");
        addKvPair(nctx.alloc, list, "mask-border-slice", "0");
        addKvPair(nctx.alloc, list, "mask-border-width", "auto");
        addKvPair(nctx.alloc, list, "mask-border-outset", "0");
        addKvPair(nctx.alloc, list, "mask-border-repeat", "stretch");
        return true;
    }
    if (std.mem.eql(u8, key, "animation-range")) {
        const layers = splitTopLevelComma(nctx.alloc, norm_v);
        if (layers.len == 0) return false;
        let starts = ManagedVec<[]const u8>.init(nctx.alloc);
        let ends = ManagedVec<[]const u8>.init(nctx.alloc);
        let li: usize = 0;
        while (li < layers.len) : (li += 1) {
            const toks = splitCssTokens(nctx.alloc, trimCss(layers[li]));
            let idx: usize = 0;
            const rs = takeAnimRangeTok(nctx.alloc, toks, &idx) ?? return false;
            let re: []const u8 = "normal";
            if (idx < toks.len) {
                re = takeAnimRangeTok(nctx.alloc, toks, &idx) ?? "normal";
            } else {
                const rs_toks = splitCssTokens(nctx.alloc, rs);
                if (rs_toks.len > 0 && isAnimRangeName(toLowerAlloc(nctx.alloc, rs_toks[0]))) re = rs_toks[0];
            }
            starts.push(rs) catch {};
            ends.push(re) catch {};
        }
        addKvPair(nctx.alloc, list, "animation-range-start", joinSlices(nctx.alloc, starts.items, ", "));
        addKvPair(nctx.alloc, list, "animation-range-end", joinSlices(nctx.alloc, ends.items, ", "));
        return true;
    }
    if (std.mem.eql(u8, key, "font-variant")) {
        const vl = toLowerAlloc(nctx.alloc, norm_v);
        if (isCssWideKw5(vl) || std.mem.eql(u8, vl, "normal")) {
            for (lh of SH_FONT_VARIANT) addKvPair(nctx.alloc, list, lh, vl);
            return true;
        }
        if (std.mem.eql(u8, vl, "none")) {
            for (lh of SH_FONT_VARIANT) addKvPair(nctx.alloc, list, lh, if (std.mem.eql(u8, lh, "font-variant-ligatures")) "none" else "normal");
            return true;
        }
        let lig = ManagedVec<[]const u8>.init(nctx.alloc);
        let alt = ManagedVec<[]const u8>.init(nctx.alloc);
        let num = ManagedVec<[]const u8>.init(nctx.alloc);
        let ea = ManagedVec<[]const u8>.init(nctx.alloc);
        let caps: []const u8 = "normal";
        let pos_v: []const u8 = "normal";
        let emo: []const u8 = "normal";
        const toks = splitCssTokens(nctx.alloc, norm_v);
        for (t of toks) {
            const tl = toLowerAlloc(nctx.alloc, t);
            if (std.mem.eql(u8, tl, "common-ligatures") || std.mem.eql(u8, tl, "no-common-ligatures") || std.mem.eql(u8, tl, "discretionary-ligatures") || std.mem.eql(u8, tl, "no-discretionary-ligatures") || std.mem.eql(u8, tl, "historical-ligatures") || std.mem.eql(u8, tl, "no-historical-ligatures") || std.mem.eql(u8, tl, "contextual") || std.mem.eql(u8, tl, "no-contextual")) lig.push(tl) catch {}
            else if (std.mem.eql(u8, tl, "small-caps") || std.mem.eql(u8, tl, "all-small-caps") || std.mem.eql(u8, tl, "petite-caps") || std.mem.eql(u8, tl, "all-petite-caps") || std.mem.eql(u8, tl, "unicase") || std.mem.eql(u8, tl, "titling-caps")) caps = tl
            else if (std.mem.eql(u8, tl, "lining-nums") || std.mem.eql(u8, tl, "oldstyle-nums") || std.mem.eql(u8, tl, "proportional-nums") || std.mem.eql(u8, tl, "tabular-nums") || std.mem.eql(u8, tl, "diagonal-fractions") || std.mem.eql(u8, tl, "stacked-fractions") || std.mem.eql(u8, tl, "ordinal") || std.mem.eql(u8, tl, "slashed-zero")) num.push(tl) catch {}
            else if (std.mem.eql(u8, tl, "jis78") || std.mem.eql(u8, tl, "jis83") || std.mem.eql(u8, tl, "jis90") || std.mem.eql(u8, tl, "jis04") || std.mem.eql(u8, tl, "simplified") || std.mem.eql(u8, tl, "traditional") || std.mem.eql(u8, tl, "full-width") || std.mem.eql(u8, tl, "proportional-width") || std.mem.eql(u8, tl, "ruby")) ea.push(tl) catch {}
            else if (std.mem.eql(u8, tl, "sub") || std.mem.eql(u8, tl, "super")) pos_v = tl
            else if (std.mem.eql(u8, tl, "text") || std.mem.eql(u8, tl, "emoji") || std.mem.eql(u8, tl, "unicode")) emo = tl
            else alt.push(t) catch {};
        }
        addKvPair(nctx.alloc, list, "font-variant-ligatures", if (lig.items.len > 0) normalizeCssSpecifiedValue(nctx, "font-variant-ligatures", joinSlices(nctx.alloc, lig.items, " ")) else "normal");
        addKvPair(nctx.alloc, list, "font-variant-caps", caps);
        addKvPair(nctx.alloc, list, "font-variant-alternates", if (alt.items.len > 0) normalizeCssSpecifiedValue(nctx, "font-variant-alternates", joinSlices(nctx.alloc, alt.items, " ")) else "normal");
        addKvPair(nctx.alloc, list, "font-variant-numeric", if (num.items.len > 0) normalizeCssSpecifiedValue(nctx, "font-variant-numeric", joinSlices(nctx.alloc, num.items, " ")) else "normal");
        addKvPair(nctx.alloc, list, "font-variant-east-asian", if (ea.items.len > 0) normalizeCssSpecifiedValue(nctx, "font-variant-east-asian", joinSlices(nctx.alloc, ea.items, " ")) else "normal");
        addKvPair(nctx.alloc, list, "font-variant-position", pos_v);
        addKvPair(nctx.alloc, list, "font-variant-emoji", emo);
        return true;
    }
    if (std.mem.eql(u8, key, "offset")) {
        const slash_parts = splitTopLevelSlash(nctx.alloc, norm_v);
        if (slash_parts.len > 2) return false;
        const left_str = slash_parts[0];
        let anchor_val: []const u8 = "auto";
        if (slash_parts.len == 2) {
            if (slash_parts[1].len == 0 || !callIsValidCssValue(nctx, "offset-anchor", slash_parts[1])) return false;
            anchor_val = normalizeCssSpecifiedValue(nctx, "offset-anchor", slash_parts[1]);
        }
        if (left_str.len == 0) return false;
        const toks = splitCssTokens(nctx.alloc, left_str);
        if (toks.len == 0) return false;
        let path_start: usize? = null;
        let path_end: usize = 0;
        let ti: usize = 0;
        while (ti < toks.len) : (ti += 1) {
            const tk = toks[ti];
            const is_pf = eqlIgnoreCase(tk, "none") || startsWithIgnoreCase(tk, "ray(") || startsWithIgnoreCase(tk, "url(") || matchShapeFnPrefix(tk) != null;
            if (is_pf || isCoordBoxKw(toLowerAlloc(nctx.alloc, tk))) {
                path_start = ti;
                path_end = ti + 1;
                if (ti + 1 < toks.len) {
                    const tk1 = toks[ti + 1];
                    const is_pf1 = eqlIgnoreCase(tk1, "none") || startsWithIgnoreCase(tk1, "ray(") || startsWithIgnoreCase(tk1, "url(") || matchShapeFnPrefix(tk1) != null;
                    if (is_pf1 || isCoordBoxKw(toLowerAlloc(nctx.alloc, tk1))) path_end = ti + 2;
                }
                break;
            }
        }
        let pos_val: []const u8 = "normal";
        let path_val: []const u8 = "none";
        let dist_val: []const u8 = "0px";
        let rot_val: []const u8 = "auto";
        if (path_start == null) {
            if (!callIsValidCssValue(nctx, "offset-position", left_str)) return false;
            pos_val = normalizeCssSpecifiedValue(nctx, "offset-position", left_str);
        } else {
            const ps = path_start.?;
            if (ps > 0) {
                const pos_str = joinSlices(nctx.alloc, toks[0..ps], " ");
                if (!callIsValidCssValue(nctx, "offset-position", pos_str)) return false;
                pos_val = normalizeCssSpecifiedValue(nctx, "offset-position", pos_str);
            }
            const path_str = joinSlices(nctx.alloc, toks[ps..path_end], " ");
            if (!callIsValidCssValue(nctx, "offset-path", path_str)) return false;
            path_val = normalizeCssSpecifiedValue(nctx, "offset-path", path_str);
            const tail_toks = toks[path_end..];
            if (tail_toks.len > 0) {
                let seen_dist = false;
                let rot_toks = ManagedVec<[]const u8>.init(nctx.alloc);
                let tti: usize = 0;
                while (tti < tail_toks.len) : (tti += 1) {
                    const ttl = toLowerAlloc(nctx.alloc, tail_toks[tti]);
                    const is_ang = endsWithIgnoreCase(ttl, "deg") || endsWithIgnoreCase(ttl, "rad") || endsWithIgnoreCase(ttl, "grad") || endsWithIgnoreCase(ttl, "turn");
                    if (std.mem.eql(u8, ttl, "auto") || std.mem.eql(u8, ttl, "reverse") || (is_ang && (parseNumberPrefix(ttl) != null || isCalcMinMaxClampPrefix(ttl)))) {
                        rot_toks.push(tail_toks[tti]) catch {};
                    } else if (!seen_dist && callIsValidCssValue(nctx, "offset-distance", tail_toks[tti])) {
                        seen_dist = true;
                        dist_val = normalizeCssSpecifiedValue(nctx, "offset-distance", tail_toks[tti]);
                    } else {
                        return false;
                    }
                }
                if (rot_toks.items.len > 0) {
                    const rot_str = joinSlices(nctx.alloc, rot_toks.items, " ");
                    if (!callIsValidCssValue(nctx, "offset-rotate", rot_str)) return false;
                    rot_val = normalizeCssSpecifiedValue(nctx, "offset-rotate", rot_str);
                }
            }
        }
        addKvPair(nctx.alloc, list, "offset-position", pos_val);
        addKvPair(nctx.alloc, list, "offset-path", path_val);
        addKvPair(nctx.alloc, list, "offset-distance", dist_val);
        addKvPair(nctx.alloc, list, "offset-rotate", rot_val);
        addKvPair(nctx.alloc, list, "offset-anchor", anchor_val);
        return true;
    }
    if (std.mem.eql(u8, key, "background")) {
        const vl = toLowerAlloc(nctx.alloc, norm_v);
        let layer_list = ManagedVec<BgLayer>.init(nctx.alloc);
        if (!parseBackgroundLayers(nctx, norm_v, &layer_list)) return false;
        const layers = layer_list.items;
        let imgs = ManagedVec<[]const u8>.init(nctx.alloc);
        let poss = ManagedVec<[]const u8>.init(nctx.alloc);
        let sizes = ManagedVec<[]const u8>.init(nctx.alloc);
        let reps = ManagedVec<[]const u8>.init(nctx.alloc);
        let atts = ManagedVec<[]const u8>.init(nctx.alloc);
        let origs = ManagedVec<[]const u8>.init(nctx.alloc);
        let clips = ManagedVec<[]const u8>.init(nctx.alloc);
        for (l of layers) {
            imgs.push(l.img) catch {}; poss.push(l.pos) catch {};
            sizes.push(l.size) catch {}; reps.push(l.rep) catch {};
            atts.push(l.att) catch {}; origs.push(l.origin) catch {};
            clips.push(l.clip) catch {};
        }
        const def_bg_col = if (std.mem.eql(u8, vl, "none")) "rgba(0, 0, 0, 0)" else layers[layers.len - 1].color;
        addKvPair(nctx.alloc, list, "background-image", joinSlices(nctx.alloc, imgs.items, ", "));
        addKvPair(nctx.alloc, list, "background-position", joinSlices(nctx.alloc, poss.items, ", "));
        addKvPair(nctx.alloc, list, "background-size", joinSlices(nctx.alloc, sizes.items, ", "));
        addKvPair(nctx.alloc, list, "background-repeat", joinSlices(nctx.alloc, reps.items, ", "));
        addKvPair(nctx.alloc, list, "background-attachment", joinSlices(nctx.alloc, atts.items, ", "));
        addKvPair(nctx.alloc, list, "background-origin", joinSlices(nctx.alloc, origs.items, ", "));
        addKvPair(nctx.alloc, list, "background-clip", joinSlices(nctx.alloc, clips.items, ", "));
        addKvPair(nctx.alloc, list, "background-color", def_bg_col);
        return true;
    }
    return false;
}

// ============================================================================
// Shorthand Reverse-Serialization (delegates standard shorthands to cap:css)
// ============================================================================

fn isDirectCapSerializeShorthand(key: []const u8): bool {
    return std.mem.eql(u8, key, "margin") || std.mem.eql(u8, key, "padding") || std.mem.eql(u8, key, "inset") ||
        std.mem.eql(u8, key, "scroll-margin") || std.mem.eql(u8, key, "scroll-padding") ||
        std.mem.eql(u8, key, "border-width") || std.mem.eql(u8, key, "border-style") || std.mem.eql(u8, key, "border-color") ||
        std.mem.eql(u8, key, "overscroll-behavior") || std.mem.eql(u8, key, "overflow") ||
        std.mem.eql(u8, key, "place-content") || std.mem.eql(u8, key, "place-items") || std.mem.eql(u8, key, "place-self") ||
        std.mem.eql(u8, key, "gap") || std.mem.eql(u8, key, "grid-gap") ||
        std.mem.eql(u8, key, "scroll-margin-block") || std.mem.eql(u8, key, "scroll-margin-inline") ||
        std.mem.eql(u8, key, "scroll-padding-block") || std.mem.eql(u8, key, "scroll-padding-inline") ||
        std.mem.eql(u8, key, "inset-block") || std.mem.eql(u8, key, "inset-inline") ||
        std.mem.eql(u8, key, "margin-block") || std.mem.eql(u8, key, "margin-inline") ||
        std.mem.eql(u8, key, "padding-block") || std.mem.eql(u8, key, "padding-inline") ||
        std.mem.eql(u8, key, "border-block-width") || std.mem.eql(u8, key, "border-block-style") || std.mem.eql(u8, key, "border-block-color") ||
        std.mem.eql(u8, key, "border-inline-width") || std.mem.eql(u8, key, "border-inline-style") || std.mem.eql(u8, key, "border-inline-color") ||
        std.mem.eql(u8, key, "border-radius") || std.mem.eql(u8, key, "flex") || std.mem.eql(u8, key, "flex-flow") ||
        std.mem.eql(u8, key, "transition") || std.mem.eql(u8, key, "container") || std.mem.eql(u8, key, "outline");
}

fn serializeGridTemplateWithBrackets(alloc: std.mem.Allocator, r: []const u8, c: []const u8, a: []const u8): []const u8 {
    if (std.mem.eql(u8, a, "none")) {
        if (std.mem.eql(u8, r, "none") && std.mem.eql(u8, c, "none")) return "none";
        return std.fmt.allocPrint(alloc, "{s} / {s}", .{ r, c }) catch "";
    }
    if (std.mem.eql(u8, r, "none") || containsIgnoreCase(r, "repeat(") || containsIgnoreCase(c, "repeat(")) return "";
    const a_toks = splitCssTokens(alloc, a);
    const r_toks = tokGridTemplate(alloc, r);
    let track_count: usize = 0;
    for (rt of r_toks) if (rt.len > 0 && rt[0] != '[') track_count += 1;
    if (track_count != a_toks.len) return "";
    let out = ManagedVec<[]const u8>.init(alloc);
    let ai: usize = 0;
    let ri: usize = 0;
    while (ai < a_toks.len) {
        if (ri < r_toks.len && r_toks[ri].len > 0 && r_toks[ri][0] == '[') { out.push(r_toks[ri]) catch {}; ri += 1; }
        out.push(a_toks[ai]) catch {};
        ai += 1;
        if (ri < r_toks.len && !(r_toks[ri].len > 0 && r_toks[ri][0] == '[')) {
            const sz = r_toks[ri];
            ri += 1;
            if (!eqlIgnoreCase(sz, "auto")) out.push(sz) catch {};
        }
    }
    while (ri < r_toks.len) : (ri += 1) out.push(r_toks[ri]) catch {};
    const base = joinSlices(alloc, out.items, " ");
    return if (!std.mem.eql(u8, c, "none")) (std.fmt.allocPrint(alloc, "{s} / {s}", .{ base, c }) catch base) else base;
}

pub fn serializeExpandedShorthandVals(nctx: NormCtx, key: []const u8, vals: []const []const u8): []const u8 {
    if (vals.len > 0 && isCssWideKw5(vals[0])) {
        let all_same = true;
        for (v of vals[1..]) if (!eqlIgnoreCase(v, vals[0])) { all_same = false; break; }
        if (all_same) return toLowerAlloc(nctx.alloc, vals[0]);
    }

    // 1. Direct delegation to `cap:css` `serializeCssShorthand` for 33+ standard shorthands.
    if (isDirectCapSerializeShorthand(key)) {
        const props = getCssShorthandLonghands(key);
        if (ser := delegateCapSerialize(nctx.alloc, key, props, vals)) return ser;
        return "";
    }

    // 2. Border-like triples: preserve WPT `"medium"` initial serialization edge case, delegate rest to `cap:css`.
    if (isBorderLikeShorthand(key)) {
        const props = getCssShorthandLonghands(key);
        if (ser := delegateCapSerialize(nctx.alloc, key, props, vals)) {
            // WPT border-valid / column-rule-valid expects `"medium"` when all 3 are initial (`medium none currentcolor`).
            if (std.mem.eql(u8, ser, "none") && std.mem.eql(u8, vals[0], "medium") && std.mem.eql(u8, vals[1], "none") && eqlIgnoreCase(vals[2], "currentcolor")) {
                return "medium";
            }
            return ser;
        }
        return "";
    }

    if (std.mem.eql(u8, key, "list-style")) {
        if (std.mem.eql(u8, vals[0], "outside") && std.mem.eql(u8, vals[1], "none") && std.mem.eql(u8, vals[2], "outside")) return "outside outside";
        return delegateCapSerialize(nctx.alloc, key, getCssShorthandLonghands(key), vals) ?? "";
    }

    if (std.mem.eql(u8, key, "mask")) {
        if (!std.mem.eql(u8, vals[8], "none") || !std.mem.eql(u8, vals[9], "0") || !std.mem.eql(u8, vals[10], "auto") ||
            !std.mem.eql(u8, vals[11], "0") || !std.mem.eql(u8, vals[12], "stretch")) return "";
        return delegateCapSerialize(nctx.alloc, "mask", getCssShorthandLonghands("mask"), vals[0..8]) ?? "";
    }

    if (std.mem.eql(u8, key, "background")) {
        if (!containsIgnoreCase(vals[6], "border-area")) {
            return delegateCapSerialize(nctx.alloc, "background", getCssShorthandLonghands("background"), vals) ?? "";
        }
        const imgs = splitTopLevelComma(nctx.alloc, vals[0]);
        const poss = splitTopLevelComma(nctx.alloc, vals[1]);
        const sizes = splitTopLevelComma(nctx.alloc, vals[2]);
        const reps = splitTopLevelComma(nctx.alloc, vals[3]);
        const atts = splitTopLevelComma(nctx.alloc, vals[4]);
        const origs = splitTopLevelComma(nctx.alloc, vals[5]);
        const clips = splitTopLevelComma(nctx.alloc, vals[6]);
        const n = imgs.len;
        if (n == 0 || poss.len != n || sizes.len != n || reps.len != n || atts.len != n || origs.len != n || clips.len != n) return "";
        const col = vals[7];
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let i: usize = 0;
        while (i < n) : (i += 1) {
            let parts = ManagedVec<[]const u8>.init(nctx.alloc);
            const img = trimCss(imgs[i]);
            const pos = trimCss(poss[i]);
            const sz = trimCss(sizes[i]);
            const rep = trimCss(reps[i]);
            const att = trimCss(atts[i]);
            const orig = trimCss(origs[i]);
            const clip = trimCss(clips[i]);
            if (!std.mem.eql(u8, img, "none")) parts.push(img) catch {};
            if (!std.mem.eql(u8, pos, "0% 0%") || !std.mem.eql(u8, sz, "auto")) {
                if (!std.mem.eql(u8, sz, "auto")) parts.push(std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ pos, sz }) catch pos) catch {}
                else parts.push(pos) catch {};
            }
            if (!std.mem.eql(u8, rep, "repeat")) parts.push(rep) catch {};
            if (!std.mem.eql(u8, att, "scroll")) parts.push(att) catch {};
            if (std.mem.eql(u8, orig, "border-box") && (std.mem.eql(u8, clip, "border-area") || std.mem.eql(u8, clip, "border-area text"))) {
                parts.push(clip) catch {};
            } else if (!std.mem.eql(u8, orig, "padding-box") || !std.mem.eql(u8, clip, "border-box")) {
                if (std.mem.eql(u8, orig, clip)) parts.push(orig) catch {}
                else { parts.push(orig) catch {}; parts.push(clip) catch {}; }
            }
            if (i + 1 == n && col.len > 0 && !std.mem.eql(u8, col, "transparent") && !std.mem.eql(u8, col, "rgba(0, 0, 0, 0)")) {
                parts.push(col) catch {};
            }
            out.push(if (parts.items.len > 0) joinSlices(nctx.alloc, parts.items, " ") else "none") catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }

    if (std.mem.eql(u8, key, "grid-row") || std.mem.eql(u8, key, "grid-column")) {
        if (indexOfChar(vals[0], '\\') == null && indexOfChar(vals[1], '\\') == null) {
            return delegateCapSerialize(nctx.alloc, key, getCssShorthandLonghands(key), vals) ?? "";
        }
        const s = vals[0];
        const e = vals[1];
        const ps = parseGridLine(nctx.alloc, s);
        const def_e = if (ps != null && ps.?.is_pure_ident) s else "auto";
        return if (std.mem.eql(u8, e, def_e)) s else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ s, e }) catch s);
    }

    if (std.mem.eql(u8, key, "grid-area")) {
        if (indexOfChar(vals[0], '\\') == null && indexOfChar(vals[1], '\\') == null &&
            indexOfChar(vals[2], '\\') == null && indexOfChar(vals[3], '\\') == null) {
            return delegateCapSerialize(nctx.alloc, key, getCssShorthandLonghands(key), vals) ?? "";
        }
        const rs = vals[0];
        const cs = vals[1];
        const re = vals[2];
        const ce = vals[3];
        const prs = parseGridLine(nctx.alloc, rs);
        const pcs = parseGridLine(nctx.alloc, cs);
        const def_cs = if (prs != null && prs.?.is_pure_ident) rs else "auto";
        const def_re = if (prs != null && prs.?.is_pure_ident) rs else "auto";
        const def_ce = if (pcs != null && pcs.?.is_pure_ident) cs else "auto";
        if (!std.mem.eql(u8, ce, def_ce)) return std.fmt.allocPrint(nctx.alloc, "{s} / {s} / {s} / {s}", .{ rs, cs, re, ce }) catch rs;
        if (!std.mem.eql(u8, re, def_re)) return std.fmt.allocPrint(nctx.alloc, "{s} / {s} / {s}", .{ rs, cs, re }) catch rs;
        if (!std.mem.eql(u8, cs, def_cs)) return std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ rs, cs }) catch rs;
        return rs;
    }

    if (std.mem.eql(u8, key, "grid-template")) {
        if (std.mem.eql(u8, vals[2], "none") || indexOfChar(vals[0], '[') == null) {
            return delegateCapSerialize(nctx.alloc, key, getCssShorthandLonghands(key), vals) ?? "";
        }
        return serializeGridTemplateWithBrackets(nctx.alloc, vals[0], vals[1], vals[2]);
    }

    if (std.mem.eql(u8, key, "grid")) {
        if (std.mem.eql(u8, vals[2], "none") || indexOfChar(vals[0], '[') == null) {
            return delegateCapSerialize(nctx.alloc, key, getCssShorthandLonghands(key), vals) ?? "";
        }
        if (std.mem.eql(u8, vals[3], "row") && std.mem.eql(u8, vals[4], "auto") && std.mem.eql(u8, vals[5], "auto")) {
            return serializeGridTemplateWithBrackets(nctx.alloc, vals[0], vals[1], vals[2]);
        }
        return "";
    }

    if (std.mem.eql(u8, key, "font")) {
        for (v of vals) if (isCssWideKw5(v) || eqlIgnoreCase(v, "revert-rule")) return "";
        return delegateCapSerialize(nctx.alloc, "font", getCssShorthandLonghands("font"), vals) ?? "";
    }

    // 3. WPT-extended / not-yet-upstreamed shorthand serialization branches.
    if (std.mem.eql(u8, key, "contain-intrinsic-size")) {
        return if (std.mem.eql(u8, vals[0], vals[1])) vals[0] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch vals[0]);
    }
    if (std.mem.eql(u8, key, "grid-lanes")) {
        return serializeGridLanesFromLonghands(nctx.alloc, vals[0], vals[1], vals[2], vals[3]);
    }
    if (std.mem.eql(u8, key, "text-decoration")) {
        return normalizeCssSpecifiedValue(nctx, "text-decoration", joinSlices(nctx.alloc, vals, " "));
    }
    if (std.mem.eql(u8, key, "border-top-radius") || std.mem.eql(u8, key, "border-bottom-radius") ||
        std.mem.eql(u8, key, "border-left-radius") || std.mem.eql(u8, key, "border-right-radius") ||
        std.mem.eql(u8, key, "border-block-start-radius") || std.mem.eql(u8, key, "border-block-end-radius") ||
        std.mem.eql(u8, key, "border-inline-start-radius") || std.mem.eql(u8, key, "border-inline-end-radius")) {
        const p0 = splitCssTokens(nctx.alloc, vals[0]);
        const p1 = splitCssTokens(nctx.alloc, vals[1]);
        const h0 = if (p0.len >= 1) p0[0] else "0px";
        const v0 = if (p0.len >= 2) p0[1] else h0;
        const h1 = if (p1.len >= 1) p1[0] else "0px";
        const v1 = if (p1.len >= 2) p1[1] else h1;
        const hs = if (std.mem.eql(u8, h0, h1)) h0 else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ h0, h1 }) catch h0);
        const vs = if (std.mem.eql(u8, v0, v1)) v0 else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ v0, v1 }) catch v0);
        return if (std.mem.eql(u8, hs, vs)) hs else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ hs, vs }) catch hs);
    }
    if (std.mem.eql(u8, key, "font-variant")) {
        let all_normal = true;
        for (v of vals) if (!std.mem.eql(u8, v, "normal")) { all_normal = false; break; }
        if (all_normal) return "normal";
        if (std.mem.eql(u8, vals[0], "none")) {
            let rest_normal = true;
            for (v of vals[1..]) if (!std.mem.eql(u8, v, "normal")) { rest_normal = false; break; }
            return if (rest_normal) "none" else "";
        }
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        for (v of vals) if (!std.mem.eql(u8, v, "normal")) out.push(v) catch {};
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "position-try")) {
        return if (std.mem.eql(u8, vals[0], "normal")) vals[1] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch vals[1]);
    }
    if (std.mem.eql(u8, key, "border-image")) {
        const src = vals[0];
        const slice = vals[1];
        const width = vals[2];
        const outset = vals[3];
        const rep = vals[4];
        if (std.mem.eql(u8, src, "none") && std.mem.eql(u8, slice, "100%") && std.mem.eql(u8, width, "1") && std.mem.eql(u8, outset, "0") && std.mem.eql(u8, rep, "stretch")) {
            return "none";
        }
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        if (!std.mem.eql(u8, src, "none")) out.push(src) catch {};
        if (!std.mem.eql(u8, slice, "100%") || !std.mem.eql(u8, width, "1") || !std.mem.eql(u8, outset, "0")) {
            let s: []const u8 = slice;
            if (!std.mem.eql(u8, outset, "0")) {
                const w_part = if (!std.mem.eql(u8, width, "1")) (std.fmt.allocPrint(nctx.alloc, " / {s}", .{ width }) catch "") else " /";
                s = std.fmt.allocPrint(nctx.alloc, "{s}{s} / {s}", .{ slice, w_part, outset }) catch slice;
            } else if (!std.mem.eql(u8, width, "1")) {
                s = std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ slice, width }) catch slice;
            }
            out.push(s) catch {};
        }
        if (!std.mem.eql(u8, rep, "stretch")) out.push(rep) catch {};
        return joinSlices(nctx.alloc, out.items, " ");
    }
    if (std.mem.eql(u8, key, "text-emphasis")) {
        return if (std.mem.eql(u8, vals[1], "currentcolor")) vals[0] else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch vals[0]);
    }
    if (std.mem.eql(u8, key, "animation")) {
        if (!eqlIgnoreCase(vals[8], "auto") || !eqlIgnoreCase(vals[9], "normal") || !eqlIgnoreCase(vals[10], "normal")) return "";
        let split_vals: [8][]const []const u8 = undefined;
        let k: usize = 0;
        while (k < 8) : (k += 1) split_vals[k] = splitTopLevelComma(nctx.alloc, vals[k]);
        const n = split_vals[0].len;
        k = 1;
        while (k < 8) : (k += 1) if (split_vals[k].len != n) return "";
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const du = split_vals[0][i];
            const tf = split_vals[1][i];
            const dl = split_vals[2][i];
            const it = split_vals[3][i];
            const dr = split_vals[4][i];
            const fl = split_vals[5][i];
            const pl = split_vals[6][i];
            const nm = split_vals[7][i];
            const nm_low = toLowerAlloc(nctx.alloc, nm);
            const nm_not_none = !std.mem.eql(u8, nm, "none");
            const is_tf_kw = std.mem.eql(u8, nm_low, "linear") || std.mem.eql(u8, nm_low, "ease") || std.mem.eql(u8, nm_low, "ease-in") || std.mem.eql(u8, nm_low, "ease-out") || std.mem.eql(u8, nm_low, "ease-in-out") || std.mem.eql(u8, nm_low, "step-start") || std.mem.eql(u8, nm_low, "step-end");
            const is_dir_kw = std.mem.eql(u8, nm_low, "normal") || std.mem.eql(u8, nm_low, "reverse") || std.mem.eql(u8, nm_low, "alternate") || std.mem.eql(u8, nm_low, "alternate-reverse");
            const is_fill_kw = std.mem.eql(u8, nm_low, "none") || std.mem.eql(u8, nm_low, "forwards") || std.mem.eql(u8, nm_low, "backwards") || std.mem.eql(u8, nm_low, "both");
            const is_play_kw = std.mem.eql(u8, nm_low, "running") || std.mem.eql(u8, nm_low, "paused");
            let parts = ManagedVec<[]const u8>.init(nctx.alloc);
            if ((!std.mem.eql(u8, du, "auto") && !std.mem.eql(u8, du, "0s")) || !std.mem.eql(u8, dl, "0s")) {
                parts.push(if (std.mem.eql(u8, du, "auto")) "0s" else du) catch {};
            }
            if (!std.mem.eql(u8, tf, "ease") || (nm_not_none && is_tf_kw)) parts.push(tf) catch {};
            if (!std.mem.eql(u8, dl, "0s")) parts.push(dl) catch {};
            if (!std.mem.eql(u8, it, "1") || (nm_not_none && std.mem.eql(u8, nm_low, "infinite"))) parts.push(it) catch {};
            if (!std.mem.eql(u8, dr, "normal") || (nm_not_none && is_dir_kw)) parts.push(dr) catch {};
            if (!std.mem.eql(u8, fl, "none") || (nm_not_none && is_fill_kw)) parts.push(fl) catch {};
            if (!std.mem.eql(u8, pl, "running") || (nm_not_none && is_play_kw)) parts.push(pl) catch {};
            if (nm_not_none) parts.push(nm) catch {};
            out.push(if (parts.items.len > 0) joinSlices(nctx.alloc, parts.items, " ") else "none") catch {};
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    if (std.mem.eql(u8, key, "white-space")) {
        return normalizeCssSpecifiedValue(nctx, "white-space", std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch "");
    }
    if (std.mem.eql(u8, key, "text-spacing")) {
        if (std.mem.eql(u8, vals[0], "auto") && std.mem.eql(u8, vals[1], "auto")) return "auto";
        return normalizeCssSpecifiedValue(nctx, "text-spacing", std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch "");
    }
    if (std.mem.eql(u8, key, "text-wrap")) {
        if (std.mem.eql(u8, vals[0], "wrap") && std.mem.eql(u8, vals[1], "auto")) return "wrap";
        if (std.mem.eql(u8, vals[0], "wrap")) return vals[1];
        if (std.mem.eql(u8, vals[1], "auto")) return vals[0];
        return std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ vals[0], vals[1] }) catch vals[0];
    }
    if (std.mem.eql(u8, key, "row-rule") || std.mem.eql(u8, key, "rule")) {
        const cw = if (std.mem.eql(u8, vals[0], "medium") && (!std.mem.eql(u8, vals[1], "none") || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[0];
        const cst = if (std.mem.eql(u8, vals[1], "none") && (cw.len > 0 || !eqlIgnoreCase(vals[2], "currentcolor"))) "" else vals[1];
        const cc = if (eqlIgnoreCase(vals[2], "currentcolor")) "" else vals[2];
        let items: [3][]const u8 = [ cw, cst, cc ];
        const res = joinNonEmpty(nctx.alloc, items[0..], " ");
        return if (res.len > 0) res else "medium";
    }
    if (std.mem.eql(u8, key, "columns")) {
        const cw = vals[0];
        const cc = vals[1];
        const ch = vals[2];
        const wrap = vals[3];
        if (!std.mem.eql(u8, wrap, "auto")) return "";
        const left = if (std.mem.eql(u8, cw, "auto") && std.mem.eql(u8, cc, "auto")) "auto"
            else if (std.mem.eql(u8, cw, "auto")) cc
            else if (std.mem.eql(u8, cc, "auto")) cw
            else (std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ cw, cc }) catch cw);
        return if (std.mem.eql(u8, ch, "auto")) left else (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ left, ch }) catch left);
    }
    if (std.mem.eql(u8, key, "offset")) {
        const pos = vals[0];
        const pth = vals[1];
        const dist = vals[2];
        const rot = vals[3];
        const anc = vals[4];
        let path_group = ManagedVec<[]const u8>.init(nctx.alloc);
        if (!std.mem.eql(u8, pth, "none")) {
            path_group.push(pth) catch {};
            if (!std.mem.eql(u8, dist, "0px")) path_group.push(dist) catch {};
            if (!std.mem.eql(u8, rot, "auto")) path_group.push(rot) catch {};
        } else if (!std.mem.eql(u8, dist, "0px") || !std.mem.eql(u8, rot, "auto")) {
            return "";
        }
        let left_parts = ManagedVec<[]const u8>.init(nctx.alloc);
        if (!std.mem.eql(u8, pos, "normal")) left_parts.push(pos) catch {};
        for (pg of path_group.items) left_parts.push(pg) catch {};
        const left = if (left_parts.items.len > 0) joinSlices(nctx.alloc, left_parts.items, " ") else "none";
        return if (!std.mem.eql(u8, anc, "auto")) (std.fmt.allocPrint(nctx.alloc, "{s} / {s}", .{ left, anc }) catch left) else left;
    }
    if (std.mem.eql(u8, key, "animation-range")) {
        const rs_arr = splitTopLevelComma(nctx.alloc, vals[0]);
        const re_arr = splitTopLevelComma(nctx.alloc, vals[1]);
        const n = @max(rs_arr.len, re_arr.len);
        let out = ManagedVec<[]const u8>.init(nctx.alloc);
        let i: usize = 0;
        while (i < n) : (i += 1) {
            const rs = trimCss(rs_arr[i % rs_arr.len]);
            const re = trimCss(re_arr[i % re_arr.len]);
            const rs_toks = splitCssTokens(nctx.alloc, rs);
            const re_toks = splitCssTokens(nctx.alloc, re);
            const rs_range = if (rs_toks.len >= 1 && isAnimRangeName(toLowerAlloc(nctx.alloc, rs_toks[0]))) toLowerAlloc(nctx.alloc, rs_toks[0]) else "";
            if (std.mem.eql(u8, rs, "normal") && std.mem.eql(u8, re, "normal")) {
                out.push("normal") catch {};
            } else if (std.mem.eql(u8, re, "normal") && rs_range.len == 0 && rs_toks.len == 1) {
                out.push(rs) catch {};
            } else if (rs_range.len > 0 && rs_toks.len == 1 && ((re_toks.len == 1 && eqlIgnoreCase(re_toks[0], rs_range)) || (re_toks.len == 2 && eqlIgnoreCase(re_toks[0], rs_range) && std.mem.eql(u8, re_toks[1], "100%")))) {
                out.push(rs) catch {};
            } else {
                out.push(std.fmt.allocPrint(nctx.alloc, "{s} {s}", .{ rs, re }) catch rs) catch {};
            }
        }
        return joinSlices(nctx.alloc, out.items, ", ");
    }
    return joinSlices(nctx.alloc, vals, " ");
}
