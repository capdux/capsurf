// src/css/cascade/containers.cp
// Container queries (`@container`), anchored/style queries, pseudo-rule decls, and `computeStylesWithContainers`.

import { ManagedVec } from "cap:col";
import {
    Document,
    NodeData,
    NodeType,
    NodeId,
    NULL_NODE,
} from "../../dom/dom.cp";
import { SelectorList, Matcher } from "../matcher.cp";
import { HtmlTag } from "../../html/tags.cp";
import { parsePseudoContentValue, hasDynamicPseudoContent } from "../font_face.cp";
import {
    CssColor,
    CssLength,
    CssProperty,
    CssRule,
    CssRuleKind,
    CssStylesheetParser,
} from "cap:css";
import {
    CssCounterOp,
    parseCounterOps,
    Display,
    Visibility,
    cascadeViewportW,
    cascadeViewportH,
    hasVarCallIgnoreCase,
    sanitizeInlineStyle,
    parseViewportLength,
    resolveViewportUnitPx,
    PROP_DISPLAY,
    PROP_VISIBILITY,
    PROP_FONT_SIZE,
    PROP_COLOR,
    PROP_LINE_HEIGHT,
    PROP_FONT_FAMILY,
    PROP_FONT_WEIGHT,
    PROP_BORDER_COLLAPSE,
    PROP_BORDER_SPACING,
    PROP_CAPTION_SIDE,
    PROP_ACCENT_COLOR,
    PROP_WHITE_SPACE,
    PROP_TEXT_FILL_COLOR,
    PROP_CARET_COLOR,
    PROP_POINTER_EVENTS,
    PROP_COLOR_SCHEME,
    PROP_DIRECTION,
    PROP_TEXT_ALIGN,
    PROP_EMPTY_CELLS,
    PROP_WORD_SPACING,
    PROP_COLOR_INTERPOLATION_FILTERS,
    PROP_FONT_VARIANT_CAPS,
    PROP_FONT_FEATURE_SETTINGS,
    CqEval,
    isValidAnchoredFallbackValue,
    ContainerType,
    CustomProp,
} from "./types.cp";
import { parseColorTokenFromShorthand } from "./values.cp";
import { ComputedStyle } from "./computed_style.cp";
import { StyleRuleEntry, StyleSheet } from "./stylesheet.cp";
import {
    packWeight,
    packWeightLayered,
    hasSiblingFnIgnoreCase,
    resolveSiblingFnsInValue,
    findBeforeMarkerPseudo,
    findAfterMarkerPseudo,
    findBeforePseudo,
    findAfterPseudo,
    findWebkitScrollbarPseudo,
    findMarkerPseudo,
    findFirstLetterPseudo,
    findFirstLinePseudo,
    applyFirstLetterDecl,
    applyFirstLineDecl,
    findPlaceholderPseudo,
    findBackdropPseudo,
    setBackdropBackgroundColor,
    setBackdropVisibility,
    expandCssAttrInValue,
    findQuirksBodyElement,
    applyMarkerDecl,
    normalizePseudoBase,
} from "./engine_helpers.cp";
import { resolveCountersAndPseudo } from "./anim_counters.cp";
import { computeStylesInternal } from "./engine_core.cp";

pub fn evalContainerCalcExpr(expr_raw: []const u8, container_style: *const ComputedStyle, container_font_px: f32, root_font_px: f32, root_lh_px: f32): f32? {
    let s = std.mem.trim(u8, expr_raw, " \t\r\n");
    if (s.len == 0) return null;
    while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
        let d: i32 = 0;
        let wraps = true;
        let k: usize = 0;
        while (k + 1 < s.len) : (k += 1) {
            if (s[k] == '(') d += 1
            else if (s[k] == ')') {
                d -= 1;
                if (d == 0) { wraps = false; break; }
            }
        }
        if (!wraps) break;
        s = std.mem.trim(u8, s[1 .. s.len - 1], " \t\r\n");
    }
    // Pass 1: right-to-left + / - at depth 0 (with whitespace around operator for -)
    let depth: i32 = 0;
    let i: usize = s.len;
    while (i > 0) {
        i -= 1;
        const c = s[i];
        if (c == ')') depth += 1
        else if (c == '(') { if (depth > 0) depth -= 1; }
        else if (depth == 0 && (c == '+' || c == '-') && i > 0 && (s[i - 1] == ' ' || s[i - 1] == '\t' || s[i - 1] == ')') && i + 1 < s.len && (s[i + 1] == ' ' || s[i + 1] == '\t' || s[i + 1] == '(')) {
            if (lhs := evalContainerCalcExpr(s[0..i], container_style, container_font_px, root_font_px, root_lh_px)) {
                if (rhs := evalContainerCalcExpr(s[i + 1 ..], container_style, container_font_px, root_font_px, root_lh_px)) {
                    return if (c == '+') (lhs + rhs) else (lhs - rhs);
                }
            }
            return null;
        }
    }
    // Pass 2: right-to-left * / / at depth 0
    depth = 0;
    i = s.len;
    while (i > 0) {
        i -= 1;
        const c = s[i];
        if (c == ')') depth += 1
        else if (c == '(') { if (depth > 0) depth -= 1; }
        else if (depth == 0 && (c == '*' || c == '/') && i > 0 && i + 1 < s.len) {
            if (lhs := evalContainerCalcExpr(s[0..i], container_style, container_font_px, root_font_px, root_lh_px)) {
                if (rhs := evalContainerCalcExpr(s[i + 1 ..], container_style, container_font_px, root_font_px, root_lh_px)) {
                    if (c == '*') return lhs * rhs;
                    if (rhs == 0.0) return null;
                    return lhs / rhs;
                }
            }
            return null;
        }
    }
    return parseContainerLengthPx(s, container_style, container_font_px, root_font_px, root_lh_px);
}

pub fn parseContainerLengthPx(raw: []const u8, container_style: *const ComputedStyle, container_font_px: f32, root_font_px: f32, root_lh_px: f32): f32? {
    let var_buf: [1024]u8 = undefined;
    let syn_inv = false;
    let comp_inv = false;
    let s = std.mem.trim(u8, raw, " \t\r\n");
    if (ComputedStyle.hasVarCallIgnoreCase(s)) {
        s = container_style.resolveVarExprBuf(s, &var_buf, &syn_inv, &comp_inv);
        if (syn_inv || comp_inv) return null;
    }
    if (s.len == 0) return null;
    if (s.len >= 6 && std.ascii.startsWithIgnoreCase(s, "calc(") && s[s.len - 1] == ')') {
        return evalContainerCalcExpr(s[5 .. s.len - 1], container_style, container_font_px, root_font_px, root_lh_px);
    }
    if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "rlh") && !std.ascii.isAlphabetic(s[s.len - 4])) {
        const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_s) catch null) {
            return v * root_lh_px;
        }
    }
    if (s.len > 2 && std.ascii.endsWithIgnoreCase(s, "lh") && !std.ascii.isAlphabetic(s[s.len - 3])) {
        const num_s = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_s) catch null) {
            return v * container_style.resolvedLineHeight();
        }
    }
    if (s.len > 4 && std.ascii.endsWithIgnoreCase(s, "rcap") && !std.ascii.isAlphabetic(s[s.len - 5])) {
        const num_s = std.mem.trim(u8, s[0 .. s.len - 4], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_s) catch null) {
            return v * root_font_px * 0.8;
        }
    }
    if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "cap") && !std.ascii.isAlphabetic(s[s.len - 4])) {
        const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_s) catch null) {
            return v * container_font_px * 0.8;
        }
    }
    if (s.len > 3 && (std.ascii.endsWithIgnoreCase(s, "rex") || std.ascii.endsWithIgnoreCase(s, "rch")) && !std.ascii.isAlphabetic(s[s.len - 4])) {
        const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_s) catch null) {
            return v * root_font_px * 0.5;
        }
    }
    if (s.len > 3 && std.ascii.endsWithIgnoreCase(s, "ric") && !std.ascii.isAlphabetic(s[s.len - 4])) {
        const num_s = std.mem.trim(u8, s[0 .. s.len - 3], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_s) catch null) {
            return v * root_font_px;
        }
    }
    if (s.len > 2 && std.ascii.endsWithIgnoreCase(s, "ic") && !std.ascii.isAlphabetic(s[s.len - 3])) {
        const num_s = std.mem.trim(u8, s[0 .. s.len - 2], " \t\r\n");
        if (v := std.fmt.parseFloat(f32, num_s) catch null) {
            return v * container_font_px;
        }
    }
    if (l := CssLength.parse(s)) {
        const is_root_rel = std.ascii.endsWithIgnoreCase(s, "rem") ||
            std.ascii.endsWithIgnoreCase(s, "rex") ||
            std.ascii.endsWithIgnoreCase(s, "rcap") ||
            std.ascii.endsWithIgnoreCase(s, "rch") ||
            std.ascii.endsWithIgnoreCase(s, "ric") ||
            std.ascii.endsWithIgnoreCase(s, "rlh");
        const fpx = if (is_root_rel) root_font_px else container_font_px;
        return @floatCast(l.toPx(@as(f64, fpx), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH())));
    }
    if (vp := parseViewportLength(s)) {
        return @floatCast(resolveViewportUnitPx(vp.value, vp.kind, cascadeViewportW(), cascadeViewportH(), false));
    }
    return std.fmt.parseFloat(f32, s) catch null;
}

pub fn parseContainerRatio(raw: []const u8): f32? {
    const s = std.mem.trim(u8, raw, " \t\r\n");
    if (s.len == 0) return null;
    if (slash := std.mem.indexOfScalar(u8, s, '/')) {
        const num_s = std.mem.trim(u8, s[0..slash], " \t\r\n");
        const den_s = std.mem.trim(u8, s[slash + 1 ..], " \t\r\n");
        const num = std.fmt.parseFloat(f32, num_s) catch return null;
        const den = std.fmt.parseFloat(f32, den_s) catch return null;
        if (den <= 0.0 || num < 0.0) return null;
        return num / den;
    }
    const v = std.fmt.parseFloat(f32, s) catch return null;
    if (v < 0.0) return null;
    return v;
}

pub fn evalContainerRatioCompare(a: f32, op_kind: u8, b: f32): bool {
    return switch (op_kind) {
        1 => a > b + 0.0001,
        2 => a < b - 0.0001,
        3 => a >= b - 0.0001,
        4 => a <= b + 0.0001,
        5 => @abs(a - b) < 0.0001,
        * => false,
    };
}

pub fn hasStyleQueryIgnoreCase(raw: []const u8): bool {
    if (raw.len < 6) return false;
    let i: usize = 0;
    while (i + 6 <= raw.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(raw[i .. i + 6], "style(")) return true;
    }
    return false;
}

pub fn evalContainerCompare(a: f32, op_kind: u8, b: f32): bool {
    return switch (op_kind) {
        1 => a > b,
        2 => a < b,
        3 => a >= b,
        4 => a <= b,
        5 => @abs(a - b) < 0.01,
        * => false,
    };
}

pub fn findNextContainerCmpOp(s: []const u8, out_pos: *usize, out_len: *usize, out_kind: *u8): bool {
    let i: usize = 0;
    let p_depth: usize = 0;
    while (i < s.len) : (i += 1) {
        if (s[i] == '(') { p_depth += 1; continue; }
        if (s[i] == ')' && p_depth > 0) { p_depth -= 1; continue; }
        if (p_depth > 0) continue;
        if (s[i] == '>') {
            out_pos.* = i;
            if (i + 1 < s.len && s[i + 1] == '=') { out_len.* = 2; out_kind.* = 3; } else { out_len.* = 1; out_kind.* = 1; }
            return true;
        }
        if (s[i] == '<') {
            out_pos.* = i;
            if (i + 1 < s.len && s[i + 1] == '=') { out_len.* = 2; out_kind.* = 4; } else { out_len.* = 1; out_kind.* = 2; }
            return true;
        }
        if (s[i] == '=') {
            out_pos.* = i;
            out_len.* = 1;
            out_kind.* = 5;
            return true;
        }
    }
    return false;
}

pub fn stripOuterContainerParens(raw: []const u8): []const u8 {
    let s = std.mem.trim(u8, raw, " \t\r\n");
    while (s.len >= 2 && s[0] == '(' && s[s.len - 1] == ')') {
        let d: i32 = 0;
        let wraps = true;
        let k: usize = 0;
        while (k + 1 < s.len) : (k += 1) {
            if (s[k] == '(') {
                d += 1;
            } else if (s[k] == ')') {
                d -= 1;
                if (d == 0) {
                    wraps = false;
                    break;
                }
            }
        }
        if (!wraps) break;
        s = std.mem.trim(u8, s[1 .. s.len - 1], " \t\r\n");
    }
    return s;
}

pub fn hasTopLevelContainerCombinator(s: []const u8): bool {
    if (s.len >= 4 && std.ascii.eqlIgnoreCase(s[0..3], "not") && (s[3] == ' ' || s[3] == '\t' || s[3] == '\r' || s[3] == '\n' || s[3] == '(')) {
        return true;
    }
    let depth: i32 = 0;
    let pos: usize = 0;
    while (pos < s.len) : (pos += 1) {
        if (s[pos] == '(') {
            depth += 1;
        } else if (s[pos] == ')') {
            if (depth > 0) depth -= 1;
            if (depth == 0) {
                if (pos + 4 <= s.len && std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                    (pos + 4 == s.len || s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
                {
                    return true;
                }
                if (pos + 3 <= s.len && std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                    (pos + 3 == s.len || s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
                {
                    return true;
                }
            }
        } else if (depth == 0) {
            if (s[pos] == ',') return true;
            if (pos + 5 <= s.len &&
                (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                (s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
            {
                return true;
            }
            if (pos + 4 <= s.len &&
                (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                (s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
            {
                return true;
            }
        }
    }
    return false;
}

pub fn evalSingleContainerClause(clause_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): bool {
    const trimmed = std.mem.trim(u8, clause_raw, " \t\r\n");
    const s = stripOuterContainerParens(trimmed);
    if (s.len == 0) return false;
    if (s.len < trimmed.len && hasTopLevelContainerCombinator(s)) {
        return evalContainerCondition(s, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
    }

    if (s.len >= 7 && std.ascii.startsWithIgnoreCase(s, "style(") && s[s.len - 1] == ')') {
        let inner = std.mem.trim(u8, s[6 .. s.len - 1], " \t\r\n");
        while (inner.len >= 2 && inner[0] == '(' && inner[inner.len - 1] == ')') {
            inner = std.mem.trim(u8, inner[1 .. inner.len - 1], " \t\r\n");
        }
        if (inner.len == 0) return false;
        if (colon := std.mem.indexOfScalar(u8, inner, ':')) {
            const prop = std.mem.trim(u8, inner[0..colon], " \t\r\n");
            let expected = std.mem.trim(u8, inner[colon + 1 ..], " \t\r\n");
            if (!std.mem.startsWith(u8, prop, "--")) return false;
            let exp_buf: [1024]u8 = undefined;
            if (ComputedStyle.hasVarCallIgnoreCase(expected)) {
                let syn_inv = false;
                let comp_inv = false;
                expected = container_style.resolveVarExprBuf(expected, &exp_buf, &syn_inv, &comp_inv);
                if (syn_inv || comp_inv) return false;
            }
            let attr_buf: [1024]u8 = [0; 1024];
            expected = expandCssAttrInValue(expected, container_node, attr_buf[0..]);
            if (ComputedStyle.hasVarCallIgnoreCase(expected)) {
                let syn_inv_post = false;
                let comp_inv_post = false;
                expected = container_style.resolveVarExprBuf(expected, &exp_buf, &syn_inv_post, &comp_inv_post);
                if (syn_inv_post || comp_inv_post) return false;
            }
            expected = std.mem.trim(u8, expected, " \t\r\n");
            if (actual_raw := container_style.getCustomProp(prop)) {
                let actual = std.mem.trim(u8, actual_raw, " \t\r\n");
                let act_buf: [1024]u8 = undefined;
                if (ComputedStyle.hasVarCallIgnoreCase(actual)) {
                    let syn_inv2 = false;
                    let comp_inv2 = false;
                    actual = container_style.resolveVarExprBuf(actual, &act_buf, &syn_inv2, &comp_inv2);
                    if (syn_inv2 || comp_inv2) return false;
                }
                return std.mem.eql(u8, actual, expected);
            }
            return false;
        } else {
            if (!std.mem.startsWith(u8, inner, "--")) return false;
            if (actual_raw := container_style.getCustomProp(inner)) {
                return std.mem.trim(u8, actual_raw, " \t\r\n").len > 0;
            }
            return false;
        }
    }

    if (container_style.container_type != ContainerType.Size && container_style.container_type != ContainerType.InlineSize) return false;

    // Colon syntax: min-width: 500px, max-width: 800px, width: 500px, aspect-ratio: 16/9, orientation: landscape
    if (colon := std.mem.indexOfScalar(u8, s, ':')) {
        const prop = std.mem.trim(u8, s[0..colon], " \t\r\n");
        const val_s = std.mem.trim(u8, s[colon + 1 ..], " \t\r\n");
        if (std.ascii.eqlIgnoreCase(prop, "orientation")) {
            if (!has_block) return false;
            if (std.ascii.eqlIgnoreCase(val_s, "portrait")) return ch >= cw;
            if (std.ascii.eqlIgnoreCase(val_s, "landscape")) return cw > ch;
            return false;
        }
        if (std.ascii.eqlIgnoreCase(prop, "min-aspect-ratio")) {
            if (!has_block || ch <= 0.0) return false;
            const rhs = parseContainerRatio(val_s) orelse return false;
            return (cw / ch) >= rhs - 0.0001;
        }
        if (std.ascii.eqlIgnoreCase(prop, "max-aspect-ratio")) {
            if (!has_block || ch <= 0.0) return false;
            const rhs = parseContainerRatio(val_s) orelse return false;
            return (cw / ch) <= rhs + 0.0001;
        }
        if (std.ascii.eqlIgnoreCase(prop, "aspect-ratio")) {
            if (!has_block || ch <= 0.0) return false;
            const rhs = parseContainerRatio(val_s) orelse return false;
            return @abs((cw / ch) - rhs) < 0.0001;
        }
        const rhs_opt = parseContainerLengthPx(val_s, container_style, container_font_px, root_font_px, root_lh_px);
        if (rhs_opt == null) return false;
        const rhs = rhs_opt.?;
        if (std.ascii.eqlIgnoreCase(prop, "min-width") || std.ascii.eqlIgnoreCase(prop, "min-inline-size")) {
            return cw >= rhs;
        }
        if (std.ascii.eqlIgnoreCase(prop, "max-width") || std.ascii.eqlIgnoreCase(prop, "max-inline-size")) {
            return cw <= rhs;
        }
        if (std.ascii.eqlIgnoreCase(prop, "width") || std.ascii.eqlIgnoreCase(prop, "inline-size")) {
            return @abs(cw - rhs) < 0.01;
        }
        if (std.ascii.eqlIgnoreCase(prop, "min-height") || std.ascii.eqlIgnoreCase(prop, "min-block-size")) {
            return has_block && ch >= rhs;
        }
        if (std.ascii.eqlIgnoreCase(prop, "max-height") || std.ascii.eqlIgnoreCase(prop, "max-block-size")) {
            return has_block && ch <= rhs;
        }
        if (std.ascii.eqlIgnoreCase(prop, "height") || std.ascii.eqlIgnoreCase(prop, "block-size")) {
            return has_block && @abs(ch - rhs) < 0.01;
        }
        return false;
    }

    // Range syntax: width > 730px, 75px <= width <= 150px, etc.
    let op1_pos: usize = 0;
    let op1_len: usize = 0;
    let op1_kind: u8 = 0; // 1=>, 2=<, 3=>=, 4=<=, 5==
    if (!findNextContainerCmpOp(s, &op1_pos, &op1_len, &op1_kind)) return false;
    const lhs_s = std.mem.trim(u8, s[0..op1_pos], " \t\r\n");
    const rest_s = std.mem.trim(u8, s[op1_pos + op1_len ..], " \t\r\n");

    let op2_pos: usize = 0;
    let op2_len: usize = 0;
    let op2_kind: u8 = 0;
    if (findNextContainerCmpOp(rest_s, &op2_pos, &op2_len, &op2_kind)) {
        const both_lt = (op1_kind == 2 || op1_kind == 4) && (op2_kind == 2 || op2_kind == 4);
        const both_gt = (op1_kind == 1 || op1_kind == 3) && (op2_kind == 1 || op2_kind == 3);
        if (!both_lt && !both_gt) return false;
        const mid_s = std.mem.trim(u8, rest_s[0..op2_pos], " \t\r\n");
        const rhs_s = std.mem.trim(u8, rest_s[op2_pos + op2_len ..], " \t\r\n");
        if (std.ascii.eqlIgnoreCase(mid_s, "aspect-ratio")) {
            if (!has_block || ch <= 0.0) return false;
            const ratio_val = cw / ch;
            const r1 = parseContainerRatio(lhs_s) orelse return false;
            const r2 = parseContainerRatio(rhs_s) orelse return false;
            return evalContainerRatioCompare(r1, op1_kind, ratio_val) && evalContainerRatioCompare(ratio_val, op2_kind, r2);
        }
        let prop_val: f32 = 0.0;
        if (std.ascii.eqlIgnoreCase(mid_s, "width") || std.ascii.eqlIgnoreCase(mid_s, "inline-size")) {
            prop_val = cw;
        } else if (std.ascii.eqlIgnoreCase(mid_s, "height") || std.ascii.eqlIgnoreCase(mid_s, "block-size")) {
            if (!has_block) return false;
            prop_val = ch;
        } else {
            return false;
        }
        const v1 = parseContainerLengthPx(lhs_s, container_style, container_font_px, root_font_px, root_lh_px) orelse return false;
        const v2 = parseContainerLengthPx(rhs_s, container_style, container_font_px, root_font_px, root_lh_px) orelse return false;
        return evalContainerCompare(v1, op1_kind, prop_val) && evalContainerCompare(prop_val, op2_kind, v2);
    }

    if (std.ascii.eqlIgnoreCase(lhs_s, "aspect-ratio")) {
        if (!has_block || ch <= 0.0) return false;
        const r_cmp = parseContainerRatio(rest_s) orelse return false;
        return evalContainerRatioCompare(cw / ch, op1_kind, r_cmp);
    }
    if (std.ascii.eqlIgnoreCase(rest_s, "aspect-ratio")) {
        if (!has_block || ch <= 0.0) return false;
        const r_cmp = parseContainerRatio(lhs_s) orelse return false;
        return evalContainerRatioCompare(r_cmp, op1_kind, cw / ch);
    }

    let lhs_is_prop = false;
    let prop_val: f32 = 0.0;
    if (std.ascii.eqlIgnoreCase(lhs_s, "width") || std.ascii.eqlIgnoreCase(lhs_s, "inline-size")) {
        lhs_is_prop = true;
        prop_val = cw;
    } else if (std.ascii.eqlIgnoreCase(lhs_s, "height") || std.ascii.eqlIgnoreCase(lhs_s, "block-size")) {
        if (!has_block) return false;
        lhs_is_prop = true;
        prop_val = ch;
    }

    if (lhs_is_prop) {
        const cmp_v = parseContainerLengthPx(rest_s, container_style, container_font_px, root_font_px, root_lh_px) orelse return false;
        return evalContainerCompare(prop_val, op1_kind, cmp_v);
    } else {
        const cmp_v = parseContainerLengthPx(lhs_s, container_style, container_font_px, root_font_px, root_lh_px) orelse return false;
        if (std.ascii.eqlIgnoreCase(rest_s, "width") || std.ascii.eqlIgnoreCase(rest_s, "inline-size")) {
            prop_val = cw;
        } else if (std.ascii.eqlIgnoreCase(rest_s, "height") || std.ascii.eqlIgnoreCase(rest_s, "block-size")) {
            if (!has_block) return false;
            prop_val = ch;
        } else {
            return false;
        }
        return evalContainerCompare(cmp_v, op1_kind, prop_val);
    }
}

pub fn evalContainerAndClause(cond_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): bool {
    const s = std.mem.trim(u8, cond_raw, " \t\r\n");
    if (s.len == 0) return false;
    if (s.len >= 4 && std.ascii.eqlIgnoreCase(s[0..3], "not") && (s[3] == ' ' || s[3] == '\t' || s[3] == '\r' || s[3] == '\n' || s[3] == '(')) {
        return !evalContainerAndClause(s[3..], container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
    }
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let any_clause = false;
    while (pos < s.len) : (pos += 1) {
        if (s[pos] == '(') {
            depth += 1;
        } else if (s[pos] == ')') {
            if (depth > 0) depth -= 1;
            if (depth == 0 && pos + 4 <= s.len &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                (pos + 4 == s.len || s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
            {
                const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                if (seg.len > 0) {
                    any_clause = true;
                    if (!evalSingleContainerClause(seg, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return false;
                }
                seg_start = pos + 4;
                pos += 3;
            }
        } else if (depth == 0 && pos + 5 <= s.len &&
            (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
            std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
            (s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '(')) {
            const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
            if (seg.len > 0) {
                any_clause = true;
                if (!evalSingleContainerClause(seg, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return false;
            }
            seg_start = pos + 4;
            pos += 3;
        }
    }
    const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
    if (tail.len > 0) {
        any_clause = true;
        if (!evalSingleContainerClause(tail, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return false;
    }
    return any_clause;
}

pub fn evalContainerOrClause(cond_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): bool {
    const s = std.mem.trim(u8, cond_raw, " \t\r\n");
    if (s.len == 0) return false;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    while (pos < s.len) : (pos += 1) {
        if (s[pos] == '(') {
            depth += 1;
        } else if (s[pos] == ')') {
            if (depth > 0) depth -= 1;
            if (depth == 0 && pos + 3 <= s.len &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                (pos + 3 == s.len || s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
            {
                const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                if (seg.len > 0 && evalContainerAndClause(seg, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return true;
                seg_start = pos + 3;
                pos += 2;
            }
        } else if (depth == 0 && pos + 4 <= s.len &&
            (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
            std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
            (s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '(')) {
            const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
            if (seg.len > 0 && evalContainerAndClause(seg, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) return true;
            seg_start = pos + 3;
            pos += 2;
        }
    }
    const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
    return tail.len > 0 && evalContainerAndClause(tail, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
}

pub fn evalAnchoredFeature3(clause_raw: []const u8): CqEval {
    const s = stripOuterContainerParens(std.mem.trim(u8, clause_raw, " \t\r\n"));
    if (s.len == 0) return CqEval.Unknown;
    if (hasTopLevelContainerCombinator(s)) {
        return evalAnchoredOrClause3(s);
    }
    if (std.ascii.eqlIgnoreCase(s, "fallback")) {
        return CqEval.False;
    }
    if (colon := std.mem.indexOfScalar(u8, s, ':')) {
        const feat = std.mem.trim(u8, s[0..colon], " \t\r\n");
        const val = std.mem.trim(u8, s[colon + 1 ..], " \t\r\n");
        if (std.ascii.eqlIgnoreCase(feat, "fallback")) {
            return if (isValidAnchoredFallbackValue(val)) CqEval.False else CqEval.Unknown;
        }
        return CqEval.Unknown;
    }
    return CqEval.Unknown;
}

pub fn evalAnchoredAndClause3(cond_raw: []const u8): CqEval {
    const s = std.mem.trim(u8, cond_raw, " \t\r\n");
    if (s.len == 0) return CqEval.Unknown;
    if (s.len >= 4 && std.ascii.eqlIgnoreCase(s[0..3], "not") && (s[3] == ' ' || s[3] == '\t' || s[3] == '\r' || s[3] == '\n' || s[3] == '(')) {
        const sub = evalAnchoredAndClause3(s[3..]);
        if (sub == CqEval.True) return CqEval.False;
        if (sub == CqEval.False) return CqEval.True;
        return CqEval.Unknown;
    }
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let any_clause = false;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        if (s[pos] == '(') {
            depth += 1;
        } else if (s[pos] == ')') {
            if (depth > 0) depth -= 1;
            if (depth == 0 && pos + 4 <= s.len &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                (pos + 4 == s.len || s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
            {
                const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                if (seg.len > 0) {
                    any_clause = true;
                    const r = evalAnchoredFeature3(seg);
                    if (r == CqEval.False) return CqEval.False;
                    if (r == CqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 4;
                pos += 3;
            }
        } else if (depth == 0 && pos + 5 <= s.len &&
            (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
            std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
            (s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
        {
            const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
            if (seg.len > 0) {
                any_clause = true;
                const r = evalAnchoredFeature3(seg);
                if (r == CqEval.False) return CqEval.False;
                if (r == CqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 4;
            pos += 3;
        }
    }
    const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
    if (tail.len > 0) {
        any_clause = true;
        const r = evalAnchoredFeature3(tail);
        if (r == CqEval.False) return CqEval.False;
        if (r == CqEval.Unknown) saw_unknown = true;
    }
    if (!any_clause) return CqEval.Unknown;
    return if (saw_unknown) CqEval.Unknown else CqEval.True;
}

pub fn evalAnchoredOrClause3(cond_raw: []const u8): CqEval {
    const s = std.mem.trim(u8, cond_raw, " \t\r\n");
    if (s.len == 0) return CqEval.Unknown;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        if (s[pos] == '(') {
            depth += 1;
        } else if (s[pos] == ')') {
            if (depth > 0) depth -= 1;
            if (depth == 0 && pos + 3 <= s.len &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                (pos + 3 == s.len || s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
            {
                const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                if (seg.len > 0) {
                    const r = evalAnchoredAndClause3(seg);
                    if (r == CqEval.True) return CqEval.True;
                    if (r == CqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 3;
                pos += 2;
            }
        } else if (depth == 0 && pos + 4 <= s.len &&
            (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
            std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
            (s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
        {
            const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
            if (seg.len > 0) {
                const r = evalAnchoredAndClause3(seg);
                if (r == CqEval.True) return CqEval.True;
                if (r == CqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 3;
            pos += 2;
        }
    }
    const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
    if (tail.len > 0) {
        const r = evalAnchoredAndClause3(tail);
        if (r == CqEval.True) return CqEval.True;
        if (r == CqEval.Unknown) saw_unknown = true;
    }
    return if (saw_unknown) CqEval.Unknown else CqEval.False;
}

pub fn isCqIdentChar(c: u8): bool {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

pub fn hasRandomCallInCq(s: []const u8): bool {
    let i: usize = 0;
    while (i + 7 <= s.len) : (i += 1) {
        if (i == 0 || !isCqIdentChar(s[i - 1])) {
            if (std.ascii.eqlIgnoreCase(s[i .. i + 7], "random(")) return true;
            if (i + 12 <= s.len && std.ascii.eqlIgnoreCase(s[i .. i + 12], "random-item(")) return true;
        }
    }
    return false;
}

pub fn evalSingleContainerClause3(clause_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): CqEval {
    const trimmed = std.mem.trim(u8, clause_raw, " \t\r\n");
    const s = stripOuterContainerParens(trimmed);
    if (s.len == 0) return CqEval.False;
    if (s.len < trimmed.len && hasTopLevelContainerCombinator(s)) {
        return evalContainerCondition3(s, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
    }
    if (hasRandomCallInCq(s)) {
        return CqEval.Unknown;
    }
    if (s.len >= 10 && std.ascii.startsWithIgnoreCase(s, "anchored(") && s[s.len - 1] == ')') {
        return evalAnchoredOrClause3(s[9 .. s.len - 1]);
    }
    if (s.len >= 7 && std.ascii.startsWithIgnoreCase(s, "style(") && s[s.len - 1] == ')') {
        const inner = std.mem.trim(u8, s[6 .. s.len - 1], " \t\r\n");
        if (inner.len >= 9 && std.ascii.startsWithIgnoreCase(inner, "anchored(")) {
            return CqEval.Unknown;
        }
    }
    return if (evalSingleContainerClause(clause_raw, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px)) CqEval.True else CqEval.False;
}

pub fn evalContainerAndClause3(cond_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): CqEval {
    const s = std.mem.trim(u8, cond_raw, " \t\r\n");
    if (s.len == 0) return CqEval.False;
    if (s.len >= 4 && std.ascii.eqlIgnoreCase(s[0..3], "not") && (s[3] == ' ' || s[3] == '\t' || s[3] == '\r' || s[3] == '\n' || s[3] == '(')) {
        const sub = evalContainerAndClause3(s[3..], container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
        if (sub == CqEval.True) return CqEval.False;
        if (sub == CqEval.False) return CqEval.True;
        return CqEval.Unknown;
    }
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let any_clause = false;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        if (s[pos] == '(') {
            depth += 1;
        } else if (s[pos] == ')') {
            if (depth > 0) depth -= 1;
            if (depth == 0 && pos + 4 <= s.len &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
                (pos + 4 == s.len || s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '('))
            {
                const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                if (seg.len > 0) {
                    any_clause = true;
                    const r = evalSingleContainerClause3(seg, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                    if (r == CqEval.False) return CqEval.False;
                    if (r == CqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 4;
                pos += 3;
            }
        } else if (depth == 0 && pos + 5 <= s.len &&
            (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
            std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 4], "and") &&
            (s[pos + 4] == ' ' || s[pos + 4] == '\t' || s[pos + 4] == '\r' || s[pos + 4] == '\n' || s[pos + 4] == '(')) {
            const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
            if (seg.len > 0) {
                any_clause = true;
                const r = evalSingleContainerClause3(seg, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                if (r == CqEval.False) return CqEval.False;
                if (r == CqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 4;
            pos += 3;
        }
    }
    const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
    if (tail.len > 0) {
        any_clause = true;
        const r = evalSingleContainerClause3(tail, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
        if (r == CqEval.False) return CqEval.False;
        if (r == CqEval.Unknown) saw_unknown = true;
    }
    if (!any_clause) return CqEval.False;
    return if (saw_unknown) CqEval.Unknown else CqEval.True;
}

pub fn evalContainerOrClause3(cond_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): CqEval {
    const s = std.mem.trim(u8, cond_raw, " \t\r\n");
    if (s.len == 0) return CqEval.False;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        if (s[pos] == '(') {
            depth += 1;
        } else if (s[pos] == ')') {
            if (depth > 0) depth -= 1;
            if (depth == 0 && pos + 3 <= s.len &&
                std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
                (pos + 3 == s.len || s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '('))
            {
                const seg = std.mem.trim(u8, s[seg_start .. pos + 1], " \t\r\n");
                if (seg.len > 0) {
                    const r = evalContainerAndClause3(seg, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                    if (r == CqEval.True) return CqEval.True;
                    if (r == CqEval.Unknown) saw_unknown = true;
                }
                seg_start = pos + 3;
                pos += 2;
            }
        } else if (depth == 0 && pos + 4 <= s.len &&
            (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n') &&
            std.ascii.eqlIgnoreCase(s[pos + 1 .. pos + 3], "or") &&
            (s[pos + 3] == ' ' || s[pos + 3] == '\t' || s[pos + 3] == '\r' || s[pos + 3] == '\n' || s[pos + 3] == '(')) {
            const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
            if (seg.len > 0) {
                const r = evalContainerAndClause3(seg, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                if (r == CqEval.True) return CqEval.True;
                if (r == CqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 3;
            pos += 2;
        }
    }
    const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
    if (tail.len > 0) {
        const r = evalContainerAndClause3(tail, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
        if (r == CqEval.True) return CqEval.True;
        if (r == CqEval.Unknown) saw_unknown = true;
    }
    return if (saw_unknown) CqEval.Unknown else CqEval.False;
}

pub fn evalContainerCondition3(cond_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): CqEval {
    const s = std.mem.trim(u8, cond_raw, " \t\r\n");
    if (s.len == 0) return CqEval.False;
    let pos: usize = 0;
    let seg_start: usize = 0;
    let depth: i32 = 0;
    let saw_unknown = false;
    while (pos < s.len) : (pos += 1) {
        if (s[pos] == '(') {
            depth += 1;
        } else if (s[pos] == ')') {
            if (depth > 0) depth -= 1;
        } else if (depth == 0 && s[pos] == ',') {
            const seg = std.mem.trim(u8, s[seg_start..pos], " \t\r\n");
            if (seg.len > 0) {
                const r = evalContainerOrClause3(seg, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
                if (r == CqEval.True) return CqEval.True;
                if (r == CqEval.Unknown) saw_unknown = true;
            }
            seg_start = pos + 1;
        }
    }
    const tail = std.mem.trim(u8, s[seg_start..], " \t\r\n");
    if (tail.len > 0) {
        const r = evalContainerOrClause3(tail, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px);
        if (r == CqEval.True) return CqEval.True;
        if (r == CqEval.Unknown) saw_unknown = true;
    }
    return if (saw_unknown) CqEval.Unknown else CqEval.False;
}

pub fn evalContainerCondition(cond_raw: []const u8, container_node: *const NodeData, container_style: *const ComputedStyle, cw: f32, ch: f32, has_block: bool, container_font_px: f32, root_font_px: f32, root_lh_px: f32): bool {
    return evalContainerCondition3(cond_raw, container_node, container_style, cw, ch, has_block, container_font_px, root_font_px, root_lh_px) == CqEval.True;
}

pub fn applyPseudoRuleDecl(
    st: *ComputedStyle,
    matched_before: bool,
    matched_after: bool,
    decl: *const CssProperty,
    effective_root_font_px: f32,
) {
    if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
        if (matched_before) {
            if (hasDynamicPseudoContent(decl.value)) {
                const elen = @min(decl.value.len, 128);
                std.mem.copyForwards(u8, st.before_content_expr_buf[0..elen], decl.value[0..elen]);
                st.before_content_expr_len = elen;
                st.has_before_content = true;
            } else if (clen := parsePseudoContentValue(decl.value, st.before_content_buf[0..])) {
                st.before_content_len = clen;
                st.before_content_expr_len = 0;
                st.has_before_content = true;
            } else {
                st.before_content_len = 0;
                st.before_content_expr_len = 0;
                st.has_before_content = false;
            }
        }
        if (matched_after) {
            if (hasDynamicPseudoContent(decl.value)) {
                const elen = @min(decl.value.len, 128);
                std.mem.copyForwards(u8, st.after_content_expr_buf[0..elen], decl.value[0..elen]);
                st.after_content_expr_len = elen;
                st.has_after_content = true;
            } else if (clen := parsePseudoContentValue(decl.value, st.after_content_buf[0..])) {
                st.after_content_len = clen;
                st.after_content_expr_len = 0;
                st.has_after_content = true;
            } else {
                st.after_content_len = 0;
                st.after_content_expr_len = 0;
                st.has_after_content = false;
            }
        }
    } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
        if (v := Visibility.parse(decl.value)) {
            if (matched_before) st.before_visibility = v;
            if (matched_after) st.after_visibility = v;
        }
    } else if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
        if (d := Display.parse(decl.value)) {
            if (matched_before) st.before_display = d;
            if (matched_after) st.after_display = d;
        }
    } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-reset")) {
        let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
        const cnt = parseCounterOps(decl.value, 0, true, &tmp_ops);
        const take = @min(cnt, 2);
        if (matched_before) {
            let ci_op: usize = 0;
            while (ci_op < take) : (ci_op += 1) st.before_counter_resets[ci_op] = tmp_ops[ci_op];
            st.before_counter_reset_count = take;
        }
        if (matched_after) {
            let ci_op: usize = 0;
            while (ci_op < take) : (ci_op += 1) st.after_counter_resets[ci_op] = tmp_ops[ci_op];
            st.after_counter_reset_count = take;
        }
    } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-increment")) {
        let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
        const cnt = parseCounterOps(decl.value, 1, false, &tmp_ops);
        const take = @min(cnt, 2);
        if (matched_before) {
            let ci_op: usize = 0;
            while (ci_op < take) : (ci_op += 1) st.before_counter_incs[ci_op] = tmp_ops[ci_op];
            st.before_counter_inc_count = take;
        }
        if (matched_after) {
            let ci_op: usize = 0;
            while (ci_op < take) : (ci_op += 1) st.after_counter_incs[ci_op] = tmp_ops[ci_op];
            st.after_counter_inc_count = take;
        }
    } else if (std.ascii.eqlIgnoreCase(decl.name, "counter-set")) {
        let tmp_ops: [4]CssCounterOp = [CssCounterOp{}; 4];
        const cnt = parseCounterOps(decl.value, 0, false, &tmp_ops);
        const take = @min(cnt, 2);
        if (matched_before) {
            let ci_op: usize = 0;
            while (ci_op < take) : (ci_op += 1) st.before_counter_sets[ci_op] = tmp_ops[ci_op];
            st.before_counter_set_count = take;
        }
        if (matched_after) {
            let ci_op: usize = 0;
            while (ci_op < take) : (ci_op += 1) st.after_counter_sets[ci_op] = tmp_ops[ci_op];
            st.after_counter_set_count = take;
        }
    } else {
        st.applyPseudoStyleDecl(matched_before, matched_after, decl.name, decl.value, effective_root_font_px);
    }
}

pub fn setWebkitScrollbarHidden(st: *ComputedStyle) {
    st.webkit_scrollbar_hidden = true;
}


pub fn setAccentColorSlot(st: *ComputedStyle, w: u64, c: CssColor) {
    if (st.tryClaimSlot(PROP_ACCENT_COLOR, w)) {
        st.has_accent_color = true;
        st.accent_color = c;
    }
}

pub fn setPlaceholderColor(st: *ComputedStyle, c: CssColor) {
    st.placeholder_color = c;
    st.has_placeholder_color = true;
}

pub fn containerMatchesName(anc_cname: []const u8, req_name: []const u8): bool {
    if (req_name.len == 0) return true;
    if (anc_cname.len == 0) return false;
    let it = std.mem.tokenizeAny(u8, anc_cname, " \t\r\n");
    while (tok := it.next()) {
        if (std.mem.eql(u8, tok, req_name)) return true;
    }
    return false;
}

pub fn applyContainerDecl(st: *ComputedStyle, node: *const NodeData, decl: *const CssProperty, weight: u64, root_font_px: f32) {
    const dname = std.mem.trim(u8, decl.name, " \t\r\n");
    const dval = std.mem.trim(u8, decl.value, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(dname, "display") && std.ascii.eqlIgnoreCase(dval, "revert")) {
        if (st.tryClaimSlot(PROP_DISPLAY, weight)) {
            let ua_st = ComputedStyle{};
            ua_st.initForNode(node, null);
            st.display = ua_st.display;
        }
        return;
    }
    st.applyProperty(decl, weight, root_font_px);
}

/// Recomputes styles including `@container` queries resolved against the laid-out ancestor container boxes.
pub fn computeStylesWithContainers(
    doc: *const Document,
    sheet: *const StyleSheet,
    out_styles: []ComputedStyle,
    box_widths: []const f32,
    box_heights: []const f32,
    root_font_px: f32,
) {
    computeStylesInternal(doc, sheet, out_styles, box_widths, box_heights, root_font_px);
    if (sheet.container_rule_count == 0) return;

    const total = doc.nodes.items.len;
    const quirks_body_id = findQuirksBodyElement(doc);
    let effective_root_font_px: f32 = root_font_px;
    let effective_root_lh_px: f32 = @round(root_font_px * (17.0 / 16.0)) + @round(root_font_px * (5.0 / 16.0));
    if (doc.root_element != NULL_NODE && @as(usize, doc.root_element) < out_styles.len) {
        effective_root_font_px = out_styles[@as(usize, doc.root_element)].font_size_px;
        effective_root_lh_px = out_styles[@as(usize, doc.root_element)].resolvedLineHeight();
    }
    let nid: usize = 1;
    while (nid < total && nid < out_styles.len) : (nid += 1) {
        const node = &doc.nodes.items[nid];
        if (node.node_type == NodeType.Text) {
            if (node.parent != NULL_NODE && @as(usize, node.parent) < nid && @as(usize, node.parent) < out_styles.len) {
                const p_txt = &out_styles[@as(usize, node.parent)];
                out_styles[nid].font_variant_caps = p_txt.font_variant_caps;
                out_styles[nid].font_feature_settings = p_txt.font_feature_settings;
                out_styles[nid].font_feature_count = p_txt.font_feature_count;
            }
            continue;
        }
        const is_shadow_root = (node.node_type == NodeType.Document && std.mem.eql(u8, node.tag_name, "#shadow-root"));
        if (node.node_type != NodeType.Element && !is_shadow_root) continue;

        // Sync inherited properties from parent (which may have been updated by @container rules)
        if (node.parent != NULL_NODE && @as(usize, node.parent) < nid && @as(usize, node.parent) < out_styles.len) {
            const p_st = &out_styles[@as(usize, node.parent)];
            let st = &out_styles[nid];
            const tag = HtmlTag.fromName(node.tag_name);
            if (st.weights[PROP_COLOR] == 0) {
                st.inherited_color = p_st.color;
                if (doc.in_quirks_mode && node.hasTag("table")) {
                    if (quirks_body_id != NULL_NODE && @as(usize, quirks_body_id) < nid && @as(usize, quirks_body_id) < out_styles.len) {
                        st.color = out_styles[@as(usize, quirks_body_id)].color;
                    } else {
                        st.color = if (st.color_scheme.isDarkUsed()) CssColor.rgb(255, 255, 255) else CssColor.rgb(0, 0, 0);
                    }
                } else {
                    st.color = p_st.color;
                }
            }
            if (st.weights[PROP_FONT_SIZE] == 0 && tag != .H1 && tag != .H2 && tag != .H3 && tag != .H4 && tag != .H5 && tag != .H6) {
                st.font_size_px = p_st.font_size_px;
            }
            if (st.weights[PROP_FONT_WEIGHT] == 0 && tag != .B && tag != .Strong) {
                st.font_weight = p_st.font_weight;
            }
            if (st.weights[PROP_FONT_FAMILY] == 0 && p_st.font_family_len > 0) {
                const copy_len = @min(p_st.font_family_len, st.font_family_buf.len);
                @memcpy(st.font_family_buf[0..copy_len], p_st.font_family_buf[0..copy_len]);
                st.font_family_len = copy_len;
                st.webfont = p_st.webfont;
            }
            st.parent_font_variant_caps = p_st.font_variant_caps;
            st.parent_font_feature_settings = p_st.font_feature_settings;
            st.parent_font_feature_count = p_st.font_feature_count;
            if (st.weights[PROP_FONT_VARIANT_CAPS] == 0) {
                st.font_variant_caps = p_st.font_variant_caps;
            }
            if (st.weights[PROP_FONT_FEATURE_SETTINGS] == 0) {
                st.font_feature_settings = p_st.font_feature_settings;
                st.font_feature_count = p_st.font_feature_count;
            }
            if (st.weights[PROP_LINE_HEIGHT] == 0) {
                st.has_line_height = p_st.has_line_height;
                st.line_height_is_number = p_st.line_height_is_number;
                st.line_height_number = p_st.line_height_number;
                st.line_height_px = if (p_st.line_height_is_number) (st.font_size_px * p_st.line_height_number) else p_st.line_height_px;
            }
            if (st.weights[PROP_VISIBILITY] == 0) {
                st.visibility = p_st.visibility;
            }
            if (st.weights[PROP_WHITE_SPACE] == 0 && !node.hasTag("pre")) {
                st.white_space = p_st.white_space;
            }
            if (st.weights[PROP_COLOR_SCHEME] == 0) {
                st.color_scheme = p_st.color_scheme;
            }
            if (st.weights[PROP_DIRECTION] == 0 && !st.has_explicit_direction) {
                st.direction = p_st.direction;
            }
            if (st.weights[PROP_TEXT_ALIGN] == 0) {
                st.text_align = p_st.text_align;
            }
            if (st.weights[PROP_TEXT_FILL_COLOR] == 0) {
                st.text_fill_color = p_st.text_fill_color;
                st.has_text_fill_color = p_st.has_text_fill_color;
            }
            if (st.weights[PROP_ACCENT_COLOR] == 0) {
                st.accent_color = p_st.accent_color;
                st.has_accent_color = p_st.has_accent_color;
            }
            if (st.weights[PROP_CARET_COLOR] == 0) {
                st.caret_color = p_st.caret_color;
                st.has_caret_color = p_st.has_caret_color;
            }
            if (st.weights[PROP_POINTER_EVENTS] == 0) {
                st.pointer_events_none = p_st.pointer_events_none;
            }
            if (st.weights[PROP_BORDER_COLLAPSE] == 0) {
                st.border_collapse = p_st.border_collapse;
            }
            if (st.weights[PROP_BORDER_SPACING] == 0 && tag != .Table) {
                st.border_spacing_h = p_st.border_spacing_h;
                st.border_spacing_v = p_st.border_spacing_v;
            }
            if (st.weights[PROP_WORD_SPACING] == 0) {
                st.word_spacing_px = p_st.word_spacing_px;
            }
            if (st.weights[PROP_CAPTION_SIDE] == 0) {
                st.caption_side = p_st.caption_side;
            }
            if (st.weights[PROP_EMPTY_CELLS] == 0) {
                st.empty_cells_hide = p_st.empty_cells_hide;
            }
            if (st.weights[PROP_COLOR_INTERPOLATION_FILTERS] == 0) {
                st.color_interpolation_filters = p_st.color_interpolation_filters;
            }
            let p_cpi: usize = 0;
            while (p_cpi < p_st.custom_prop_count && p_cpi < 16) : (p_cpi += 1) {
                const p_cp = p_st.custom_props[p_cpi];
                if (p_cp.is_unset || p_cp.value.len == 0) continue;
                let found_cp = false;
                let c_cpi: usize = 0;
                while (c_cpi < st.custom_prop_count) : (c_cpi += 1) {
                    if (ComputedStyle.eqlCssCustomPropName(st.custom_props[c_cpi].name, p_cp.name)) {
                        found_cp = true;
                        if (st.custom_props[c_cpi].weight == 0) {
                            st.custom_props[c_cpi].value = p_cp.value;
                            st.custom_props[c_cpi].inherited_value = p_cp.value;
                            st.custom_props[c_cpi].is_unset = false;
                        }
                        break;
                    }
                }
                if (!found_cp && st.custom_prop_count < 16) {
                    st.custom_props[st.custom_prop_count] = CustomProp{
                        name: p_cp.name,
                        value: p_cp.value,
                        inherited_value: p_cp.value,
                        is_unset: false,
                        weight: 0,
                    };
                    st.custom_prop_count += 1;
                }
            }
        }
        if (node.node_type != NodeType.Element) continue;

        const node_id_u32: NodeId = @intCast(nid);
        let source_order: u32 = 100000;
        let matched_any = false;
        const is_range_input = node.hasTag("input") && std.ascii.eqlIgnoreCase(node.getAttribute("type") ?? "", "range");
        let placeholder_color_raw: []const u8 = "";
        let placeholder_color_weight: u64 = 0;
        let backdrop_bg_raw: []const u8 = "";
        let backdrop_bg_weight: u64 = 0;
        let backdrop_vis_raw: []const u8 = "";
        let backdrop_vis_weight: u64 = 0;

        let ci: usize = 0;
        while (ci < sheet.container_rule_count) : (ci += 1) {
            const cr = &sheet.container_rules[ci];
            const has_style_query = hasStyleQueryIgnoreCase(cr.condition);
            let anc = node.parent;
            let found_anc: NodeId = NULL_NODE;
            while (anc != NULL_NODE && @as(usize, anc) < out_styles.len) {
                const anc_st = &out_styles[@as(usize, anc)];
                const is_size_container = (anc_st.container_type != ContainerType.Normal);
                if (is_size_container || has_style_query) {
                    const anc_cname = anc_st.container_name_buf[0..anc_st.container_name_len];
                    if (containerMatchesName(anc_cname, cr.name)) {
                        found_anc = anc;
                        break;
                    }
                }
                anc = doc.nodes.items[@as(usize, anc)].parent;
            }
            let normal_cond_ok = false;
            if (found_anc != NULL_NODE) {
                const anc_idx = @as(usize, found_anc);
                const cw = if (anc_idx < box_widths.len) box_widths[anc_idx] else 0.0;
                const ch = if (anc_idx < box_heights.len) box_heights[anc_idx] else 0.0;
                const has_block = (out_styles[anc_idx].container_type == ContainerType.Size);
                const container_font_px = out_styles[anc_idx].font_size_px;
                let cq_sib_buf: [256]u8 = [0; 256];
                const cond_eff = if (hasSiblingFnIgnoreCase(cr.condition))
                    resolveSiblingFnsInValue(cr.condition, doc, found_anc, cq_sib_buf[0..])
                else
                    cr.condition;
                normal_cond_ok = evalContainerCondition(cond_eff, &doc.nodes.items[anc_idx], &out_styles[anc_idx], cw, ch, has_block, container_font_px, effective_root_font_px, effective_root_lh_px);
            }

            // Pseudo-elements can query their originating element as a container.
            let pseudo_anc: NodeId = found_anc;
            const self_st = &out_styles[nid];
            const self_is_size_container = (self_st.container_type != ContainerType.Normal);
            if (self_is_size_container || has_style_query) {
                const self_cname = self_st.container_name_buf[0..self_st.container_name_len];
                if (containerMatchesName(self_cname, cr.name)) {
                    pseudo_anc = node_id_u32;
                }
            }
            let pseudo_cond_ok = false;
            if (pseudo_anc == found_anc) {
                pseudo_cond_ok = normal_cond_ok;
            } else if (pseudo_anc != NULL_NODE) {
                const p_anc_idx = @as(usize, pseudo_anc);
                const pcw = if (p_anc_idx < box_widths.len) box_widths[p_anc_idx] else 0.0;
                const pch = if (p_anc_idx < box_heights.len) box_heights[p_anc_idx] else 0.0;
                const p_has_block = (out_styles[p_anc_idx].container_type == ContainerType.Size);
                const p_container_font_px = out_styles[p_anc_idx].font_size_px;
                let pq_sib_buf: [256]u8 = [0; 256];
                const p_cond_eff = if (hasSiblingFnIgnoreCase(cr.condition))
                    resolveSiblingFnsInValue(cr.condition, doc, pseudo_anc, pq_sib_buf[0..])
                else
                    cr.condition;
                pseudo_cond_ok = evalContainerCondition(p_cond_eff, &doc.nodes.items[p_anc_idx], &out_styles[p_anc_idx], pcw, pch, p_has_block, p_container_font_px, effective_root_font_px, effective_root_lh_px);
            }

            if (!normal_cond_ok && !pseudo_cond_ok) continue;

            let nested_vec = ManagedVec<CssRule>.init(std.heap.page_allocator);
            nested_vec.reserve(8) catch continue;
            let ni_init: usize = 0;
            while (ni_init < 8) : (ni_init += 1) {
                nested_vec.push(CssRule{}) catch continue;
            }
            let nested_rules = nested_vec.asMutSlice();
            const n_cnt = CssStylesheetParser.parseStylesheet(cr.nested_body, nested_rules);
            let tmp_entry_vec = ManagedVec<StyleRuleEntry>.init(std.heap.page_allocator);
            tmp_entry_vec.push(StyleRuleEntry{}) catch continue;
            let tmp_entry_slice = tmp_entry_vec.asMutSlice();

            let ri: usize = 0;
            while (ri < n_cnt) : (ri += 1) {
                if (nested_rules[ri].kind != CssRuleKind.Style) continue;
                tmp_entry_slice[0] = StyleRuleEntry{};
                StyleSheet.fillStyleRuleEntry(&tmp_entry_slice[0], &nested_rules[ri]);
                const rule = &tmp_entry_slice[0];

                let has_range_thumb_pseudo = false;
                let has_non_pseudo_sel = false;
                let matched_range_thumb = false;
                let matched_before_pseudo = false;
                let matched_after_pseudo = false;
                let matched_before_marker_pseudo = false;
                let matched_after_marker_pseudo = false;
                let matched_marker_pseudo = false;
                let matched_first_letter_pseudo = false;
                let matched_first_line_pseudo = false;
                let matched_webkit_scrollbar_pseudo = false;
                let matched_placeholder_pseudo = false;
                let placeholder_spec: u32 = 0;
                let matched_backdrop_pseudo = false;
                let backdrop_spec: u32 = 0;
                let si_p: usize = 0;
                while (si_p < rule.selectors.count) : (si_p += 1) {
                    const raw_sel = rule.selectors.selectors[si_p].raw;
                    if (std.mem.indexOfScalar(u8, raw_sel, ':') == null) {
                        has_non_pseudo_sel = true;
                        continue;
                    }
                    let thumb_pos: usize? = std.mem.indexOf(u8, raw_sel, "::-webkit-slider-thumb");
                    if (thumb_pos == null) {
                        thumb_pos = std.mem.indexOf(u8, raw_sel, "::-moz-range-thumb");
                    }
                    if (tp := thumb_pos) {
                        has_range_thumb_pseudo = true;
                        if (pseudo_cond_ok && is_range_input && !matched_range_thumb) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..tp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_range_thumb = true;
                            }
                        }
                    } else if (pp := findPlaceholderPseudo(raw_sel)) {
                        if (pseudo_cond_ok) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..pp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (sp := Matcher.matchBestSpecificity(doc, node_id_u32, &base_list)) {
                                if (!matched_placeholder_pseudo || sp > placeholder_spec) {
                                    placeholder_spec = sp;
                                }
                                matched_placeholder_pseudo = true;
                            }
                        }
                    } else if (bdp := findBackdropPseudo(raw_sel)) {
                        if (pseudo_cond_ok) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..bdp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (sp := Matcher.matchBestSpecificity(doc, node_id_u32, &base_list)) {
                                if (!matched_backdrop_pseudo || sp > backdrop_spec) {
                                    backdrop_spec = sp;
                                }
                                matched_backdrop_pseudo = true;
                            }
                        }
                    } else if (bmp := findBeforeMarkerPseudo(raw_sel)) {
                        if (pseudo_cond_ok && !matched_before_marker_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..bmp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_before_marker_pseudo = true;
                            }
                        }
                    } else if (amp := findAfterMarkerPseudo(raw_sel)) {
                        if (pseudo_cond_ok && !matched_after_marker_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..amp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_after_marker_pseudo = true;
                            }
                        }
                    } else if (bp := findBeforePseudo(raw_sel)) {
                        if (pseudo_cond_ok && !matched_before_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..bp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_before_pseudo = true;
                            }
                        }
                    } else if (ap := findAfterPseudo(raw_sel)) {
                        if (pseudo_cond_ok && !matched_after_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..ap], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_after_pseudo = true;
                            }
                        }
                    } else if (wsp := findWebkitScrollbarPseudo(raw_sel)) {
                        if (pseudo_cond_ok && !matched_webkit_scrollbar_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..wsp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_webkit_scrollbar_pseudo = true;
                            }
                        }
                    } else if (mp := findMarkerPseudo(raw_sel)) {
                        if (pseudo_cond_ok && !matched_marker_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..mp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_marker_pseudo = true;
                            }
                        }
                    } else if (flp := findFirstLetterPseudo(raw_sel)) {
                        if (pseudo_cond_ok && !matched_first_letter_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..flp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_first_letter_pseudo = true;
                            }
                        }
                    } else if (flnp := findFirstLinePseudo(raw_sel)) {
                        if (pseudo_cond_ok && !matched_first_line_pseudo) {
                            const base_raw = std.mem.trim(u8, raw_sel[0..flnp], " \t\r\n");
                            let base_buf: [256]u8 = undefined;
                            const base_sel_str = normalizePseudoBase(base_raw, &base_buf);
                            const base_list = SelectorList.parse(base_sel_str);
                            if (Matcher.matchBestSpecificity(doc, node_id_u32, &base_list) != null) {
                                matched_first_line_pseudo = true;
                            }
                        }
                    } else if (std.mem.indexOf(u8, raw_sel, "::") == null) {
                        has_non_pseudo_sel = true;
                    }
                }

                if (pseudo_cond_ok) {
                    if (matched_webkit_scrollbar_pseudo) {
                        let wd_i: usize = 0;
                        while (wd_i < rule.decl_count) : (wd_i += 1) {
                            const decl = &rule.declarations[wd_i];
                            if (std.ascii.eqlIgnoreCase(decl.name, "display")) {
                                const dv = std.mem.trim(u8, decl.value, " \t\r\n");
                                if (std.ascii.eqlIgnoreCase(dv, "none")) {
                                    setWebkitScrollbarHidden(*out_styles[nid]);
                                }
                            }
                        }
                    }
                    if (matched_placeholder_pseudo) {
                        let pd_i: usize = 0;
                        while (pd_i < rule.decl_count) : (pd_i += 1) {
                            const decl = &rule.declarations[pd_i];
                            if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
                                const w = packWeightLayered(false, false, rule.layer_order, placeholder_spec, source_order);
                                source_order += 1;
                                if (w >= placeholder_color_weight) {
                                    placeholder_color_weight = w;
                                    placeholder_color_raw = decl.value;
                                }
                            }
                        }
                        let pi_i: usize = 0;
                        while (pi_i < rule.important_count) : (pi_i += 1) {
                            const decl = &rule.important_declarations[pi_i];
                            if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
                                const w = packWeightLayered(true, false, rule.layer_order, placeholder_spec, source_order);
                                source_order += 1;
                                if (w >= placeholder_color_weight) {
                                    placeholder_color_weight = w;
                                    placeholder_color_raw = decl.value;
                                }
                            }
                        }
                    }
                    if (matched_backdrop_pseudo) {
                        let bd_i: usize = 0;
                        while (bd_i < rule.decl_count) : (bd_i += 1) {
                            const decl = &rule.declarations[bd_i];
                            if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                                const w = packWeightLayered(false, false, rule.layer_order, backdrop_spec, source_order);
                                source_order += 1;
                                if (w >= backdrop_bg_weight) {
                                    backdrop_bg_weight = w;
                                    backdrop_bg_raw = decl.value;
                                }
                            } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
                                const w = packWeightLayered(false, false, rule.layer_order, backdrop_spec, source_order);
                                source_order += 1;
                                if (w >= backdrop_vis_weight) {
                                    backdrop_vis_weight = w;
                                    backdrop_vis_raw = decl.value;
                                }
                            }
                        }
                        let bi_i: usize = 0;
                        while (bi_i < rule.important_count) : (bi_i += 1) {
                            const decl = &rule.important_declarations[bi_i];
                            if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                                const w = packWeightLayered(true, false, rule.layer_order, backdrop_spec, source_order);
                                source_order += 1;
                                if (w >= backdrop_bg_weight) {
                                    backdrop_bg_weight = w;
                                    backdrop_bg_raw = decl.value;
                                }
                            } else if (std.ascii.eqlIgnoreCase(decl.name, "visibility")) {
                                const w = packWeightLayered(true, false, rule.layer_order, backdrop_spec, source_order);
                                source_order += 1;
                                if (w >= backdrop_vis_weight) {
                                    backdrop_vis_weight = w;
                                    backdrop_vis_raw = decl.value;
                                }
                            }
                        }
                    }
                    if (matched_before_pseudo || matched_after_pseudo) {
                        let pd_i: usize = 0;
                        while (pd_i < rule.decl_count) : (pd_i += 1) {
                            applyPseudoRuleDecl(*out_styles[nid], matched_before_pseudo, matched_after_pseudo, &rule.declarations[pd_i], effective_root_font_px);
                        }
                        let pi_i: usize = 0;
                        while (pi_i < rule.important_count) : (pi_i += 1) {
                            applyPseudoRuleDecl(*out_styles[nid], matched_before_pseudo, matched_after_pseudo, &rule.important_declarations[pi_i], effective_root_font_px);
                        }
                    }
                    if (matched_before_marker_pseudo || matched_after_marker_pseudo) {
                        let bmd_i: usize = 0;
                        while (bmd_i < rule.decl_count) : (bmd_i += 1) {
                            const decl = &rule.declarations[bmd_i];
                            if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
                                if (matched_before_marker_pseudo) {
                                    if (clen := parsePseudoContentValue(decl.value, out_styles[nid].before_marker_content_buf[0..])) {
                                        out_styles[nid].before_marker_content_len = clen;
                                        out_styles[nid].has_before_marker_content = true;
                                    }
                                }
                                if (matched_after_marker_pseudo) {
                                    if (clen := parsePseudoContentValue(decl.value, out_styles[nid].after_marker_content_buf[0..])) {
                                        out_styles[nid].after_marker_content_len = clen;
                                        out_styles[nid].has_after_marker_content = true;
                                    }
                                }
                            }
                        }
                    }
                    if (matched_marker_pseudo) {
                        let md_i: usize = 0;
                        while (md_i < rule.decl_count) : (md_i += 1) {
                            const decl = &rule.declarations[md_i];
                            applyMarkerDecl(*out_styles[nid], decl, effective_root_font_px);
                        }
                        let mi_i: usize = 0;
                        while (mi_i < rule.important_count) : (mi_i += 1) {
                            const decl = &rule.important_declarations[mi_i];
                            applyMarkerDecl(*out_styles[nid], decl, effective_root_font_px);
                        }
                    }
                    if (matched_first_letter_pseudo) {
                        let fld_i: usize = 0;
                        while (fld_i < rule.decl_count) : (fld_i += 1) {
                            applyFirstLetterDecl(*out_styles[nid], &rule.declarations[fld_i]);
                        }
                        let fli_i: usize = 0;
                        while (fli_i < rule.important_count) : (fli_i += 1) {
                            applyFirstLetterDecl(*out_styles[nid], &rule.important_declarations[fli_i]);
                        }
                    }
                    if (matched_first_line_pseudo) {
                        let flnd_i: usize = 0;
                        while (flnd_i < rule.decl_count) : (flnd_i += 1) {
                            applyFirstLineDecl(*out_styles[nid], &rule.declarations[flnd_i]);
                        }
                        let flni_i: usize = 0;
                        while (flni_i < rule.important_count) : (flni_i += 1) {
                            applyFirstLineDecl(*out_styles[nid], &rule.important_declarations[flni_i]);
                        }
                    }
                    if (has_range_thumb_pseudo && !has_non_pseudo_sel) {
                        if (matched_range_thumb) {
                            let d_i: usize = 0;
                            while (d_i < rule.decl_count) : (d_i += 1) {
                                const decl = &rule.declarations[d_i];
                                if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                                    if (c := parseColorTokenFromShorthand(decl.value)) {
                                        const w = packWeight(false, false, 0, source_order);
                                        source_order += 1;
                                        setAccentColorSlot(*out_styles[nid], w, c);
                                    }
                                }
                            }
                            let imp_i: usize = 0;
                            while (imp_i < rule.important_count) : (imp_i += 1) {
                                const decl = &rule.important_declarations[imp_i];
                                if (std.ascii.eqlIgnoreCase(decl.name, "background-color") || std.ascii.eqlIgnoreCase(decl.name, "background")) {
                                    if (c := parseColorTokenFromShorthand(decl.value)) {
                                        const w = packWeight(false, false, 0, source_order);
                                        source_order += 1;
                                        setAccentColorSlot(*out_styles[nid], w, c);
                                    }
                                }
                            }
                        }
                        continue;
                    }
                }

                if (!normal_cond_ok) continue;
                if (!has_non_pseudo_sel && rule.selectors.count > 0) continue;

                if (best_spec := Matcher.matchBestSpecificity(doc, node_id_u32, &rule.selectors)) {
                    matched_any = true;
                    let di: usize = 0;
                    while (di < rule.decl_count) : (di += 1) {
                        const w = packWeight(false, false, best_spec, source_order);
                        source_order += 1;
                        applyContainerDecl(*out_styles[nid], node, &rule.declarations[di], w, root_font_px);
                    }
                    let ii: usize = 0;
                    while (ii < rule.important_count) : (ii += 1) {
                        const w = packWeight(true, false, best_spec, source_order);
                        source_order += 1;
                        applyContainerDecl(*out_styles[nid], node, &rule.important_declarations[ii], w, root_font_px);
                    }
                }
            }
        }

        if (placeholder_color_raw.len > 0) {
            const ph_v1 = out_styles[nid].resolveVarValue(placeholder_color_raw);
            if (ph_col := CssColor.parse(ph_v1)) {
                setPlaceholderColor(*out_styles[nid], ph_col);
            }
        }
        if (backdrop_bg_raw.len > 0) {
            const bd_v1 = out_styles[nid].resolveVarValue(backdrop_bg_raw);
            const bd_trimmed = std.mem.trim(u8, bd_v1, " \t\r\n");
            if (bd_trimmed.len > 0) {
                if (bd_col := CssColor.parse(bd_trimmed)) {
                    setBackdropBackgroundColor(*out_styles[nid], bd_col);
                }
            }
        }
        if (backdrop_vis_raw.len > 0) {
            const bv_v1 = out_styles[nid].resolveVarValue(backdrop_vis_raw);
            const bv_trimmed = std.mem.trim(u8, bv_v1, " \t\r\n");
            if (bv_trimmed.len > 0) {
                if (bv := Visibility.parse(bv_trimmed)) {
                    setBackdropVisibility(*out_styles[nid], bv);
                }
            }
        }

        if (matched_any && node.inline_style.len > 0) {
            const clean_inline_m = sanitizeInlineStyle(node.inline_style);
            let it = std.mem.splitScalar(u8, clean_inline_m, ';');
            while (raw_decl := it.next()) {
                if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                    const w = packWeight(prop.important, true, 0, source_order);
                    source_order += 1;
                    out_styles[nid].applyProperty(&prop, w, root_font_px);
                }
            }
        }
        if (out_styles[nid].weights[PROP_FONT_SIZE] == 0 && out_styles[nid].weights[PROP_FONT_FAMILY] > 0 && out_styles[nid].font_size_px == 16.0 && out_styles[nid].isPrimaryGenericMonospace()) {
            let p_allows_mono13 = true;
            if (node.parent != NULL_NODE && @as(usize, node.parent) < nid && @as(usize, node.parent) < out_styles.len) {
                const p_st_m = &out_styles[@as(usize, node.parent)];
                if (p_st_m.weights[PROP_FONT_SIZE] != 0 || p_st_m.hasFontFamily("monospace")) {
                    p_allows_mono13 = false;
                }
            }
            const mono_tag = HtmlTag.fromName(node.tag_name);
            if (p_allows_mono13 && mono_tag != .H1 && mono_tag != .H2 && mono_tag != .H3 && mono_tag != .H4 && mono_tag != .H5 && mono_tag != .H6) {
                out_styles[nid].font_size_px = 13.0;
                if (out_styles[nid].line_height_is_number) {
                    out_styles[nid].line_height_px = out_styles[nid].font_size_px * out_styles[nid].line_height_number;
                }
            }
        }
        if (out_styles[nid].has_own_tab_size_lpa) {
            out_styles[nid].finalizeTabSize(root_font_px);
        }
        out_styles[nid].finalizeBorders();
        out_styles[nid].clampPermissionElementBounds(node);
    }
    resolveCountersAndPseudo(doc, out_styles);
}

