// src/layout/td/post_align_anchor.cp
// Table/inline-table/vertical baseline alignment, text-box-trim, grid-pct items, and CSS Anchor Positioning.

import { OwnedBytes, ManagedVec } from "cap:col";
import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { Document, NodeId, NodeType, NULL_NODE } from "../../dom/dom.cp";
import { NULL_BOX_ID } from "../box_builder.cp";
import { MoliLayoutTree, LayoutRect, NULL_BOX } from "../layout_model.cp";
import {
    NULL_TAFFY_NODE,
    GridPctItemRecord,
    TaffyDriverCtx,
    td_eqlIgnoreCaseAscii,
    td_getComputedValues,
    td_isWhitespaceOnly,
    td_measureLeafText,
    td_nodeIsCollapsibleWs,
    td_getNodeWritingMode,
    td_setStylePreservingTracks,
    td_shiftSubtreeXY,
    td_applyGridBaselineAlignmentScoped,
} from "./ctx_measure.cp";

/// Recursively finds the vertical distance from `box_id`'s top border edge to the first
/// in-flow line box baseline inside `box_id` (CSS 2.1 §17.5.3).
fn td_findFirstInFlowBaselineOffset(ctx: *TaffyDriverCtx, box_id: u32, depth: usize): f32? {
    if (depth > 32 || box_id == NULL_BOX_ID || @as(usize, box_id) >= ctx.box_tree.nodes.items.len) return null;
    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    if (node.style.out_of_flow || node.style.display == .None) return null;
    const tid = ctx.box_to_taffy.items[@as(usize, box_id)];
    if (tid == NULL_TAFFY_NODE) return null;
    const lay = ctx.taffy_tree.layout(tid) catch return null;

    if (node.kind == .Text || node.kind == .GeneratedContent) {
        if (node.kind == .Text && td_isWhitespaceOnly(node.text_slice) && td_nodeIsCollapsibleWs(ctx, node)) {
            return null;
        }
        const bl = ctx.box_baseline.items[@as(usize, box_id)];
        if (bl >= 0.0 && std.math.isFinite(bl)) return bl;
        return lay.size.height;
    }

    if (node.kind == .Replaced) {
        if (td_eqlIgnoreCaseAscii(node.tag_name, "button")) {
            const m = td_measureLeafText(ctx, node.dom_node, node, " ", null);
            const text_h = if (m.line_count > 0 && m.height > 0.0) m.height else node.style.font_size;
            const text_bl = if (m.line_count > 0 && m.first_baseline > 0.0) m.first_baseline else text_h * 0.8;
            const top = @max(0.0, (lay.size.height - text_h) * 0.5);
            return top + text_bl;
        }
        return lay.size.height;
    }

    // CSS Grid §11.5: For grid containers, if any first-row item participates in
    // baseline alignment (without vertical auto margins), use its baseline rather
    // than blindly taking the first in-flow DOM child (which may be `align-self: end`).
    // Otherwise fall back to the first in-flow item in the grid, synthesizing the
    // border-box bottom edge for orthogonal or empty items.
    if (node.style.display.isGridContainer()) {
        const grid_st_opt = ctx.taffy_tree.style(tid) catch null;
        const is_col_flow = if (gs := grid_st_opt) gs.grid_auto_flow.isColumn() else false;
        let row1_end: f32? = null;
        let fallback_offset: f32? = null;
        let g_child = node.first_child;
        while (g_child != NULL_BOX_ID && @as(usize, g_child) < ctx.box_tree.nodes.items.len) {
            const c_node = &ctx.box_tree.nodes.items[@as(usize, g_child)];
            if (!c_node.style.out_of_flow && c_node.style.display != .None) {
                const c_tid = ctx.box_to_taffy.items[@as(usize, g_child)];
                if (c_tid != NULL_TAFFY_NODE) {
                    const c_lay_opt = ctx.taffy_tree.layout(c_tid) catch null;
                    const c_st_opt = ctx.taffy_tree.style(c_tid) catch null;
                    if (c_lay := c_lay_opt) {
                        const c_dom = if (c_node.dom_node != NULL_NODE) c_node.dom_node else c_node.owner_dom_node;
                        const c_wm = td_getNodeWritingMode(ctx, c_dom);
                        const c_is_orth = (c_wm == .VerticalLr || c_wm == .VerticalRl);

                        const real_bl_opt: f32? = if (!c_is_orth && c_node.kind != .Replaced)
                            td_findFirstInFlowBaselineOffset(ctx, g_child, depth + 1)
                        else
                            null;
                        const c_bl: f32 = real_bl_opt ?? c_lay.size.height;
                        let offset_y: f32 = c_lay.location.y + c_bl;
                        if (@as(usize, g_child) < ctx.box_va_shift.items.len) {
                            offset_y -= ctx.box_va_shift.items[@as(usize, g_child)];
                        }
                        const rw_tid = ctx.box_row_wrapper.items[@as(usize, g_child)];
                        if (rw_tid != NULL_TAFFY_NODE) {
                            if (rw_lay := ctx.taffy_tree.layout(rw_tid) catch null) {
                                offset_y += rw_lay.location.y;
                            }
                        }
                        if (fallback_offset == null) {
                            if (rbl := real_bl_opt) {
                                * = rbl;
                                fallback_offset = offset_y;
                            }
                        }

                        if (c_st := c_st_opt) {
                            let in_first_row = true;
                            if (c_st.grid_row.start.kind == .Line && c_st.grid_row.start.value > 1) {
                                in_first_row = false;
                            } else if (!is_col_flow) {
                                const c_bottom = c_lay.location.y + c_lay.size.height + c_lay.margin.bottom;
                                if (r1 := row1_end) {
                                    if (c_st.grid_row.start.kind == .Line && c_st.grid_row.start.value == 1) {
                                        if (c_bottom > r1) row1_end = c_bottom;
                                    } else if (c_lay.location.y >= r1 - 0.5) {
                                        in_first_row = false;
                                    }
                                } else {
                                    row1_end = c_bottom;
                                }
                            }

                            if (in_first_row) {
                                const has_y_auto_margin = (c_st.margin.top.kind == .Auto || c_st.margin.bottom.kind == .Auto);
                                let is_baseline_item = (c_st.align_self == .Baseline);
                                if (c_st.align_self == .Auto) {
                                    if (gs := grid_st_opt) {
                                        if (ai := gs.align_items) {
                                            is_baseline_item = (ai == .Baseline);
                                        }
                                    }
                                }
                                if (is_baseline_item && !has_y_auto_margin) {
                                    return offset_y;
                                }
                            }
                        }
                    }
                }
            }
            g_child = c_node.next_sibling;
        }
        return fallback_offset;
    }

    let child_id = node.first_child;
    while (child_id != NULL_BOX_ID && @as(usize, child_id) < ctx.box_tree.nodes.items.len) {
        const c_node = &ctx.box_tree.nodes.items[@as(usize, child_id)];
        if (!c_node.style.out_of_flow && c_node.style.display != .None) {
            const c_tid = ctx.box_to_taffy.items[@as(usize, child_id)];
            if (c_tid != NULL_TAFFY_NODE) {
                if (c_bl := td_findFirstInFlowBaselineOffset(ctx, child_id, depth + 1)) {
                    const c_lay = ctx.taffy_tree.layout(c_tid) catch {
                        child_id = c_node.next_sibling;
                        continue;
                    };
                    let offset_y: f32 = c_lay.location.y + c_bl;
                    if (@as(usize, child_id) < ctx.box_va_shift.items.len) {
                        offset_y -= ctx.box_va_shift.items[@as(usize, child_id)];
                    }
                    // If child was wrapped inside an IFC row wrapper, add the wrapper's y offset.
                    const rw_tid = ctx.box_row_wrapper.items[@as(usize, child_id)];
                    if (rw_tid != NULL_TAFFY_NODE) {
                        if (rw_lay := ctx.taffy_tree.layout(rw_tid) catch null) {
                            offset_y += rw_lay.location.y;
                        }
                    }
                    return offset_y;
                }
            }
        }
        child_id = c_node.next_sibling;
    }
    return null;
}

/// CSS 2.1 §17.5.3: Aligns `vertical-align: baseline` table cells within each row
/// by adding extra top padding to cells whose first-line baseline sits above the row baseline.
pub fn td_applyTableCellBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
    let changed = false;
    const total_boxes = ctx.box_tree.nodes.items.len;
    let bi: usize = 0;
    while (bi < total_boxes) : (bi += 1) {
        const row_node = &ctx.box_tree.nodes.items[bi];
        if (row_node.kind != .TableRow && row_node.style.display != .TableRow) continue;

        let cell_ids: [64]u32 = [NULL_BOX_ID; 64];
        let cell_bls: [64]f32 = [0.0; 64];
        let cell_count: usize = 0;
        let max_bl: f32 = 0.0;

        let cid = row_node.first_child;
        while (cid != NULL_BOX_ID && @as(usize, cid) < total_boxes && cell_count < 64) {
            const c_node = &ctx.box_tree.nodes.items[@as(usize, cid)];
            if ((c_node.kind == .TableCell || c_node.style.display == .TableCell) && !c_node.style.out_of_flow) {
                let is_baseline = (c_node.dom_node == NULL_NODE);
                if (cv := td_getComputedValues(ctx.styles, c_node.dom_node)) {
                    is_baseline = (cv.text_extra.vertical_align == .Baseline);
                }
                if (is_baseline) {
                    const c_tid = ctx.box_to_taffy.items[@as(usize, cid)];
                    if (c_tid != NULL_TAFFY_NODE) {
                        if (c_lay := ctx.taffy_tree.layout(c_tid) catch null) {
                            let bl_opt = td_findFirstInFlowBaselineOffset(ctx, cid, 0);
                            if (bl_opt == null) {
                                const c_st_check = ctx.taffy_tree.style(c_tid) catch null;
                                if (c_st_val := c_st_check) {
                                    if (c_st_val.size.height.kind == .Length) {
                                        const spec_h = @max(0.0, c_st_val.size.height.value);
                                        const content_h = if (c_st_val.box_sizing == .BorderBox)
                                            @max(0.0, spec_h - c_lay.border.top - c_lay.padding.top - c_lay.padding.bottom - c_lay.border.bottom)
                                        else
                                            spec_h;
                                        const max_content_bottom = @max(0.0, c_lay.size.height - c_lay.border.bottom - c_lay.padding.bottom);
                                        bl_opt = @min(c_lay.border.top + c_lay.padding.top + content_h, max_content_bottom);
                                    } else if (!c_st_val.size.height.isAuto()) {
                                        bl_opt = @max(0.0, c_lay.size.height - c_lay.border.bottom - c_lay.padding.bottom);
                                    } else {
                                        bl_opt = c_lay.border.top + c_lay.padding.top;
                                    }
                                } else {
                                    bl_opt = c_lay.border.top + c_lay.padding.top;
                                }
                            }
                            const bl = bl_opt ?? (c_lay.border.top + c_lay.padding.top);
                            cell_ids[cell_count] = cid;
                            cell_bls[cell_count] = bl;
                            if (bl > max_bl) max_bl = bl;
                            cell_count += 1;
                        }
                    }
                }
            }
            cid = c_node.next_sibling;
        }

        if (cell_count < 2) continue;
        let ci: usize = 0;
        while (ci < cell_count) : (ci += 1) {
            const extra = max_bl - cell_bls[ci];
            if (extra > 0.01 && std.math.isFinite(extra)) {
                const c_tid = ctx.box_to_taffy.items[@as(usize, cell_ids[ci])];
                const c_lay = ctx.taffy_tree.layout(c_tid) catch continue;
                const c_st = ctx.taffy_tree.style(c_tid) catch continue;
                let mut_st = c_st;
                mut_st.padding.top = taffy.LengthPercentage.length(c_lay.padding.top + extra);
                if (mut_st.box_sizing == .BorderBox && mut_st.size.height.kind == .Length) {
                    mut_st.size.height = taffy.Dimension.length(mut_st.size.height.value + extra);
                }
                td_setStylePreservingTracks(ctx, c_tid, mut_st)?;
                changed = true;
            }
        }
    }
    return changed;
}

fn td_containsIgnoreCaseAscii(hay: []const u8, needle: []const u8): bool {
    if (needle.len == 0) return true;
    if (hay.len < needle.len) return false;
    let i: usize = 0;
    while (i + needle.len <= hay.len) : (i += 1) {
        if (td_eqlIgnoreCaseAscii(hay[i..(i + needle.len)], needle)) return true;
    }
    return false;
}

fn td_findEdgeNonWhitespaceTextBox(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    box_id: u32,
    want_last: bool,
    depth: u32,
): u32 {
    if (depth >= 16 || !layout_tree.isValidBox(box_id)) return NULL_BOX_ID;
    let found: u32 = NULL_BOX_ID;
    let child = layout_tree.boxes.items[@as(usize, box_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(child) && guard < 4096) : (guard += 1) {
        const cb = &layout_tree.boxes.items[@as(usize, child)];
        const cdom = cb.dom_node;
        let is_non_ws_text = false;
        if (cdom != NULL_NODE && @as(usize, cdom) < ctx.doc.nodes.items.len) {
            const dn = &ctx.doc.nodes.items[@as(usize, cdom)];
            if (dn.node_type == .Text && !td_isWhitespaceOnly(dn.text_content)) {
                is_non_ws_text = true;
            }
        }
        let cand: u32 = NULL_BOX_ID;
        if (is_non_ws_text) {
            cand = child;
        } else if (cb.first_child != NULL_BOX_ID) {
            cand = td_findEdgeNonWhitespaceTextBox(ctx, layout_tree, child, want_last, depth + 1);
        }
        if (cand != NULL_BOX_ID) {
            if (!want_last) return cand;
            found = cand;
        }
        if (cb.next_sibling == child) break;
        child = cb.next_sibling;
    }
    return found;
}

fn td_textBoxHalfLeading(ctx: *const TaffyDriverCtx, dom_id: u32, fallback_dom: u32): f32 {
    let fsz: f32 = 16.0;
    let eff_lh: f32 = 16.0;
    let has_lh = false;
    if (dom_id != NULL_NODE) {
        if (cv := td_getComputedValues(ctx.styles, dom_id)) {
            if (std.math.isFinite(cv.inherited_font.font_size_px) && cv.inherited_font.font_size_px > 0.0) {
                fsz = cv.inherited_font.font_size_px;
            }
        }
    }
    const probe_dom = if (fallback_dom != NULL_NODE) fallback_dom else dom_id;
    if (probe_dom != NULL_NODE && @as(usize, probe_dom) < ctx.box_tree.dom_to_box.items.len) {
        const bidx = ctx.box_tree.dom_to_box.items[@as(usize, probe_dom)];
        if (bidx != NULL_BOX_ID && @as(usize, bidx) < ctx.box_tree.nodes.items.len) {
            const ps = ctx.box_tree.nodes.items[@as(usize, bidx)].style.parley_style;
            if (std.math.isFinite(ps.font_size) && ps.font_size > 0.0) {
                fsz = ps.font_size;
            }
            if (!ps.line_height_is_normal && std.math.isFinite(ps.line_height_px) && ps.line_height_px > 0.0) {
                eff_lh = ps.line_height_px;
                has_lh = true;
            }
        }
    }
    if (!has_lh) eff_lh = fsz;
    return @max(0.0, (eff_lh - fsz) * 0.5);
}

fn td_shiftFollowingSiblingsY(layout_tree: *MoliLayoutTree, box_id: u32, stop_at: u32, dy: f32) {
    if (dy == 0.0) return;
    let cur = box_id;
    let up_guard: u32 = 0;
    while (layout_tree.isValidBox(cur) && cur != stop_at && up_guard < 32) : (up_guard += 1) {
        let sib = layout_tree.boxes.items[@as(usize, cur)].next_sibling;
        let sguard: u32 = 0;
        while (layout_tree.isValidBox(sib) && sguard < 4096) : (sguard += 1) {
            if (!layout_tree.boxes.items[@as(usize, sib)].is_fixed) {
                td_shiftSubtreeXY(layout_tree, sib, 0.0, dy, 0);
            }
            const next = layout_tree.boxes.items[@as(usize, sib)].next_sibling;
            if (next == sib) break;
            sib = next;
        }
        const par = layout_tree.boxes.items[@as(usize, cur)].parent;
        if (par == cur) break;
        cur = par;
    }
}

fn td_shrinkBoxHeight(layout_tree: *MoliLayoutTree, box_id: u32, delta: f32) {
    if (delta <= 0.0 || !layout_tree.isValidBox(box_id)) return;
    let b = &layout_tree.boxes.items[@as(usize, box_id)];
    b.border_box.height = @max(0.0, b.border_box.height - delta);
    b.padding_box.height = @max(0.0, b.padding_box.height - delta);
    b.content_box.height = @max(0.0, b.content_box.height - delta);
}

/// Applies CSS Inline 3 `text-box-trim` (`trim-start` / `trim-end` / `trim-both`) by trimming
/// half-leading from the first/last non-whitespace text box inside the container, shifting
/// following siblings upward, and shrinking the container plus auto-height ancestors.
pub fn td_applyTextBoxTrim(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const total_boxes = ctx.box_tree.nodes.items.len;
    let bi: usize = 0;
    while (bi < total_boxes) : (bi += 1) {
        const node = &ctx.box_tree.nodes.items[bi];
        if (node.dom_node == NULL_NODE || node.style.out_of_flow) continue;
        const dom_idx: usize = @as(usize, node.dom_node);
        if (dom_idx >= ctx.grid_placements.len || dom_idx >= layout_tree.dom_to_box.items.len) continue;
        const tbt = ctx.grid_placements[dom_idx].text_box_trim;
        if (tbt == 0) continue;

        const container_id = layout_tree.dom_to_box.items[dom_idx];
        if (!layout_tree.isValidBox(container_id)) continue;

        const trim_start = (tbt == 1 || tbt == 3);
        const trim_end = (tbt == 2 || tbt == 3);
        let total_trim: f32 = 0.0;

        if (trim_start) {
            const first_tb = td_findEdgeNonWhitespaceTextBox(ctx, layout_tree, container_id, false, 0);
            if (layout_tree.isValidBox(first_tb)) {
                const fdom = layout_tree.boxes.items[@as(usize, first_tb)].dom_node;
                const d_top = td_textBoxHalfLeading(ctx, fdom, node.dom_node);
                if (d_top > 0.0) {
                    td_shrinkBoxHeight(layout_tree, first_tb, d_top);
                    td_shiftFollowingSiblingsY(layout_tree, first_tb, container_id, 0.0 - d_top);
                    total_trim += d_top;
                }
            }
        }
        if (trim_end) {
            const last_tb = td_findEdgeNonWhitespaceTextBox(ctx, layout_tree, container_id, true, 0);
            if (layout_tree.isValidBox(last_tb)) {
                const ldom = layout_tree.boxes.items[@as(usize, last_tb)].dom_node;
                const d_bot = td_textBoxHalfLeading(ctx, ldom, node.dom_node);
                if (d_bot > 0.0) {
                    td_shrinkBoxHeight(layout_tree, last_tb, d_bot);
                    td_shiftFollowingSiblingsY(layout_tree, last_tb, container_id, 0.0 - d_bot);
                    total_trim += d_bot;
                }
            }
        }

        if (total_trim > 0.0) {
            let cur = container_id;
            let anc_guard: u32 = 0;
            while (layout_tree.isValidBox(cur) && anc_guard < 32) : (anc_guard += 1) {
                const cdom = layout_tree.boxes.items[@as(usize, cur)].dom_node;
                let is_auto_h = true;
                if (cdom != NULL_NODE) {
                    if (cv := td_getComputedValues(ctx.styles, cdom)) {
                        is_auto_h = (cv.box.height.kind == .Auto);
                    }
                }
                if (!is_auto_h) break;
                td_shrinkBoxHeight(layout_tree, cur, total_trim);
                td_shiftFollowingSiblingsY(layout_tree, cur, NULL_BOX_ID, 0.0 - total_trim);
                const par = layout_tree.boxes.items[@as(usize, cur)].parent;
                if (par == cur || !layout_tree.isValidBox(par)) break;
                cur = par;
            }
        }
    }
}

/// Applies CSS 2.1 §17.5.3 `vertical-align` (`middle`/`bottom`, defaulting HTML `<td>`/`<th>`
/// single-cell rows to `middle`) and `text-align` (`center`/`right`/`end`/RTL `start`) to the
/// in-flow inline children of a `table-cell` inside its content box without altering the cell's
/// own border/padding/content box geometry.
pub fn td_applyTableCellContentAlignment(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const total_boxes = ctx.box_tree.nodes.items.len;
    let bi: usize = 0;
    while (bi < total_boxes) : (bi += 1) {
        const node = &ctx.box_tree.nodes.items[bi];
        if ((node.kind != .TableCell && node.style.display != .TableCell) || node.style.out_of_flow) continue;
        if (node.dom_node == NULL_NODE) continue;
        if (td_getNodeWritingMode(ctx, node.dom_node) != .HorizontalTb) continue;

        const dom_idx: usize = @as(usize, node.dom_node);
        if (dom_idx >= layout_tree.dom_to_box.items.len) continue;
        const cell_lbox_id = layout_tree.dom_to_box.items[dom_idx];
        if (!layout_tree.isValidBox(cell_lbox_id)) continue;

        const cell_cb = layout_tree.boxes.items[@as(usize, cell_lbox_id)].content_box;
        if (cell_cb.width <= 0.0 || cell_cb.height <= 0.0) continue;

        let va_kind: stylo.VerticalAlignKind = .Baseline;
        let cell_ta: stylo.TextAlignKind = .Start;
        let dir_rtl: bool = false;
        if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
            va_kind = cv.text_extra.vertical_align;
            cell_ta = cv.inherited_text.text_align;
            dir_rtl = (cv.inherited_box.direction == .Rtl);
        }

        // Because `cascade.cp` leaves `td`/`th` at the default `.Baseline` rather than the
        // HTML UA default `middle`, treat single-cell rows without explicit `vertical-align: baseline`
        // as `middle`. Multi-cell `.Baseline` rows are already handled by `td_applyTableCellBaselineAlignment`.
        if (va_kind == .Baseline
            && (td_eqlIgnoreCaseAscii(node.tag_name, "td") || td_eqlIgnoreCaseAscii(node.tag_name, "th")))
        {
            let row_cell_count: u32 = 0;
            if (node.parent != NULL_BOX_ID && @as(usize, node.parent) < total_boxes) {
                const pnode = &ctx.box_tree.nodes.items[@as(usize, node.parent)];
                if (pnode.kind == .TableRow || pnode.style.display == .TableRow) {
                    let sib_id = pnode.first_child;
                    let sguard: u32 = 0;
                    while (sib_id != NULL_BOX_ID && @as(usize, sib_id) < total_boxes && sguard < 1024) : (sguard += 1) {
                        const snode = &ctx.box_tree.nodes.items[@as(usize, sib_id)];
                        if ((snode.kind == .TableCell || snode.style.display == .TableCell) && !snode.style.out_of_flow) {
                            row_cell_count += 1;
                        }
                        if (snode.next_sibling == sib_id) break;
                        sib_id = snode.next_sibling;
                    }
                }
            }
            let explicit_baseline = false;
            if (dom_idx < ctx.doc.nodes.items.len) {
                const dnd = &ctx.doc.nodes.items[dom_idx];
                if (dnd.inline_style.len > 0 && td_containsIgnoreCaseAscii(dnd.inline_style, "baseline")) {
                    explicit_baseline = true;
                }
            }
            if (row_cell_count == 1 && !explicit_baseline) {
                va_kind = .Middle;
            }
        }

        const is_align_center = (cell_ta == .Center);
        const is_align_right = (cell_ta == .Right) || (cell_ta == .Start && dir_rtl) || (cell_ta == .End && !dir_rtl);
        const want_h = (is_align_center || is_align_right);
        const want_v = (va_kind == .Middle || va_kind == .Bottom);
        if (!want_h && !want_v) continue;

        let min_x: f32 = std.math.inf(f32);
        let max_r: f32 = 0.0 - std.math.inf(f32);
        let min_y: f32 = std.math.inf(f32);
        let max_b: f32 = 0.0 - std.math.inf(f32);
        let inflow_count: u32 = 0;
        let all_inline: bool = true;

        let cid = layout_tree.boxes.items[@as(usize, cell_lbox_id)].first_child;
        let cguard: u32 = 0;
        while (layout_tree.isValidBox(cid) && cguard < 4096) : (cguard += 1) {
            const cb = &layout_tree.boxes.items[@as(usize, cid)];
            if (!cb.is_out_of_flow && !cb.is_fixed) {
                if (cb.kind != .TextRun && cb.kind != .Inline) {
                    all_inline = false;
                }
                const r = cb.border_box;
                if (r.width > 0.0 || r.height > 0.0) {
                    if (r.x < min_x) min_x = r.x;
                    if (r.x + r.width > max_r) max_r = r.x + r.width;
                    if (r.y < min_y) min_y = r.y;
                    if (r.y + r.height > max_b) max_b = r.y + r.height;
                    inflow_count += 1;
                }
            }
            if (cb.next_sibling == cid) break;
            cid = cb.next_sibling;
        }
        if (inflow_count == 0) continue;

        const span_w = max_r - min_x;
        const span_h = max_b - min_y;
        let dx: f32 = 0.0;
        let dy: f32 = 0.0;

        if (want_v && span_h > 0.0 && span_h < cell_cb.height) {
            const target_y = if (va_kind == .Middle)
                (cell_cb.y + (cell_cb.height - span_h) * 0.5)
            else
                (cell_cb.y + (cell_cb.height - span_h));
            dy = target_y - min_y;
        }
        if (want_h && all_inline && span_w > 0.0 && span_w < cell_cb.width) {
            const target_x = if (is_align_center)
                (cell_cb.x + (cell_cb.width - span_w) * 0.5)
            else
                (cell_cb.x + (cell_cb.width - span_w));
            dx = target_x - min_x;
        }
        if ((@abs(dx) <= 0.01 && @abs(dy) <= 0.01) || !std.math.isFinite(dx) || !std.math.isFinite(dy)) continue;

        cid = layout_tree.boxes.items[@as(usize, cell_lbox_id)].first_child;
        cguard = 0;
        while (layout_tree.isValidBox(cid) && cguard < 4096) : (cguard += 1) {
            const is_oof = layout_tree.boxes.items[@as(usize, cid)].is_out_of_flow;
            const is_fx = layout_tree.boxes.items[@as(usize, cid)].is_fixed;
            const next_cid = layout_tree.boxes.items[@as(usize, cid)].next_sibling;
            if (!is_oof && !is_fx) {
                td_shiftSubtreeXY(layout_tree, cid, dx, dy, 0);
            }
            if (next_cid == cid) break;
            cid = next_cid;
        }
    }
}

/// CSS 2.1 §10.8.1: The baseline of an `inline-block` with no in-flow line boxes (e.g. only
/// empty block descendants) is its bottom margin edge. Taffy's flex baseline calculation can
/// instead report the top of the first empty child block (0.0), shifting the inline-block down
/// by the parent strut's ascent. Align it with the baseline by placing its bottom margin edge
/// at the strut baseline (`align_self: FlexEnd` with strut descent as bottom margin adjustment).
pub fn td_applyEmptyInlineBlockBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
    let changed = false;
    const total_boxes = ctx.box_tree.nodes.items.len;
    let bi: usize = 0;
    while (bi < total_boxes) : (bi += 1) {
        const p_node = &ctx.box_tree.nodes.items[bi];
        if (!p_node.establishes_ifc) continue;
        if (bi >= ctx.box_to_taffy.items.len) continue;
        const p_tid = ctx.box_to_taffy.items[bi];
        if (p_tid == NULL_TAFFY_NODE) continue;
        const p_st = ctx.taffy_tree.style(p_tid) catch continue;
        if (p_st.display != .Flex || p_st.flex_direction != .Row || p_st.align_items != .Baseline) continue;

        let p_strut_descent: f32 = 0.0;
        let have_strut = false;
        const p_zero_lh = !p_node.style.parley_style.line_height_is_normal && p_node.style.parley_style.line_height_px == 0.0;
        if (!p_zero_lh && !ctx.doc.in_quirks_mode) {
            const p_strut = td_measureLeafText(ctx, p_node.dom_node, p_node, " ", null);
            if (p_strut.line_count > 0 && p_strut.height > 0.0 && p_strut.first_baseline > 0.0) {
                have_strut = true;
                p_strut_descent = if (p_strut.height > p_strut.first_baseline) p_strut.height - p_strut.first_baseline else 0.0;
            }
        }
        if (!have_strut) continue;

        let cid = p_node.first_child;
        while (cid != NULL_BOX_ID && @as(usize, cid) < total_boxes) {
            const c_idx: usize = @as(usize, cid);
            const c_node = &ctx.box_tree.nodes.items[c_idx];
            if (c_node.style.display == .InlineBlock && c_node.kind != .Replaced && !c_node.style.out_of_flow && c_node.first_child != NULL_BOX_ID) {
                let va_is_baseline = true;
                if (c_node.dom_node != NULL_NODE) {
                    if (cv := td_getComputedValues(ctx.styles, c_node.dom_node)) {
                        va_is_baseline = (cv.text_extra.vertical_align == .Baseline);
                    }
                }
                if (va_is_baseline && c_idx < ctx.box_to_taffy.items.len) {
                    const c_tid = ctx.box_to_taffy.items[c_idx];
                    if (c_tid != NULL_TAFFY_NODE) {
                        if (c_lay := ctx.taffy_tree.layout(c_tid) catch null) {
                            if (c_st := ctx.taffy_tree.style(c_tid) catch null) {
                                const is_auto_align = (c_st.align_self == .Auto);
                                if (c_st.display == .Block && is_auto_align && c_lay.location.y > 0.01) {
                                    if (td_findFirstInFlowBaselineOffset(ctx, cid, 0) == null) {
                                        let mut_st = c_st;
                                        mut_st.align_self = .FlexEnd;
                                        const cur_mb = mut_st.margin.bottom.resolveOrZero(0.0);
                                        mut_st.margin.bottom = taffy.LengthPercentageAuto.length(cur_mb + p_strut_descent);
                                        td_setStylePreservingTracks(ctx, c_tid, mut_st)?;
                                        changed = true;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            cid = c_node.next_sibling;
        }
    }
    return changed;
}

/// CSS 2.1 §17.5.3: The baseline of an `inline-table` is the baseline of the first row of the table
/// (or the bottom margin edge if the table has no rows). Adjusts `margin.top`/`margin.bottom` and
/// `box_va_shift` after Pass 1 once the table's laid-out height and first-row baseline are known.
pub fn td_applyInlineTableBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
    let changed = false;
    const total_boxes = ctx.box_tree.nodes.items.len;
    let bi: usize = 0;
    while (bi < total_boxes) : (bi += 1) {
        const p_node = &ctx.box_tree.nodes.items[bi];
        if (!p_node.establishes_ifc) continue;
        if (bi >= ctx.box_to_taffy.items.len) continue;
        const p_tid = ctx.box_to_taffy.items[bi];
        if (p_tid == NULL_TAFFY_NODE) continue;
        const p_st = ctx.taffy_tree.style(p_tid) catch continue;
        if (p_st.display != .Flex || p_st.flex_direction != .Row || p_st.align_items != .Baseline) continue;

        const p_dom_bl = if (p_node.dom_node != NULL_NODE) p_node.dom_node else p_node.owner_dom_node;
        const p_wm_bl = td_getNodeWritingMode(ctx, p_dom_bl);
        if (p_wm_bl == .HorizontalTb) {
            let orth_tids: [64]taffy.NodeId = [@as(taffy.NodeId, NULL_TAFFY_NODE); 64];
            let orth_idxs: [64]usize = [0; 64];
            let orth_metrics: [64]f32 = [0.0; 64];
            let orth_orig_mt: [64]f32 = [0.0; 64];
            let orth_orig_mb: [64]f32 = [0.0; 64];
            let orth_cnt: usize = 0;
            let has_orth_ib = false;
            let all_ib_only = true;
            let max_orth_m: f32 = -1.0e9;

            let ocid = p_node.first_child;
            while (ocid != NULL_BOX_ID && @as(usize, ocid) < total_boxes && orth_cnt < 64) {
                const oc_idx: usize = @as(usize, ocid);
                const oc_node = &ctx.box_tree.nodes.items[oc_idx];
                if (!oc_node.style.out_of_flow && oc_node.style.display != .None && oc_idx < ctx.box_to_taffy.items.len) {
                    const oc_tid = ctx.box_to_taffy.items[oc_idx];
                    if (oc_tid != NULL_TAFFY_NODE) {
                        let oc_va_bl = true;
                        if (oc_node.dom_node != NULL_NODE) {
                            if (ocv := td_getComputedValues(ctx.styles, oc_node.dom_node)) {
                                oc_va_bl = (ocv.text_extra.vertical_align == .Baseline);
                            }
                        }
                        const oc_dom = if (oc_node.dom_node != NULL_NODE) oc_node.dom_node else oc_node.owner_dom_node;
                        const oc_wm = td_getNodeWritingMode(ctx, oc_dom);
                        const oc_is_vert = (oc_wm == .VerticalLr || oc_wm == .VerticalRl);
                        if (oc_va_bl && oc_node.style.display == .InlineBlock) {
                            if (oc_is_vert) has_orth_ib = true;
                            if (oc_lay := ctx.taffy_tree.layout(oc_tid) catch null) {
                                if (oc_st := ctx.taffy_tree.style(oc_tid) catch null) {
                                    if (!oc_st.margin.top.isAuto() && !oc_st.margin.bottom.isAuto() && oc_st.align_self == .Auto) {
                                        let orig_mt: f32 = oc_lay.margin.top;
                                        let orig_mb: f32 = oc_lay.margin.bottom;
                                        let om: f32 = 0.0;
                                        if (oc_is_vert) {
                                            om = orig_mt + oc_lay.size.height + orig_mb;
                                        } else {
                                            const va_s = if (oc_idx < ctx.box_va_shift.items.len) ctx.box_va_shift.items[oc_idx] else 0.0;
                                            orig_mt -= va_s;
                                            orig_mb += va_s;
                                            let bl_from_top: f32 = oc_lay.size.height + orig_mb;
                                            if (oc_idx < ctx.box_baseline.items.len && ctx.box_baseline.items[oc_idx] >= 0.0) {
                                                bl_from_top = ctx.box_baseline.items[oc_idx];
                                            } else if (oc_node.style.overflow_x == .Visible && oc_node.style.overflow_y == .Visible) {
                                                if (rec_bl := td_findLastInFlowBaselineOffset(ctx, @as(u32, oc_idx), 0)) {
                                                    bl_from_top = rec_bl;
                                                }
                                            }
                                            om = orig_mt + bl_from_top;
                                        }
                                        orth_tids[orth_cnt] = oc_tid;
                                        orth_idxs[orth_cnt] = oc_idx;
                                        orth_metrics[orth_cnt] = om;
                                        orth_orig_mt[orth_cnt] = orig_mt;
                                        orth_orig_mb[orth_cnt] = orig_mb;
                                        if (om > max_orth_m) max_orth_m = om;
                                        orth_cnt += 1;
                                    }
                                }
                            }
                        } else if (oc_va_bl && oc_node.kind != .Text) {
                            all_ib_only = false;
                        } else if (oc_node.kind == .Text && !(td_isWhitespaceOnly(oc_node.text_slice) && td_nodeIsCollapsibleWs(ctx, oc_node))) {
                            all_ib_only = false;
                        }
                    }
                }
                ocid = oc_node.next_sibling;
            }
            if (has_orth_ib && all_ib_only && orth_cnt >= 2) {
                let oi: usize = 0;
                while (oi < orth_cnt) : (oi += 1) {
                    const shim = max_orth_m - orth_metrics[oi];
                    if (cst := ctx.taffy_tree.style(orth_tids[oi]) catch null) {
                        let mut_st = cst;
                        mut_st.align_self = .FlexStart;
                        if (shim > 0.01 && std.math.isFinite(shim)) {
                            mut_st.margin.top = taffy.LengthPercentageAuto.length(orth_orig_mt[oi] + shim);
                        } else {
                            mut_st.margin.top = taffy.LengthPercentageAuto.length(orth_orig_mt[oi]);
                        }
                        mut_st.margin.bottom = taffy.LengthPercentageAuto.length(orth_orig_mb[oi]);
                        if (orth_idxs[oi] < ctx.box_va_shift.items.len) {
                            ctx.box_va_shift.items[orth_idxs[oi]] = 0.0;
                        }
                        td_setStylePreservingTracks(ctx, orth_tids[oi], mut_st)?;
                        changed = true;
                    }
                }
                continue;
            }
        }

        let cid = p_node.first_child;
        while (cid != NULL_BOX_ID && @as(usize, cid) < total_boxes) {
            const c_idx: usize = @as(usize, cid);
            const c_node = &ctx.box_tree.nodes.items[c_idx];
            if (c_node.style.display == .InlineTable && c_node.kind == .Table && !c_node.style.out_of_flow) {
                let va_is_baseline = true;
                if (c_node.dom_node != NULL_NODE) {
                    if (cv := td_getComputedValues(ctx.styles, c_node.dom_node)) {
                        va_is_baseline = (cv.text_extra.vertical_align == .Baseline);
                    }
                }
                if (va_is_baseline && c_idx < ctx.box_to_taffy.items.len) {
                    const c_tid = ctx.box_to_taffy.items[c_idx];
                    if (c_tid != NULL_TAFFY_NODE) {
                        if (c_lay := ctx.taffy_tree.layout(c_tid) catch null) {
                            if (c_st := ctx.taffy_tree.style(c_tid) catch null) {
                                // Locate first visual TableRow (thead -> tbody/direct tr -> tfoot) and its y offset.
                                let first_row: u32 = NULL_BOX_ID;
                                let first_row_y: f32 = 0.0;
                                let pass: u8 = 0;
                                while (pass < 3 && first_row == NULL_BOX_ID) : (pass += 1) {
                                    let tc = c_node.first_child;
                                    while (tc != NULL_BOX_ID && @as(usize, tc) < total_boxes) {
                                        const tn = &ctx.box_tree.nodes.items[@as(usize, tc)];
                                        if (tn.style.display != .None && !tn.style.out_of_flow && tn.style.display != .TableCaption) {
                                            const is_head = tn.style.display == .TableHeaderGroup;
                                            const is_foot = tn.style.display == .TableFooterGroup;
                                            const is_grp = is_head || is_foot || tn.style.display == .TableRowGroup;
                                            const match_p = (pass == 0 && is_head) || (pass == 1 && !is_head && !is_foot) || (pass == 2 && is_foot);
                                            if (match_p) {
                                                if (is_grp) {
                                                    let grp_y: f32 = 0.0;
                                                    const g_tid = ctx.box_to_taffy.items[@as(usize, tc)];
                                                    if (g_tid != NULL_TAFFY_NODE) {
                                                        if (g_lay := ctx.taffy_tree.layout(g_tid) catch null) {
                                                            grp_y = g_lay.location.y;
                                                        }
                                                    }
                                                    let rc = tn.first_child;
                                                    while (rc != NULL_BOX_ID && @as(usize, rc) < total_boxes) {
                                                        const rn = &ctx.box_tree.nodes.items[@as(usize, rc)];
                                                        if (rn.style.display != .None && !rn.style.out_of_flow && (rn.kind == .TableRow || rn.style.display == .TableRow)) {
                                                            first_row = rc;
                                                            const r_tid = ctx.box_to_taffy.items[@as(usize, rc)];
                                                            if (r_tid != NULL_TAFFY_NODE) {
                                                                if (r_lay := ctx.taffy_tree.layout(r_tid) catch null) {
                                                                    first_row_y = grp_y + r_lay.location.y;
                                                                }
                                                            }
                                                            break;
                                                        }
                                                        rc = rn.next_sibling;
                                                    }
                                                } else if (tn.kind == .TableRow || tn.style.display == .TableRow) {
                                                    first_row = tc;
                                                    const r_tid = ctx.box_to_taffy.items[@as(usize, tc)];
                                                    if (r_tid != NULL_TAFFY_NODE) {
                                                        if (r_lay := ctx.taffy_tree.layout(r_tid) catch null) {
                                                            first_row_y = r_lay.location.y;
                                                        }
                                                    }
                                                }
                                                if (first_row != NULL_BOX_ID) break;
                                            }
                                        }
                                        tc = tn.next_sibling;
                                    }
                                }

                                // CSS 2.1 §17.5.3: When an `inline-table` has no rows/cells, its baseline is its
                                // bottom margin edge (`final_exact_descent = 0.0`), so reconcile any pre-Pass-1 strut shift.
                                let final_exact_descent: f32 = 0.0;
                                if (first_row != NULL_BOX_ID) {
                                    let row_bl: f32 = 0.0;
                                    let found_cell = false;
                                    const fr_node = &ctx.box_tree.nodes.items[@as(usize, first_row)];
                                    let cell_id = fr_node.first_child;
                                    while (cell_id != NULL_BOX_ID && @as(usize, cell_id) < total_boxes) {
                                        const cn = &ctx.box_tree.nodes.items[@as(usize, cell_id)];
                                        if ((cn.kind == .TableCell || cn.style.display == .TableCell) && !cn.style.out_of_flow) {
                                            const cell_tid = ctx.box_to_taffy.items[@as(usize, cell_id)];
                                            if (cell_tid != NULL_TAFFY_NODE) {
                                                if (cell_lay := ctx.taffy_tree.layout(cell_tid) catch null) {
                                                    const bl_opt = td_findFirstInFlowBaselineOffset(ctx, cell_id, 0);
                                                    let eff_cell_h = cell_lay.size.height;
                                                    if (bl_opt == null && eff_cell_h <= 0.0 && c_lay.size.height > 0.0 && fr_node.next_sibling == NULL_BOX_ID) {
                                                        eff_cell_h = @max(0.0, c_lay.size.height - c_lay.border.top - c_lay.border.bottom - c_lay.padding.top - c_lay.padding.bottom);
                                                    }
                                                    const cell_bl = bl_opt ?? @max(0.0, eff_cell_h - cell_lay.border.bottom - cell_lay.padding.bottom);
                                                    const cell_y_bl = cell_lay.location.y + cell_bl;
                                                    if (!found_cell || cell_y_bl > row_bl) {
                                                        row_bl = cell_y_bl;
                                                        found_cell = true;
                                                    }
                                                }
                                            }
                                        }
                                        cell_id = cn.next_sibling;
                                    }
                                    if (found_cell) {
                                        final_exact_descent = @max(0.0, c_lay.size.height - (first_row_y + row_bl));
                                    }
                                }
                                const old_va = if (c_idx < ctx.box_va_shift.items.len) ctx.box_va_shift.items[c_idx] else 0.0;
                                const old_descent = 0.0 - old_va;
                                const delta = final_exact_descent - old_descent;
                                if (@abs(delta) > 0.01 && std.math.isFinite(delta)) {
                                    let mut_st = c_st;
                                    const cur_mt = mut_st.margin.top.resolveOrZero(0.0);
                                    const cur_mb = mut_st.margin.bottom.resolveOrZero(0.0);
                                    mut_st.margin.top = taffy.LengthPercentageAuto.length(cur_mt - delta);
                                    mut_st.margin.bottom = taffy.LengthPercentageAuto.length(cur_mb + delta);
                                    td_setStylePreservingTracks(ctx, c_tid, mut_st)?;
                                    if (c_idx < ctx.box_va_shift.items.len) {
                                        ctx.box_va_shift.items[c_idx] = 0.0 - final_exact_descent;
                                    }
                                    changed = true;
                                }
                            }
                        }
                    }
                }
            }
            cid = c_node.next_sibling;
        }
    }
    return changed;
}

/// CSS 2.1 §17.4: When a `table` has an explicit `height` and one or more in-flow `caption`
/// children, the specified `height` applies to the table box excluding the caption(s), so the
/// table wrapper box height must include the laid-out caption height(s).
pub fn td_applyTableCaptionHeight(ctx: *TaffyDriverCtx): bool! {
    let changed = false;
    const total_boxes = ctx.box_tree.nodes.items.len;
    let bi: usize = 0;
    while (bi < total_boxes) : (bi += 1) {
        const node = &ctx.box_tree.nodes.items[bi];
        if (node.kind != .Table) continue;
        if (bi >= ctx.box_to_taffy.items.len) continue;
        const tid = ctx.box_to_taffy.items[bi];
        if (tid == NULL_TAFFY_NODE) continue;
        const t_st = ctx.taffy_tree.style(tid) catch continue;
        if (t_st.size.height.kind != .Length || !std.math.isFinite(t_st.size.height.value) || t_st.size.height.value <= 0.0) continue;

        let cap_total_h: f32 = 0.0;
        let cid = node.first_child;
        while (cid != NULL_BOX_ID && @as(usize, cid) < total_boxes) {
            const cn = &ctx.box_tree.nodes.items[@as(usize, cid)];
            if (cn.style.display == .TableCaption && !cn.style.out_of_flow) {
                const c_tid = ctx.box_to_taffy.items[@as(usize, cid)];
                if (c_tid != NULL_TAFFY_NODE) {
                    if (c_lay := ctx.taffy_tree.layout(c_tid) catch null) {
                        const cm_t = c_lay.margin.top;
                        const cm_b = c_lay.margin.bottom;
                        cap_total_h += c_lay.size.height + cm_t + cm_b;
                    }
                }
            }
            cid = cn.next_sibling;
        }
        if (cap_total_h > 0.01 && std.math.isFinite(cap_total_h)) {
            let mut_st = t_st;
            mut_st.size.height = taffy.Dimension.length(t_st.size.height.value + cap_total_h);
            td_setStylePreservingTracks(ctx, tid, mut_st)?;
            changed = true;
        }
    }
    return changed;
}

/// Recursively finds the vertical distance from `box_id`'s top border edge to the last
/// in-flow line box baseline inside `box_id` (CSS Align 3 §9.1).
fn td_findLastInFlowBaselineOffset(ctx: *TaffyDriverCtx, box_id: u32, depth: usize): f32? {
    if (depth > 32 || box_id == NULL_BOX_ID || @as(usize, box_id) >= ctx.box_tree.nodes.items.len) return null;
    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    if (node.style.out_of_flow || node.style.display == .None) return null;
    const tid = ctx.box_to_taffy.items[@as(usize, box_id)];
    if (tid == NULL_TAFFY_NODE) return null;
    const lay = ctx.taffy_tree.layout(tid) catch return null;

    if (node.kind == .Text || node.kind == .GeneratedContent) {
        if (node.kind == .Text && td_isWhitespaceOnly(node.text_slice) && td_nodeIsCollapsibleWs(ctx, node)) {
            return null;
        }
        const bl = ctx.box_baseline.items[@as(usize, box_id)];
        if (bl >= 0.0 && std.math.isFinite(bl)) return bl;
        return lay.size.height;
    }

    if (node.kind == .Replaced) {
        if (td_eqlIgnoreCaseAscii(node.tag_name, "button")) {
            const m = td_measureLeafText(ctx, node.dom_node, node, " ", null);
            const text_h = if (m.line_count > 0 && m.height > 0.0) m.height else node.style.font_size;
            const text_bl = if (m.line_count > 0 && m.first_baseline > 0.0) m.first_baseline else text_h * 0.8;
            const top = @max(0.0, (lay.size.height - text_h) * 0.5);
            return top + text_bl;
        }
        return lay.size.height;
    }

    let last_bl: f32? = null;
    let child_id = node.first_child;
    while (child_id != NULL_BOX_ID && @as(usize, child_id) < ctx.box_tree.nodes.items.len) {
        const c_node = &ctx.box_tree.nodes.items[@as(usize, child_id)];
        if (!c_node.style.out_of_flow && c_node.style.display != .None) {
            const c_tid = ctx.box_to_taffy.items[@as(usize, child_id)];
            if (c_tid != NULL_TAFFY_NODE) {
                if (c_bl := td_findLastInFlowBaselineOffset(ctx, child_id, depth + 1)) {
                    if (c_lay := ctx.taffy_tree.layout(c_tid) catch null) {
                        let offset_y: f32 = c_lay.location.y + c_bl;
                        if (@as(usize, child_id) < ctx.box_va_shift.items.len) {
                            offset_y -= ctx.box_va_shift.items[@as(usize, child_id)];
                        }
                        const rw_tid = ctx.box_row_wrapper.items[@as(usize, child_id)];
                        if (rw_tid != NULL_TAFFY_NODE) {
                            if (rw_lay := ctx.taffy_tree.layout(rw_tid) catch null) {
                                offset_y += rw_lay.location.y;
                            }
                        }
                        last_bl = offset_y;
                    }
                }
            }
        }
        child_id = c_node.next_sibling;
    }
    return last_bl;
}

/// Returns true when a deferred grid percentage-height record can be resolved directly on the
/// post-layout box geometry without writing a fixed height back into style and triggering a
/// Pass-2 relayout (which would feed the resolved percentage back into `auto` row track sizing).
pub fn td_isPostLayoutGridPctHeightOnly(ctx: *TaffyDriverCtx, rec: GridPctItemRecord): bool {
    if (rec.tid == NULL_TAFFY_NODE) return false;
    if (rec.pct_h == null && rec.calc_h == null) return false;
    if (rec.pct_w != null || rec.calc_w != null
        || rec.pct_min_w != null || rec.calc_min_w != null
        || rec.pct_max_w != null || rec.calc_max_w != null
        || rec.pct_min_h != null || rec.calc_min_h != null
        || rec.pct_max_h != null || rec.calc_max_h != null
        || rec.restore_justify_self)
    {
        return false;
    }
    if (@as(usize, rec.box_id) >= ctx.box_tree.nodes.items.len) return false;
    const item_node = &ctx.box_tree.nodes.items[@as(usize, rec.box_id)];
    if (item_node.kind == .Replaced) return false;
    if (ctx.taffy_tree.childCount(rec.tid) != 0) return false;
    if (item_node.parent == NULL_BOX_ID || @as(usize, item_node.parent) >= ctx.box_tree.nodes.items.len) {
        return false;
    }
    const p_node = &ctx.box_tree.nodes.items[@as(usize, item_node.parent)];
    if (p_node.style.taffy_style.writing_mode != .HorizontalTb) return false;
    const st = ctx.taffy_tree.style(rec.tid) catch return false;
    if (st.margin.top.isAuto() || st.margin.bottom.isAuto()) return false;
    return true;
}

/// Applies a deferred percentage/calc height directly to the node's resolved Pass-1 layout
/// without mutating style or forcing parent grid track recomputation.
pub fn td_applyPostLayoutGridPctHeight(ctx: *TaffyDriverCtx, rec: GridPctItemRecord) {
    const lay = ctx.taffy_tree.layout(rec.tid) catch return;
    const st = ctx.taffy_tree.style(rec.tid) catch return;
    const area_h = lay.size.height + lay.margin.top + lay.margin.bottom;
    let raw_h: f32 = lay.size.height;
    if (ch := rec.calc_h) {
        raw_h = ch.resolve(area_h);
    } else if (ph := rec.pct_h) {
        raw_h = ph * area_h;
    }
    const inset_h: f32 = if (st.box_sizing == .ContentBox)
        lay.border.top + lay.border.bottom + lay.padding.top + lay.padding.bottom
    else
        0.0;
    let new_h = raw_h + inset_h;
    if (st.min_size.height.kind == .Length) {
        const min_h = st.min_size.height.value + inset_h;
        if (new_h < min_h) new_h = min_h;
    }
    if (st.max_size.height.kind == .Length) {
        const max_h = st.max_size.height.value + inset_h;
        if (new_h > max_h) new_h = max_h;
    }
    let new_lay = lay;
    if (rec.restore_align_self && new_h < lay.size.height) {
        const diff_h = lay.size.height - new_h;
        if (rec.orig_align_self == .Center) {
            new_lay.location.y += diff_h * 0.5;
        } else if (rec.orig_align_self == .End || rec.orig_align_self == .FlexEnd) {
            new_lay.location.y += diff_h;
        }
    }
    new_lay.size.height = new_h;
    if (new_h > new_lay.content_size.height) {
        new_lay.content_size.height = new_h;
    }
    ctx.taffy_tree.store.setLayout(rec.tid, new_lay);
}

/// Pass-2 resolution of grid item percentage sizes against their Pass-1 grid area dimensions
/// (CSS Grid §4 / §11.5) for non-definite tracks (`1fr`, `auto`, `minmax(...)`).
pub fn td_resolveGridPctItems(ctx: *TaffyDriverCtx): bool! {
    if (ctx.grid_pct_items.items.len == 0) return false;
    let changed = false;
    for (rec of ctx.grid_pct_items.items) {
        if (rec.tid == NULL_TAFFY_NODE) continue;
        if (td_isPostLayoutGridPctHeightOnly(ctx, rec)) {
            td_applyPostLayoutGridPctHeight(ctx, rec);
            continue;
        }
        const lay = ctx.taffy_tree.layout(rec.tid) catch continue;
        const st = ctx.taffy_tree.style(rec.tid) catch continue;
        let mut_st = st;
        const area_w = lay.size.width + lay.margin.left + lay.margin.right;
        let area_h = lay.size.height + lay.margin.top + lay.margin.bottom;
        if (rec.pct_h != null && @as(usize, rec.box_id) < ctx.box_tree.nodes.items.len) {
            const item_node = &ctx.box_tree.nodes.items[@as(usize, rec.box_id)];
            if (item_node.kind == .Replaced && item_node.parent != NULL_BOX_ID && @as(usize, item_node.parent) < ctx.box_tree.nodes.items.len) {
                const p_node = &ctx.box_tree.nodes.items[@as(usize, item_node.parent)];
                const item_top = lay.location.y - lay.margin.top;
                const item_bot = lay.location.y + lay.size.height + lay.margin.bottom;
                let row_min_y = item_top;
                let row_max_y = item_bot;
                let cid = p_node.first_child;
                while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len) {
                    const c_node = &ctx.box_tree.nodes.items[@as(usize, cid)];
                    if (cid != rec.box_id && !c_node.style.out_of_flow && c_node.style.display != .None) {
                        const c_tid = ctx.box_to_taffy.items[@as(usize, cid)];
                        if (c_tid != NULL_TAFFY_NODE) {
                            if (c_lay := ctx.taffy_tree.layout(c_tid) catch null) {
                                const c_top = c_lay.location.y - c_lay.margin.top;
                                const c_bot = c_lay.location.y + c_lay.size.height + c_lay.margin.bottom;
                                if (c_top <= item_bot + 0.5 && c_bot >= item_top - 0.5) {
                                    if (c_top < row_min_y) row_min_y = c_top;
                                    if (c_bot > row_max_y) row_max_y = c_bot;
                                }
                            }
                        }
                    }
                    cid = c_node.next_sibling;
                }
                const row_h = row_max_y - row_min_y;
                if (row_h > area_h) area_h = row_h;
            }
        }
        let item_changed = false;
        if (cw := rec.calc_w) {
            mut_st.size.width = taffy.Dimension.length(cw.resolve(area_w));
            item_changed = true;
        } else if (pw := rec.pct_w) {
            mut_st.size.width = taffy.Dimension.length(pw * area_w);
            item_changed = true;
        }
        if (cmw := rec.calc_min_w) {
            mut_st.min_size.width = taffy.Dimension.length(cmw.resolve(area_w));
            item_changed = true;
        } else if (pmw := rec.pct_min_w) {
            mut_st.min_size.width = taffy.Dimension.length(pmw * area_w);
            item_changed = true;
        }
        if (cmxw := rec.calc_max_w) {
            mut_st.max_size.width = taffy.Dimension.length(cmxw.resolve(area_w));
            item_changed = true;
        } else if (pmxw := rec.pct_max_w) {
            mut_st.max_size.width = taffy.Dimension.length(pmxw * area_w);
            item_changed = true;
        }
        if (ch := rec.calc_h) {
            mut_st.size.height = taffy.Dimension.length(ch.resolve(area_h));
            item_changed = true;
        } else if (ph := rec.pct_h) {
            mut_st.size.height = taffy.Dimension.length(ph * area_h);
            item_changed = true;
        }
        if (cmh := rec.calc_min_h) {
            mut_st.min_size.height = taffy.Dimension.length(cmh.resolve(area_h));
            item_changed = true;
        } else if (pmh := rec.pct_min_h) {
            mut_st.min_size.height = taffy.Dimension.length(pmh * area_h);
            item_changed = true;
        }
        if (cmxh := rec.calc_max_h) {
            mut_st.max_size.height = taffy.Dimension.length(cmxh.resolve(area_h));
            item_changed = true;
        } else if (pmxh := rec.pct_max_h) {
            const is_rep_indef = @as(usize, rec.box_id) < ctx.box_tree.nodes.items.len
                && ctx.box_tree.nodes.items[@as(usize, rec.box_id)].kind == .Replaced;
            if (!is_rep_indef) {
                mut_st.max_size.height = taffy.Dimension.length(pmxh * area_h);
                item_changed = true;
            }
        }
        if (rec.restore_justify_self) {
            mut_st.justify_self = rec.orig_justify_self;
            item_changed = true;
        }
        if (rec.restore_align_self) {
            mut_st.align_self = rec.orig_align_self;
            item_changed = true;
        }
        if (item_changed) {
            td_setStylePreservingTracks(ctx, rec.tid, mut_st)?;
            changed = true;
        }
    }
    return changed;
}

/// Returns true if `text` contains non-whitespace characters and consists exclusively of
/// sideways-oriented scripts (ASCII / Latin-1 / < U+0800) for `text-orientation: mixed`.
fn td_textIsVerticalSidewaysOnly(text: []const u8): bool {
    let i: usize = 0;
    let has_non_ws = false;
    while (i < text.len) {
        const b = text[i];
        if (b < 0x80) {
            if (b != ' ' && b != '\t' && b != '\n' && b != '\r') {
                has_non_ws = true;
            }
            i += 1;
        } else if (b < 0xE0) {
            has_non_ws = true;
            i += 2;
        } else {
            return false;
        }
    }
    return has_non_ws;
}

/// Finds the horizontal distance from `box_id`'s left border edge to the first/last
/// in-flow vertical text line's central (or sideways alphabetic) baseline inside `box_id`
/// (CSS Align 3 §9 / Writing Modes §4.2).
fn td_findVerticalBaselineOffset(
    ctx: *TaffyDriverCtx,
    box_id: u32,
    is_vrl: bool,
    is_last: bool,
    depth: usize,
): f32? {
    if (depth > 32 || box_id == NULL_BOX_ID || @as(usize, box_id) >= ctx.box_tree.nodes.items.len) return null;
    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    if (node.style.out_of_flow || node.style.display == .None) return null;
    const tid = ctx.box_to_taffy.items[@as(usize, box_id)];
    if (tid == NULL_TAFFY_NODE) return null;
    const lay = ctx.taffy_tree.layout(tid) catch return null;

    if (node.kind == .Text || node.kind == .GeneratedContent || node.kind == .ListMarker) {
        if (node.kind == .Text && td_isWhitespaceOnly(node.text_slice) && td_nodeIsCollapsibleWs(ctx, node)) {
            return null;
        }
        const fsz = if (node.style.parley_style.font_size > 0.0) node.style.parley_style.font_size else 16.0;
        const recorded_lh: f32 = if (@as(usize, box_id) < ctx.box_line_height.items.len) ctx.box_line_height.items[@as(usize, box_id)] else -1.0;
        let col_w: f32 = 0.0;
        if (node.style.parley_style.line_height_is_normal) {
            if (recorded_lh > 0.0) {
                col_w = @min(recorded_lh, if (lay.size.width > 0.0) lay.size.width else recorded_lh);
            } else if (lay.size.width > 0.0 && lay.size.width <= fsz * 1.8) {
                col_w = lay.size.width;
            } else if (lay.size.width > 0.0) {
                const est_lines: f32 = @max(1.0, @round(lay.size.width / (fsz * 1.2)));
                col_w = lay.size.width / est_lines;
            } else {
                col_w = fsz;
            }
        } else {
            const lh = node.style.parley_style.line_height_px;
            col_w = @min(lh, if (lay.size.width > 0.0) lay.size.width else lh);
        }
        let is_sideways = false;
        let eff_dom_v = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
        if (eff_dom_v != NULL_NODE && @as(usize, eff_dom_v) < ctx.doc.nodes.items.len && ctx.doc.nodes.items[@as(usize, eff_dom_v)].node_type == NodeType.Text) {
            const p = ctx.doc.nodes.items[@as(usize, eff_dom_v)].parent;
            if (p != NULL_NODE) eff_dom_v = p;
        }
        let cur_dom_v = eff_dom_v;
        let hops_v: u32 = 0;
        while (cur_dom_v != NULL_NODE && @as(usize, cur_dom_v) < ctx.grid_placements.len && hops_v < 16) : (hops_v += 1) {
            const to_v = ctx.grid_placements[@as(usize, cur_dom_v)].text_orientation;
            if (to_v != 0) {
                is_sideways = (to_v == 2);
                break;
            }
            if (@as(usize, cur_dom_v) >= ctx.doc.nodes.items.len) break;
            cur_dom_v = ctx.doc.nodes.items[@as(usize, cur_dom_v)].parent;
        }
        if (is_sideways) {
            const bl_m = ctx.box_baseline.items[@as(usize, box_id)];
            const descent: f32 = if (bl_m >= 0.0 && std.math.isFinite(bl_m) && bl_m <= col_w)
                (col_w - @round(bl_m))
            else
                (col_w * 0.2);
            if (is_vrl != is_last) {
                return @max(0.0, lay.size.width - col_w + descent);
            }
            return descent;
        }
        if (is_vrl != is_last) {
            return @max(0.0, lay.size.width - col_w * 0.5);
        }
        return col_w * 0.5;
    }

    if (node.kind == .Replaced) {
        return if (is_vrl) lay.size.width else 0.0;
    }

    const want_rightmost = (is_vrl != is_last);
    let child_id = node.first_child;
    let found: f32? = null;
    while (child_id != NULL_BOX_ID && @as(usize, child_id) < ctx.box_tree.nodes.items.len) {
        const c_node = &ctx.box_tree.nodes.items[@as(usize, child_id)];
        if (!c_node.style.out_of_flow && c_node.style.display != .None) {
            const c_tid = ctx.box_to_taffy.items[@as(usize, child_id)];
            if (c_tid != NULL_TAFFY_NODE) {
                if (c_bl := td_findVerticalBaselineOffset(ctx, child_id, is_vrl, is_last, depth + 1)) {
                    const c_lay = ctx.taffy_tree.layout(c_tid) catch {
                        child_id = c_node.next_sibling;
                        continue;
                    };
                    let offset_x: f32 = c_lay.location.x + c_bl;
                    const rw_tid = ctx.box_row_wrapper.items[@as(usize, child_id)];
                    if (rw_tid != NULL_TAFFY_NODE) {
                        if (rw_lay := ctx.taffy_tree.layout(rw_tid) catch null) {
                            offset_x += rw_lay.location.x;
                        }
                    }
                    if (prev := found) {
                        if (want_rightmost) {
                            if (offset_x > prev) found = offset_x;
                        } else {
                            if (offset_x < prev) found = offset_x;
                        }
                    } else {
                        found = offset_x;
                    }
                }
            }
        }
        child_id = c_node.next_sibling;
    }
    return found;
}

/// CSS Grid §10.6 / §11.5.1: Applies true first/last self-baseline alignment across grid items
/// sharing the same row (column-axis) or column (row-axis) baseline context by shimming
/// `margin.top`/`margin.bottom` (column-axis) or `margin.left`/`margin.right` (row-axis)
/// before Pass 2 relayout.
struct LiftedBaselineOwner {
    owner_grid_box_id: u32,
    offset_x: f32,
    offset_y: f32,
    lifted_eff_x_axis: bool,
}

fn td_liftBaselineItemToOwnerGrid(
    ctx: *const TaffyDriverCtx,
    initial_grid_box_id: u32,
    is_row_axis: bool,
): LiftedBaselineOwner {
    let cur_box_id = initial_grid_box_id;
    let off_x: f32 = 0.0;
    let off_y: f32 = 0.0;
    let init_grid_is_vert = false;
    if (@as(usize, initial_grid_box_id) < ctx.box_tree.nodes.items.len) {
        const ig_node = &ctx.box_tree.nodes.items[@as(usize, initial_grid_box_id)];
        const ig_dom = if (ig_node.dom_node != NULL_NODE) ig_node.dom_node else ig_node.owner_dom_node;
        const ig_wm = td_getNodeWritingMode(ctx, ig_dom);
        init_grid_is_vert = (ig_wm == .VerticalLr || ig_wm == .VerticalRl);
    }
    const eff_x_axis = (is_row_axis != init_grid_is_vert);
    return LiftedBaselineOwner{
        owner_grid_box_id: cur_box_id,
        offset_x: off_x,
        offset_y: off_y,
        lifted_eff_x_axis: eff_x_axis,
    };
}

pub fn td_applyGridBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
    return td_applyGridBaselineAlignmentScoped(ctx, NULL_BOX_ID);
}

/// Applies horizontal baseline alignment for vertical writing-mode IFC containers (`vertical-lr`
/// / `vertical-rl`) whose inline-level children are laid out in a Taffy `.Column` flex box.
pub fn td_applyVerticalIfcBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
    let changed = false;
    let bi: usize = 0;
    while (bi < ctx.box_tree.nodes.items.len) : (bi += 1) {
        const p_node = &ctx.box_tree.nodes.items[bi];
        if (!p_node.establishes_ifc || p_node.style.display.isFlexContainer() || p_node.style.display.isGridContainer()) continue;
        const p_dom = if (p_node.dom_node != NULL_NODE) p_node.dom_node else p_node.owner_dom_node;
        const p_wm = td_getNodeWritingMode(ctx, p_dom);
        if (p_wm != .VerticalLr && p_wm != .VerticalRl) continue;
        const p_is_vrl = (p_wm == .VerticalRl);
        const p_tid = ctx.box_to_taffy.items[bi];
        if (p_tid == NULL_TAFFY_NODE) continue;
        const p_st = ctx.taffy_tree.style(p_tid) catch continue;
        if (p_st.display != .Flex || (p_st.flex_direction != .Column && p_st.flex_direction != .ColumnReverse)) continue;

        let c_tids: [64]taffy.NodeId = [@as(taffy.NodeId, NULL_TAFFY_NODE); 64];
        let c_metrics: [64]f32 = [0.0; 64];
        let c_cnt: usize = 0;
        let max_m: f32 = -1.0e9;

        let cid = p_node.first_child;
        while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len && c_cnt < 64) {
            const c_node = &ctx.box_tree.nodes.items[@as(usize, cid)];
            if (!c_node.style.out_of_flow && c_node.style.taffy_style.float == .None && c_node.style.display != .None) {
                let va_is_bl = true;
                if (c_node.dom_node != NULL_NODE) {
                    if (cv := td_getComputedValues(ctx.styles, c_node.dom_node)) {
                        va_is_bl = (cv.text_extra.vertical_align == .Baseline);
                    }
                }
                if (va_is_bl) {
                    const c_tid = ctx.box_to_taffy.items[@as(usize, cid)];
                    if (c_tid != NULL_TAFFY_NODE) {
                        const c_st = ctx.taffy_tree.style(c_tid) catch {
                            cid = c_node.next_sibling;
                            continue;
                        };
                        if (!c_st.margin.left.isAuto() && !c_st.margin.right.isAuto()) {
                            const c_lay = ctx.taffy_tree.layout(c_tid) catch {
                                cid = c_node.next_sibling;
                                continue;
                            };
                            const c_dom = if (c_node.dom_node != NULL_NODE) c_node.dom_node else c_node.owner_dom_node;
                            const c_wm = td_getNodeWritingMode(ctx, c_dom);
                            const c_is_vert = (c_wm == .VerticalLr || c_wm == .VerticalRl);
                            const ov_sup = c_node.style.overflow_x != .Visible || c_node.style.overflow_y != .Visible;
                            const synth_x: f32 = 0.0;
                            let bl_x: f32 = synth_x;
                            if (!ov_sup && c_node.kind != .Replaced && c_is_vert) {
                                const use_last_bl = (c_node.style.display == .InlineBlock);
                                bl_x = td_findVerticalBaselineOffset(ctx, cid, c_wm == .VerticalRl, use_last_bl, 0) ?? synth_x;
                            }
                            const metric: f32 = if (p_is_vrl)
                                (@max(0.0, c_lay.size.width - bl_x) + c_lay.margin.right)
                            else
                                (c_lay.margin.left + bl_x);
                            c_tids[c_cnt] = c_tid;
                            c_metrics[c_cnt] = metric;
                            if (metric > max_m) max_m = metric;
                            c_cnt += 1;
                        }
                    }
                }
            }
            cid = c_node.next_sibling;
        }

        if (c_cnt < 2) continue;
        if (p_st.align_items == .Center) {
            let mut_p_st = p_st;
            mut_p_st.align_items = if (p_is_vrl) .FlexEnd else .FlexStart;
            td_setStylePreservingTracks(ctx, p_tid, mut_p_st)?;
            changed = true;
        }
        let k: usize = 0;
        while (k < c_cnt) : (k += 1) {
            const shim = max_m - c_metrics[k];
            if (shim > 0.01 && std.math.isFinite(shim)) {
                const c_lay = ctx.taffy_tree.layout(c_tids[k]) catch continue;
                const c_st = ctx.taffy_tree.style(c_tids[k]) catch continue;
                let mut_st = c_st;
                if (p_is_vrl) {
                    mut_st.margin.right = taffy.LengthPercentageAuto.length(c_lay.margin.right + shim);
                } else {
                    mut_st.margin.left = taffy.LengthPercentageAuto.length(c_lay.margin.left + shim);
                }
                td_setStylePreservingTracks(ctx, c_tids[k], mut_st)?;
                changed = true;
            }
        }
    }
    return changed;
}

// ============================================================================
// CSS Anchor Positioning & @position-try Resolution (Step 4a3)
// ============================================================================

struct TdApStyleSheet {
    scope_host: NodeId = NULL_NODE,
    css: []const u8 = "",
}

struct TdApTryRule {
    scope_host: NodeId = NULL_NODE,
    name: []const u8 = "",
    has_left: bool = false,
    left_px: f32 = 0.0,
    has_top: bool = false,
    top_px: f32 = 0.0,
    has_right: bool = false,
    right_px: f32 = 0.0,
    has_bottom: bool = false,
    bottom_px: f32 = 0.0,
}

struct TdApFnRef {
    name: []const u8 = "",
    axis: []const u8 = "",
}

struct TdApNodeInfo {
    has_anchor_name: bool = false,
    anchor_name: []const u8 = "",
    has_width_size: bool = false,
    width_size: TdApFnRef = TdApFnRef{},
    has_height_size: bool = false,
    height_size: TdApFnRef = TdApFnRef{},
    has_top_anchor: bool = false,
    top_anchor: TdApFnRef = TdApFnRef{},
    has_left_anchor: bool = false,
    left_anchor: TdApFnRef = TdApFnRef{},
    has_right_anchor: bool = false,
    right_anchor: TdApFnRef = TdApFnRef{},
    has_bottom_anchor: bool = false,
    bottom_anchor: TdApFnRef = TdApFnRef{},
    has_pos_override: bool = false,
    pos_is_oof: bool = false,
    pos_is_cb: bool = false,
    has_left_px: bool = false,
    left_px: f32 = 0.0,
    has_top_px: bool = false,
    top_px: f32 = 0.0,
    has_try_fallback: bool = false,
    try_fallback: []const u8 = "",
}

fn td_ap_trim(s: []const u8): []const u8 {
    return std.mem.trim(u8, s, " \t\r\n");
}

fn td_ap_containsAnyAnchorSyntax(s: []const u8): bool {
    if (std.mem.indexOf(u8, s, "anchor-name") != null) return true;
    if (std.mem.indexOf(u8, s, "anchor-size(") != null) return true;
    if (std.mem.indexOf(u8, s, "anchor(") != null) return true;
    if (std.mem.indexOf(u8, s, "position-try") != null) return true;
    return false;
}

fn td_ap_parsePx(raw: []const u8): f32? {
    const t = td_ap_trim(raw);
    if (t.len == 0) return null;
    if (std.mem.eql(u8, t, "0")) return 0.0;
    if (t.len > 2 && std.ascii.eqlIgnoreCase(t[t.len - 2 ..], "px")) {
        const num_s = td_ap_trim(t[0 .. t.len - 2]);
        const v = std.fmt.parseFloat(f32, num_s) catch return null;
        if (!std.math.isFinite(v)) return null;
        return v;
    }
    return null;
}

fn td_ap_parseFnRef(raw: []const u8, prefix: []const u8): TdApFnRef? {
    const t = td_ap_trim(raw);
    if (t.len <= prefix.len + 1) return null;
    if (!std.ascii.startsWithIgnoreCase(t, prefix)) return null;
    if (t[t.len - 1] != ')') return null;
    let inner = td_ap_trim(t[prefix.len .. t.len - 1]);
    // Strip optional fallback after top-level comma.
    let i: usize = 0;
    let depth: i32 = 0;
    while (i < inner.len) : (i += 1) {
        const c = inner[i];
        if (c == '(') depth += 1;
        else if (c == ')') depth -= 1;
        else if (c == ',' && depth == 0) {
            inner = td_ap_trim(inner[0..i]);
            break;
        }
    }
    if (inner.len == 0) return null;
    let name: []const u8 = "";
    let axis: []const u8 = "";
    let tok_start: usize = 0;
    let p: usize = 0;
    while (p <= inner.len) : (p += 1) {
        const is_ws = p == inner.len || inner[p] == ' ' || inner[p] == '\t' || inner[p] == '\r' || inner[p] == '\n';
        if (is_ws) {
            if (p > tok_start) {
                const tok = inner[tok_start..p];
                if (tok.len >= 2 && tok[0] == '-' && tok[1] == '-') {
                    name = tok;
                } else {
                    axis = tok;
                }
            }
            tok_start = p + 1;
        }
    }
    if (name.len == 0) return null;
    return TdApFnRef{ name: name, axis: axis };
}

fn td_ap_stripComments(allocator: std.mem.Allocator, css: []const u8): ([]u8)! {
    let out = OwnedBytes.init(allocator);
    errdefer out.deinit();
    let i: usize = 0;
    while (i < css.len) {
        if (i + 1 < css.len && css[i] == '/' && css[i + 1] == '*') {
            i += 2;
            while (i + 1 < css.len && !(css[i] == '*' && css[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < css.len) i += 2;
            continue;
        }
        out.appendByte(css[i])?;
        i += 1;
    }
    return out.toOwnedSlice();
}

fn td_ap_applyDeclToInfo(info: *TdApNodeInfo, prop_raw: []const u8, val_raw: []const u8) {
    const prop = td_ap_trim(prop_raw);
    const val = td_ap_trim(val_raw);
    if (prop.len == 0 || val.len == 0) return;
    if (std.ascii.eqlIgnoreCase(prop, "anchor-name")) {
        if (std.ascii.eqlIgnoreCase(val, "none")) {
            info.has_anchor_name = false;
            info.anchor_name = "";
        } else {
            // Take first dashed ident token.
            let end_i: usize = 0;
            while (end_i < val.len && val[end_i] != ' ' && val[end_i] != '\t' && val[end_i] != ',') : (end_i += 1) {}
            if (end_i >= 2 && val[0] == '-' && val[1] == '-') {
                info.has_anchor_name = true;
                info.anchor_name = val[0..end_i];
            }
        }
    } else if (std.ascii.eqlIgnoreCase(prop, "width")) {
        if (r := td_ap_parseFnRef(val, "anchor-size(")) {
            info.has_width_size = true;
            info.width_size = r;
        }
    } else if (std.ascii.eqlIgnoreCase(prop, "height")) {
        if (r := td_ap_parseFnRef(val, "anchor-size(")) {
            info.has_height_size = true;
            info.height_size = r;
        }
    } else if (std.ascii.eqlIgnoreCase(prop, "top")) {
        if (r := td_ap_parseFnRef(val, "anchor(")) {
            info.has_top_anchor = true;
            info.top_anchor = r;
        } else if (px := td_ap_parsePx(val)) {
            info.has_top_px = true;
            info.top_px = px;
        }
    } else if (std.ascii.eqlIgnoreCase(prop, "left")) {
        if (r := td_ap_parseFnRef(val, "anchor(")) {
            info.has_left_anchor = true;
            info.left_anchor = r;
        } else if (px := td_ap_parsePx(val)) {
            info.has_left_px = true;
            info.left_px = px;
        }
    } else if (std.ascii.eqlIgnoreCase(prop, "right")) {
        if (r := td_ap_parseFnRef(val, "anchor(")) {
            info.has_right_anchor = true;
            info.right_anchor = r;
        }
    } else if (std.ascii.eqlIgnoreCase(prop, "bottom")) {
        if (r := td_ap_parseFnRef(val, "anchor(")) {
            info.has_bottom_anchor = true;
            info.bottom_anchor = r;
        }
    } else if (std.ascii.eqlIgnoreCase(prop, "position")) {
        if (std.ascii.eqlIgnoreCase(val, "absolute") || std.ascii.eqlIgnoreCase(val, "fixed")) {
            info.has_pos_override = true;
            info.pos_is_oof = true;
            info.pos_is_cb = true;
        } else if (std.ascii.eqlIgnoreCase(val, "relative") || std.ascii.eqlIgnoreCase(val, "sticky")) {
            info.has_pos_override = true;
            info.pos_is_oof = false;
            info.pos_is_cb = true;
        } else if (std.ascii.eqlIgnoreCase(val, "static")) {
            info.has_pos_override = true;
            info.pos_is_oof = false;
            info.pos_is_cb = false;
        }
    } else if (std.ascii.eqlIgnoreCase(prop, "position-try-fallbacks")) {
        if (std.ascii.eqlIgnoreCase(val, "none")) {
            info.has_try_fallback = false;
            info.try_fallback = "";
        } else {
            let end_i: usize = 0;
            while (end_i < val.len && val[end_i] != ' ' && val[end_i] != '\t' && val[end_i] != ',') : (end_i += 1) {}
            if (end_i >= 2 && val[0] == '-' && val[1] == '-') {
                info.has_try_fallback = true;
                info.try_fallback = val[0..end_i];
            }
        }
    }
}

fn td_ap_applyDeclBlock(info: *TdApNodeInfo, decls: []const u8) {
    let start: usize = 0;
    let i: usize = 0;
    let depth: i32 = 0;
    while (i <= decls.len) : (i += 1) {
        const at_end = i == decls.len;
        const c: u8 = if (at_end) ';' else decls[i];
        if (c == '(') {
            depth += 1;
        } else if (c == ')') {
            depth -= 1;
        } else if (c == ';' && depth == 0) {
            const stmt = td_ap_trim(decls[start..i]);
            if (stmt.len > 0) {
                if (colon := std.mem.indexOfScalar(u8, stmt, ':')) {
                    td_ap_applyDeclToInfo(info, stmt[0..colon], stmt[colon + 1 ..]);
                }
            }
            start = i + 1;
        }
    }
}

fn td_ap_nodeHasClass(node: *const Document, nid: NodeId, cls: []const u8): bool {
    const nd = &node.nodes.items[@as(usize, nid)];
    let ci: usize = 0;
    while (ci < nd.class_count) : (ci += 1) {
        if (std.mem.eql(u8, nd.classes[ci], cls)) return true;
    }
    if (nd.class_attr.len > 0) {
        let s: usize = 0;
        let i: usize = 0;
        while (i <= nd.class_attr.len) : (i += 1) {
            const is_ws = i == nd.class_attr.len || nd.class_attr[i] == ' ' || nd.class_attr[i] == '\t' || nd.class_attr[i] == '\r' || nd.class_attr[i] == '\n';
            if (is_ws) {
                if (i > s && std.mem.eql(u8, nd.class_attr[s..i], cls)) return true;
                s = i + 1;
            }
        }
    }
    return false;
}

fn td_ap_matchCompound(doc: *const Document, nid: NodeId, sel_raw: []const u8): bool {
    const sel = td_ap_trim(sel_raw);
    if (sel.len == 0) return false;
    const nd = &doc.nodes.items[@as(usize, nid)];
    if (nd.node_type != NodeType.Element) return false;
    if (std.mem.eql(u8, sel, "*")) return true;
    let i: usize = 0;
    let matched_any = false;
    while (i < sel.len) {
        const c = sel[i];
        if (c == '#') {
            i += 1;
            const start = i;
            while (i < sel.len && sel[i] != '.' && sel[i] != '#' && sel[i] != ':' && sel[i] != '[') : (i += 1) {}
            const want_id = sel[start..i];
            if (!std.mem.eql(u8, nd.id_attr, want_id)) return false;
            matched_any = true;
        } else if (c == '.') {
            i += 1;
            const start = i;
            while (i < sel.len && sel[i] != '.' && sel[i] != '#' && sel[i] != ':' && sel[i] != '[') : (i += 1) {}
            const want_cls = sel[start..i];
            if (!td_ap_nodeHasClass(doc, nid, want_cls)) return false;
            matched_any = true;
        } else if (c == ':') {
            // Skip unsupported pseudo-classes/elements at compound level.
            return false;
        } else {
            const start = i;
            while (i < sel.len && sel[i] != '.' && sel[i] != '#' && sel[i] != ':' && sel[i] != '[') : (i += 1) {}
            const want_tag = sel[start..i];
            if (!std.ascii.eqlIgnoreCase(nd.tag_name, want_tag)) return false;
            matched_any = true;
        }
    }
    return matched_any;
}

fn td_ap_matchSelector(doc: *const Document, nid: NodeId, sel_raw: []const u8, scope_host: NodeId): bool {
    const sel = td_ap_trim(sel_raw);
    if (sel.len == 0) return false;
    if (scope_host != NULL_NODE) {
        if (std.ascii.eqlIgnoreCase(sel, ":host")) {
            return nid == scope_host;
        }
        if (std.ascii.startsWithIgnoreCase(sel, "::slotted(") && sel[sel.len - 1] == ')') {
            if (doc.nodes.items[@as(usize, nid)].parent != scope_host) return false;
            const inner = sel[10 .. sel.len - 1];
            return td_ap_matchCompound(doc, nid, inner);
        }
        return false;
    }
    return td_ap_matchCompound(doc, nid, sel);
}

fn td_ap_collectStyleSheets(
    allocator: std.mem.Allocator,
    doc: *const Document,
    nid: NodeId,
    scope_host: NodeId,
    sheets: *ManagedVec<TdApStyleSheet>,
    found_any: *bool,
)! {
    if (nid == NULL_NODE || @as(usize, nid) >= doc.nodes.items.len) return;
    const nd = &doc.nodes.items[@as(usize, nid)];
    if (nd.node_type == NodeType.Element) {
        if (nd.inline_style.len > 0 && td_ap_containsAnyAnchorSyntax(nd.inline_style)) {
            found_any.* = true;
        } else if (st_attr := nd.getAttribute("style")) {
            if (td_ap_containsAnyAnchorSyntax(st_attr)) {
                found_any.* = true;
            }
        }
        if (std.ascii.eqlIgnoreCase(nd.tag_name, "style")) {
            let child = nd.first_child;
            while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
                const cnd = &doc.nodes.items[@as(usize, child)];
                if (cnd.node_type == NodeType.Text && cnd.text_content.len > 0) {
                    if (td_ap_containsAnyAnchorSyntax(cnd.text_content)) {
                        found_any.* = true;
                    }
                    sheets.push(TdApStyleSheet{
                        scope_host: scope_host,
                        css: cnd.text_content,
                    })?;
                }
                child = cnd.next_sibling;
            }
        }
        if (nd.shadow_root != NULL_NODE && @as(usize, nd.shadow_root) < doc.nodes.items.len) {
            td_ap_collectStyleSheets(allocator, doc, nd.shadow_root, nid, sheets, found_any)?;
        }
    }
    let child = nd.first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        td_ap_collectStyleSheets(allocator, doc, child, scope_host, sheets, found_any)?;
        child = doc.nodes.items[@as(usize, child)].next_sibling;
    }
}

fn td_ap_assignTreeOrder(
    doc: *const Document,
    nid: NodeId,
    tree_order: []u32,
    seq: *u32,
) {
    if (nid == NULL_NODE || @as(usize, nid) >= doc.nodes.items.len) return;
    seq.* += 1;
    tree_order[@as(usize, nid)] = seq.*;
    let child = doc.nodes.items[@as(usize, nid)].first_child;
    while (child != NULL_NODE && @as(usize, child) < doc.nodes.items.len) {
        td_ap_assignTreeOrder(doc, child, tree_order, seq);
        child = doc.nodes.items[@as(usize, child)].next_sibling;
    }
}

fn td_ap_isAncestor(doc: *const Document, anc: NodeId, nid: NodeId): bool {
    let p = doc.nodes.items[@as(usize, nid)].parent;
    while (p != NULL_NODE && @as(usize, p) < doc.nodes.items.len) {
        if (p == anc) return true;
        p = doc.nodes.items[@as(usize, p)].parent;
    }
    return false;
}

fn td_ap_findTargetAnchor(
    doc: *const Document,
    layout_tree: *const MoliLayoutTree,
    infos: []const TdApNodeInfo,
    tree_order: []const u32,
    is_oof: []const bool,
    cb_of: []const NodeId,
    el: NodeId,
    want_name: []const u8,
): NodeId {
    const el_cb = cb_of[@as(usize, el)];
    const el_order = tree_order[@as(usize, el)];
    let best_nid: NodeId = NULL_NODE;
    let best_order: u32 = 0;
    let cand: usize = 1;
    while (cand < infos.len) : (cand += 1) {
        if (!infos[cand].has_anchor_name) continue;
        if (!std.mem.eql(u8, infos[cand].anchor_name, want_name)) continue;
        const cand_nid: NodeId = @intCast(cand);
        if (cand_nid == el) continue;
        // Must generate a principal box (excludes display: none and display: contents).
        if (layout_tree.boxForDomNode(cand_nid) == NULL_BOX) continue;
        // Must be inside el's containing block (or anywhere for initial CB).
        if (el_cb != NULL_NODE && !td_ap_isAncestor(doc, el_cb, cand_nid)) continue;
        // Must not be a descendant of el itself.
        if (td_ap_isAncestor(doc, el, cand_nid)) continue;
        // CSS Anchor Positioning §4.1 acceptable-anchor rule:
        // If any ancestor of cand (including cand) up to el_cb is out-of-flow
        // whose containing block is el_cb, that OOF box must precede el in tree order.
        let last_oof_under_cb: NodeId = NULL_NODE;
        let p: NodeId = cand_nid;
        while (p != NULL_NODE && p != el_cb && @as(usize, p) < doc.nodes.items.len) {
            if (is_oof[@as(usize, p)] && cb_of[@as(usize, p)] == el_cb) {
                last_oof_under_cb = p;
            }
            p = doc.nodes.items[@as(usize, p)].parent;
        }
        if (last_oof_under_cb != NULL_NODE && tree_order[@as(usize, last_oof_under_cb)] >= el_order) {
            continue;
        }
        const cand_order = tree_order[cand];
        if (best_nid == NULL_NODE || cand_order > best_order) {
            best_nid = cand_nid;
            best_order = cand_order;
        }
    }
    return best_nid;
}

fn td_ap_evalAnchorEdge(rect: LayoutRect, axis: []const u8, is_vertical: bool): f32 {
    if (std.ascii.eqlIgnoreCase(axis, "top")) return rect.y;
    if (std.ascii.eqlIgnoreCase(axis, "bottom")) return rect.y + rect.height;
    if (std.ascii.eqlIgnoreCase(axis, "left")) return rect.x;
    if (std.ascii.eqlIgnoreCase(axis, "right")) return rect.x + rect.width;
    if (std.ascii.eqlIgnoreCase(axis, "center")) {
        return if (is_vertical) rect.y + rect.height * 0.5 else rect.x + rect.width * 0.5;
    }
    if (std.ascii.eqlIgnoreCase(axis, "start") || std.ascii.eqlIgnoreCase(axis, "self-start")) {
        return if (is_vertical) rect.y else rect.x;
    }
    if (std.ascii.eqlIgnoreCase(axis, "end") || std.ascii.eqlIgnoreCase(axis, "self-end")) {
        return if (is_vertical) rect.y + rect.height else rect.x + rect.width;
    }
    return if (is_vertical) rect.y else rect.x;
}

fn td_ap_evalAnchorSize(rect: LayoutRect, axis: []const u8, default_vertical: bool): f32 {
    if (std.ascii.eqlIgnoreCase(axis, "width") || std.ascii.eqlIgnoreCase(axis, "inline") || std.ascii.eqlIgnoreCase(axis, "self-inline")) {
        return rect.width;
    }
    if (std.ascii.eqlIgnoreCase(axis, "height") || std.ascii.eqlIgnoreCase(axis, "block") || std.ascii.eqlIgnoreCase(axis, "self-block")) {
        return rect.height;
    }
    return if (default_vertical) rect.height else rect.width;
}

pub fn td_applyAnchorPositioning(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree)! {
    const allocator = ctx.allocator;
    const doc = ctx.doc;
    const node_count = doc.nodes.items.len;
    if (node_count <= 1) return;

    const root_nid: NodeId = if (doc.root_element != NULL_NODE) doc.root_element else 1;
    let sheets = ManagedVec<TdApStyleSheet>.init(allocator);
    defer sheets.deinit();
    let found_any = false;
    td_ap_collectStyleSheets(allocator, doc, root_nid, NULL_NODE, &sheets, &found_any)?;
    if (!found_any) return;

    let stripped_bufs = ManagedVec<[]u8>.init(allocator);
    defer {
        for (buf of stripped_bufs.items) {
            unsafe { allocator.free(buf); }
        }
        stripped_bufs.deinit();
    }

    let infos = unsafe { allocator.alloc(TdApNodeInfo, node_count) }?;
    defer unsafe { allocator.free(infos); }
    let ii: usize = 0;
    while (ii < node_count) : (ii += 1) {
        infos[ii] = TdApNodeInfo{};
    }

    let try_rules = ManagedVec<TdApTryRule>.init(allocator);
    defer try_rules.deinit();

    // Parse all stylesheets in document & shadow scopes.
    for (sheet of sheets.items) {
        const clean = td_ap_stripComments(allocator, sheet.css)?;
        stripped_bufs.push(clean)?;
        let pos: usize = 0;
        while (pos < clean.len) {
            const open_opt = std.mem.indexOfScalarPos(u8, clean, pos, '{');
            if (open_opt == null) break;
            const open = open_opt.?;
            const header = td_ap_trim(clean[pos..open]);
            // Find matching closing brace.
            let depth: i32 = 1;
            let close = open + 1;
            while (close < clean.len && depth > 0) : (close += 1) {
                if (clean[close] == '{') depth += 1;
                else if (clean[close] == '}') depth -= 1;
            }
            const body = if (close > open + 1) clean[open + 1 .. close - 1] else "";
            pos = close;

            if (header.len == 0) continue;
            if (std.ascii.startsWithIgnoreCase(header, "@position-try")) {
                const name = td_ap_trim(header[13..]);
                if (name.len >= 2 && name[0] == '-' && name[1] == '-') {
                    let tr_info = TdApNodeInfo{};
                    td_ap_applyDeclBlock(&tr_info, body);
                    try_rules.push(TdApTryRule{
                        scope_host: sheet.scope_host,
                        name: name,
                        has_left: tr_info.has_left_px,
                        left_px: tr_info.left_px,
                        has_top: tr_info.has_top_px,
                        top_px: tr_info.top_px,
                    })?;
                }
                continue;
            }
            if (header[0] == '@') continue;
            if (!td_ap_containsAnyAnchorSyntax(body)) continue;

            // Split comma-separated selector list and apply matching rules.
            let s_start: usize = 0;
            let si: usize = 0;
            let s_depth: i32 = 0;
            while (si <= header.len) : (si += 1) {
                const at_end = si == header.len;
                const sc: u8 = if (at_end) ',' else header[si];
                if (sc == '(') s_depth += 1;
                else if (sc == ')') s_depth -= 1;
                else if (sc == ',' && s_depth == 0) {
                    const sel = td_ap_trim(header[s_start..si]);
                    if (sel.len > 0) {
                        let nid: usize = 1;
                        while (nid < node_count) : (nid += 1) {
                            if (doc.nodes.items[nid].node_type != NodeType.Element) continue;
                            if (td_ap_matchSelector(doc, @intCast(nid), sel, sheet.scope_host)) {
                                td_ap_applyDeclBlock(&infos[nid], body);
                            }
                        }
                    }
                    s_start = si + 1;
                }
            }
        }
    }

    // Inline style attributes override stylesheet rules.
    let ni: usize = 1;
    while (ni < node_count) : (ni += 1) {
        const nd = &doc.nodes.items[ni];
        if (nd.node_type != NodeType.Element) continue;
        if (nd.inline_style.len > 0) {
            td_ap_applyDeclBlock(&infos[ni], nd.inline_style);
        } else if (st_attr := nd.getAttribute("style")) {
            td_ap_applyDeclBlock(&infos[ni], st_attr);
        }
    }

    // Build pre-order tree order index.
    let tree_order = unsafe { allocator.alloc(u32, node_count) }?;
    defer unsafe { allocator.free(tree_order); }
    let toi: usize = 0;
    while (toi < node_count) : (toi += 1) {
        tree_order[toi] = 0;
    }
    let seq: u32 = 0;
    td_ap_assignTreeOrder(doc, root_nid, tree_order, &seq);

    // Derive positioned/OOF flags from BoxTree + shadow/inline overrides.
    let is_oof = unsafe { allocator.alloc(bool, node_count) }?;
    defer unsafe { allocator.free(is_oof); }
    let is_cb = unsafe { allocator.alloc(bool, node_count) }?;
    defer unsafe { allocator.free(is_cb); }
    let cb_of = unsafe { allocator.alloc(NodeId, node_count) }?;
    defer unsafe { allocator.free(cb_of); }
    let fi: usize = 0;
    while (fi < node_count) : (fi += 1) {
        is_oof[fi] = false;
        is_cb[fi] = false;
        cb_of[fi] = NULL_NODE;
    }
    for (bnode of ctx.box_tree.nodes.items) {
        if (bnode.dom_node == NULL_NODE || @as(usize, bnode.dom_node) >= node_count) continue;
        const idx = @as(usize, bnode.dom_node);
        if (bnode.style.position == .Absolute || bnode.style.position == .Fixed) {
            is_oof[idx] = true;
            is_cb[idx] = true;
        } else if (bnode.style.position == .Relative || bnode.style.position == .Sticky) {
            is_cb[idx] = true;
        }
    }
    let oi: usize = 1;
    while (oi < node_count) : (oi += 1) {
        if (infos[oi].has_pos_override) {
            is_oof[oi] = infos[oi].pos_is_oof;
            is_cb[oi] = infos[oi].pos_is_cb;
        }
    }
    let ci: usize = 1;
    while (ci < node_count) : (ci += 1) {
        let p = doc.nodes.items[ci].parent;
        while (p != NULL_NODE && @as(usize, p) < node_count) {
            if (is_cb[@as(usize, p)]) {
                cb_of[ci] = p;
                break;
            }
            p = doc.nodes.items[@as(usize, p)].parent;
        }
    }

    // Apply anchor-size(), anchor(), and @position-try fallbacks.
    let qi: usize = 1;
    while (qi < node_count) : (qi += 1) {
        const info = &infos[qi];
        const q_nid: NodeId = @intCast(qi);
        const box_id = layout_tree.boxForDomNode(q_nid);
        if (box_id == NULL_BOX) continue;
        let modified = false;

        if (info.has_width_size) {
            const target = td_ap_findTargetAnchor(doc, layout_tree, infos, tree_order, is_oof, cb_of, q_nid, info.width_size.name);
            if (target != NULL_NODE) {
                const t_box_id = layout_tree.boxForDomNode(target);
                if (t_box_id != NULL_BOX) {
                    layout_tree.boxes.items[@as(usize, box_id)].border_box.width = td_ap_evalAnchorSize(layout_tree.boxes.items[@as(usize, t_box_id)].border_box, info.width_size.axis, false);
                    modified = true;
                }
            }
        }
        if (info.has_height_size) {
            const target = td_ap_findTargetAnchor(doc, layout_tree, infos, tree_order, is_oof, cb_of, q_nid, info.height_size.name);
            if (target != NULL_NODE) {
                const t_box_id = layout_tree.boxForDomNode(target);
                if (t_box_id != NULL_BOX) {
                    layout_tree.boxes.items[@as(usize, box_id)].border_box.height = td_ap_evalAnchorSize(layout_tree.boxes.items[@as(usize, t_box_id)].border_box, info.height_size.axis, true);
                    modified = true;
                }
            }
        }
        if (info.has_top_anchor) {
            const target = td_ap_findTargetAnchor(doc, layout_tree, infos, tree_order, is_oof, cb_of, q_nid, info.top_anchor.name);
            if (target != NULL_NODE) {
                const t_box_id = layout_tree.boxForDomNode(target);
                if (t_box_id != NULL_BOX) {
                    layout_tree.boxes.items[@as(usize, box_id)].border_box.y = td_ap_evalAnchorEdge(layout_tree.boxes.items[@as(usize, t_box_id)].border_box, info.top_anchor.axis, true);
                    modified = true;
                }
            }
        }
        if (info.has_left_anchor) {
            const target = td_ap_findTargetAnchor(doc, layout_tree, infos, tree_order, is_oof, cb_of, q_nid, info.left_anchor.name);
            if (target != NULL_NODE) {
                const t_box_id = layout_tree.boxForDomNode(target);
                if (t_box_id != NULL_BOX) {
                    layout_tree.boxes.items[@as(usize, box_id)].border_box.x = td_ap_evalAnchorEdge(layout_tree.boxes.items[@as(usize, t_box_id)].border_box, info.left_anchor.axis, false);
                    modified = true;
                }
            }
        }
        if (info.has_try_fallback && is_oof[qi]) {
            let eff_left_set = info.has_left_px;
            let eff_left = info.left_px;
            let eff_top_set = info.has_top_px;
            let eff_top = info.top_px;
            const cur_box = layout_tree.boxes.items[@as(usize, box_id)].border_box;
            const check_x = if (eff_left_set) eff_left else cur_box.x;
            const check_y = if (eff_top_set) eff_top else cur_box.y;
            let cb_w: f32 = ctx.viewport_w;
            let cb_h: f32 = ctx.viewport_h;
            const el_cb = cb_of[qi];
            if (el_cb != NULL_NODE) {
                const cb_bid = layout_tree.boxForDomNode(el_cb);
                if (cb_bid != NULL_BOX) {
                    const cbr = layout_tree.boxes.items[@as(usize, cb_bid)].padding_box;
                    if (cbr.width > 0.0) cb_w = cbr.width;
                    if (cbr.height > 0.0) cb_h = cbr.height;
                }
            }
            const overflows = (check_x + cur_box.width > cb_w) || (check_x < 0.0) || (check_y + cur_box.height > cb_h) || (check_y < 0.0);
            if (overflows) {
                // Find matching @position-try rule (prefer element's own shadow scope or parent shadow scope).
                const el_nd = &doc.nodes.items[qi];
                const el_parent = el_nd.parent;
                let tr_i: usize = try_rules.items.len;
                while (tr_i > 0) {
                    tr_i -= 1;
                    const tr = try_rules.items[tr_i];
                    if (!std.mem.eql(u8, tr.name, info.try_fallback)) continue;
                    const scope_ok = (tr.scope_host == NULL_NODE) || (tr.scope_host == q_nid) || (tr.scope_host == el_parent);
                    if (!scope_ok) continue;
                    if (tr.has_left) {
                        eff_left_set = true;
                        eff_left = tr.left_px;
                    }
                    if (tr.has_top) {
                        eff_top_set = true;
                        eff_top = tr.top_px;
                    }
                    break;
                }
            }
            if (eff_left_set) {
                layout_tree.boxes.items[@as(usize, box_id)].border_box.x = eff_left;
                modified = true;
            }
            if (eff_top_set) {
                layout_tree.boxes.items[@as(usize, box_id)].border_box.y = eff_top;
                modified = true;
            }
        }
        if (modified) {
            layout_tree.boxes.items[@as(usize, box_id)].syncBoxesFromBorderBox();
        }
    }
}
