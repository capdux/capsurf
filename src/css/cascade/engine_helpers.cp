// src/css/cascade/engine_helpers.cp
// Shared Cascade helpers: weight packing, shadow DOM :host/:slotted, cq* units, revert, sibling-index/count, attr(), pseudo & marker decls.

import {
    Document,
    NodeData,
    NodeType,
    NodeId,
    NULL_NODE,
} from "../../dom/dom.cp";
import { SelectorList, Matcher } from "../matcher.cp";
import { parseAttrExpr, evaluateCssAttr } from "../attr_evaluator.cp";
import {
    CssColor,
    CssUnit,
    CssLength,
    CssCalc,
    CssProperty,
} from "cap:css";
import {
    isCssWideKeyword,
    isCssRevertKeyword,
    parseFontSizeKeywordPx,
    parseQuotesPair,
    parseCounterOps,
    Visibility,
    BoxSizing,
    cascadeViewportW,
    cascadeViewportH,
    hasVarCallIgnoreCase,
    internResolvedCustomProp,
    OverflowMode,
    WritingMode,
    ContainerType,
} from "./types.cp";
import { LengthPercentageOrAuto } from "./values.cp";
import { ComputedStyle } from "./computed_style.cp";
import { UNLAYERED_ORDER, MatchedDeclEntry } from "./stylesheet.cp";

pub fn packWeight(important: bool, is_inline: bool, specificity: u32, source_order: u32): u64 {
    return packWeightLayered(important, is_inline, UNLAYERED_ORDER, specificity, source_order);
}

pub fn packWeightLayered(important: bool, is_inline: bool, layer_order: u16, specificity: u32, source_order: u32): u64 {
    return packWeightLayeredScoped(important, is_inline, false, layer_order, specificity, source_order);
}

pub fn packWeightLayeredScoped(important: bool, is_inline: bool, is_shadow: bool, layer_order: u16, specificity: u32, source_order: u32): u64 {
    const imp_bit: u64 = if (important) (@as(u64, 1) << @as(u6, 63)) else 0;
    const inl_bit: u64 = if (is_inline) (@as(u64, 1) << @as(u6, 62)) else 0;
    const tree_ctx_bit: u64 = if (important) (if (is_shadow) (@as(u64, 1) << @as(u6, 61)) else 0) else (if (is_shadow) 0 else (@as(u64, 1) << @as(u6, 61)));
    const clamped_layer = @min(layer_order, UNLAYERED_ORDER);
    const eff_layer: u64 = if (important) @as(u64, UNLAYERED_ORDER - clamped_layer) else @as(u64, clamped_layer);
    const layer_bits: u64 = (eff_layer & 0x3FF) << @as(u6, 51);
    const spec_bits: u64 = (@as(u64, specificity & 0x3FFFFFFF) << @as(u6, 21));
    const ord_bits: u64 = @as(u64, source_order & 0x1FFFFF);
    return imp_bit | inl_bit | tree_ctx_bit | layer_bits | spec_bits | ord_bits;
}

pub fn getNodeShadowRoot(doc: *const Document, node_id: NodeId): NodeId {
    let cur = node_id;
    let hops: usize = 0;
    const total = doc.nodes.items.len;
    while (cur != NULL_NODE && @as(usize, cur) < total && hops < 256) : (hops += 1) {
        const n = &doc.nodes.items[@as(usize, cur)];
        if (n.node_type == NodeType.Document && std.mem.eql(u8, n.tag_name, "#shadow-root")) {
            return cur;
        }
        cur = n.parent;
    }
    return NULL_NODE;
}

pub fn matchHostSelector(doc: *const Document, node_id: NodeId, raw_sel: []const u8): u32? {
    const t = std.mem.trim(u8, raw_sel, " \t\r\n");
    if (t.len < 5 || !std.ascii.startsWithIgnoreCase(t, ":host")) return null;
    if (t.len == 5) {
        return @as(u32, 1) << @as(u5, 10);
    }
    if (t[5] == '(' && t[t.len - 1] == ')') {
        let depth: usize = 0;
        let i: usize = 5;
        while (i < t.len) : (i += 1) {
            if (t[i] == '(') {
                depth += 1;
            } else if (t[i] == ')') {
                depth -= 1;
                if (depth == 0) break;
            }
        }
        if (i != t.len - 1) return null;
        const inner = std.mem.trim(u8, t[6 .. t.len - 1], " \t\r\n");
        if (inner.len == 0) return null;
        const host_list = SelectorList.parse(inner);
        if (sp := Matcher.matchBestSpecificity(doc, node_id, &host_list)) {
            return (@as(u32, 1) << @as(u5, 10)) + sp;
        }
    }
    return null;
}

pub fn matchSlottedSelector(doc: *const Document, node_id: NodeId, scope_sr: NodeId, raw_sel: []const u8): u32? {
    const t = std.mem.trim(u8, raw_sel, " \t\r\n");
    if (t.len < 11 || !std.ascii.startsWithIgnoreCase(t, "::slotted(")) return null;
    let depth: usize = 0;
    let i: usize = 9;
    while (i < t.len) : (i += 1) {
        if (t[i] == '(') {
            depth += 1;
        } else if (t[i] == ')') {
            depth -= 1;
            if (depth == 0) break;
        }
    }
    if (i != t.len - 1) return null;
    const inner = std.mem.trim(u8, t[10 .. t.len - 1], " \t\r\n");
    if (inner.len == 0) return null;

    const total = doc.nodes.items.len;
    if (node_id == NULL_NODE || @as(usize, node_id) >= total) return null;
    const node = &doc.nodes.items[@as(usize, node_id)];
    if (!node.isElement()) return null;
    const flat_p = doc.resolveFlatTreeParent(node_id);
    if (flat_p == NULL_NODE || @as(usize, flat_p) >= total || flat_p == node.parent) return null;
    const flat_p_node = &doc.nodes.items[@as(usize, flat_p)];
    if (!flat_p_node.isElement() || !flat_p_node.hasTag("slot")) return null;
    if (getNodeShadowRoot(doc, flat_p) != scope_sr) return null;

    const sl_list = SelectorList.parse(inner);
    if (sp := Matcher.matchBestSpecificity(doc, node_id, &sl_list)) {
        return sp + 1;
    }
    return null;
}

pub fn hasCqUnit(s: []const u8): bool {
    if (s.len < 4) return false;
    let i: usize = 0;
    while (i + 2 < s.len) : (i += 1) {
        if ((s[i] == 'c' || s[i] == 'C') && (s[i + 1] == 'q' || s[i + 1] == 'Q')) {
            const n = s[i + 2];
            if (n == 'w' || n == 'W' || n == 'h' || n == 'H' ||
                n == 'i' || n == 'I' || n == 'b' || n == 'B' ||
                n == 'm' || n == 'M')
            {
                return true;
            }
        }
    }
    return false;
}

pub fn resolveContainerBoxDims(
    doc: *const Document,
    node_id: NodeId,
    out_styles: []const ComputedStyle,
    box_widths: []const f32,
    box_heights: []const f32,
    root_font_px: f32,
    out_cqw: *f32,
    out_cqh: *f32,
    out_cqi: *f32,
    out_cqb: *f32,
) {
    let cw: f32 = 0.0;
    let ch: f32 = 0.0;
    let cqi_v: f32 = 0.0;
    let cqb_v: f32 = 0.0;
    let found_inline = false;
    let found_block = false;
    let anc = doc.nodes.items[@as(usize, node_id)].parent;
    while (anc != NULL_NODE && @as(usize, anc) < out_styles.len) {
        const aidx = @as(usize, anc);
        const ast = &out_styles[aidx];
        if (ast.container_type != ContainerType.Normal) {
            const is_vert = (ast.writing_mode == WritingMode.VerticalRl ||
                ast.writing_mode == WritingMode.VerticalLr ||
                ast.writing_mode == WritingMode.SidewaysRl ||
                ast.writing_mode == WritingMode.SidewaysLr);
            const eff_sb_w: u8 = if (ast.scrollbar_width == 0 && ast.webkit_scrollbar_hidden && !ast.scrollbar_color_non_auto) 2 else ast.scrollbar_width;
            const sb_thickness: f32 = if (eff_sb_w == 2) 0.0 else if (eff_sb_w == 1) 8.0 else 15.0;
            if (!found_inline && (ast.container_type == ContainerType.InlineSize || ast.container_type == ContainerType.Size)) {
                let w_px: f32 = 0.0;
                if (aidx < box_widths.len && box_widths[aidx] > 0.0) {
                    w_px = box_widths[aidx];
                } else if (!ast.width.is_auto && !ast.width.is_none && !ast.width.isIntrinsic()) {
                    if (ast.width.is_calc || ast.width.length.unit != CssUnit.Percent) {
                        w_px = ast.width.resolvePx(0.0, ast.font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH());
                        if (ast.box_sizing == BoxSizing.BorderBox) {
                            const pl = ast.padding_left.resolvePx(0.0, ast.font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH());
                            const pr = ast.padding_right.resolvePx(0.0, ast.font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH());
                            w_px = @max(0.0, w_px - pl - pr - ast.border_left_width - ast.border_right_width);
                        }
                    }
                }
                if (sb_thickness > 0.0) {
                    const inline_sb_ov = if (is_vert) ast.overflow_x else ast.overflow_y;
                    const has_forced_inline_sb = (inline_sb_ov == OverflowMode.Scroll) || (inline_sb_ov == OverflowMode.Auto && ast.scrollbar_gutter_stable);
                    if (has_forced_inline_sb) {
                        w_px = @max(0.0, w_px - sb_thickness);
                    }
                }
                if (is_vert) {
                    ch = w_px;
                    cqi_v = w_px;
                } else {
                    cw = w_px;
                    cqi_v = w_px;
                }
                found_inline = true;
            }
            if (!found_block && ast.container_type == ContainerType.Size) {
                let h_px: f32 = 0.0;
                if (aidx < box_heights.len && box_heights[aidx] > 0.0) {
                    h_px = box_heights[aidx];
                } else if (!ast.height.is_auto && !ast.height.is_none && !ast.height.isIntrinsic()) {
                    if (ast.height.is_calc || ast.height.length.unit != CssUnit.Percent) {
                        h_px = ast.height.resolvePx(0.0, ast.font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH());
                        if (ast.box_sizing == BoxSizing.BorderBox) {
                            const pt = ast.padding_top.resolvePx(0.0, ast.font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH());
                            const pb = ast.padding_bottom.resolvePx(0.0, ast.font_size_px, root_font_px, cascadeViewportW(), cascadeViewportH());
                            h_px = @max(0.0, h_px - pt - pb - ast.border_top_width - ast.border_bottom_width);
                        }
                    }
                }
                if (sb_thickness > 0.0) {
                    const block_sb_ov = if (is_vert) ast.overflow_y else ast.overflow_x;
                    const has_forced_block_sb = (block_sb_ov == OverflowMode.Scroll) || (block_sb_ov == OverflowMode.Auto && ast.scrollbar_gutter_stable);
                    if (has_forced_block_sb) {
                        h_px = @max(0.0, h_px - sb_thickness);
                    }
                }
                if (is_vert) {
                    cw = h_px;
                    cqb_v = h_px;
                } else {
                    ch = h_px;
                    cqb_v = h_px;
                }
                found_block = true;
            }
            if (found_inline && found_block) break;
        }
        anc = doc.nodes.items[aidx].parent;
    }
    out_cqw.* = cw;
    out_cqh.* = ch;
    out_cqi.* = cqi_v;
    out_cqb.* = cqb_v;
}

pub fn isUnitlessCqFoldProp(prop_name: []const u8): bool {
    return std.ascii.eqlIgnoreCase(prop_name, "font-weight")
        || std.ascii.eqlIgnoreCase(prop_name, "opacity")
        || std.ascii.eqlIgnoreCase(prop_name, "z-index")
        || std.ascii.eqlIgnoreCase(prop_name, "order")
        || std.ascii.eqlIgnoreCase(prop_name, "flex-grow")
        || std.ascii.eqlIgnoreCase(prop_name, "flex-shrink")
        || std.ascii.eqlIgnoreCase(prop_name, "line-height")
        || std.ascii.eqlIgnoreCase(prop_name, "column-count")
        || std.ascii.eqlIgnoreCase(prop_name, "orphans")
        || std.ascii.eqlIgnoreCase(prop_name, "widows")
        || std.ascii.eqlIgnoreCase(prop_name, "math-depth")
        || std.ascii.eqlIgnoreCase(prop_name, "scale")
        || std.ascii.eqlIgnoreCase(prop_name, "tab-size")
        || std.ascii.eqlIgnoreCase(prop_name, "fill-opacity")
        || std.ascii.eqlIgnoreCase(prop_name, "stroke-opacity")
        || std.ascii.eqlIgnoreCase(prop_name, "stop-opacity")
        || std.ascii.eqlIgnoreCase(prop_name, "flood-opacity");
}

pub fn resolveContainerUnitsInValue(
    prop_name: []const u8,
    raw_val: []const u8,
    doc: *const Document,
    node_id: NodeId,
    out_styles: []const ComputedStyle,
    box_widths: []const f32,
    box_heights: []const f32,
    root_font_px: f32,
    out_buf: []u8,
): []const u8 {
    if (!hasCqUnit(raw_val)) return raw_val;
    let cw: f32 = 0.0;
    let ch: f32 = 0.0;
    let cqi_v: f32 = 0.0;
    let cqb_v: f32 = 0.0;
    resolveContainerBoxDims(doc, node_id, out_styles, box_widths, box_heights, root_font_px, &cw, &ch, &cqi_v, &cqb_v);
    const cqmin_v = @min(cqi_v, cqb_v);
    const cqmax_v = @max(cqi_v, cqb_v);

    let out_len: usize = 0;
    let i: usize = 0;
    let changed = false;
    while (i < raw_val.len) {
        const c = raw_val[i];
        const prev_ok = (i == 0) || !(std.ascii.isAlphanumeric(raw_val[i - 1]) || raw_val[i - 1] == '_');
        const is_num_start = prev_ok && ((c >= '0' && c <= '9') || (c == '.' && i + 1 < raw_val.len && raw_val[i + 1] >= '0' && raw_val[i + 1] <= '9'));
        if (is_num_start) {
            let ne = i;
            let seen_dot = false;
            while (ne < raw_val.len) : (ne += 1) {
                const nc = raw_val[ne];
                if (nc >= '0' && nc <= '9') continue;
                if (nc == '.' && !seen_dot) { seen_dot = true; continue; }
                break;
            }
            let ue = ne;
            while (ue < raw_val.len && std.ascii.isAlphabetic(raw_val[ue])) : (ue += 1) {}
            const unit_s = raw_val[ne..ue];
            let base_px: f32 = -1.0;
            if (std.ascii.eqlIgnoreCase(unit_s, "cqw")) {
                base_px = cw;
            } else if (std.ascii.eqlIgnoreCase(unit_s, "cqh")) {
                base_px = ch;
            } else if (std.ascii.eqlIgnoreCase(unit_s, "cqi")) {
                base_px = cqi_v;
            } else if (std.ascii.eqlIgnoreCase(unit_s, "cqb")) {
                base_px = cqb_v;
            } else if (std.ascii.eqlIgnoreCase(unit_s, "cqmin")) {
                base_px = cqmin_v;
            } else if (std.ascii.eqlIgnoreCase(unit_s, "cqmax")) {
                base_px = cqmax_v;
            }
            if (base_px >= 0.0) {
                if (num := std.fmt.parseFloat(f32, raw_val[i..ne]) catch null) {
                    const px = (num * base_px) / 100.0;
                    let tmp: [48]u8 = [0; 48];
                    const rounded = @round(px);
                    let fmt_s: []const u8 = "";
                    if (@abs(px - rounded) < 0.0005) {
                        fmt_s = std.fmt.bufPrint(&tmp, "{d}px", .{@as(i32, @intFromFloat(rounded))}) catch "";
                    } else {
                        fmt_s = std.fmt.bufPrint(&tmp, "{d:.4}px", .{px}) catch "";
                    }
                    if (fmt_s.len > 0 && out_len + fmt_s.len <= out_buf.len) {
                        @memcpy(out_buf[out_len .. out_len + fmt_s.len], fmt_s);
                        out_len += fmt_s.len;
                        changed = true;
                        i = ue;
                        continue;
                    }
                }
            }
        }
        if (out_len < out_buf.len) {
            out_buf[out_len] = c;
            out_len += 1;
        }
        i += 1;
    }
    if (!changed) return raw_val;
    const res = std.mem.trim(u8, out_buf[0..out_len], " \t\r\n");
    if (!isUnitlessCqFoldProp(prop_name) &&
        (std.ascii.startsWithIgnoreCase(res, "calc(") ||
        std.ascii.startsWithIgnoreCase(res, "min(") ||
        std.ascii.startsWithIgnoreCase(res, "max(") ||
        std.ascii.startsWithIgnoreCase(res, "clamp(")))
    {
        if (ev := LengthPercentageOrAuto.evalCalcPx(res, 0.0, root_font_px, root_font_px, cascadeViewportW(), cascadeViewportH()) ?? CssCalc.evalPx(res, @as(f64, root_font_px), @as(f64, cascadeViewportW()), @as(f64, cascadeViewportH()))) {
            let eval_tmp: [48]u8 = [0; 48];
            const rounded_ev = @round(ev);
            let ev_s: []const u8 = "";
            if (@abs(ev - rounded_ev) < 0.0005) {
                ev_s = std.fmt.bufPrint(&eval_tmp, "{d}px", .{@as(i64, @intFromFloat(rounded_ev))}) catch "";
            } else {
                ev_s = std.fmt.bufPrint(&eval_tmp, "{d:.4}px", .{ev}) catch "";
            }
            if (ev_s.len > 0 && ev_s.len <= out_buf.len) {
                @memcpy(out_buf[0..ev_s.len], ev_s);
                return out_buf[0..ev_s.len];
            }
        }
    }
    return out_buf[0..out_len];
}

pub fn canonicalRevertPropName(raw_name: []const u8, is_rtl: bool): []const u8 {
    const s = std.mem.trim(u8, raw_name, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(s, "margin-block-start")) return "margin-top";
    if (std.ascii.eqlIgnoreCase(s, "margin-block-end")) return "margin-bottom";
    if (std.ascii.eqlIgnoreCase(s, "margin-inline-start")) return if (is_rtl) "margin-right" else "margin-left";
    if (std.ascii.eqlIgnoreCase(s, "margin-inline-end")) return if (is_rtl) "margin-left" else "margin-right";
    if (std.ascii.eqlIgnoreCase(s, "padding-block-start")) return "padding-top";
    if (std.ascii.eqlIgnoreCase(s, "padding-block-end")) return "padding-bottom";
    if (std.ascii.eqlIgnoreCase(s, "padding-inline-start")) return if (is_rtl) "padding-right" else "padding-left";
    if (std.ascii.eqlIgnoreCase(s, "padding-inline-end")) return if (is_rtl) "padding-left" else "padding-right";
    return s;
}

pub fn propsOverlapForRevert(a_raw: []const u8, b_raw: []const u8): bool {
    return propsOverlapForRevertDir(a_raw, b_raw, false);
}

pub fn propsOverlapForRevertDir(a_raw: []const u8, b_raw: []const u8, is_rtl: bool): bool {
    const a = canonicalRevertPropName(a_raw, is_rtl);
    const b = canonicalRevertPropName(b_raw, is_rtl);
    if (std.ascii.eqlIgnoreCase(a, b)) return true;
    if (std.ascii.eqlIgnoreCase(a, "background") && std.ascii.startsWithIgnoreCase(b, "background-")) return true;
    if (std.ascii.eqlIgnoreCase(b, "background") && std.ascii.startsWithIgnoreCase(a, "background-")) return true;
    if (std.ascii.eqlIgnoreCase(a, "margin") && std.ascii.startsWithIgnoreCase(b, "margin-")) return true;
    if (std.ascii.eqlIgnoreCase(b, "margin") && std.ascii.startsWithIgnoreCase(a, "margin-")) return true;
    if (std.ascii.eqlIgnoreCase(a, "padding") && std.ascii.startsWithIgnoreCase(b, "padding-")) return true;
    if (std.ascii.eqlIgnoreCase(b, "padding") && std.ascii.startsWithIgnoreCase(a, "padding-")) return true;
    if (std.ascii.eqlIgnoreCase(a, "border") && std.ascii.startsWithIgnoreCase(b, "border-")) return true;
    if (std.ascii.eqlIgnoreCase(b, "border") && std.ascii.startsWithIgnoreCase(a, "border-")) return true;
    return false;
}

pub fn isRevertOrAllDecl(prop: *const CssProperty): bool {
    const dname = std.mem.trim(u8, prop.name, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(dname, "all")) return true;
    const dval = std.mem.trim(u8, prop.value, " \t\r\n");
    if (isCssRevertKeyword(dval)) return true;
    if (ComputedStyle.hasVarCallIgnoreCase(dval)) {
        if (std.mem.startsWith(u8, dname, "--")) return true;
        if (dval.len >= 6) {
            let ri: usize = 0;
            while (ri + 6 <= dval.len) : (ri += 1) {
                if (std.ascii.eqlIgnoreCase(dval[ri .. ri + 6], "revert")) return true;
            }
        }
    }
    return false;
}

pub fn isVisitedAllowedProp(name: []const u8): bool {
    const n = std.mem.trim(u8, name, " \t\r\n");
    return std.ascii.eqlIgnoreCase(n, "color") ||
        std.ascii.eqlIgnoreCase(n, "background-color") ||
        std.ascii.eqlIgnoreCase(n, "border-color") ||
        std.ascii.eqlIgnoreCase(n, "border-top-color") ||
        std.ascii.eqlIgnoreCase(n, "border-right-color") ||
        std.ascii.eqlIgnoreCase(n, "border-bottom-color") ||
        std.ascii.eqlIgnoreCase(n, "border-left-color") ||
        std.ascii.eqlIgnoreCase(n, "outline-color") ||
        std.ascii.eqlIgnoreCase(n, "column-rule-color") ||
        std.ascii.eqlIgnoreCase(n, "text-decoration-color") ||
        std.ascii.eqlIgnoreCase(n, "text-emphasis-color") ||
        std.ascii.eqlIgnoreCase(n, "caret-color") ||
        std.ascii.eqlIgnoreCase(n, "fill") ||
        std.ascii.eqlIgnoreCase(n, "stroke");
}

pub fn appendDeclForRevert(
    decls: []MatchedDeclEntry,
    decl_count: *usize,
    prop: *const CssProperty,
    weight: u64,
    layer_order: u16,
    rule_id: u32,
    scope_shadow_root: NodeId,
    is_inline: bool,
    important: bool,
    is_visited_only: bool,
) {
    const dname = std.mem.trim(u8, prop.name, " \t\r\n");
    const dval = std.mem.trim(u8, prop.value, " \t\r\n");
    if ((std.ascii.eqlIgnoreCase(dname, "margin") || std.ascii.eqlIgnoreCase(dname, "padding")) &&
        !isCssWideKeyword(dval) && !ComputedStyle.hasVarCallIgnoreCase(dval) && decl_count.* + 4 <= decls.len)
    {
        let tokens: [4][]const u8 = [""; 4];
        let tcnt: usize = 0;
        let ti: usize = 0;
        let too_many = false;
        let depth: i32 = 0;
        while (ti < dval.len) {
            while (ti < dval.len && (dval[ti] == ' ' || dval[ti] == '\t' || dval[ti] == '\r' || dval[ti] == '\n')) : (ti += 1) {}
            if (ti >= dval.len) break;
            const tstart = ti;
            while (ti < dval.len) : (ti += 1) {
                const ch = dval[ti];
                if (ch == '(') {
                    depth += 1;
                } else if (ch == ')') {
                    if (depth > 0) depth -= 1;
                } else if (depth == 0 && (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n')) {
                    break;
                }
            }
            if (tcnt < 4) {
                tokens[tcnt] = dval[tstart..ti];
                tcnt += 1;
            } else {
                too_many = true;
                break;
            }
        }
        if (!too_many && depth == 0 && tcnt >= 1 && tcnt <= 4) {
            const top_v = tokens[0];
            const right_v = if (tcnt >= 2) tokens[1] else tokens[0];
            const bot_v = if (tcnt >= 3) tokens[2] else tokens[0];
            const left_v = if (tcnt == 4) tokens[3] else right_v;
            const is_m = std.ascii.eqlIgnoreCase(dname, "margin");
            const names: [4][]const u8 = if (is_m) ["margin-top", "margin-right", "margin-bottom", "margin-left"] else ["padding-top", "padding-right", "padding-bottom", "padding-left"];
            const vals: [4][]const u8 = [top_v, right_v, bot_v, left_v];
            let qi: usize = 0;
            while (qi < 4) : (qi += 1) {
                decls[decl_count.*] = MatchedDeclEntry {
                    prop: CssProperty { name: names[qi], value: vals[qi], important: prop.important },
                    weight: weight,
                    layer_order: layer_order,
                    rule_id: rule_id,
                    scope_shadow_root: scope_shadow_root,
                    is_inline: is_inline,
                    important: important,
                    is_visited_only: is_visited_only,
                };
                decl_count.* += 1;
            }
            return;
        }
    }
    if (decl_count.* < decls.len) {
        decls[decl_count.*] = MatchedDeclEntry {
            prop: prop.*,
            weight: weight,
            layer_order: layer_order,
            rule_id: rule_id,
            scope_shadow_root: scope_shadow_root,
            is_inline: is_inline,
            important: important,
            is_visited_only: is_visited_only,
        };
        decl_count.* += 1;
    }
}

pub fn hasSiblingFnIgnoreCase(s: []const u8): bool {
    if (s.len < 15) return false;
    let i: usize = 0;
    while (i + 13 <= s.len) : (i += 1) {
        if (std.ascii.startsWithIgnoreCase(s[i..], "sibling-index") ||
            std.ascii.startsWithIgnoreCase(s[i..], "sibling-count"))
        {
            let j = i + 13;
            while (j < s.len && (s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || s[j] == '\n')) : (j += 1) {}
            if (j < s.len && s[j] == '(') return true;
        }
    }
    return false;
}

pub fn computeSiblingIndexAndCount(doc: *const Document, node_id: NodeId): [2]i32 {
    if (node_id == NULL_NODE || @as(usize, node_id) >= doc.nodes.items.len) {
        const def_r: [2]i32 = [1, 1];
        return def_r;
    }
    const parent = doc.nodes.items[@as(usize, node_id)].parent;
    if (parent == NULL_NODE || @as(usize, parent) >= doc.nodes.items.len) {
        const def_r: [2]i32 = [1, 1];
        return def_r;
    }
    let idx: i32 = 1;
    let cnt: i32 = 0;
    let cur = doc.nodes.items[@as(usize, parent)].first_child;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len) {
        const cn = &doc.nodes.items[@as(usize, cur)];
        if (cn.node_type == NodeType.Element) {
            cnt += 1;
            if (cur == node_id) idx = cnt;
        }
        cur = cn.next_sibling;
    }
    if (cnt == 0) cnt = 1;
    const res: [2]i32 = [idx, cnt];
    return res;
}

pub fn resolveSiblingFnsInValue(raw_val: []const u8, doc: *const Document, node_id: NodeId, out_buf: []u8): []const u8 {
    if (!hasSiblingFnIgnoreCase(raw_val)) return raw_val;
    const sib = computeSiblingIndexAndCount(doc, node_id);
    const si = sib[0];
    const sc = sib[1];
    let out_len: usize = 0;
    let i: usize = 0;
    let changed = false;
    while (i < raw_val.len) {
        let is_idx = false;
        let is_cnt = false;
        if (i + 13 <= raw_val.len) {
            if (std.ascii.startsWithIgnoreCase(raw_val[i..], "sibling-index")) is_idx = true
            else if (std.ascii.startsWithIgnoreCase(raw_val[i..], "sibling-count")) is_cnt = true;
        }
        if (is_idx || is_cnt) {
            let j = i + 13;
            while (j < raw_val.len && (raw_val[j] == ' ' || raw_val[j] == '\t' || raw_val[j] == '\r' || raw_val[j] == '\n')) : (j += 1) {}
            if (j < raw_val.len && raw_val[j] == '(') {
                j += 1;
                while (j < raw_val.len && (raw_val[j] == ' ' || raw_val[j] == '\t' || raw_val[j] == '\r' || raw_val[j] == '\n')) : (j += 1) {}
                if (j < raw_val.len && raw_val[j] == ')') {
                    let num_buf: [24]u8 = [0; 24];
                    const num_s = std.fmt.bufPrint(&num_buf, "{d}", .{if (is_idx) si else sc}) catch "1";
                    if (out_len + num_s.len <= out_buf.len) {
                        @memcpy(out_buf[out_len .. out_len + num_s.len], num_s);
                        out_len += num_s.len;
                    }
                    i = j + 1;
                    changed = true;
                    continue;
                }
            }
        }
        if (out_len < out_buf.len) {
            out_buf[out_len] = raw_val[i];
            out_len += 1;
        }
        i += 1;
    }
    if (!changed) return raw_val;
    return out_buf[0..out_len];
}

pub fn hasAttrFnIgnoreCase(s: []const u8): bool {
    if (s.len < 6) return false;
    let i: usize = 0;
    while (i + 5 <= s.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(s[i .. i + 5], "attr(")) {
            if (i == 0) return true;
            const prev = s[i - 1];
            const is_ident_prev = (prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') || (prev >= '0' && prev <= '9') || prev == '_' || prev == '-';
            if (!is_ident_prev) return true;
        }
    }
    return false;
}

pub fn applyPropertyWithCq(
    style: *ComputedStyle,
    prop: *const CssProperty,
    weight: u64,
    doc: *const Document,
    node_id: NodeId,
    out_styles: []const ComputedStyle,
    box_widths: []const f32,
    box_heights: []const f32,
    root_font_px: f32,
) {
    let attr_buf: [512]u8 = undefined;
    const trimmed_name = std.mem.trim(u8, prop.name, " \t\r\n");
    let val_after_attr = if (!std.ascii.eqlIgnoreCase(trimmed_name, "content") && hasAttrFnIgnoreCase(prop.value) && @as(usize, node_id) < doc.nodes.items.len)
        expandCssAttrInValue(prop.value, &doc.nodes.items[@as(usize, node_id)], attr_buf[0..])
    else
        prop.value;
    if (val_after_attr.len > 0 && !std.mem.eql(u8, val_after_attr, prop.value)) {
        if (ComputedStyle.isCustomPropName(trimmed_name)) {
            val_after_attr = internResolvedCustomProp(val_after_attr);
        }
    }
    let sib_buf: [256]u8 = [0; 256];
    let val_after_sib = if (hasSiblingFnIgnoreCase(val_after_attr))
        resolveSiblingFnsInValue(val_after_attr, doc, node_id, sib_buf[0..])
    else
        val_after_attr;
    if (!hasCqUnit(val_after_sib)) {
        if (std.mem.eql(u8, val_after_sib, prop.value)) {
            style.applyProperty(prop, weight, root_font_px);
        } else {
            // Intern stack-buffered value so calc_expr / custom props never hold a dangling slice
            val_after_sib = internResolvedCustomProp(val_after_sib);
            let p_sib = prop.*;
            p_sib.value = val_after_sib;
            style.applyProperty(&p_sib, weight, root_font_px);
        }
        return;
    }
    let cq_buf: [256]u8 = [0; 256];
    let resolved_val = resolveContainerUnitsInValue(
        prop.name,
        val_after_sib,
        doc,
        node_id,
        out_styles,
        box_widths,
        box_heights,
        root_font_px,
        cq_buf[0..],
    );
    if (!std.mem.eql(u8, resolved_val, prop.value)) {
        resolved_val = internResolvedCustomProp(resolved_val);
    }
    let p_copy = prop.*;
    p_copy.value = resolved_val;
    style.applyProperty(&p_copy, weight, root_font_px);
}

/// Expands 1..4 space-separated box values (`margin: 10px 20px`) into `BoxQuad`.

pub fn findBeforeMarkerPseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::before::marker")) return p;
    if (p := std.mem.indexOf(u8, raw_sel, ":before::marker")) return p;
    return null;
}

pub fn findAfterMarkerPseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::after::marker")) return p;
    if (p := std.mem.indexOf(u8, raw_sel, ":after::marker")) return p;
    return null;
}

pub fn findBeforePseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::before")) return p;
    let i: usize = 0;
    while (i < raw_sel.len) : (i += 1) {
        if (raw_sel[i] == ':') {
            if (i + 8 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 8], "::before")) return i;
            if (i + 7 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 7], ":before")) {
                if (i + 7 == raw_sel.len || raw_sel[i + 7] == ' ' || raw_sel[i + 7] == '\t') return i;
            }
        }
    }
    return null;
}

pub fn findAfterPseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::after")) return p;
    let i: usize = 0;
    while (i < raw_sel.len) : (i += 1) {
        if (raw_sel[i] == ':') {
            if (i + 7 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 7], "::after")) return i;
            if (i + 6 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 6], ":after")) {
                if (i + 6 == raw_sel.len || raw_sel[i + 6] == ' ' || raw_sel[i + 6] == '\t') return i;
            }
        }
    }
    return null;
}

pub fn findWebkitScrollbarPseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::-webkit-scrollbar")) {
        if (p + 19 == raw_sel.len) return p;
    }
    return null;
}

pub fn findMarkerPseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::marker")) return p;
    let i: usize = 0;
    while (i < raw_sel.len) : (i += 1) {
        if (raw_sel[i] == ':') {
            if (i + 8 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 8], "::marker")) return i;
        }
    }
    return null;
}

pub fn findFirstLetterPseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::first-letter")) return p;
    if (p := std.mem.indexOf(u8, raw_sel, ":first-letter")) return p;
    let i: usize = 0;
    while (i < raw_sel.len) : (i += 1) {
        if (raw_sel[i] == ':') {
            if (i + 14 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 14], "::first-letter")) return i;
            if (i + 13 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 13], ":first-letter")) return i;
        }
    }
    return null;
}

pub fn findFirstLinePseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::first-line")) return p;
    if (p := std.mem.indexOf(u8, raw_sel, ":first-line")) return p;
    let i: usize = 0;
    while (i < raw_sel.len) : (i += 1) {
        if (raw_sel[i] == ':') {
            if (i + 12 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 12], "::first-line")) return i;
            if (i + 11 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 11], ":first-line")) return i;
        }
    }
    return null;
}

pub fn applyFirstLetterDecl(st: *ComputedStyle, decl: *const CssProperty) {
    if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
        if (c := CssColor.parse(decl.value)) {
            st.has_first_letter_color = true;
            st.first_letter_color = c;
        }
    }
}

pub fn applyFirstLineDecl(st: *ComputedStyle, decl: *const CssProperty) {
    if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
        if (c := CssColor.parse(decl.value)) {
            st.has_first_line_color = true;
            st.first_line_color = c;
        }
    }
}

pub fn findPlaceholderPseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::placeholder")) return p;
    if (p := std.mem.indexOf(u8, raw_sel, "::-webkit-input-placeholder")) return p;
    if (p := std.mem.indexOf(u8, raw_sel, "::-moz-placeholder")) return p;
    if (p := std.mem.indexOf(u8, raw_sel, ":-ms-input-placeholder")) return p;
    // Case-insensitive fallback scan
    let i: usize = 0;
    while (i < raw_sel.len) : (i += 1) {
        if (raw_sel[i] == ':') {
            if (i + 13 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 13], "::placeholder")) return i;
            if (i + 27 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 27], "::-webkit-input-placeholder")) return i;
            if (i + 18 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 18], "::-moz-placeholder")) return i;
            if (i + 22 <= raw_sel.len && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 22], ":-ms-input-placeholder")) return i;
        }
    }
    return null;
}

pub fn findBackdropPseudo(raw_sel: []const u8): usize? {
    if (p := std.mem.indexOf(u8, raw_sel, "::backdrop")) return p;
    let i: usize = 0;
    while (i + 10 <= raw_sel.len) : (i += 1) {
        if (raw_sel[i] == ':' && std.ascii.eqlIgnoreCase(raw_sel[i .. i + 10], "::backdrop")) return i;
    }
    return null;
}

pub fn setBackdropBackgroundColor(st: *ComputedStyle, c: CssColor) {
    st.backdrop_background_color = c;
    st.has_backdrop_rule = true;
}

pub fn setBackdropVisibility(st: *ComputedStyle, v: Visibility) {
    st.backdrop_visibility = v;
    st.has_backdrop_rule = true;
}

pub fn expandCssAttrInValue(raw: []const u8, node: *const NodeData, out_buf: []u8): []const u8 {
    let cur = raw;
    let scratch: [256]u8 = [0; 256];
    let pass: usize = 0;
    let any_changed = false;
    while (pass < 8) : (pass += 1) {
        let out_len: usize = 0;
        let i: usize = 0;
        let changed = false;
        while (i < cur.len) {
            let is_attr_start = false;
            if (i + 5 <= cur.len && std.ascii.eqlIgnoreCase(cur[i .. i + 5], "attr(")) {
                if (i == 0) {
                    is_attr_start = true;
                } else {
                    const prev = cur[i - 1];
                    const is_ident_prev = (prev >= 'a' && prev <= 'z') || (prev >= 'A' && prev <= 'Z') || (prev >= '0' && prev <= '9') || prev == '_' || prev == '-';
                    if (!is_ident_prev) is_attr_start = true;
                }
            }
            if (is_attr_start) {
                let depth: usize = 0;
                let in_quote: u8 = 0;
                let j: usize = i + 4;
                let close_pos: usize? = null;
                while (j < cur.len) : (j += 1) {
                    const ch = cur[j];
                    if (in_quote != 0) {
                        if (ch == '\\' && j + 1 < cur.len) {
                            j += 1;
                            continue;
                        }
                        if (ch == in_quote) in_quote = 0;
                        continue;
                    }
                    if (ch == '"' || ch == '\'') {
                        in_quote = ch;
                        continue;
                    }
                    if (ch == '(') {
                        depth += 1;
                    } else if (ch == ')') {
                        if (depth > 0) depth -= 1;
                        if (depth == 0) {
                            close_pos = j;
                            break;
                        }
                    }
                }
                if (cp := close_pos) {
                    const expr = cur[i .. cp + 1];
                    const parsed = parseAttrExpr(expr);
                    if (parsed.is_valid) {
                        const attr_val = node.getAttribute(parsed.attr_name);
                        const repl = evaluateCssAttr(expr, attr_val);
                        const t_trim = std.mem.trim(u8, parsed.type_name, " \t\r\n");
                        const is_unit_kw = t_trim.len > 0 && !std.ascii.startsWithIgnoreCase(t_trim, "type(") &&
                            !std.ascii.eqlIgnoreCase(t_trim, "raw-string") &&
                            !std.ascii.eqlIgnoreCase(t_trim, "string") &&
                            !std.ascii.eqlIgnoreCase(t_trim, "number") &&
                            !std.ascii.eqlIgnoreCase(t_trim, "integer") &&
                            !std.ascii.eqlIgnoreCase(t_trim, "color") &&
                            !std.ascii.eqlIgnoreCase(t_trim, "url");
                        const copy_len = @min(repl.len, out_buf.len - out_len);
                        if (copy_len > 0) {
                            const lower_units = attr_val != null && t_trim.len > 0;
                            let ci: usize = 0;
                            while (ci < copy_len) : (ci += 1) {
                                const b = repl[ci];
                                out_buf[out_len + ci] = if (lower_units && b >= 'A' && b <= 'Z') (b + 32) else b;
                            }
                            out_len += copy_len;
                            if (is_unit_kw && attr_val != null && repl.len > 0) {
                                const trimmed_r = std.mem.trim(u8, repl, " \t\r\n");
                                let all_num = trimmed_r.len > 0;
                                for (nb of trimmed_r) {
                                    if (!((nb >= '0' && nb <= '9') || nb == '.' || nb == '+' || nb == '-')) {
                                        all_num = false;
                                        break;
                                    }
                                }
                                if (all_num) {
                                    const ulen = @min(t_trim.len, out_buf.len - out_len);
                                    let ui: usize = 0;
                                    while (ui < ulen) : (ui += 1) {
                                        const ub = t_trim[ui];
                                        out_buf[out_len + ui] = if (ub >= 'A' && ub <= 'Z') (ub + 32) else ub;
                                    }
                                    out_len += ulen;
                                }
                            }
                        }
                        changed = true;
                        i = cp + 1;
                        continue;
                    }
                }
            }
            if (out_len < out_buf.len) {
                out_buf[out_len] = cur[i];
                out_len += 1;
            }
            i += 1;
        }
        if (!changed) break;
        any_changed = true;
        const s_len = @min(out_len, scratch.len);
        if (s_len > 0) @memcpy(scratch[0..s_len], out_buf[0..s_len]);
        cur = scratch[0..s_len];
    }
    if (!any_changed) return raw;
    const final_len = @min(cur.len, out_buf.len);
    if (final_len > 0) @memcpy(out_buf[0..final_len], cur[0..final_len]);
    return out_buf[0..final_len];
}

/// Forwarder to ComputedStyle.applyProperty

pub fn findQuirksBodyElement(doc: *const Document): NodeId {
    if (!doc.in_quirks_mode || doc.root_element == NULL_NODE) return NULL_NODE;
    const total = doc.nodes.items.len;
    if (@as(usize, doc.root_element) >= total) return NULL_NODE;
    const root_node = &doc.nodes.items[@as(usize, doc.root_element)];
    if (!root_node.hasTag("html")) return NULL_NODE;
    let ch = root_node.first_child;
    let guard: usize = 0;
    while (ch != NULL_NODE && @as(usize, ch) < total && guard < 4096) : (guard += 1) {
        const ch_node = &doc.nodes.items[@as(usize, ch)];
        if (ch_node.node_type == NodeType.Element && (ch_node.hasTag("body") || ch_node.hasTag("frameset"))) {
            return ch;
        }
        ch = ch_node.next_sibling;
    }
    return NULL_NODE;
}


pub fn setMarkerContentNone(st: *ComputedStyle, v: bool) {
    st.has_marker_content_none = v;
    if (v) {
        st.has_marker_content = false;
        st.marker_content_expr_len = 0;
    }
}

pub fn applyMarkerContentDecl(st: *ComputedStyle, raw_val: []const u8) {
    const mv = std.mem.trim(u8, raw_val, " \t\r\n");
    if (std.ascii.eqlIgnoreCase(mv, "none")) {
        st.has_marker_content_none = true;
        st.has_marker_content = false;
        st.marker_content_expr_len = 0;
    } else if (std.ascii.eqlIgnoreCase(mv, "normal")) {
        st.has_marker_content_none = false;
        st.has_marker_content = false;
        st.marker_content_expr_len = 0;
    } else if (mv.len > 0) {
        st.has_marker_content_none = false;
        st.has_marker_content = true;
        const take = @min(mv.len, 128);
        std.mem.copyForwards(u8, st.marker_content_expr_buf[0..take], mv[0..take]);
        st.marker_content_expr_len = take;
    }
}

pub fn applyMarkerDecl(st: *ComputedStyle, decl: *const CssProperty, root_font_px: f32) {
    if (std.ascii.eqlIgnoreCase(decl.name, "content")) {
        applyMarkerContentDecl(st, decl.value);
        return;
    }
    if (std.ascii.eqlIgnoreCase(decl.name, "counter-reset")) {
        st.marker_counter_reset_count = parseCounterOps(decl.value, 0, true, &st.marker_counter_resets);
        return;
    }
    if (std.ascii.eqlIgnoreCase(decl.name, "counter-increment")) {
        st.marker_counter_inc_count = parseCounterOps(decl.value, 1, false, &st.marker_counter_incs);
        return;
    }
    if (std.ascii.eqlIgnoreCase(decl.name, "counter-set")) {
        st.marker_counter_set_count = parseCounterOps(decl.value, 0, false, &st.marker_counter_sets);
        return;
    }
    if (std.ascii.eqlIgnoreCase(decl.name, "quotes")) {
        const trimmed_q = std.mem.trim(u8, decl.value, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_q, "inherit") || std.ascii.eqlIgnoreCase(trimmed_q, "unset")) {
            st.marker_has_quotes = false;
            st.marker_quote_open_len = 0;
            st.marker_quote_close_len = 0;
            return;
        }
        if (parseQuotesPair(trimmed_q, &st.marker_quote_open_buf, &st.marker_quote_open_len, &st.marker_quote_close_buf, &st.marker_quote_close_len)) {
            st.marker_has_quotes = true;
        } else {
            st.marker_has_quotes = false;
            st.marker_quote_open_len = 0;
            st.marker_quote_close_len = 0;
        }
        return;
    }
    if (std.ascii.eqlIgnoreCase(decl.name, "color")) {
        const trimmed_c = std.mem.trim(u8, decl.value, " \t\r\n");
        if (std.ascii.eqlIgnoreCase(trimmed_c, "inherit") || std.ascii.eqlIgnoreCase(trimmed_c, "unset")) {
            st.has_marker_color = false;
            st.marker_color = CssColor.rgba(0, 0, 0, 0);
            return;
        }
        if (c := CssColor.parse(trimmed_c)) {
            st.has_marker_color = true;
            st.marker_color = c;
        }
        return;
    }
    if (std.ascii.eqlIgnoreCase(decl.name, "font-size")) {
        const trimmed_fs = std.mem.trim(u8, decl.value, " \t\r\n");
        const base_fs = if (st.font_size_px > 0.0) st.font_size_px else 16.0;
        if (std.ascii.eqlIgnoreCase(trimmed_fs, "initial")) {
            st.has_marker_font_size = true;
            st.marker_font_size_px = 16.0;
            return;
        }
        if (std.ascii.eqlIgnoreCase(trimmed_fs, "inherit") || std.ascii.eqlIgnoreCase(trimmed_fs, "unset")) {
            st.has_marker_font_size = false;
            st.marker_font_size_px = 0.0;
            return;
        }
        if (kw_px := parseFontSizeKeywordPx(trimmed_fs, base_fs)) {
            st.has_marker_font_size = true;
            st.marker_font_size_px = kw_px;
            return;
        }
        if (l := CssLength.parse(trimmed_fs)) {
            if (l.value < 0.0) return;
            if (l.unit == CssUnit.Unitless && l.value != 0.0) return;
            let fs: f32 = base_fs;
            if (l.unit == CssUnit.Percent) {
                const ratio: f32 = @floatCast(l.value / 100.0);
                fs = base_fs * ratio;
            } else if (l.unit == CssUnit.Em) {
                const mult: f32 = @floatCast(l.value);
                fs = base_fs * mult;
            } else if (l.unit == CssUnit.Rem) {
                const mult: f32 = @floatCast(l.value);
                fs = root_font_px * mult;
            } else {
                fs = @floatCast(l.toPx(0.0, base_fs, root_font_px));
            }
            if (std.math.isFinite(fs) && fs >= 0.0) {
                st.has_marker_font_size = true;
                st.marker_font_size_px = fs;
            }
        }
    }
}

pub fn normalizePseudoBase(base_raw: []const u8, buf: []u8): []const u8 {
    if (base_raw.len == 0) return "*";
    const last_c = base_raw[base_raw.len - 1];
    if ((last_c == '>' || last_c == '+' || last_c == '~') && base_raw.len + 2 <= buf.len) {
        std.mem.copyForwards(u8, buf[0..base_raw.len], base_raw);
        buf[base_raw.len] = ' ';
        buf[base_raw.len + 1] = '*';
        return buf[0 .. base_raw.len + 2];
    }
    return base_raw;
}


