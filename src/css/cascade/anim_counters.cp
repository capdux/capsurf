// src/css/cascade/anim_counters.cp
// Keyframe animation sampling & interpolation, CSS counter stack resolution, and formatListMarker.

import {
    Document,
    NodeData,
    NodeType,
    NodeId,
    NULL_NODE,
} from "../../dom/dom.cp";
import { CssCounterStack, resolvePseudoContentExpr } from "../font_face.cp";
import { CssColor, CssEasingFunction } from "cap:css";
import {
    isCssRevertKeyword,
    ListStyleType,
    appendRomanStr,
    appendAlphabeticStr,
    appendGreekStr,
    appendGeorgianStr,
    appendArmenianStr,
    appendMarkerAffix,
    evalMarkerContentExpr,
    decodeCssStringInto,
    cascadeViewportW,
    cascadeViewportH,
    hasVarCallIgnoreCase,
    sanitizeInlineStyle,
    PROP_DISPLAY,
    PROP_COLOR,
    PROP_BG_COLOR,
    PROP_BORDER_COLOR,
    PROP_CLIP_PATH,
    PROP_BORDER_TOP_COLOR,
    PROP_BORDER_RIGHT_COLOR,
    PROP_BORDER_BOTTOM_COLOR,
    PROP_BORDER_LEFT_COLOR,
    PROP_LIST_STYLE_TYPE,
    PROP_FILTER,
    PROP_BACKDROP_FILTER,
    FilterOp,
    FilterChain,
    canonicalizeCssPropertyName,
} from "./types.cp";
import {
    ClipPathInset,
    ClipPathKind,
    ClipRadiusKind,
    ClipPath,
    LengthPercentageOrAuto,
    interpolateLpa,
    filterOpIdentity,
    parseFilterChain,
} from "./values.cp";
import { parseClipPathValue } from "./shapes_grad.cp";
import { ComputedStyle } from "./computed_style.cp";
import { UNLAYERED_ORDER, KeyframeStop, StyleSheet } from "./stylesheet.cp";
import { packWeightLayered, packWeightLayeredScoped, getNodeShadowRoot, applyPropertyWithCq } from "./engine_helpers.cp";

pub fn formatListMarker(doc: *const Document, styles: []const ComputedStyle, node_id: NodeId, out_buf: []u8): []const u8 {
    if (@as(usize, node_id) >= doc.nodes.items.len || @as(usize, node_id) >= styles.len) return "";
    const node = &doc.nodes.items[@as(usize, node_id)];
    const style = &styles[@as(usize, node_id)];
    if (node.parent == NULL_NODE || @as(usize, node.parent) >= doc.nodes.items.len) return "";
    let owner_id: NodeId = NULL_NODE;
    let cur_anc: NodeId = doc.resolveFlatTreeParent(node_id);
    if (cur_anc == NULL_NODE) cur_anc = node.parent;
    let anc_steps: usize = 0;
    while (cur_anc != NULL_NODE && @as(usize, cur_anc) < doc.nodes.items.len && anc_steps < 32) : (anc_steps += 1) {
        const an = &doc.nodes.items[@as(usize, cur_anc)];
        if (an.hasTag("ol") || an.hasTag("ul") || an.hasTag("menu")) {
            owner_id = cur_anc;
            break;
        }
        const next_anc = doc.resolveFlatTreeParent(cur_anc);
        cur_anc = if (next_anc != NULL_NODE) next_anc else an.parent;
    }
    const pnode = &doc.nodes.items[@as(usize, node.parent)];
    const is_ol_ul = owner_id != NULL_NODE;
    const is_implicit_li = node.hasTag("li") && style.weights[PROP_DISPLAY] == 0;
    if (!is_ol_ul && !style.display.isListItem() && !is_implicit_li) return "";
    if (style.has_marker_content_none) return "";
    if (style.has_marker_resolved_content) {
        return style.marker_resolved_content_buf[0..style.marker_resolved_content_len];
    }
    if (style.has_marker_content && style.marker_content_expr_len > 0) {
        let mc_num: i32 = 1;
        if (style.has_resolved_list_item_val) {
            mc_num = style.resolved_list_item_val;
        } else {
            let sib_mc = pnode.first_child;
            while (sib_mc != NULL_NODE && @as(usize, sib_mc) < doc.nodes.items.len) {
                const sn_mc = &doc.nodes.items[@as(usize, sib_mc)];
                const sn_mc_is_li = sn_mc.hasTag("li") || (@as(usize, sib_mc) < styles.len && styles[@as(usize, sib_mc)].display.isListItem() && !styles[@as(usize, sib_mc)].display.isNone());
                if (sn_mc_is_li) {
                    if (v_attr_mc := sn_mc.getAttribute("value")) {
                        mc_num = std.fmt.parseInt(i32, std.mem.trim(u8, v_attr_mc, " \t\r\n"), 10) catch mc_num;
                    }
                    if (sib_mc == node_id) break;
                    mc_num += 1;
                }
                sib_mc = sn_mc.next_sibling;
            }
        }
        return evalMarkerContentExpr(style.marker_content_expr_buf[0..style.marker_content_expr_len], mc_num, out_buf);
    }
    if (style.has_list_style_string) {
        return style.list_style_string_buf[0..style.list_style_string_len];
    }
    const p_lt = if (@as(usize, node.parent) < styles.len) styles[@as(usize, node.parent)].list_style_type else ListStyleType.Decimal;
    const has_explicit_lt = style.weights[PROP_LIST_STYLE_TYPE] != 0;
    const eff_lt = if (has_explicit_lt || style.list_style_type != ListStyleType.Decimal) style.list_style_type else p_lt;
    if (eff_lt == ListStyleType.None && !style.has_list_style_image) return "";
    const owner_is_ul = if (owner_id != NULL_NODE) (doc.nodes.items[@as(usize, owner_id)].hasTag("ul") || doc.nodes.items[@as(usize, owner_id)].hasTag("menu")) else false;
    if (style.has_list_style_image && eff_lt == ListStyleType.None && !has_explicit_lt && owner_is_ul) {
        return "\xE2\x80\xA2";
    }
    if ((owner_is_ul || owner_id == NULL_NODE) && !has_explicit_lt && p_lt == ListStyleType.Decimal) {
        if (style.has_custom_counter_prefix || style.has_custom_counter_suffix) {
            let ul_pos: usize = 0;
            if (style.has_custom_counter_prefix) {
                ul_pos = appendMarkerAffix(out_buf, ul_pos, style.counter_prefix_buf[0..style.counter_prefix_len]);
            }
            ul_pos = appendMarkerAffix(out_buf, ul_pos, "\xE2\x80\xA2");
            if (style.has_custom_counter_suffix) {
                ul_pos = appendMarkerAffix(out_buf, ul_pos, style.counter_suffix_buf[0..style.counter_suffix_len]);
            }
            return out_buf[0..ul_pos];
        }
        return "\xE2\x80\xA2";
    }
    if (eff_lt == ListStyleType.Disc) return "\xE2\x80\xA2";
    if (eff_lt == ListStyleType.Circle) return "\xE2\x97\xA6";
    if (eff_lt == ListStyleType.Square) return "\xE2\x96\xAA";
    if (eff_lt == ListStyleType.DisclosureOpen) return "\xE2\x96\xBE";
    if (eff_lt == ListStyleType.DisclosureClosed) return "\xE2\x96\xB8";

    let cur_num: i32 = 1;
    if (style.has_resolved_list_item_val) {
        cur_num = style.resolved_list_item_val;
    } else {
        const is_rev = pnode.hasAttribute("reversed");
        if (s_attr := pnode.getAttribute("start")) {
            cur_num = std.fmt.parseInt(i32, std.mem.trim(u8, s_attr, " \t\r\n"), 10) catch 1;
        } else if (is_rev) {
            let total_li: i32 = 0;
            let s0 = pnode.first_child;
            while (s0 != NULL_NODE && @as(usize, s0) < doc.nodes.items.len) {
                const sn0 = &doc.nodes.items[@as(usize, s0)];
                if (sn0.hasTag("li") || (@as(usize, s0) < styles.len && styles[@as(usize, s0)].display.isListItem() && !styles[@as(usize, s0)].display.isNone())) total_li += 1;
                s0 = sn0.next_sibling;
            }
            cur_num = total_li;
        }
        let sib = pnode.first_child;
        while (sib != NULL_NODE && @as(usize, sib) < doc.nodes.items.len) {
            const sn = &doc.nodes.items[@as(usize, sib)];
            if (sn.hasTag("li") || (@as(usize, sib) < styles.len && styles[@as(usize, sib)].display.isListItem() && !styles[@as(usize, sib)].display.isNone())) {
                if (v_attr := sn.getAttribute("value")) {
                    cur_num = std.fmt.parseInt(i32, std.mem.trim(u8, v_attr, " \t\r\n"), 10) catch cur_num;
                }
                if (sib == node_id) break;
                cur_num += if (is_rev) @as(i32, -1) else @as(i32, 1);
            }
            sib = sn.next_sibling;
        }
    }

    let rlen: usize = 0;
    if (style.has_custom_counter_prefix) {
        rlen = appendMarkerAffix(out_buf, rlen, style.counter_prefix_buf[0..style.counter_prefix_len]);
    }
    if ((eff_lt == ListStyleType.UpperRoman || eff_lt == ListStyleType.LowerRoman) && cur_num != 0 && cur_num > -4000 && cur_num < 4000) {
        if (cur_num < 0 && rlen < out_buf.len) {
            out_buf[rlen] = '-';
            rlen += 1;
        }
        const abs_n = if (cur_num < 0) -cur_num else cur_num;
        rlen = appendRomanStr(out_buf, rlen, abs_n, eff_lt == ListStyleType.UpperRoman);
    } else if ((eff_lt == ListStyleType.LowerAlpha || eff_lt == ListStyleType.UpperAlpha) && cur_num > 0) {
        rlen = appendAlphabeticStr(out_buf, rlen, cur_num, eff_lt == ListStyleType.UpperAlpha);
    } else if (eff_lt == ListStyleType.LowerGreek && cur_num > 0) {
        rlen = appendGreekStr(out_buf, rlen, cur_num);
    } else if (eff_lt == ListStyleType.Georgian && cur_num >= 1 && cur_num <= 19999) {
        rlen = appendGeorgianStr(out_buf, rlen, cur_num);
    } else if (eff_lt == ListStyleType.Armenian && cur_num >= 1 && cur_num <= 9999) {
        rlen = appendArmenianStr(out_buf, rlen, cur_num);
    } else if (eff_lt == ListStyleType.DecimalLeadingZero && cur_num > -10 && cur_num < 10) {
        if (cur_num < 0) {
            const s_dlz = std.fmt.bufPrint(out_buf[rlen..], "-0{d}", .{-cur_num}) catch "-01";
            rlen += s_dlz.len;
        } else {
            const s_dlz = std.fmt.bufPrint(out_buf[rlen..], "0{d}", .{cur_num}) catch "01";
            rlen += s_dlz.len;
        }
    } else {
        const s_dec = std.fmt.bufPrint(out_buf[rlen..], "{d}", .{cur_num}) catch "1";
        rlen += s_dec.len;
    }

    if (style.has_custom_counter_suffix) {
        rlen = appendMarkerAffix(out_buf, rlen, style.counter_suffix_buf[0..style.counter_suffix_len]);
    } else if (rlen < out_buf.len) {
        out_buf[rlen] = '.';
        rlen += 1;
    }
    return out_buf[0..rlen];
}


pub fn resolveMarkerContentWithStack(
    expr: []const u8,
    node: *const NodeData,
    st: *const ComputedStyle,
    stack: *CssCounterStack,
    out_buf: []u8,
): usize? {
    const has_quote_kw = (std.mem.indexOf(u8, expr, "open-quote") != null) ||
        (std.mem.indexOf(u8, expr, "close-quote") != null) ||
        (std.mem.indexOf(u8, expr, "no-open-quote") != null) ||
        (std.mem.indexOf(u8, expr, "no-close-quote") != null);
    const has_escape = std.mem.indexOfScalar(u8, expr, '\\') != null;
    if (!has_quote_kw && !has_escape) {
        return resolvePseudoContentExpr(expr, node, stack, out_buf);
    }
    const open_q: []const u8 = if (st.marker_has_quotes)
        st.marker_quote_open_buf[0..st.marker_quote_open_len]
    else if (st.has_quotes)
        st.quote_open_buf[0..st.quote_open_len]
    else
        "\"";
    const close_q: []const u8 = if (st.marker_has_quotes)
        st.marker_quote_close_buf[0..st.marker_quote_close_len]
    else if (st.has_quotes)
        st.quote_close_buf[0..st.quote_close_len]
    else
        "\"";
    let pos: usize = 0;
    let out_len: usize = 0;
    while (pos < expr.len && out_len < out_buf.len) {
        while (pos < expr.len && (expr[pos] == ' ' || expr[pos] == '\t' || expr[pos] == '\r' || expr[pos] == '\n')) : (pos += 1) {}
        if (pos >= expr.len) break;
        const ch = expr[pos];
        if (ch == '"' || ch == '\'') {
            pos += 1;
            const start = pos;
            while (pos < expr.len) {
                if (expr[pos] == '\\' && pos + 1 < expr.len) {
                    pos += 2;
                    continue;
                }
                if (expr[pos] == ch) break;
                pos += 1;
            }
            const dec_len = decodeCssStringInto(expr[start..pos], out_buf[out_len..]);
            out_len += dec_len;
            if (pos < expr.len && expr[pos] == ch) pos += 1;
            continue;
        }
        if (pos + 10 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 10], "open-quote")) {
            const take = @min(open_q.len, out_buf.len - out_len);
            if (take > 0) {
                std.mem.copyForwards(u8, out_buf[out_len .. out_len + take], open_q[0..take]);
                out_len += take;
            }
            stack.quote_depth += 1;
            pos += 10;
            continue;
        }
        if (pos + 11 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 11], "close-quote")) {
            if (stack.quote_depth > 0) stack.quote_depth -= 1;
            const take = @min(close_q.len, out_buf.len - out_len);
            if (take > 0) {
                std.mem.copyForwards(u8, out_buf[out_len .. out_len + take], close_q[0..take]);
                out_len += take;
            }
            pos += 11;
            continue;
        }
        if (pos + 13 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 13], "no-open-quote")) {
            stack.quote_depth += 1;
            pos += 13;
            continue;
        }
        if (pos + 14 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 14], "no-close-quote")) {
            if (stack.quote_depth > 0) stack.quote_depth -= 1;
            pos += 14;
            continue;
        }
        if (pos + 9 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 9], "counters(")) {
            let end_p = pos + 9;
            let depth: usize = 1;
            while (end_p < expr.len && depth > 0) : (end_p += 1) {
                if (expr[end_p] == '(') depth += 1
                else if (expr[end_p] == ')') depth -= 1;
            }
            if (wlen := resolvePseudoContentExpr(expr[pos..end_p], node, stack, out_buf[out_len..])) {
                out_len += wlen;
            }
            pos = end_p;
            continue;
        }
        if (pos + 8 <= expr.len && std.ascii.eqlIgnoreCase(expr[pos .. pos + 8], "counter(")) {
            let end_p = pos + 8;
            let depth: usize = 1;
            while (end_p < expr.len && depth > 0) : (end_p += 1) {
                if (expr[end_p] == '(') depth += 1
                else if (expr[end_p] == ')') depth -= 1;
            }
            if (wlen := resolvePseudoContentExpr(expr[pos..end_p], node, stack, out_buf[out_len..])) {
                out_len += wlen;
            }
            pos = end_p;
            continue;
        }
        pos += 1;
    }
    return out_len;
}


pub fn getKeyframeLpaProp(stop: *const KeyframeStop, canon_name: []const u8): LengthPercentageOrAuto? {
    let i: usize = 0;
    let found: LengthPercentageOrAuto? = null;
    while (i < stop.prop_count) : (i += 1) {
        const p = &stop.properties[i];
        const pn = canonicalizeCssPropertyName(std.mem.trim(u8, p.name, " \t\r\n"));
        if (std.ascii.eqlIgnoreCase(pn, canon_name)) {
            if (lpa := LengthPercentageOrAuto.parse(p.value)) {
                found = lpa;
            }
        }
    }
    return found;
}

pub fn keyframeHasKeyword(stop: *const KeyframeStop, canon_name: []const u8, kw: []const u8): bool {
    let i: usize = 0;
    let matched = false;
    while (i < stop.prop_count) : (i += 1) {
        const p = &stop.properties[i];
        const pn = canonicalizeCssPropertyName(std.mem.trim(u8, p.name, " \t\r\n"));
        if (std.ascii.eqlIgnoreCase(pn, canon_name)) {
            const tv = std.mem.trim(u8, p.value, " \t\r\n");
            matched = std.ascii.eqlIgnoreCase(tv, kw);
        }
    }
    return matched;
}

pub fn getKeyframeColorProp(stop: *const KeyframeStop, canon_name: []const u8): CssColor? {
    let i: usize = 0;
    let found: CssColor? = null;
    while (i < stop.prop_count) : (i += 1) {
        const p = &stop.properties[i];
        if (p.important) continue;
        const pn = canonicalizeCssPropertyName(std.mem.trim(u8, p.name, " \t\r\n"));
        let matches = std.ascii.eqlIgnoreCase(pn, canon_name);
        if (!matches && std.ascii.eqlIgnoreCase(canon_name, "background-color") && std.ascii.eqlIgnoreCase(pn, "background")) {
            matches = true;
        }
        if (!matches && std.ascii.eqlIgnoreCase(pn, "border-color") &&
            (std.ascii.eqlIgnoreCase(canon_name, "border-top-color") ||
            std.ascii.eqlIgnoreCase(canon_name, "border-right-color") ||
            std.ascii.eqlIgnoreCase(canon_name, "border-bottom-color") ||
            std.ascii.eqlIgnoreCase(canon_name, "border-left-color")))
        {
            matches = true;
        }
        if (matches) {
            if (c := CssColor.parse(std.mem.trim(u8, p.value, " \t\r\n"))) {
                found = c;
            }
        }
    }
    return found;
}

pub fn interpolateCssColor(a: CssColor, b: CssColor, t: f32): CssColor {
    const cl_t = if (t <= 0.0) 0.0 else if (t >= 1.0) 1.0 else t;
    const r = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(a.r)) + (@as(f32, @floatFromInt(b.r)) - @as(f32, @floatFromInt(a.r))) * cl_t)));
    const g = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(a.g)) + (@as(f32, @floatFromInt(b.g)) - @as(f32, @floatFromInt(a.g))) * cl_t)));
    const bv = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(a.b)) + (@as(f32, @floatFromInt(b.b)) - @as(f32, @floatFromInt(a.b))) * cl_t)));
    const av = @as(u8, @intFromFloat(@round(@as(f32, @floatFromInt(a.a)) + (@as(f32, @floatFromInt(b.a)) - @as(f32, @floatFromInt(a.a))) * cl_t)));
    return CssColor.rgba(r, g, bv, av);
}

pub fn getKeyframeRawProp(stop: *const KeyframeStop, name: []const u8): ([]const u8)? {
    let i: usize = 0;
    let found: ([]const u8)? = null;
    while (i < stop.prop_count) : (i += 1) {
        const p = &stop.properties[i];
        if (ComputedStyle.eqlCssCustomPropName(p.name, name)) {
            found = std.mem.trim(u8, p.value, " \t\r\n");
        }
    }
    return found;
}


pub fn getKeyframeFilterProp(stop: *const KeyframeStop, prop_name: []const u8): FilterChain? {
    let i: usize = 0;
    let found: FilterChain? = null;
    while (i < stop.prop_count) : (i += 1) {
        const p = &stop.properties[i];
        const pn = canonicalizeCssPropertyName(std.mem.trim(u8, p.name, " \t\r\n"));
        if (std.ascii.eqlIgnoreCase(pn, prop_name)) {
            found = parseFilterChain(p.value);
        }
    }
    return found;
}

pub fn interpolateFilterChain(a: FilterChain, b: FilterChain, t: f32): FilterChain {
    if (a.url_id.len > 0 || b.url_id.len > 0) {
        return if (t < 0.5) a else b;
    }
    const na = @as(usize, a.count);
    const nb = @as(usize, b.count);
    const nmax = @max(na, nb);
    const nmin = @min(na, nb);
    let i: usize = 0;
    while (i < nmin) : (i += 1) {
        if (a.ops[i].kind != b.ops[i].kind) {
            return if (t < 0.5) a else b;
        }
    }
    let out = FilterChain{};
    out.count = @as(u8, @intCast(nmax));
    i = 0;
    while (i < nmax) : (i += 1) {
        const op_a = if (i < na) a.ops[i] else FilterOp{ kind: b.ops[i].kind, amount: filterOpIdentity(b.ops[i].kind) };
        const op_b = if (i < nb) b.ops[i] else FilterOp{ kind: a.ops[i].kind, amount: filterOpIdentity(a.ops[i].kind) };
        let val = op_a.amount + (op_b.amount - op_a.amount) * t;
        switch (op_a.kind) {
            .Blur, .Brightness, .Contrast, .Saturate => {
                if (val < 0.0) val = 0.0;
            },
            .Grayscale, .Invert, .Opacity, .Sepia => {
                val = std.math.clamp(val, 0.0, 1.0);
            },
            else => {},
        }
        out.ops[i] = FilterOp{ kind: op_a.kind, amount: val };
    }
    return out;
}

pub fn getKeyframeClipPathProp(stop: *const KeyframeStop): ClipPath? {
    let i: usize = 0;
    let found: ClipPath? = null;
    while (i < stop.prop_count) : (i += 1) {
        const p = &stop.properties[i];
        const pn = canonicalizeCssPropertyName(std.mem.trim(u8, p.name, " \t\r\n"));
        if (std.ascii.eqlIgnoreCase(pn, "clip-path")) {
            if (cp := parseClipPathValue(p.value)) {
                found = cp;
            }
        }
    }
    return found;
}

pub fn interpolateClipPath(
    out: *ClipPath,
    a: ClipPath,
    b: ClipPath,
    t: f32,
    fs: f32,
    root_font_px: f32,
    vw: f32,
    vh: f32,
    is_vert: bool,
) {
    if (a.kind == ClipPathKind.Polygon && b.kind == ClipPathKind.Polygon && a.point_count == b.point_count && a.point_count > 0 && a.fill_rule_evenodd == b.fill_rule_evenodd) {
        out.* = a;
        const cnt = @min(@as(usize, a.point_count), 32);
        let i: usize = 0;
        while (i < cnt) : (i += 1) {
            out.points[i].x = interpolateLpa(a.points[i].x, b.points[i].x, t, fs, root_font_px, vw, vh, is_vert);
            out.points[i].y = interpolateLpa(a.points[i].y, b.points[i].y, t, fs, root_font_px, vw, vh, is_vert);
        }
        out.round_radius = interpolateLpa(a.round_radius, b.round_radius, t, fs, root_font_px, vw, vh, is_vert);
        return;
    }
    if (a.kind == b.kind && (a.kind == ClipPathKind.Circle || a.kind == ClipPathKind.Ellipse)) {
        out.* = a;
        out.cx = interpolateLpa(a.cx, b.cx, t, fs, root_font_px, vw, vh, is_vert);
        out.cy = interpolateLpa(a.cy, b.cy, t, fs, root_font_px, vw, vh, is_vert);
        if (a.rx.kind == ClipRadiusKind.Length && b.rx.kind == ClipRadiusKind.Length) {
            out.rx.value = interpolateLpa(a.rx.value, b.rx.value, t, fs, root_font_px, vw, vh, is_vert);
        } else {
            out.rx = if (t < 0.5) a.rx else b.rx;
        }
        if (a.ry.kind == ClipRadiusKind.Length && b.ry.kind == ClipRadiusKind.Length) {
            out.ry.value = interpolateLpa(a.ry.value, b.ry.value, t, fs, root_font_px, vw, vh, is_vert);
        } else {
            out.ry = if (t < 0.5) a.ry else b.ry;
        }
        return;
    }
    out.* = if (t < 0.5) a else b;
}

pub fn applyAnimationKeyframes(
    style: *ComputedStyle,
    sheet: *const StyleSheet,
    root_font_px: f32,
    matched_rules: []const usize,
    matched_specs: []const u32,
    doc: *const Document,
    node_id: NodeId,
    out_styles: []const ComputedStyle,
) {
    if (style.animation_name_len == 0 || style.animation_duration_s <= 0.0 || sheet.keyframe_count == 0) return;
    if (style.animation_delay_s > 0.0) return;
    const anim_name = style.animation_name_buf[0..style.animation_name_len];
    const node_shadow_root = getNodeShadowRoot(doc, node_id);
    const kf = StyleSheet.findKeyframes(sheet, anim_name, node_shadow_root) ?? return;
    if (kf.stop_count == 0) return;

    const elapsed: f32 = 0.0 - style.animation_delay_s;
    if (elapsed >= style.animation_duration_s && style.animation_fill_mode != 1 && style.animation_fill_mode != 3) return;
    let t: f32 = elapsed / style.animation_duration_s;
    if (t < 0.0) t = 0.0;
    if (t > 1.0) t = 1.0;
    if (style.animation_timing_len > 0) {
        const tf_str = style.animation_timing_buf[0..style.animation_timing_len];
        if (ef := CssEasingFunction.parse(tf_str) catch null) {
            const eased = ef.sample(@as(f64, t));
            if (std.math.isFinite(eased)) {
                t = @floatCast(eased);
            }
        }
    }

    let stop_a: *const KeyframeStop = &kf.stops[0];
    let stop_b: *const KeyframeStop = &kf.stops[0];
    let local_t: f32 = 0.0;
    if (t <= kf.stops[0].offset) {
        stop_a = &kf.stops[0];
        stop_b = &kf.stops[0];
        local_t = 0.0;
    } else if (t >= kf.stops[kf.stop_count - 1].offset) {
        const last = kf.stop_count - 1;
        stop_a = &kf.stops[last];
        stop_b = &kf.stops[last];
        local_t = 0.0;
    } else {
        let si: usize = 0;
        while (si + 1 < kf.stop_count) : (si += 1) {
            if (kf.stops[si].offset <= t && t <= kf.stops[si + 1].offset) {
                stop_a = &kf.stops[si];
                stop_b = &kf.stops[si + 1];
                const span = stop_b.offset - stop_a.offset;
                local_t = if (span > 0.000001) (t - stop_a.offset) / span else 0.0;
                break;
            }
        }
    }

    const vw = cascadeViewportW();
    const vh = cascadeViewportH();
    const is_vert = style.writing_mode.isVertical();
    const fs = style.font_size_px;

    const lpa_names: [18][]const u8 = [
        "width", "height", "min-width", "min-height", "max-width", "max-height",
        "margin-top", "margin-right", "margin-bottom", "margin-left",
        "padding-top", "padding-right", "padding-bottom", "padding-left",
        "top", "right", "bottom", "left",
    ];
    let pi: usize = 0;
    while (pi < lpa_names.len) : (pi += 1) {
        const pname = lpa_names[pi];
        const opt_a = getKeyframeLpaProp(stop_a, pname);
        const opt_b = getKeyframeLpaProp(stop_b, pname);
        if (opt_a == null && opt_b == null) {
            if (pi == 0 && (keyframeHasKeyword(stop_a, "width", "revert") || keyframeHasKeyword(stop_b, "width", "revert"))) {
                style.width = LengthPercentageOrAuto.autoVal();
                style.width_reverted_to_ua = true;
            } else if (pi == 1 && (keyframeHasKeyword(stop_a, "height", "revert") || keyframeHasKeyword(stop_b, "height", "revert"))) {
                style.height = LengthPercentageOrAuto.autoVal();
                style.height_reverted_to_ua = true;
            }
            continue;
        }

        let base_val = LengthPercentageOrAuto.autoVal();
        if (pi == 0) base_val = style.width
        else if (pi == 1) base_val = style.height
        else if (pi == 2) base_val = style.min_width
        else if (pi == 3) base_val = style.min_height
        else if (pi == 4) base_val = style.max_width
        else if (pi == 5) base_val = style.max_height
        else if (pi == 6) base_val = style.margin_top
        else if (pi == 7) base_val = style.margin_right
        else if (pi == 8) base_val = style.margin_bottom
        else if (pi == 9) base_val = style.margin_left
        else if (pi == 10) base_val = style.padding_top
        else if (pi == 11) base_val = style.padding_right
        else if (pi == 12) base_val = style.padding_bottom
        else if (pi == 13) base_val = style.padding_left
        else if (pi == 14) base_val = style.top
        else if (pi == 15) base_val = style.right
        else if (pi == 16) base_val = style.bottom
        else if (pi == 17) base_val = style.left;

        const va = opt_a ?? base_val;
        const vb = opt_b ?? base_val;
        const interp = interpolateLpa(va, vb, local_t, fs, root_font_px, vw, vh, is_vert);

        if (pi == 0) style.width = interp
        else if (pi == 1) style.height = interp
        else if (pi == 2) style.min_width = interp
        else if (pi == 3) style.min_height = interp
        else if (pi == 4) style.max_width = interp
        else if (pi == 5) style.max_height = interp
        else if (pi == 6) style.margin_top = interp
        else if (pi == 7) style.margin_right = interp
        else if (pi == 8) style.margin_bottom = interp
        else if (pi == 9) style.margin_left = interp
        else if (pi == 10) style.padding_top = interp
        else if (pi == 11) style.padding_right = interp
        else if (pi == 12) style.padding_bottom = interp
        else if (pi == 13) style.padding_left = interp
        else if (pi == 14) style.top = interp
        else if (pi == 15) style.right = interp
        else if (pi == 16) style.bottom = interp
        else if (pi == 17) style.left = interp;
    }

    const color_names: [6][]const u8 = [
        "color", "background-color",
        "border-top-color", "border-right-color", "border-bottom-color", "border-left-color",
    ];
    const color_slots: [6]usize = [
        PROP_COLOR, PROP_BG_COLOR,
        PROP_BORDER_TOP_COLOR, PROP_BORDER_RIGHT_COLOR, PROP_BORDER_BOTTOM_COLOR, PROP_BORDER_LEFT_COLOR,
    ];
    let ci: usize = 0;
    while (ci < color_names.len) : (ci += 1) {
        const slot = color_slots[ci];
        if ((style.weights[slot] >> 63) != 0) continue;
        if (ci >= 2 && (style.weights[PROP_BORDER_COLOR] >> 63) != 0) continue;
        const opt_a = getKeyframeColorProp(stop_a, color_names[ci]);
        const opt_b = getKeyframeColorProp(stop_b, color_names[ci]);
        if (opt_a == null && opt_b == null) continue;
        let base_c = style.color;
        if (ci == 1) base_c = style.background_color
        else if (ci == 2) base_c = style.border_top_color
        else if (ci == 3) base_c = style.border_right_color
        else if (ci == 4) base_c = style.border_bottom_color
        else if (ci == 5) base_c = style.border_left_color;
        const ca = opt_a ?? base_c;
        const cb = opt_b ?? base_c;
        const ic = interpolateCssColor(ca, cb, local_t);
        if (ci == 0) style.color = ic
        else if (ci == 1) style.background_color = ic
        else if (ci == 2) { style.border_top_color = ic; style.has_border_top_color = true; }
        else if (ci == 3) { style.border_right_color = ic; style.has_border_right_color = true; }
        else if (ci == 4) { style.border_bottom_color = ic; style.has_border_bottom_color = true; }
        else if (ci == 5) { style.border_left_color = ic; style.has_border_left_color = true; }
    }

    if ((style.weights[PROP_CLIP_PATH] >> 63) == 0) {
        const cp_a = getKeyframeClipPathProp(stop_a);
        const cp_b = getKeyframeClipPathProp(stop_b);
        if (cp_a != null || cp_b != null) {
            const ca = cp_a ?? style.clip_path;
            const cb = cp_b ?? style.clip_path;
            if (ca.kind != ClipPathKind.None && cb.kind != ClipPathKind.None) {
                interpolateClipPath(&style.clip_path, ca, cb, local_t, fs, root_font_px, vw, vh, is_vert);
            } else {
                style.clip_path = if (local_t < 0.5) ca else cb;
            }
            style.clip_path_inset = ClipPathInset{};
        }
    }

    if ((style.weights[PROP_FILTER] >> 63) == 0) {
        const fa = getKeyframeFilterProp(stop_a, "filter");
        const fb = getKeyframeFilterProp(stop_b, "filter");
        if (fa != null || fb != null) {
            const ca = fa ?? style.filter_chain;
            const cb = fb ?? style.filter_chain;
            style.filter_chain = interpolateFilterChain(ca, cb, local_t);
            style.has_filter_effect = (style.filter_chain.count > 0 || style.filter_chain.url_id.len > 0);
        }
    }
    if ((style.weights[PROP_BACKDROP_FILTER] >> 63) == 0) {
        const bfa = getKeyframeFilterProp(stop_a, "backdrop-filter");
        const bfb = getKeyframeFilterProp(stop_b, "backdrop-filter");
        if (bfa != null || bfb != null) {
            const ca = bfa ?? style.backdrop_filter_chain;
            const cb = bfb ?? style.backdrop_filter_chain;
            style.backdrop_filter_chain = interpolateFilterChain(ca, cb, local_t);
            style.has_backdrop_filter = (style.backdrop_filter_chain.count > 0 || style.backdrop_filter_chain.url_id.len > 0);
        }
    }

    // Custom properties (--*) in @keyframes (supports revert / revert-layer to underlying value)
    let cp_names: [8][]const u8 = [""; 8];
    let cp_cnt: usize = 0;
    let sa_i: usize = 0;
    while (sa_i < stop_a.prop_count) : (sa_i += 1) {
        const pn = std.mem.trim(u8, stop_a.properties[sa_i].name, " \t\r\n");
        if (std.mem.startsWith(u8, pn, "--") && cp_cnt < 8) {
            let dup = false;
            let di: usize = 0;
            while (di < cp_cnt) : (di += 1) {
                if (ComputedStyle.eqlCssCustomPropName(cp_names[di], pn)) { dup = true; break; }
            }
            if (!dup) { cp_names[cp_cnt] = pn; cp_cnt += 1; }
        }
    }
    let sb_i: usize = 0;
    while (sb_i < stop_b.prop_count) : (sb_i += 1) {
        const pn = std.mem.trim(u8, stop_b.properties[sb_i].name, " \t\r\n");
        if (std.mem.startsWith(u8, pn, "--") && cp_cnt < 8) {
            let dup = false;
            let di: usize = 0;
            while (di < cp_cnt) : (di += 1) {
                if (ComputedStyle.eqlCssCustomPropName(cp_names[di], pn)) { dup = true; break; }
            }
            if (!dup) { cp_names[cp_cnt] = pn; cp_cnt += 1; }
        }
    }
    if (cp_cnt > 0) {
        const saved_cp = style.custom_props;
        const saved_cp_cnt = style.custom_prop_count;
        let anim_cp_bufs: [8][48]u8 = [[0; 48]; 8];
        let animated_any_cp = false;
        let cpi: usize = 0;
        while (cpi < cp_cnt) : (cpi += 1) {
            const cp_name = cp_names[cpi];
            const under_opt = style.getCustomProp(cp_name);
            const raw_a = getKeyframeRawProp(stop_a, cp_name);
            const raw_b = getKeyframeRawProp(stop_b, cp_name);
            let val_a_opt: ([]const u8)? = under_opt;
            if (ra := raw_a) {
                if (!isCssRevertKeyword(ra)) val_a_opt = ra;
            }
            let val_b_opt: ([]const u8)? = under_opt;
            if (rb := raw_b) {
                if (!isCssRevertKeyword(rb)) val_b_opt = rb;
            }
            if (val_a_opt != null && val_b_opt != null) {
                if (lpa_a := LengthPercentageOrAuto.parse(val_a_opt.?)) {
                    if (lpa_b := LengthPercentageOrAuto.parse(val_b_opt.?)) {
                        const interp_lpa = interpolateLpa(lpa_a, lpa_b, local_t, fs, root_font_px, vw, vh, is_vert);
                        const px_v = interp_lpa.resolvePx(0.0, fs, root_font_px, vw, vh);
                        const formatted = std.fmt.bufPrint(anim_cp_bufs[cpi][0..], "{d}px", .{px_v}) catch "";
                        if (formatted.len > 0) {
                            style.setCustomProp(cp_name, formatted, 0xFFFF_FFFF_FFFF_FFFF);
                            animated_any_cp = true;
                        }
                    }
                }
            }
        }
        if (animated_any_cp) {
            let empty_bw: [0]f32 = [];
            let empty_bh: [0]f32 = [];
            let mr_i: usize = 0;
            while (mr_i < matched_rules.len) : (mr_i += 1) {
                const rules = sheet.rules_ptr ?? break;
                const rule = &rules[matched_rules[mr_i]];
                const best_spec = matched_specs[mr_i];
                let d_i: usize = 0;
                while (d_i < rule.decl_count) : (d_i += 1) {
                    const decl = &rule.declarations[d_i];
                    const dname = std.mem.trim(u8, decl.name, " \t\r\n");
                    if (!std.mem.startsWith(u8, dname, "--") && ComputedStyle.hasVarCallIgnoreCase(decl.value)) {
                        const rw = packWeightLayeredScoped(false, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, 0x00FF_FFFF) | (@as(u64, 1) << 61);
                        applyPropertyWithCq(style, decl, rw, doc, node_id, out_styles, empty_bw[0..0], empty_bh[0..0], root_font_px);
                    }
                }
                let imp_i: usize = 0;
                while (imp_i < rule.important_count) : (imp_i += 1) {
                    const decl = &rule.important_declarations[imp_i];
                    const iname = std.mem.trim(u8, decl.name, " \t\r\n");
                    if (!std.mem.startsWith(u8, iname, "--") && ComputedStyle.hasVarCallIgnoreCase(decl.value)) {
                        const rw = packWeightLayeredScoped(true, false, rule.scope_shadow_root != NULL_NODE, rule.layer_order, best_spec, 0x00FF_FFFF);
                        applyPropertyWithCq(style, decl, rw, doc, node_id, out_styles, empty_bw[0..0], empty_bh[0..0], root_font_px);
                    }
                }
            }
            const cnode = &doc.nodes.items[@as(usize, node_id)];
            if (cnode.inline_style.len > 0) {
                const clean_c_inline = sanitizeInlineStyle(cnode.inline_style);
                let it = std.mem.splitScalar(u8, clean_c_inline, ';');
                while (raw_decl := it.next()) {
                    if (prop := StyleSheet.parsePropertyNormalized(raw_decl)) {
                        const pname = std.mem.trim(u8, prop.name, " \t\r\n");
                        if (!std.mem.startsWith(u8, pname, "--") && ComputedStyle.hasVarCallIgnoreCase(prop.value)) {
                            const rw = packWeightLayered(prop.important, true, UNLAYERED_ORDER, 0, 0x00FF_FFFF);
                            applyPropertyWithCq(style, &prop, rw, doc, node_id, out_styles, empty_bw[0..0], empty_bh[0..0], root_font_px);
                        }
                    }
                }
            }
        }
        style.custom_props = saved_cp;
        style.custom_prop_count = saved_cp_cnt;
    }
}

pub fn styleHasCounterReset(st: *const ComputedStyle, cname: []const u8): bool {
    if (!st.has_counter_reset) return false;
    let i: usize = 0;
    while (i < st.counter_reset_count) : (i += 1) {
        const op = &st.counter_resets[i];
        if (std.mem.eql(u8, op.name[0..op.name_len], cname)) return true;
    }
    return false;
}

pub fn styleGetCounterInc(st: *const ComputedStyle, cname: []const u8): i32? {
    if (!st.has_counter_inc) return null;
    let i: usize = st.counter_inc_count;
    while (i > 0) {
        i -= 1;
        const op = &st.counter_incs[i];
        if (std.mem.eql(u8, op.name[0..op.name_len], cname)) return op.val;
    }
    return if (st.counter_inc_count == 0) @as(i32, 0) else null;
}

pub fn styleGetCounterSet(st: *const ComputedStyle, cname: []const u8): i32? {
    if (!st.has_counter_set) return null;
    let i: usize = st.counter_set_count;
    while (i > 0) {
        i -= 1;
        const op = &st.counter_sets[i];
        if (std.mem.eql(u8, op.name[0..op.name_len], cname)) return op.val;
    }
    return null;
}

pub fn collectReversedElementAndChildren(
    doc: *const Document,
    styles: []const ComputedStyle,
    node_id: NodeId,
    cname: []const u8,
    sum_inc: *i32,
    last_inc: *i32,
    found_set: *bool,
    resolved_start: *i32,
    is_root_reset: bool,
) {
    if (found_set.* || node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) return;
    const cnode = &doc.nodes.items[@as(usize, node_id)];
    let is_contents = false;
    if (cnode.node_type == NodeType.Element && @as(usize, node_id) < styles.len) {
        const cst = &styles[@as(usize, node_id)];
        if (cst.display.isNone()) return;
        is_contents = cst.display.isContents();
        if (!is_contents) {
            const is_list_item = cst.display.isListItem() || (cnode.hasTag("li") && cst.weights[PROP_DISPLAY] == 0);
            const is_list_container = (cnode.hasTag("ol") || cnode.hasTag("ul") || cnode.hasTag("menu")) && !cst.has_counter_reset;
            const resets_cname = !is_root_reset && (styleHasCounterReset(cst, cname) || (std.mem.eql(u8, cname, "list-item") && is_list_container));
            if (resets_cname) return;

            let inc: i32 = 0;
            if (explicit_inc := styleGetCounterInc(cst, cname)) {
                inc = explicit_inc;
            } else if (std.mem.eql(u8, cname, "list-item") && is_list_item && (!cst.has_counter_inc || cst.counter_inc_count > 0)) {
                inc = -1;
            }

            let set_val_opt = styleGetCounterSet(cst, cname);
            if (set_val_opt == null && std.mem.eql(u8, cname, "list-item") && cnode.hasTag("li")) {
                if (v_attr := cnode.getAttribute("value")) {
                    set_val_opt = std.fmt.parseInt(i32, std.mem.trim(u8, v_attr, " \t\r\n"), 10) catch null;
                }
            }
            if (sv := set_val_opt) {
                const eff_inc = if (inc != 0) inc else last_inc.*;
                resolved_start.* = sv - eff_inc - sum_inc.*;
                found_set.* = true;
                return;
            }
            if (inc != 0) {
                last_inc.* = inc;
                sum_inc.* += inc;
            }
        }
        let bci: usize = 0;
        while (bci < cst.before_counter_inc_count) : (bci += 1) {
            const bop = &cst.before_counter_incs[bci];
            if (std.mem.eql(u8, bop.name[0..bop.name_len], cname) && bop.val != 0) {
                last_inc.* = bop.val;
                sum_inc.* += bop.val;
            }
        }
    }
    let ch = cnode.first_child;
    while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
        if (found_set.*) return;
        collectReversedElementAndChildren(doc, styles, ch, cname, sum_inc, last_inc, found_set, resolved_start, false);
        ch = doc.nodes.items[@as(usize, ch)].next_sibling;
    }
    if (!found_set.* && cnode.node_type == NodeType.Element && @as(usize, node_id) < styles.len) {
        const cst_after = &styles[@as(usize, node_id)];
        let aci: usize = 0;
        while (aci < cst_after.after_counter_inc_count) : (aci += 1) {
            const aop = &cst_after.after_counter_incs[aci];
            if (std.mem.eql(u8, aop.name[0..aop.name_len], cname) && aop.val != 0) {
                last_inc.* = aop.val;
                sum_inc.* += aop.val;
            }
        }
    }
}

pub fn computeReversedStart(doc: *const Document, styles: []const ComputedStyle, container_id: NodeId, cname: []const u8, include_following_siblings: bool): i32 {
    let sum_inc: i32 = 0;
    let last_inc: i32 = -1;
    let found_set = false;
    let resolved_start: i32 = 0;
    collectReversedElementAndChildren(doc, styles, container_id, cname, &sum_inc, &last_inc, &found_set, &resolved_start, true);
    if (include_following_siblings && !found_set) {
        let sib = doc.nodes.items[@as(usize, container_id)].next_sibling;
        while (sib != NULL_NODE && @as(usize, sib) < doc.nodes.items.len) {
            if (found_set) break;
            const snode = &doc.nodes.items[@as(usize, sib)];
            if (snode.node_type == NodeType.Element && @as(usize, sib) < styles.len) {
                const sst = &styles[@as(usize, sib)];
                if (!sst.display.isNone()) {
                    const is_list_container = (snode.hasTag("ol") || snode.hasTag("ul") || snode.hasTag("menu")) && !sst.has_counter_reset;
                    const resets_cname = styleHasCounterReset(sst, cname) || (std.mem.eql(u8, cname, "list-item") && is_list_container);
                    if (resets_cname) break;
                }
            }
            collectReversedElementAndChildren(doc, styles, sib, cname, &sum_inc, &last_inc, &found_set, &resolved_start, false);
            sib = snode.next_sibling;
        }
    }
    if (found_set) return resolved_start;
    return -sum_inc - last_inc;
}

pub fn resolveSlotCountersRecursive(
    doc: *const Document,
    styles: []ComputedStyle,
    slot_id: NodeId,
    stack: *CssCounterStack,
    pass_scope: usize,
    depth: usize,
    tree_depth: u32,
) {
    if (depth > 8 || slot_id == NULL_NODE || @as(usize, slot_id) >= doc.nodes.items.len) return;
    const slot_node = &doc.nodes.items[@as(usize, slot_id)];
    const sr_id = getNodeShadowRoot(doc, slot_id);
    let matched: usize = 0;
    if (sr_id != NULL_NODE && @as(usize, sr_id) < doc.nodes.items.len) {
        const host_id = doc.nodes.items[@as(usize, sr_id)].parent;
        if (host_id != NULL_NODE && @as(usize, host_id) < doc.nodes.items.len) {
            const slot_name = slot_node.getAttribute("name") ?? "";
            let lc = doc.nodes.items[@as(usize, host_id)].first_child;
            while (lc != NULL_NODE && @as(usize, lc) < doc.nodes.items.len) {
                const lnode = &doc.nodes.items[@as(usize, lc)];
                let matches = false;
                if (lnode.node_type == NodeType.Element) {
                    const target_slot = lnode.getAttribute("slot") ?? "";
                    matches = std.mem.eql(u8, target_slot, slot_name);
                } else if (lnode.node_type == NodeType.Text) {
                    matches = (slot_name.len == 0);
                }
                if (matches) {
                    if (lnode.node_type == NodeType.Element && lnode.hasTag("slot")) {
                        resolveSlotCountersRecursive(doc, styles, lc, stack, pass_scope, depth + 1, tree_depth);
                    } else {
                        resolveCountersRecursive(doc, styles, lc, stack, pass_scope, tree_depth);
                    }
                    matched += 1;
                }
                lc = lnode.next_sibling;
            }
        }
    }
    if (matched == 0) {
        let fc = slot_node.first_child;
        while (fc != NULL_NODE && @as(usize, fc) < doc.nodes.items.len) {
            resolveCountersRecursive(doc, styles, fc, stack, pass_scope, tree_depth);
            fc = doc.nodes.items[@as(usize, fc)].next_sibling;
        }
    }
}

pub fn stackHasCounterBefore(stack: *const CssCounterStack, cname: []const u8, limit: usize): bool {
    const trimmed = std.mem.trim(u8, cname, " \t\r\n");
    if (trimmed.len == 0) return false;
    const bound = @min(limit, stack.count);
    let i: usize = 0;
    while (i < bound) : (i += 1) {
        const e = &stack.entries[i];
        if (std.mem.eql(u8, e.name[0..e.name_len], trimmed)) return true;
    }
    return false;
}

pub fn stackHasAncestorCounter(stack: *const CssCounterStack, cname: []const u8, limit: usize, cur_depth: u32): bool {
    const trimmed = std.mem.trim(u8, cname, " \t\r\n");
    if (trimmed.len == 0) return false;
    const bound = @min(limit, stack.count);
    let i: usize = 0;
    while (i < bound) : (i += 1) {
        const e = &stack.entries[i];
        if (std.mem.eql(u8, e.name[0..e.name_len], trimmed) && e.depth < cur_depth) return true;
    }
    return false;
}

pub fn resolveCountersRecursive(
    doc: *const Document,
    styles: []ComputedStyle,
    node_id: NodeId,
    stack: *CssCounterStack,
    scope_base: usize,
    tree_depth: u32,
) {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len || @as(usize, node_id) >= styles.len) return;
    const node = &doc.nodes.items[@as(usize, node_id)];
    let is_contain_style = false;
    let is_contents = false;
    const entry_stack_count = stack.count;
    let has_shadowing_reset = false;
    let pre_marker_scope_base = stack.count;
    let has_marker_reset = false;
    if (node.node_type == NodeType.Element) {
        let st = &styles[@as(usize, node_id)];
        if (st.display.isNone()) return;
        is_contain_style = st.contain_style;
        is_contents = st.display.isContents() || node.hasTag("slot");

        // Elements without boxes (display: contents) must not reset, increment, or set counters.
        if (!is_contents) {
            // 1. counter-reset (explicit or implicit <ol>/<ul>/<menu>)
            let reset_list_item = false;
            let has_reversed_reset = false;
            if (st.has_counter_reset) {
                const is_lc = node.hasTag("ol") || node.hasTag("ul") || node.hasTag("menu");
                let ri: usize = 0;
                while (ri < st.counter_reset_count) : (ri += 1) {
                    const op = &st.counter_resets[ri];
                    const cname = op.name[0..op.name_len];
                    if (std.mem.eql(u8, cname, "list-item")) reset_list_item = true;
                    if (op.reversed) has_reversed_reset = true;
                    let rval = op.val;
                    if (op.reversed && !op.has_val) {
                        const include_sibs = !is_lc || !stackHasCounterBefore(stack, cname, scope_base);
                        rval = computeReversedStart(doc, styles, node_id, cname, include_sibs);
                    }
                    if ((is_lc || !op.reversed) && stackHasAncestorCounter(stack, cname, scope_base, tree_depth)) {
                        has_shadowing_reset = true;
                    }
                    stack.pushResetScopedDepth(cname, rval, op.reversed, scope_base, tree_depth);
                }
            }
            if (!reset_list_item && (!st.has_counter_reset || has_reversed_reset)) {
                if (node.hasTag("ol")) {
                    const is_rev = node.hasAttribute("reversed");
                    let init_val: i32 = 0;
                    if (s_attr := node.getAttribute("start")) {
                        const s_parsed = std.fmt.parseInt(i32, std.mem.trim(u8, s_attr, " \t\r\n"), 10) catch 1;
                        init_val = if (is_rev) s_parsed + 1 else s_parsed - 1;
                    } else if (is_rev) {
                        const include_sibs_ol = !stackHasCounterBefore(stack, "list-item", scope_base);
                        init_val = computeReversedStart(doc, styles, node_id, "list-item", include_sibs_ol);
                    }
                    let has_prev_elem_sib = false;
                    let ps = node.prev_sibling;
                    while (ps != NULL_NODE && @as(usize, ps) < doc.nodes.items.len) {
                        const psn = &doc.nodes.items[@as(usize, ps)];
                        if (psn.node_type == NodeType.Element) {
                            has_prev_elem_sib = true;
                            break;
                        }
                        ps = psn.prev_sibling;
                    }
                    if ((is_rev || !has_prev_elem_sib) && stackHasAncestorCounter(stack, "list-item", scope_base, tree_depth)) {
                        has_shadowing_reset = true;
                    }
                    stack.pushResetScopedDepth("list-item", init_val, is_rev, scope_base, tree_depth);
                } else if (node.hasTag("ul") || node.hasTag("menu")) {
                    if (stackHasAncestorCounter(stack, "list-item", scope_base, tree_depth)) {
                        has_shadowing_reset = true;
                    }
                    stack.pushResetScopedDepth("list-item", 0, false, scope_base, tree_depth);
                }
            }

            // 2. counter-increment (explicit or implicit display: list-item)
            let inc_list_item = false;
            if (st.has_counter_inc) {
                let ii: usize = 0;
                while (ii < st.counter_inc_count) : (ii += 1) {
                    const op = &st.counter_incs[ii];
                    const cname = op.name[0..op.name_len];
                    if (std.mem.eql(u8, cname, "list-item")) inc_list_item = true;
                    stack.incrementDepth(cname, op.val, tree_depth);
                }
                if (st.counter_inc_count == 0) inc_list_item = true; // counter-increment: none
            }
            const is_li_elem = st.display.isListItem() || (node.hasTag("li") && st.weights[PROP_DISPLAY] == 0);
            if (!inc_list_item && is_li_elem) {
                const delta: i32 = if (stack.isCounterReversed("list-item")) -1 else 1;
                stack.incrementDepth("list-item", delta, tree_depth);
            }

            // 3. counter-set (explicit or <li value="N">)
            let set_list_item = false;
            if (st.has_counter_set) {
                let si: usize = 0;
                while (si < st.counter_set_count) : (si += 1) {
                    const op = &st.counter_sets[si];
                    const cname = op.name[0..op.name_len];
                    if (std.mem.eql(u8, cname, "list-item")) set_list_item = true;
                    stack.setCounterDepth(cname, op.val, tree_depth);
                }
            }
            if (!set_list_item && node.hasTag("li")) {
                if (v_attr := node.getAttribute("value")) {
                    if (v_parsed := std.fmt.parseInt(i32, std.mem.trim(u8, v_attr, " \t\r\n"), 10) catch null) {
                        stack.setCounterDepth("list-item", v_parsed, tree_depth);
                    }
                }
            }

            if (is_li_elem) {
                if (li_val := stack.getCounterValue("list-item")) {
                    st.resolved_list_item_val = li_val;
                    st.has_resolved_list_item_val = true;
                }
            }
        }

        // ::marker counter-reset / counter-increment / counter-set and content resolution
        // ::marker only exists on list-item boxes; avoid running marker counter ops on html/body/ol.
        pre_marker_scope_base = stack.count;
        const has_marker_box = !is_contents && !st.has_marker_content_none && (st.display.isListItem() || (node.hasTag("li") && st.weights[PROP_DISPLAY] == 0));
        if (has_marker_box) {
            if (st.marker_counter_reset_count > 0) {
                has_marker_reset = true;
                let mri: usize = 0;
                while (mri < st.marker_counter_reset_count) : (mri += 1) {
                    const mop = &st.marker_counter_resets[mri];
                    stack.pushResetScoped(mop.name[0..mop.name_len], mop.val, mop.reversed, pre_marker_scope_base);
                }
            }
            if (st.marker_counter_inc_count > 0) {
                let mii: usize = 0;
                while (mii < st.marker_counter_inc_count) : (mii += 1) {
                    const mop = &st.marker_counter_incs[mii];
                    stack.increment(mop.name[0..mop.name_len], mop.val);
                }
            }
            if (st.marker_counter_set_count > 0) {
                let msi: usize = 0;
                while (msi < st.marker_counter_set_count) : (msi += 1) {
                    const mop = &st.marker_counter_sets[msi];
                    stack.setCounter(mop.name[0..mop.name_len], mop.val);
                }
            }
            if (st.has_marker_content && st.marker_content_expr_len > 0) {
                if (wlen := resolveMarkerContentWithStack(st.marker_content_expr_buf[0..st.marker_content_expr_len], node, st, stack, st.marker_resolved_content_buf[0..])) {
                    st.marker_resolved_content_len = wlen;
                    st.has_marker_resolved_content = true;
                }
            }
        }

        const pre_before_scope = stack.count;
        let has_before_reset = false;
        if (st.before_counter_reset_count > 0) {
            has_before_reset = true;
            let bri: usize = 0;
            while (bri < st.before_counter_reset_count) : (bri += 1) {
                const bop = &st.before_counter_resets[bri];
                stack.pushResetScopedDepth(bop.name[0..bop.name_len], bop.val, bop.reversed, pre_before_scope, tree_depth);
            }
        }
        let before_inc_list_item = false;
        let bci: usize = 0;
        while (bci < st.before_counter_inc_count) : (bci += 1) {
            const bop = &st.before_counter_incs[bci];
            if (std.mem.eql(u8, bop.name[0..bop.name_len], "list-item")) before_inc_list_item = true;
            stack.incrementDepth(bop.name[0..bop.name_len], bop.val, tree_depth);
        }
        if (!before_inc_list_item && st.has_before_content) {
            if (bd := st.before_display) {
                if (bd.isListItem()) {
                    const b_delta: i32 = if (stack.isCounterReversed("list-item")) -1 else 1;
                    stack.incrementDepth("list-item", b_delta, tree_depth);
                    if (li_val_b := stack.getCounterValue("list-item")) {
                        st.before_resolved_list_item_val = li_val_b;
                        st.has_before_resolved_list_item_val = true;
                    }
                }
            }
        }
        if (st.before_counter_set_count > 0) {
            let bsi: usize = 0;
            while (bsi < st.before_counter_set_count) : (bsi += 1) {
                const bop = &st.before_counter_sets[bsi];
                stack.setCounterDepth(bop.name[0..bop.name_len], bop.val, tree_depth);
            }
        }
        if (st.before_content_expr_len > 0) {
            if (wlen := resolvePseudoContentExpr(st.before_content_expr_buf[0..st.before_content_expr_len], node, stack, st.before_content_buf[0..])) {
                st.before_content_len = wlen;
                st.has_before_content = true;
            }
        }
        if (has_before_reset) {
            let bw_idx = pre_before_scope;
            let br_idx = pre_before_scope;
            while (br_idx < stack.count) : (br_idx += 1) {
                const bent = stack.entries[br_idx];
                const bent_name = bent.name[0..bent.name_len];
                if (!stackHasCounterBefore(stack, bent_name, pre_before_scope)) {
                    if (bw_idx != br_idx) {
                        stack.entries[bw_idx] = bent;
                    }
                    bw_idx += 1;
                }
            }
            stack.count = bw_idx;
        }
    }
    const child_scope_base = if (node.node_type == NodeType.Element) pre_marker_scope_base else stack.count;
    const is_slot = (node.node_type == NodeType.Element) && node.hasTag("slot");
    const has_shadow = (node.node_type == NodeType.Element) && (node.shadow_root != NULL_NODE) && (@as(usize, node.shadow_root) < doc.nodes.items.len);
    let ch = node.first_child;
    if (is_contain_style) {
        let sub_stack = CssCounterStack{};
        if (has_shadow) {
            resolveCountersRecursive(doc, styles, node.shadow_root, &sub_stack, 0, 0);
        } else if (is_slot) {
            resolveSlotCountersRecursive(doc, styles, node_id, &sub_stack, 0, 0, 0);
        } else {
            while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
                resolveCountersRecursive(doc, styles, ch, &sub_stack, 0, 0);
                ch = doc.nodes.items[@as(usize, ch)].next_sibling;
            }
        }
    } else {
        const pass_scope = if (is_contents) scope_base else child_scope_base;
        const child_depth: u32 = if (is_contents) tree_depth else tree_depth + 1;
        if (has_shadow) {
            resolveCountersRecursive(doc, styles, node.shadow_root, stack, pass_scope, child_depth);
        } else if (is_slot) {
            resolveSlotCountersRecursive(doc, styles, node_id, stack, pass_scope, 0, child_depth);
        } else {
            while (ch != NULL_NODE && @as(usize, ch) < doc.nodes.items.len) {
                resolveCountersRecursive(doc, styles, ch, stack, pass_scope, child_depth);
                ch = doc.nodes.items[@as(usize, ch)].next_sibling;
            }
        }
        if (node.node_type == NodeType.Element) {
            let st_after = &styles[@as(usize, node_id)];
            let after_is_li = false;
            if (st_after.has_after_content) {
                if (ad := st_after.after_display) {
                    after_is_li = ad.isListItem();
                }
            }
            if (after_is_li || st_after.after_counter_reset_count > 0 || st_after.after_counter_inc_count > 0 || st_after.after_counter_set_count > 0) {
                const pre_after_scope = stack.count;
                let has_after_reset = false;
                if (st_after.after_counter_reset_count > 0) {
                    has_after_reset = true;
                    let ari: usize = 0;
                    while (ari < st_after.after_counter_reset_count) : (ari += 1) {
                        const aop = &st_after.after_counter_resets[ari];
                        stack.pushResetScopedDepth(aop.name[0..aop.name_len], aop.val, aop.reversed, pre_after_scope, tree_depth);
                    }
                }
                let after_inc_list_item = false;
                let aci: usize = 0;
                while (aci < st_after.after_counter_inc_count) : (aci += 1) {
                    const aop = &st_after.after_counter_incs[aci];
                    if (std.mem.eql(u8, aop.name[0..aop.name_len], "list-item")) after_inc_list_item = true;
                    stack.incrementDepth(aop.name[0..aop.name_len], aop.val, tree_depth);
                }
                if (after_is_li && !after_inc_list_item) {
                    const a_delta: i32 = if (stack.isCounterReversed("list-item")) -1 else 1;
                    stack.incrementDepth("list-item", a_delta, tree_depth);
                    if (li_val_a := stack.getCounterValue("list-item")) {
                        st_after.after_resolved_list_item_val = li_val_a;
                        st_after.has_after_resolved_list_item_val = true;
                    }
                }
                if (st_after.after_counter_set_count > 0) {
                    let asi: usize = 0;
                    while (asi < st_after.after_counter_set_count) : (asi += 1) {
                        const aop = &st_after.after_counter_sets[asi];
                        stack.setCounterDepth(aop.name[0..aop.name_len], aop.val, tree_depth);
                    }
                }
                if (st_after.after_content_expr_len > 0) {
                    if (wlen := resolvePseudoContentExpr(st_after.after_content_expr_buf[0..st_after.after_content_expr_len], node, stack, st_after.after_content_buf[0..])) {
                        st_after.after_content_len = wlen;
                        st_after.has_after_content = true;
                    }
                }
                if (has_after_reset) {
                    stack.count = pre_after_scope;
                }
            } else if (st_after.after_content_expr_len > 0) {
                if (wlen := resolvePseudoContentExpr(st_after.after_content_expr_buf[0..st_after.after_content_expr_len], node, stack, st_after.after_content_buf[0..])) {
                    st_after.after_content_len = wlen;
                    st_after.has_after_content = true;
                }
            }
        }
        if (!is_contents) {
            const limit_base = if (has_marker_reset) pre_marker_scope_base else child_scope_base;
            if (has_shadowing_reset) {
                const is_lc_exit = node.hasTag("ol") || node.hasTag("ul") || node.hasTag("menu");
                let write_idx = entry_stack_count;
                let read_idx = entry_stack_count;
                while (read_idx < limit_base && read_idx < stack.count) : (read_idx += 1) {
                    const ent = stack.entries[read_idx];
                    const ent_name = ent.name[0..ent.name_len];
                    if ((!is_lc_exit && ent.reversed) || !stackHasAncestorCounter(stack, ent_name, scope_base, tree_depth)) {
                        if (write_idx != read_idx) {
                            stack.entries[write_idx] = ent;
                        }
                        write_idx += 1;
                    }
                }
                stack.count = write_idx;
            } else {
                stack.count = limit_base;
            }
        }
    }
}

pub fn resolveCountersAndPseudo(doc: *const Document, styles: []ComputedStyle) {
    let stack = CssCounterStack{};
    const root_id = if (doc.root_element != NULL_NODE) doc.root_element else 1;
    resolveCountersRecursive(doc, styles, root_id, &stack, 0, 0);
}


