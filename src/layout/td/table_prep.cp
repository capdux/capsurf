// src/layout/td/table_prep.cp
// Table visibility:collapse, column widths, collapsed borders, quirks img-run min-width, and fixed-table clamping.

import { ManagedVec } from "cap:col";
import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { Document, NodeId, NodeType, NULL_NODE } from "../../dom/dom.cp";
import { BoxNode, NULL_BOX_ID } from "../box_builder.cp";
import {
    NULL_TAFFY_NODE,
    TaffyDriverCtx,
    td_eqlIgnoreCaseAscii,
    td_getComputedValues,
    td_measureLeafText,
    td_setStylePreservingTracks,
} from "./ctx_measure.cp";

struct TdTableCellSlot {
    box_id: u32 = NULL_BOX_ID,
    tid: taffy.NodeId = NULL_TAFFY_NODE,
    row: usize = 0,
    col: usize = 0,
    rowspan: usize = 1,
    colspan: usize = 1,
    raw_bt: f32 = 0.0,
    raw_br: f32 = 0.0,
    raw_bb: f32 = 0.0,
    raw_bl: f32 = 0.0,
}

struct TdBorderQuad {
    bt: f32 = 0.0,
    br: f32 = 0.0,
    bb: f32 = 0.0,
    bl: f32 = 0.0,
}

fn td_effectiveBorderPx(width_px: f32, style: stylo.BorderStyleKind): f32 {
    if (style == .None || style == .Hidden) return 0.0;
    if (!std.math.isFinite(width_px) || width_px <= 0.0) return 0.0;
    return width_px;
}

fn td_readElementBorders(ctx: *const TaffyDriverCtx, dom_node: u32): TdBorderQuad {
    let q = TdBorderQuad{};
    if (dom_node == NULL_NODE) return q;
    if (cv := td_getComputedValues(ctx.styles, dom_node)) {
        q.bt = td_effectiveBorderPx(cv.mpb.border_top_width_px, cv.mpb.border_top_style);
        q.br = td_effectiveBorderPx(cv.mpb.border_right_width_px, cv.mpb.border_right_style);
        q.bb = td_effectiveBorderPx(cv.mpb.border_bottom_width_px, cv.mpb.border_bottom_style);
        q.bl = td_effectiveBorderPx(cv.mpb.border_left_width_px, cv.mpb.border_left_style);
    }
    return q;
}

fn td_isVisibilityCollapse(ctx: *const TaffyDriverCtx, node: *const BoxNode): bool {
    if (node.dom_node == NULL_NODE) return false;
    if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
        return cv.inherited_box.visibility == .Collapse;
    }
    return false;
}

fn td_collectTableVisualRows(
    ctx: *const TaffyDriverCtx,
    child_box_ids: []const u32,
    out_rows: *ManagedVec<u32>,
)! {
    const total = ctx.box_tree.nodes.items.len;
    let pass: u8 = 0;
    while (pass < 3) : (pass += 1) {
        let ci: usize = 0;
        while (ci < child_box_ids.len) : (ci += 1) {
            const cbid = child_box_ids[ci];
            if (cbid == NULL_BOX_ID || @as(usize, cbid) >= total) continue;
            const cnode = &ctx.box_tree.nodes.items[@as(usize, cbid)];
            if (cnode.style.display == .None || cnode.style.position.isOutOfFlow()) continue;
            if (cnode.style.display == .TableCaption) continue;
            if (td_isVisibilityCollapse(ctx, cnode)) continue;
            const is_head = cnode.style.display == .TableHeaderGroup;
            const is_foot = cnode.style.display == .TableFooterGroup;
            const is_body = cnode.style.display == .TableRowGroup;
            if (pass == 0 && !is_head) continue;
            if (pass == 1 && (is_head || is_foot)) continue;
            if (pass == 2 && !is_foot) continue;

            if (is_head || is_body || is_foot) {
                let rbid = cnode.first_child;
                while (rbid != NULL_BOX_ID && @as(usize, rbid) < total) {
                    const rnode = &ctx.box_tree.nodes.items[@as(usize, rbid)];
                    if (rnode.style.display != .None && !rnode.style.position.isOutOfFlow() && !td_isVisibilityCollapse(ctx, rnode)) {
                        out_rows.push(rbid)?;
                    }
                    rbid = rnode.next_sibling;
                }
            } else {
                out_rows.push(cbid)?;
            }
        }
    }
}

/// CSS 2.1 §17.5.5: Applies `visibility: collapse` to table row-groups, rows, and columns.
pub fn td_applyTableVisibilityCollapse(
    ctx: *TaffyDriverCtx,
    table_node: *const BoxNode,
    child_box_ids: []const u32,
)! {
    const total = ctx.box_tree.nodes.items.len;
    let ci: usize = 0;
    while (ci < child_box_ids.len) : (ci += 1) {
        const cbid = child_box_ids[ci];
        if (cbid == NULL_BOX_ID || @as(usize, cbid) >= total) continue;
        const cnode = &ctx.box_tree.nodes.items[@as(usize, cbid)];
        if (cnode.style.display == .None || cnode.style.position.isOutOfFlow()) continue;
        const is_group = (cnode.style.display == .TableHeaderGroup || cnode.style.display == .TableRowGroup || cnode.style.display == .TableFooterGroup);
        if (is_group || cnode.style.display == .TableRow) {
            if (td_isVisibilityCollapse(ctx, cnode)) {
                const c_tid = if (@as(usize, cbid) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, cbid)] else NULL_TAFFY_NODE;
                if (c_tid != NULL_TAFFY_NODE) {
                    if (cs := ctx.taffy_tree.style(c_tid) catch null) {
                        let ns = cs;
                        ns.display = .None;
                        td_setStylePreservingTracks(ctx, c_tid, ns)?;
                    }
                }
                continue;
            }
            if (is_group) {
                let rbid = cnode.first_child;
                while (rbid != NULL_BOX_ID && @as(usize, rbid) < total) {
                    const rnode = &ctx.box_tree.nodes.items[@as(usize, rbid)];
                    if (rnode.style.display == .TableRow && td_isVisibilityCollapse(ctx, rnode)) {
                        const r_tid = if (@as(usize, rbid) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, rbid)] else NULL_TAFFY_NODE;
                        if (r_tid != NULL_TAFFY_NODE) {
                            if (rs := ctx.taffy_tree.style(r_tid) catch null) {
                                let ns = rs;
                                ns.display = .None;
                                td_setStylePreservingTracks(ctx, r_tid, ns)?;
                            }
                        }
                    }
                    rbid = rnode.next_sibling;
                }
            }
        }
    }

    // Check `<col>` / `<colgroup>` / `table-column` / `table-column-group` for `visibility: collapse`.
    if (table_node.dom_node == NULL_NODE) return;
    const dom_len = ctx.doc.nodes.items.len;
    const t_idx = @as(usize, table_node.dom_node);
    if (t_idx >= dom_len) return;

    let col_collapsed: [256]bool = [false; 256];
    let col_count: usize = 0;
    let has_collapsed_col: bool = false;

    let child_dom = ctx.doc.nodes.items[t_idx].first_child;
    while (child_dom != NULL_NODE && @as(usize, child_dom) < dom_len && col_count < 256) {
        const dnode = &ctx.doc.nodes.items[@as(usize, child_dom)];
        if (dnode.node_type == NodeType.Element) {
            let is_col = dnode.hasTag("col");
            let is_cg = dnode.hasTag("colgroup");
            let self_collapsed = false;
            if (cv := td_getComputedValues(ctx.styles, child_dom)) {
                if (cv.inherited_box.visibility == .Collapse) self_collapsed = true;
            }
            if (is_col) {
                const span_n = td_parseHtmlSpanAttr(ctx.doc, child_dom);
                if (self_collapsed) has_collapsed_col = true;
                let si: usize = 0;
                while (si < span_n && col_count < 256) : (si += 1) {
                    col_collapsed[col_count] = self_collapsed;
                    col_count += 1;
                }
            } else if (is_cg) {
                let had_col_child = false;
                let gc = dnode.first_child;
                while (gc != NULL_NODE && @as(usize, gc) < dom_len && col_count < 256) {
                    const gnode = &ctx.doc.nodes.items[@as(usize, gc)];
                    if (gnode.node_type == NodeType.Element) {
                        let is_gcol = gnode.hasTag("col");
                        let g_collapsed = self_collapsed;
                        if (gcv := td_getComputedValues(ctx.styles, gc)) {
                            if (gcv.inherited_box.visibility == .Collapse) g_collapsed = true;
                        }
                        if (is_gcol) {
                            had_col_child = true;
                            const span_n = td_parseHtmlSpanAttr(ctx.doc, gc);
                            if (g_collapsed) has_collapsed_col = true;
                            let si: usize = 0;
                            while (si < span_n && col_count < 256) : (si += 1) {
                                col_collapsed[col_count] = g_collapsed;
                                col_count += 1;
                            }
                        }
                    }
                    gc = gnode.next_sibling;
                }
                if (!had_col_child) {
                    const span_n = td_parseHtmlSpanAttr(ctx.doc, child_dom);
                    if (self_collapsed) has_collapsed_col = true;
                    let si: usize = 0;
                    while (si < span_n && col_count < 256) : (si += 1) {
                        col_collapsed[col_count] = self_collapsed;
                        col_count += 1;
                    }
                }
            }
        }
        child_dom = dnode.next_sibling;
    }

    if (!has_collapsed_col || col_count == 0) return;

    let rows = ManagedVec<u32>.init(ctx.allocator);
    defer rows.deinit();
    td_collectTableVisualRows(ctx, child_box_ids, &rows)?;

    // Collect definite single-column widths so cells spanning a leading collapsed
    // column can hide child boxes that fall entirely inside the collapsed region.
    let col_def_w: [256]f32 = [0.0; 256];
    let wri: usize = 0;
    while (wri < rows.items.len) : (wri += 1) {
        const wrbid = rows.items[wri];
        if (@as(usize, wrbid) >= total) continue;
        const wrnode = &ctx.box_tree.nodes.items[@as(usize, wrbid)];
        let wcol: usize = 0;
        let wcbid = wrnode.first_child;
        while (wcbid != NULL_BOX_ID && @as(usize, wcbid) < total && wcol < col_count) {
            const wcnode = &ctx.box_tree.nodes.items[@as(usize, wcbid)];
            if (wcnode.style.display != .None && !wcnode.style.position.isOutOfFlow()) {
                const wc_tid = if (@as(usize, wcbid) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, wcbid)] else NULL_TAFFY_NODE;
                let wcs: usize = 1;
                if (wc_tid != NULL_TAFFY_NODE) {
                    if (wcs_val := ctx.taffy_tree.style(wc_tid) catch null) {
                        if (wcs_val.colspan > 1) wcs = @as(usize, wcs_val.colspan);
                        if (wcs == 1 && wcs_val.size.width.kind == .Length) {
                            const dw = wcs_val.size.width.value;
                            if (dw > col_def_w[wcol] && std.math.isFinite(dw)) {
                                col_def_w[wcol] = dw;
                            }
                        }
                    }
                }
                wcol += wcs;
            }
            wcbid = wcnode.next_sibling;
        }
    }

    let ri: usize = 0;
    while (ri < rows.items.len) : (ri += 1) {
        const rbid = rows.items[ri];
        if (@as(usize, rbid) >= total) continue;
        const rnode = &ctx.box_tree.nodes.items[@as(usize, rbid)];
        let cur_col: usize = 0;
        let cbid = rnode.first_child;
        while (cbid != NULL_BOX_ID && @as(usize, cbid) < total && cur_col < col_count) {
            const cnode = &ctx.box_tree.nodes.items[@as(usize, cbid)];
            if (cnode.style.display != .None && !cnode.style.position.isOutOfFlow()) {
                const c_tid = if (@as(usize, cbid) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, cbid)] else NULL_TAFFY_NODE;
                let cs: usize = 1;
                if (c_tid != NULL_TAFFY_NODE) {
                    if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                        if (c_style_val.colspan > 1) cs = @as(usize, c_style_val.colspan);
                        let collapsed_cnt: usize = 0;
                        let span_i: usize = 0;
                        while (span_i < cs && (cur_col + span_i) < col_count) : (span_i += 1) {
                            if (col_collapsed[cur_col + span_i]) {
                                collapsed_cnt += 1;
                            }
                        }
                        if (collapsed_cnt > 0) {
                            let ns = c_style_val;
                            if (collapsed_cnt >= cs) {
                                ns.display = .None;
                            } else {
                                ns.colspan = @as(u16, @intCast(cs - collapsed_cnt));
                                // CSS 2.1 §17.5.5: Contents of a spanning cell intersecting a
                                // leading collapsed column must be clipped/hidden.
                                let leading_w: f32 = 0.0;
                                let li: usize = 0;
                                while (li < cs && (cur_col + li) < col_count && col_collapsed[cur_col + li]) : (li += 1) {
                                    leading_w += col_def_w[cur_col + li];
                                }
                                if (leading_w > 0.0) {
                                    let consumed_w: f32 = 0.0;
                                    let ch_bid = cnode.first_child;
                                    while (ch_bid != NULL_BOX_ID && @as(usize, ch_bid) < total) {
                                        const ch_node = &ctx.box_tree.nodes.items[@as(usize, ch_bid)];
                                        if (ch_node.style.display != .None && !ch_node.style.position.isOutOfFlow()) {
                                            const ch_w = td_estimateBoxInlineWidth(ctx, ch_bid, 0);
                                            if (ch_w > 0.0 && consumed_w + ch_w <= leading_w + 0.5) {
                                                const ch_tid = if (@as(usize, ch_bid) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, ch_bid)] else NULL_TAFFY_NODE;
                                                if (ch_tid != NULL_TAFFY_NODE) {
                                                    if (ch_st := ctx.taffy_tree.style(ch_tid) catch null) {
                                                        let nchs = ch_st;
                                                        nchs.display = .None;
                                                        td_setStylePreservingTracks(ctx, ch_tid, nchs)?;
                                                    }
                                                }
                                                consumed_w += ch_w;
                                            } else {
                                                break;
                                            }
                                        }
                                        ch_bid = ch_node.next_sibling;
                                    }
                                }
                            }
                            td_setStylePreservingTracks(ctx, c_tid, ns)?;
                        }
                    }
                }
                cur_col += cs;
            }
            cbid = cnode.next_sibling;
        }
    }
}

fn td_estimateBoxInlineWidth(ctx: *TaffyDriverCtx, bid: u32, depth: usize): f32 {
    if (depth > 8 || bid == NULL_BOX_ID || @as(usize, bid) >= ctx.box_tree.nodes.items.len) return 0.0;
    const node = &ctx.box_tree.nodes.items[@as(usize, bid)];
    if (node.style.display == .None || node.style.position.isOutOfFlow()) return 0.0;
    if (node.kind == .Text) {
        const m = td_measureLeafText(ctx, node.dom_node, node, node.text_slice, null);
        return m.width;
    }
    if (node.kind == .Inline) {
        let sum: f32 = 0.0;
        let ch = node.first_child;
        while (ch != NULL_BOX_ID && @as(usize, ch) < ctx.box_tree.nodes.items.len) {
            sum += td_estimateBoxInlineWidth(ctx, ch, depth + 1);
            ch = ctx.box_tree.nodes.items[@as(usize, ch)].next_sibling;
        }
        return sum;
    }
    return 0.0;
}

fn td_parseHtmlSpanAttr(doc: *const Document, dom_node: NodeId): usize {
    if (raw := doc.getAttribute(dom_node, "span")) {
        const trimmed = std.mem.trim(u8, raw, " \t\r\n");
        if (v := std.fmt.parseInt(usize, trimmed, 10) catch null) {
            if (v >= 1) {
                return if (v > 256) 256 else v;
            }
        }
    }
    return 1;
}

/// CSS 2.1 §17.5.2.1: Propagates explicit `<col>` / `<colgroup>` widths to first-row
/// single-column cells (with `box-sizing: border-box` since column widths include cell padding/border).
pub fn td_applyTableColWidths(
    ctx: *TaffyDriverCtx,
    table_node: *const BoxNode,
    table_style: *const taffy.Style,
    child_box_ids: []const u32,
)! {
    if (table_node.dom_node == NULL_NODE) return;
    const dom_len = ctx.doc.nodes.items.len;
    const t_idx = @as(usize, table_node.dom_node);
    if (t_idx >= dom_len) return;

    let col_widths: [256]stylo.DimValue = [stylo.DimValue{}; 256];
    let col_count: usize = 0;
    let has_any_width: bool = false;

    let child_dom = ctx.doc.nodes.items[t_idx].first_child;
    while (child_dom != NULL_NODE && @as(usize, child_dom) < dom_len && col_count < 256) {
        const dnode = &ctx.doc.nodes.items[@as(usize, child_dom)];
        if (dnode.node_type == NodeType.Element) {
            const is_col = dnode.hasTag("col");
            const is_colgroup = dnode.hasTag("colgroup");
            if (is_col) {
                const span_n = td_parseHtmlSpanAttr(ctx.doc, child_dom);
                let w_val = stylo.DimValue{};
                if (cv := td_getComputedValues(ctx.styles, child_dom)) {
                    w_val = cv.box.width;
                }
                if (w_val.kind == .Px || w_val.kind == .Percent) has_any_width = true;
                let si: usize = 0;
                while (si < span_n && col_count < 256) : (si += 1) {
                    col_widths[col_count] = w_val;
                    col_count += 1;
                }
            } else if (is_colgroup) {
                let cg_w = stylo.DimValue{};
                if (cv := td_getComputedValues(ctx.styles, child_dom)) {
                    cg_w = cv.box.width;
                }
                let had_col_child = false;
                let gc = dnode.first_child;
                while (gc != NULL_NODE && @as(usize, gc) < dom_len && col_count < 256) {
                    const gnode = &ctx.doc.nodes.items[@as(usize, gc)];
                    if (gnode.node_type == NodeType.Element && gnode.hasTag("col")) {
                        had_col_child = true;
                        const span_n = td_parseHtmlSpanAttr(ctx.doc, gc);
                        let cw = stylo.DimValue{};
                        if (cv := td_getComputedValues(ctx.styles, gc)) {
                            cw = cv.box.width;
                        }
                        const eff_w = if (cw.kind == .Px || cw.kind == .Percent) cw else cg_w;
                        if (eff_w.kind == .Px || eff_w.kind == .Percent) has_any_width = true;
                        let si: usize = 0;
                        while (si < span_n && col_count < 256) : (si += 1) {
                            col_widths[col_count] = eff_w;
                            col_count += 1;
                        }
                    }
                    gc = gnode.next_sibling;
                }
                if (!had_col_child) {
                    const span_n = td_parseHtmlSpanAttr(ctx.doc, child_dom);
                    if (cg_w.kind == .Px || cg_w.kind == .Percent) has_any_width = true;
                    let si: usize = 0;
                    while (si < span_n && col_count < 256) : (si += 1) {
                        col_widths[col_count] = cg_w;
                        col_count += 1;
                    }
                }
            }
        }
        child_dom = dnode.next_sibling;
    }

    if (!has_any_width || col_count == 0) return;

    let rows = ManagedVec<u32>.init(ctx.allocator);
    defer rows.deinit();
    td_collectTableVisualRows(ctx, child_box_ids, &rows)?;
    if (rows.items.len == 0) return;

    const first_row_id = rows.items[0];
    const total = ctx.box_tree.nodes.items.len;
    if (@as(usize, first_row_id) >= total) return;
    const first_row = &ctx.box_tree.nodes.items[@as(usize, first_row_id)];
    const is_fixed = (table_style.table_layout == .Fixed);

    let col_idx: usize = 0;
    let cbid = first_row.first_child;
    while (cbid != NULL_BOX_ID && @as(usize, cbid) < total && col_idx < col_count) {
        const cnode = &ctx.box_tree.nodes.items[@as(usize, cbid)];
        if (cnode.style.display != .None && !cnode.style.position.isOutOfFlow()) {
            const c_tid = if (@as(usize, cbid) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, cbid)] else NULL_TAFFY_NODE;
            let cs: usize = 1;
            if (c_tid != NULL_TAFFY_NODE) {
                if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                    if (c_style_val.colspan > 1) cs = @as(usize, c_style_val.colspan);
                    if (cs == 1) {
                        const cw = col_widths[col_idx];
                        if ((cw.kind == .Px || cw.kind == .Percent) && (is_fixed || c_style_val.size.width.isAuto())) {
                            let new_s = c_style_val;
                            if (cw.kind == .Px && std.math.isFinite(cw.value) && cw.value >= 0.0) {
                                new_s.size.width = taffy.Dimension.length(cw.value);
                                new_s.box_sizing = .BorderBox;
                                td_setStylePreservingTracks(ctx, c_tid, new_s)?;
                            } else if (cw.kind == .Percent && std.math.isFinite(cw.value) && cw.value >= 0.0) {
                                new_s.size.width = taffy.Dimension.percent(cw.value / 100.0);
                                new_s.box_sizing = .BorderBox;
                                td_setStylePreservingTracks(ctx, c_tid, new_s)?;
                            }
                        }
                    }
                }
            }
            col_idx += cs;
        }
        cbid = cnode.next_sibling;
    }
}

/// CSS 2.1 §17.6.2 / §17.6.2.1: Resolves collapsed border widths on cells of a
/// `border-collapse: collapse` table before Taffy table layout so shared inner
/// borders split half-and-half between adjacent cells and outer edges resolve
/// against the table's border.
pub fn td_applyCollapsedTableBorders(
    ctx: *TaffyDriverCtx,
    table_node: *const BoxNode,
    table_style: *const taffy.Style,
    child_box_ids: []const u32,
)! {
    if (table_style.border_collapse != .Collapse) return;
    let rows = ManagedVec<u32>.init(ctx.allocator);
    defer rows.deinit();
    td_collectTableVisualRows(ctx, child_box_ids, &rows)?;
    const num_rows = rows.items.len;
    if (num_rows == 0 || num_rows > 256) return;

    const total = ctx.box_tree.nodes.items.len;
    let slots = ManagedVec<TdTableCellSlot>.init(ctx.allocator);
    defer slots.deinit();

    let occ = ManagedVec<i32>.init(ctx.allocator);
    defer occ.deinit();
    const max_grid_cols: usize = 256;
    const occ_total: usize = num_rows * max_grid_cols;
    occ.reserve(occ_total)?;
    let oi: usize = 0;
    while (oi < occ_total) : (oi += 1) {
        occ.appendAssumeCapacity(-1);
    }

    let num_cols: usize = 0;
    let has_any_border: bool = false;
    const tbl_bt = table_style.border.top.resolveOrZero(0.0);
    const tbl_br = table_style.border.right.resolveOrZero(0.0);
    const tbl_bb = table_style.border.bottom.resolveOrZero(0.0);
    const tbl_bl = table_style.border.left.resolveOrZero(0.0);
    if (tbl_bt > 0.0 || tbl_br > 0.0 || tbl_bb > 0.0 || tbl_bl > 0.0) {
        has_any_border = true;
    }

    // CSS 2.1 §17.6.2.1: Collect `<col>` / `<colgroup>` borders mapped to visible
    // (non-collapsed) column indices so track-level borders participate in collapsing.
    let col_borders: [256]TdBorderQuad = [TdBorderQuad{}; 256];
    let col_count: usize = 0;
    if (table_node.dom_node != NULL_NODE) {
        const dom_len = ctx.doc.nodes.items.len;
        const t_idx = @as(usize, table_node.dom_node);
        if (t_idx < dom_len) {
            let child_dom = ctx.doc.nodes.items[t_idx].first_child;
            while (child_dom != NULL_NODE && @as(usize, child_dom) < dom_len && col_count < max_grid_cols) {
                const dnode = &ctx.doc.nodes.items[@as(usize, child_dom)];
                if (dnode.node_type == NodeType.Element) {
                    const is_col = dnode.hasTag("col");
                    const is_cg = dnode.hasTag("colgroup");
                    if (is_col) {
                        const span_n = td_parseHtmlSpanAttr(ctx.doc, child_dom);
                        let self_collapsed = false;
                        if (cv := td_getComputedValues(ctx.styles, child_dom)) {
                            if (cv.inherited_box.visibility == .Collapse) self_collapsed = true;
                        }
                        if (!self_collapsed) {
                            const cb = td_readElementBorders(ctx, child_dom);
                            if (cb.bt > 0.0 || cb.br > 0.0 || cb.bb > 0.0 || cb.bl > 0.0) has_any_border = true;
                            let si_c: usize = 0;
                            while (si_c < span_n && col_count < max_grid_cols) : (si_c += 1) {
                                col_borders[col_count] = cb;
                                col_count += 1;
                            }
                        }
                    } else if (is_cg) {
                        const cg_start = col_count;
                        const cg_b = td_readElementBorders(ctx, child_dom);
                        let cg_collapsed = false;
                        if (cv := td_getComputedValues(ctx.styles, child_dom)) {
                            if (cv.inherited_box.visibility == .Collapse) cg_collapsed = true;
                        }
                        let had_col_child = false;
                        let gc = dnode.first_child;
                        while (gc != NULL_NODE && @as(usize, gc) < dom_len && col_count < max_grid_cols) {
                            const gnode = &ctx.doc.nodes.items[@as(usize, gc)];
                            if (gnode.node_type == NodeType.Element && gnode.hasTag("col")) {
                                had_col_child = true;
                                const span_n = td_parseHtmlSpanAttr(ctx.doc, gc);
                                let g_collapsed = cg_collapsed;
                                if (gcv := td_getComputedValues(ctx.styles, gc)) {
                                    if (gcv.inherited_box.visibility == .Collapse) g_collapsed = true;
                                }
                                if (!g_collapsed) {
                                    const cb = td_readElementBorders(ctx, gc);
                                    let eff_cb = cb;
                                    eff_cb.bt = @max(eff_cb.bt, cg_b.bt);
                                    eff_cb.bb = @max(eff_cb.bb, cg_b.bb);
                                    if (eff_cb.bt > 0.0 || eff_cb.br > 0.0 || eff_cb.bb > 0.0 || eff_cb.bl > 0.0) has_any_border = true;
                                    let si_c: usize = 0;
                                    while (si_c < span_n && col_count < max_grid_cols) : (si_c += 1) {
                                        col_borders[col_count] = eff_cb;
                                        col_count += 1;
                                    }
                                }
                            }
                            gc = gnode.next_sibling;
                        }
                        if (!had_col_child && !cg_collapsed) {
                            const span_n = td_parseHtmlSpanAttr(ctx.doc, child_dom);
                            if (cg_b.bt > 0.0 || cg_b.br > 0.0 || cg_b.bb > 0.0 || cg_b.bl > 0.0) has_any_border = true;
                            let si_c: usize = 0;
                            while (si_c < span_n && col_count < max_grid_cols) : (si_c += 1) {
                                col_borders[col_count] = TdBorderQuad{ bt: cg_b.bt, bb: cg_b.bb };
                                col_count += 1;
                            }
                        }
                        if (col_count > cg_start) {
                            if (cg_b.bl > 0.0) {
                                col_borders[cg_start].bl = @max(col_borders[cg_start].bl, cg_b.bl);
                                has_any_border = true;
                            }
                            if (cg_b.br > 0.0) {
                                col_borders[col_count - 1].br = @max(col_borders[col_count - 1].br, cg_b.br);
                                has_any_border = true;
                            }
                        }
                    }
                }
                child_dom = dnode.next_sibling;
            }
        }
    }

    // Collect `<tr>` and row-group (`<tbody>`/`<thead>`/`<tfoot>`) borders per visible row.
    let row_borders: [256]TdBorderQuad = [TdBorderQuad{}; 256];
    let row_rg_ids: [256]u32 = [NULL_BOX_ID; 256];
    let ri_b: usize = 0;
    while (ri_b < num_rows) : (ri_b += 1) {
        const rbid_b = rows.items[ri_b];
        if (@as(usize, rbid_b) >= total) continue;
        const rnode_b = &ctx.box_tree.nodes.items[@as(usize, rbid_b)];
        const rb = td_readElementBorders(ctx, rnode_b.dom_node);
        row_borders[ri_b] = rb;
        if (rb.bt > 0.0 || rb.br > 0.0 || rb.bb > 0.0 || rb.bl > 0.0) has_any_border = true;
        if (rnode_b.parent != NULL_BOX_ID && @as(usize, rnode_b.parent) < total) {
            const pnode_b = &ctx.box_tree.nodes.items[@as(usize, rnode_b.parent)];
            const pd = pnode_b.style.display;
            if (pd == .TableHeaderGroup || pd == .TableRowGroup || pd == .TableFooterGroup) {
                row_rg_ids[ri_b] = rnode_b.parent;
            }
        }
    }
    ri_b = 0;
    while (ri_b < num_rows) : (ri_b += 1) {
        const rg_id = row_rg_ids[ri_b];
        if (rg_id == NULL_BOX_ID) continue;
        const rg_node = &ctx.box_tree.nodes.items[@as(usize, rg_id)];
        const rgb = td_readElementBorders(ctx, rg_node.dom_node);
        if (rgb.bt <= 0.0 && rgb.br <= 0.0 && rgb.bb <= 0.0 && rgb.bl <= 0.0) continue;
        has_any_border = true;
        const is_rg_first = (ri_b == 0) || (row_rg_ids[ri_b - 1] != rg_id);
        const is_rg_last = (ri_b + 1 == num_rows) || (row_rg_ids[ri_b + 1] != rg_id);
        if (is_rg_first) row_borders[ri_b].bt = @max(row_borders[ri_b].bt, rgb.bt);
        if (is_rg_last) row_borders[ri_b].bb = @max(row_borders[ri_b].bb, rgb.bb);
        row_borders[ri_b].bl = @max(row_borders[ri_b].bl, rgb.bl);
        row_borders[ri_b].br = @max(row_borders[ri_b].br, rgb.br);
    }

    let r_idx: usize = 0;
    while (r_idx < num_rows) : (r_idx += 1) {
        const rbid = rows.items[r_idx];
        if (@as(usize, rbid) >= total) continue;
        const rnode = &ctx.box_tree.nodes.items[@as(usize, rbid)];
        let cur_col: usize = 0;
        let cbid = rnode.first_child;
        while (cbid != NULL_BOX_ID && @as(usize, cbid) < total) {
            const cnode = &ctx.box_tree.nodes.items[@as(usize, cbid)];
            if (cnode.style.display != .None && !cnode.style.position.isOutOfFlow()) {
                while (cur_col < max_grid_cols && occ.items[r_idx * max_grid_cols + cur_col] >= 0) {
                    cur_col += 1;
                }
                if (cur_col >= max_grid_cols) break;
                const c_tid = if (@as(usize, cbid) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, cbid)] else NULL_TAFFY_NODE;
                let cs: usize = 1;
                let rs: usize = 1;
                let bt: f32 = 0.0;
                let br: f32 = 0.0;
                let bb: f32 = 0.0;
                let bl: f32 = 0.0;
                let cell_hidden: bool = false;
                if (c_tid != NULL_TAFFY_NODE) {
                    if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                        if (c_style_val.display == .None) {
                            cell_hidden = true;
                        } else {
                            if (c_style_val.colspan > 1) cs = @as(usize, c_style_val.colspan);
                            if (c_style_val.rowspan > 1) rs = @as(usize, c_style_val.rowspan);
                            bt = c_style_val.border.top.resolveOrZero(0.0);
                            br = c_style_val.border.right.resolveOrZero(0.0);
                            bb = c_style_val.border.bottom.resolveOrZero(0.0);
                            bl = c_style_val.border.left.resolveOrZero(0.0);
                            if (bt > 0.0 || br > 0.0 || bb > 0.0 || bl > 0.0) {
                                has_any_border = true;
                            }
                        }
                    }
                }
                if (cell_hidden) {
                    cbid = cnode.next_sibling;
                    continue;
                }
                if (r_idx + rs > num_rows) rs = num_rows - r_idx;
                if (cur_col + cs > max_grid_cols) cs = max_grid_cols - cur_col;
                const slot_idx = @as(i32, @intCast(slots.items.len));
                slots.push(TdTableCellSlot{
                    box_id: cbid,
                    tid: c_tid,
                    row: r_idx,
                    col: cur_col,
                    rowspan: rs,
                    colspan: cs,
                    raw_bt: bt,
                    raw_br: br,
                    raw_bb: bb,
                    raw_bl: bl,
                })?;
                let dr: usize = 0;
                while (dr < rs) : (dr += 1) {
                    let dc: usize = 0;
                    while (dc < cs) : (dc += 1) {
                        occ.items[(r_idx + dr) * max_grid_cols + (cur_col + dc)] = slot_idx;
                    }
                }
                if (cur_col + cs > num_cols) num_cols = cur_col + cs;
                cur_col += cs;
            }
            cbid = cnode.next_sibling;
        }
    }

    if (!has_any_border || num_cols == 0 || slots.items.len == 0) return;

    // Fold `<col>` / `<colgroup>` / `<tr>` / row-group borders into each slot's raw widths.
    let mi: usize = 0;
    while (mi < slots.items.len) : (mi += 1) {
        let ms = &slots.items[mi];
        const r_end = ms.row + ms.rowspan - 1;
        const c_end = ms.col + ms.colspan - 1;
        ms.raw_bt = @max(ms.raw_bt, row_borders[ms.row].bt);
        ms.raw_bb = @max(ms.raw_bb, row_borders[r_end].bb);
        if (ms.col == 0) {
            let dr_m: usize = 0;
            while (dr_m < ms.rowspan) : (dr_m += 1) {
                ms.raw_bl = @max(ms.raw_bl, row_borders[ms.row + dr_m].bl);
            }
        }
        if (ms.col + ms.colspan >= num_cols) {
            let dr_m: usize = 0;
            while (dr_m < ms.rowspan) : (dr_m += 1) {
                ms.raw_br = @max(ms.raw_br, row_borders[ms.row + dr_m].br);
            }
        }
        if (ms.col < col_count) {
            ms.raw_bl = @max(ms.raw_bl, col_borders[ms.col].bl);
        }
        if (c_end < col_count) {
            ms.raw_br = @max(ms.raw_br, col_borders[c_end].br);
        }
        if (ms.row == 0) {
            let dc_m: usize = 0;
            while (dc_m < ms.colspan) : (dc_m += 1) {
                const ci_m = ms.col + dc_m;
                if (ci_m < col_count) ms.raw_bt = @max(ms.raw_bt, col_borders[ci_m].bt);
            }
        }
        if (ms.row + ms.rowspan >= num_rows) {
            let dc_m: usize = 0;
            while (dc_m < ms.colspan) : (dc_m += 1) {
                const ci_m = ms.col + dc_m;
                if (ci_m < col_count) ms.raw_bb = @max(ms.raw_bb, col_borders[ci_m].bb);
            }
        }
    }

    let max_outer_top: f32 = 0.0;
    let max_outer_bot: f32 = 0.0;
    let max_outer_left: f32 = 0.0;
    let max_outer_right: f32 = 0.0;
    let ml_i: usize = 0;
    while (ml_i < slots.items.len) : (ml_i += 1) {
        const ms = slots.items[ml_i];
        if (ms.tid == NULL_TAFFY_NODE) continue;
        if (ms.col == 0) {
            const bl_w = @max(ms.raw_bl, tbl_bl);
            if (bl_w > max_outer_left) max_outer_left = bl_w;
        }
        if (ms.col + ms.colspan >= num_cols) {
            const br_w = @max(ms.raw_br, tbl_br);
            if (br_w > max_outer_right) max_outer_right = br_w;
        }
    }
    let si: usize = 0;
    while (si < slots.items.len) : (si += 1) {
        const s = slots.items[si];
        if (s.tid == NULL_TAFFY_NODE) continue;
        let eff_bl: f32 = 0.0;
        if (s.col == 0) {
            eff_bl = (max_outer_left + @max(s.raw_bl, tbl_bl)) * 0.5;
        } else {
            let max_w: f32 = s.raw_bl;
            let dr: usize = 0;
            while (dr < s.rowspan) : (dr += 1) {
                const n_idx = occ.items[(s.row + dr) * max_grid_cols + (s.col - 1)];
                if (n_idx >= 0) {
                    max_w = @max(max_w, slots.items[@as(usize, @intCast(n_idx))].raw_br);
                }
            }
            eff_bl = max_w * 0.5;
        }

        let eff_br: f32 = 0.0;
        if (s.col + s.colspan >= num_cols) {
            eff_br = (max_outer_right + @max(s.raw_br, tbl_br)) * 0.5;
        } else {
            let max_w: f32 = s.raw_br;
            let dr: usize = 0;
            while (dr < s.rowspan) : (dr += 1) {
                const n_idx = occ.items[(s.row + dr) * max_grid_cols + (s.col + s.colspan)];
                if (n_idx >= 0) {
                    max_w = @max(max_w, slots.items[@as(usize, @intCast(n_idx))].raw_bl);
                }
            }
            eff_br = max_w * 0.5;
        }

        let eff_bt: f32 = 0.0;
        if (s.row == 0) {
            eff_bt = @max(s.raw_bt, tbl_bt);
            if (eff_bt > max_outer_top) max_outer_top = eff_bt;
        } else {
            let max_w: f32 = s.raw_bt;
            let dc: usize = 0;
            while (dc < s.colspan) : (dc += 1) {
                const n_idx = occ.items[(s.row - 1) * max_grid_cols + (s.col + dc)];
                if (n_idx >= 0) {
                    max_w = @max(max_w, slots.items[@as(usize, @intCast(n_idx))].raw_bb);
                }
            }
            eff_bt = max_w * 0.5;
        }

        let eff_bb: f32 = 0.0;
        if (s.row + s.rowspan >= num_rows) {
            eff_bb = @max(s.raw_bb, tbl_bb);
            if (eff_bb > max_outer_bot) max_outer_bot = eff_bb;
        } else {
            let max_w: f32 = s.raw_bb;
            let dc: usize = 0;
            while (dc < s.colspan) : (dc += 1) {
                const n_idx = occ.items[(s.row + s.rowspan) * max_grid_cols + (s.col + dc)];
                if (n_idx >= 0) {
                    max_w = @max(max_w, slots.items[@as(usize, @intCast(n_idx))].raw_bt);
                }
            }
            eff_bb = max_w * 0.5;
        }

        if (c_style_val := ctx.taffy_tree.style(s.tid) catch null) {
            let new_s = c_style_val;
            new_s.border.top = taffy.LengthPercentage.length(eff_bt);
            new_s.border.right = taffy.LengthPercentage.length(eff_br);
            new_s.border.bottom = taffy.LengthPercentage.length(eff_bb);
            new_s.border.left = taffy.LengthPercentage.length(eff_bl);
            td_setStylePreservingTracks(ctx, s.tid, new_s)?;
        }
    }

    // CSS 2.1 §17.6.2: Under the collapsing borders model, an explicit `tr { height }`
    // specifies the distance between top and bottom border grid lines; the outer half
    // of the table's top/bottom collapsed border sits outside the row height.
    if (max_outer_top > 0.0 || max_outer_bot > 0.0) {
        let edge_i: usize = 0;
        while (edge_i < num_rows) : (edge_i += 1) {
            const add_top: f32 = if (edge_i == 0) (max_outer_top * 0.5) else 0.0;
            const add_bot: f32 = if (edge_i + 1 == num_rows) (max_outer_bot * 0.5) else 0.0;
            if (add_top <= 0.0 && add_bot <= 0.0) continue;
            const rbid = rows.items[edge_i];
            if (@as(usize, rbid) >= ctx.box_to_taffy.items.len) continue;
            const r_tid = ctx.box_to_taffy.items[@as(usize, rbid)];
            if (r_tid == NULL_TAFFY_NODE) continue;
            if (r_style_val := ctx.taffy_tree.style(r_tid) catch null) {
                if (r_style_val.size.height.kind == .Length && std.math.isFinite(r_style_val.size.height.value) && r_style_val.size.height.value > 0.0) {
                    let new_rs = r_style_val;
                    new_rs.size.height = taffy.Dimension.length(r_style_val.size.height.value + add_top + add_bot);
                    td_setStylePreservingTracks(ctx, r_tid, new_rs)?;
                }
            }
        }
    }
}

/// CSS 2.1 §17.5.2.1: In `table-layout: fixed`, when explicit column/cell widths in the
/// first row consume the full available table width, remaining auto-width columns receive
/// 0px width and their cells' horizontal padding (and separated borders) must not expand
/// those 0-width columns past 0px.
fn td_accumQuirksTableCellImgRun(
    ctx: *TaffyDriverCtx,
    parent_box_id: u32,
    avail_w: f32,
    cur_run: *f32,
    max_run: *f32,
    depth: u32,
) {
    if (depth >= 64) return;
    const total = ctx.box_tree.nodes.items.len;
    if (@as(usize, parent_box_id) >= total) return;
    let c_id = ctx.box_tree.nodes.items[@as(usize, parent_box_id)].first_child;
    let guard: u32 = 0;
    while (c_id != NULL_BOX_ID && @as(usize, c_id) < total && guard < 65536) : (guard += 1) {
        const c_node = &ctx.box_tree.nodes.items[@as(usize, c_id)];
        if (c_node.style.display != .None
            && !c_node.style.position.isOutOfFlow()
            && c_node.style.taffy_style.float == .None)
        {
            if (c_node.kind == .Replaced) {
                if (c_node.dom_node != NULL_NODE && td_eqlIgnoreCaseAscii(c_node.tag_name, "img")) {
                    const c_tid = if (@as(usize, c_id) < ctx.box_to_taffy.items.len)
                        ctx.box_to_taffy.items[@as(usize, c_id)]
                    else
                        NULL_TAFFY_NODE;
                    if (c_tid != NULL_TAFFY_NODE) {
                        if (cs := ctx.taffy_tree.style(c_tid) catch null) {
                            if (cs.size.width.kind == .Length && std.math.isFinite(cs.size.width.value)) {
                                let img_w = @max(0.0, cs.size.width.value);
                                img_w += cs.margin.left.resolveOrZero(avail_w) + cs.margin.right.resolveOrZero(avail_w);
                                if (cs.box_sizing == .ContentBox) {
                                    img_w += cs.padding.left.resolveOrZero(avail_w) + cs.padding.right.resolveOrZero(avail_w)
                                        + cs.border.left.resolveOrZero(avail_w) + cs.border.right.resolveOrZero(avail_w);
                                }
                                cur_run.* += img_w;
                                if (cur_run.* > max_run.*) {
                                    max_run.* = cur_run.*;
                                }
                            }
                        }
                    }
                } else {
                    cur_run.* = 0.0;
                }
            } else if (c_node.kind == .Text) {
                if (c_node.text_slice.len > 0) {
                    cur_run.* = 0.0;
                }
            } else if (c_node.style.display == .Inline && c_node.kind != .GeneratedContent) {
                if (td_eqlIgnoreCaseAscii(c_node.tag_name, "wbr")) {
                    cur_run.* = 0.0;
                } else {
                    td_accumQuirksTableCellImgRun(ctx, c_id, avail_w, cur_run, max_run, depth + 1);
                }
            } else {
                cur_run.* = 0.0;
            }
        }
        c_id = c_node.next_sibling;
    }
}

pub fn td_applyQuirksTableCellImgMinWidth(
    ctx: *TaffyDriverCtx,
    cell_box_id: u32,
    style: *taffy.Style,
    avail_w: f32,
) {
    let cur_run: f32 = 0.0;
    let max_run: f32 = 0.0;
    td_accumQuirksTableCellImgRun(ctx, cell_box_id, avail_w, &cur_run, &max_run, 0);
    if (max_run <= 0.0) return;

    let target_min_w = max_run;
    if (style.box_sizing == .BorderBox) {
        const pb_w = style.padding.left.resolveOrZero(avail_w) + style.padding.right.resolveOrZero(avail_w)
            + style.border.left.resolveOrZero(avail_w) + style.border.right.resolveOrZero(avail_w);
        target_min_w += pb_w;
    }
    if (style.min_size.width.kind == .Length && std.math.isFinite(style.min_size.width.value)) {
        style.min_size.width = taffy.Dimension.length(@max(style.min_size.width.value, target_min_w));
    } else if (style.min_size.width.isAuto()) {
        style.min_size.width = taffy.Dimension.length(target_min_w);
    }
}

pub fn td_clampZeroWidthFixedTableCells(
    ctx: *TaffyDriverCtx,
    table_style: *taffy.Style,
    child_box_ids: []const u32,
)! {
    if (table_style.table_layout != .Fixed) return;
    if (table_style.size.width.kind != .Length || !std.math.isFinite(table_style.size.width.value) || table_style.size.width.value <= 0.0) return;

    let rows = ManagedVec<u32>.init(ctx.allocator);
    defer rows.deinit();
    td_collectTableVisualRows(ctx, child_box_ids, &rows)?;
    if (rows.items.len == 0) return;

    const total = ctx.box_tree.nodes.items.len;
    const first_row_id = rows.items[0];
    if (@as(usize, first_row_id) >= total) return;
    const first_row = &ctx.box_tree.nodes.items[@as(usize, first_row_id)];

    const is_collapse = (table_style.border_collapse == .Collapse);
    const tbl_bdr_h = table_style.border.left.resolveOrZero(0.0) + table_style.border.right.resolveOrZero(0.0);
    const tbl_pad_h = if (is_collapse) 0.0 else (table_style.padding.left.resolveOrZero(0.0) + table_style.padding.right.resolveOrZero(0.0));
    const inset_w = tbl_bdr_h + tbl_pad_h;
    const final_table_w = if (table_style.box_sizing == .BorderBox) table_style.size.width.value else (table_style.size.width.value + inset_w);

    // Count columns in first row.
    let max_cols: usize = 0;
    let cbid = first_row.first_child;
    while (cbid != NULL_BOX_ID && @as(usize, cbid) < total) {
        const cnode = &ctx.box_tree.nodes.items[@as(usize, cbid)];
        if (cnode.style.display != .None && !cnode.style.position.isOutOfFlow()) {
            const c_tid = if (@as(usize, cbid) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, cbid)] else NULL_TAFFY_NODE;
            let cs: usize = 1;
            if (c_tid != NULL_TAFFY_NODE) {
                if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                    if (c_style_val.display == .None) {
                        cbid = cnode.next_sibling;
                        continue;
                    }
                    if (c_style_val.colspan > 1) cs = @as(usize, c_style_val.colspan);
                }
            }
            max_cols += cs;
        }
        cbid = cnode.next_sibling;
    }
    if (max_cols == 0 || max_cols > 256) return;

    const h_spacing: f32 = if (is_collapse) 0.0 else @max(0.0, table_style.border_spacing_h);
    const total_h_spacing = @as(f32, @floatFromInt(max_cols + 1)) * h_spacing;
    const target_cols_sum = @max(0.0, final_table_w - inset_w - total_h_spacing);

    let col_fixed: [256]bool = [false; 256];
    let fixed_sum: f32 = 0.0;
    let auto_bdr_sum: f32 = 0.0;
    let cur_col: usize = 0;
    cbid = first_row.first_child;
    while (cbid != NULL_BOX_ID && @as(usize, cbid) < total && cur_col < max_cols) {
        const cnode = &ctx.box_tree.nodes.items[@as(usize, cbid)];
        if (cnode.style.display != .None && !cnode.style.position.isOutOfFlow()) {
            const c_tid = if (@as(usize, cbid) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, cbid)] else NULL_TAFFY_NODE;
            let cs: usize = 1;
            if (c_tid != NULL_TAFFY_NODE) {
                if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                    if (c_style_val.display == .None) {
                        cbid = cnode.next_sibling;
                        continue;
                    }
                    if (c_style_val.colspan > 1) cs = @as(usize, c_style_val.colspan);
                    const cpad_h = c_style_val.padding.left.resolveOrZero(target_cols_sum) + c_style_val.padding.right.resolveOrZero(target_cols_sum);
                    const cbdr_h = c_style_val.border.left.resolveOrZero(target_cols_sum) + c_style_val.border.right.resolveOrZero(target_cols_sum);
                    const cpb_w = cpad_h + cbdr_h;
                    let ew: f32? = null;
                    if (c_style_val.size.width.kind == .Length && std.math.isFinite(c_style_val.size.width.value)) {
                        ew = if (c_style_val.box_sizing == .BorderBox) @max(cpb_w, c_style_val.size.width.value) else (c_style_val.size.width.value + cpb_w);
                    } else if (c_style_val.size.width.kind == .Percent && std.math.isFinite(c_style_val.size.width.value)) {
                        const pw = target_cols_sum * c_style_val.size.width.value;
                        ew = if (c_style_val.box_sizing == .BorderBox) @max(cpb_w, pw) else (pw + cpb_w);
                    }
                    if (v := ew) {
                        fixed_sum += v;
                        let dc: usize = 0;
                        while (dc < cs && cur_col + dc < max_cols) : (dc += 1) {
                            col_fixed[cur_col + dc] = true;
                        }
                    } else if (is_collapse) {
                        auto_bdr_sum += cbdr_h;
                    }
                }
            }
            cur_col += cs;
        }
        cbid = cnode.next_sibling;
    }

    let auto_cols: usize = 0;
    let ci: usize = 0;
    while (ci < max_cols) : (ci += 1) {
        if (!col_fixed[ci]) auto_cols += 1;
    }
    // CSS 2.1 §17.5.2.1: In `table-layout: fixed`, the width of the table is the
    // greater of the specified `width` and the sum of column widths plus border-spacing.
    if (!is_collapse && auto_cols == 0 && fixed_sum > 0.0) {
        const min_table_content_w = fixed_sum + total_h_spacing;
        if (min_table_content_w > final_table_w - inset_w) {
            table_style.size.width = taffy.Dimension.length(
                if (table_style.box_sizing == .BorderBox) (min_table_content_w + inset_w) else min_table_content_w,
            );
        }
    }
    if (auto_cols == 0) return;
    const clamp_all_zero = (fixed_sum + auto_bdr_sum) >= target_cols_sum - 0.01;
    const rem_for_auto = @max(0.0, target_cols_sum - fixed_sum);
    const each_auto_w = rem_for_auto / @as(f32, @floatFromInt(auto_cols));

    let ri: usize = 0;
    while (ri < rows.items.len) : (ri += 1) {
        const rbid = rows.items[ri];
        if (@as(usize, rbid) >= total) continue;
        const rnode = &ctx.box_tree.nodes.items[@as(usize, rbid)];
        let rc: usize = 0;
        let cell_id = rnode.first_child;
        while (cell_id != NULL_BOX_ID && @as(usize, cell_id) < total && rc < max_cols) {
            const cnode = &ctx.box_tree.nodes.items[@as(usize, cell_id)];
            if (cnode.style.display != .None && !cnode.style.position.isOutOfFlow()) {
                const c_tid = if (@as(usize, cell_id) < ctx.box_to_taffy.items.len) ctx.box_to_taffy.items[@as(usize, cell_id)] else NULL_TAFFY_NODE;
                let cs: usize = 1;
                if (c_tid != NULL_TAFFY_NODE) {
                    if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                        if (c_style_val.display == .None) {
                            cell_id = cnode.next_sibling;
                            continue;
                        }
                        if (c_style_val.colspan > 1) cs = @as(usize, c_style_val.colspan);
                        if (cs == 1 && !col_fixed[rc]) {
                            if (clamp_all_zero) {
                                let ns = c_style_val;
                                ns.padding.left = taffy.LengthPercentage.length(0.0);
                                ns.padding.right = taffy.LengthPercentage.length(0.0);
                                if (!is_collapse) {
                                    ns.border.left = taffy.LengthPercentage.length(0.0);
                                    ns.border.right = taffy.LengthPercentage.length(0.0);
                                }
                                td_setStylePreservingTracks(ctx, c_tid, ns)?;
                            } else {
                                const cpad_l = c_style_val.padding.left.resolveOrZero(target_cols_sum);
                                const cpad_r = c_style_val.padding.right.resolveOrZero(target_cols_sum);
                                const cpad_h = cpad_l + cpad_r;
                                const cbdr_l = c_style_val.border.left.resolveOrZero(target_cols_sum);
                                const cbdr_r = c_style_val.border.right.resolveOrZero(target_cols_sum);
                                const cbdr_h = cbdr_l + cbdr_r;
                                if (cpad_h + cbdr_h > each_auto_w + 0.01) {
                                    let ns = c_style_val;
                                    const avail_pad_h = @max(0.0, each_auto_w - cbdr_h);
                                    if (cpad_h > avail_pad_h + 0.01) {
                                        if (avail_pad_h <= 0.0 || cpad_h <= 0.0) {
                                            ns.padding.left = taffy.LengthPercentage.length(0.0);
                                            ns.padding.right = taffy.LengthPercentage.length(0.0);
                                        } else {
                                            const ratio = avail_pad_h / cpad_h;
                                            ns.padding.left = taffy.LengthPercentage.length(cpad_l * ratio);
                                            ns.padding.right = taffy.LengthPercentage.length(cpad_r * ratio);
                                        }
                                    }
                                    if (!is_collapse && cbdr_h > each_auto_w + 0.01) {
                                        const b_ratio = if (cbdr_h > 0.0) (@max(0.0, each_auto_w) / cbdr_h) else 0.0;
                                        ns.border.left = taffy.LengthPercentage.length(cbdr_l * b_ratio);
                                        ns.border.right = taffy.LengthPercentage.length(cbdr_r * b_ratio);
                                    }
                                    td_setStylePreservingTracks(ctx, c_tid, ns)?;
                                }
                            }
                        }
                    }
                }
                rc += cs;
            }
            cell_id = cnode.next_sibling;
        }
    }
}
