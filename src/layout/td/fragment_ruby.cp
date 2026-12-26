// src/layout/td/fragment_ruby.cp
// Multicol balancing & 2D pagination, paged row flexboxes (`cap:css/pagerule`), ruby boxes, and scroll metrics.

import * as stylo from "cap:css/stylo";
import { parseAtPageGeometry } from "cap:css";
import * as taffy from "taffy";
import { Document, NodeType, NULL_NODE } from "../../dom/dom.cp";
import { NULL_BOX_ID } from "../box_builder.cp";
import { MoliLayoutTree, NULL_BOX, NULL_DOM_NODE } from "../layout_model.cp";
import {
    NULL_TAFFY_NODE,
    TaffyDriverCtx,
    td_getComputedValues,
    td_setStylePreservingTracks,
    td_vifcParentHasIbSplitAnonChild,
    td_shiftSubtreeXY,
    td_shiftSubtreeX,
} from "./ctx_measure.cp";
import { td_computeRelativeOffsets, td_maxClearedFloatBottom } from "./project_oof.cp";

fn td_rubyShiftLayoutSubtree(layout_tree: *MoliLayoutTree, box_id: u32, dx: f32, dy: f32) {
    if (box_id == NULL_BOX || @as(usize, box_id) >= layout_tree.boxes.items.len) return;
    if (dx == 0.0 && dy == 0.0) return;
    let lb = *layout_tree.boxes.items[@as(usize, box_id)];
    lb.border_box.x += dx;
    lb.border_box.y += dy;
    lb.padding_box.x += dx;
    lb.padding_box.y += dy;
    lb.content_box.x += dx;
    lb.content_box.y += dy;
    let cid = lb.first_child;
    while (cid != NULL_BOX) {
        td_rubyShiftLayoutSubtree(layout_tree, cid, dx, dy);
        cid = layout_tree.boxes.items[@as(usize, cid)].next_sibling;
    }
}

/// Pass 2 helper: balances `block-size: auto` multi-column containers across their column count
/// (honoring `break-inside: avoid` indivisible child heights) before Pass 2 relayout.
pub fn td_balanceAutoMulticolContainers(ctx: *TaffyDriverCtx): bool! {
    let changed = false;
    for (box_id of ctx.multicol_boxes.items) {
        if (@as(usize, box_id) >= ctx.box_tree.nodes.items.len || @as(usize, box_id) >= ctx.box_to_taffy.items.len) continue;
        const bnode = &ctx.box_tree.nodes.items[@as(usize, box_id)];
        const tid = ctx.box_to_taffy.items[@as(usize, box_id)];
        if (tid == NULL_TAFFY_NODE || bnode.dom_node == NULL_NODE) continue;
        if (@as(usize, bnode.dom_node) >= ctx.grid_placements.len) continue;
        const gp = ctx.grid_placements[@as(usize, bnode.dom_node)];
        if (gp.multicol_count < 2) continue;

        const st = ctx.taffy_tree.style(tid) catch continue;
        const is_vert = gp.is_vertical_wm;
        const is_auto_block = if (is_vert) st.size.width.isAuto() else st.size.height.isAuto();
        if (!is_auto_block) continue;

        let total_block: f32 = 0.0;
        let max_avoid_block: f32 = 0.0;
        let cid = bnode.first_child;
        let guard: u32 = 0;
        while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len && guard < 4096) : (guard += 1) {
            const cnode = &ctx.box_tree.nodes.items[@as(usize, cid)];
            if (!cnode.style.position.isOutOfFlow()) {
                const ctid = ctx.box_to_taffy.items[@as(usize, cid)];
                if (ctid != NULL_TAFFY_NODE) {
                    if (clay := ctx.taffy_tree.layout(ctid) catch null) {
                        const c_block = if (is_vert) clay.size.width else clay.size.height;
                        const c_ms = if (is_vert) clay.margin.left else clay.margin.top;
                        const c_me = if (is_vert) clay.margin.right else clay.margin.bottom;
                        total_block += c_ms + c_block + c_me;
                        const avoid = (cnode.dom_node != NULL_NODE
                            && @as(usize, cnode.dom_node) < ctx.grid_placements.len
                            && ctx.grid_placements[@as(usize, cnode.dom_node)].break_inside_avoid);
                        if (avoid && c_block > max_avoid_block) {
                            max_avoid_block = c_block;
                        }
                    }
                }
            }
            cid = cnode.next_sibling;
        }
        if (total_block <= 0.0) continue;

        const n_cols_f = @as(f32, @floatFromInt(gp.multicol_count));
        let balanced = @max(total_block / n_cols_f, max_avoid_block);
        const m_lay = ctx.taffy_tree.layout(tid) catch continue;
        if (ctx.page_content_height > 1.0 && !is_vert) {
            let abs_cy: f32 = m_lay.padding.top + m_lay.border.top;
            let anc_bid = box_id;
            let anc_g: u32 = 0;
            while (anc_bid != NULL_BOX_ID && @as(usize, anc_bid) < ctx.box_tree.nodes.items.len && anc_g < 64) : (anc_g += 1) {
                const anc_tid = ctx.box_to_taffy.items[@as(usize, anc_bid)];
                if (anc_tid != NULL_TAFFY_NODE) {
                    if (alay := ctx.taffy_tree.layout(anc_tid) catch null) {
                        abs_cy += alay.location.y;
                    }
                }
                const p_bid = ctx.box_tree.nodes.items[@as(usize, anc_bid)].parent;
                if (p_bid == anc_bid) break;
                anc_bid = p_bid;
            }
            const page_h = ctx.page_content_height;
            const page_off = if (abs_cy > 0.001) @mod(abs_cy, page_h) else 0.0;
            const rem_on_page = if (page_off > 0.001 && page_off < page_h - 0.001) (page_h - page_off) else page_h;
            if (balanced > rem_on_page || max_avoid_block > page_h) {
                balanced = rem_on_page;
            }
        }
        const pb_block: f32 = if (st.box_sizing == .BorderBox) (
            if (is_vert)
                m_lay.padding.left + m_lay.padding.right + m_lay.border.left + m_lay.border.right
            else
                m_lay.padding.top + m_lay.padding.bottom + m_lay.border.top + m_lay.border.bottom
        ) else 0.0;
        let mut_st = st;
        if (is_vert) {
            mut_st.size.width = taffy.Dimension.length(balanced + pb_block);
        } else {
            mut_st.size.height = taffy.Dimension.length(balanced + pb_block);
        }
        td_setStylePreservingTracks(ctx, tid, mut_st)?;
        changed = true;
    }
    return changed;
}

/// Step 4a2: Positions in-flow children of multi-column containers across column fragmentainers,
/// honoring `break-inside: avoid` and column-break margin truncation (CSS Break 3).
pub fn td_layoutMulticolBoxes(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const n_boxes = layout_tree.boxes.items.len;
    let bi: usize = 1;
    while (bi < n_boxes) : (bi += 1) {
        const dom_id = layout_tree.boxes.items[bi].dom_node;
        if (dom_id == NULL_NODE || @as(usize, dom_id) >= ctx.grid_placements.len) continue;
        const gp = ctx.grid_placements[@as(usize, dom_id)];
        if (gp.multicol_count < 2) continue;
        // Skip multicol containers whose IB-split anonymous inline runs and split blocks
        // were already laid out across columns by td_layoutVertical/HorizontalMultiLineIfc.
        if (td_vifcParentHasIbSplitAnonChild(ctx, layout_tree, @intCast(bi))) {
            if (cv := td_getComputedValues(ctx.styles, dom_id)) {
                const ws = cv.inherited_text.white_space;
                const disp = cv.box.display;
                if (ws != .NoWrap && ws != .Pre && disp != .Flex && disp != .InlineFlex && disp != .Grid && disp != .InlineGrid) {
                    continue;
                }
            }
        }

        const m_box = layout_tree.boxes.items[bi];
        const cx = m_box.content_box.x;
        const cy = m_box.content_box.y;
        const cw = m_box.content_box.width;
        const ch = m_box.content_box.height;

        const is_vert = gp.is_vertical_wm;
        let is_vrl = false;
        let is_auto_block = false;
        if (cv := td_getComputedValues(ctx.styles, dom_id)) {
            is_vrl = (cv.inherited_box.writing_mode == .VerticalRl);
            is_auto_block = if (is_vert) (cv.box.width.kind == .Auto) else (cv.box.height.kind == .Auto);
        }
        const col_fill_auto = gp.column_fill_auto;

        const n_cols_f = @as(f32, @floatFromInt(gp.multicol_count));
        const col_gap = @max(0.0, gp.multicol_gap_px);
        const col_inline = if (is_vert)
            @max(0.0, (ch - (n_cols_f - 1.0) * col_gap) / n_cols_f)
        else
            @max(0.0, (cw - (n_cols_f - 1.0) * col_gap) / n_cols_f);
        const col_stride = @round((col_inline + col_gap) * 64.0) / 64.0;

        // Nested page -> multicol 2D fragmentation (CSS Break 3 + CSS Multicol 1)
        if (ctx.page_content_height > 1.0 && !is_vert) {
            const page_h = ctx.page_content_height;
            const n_cols = gp.multicol_count;
            const first_page_off = if (cy > 0.001) @mod(cy, page_h) else 0.0;
            const rem_on_first_page = if (first_page_off > 0.001 && first_page_off < page_h - 0.001) (page_h - first_page_off) else page_h;
            let row_col_h: f32 = rem_on_first_page;
            if (!is_auto_block) {
                if (ch <= 0.0) continue;
                row_col_h = @min(ch, rem_on_first_page);
            } else {
                let max_avoid_block_p: f32 = 0.0;
                let total_block_p: f32 = 0.0;
                let scid_p = m_box.first_child;
                let sguard_p: u32 = 0;
                while (scid_p != NULL_BOX && layout_tree.isValidBox(scid_p) && sguard_p < 4096) : (sguard_p += 1) {
                    const sbox = layout_tree.boxes.items[@as(usize, scid_p)];
                    if (!sbox.is_out_of_flow && sbox.kind != .Inline && sbox.kind != .TextRun) {
                        const sb = sbox.border_box.height;
                        total_block_p += sbox.margin.top + sb + sbox.margin.bottom;
                        const s_avoid = (sbox.dom_node != NULL_NODE
                            && @as(usize, sbox.dom_node) < ctx.grid_placements.len
                            && ctx.grid_placements[@as(usize, sbox.dom_node)].break_inside_avoid);
                        if (s_avoid && sb > max_avoid_block_p) {
                            max_avoid_block_p = sb;
                        }
                    }
                    const s_next = sbox.next_sibling;
                    if (s_next == scid_p) break;
                    scid_p = s_next;
                }
                if (!col_fill_auto && total_block_p / n_cols_f <= rem_on_first_page + 0.001 && max_avoid_block_p <= rem_on_first_page + 0.001) {
                    const balanced_p = @max(total_block_p / n_cols_f, max_avoid_block_p);
                    row_col_h = @min(rem_on_first_page, @max(ch, balanced_p));
                } else {
                    row_col_h = rem_on_first_page;
                }
            }
            if (row_col_h <= 0.0) continue;

            let page_row_top: f32 = cy;
            let col_idx: u32 = 0;
            let cur_pos: f32 = 0.0;
            let prev_m_end: f32 = 0.0;

            let cid = m_box.first_child;
            let guard: u32 = 0;
            while (cid != NULL_BOX && layout_tree.isValidBox(cid) && guard < 4096) : (guard += 1) {
                const c_next = layout_tree.boxes.items[@as(usize, cid)].next_sibling;
                const c_box = layout_tree.boxes.items[@as(usize, cid)];
                if (!c_box.is_out_of_flow && c_box.kind != .Inline && c_box.kind != .TextRun) {
                    const bx = c_box.border_box.x;
                    const by = c_box.border_box.y;
                    const c_block = c_box.border_box.height;
                    const c_m_start = c_box.margin.top;
                    const c_m_end = c_box.margin.bottom;
                    const c_m_inline_start = c_box.margin.left;

                    const avoid_inside = (c_box.dom_node != NULL_NODE
                        && @as(usize, c_box.dom_node) < ctx.grid_placements.len
                        && ctx.grid_placements[@as(usize, c_box.dom_node)].break_inside_avoid);

                    if (cur_pos >= row_col_h - 0.001) {
                        if (col_idx + 1 < n_cols) {
                            col_idx += 1;
                        } else {
                            page_row_top += row_col_h;
                            row_col_h = if (!is_auto_block && (cy + ch) > page_row_top + 0.001) @min(page_h, (cy + ch) - page_row_top) else page_h;
                            col_idx = 0;
                        }
                        cur_pos = 0.0;
                        prev_m_end = 0.0;
                    }

                    const eff_m_start = if (cur_pos > 0.001) @max(0.0, c_m_start - prev_m_end) else c_m_start;
                    if (eff_m_start > 0.0 && (cur_pos > 0.001 || (col_idx == 0 && page_row_top <= cy + 0.001))) {
                        cur_pos += eff_m_start;
                        if (cur_pos >= row_col_h - 0.001) {
                            if (col_idx + 1 < n_cols) {
                                col_idx += 1;
                            } else {
                                page_row_top += row_col_h;
                                row_col_h = if (!is_auto_block && (cy + ch) > page_row_top + 0.001) @min(page_h, (cy + ch) - page_row_top) else page_h;
                                col_idx = 0;
                            }
                            cur_pos = 0.0;
                        }
                    }
                    prev_m_end = 0.0;

                    if (avoid_inside && cur_pos > 0.001 && cur_pos + c_block > row_col_h + 0.001) {
                        if (col_idx + 1 < n_cols) {
                            col_idx += 1;
                        } else {
                            page_row_top += row_col_h;
                            row_col_h = if (!is_auto_block && (cy + ch) > page_row_top + 0.001) @min(page_h, (cy + ch) - page_row_top) else page_h;
                            col_idx = 0;
                        }
                        cur_pos = 0.0;
                        prev_m_end = 0.0;
                    }

                    const col_off = @as(f32, @floatFromInt(col_idx)) * col_stride;
                    const target_x = cx + col_off + c_m_inline_start;
                    const target_y = page_row_top + cur_pos;
                    const dx = target_x - bx;
                    const dy = target_y - by;
                    if (@abs(dx) > 0.001 || @abs(dy) > 0.001) {
                        td_shiftSubtreeXY(layout_tree, cid, dx, dy, 0);
                    }

                    if (c_block > 0.0) {
                        const first_cap = @max(0.0, row_col_h - cur_pos);
                        if (c_block <= first_cap + 0.001) {
                            cur_pos += c_block;
                            if (cur_pos >= row_col_h - 0.001) {
                                if (col_idx + 1 < n_cols) {
                                    col_idx += 1;
                                } else {
                                    page_row_top += row_col_h;
                                    row_col_h = if (!is_auto_block && (cy + ch) > page_row_top + 0.001) @min(page_h, (cy + ch) - page_row_top) else page_h;
                                    col_idx = 0;
                                }
                                cur_pos = 0.0;
                            }
                        } else {
                            let rem = c_block - first_cap;
                            if (col_idx + 1 < n_cols) {
                                col_idx += 1;
                            } else {
                                page_row_top += row_col_h;
                                row_col_h = if (!is_auto_block && (cy + ch) > page_row_top + 0.001) @min(page_h, (cy + ch) - page_row_top) else page_h;
                                col_idx = 0;
                            }
                            let s_guard: u32 = 0;
                            while (rem > row_col_h + 0.001 && s_guard < 64) : (s_guard += 1) {
                                rem -= row_col_h;
                                if (col_idx + 1 < n_cols) {
                                    col_idx += 1;
                                } else {
                                    page_row_top += row_col_h;
                                    row_col_h = if (!is_auto_block && (cy + ch) > page_row_top + 0.001) @min(page_h, (cy + ch) - page_row_top) else page_h;
                                    col_idx = 0;
                                }
                            }
                            if (rem >= row_col_h - 0.001) {
                                if (col_idx + 1 < n_cols) {
                                    col_idx += 1;
                                } else {
                                    page_row_top += row_col_h;
                                    row_col_h = if (!is_auto_block && (cy + ch) > page_row_top + 0.001) @min(page_h, (cy + ch) - page_row_top) else page_h;
                                    col_idx = 0;
                                }
                                cur_pos = 0.0;
                            } else {
                                cur_pos = rem;
                            }
                        }
                    }

                    if (c_m_end > 0.0 && cur_pos > 0.001) {
                        if (cur_pos + c_m_end >= row_col_h - 0.001) {
                            if (col_idx + 1 < n_cols) {
                                col_idx += 1;
                            } else {
                                page_row_top += row_col_h;
                                row_col_h = if (!is_auto_block && (cy + ch) > page_row_top + 0.001) @min(page_h, (cy + ch) - page_row_top) else page_h;
                                col_idx = 0;
                            }
                            cur_pos = 0.0;
                            prev_m_end = 0.0;
                        } else {
                            cur_pos += c_m_end;
                            prev_m_end = c_m_end;
                        }
                    }
                }
                if (c_next == cid) break;
                cid = c_next;
            }

            const final_bottom = page_row_top + (if (col_idx > 0 || cur_pos > 0.001) row_col_h else 0.0);
            if (is_auto_block && final_bottom > cy + ch + 0.001) {
                const delta = final_bottom - (cy + ch);
                let cur_id: u32 = @intCast(bi);
                let pguard: u32 = 0;
                while (layout_tree.isValidBox(cur_id) && pguard < 64) : (pguard += 1) {
                    {
                        let fb = *layout_tree.boxes.items[@as(usize, cur_id)];
                        fb.border_box.height = @max(0.0, fb.border_box.height + delta);
                        fb.padding_box.height = @max(0.0, fb.padding_box.height + delta);
                        fb.content_box.height = @max(0.0, fb.content_box.height + delta);
                    }
                    let sib = layout_tree.boxes.items[@as(usize, cur_id)].next_sibling;
                    let sguard_sib: u32 = 0;
                    while (layout_tree.isValidBox(sib) && sguard_sib < 1024) : (sguard_sib += 1) {
                        const sbox = layout_tree.boxes.items[@as(usize, sib)];
                        if (!sbox.is_out_of_flow && !sbox.is_fixed) {
                            td_shiftSubtreeXY(layout_tree, sib, 0.0, delta, 0);
                        }
                        const next_s = sbox.next_sibling;
                        if (next_s == sib) break;
                        sib = next_s;
                    }
                    const par = layout_tree.boxes.items[@as(usize, cur_id)].parent;
                    if (!layout_tree.isValidBox(par)) break;
                    const par_dom = layout_tree.boxes.items[@as(usize, par)].dom_node;
                    if (par_dom != NULL_DOM_NODE) {
                        if (pcv := td_getComputedValues(ctx.styles, par_dom)) {
                            if (pcv.box.height.kind != .Auto) break;
                        }
                    }
                    cur_id = par;
                }
            }
            continue;
        }

        let col_block = if (is_vert) cw else ch;
        if (is_auto_block) {
            let max_avoid_block: f32 = 0.0;
            let total_block: f32 = 0.0;
            let scid = m_box.first_child;
            let sguard: u32 = 0;
            while (scid != NULL_BOX && layout_tree.isValidBox(scid) && sguard < 4096) : (sguard += 1) {
                const sbox = layout_tree.boxes.items[@as(usize, scid)];
                if (!sbox.is_out_of_flow && sbox.kind != .Inline && sbox.kind != .TextRun) {
                    const sb = if (is_vert) sbox.border_box.width else sbox.border_box.height;
                    const sm_s = if (is_vert) (if (is_vrl) sbox.margin.right else sbox.margin.left) else sbox.margin.top;
                    const sm_e = if (is_vert) (if (is_vrl) sbox.margin.left else sbox.margin.right) else sbox.margin.bottom;
                    total_block += sm_s + sb + sm_e;
                    const s_avoid = (sbox.dom_node != NULL_NODE
                        && @as(usize, sbox.dom_node) < ctx.grid_placements.len
                        && ctx.grid_placements[@as(usize, sbox.dom_node)].break_inside_avoid);
                    if (s_avoid && sb > max_avoid_block) {
                        max_avoid_block = sb;
                    }
                }
                const s_next = sbox.next_sibling;
                if (s_next == scid) break;
                scid = s_next;
            }
            const auto_block = if (col_fill_auto)
                @max(col_block, max_avoid_block)
            else
                @max(total_block / n_cols_f, max_avoid_block);
            if (auto_block > col_block + 0.001) {
                const delta = auto_block - col_block;
                col_block = auto_block;
                if (is_vert) {
                    layout_tree.boxes.items[bi].content_box.width = col_block;
                    layout_tree.boxes.items[bi].border_box.width += delta;
                } else {
                    layout_tree.boxes.items[bi].content_box.height = col_block;
                    layout_tree.boxes.items[bi].border_box.height += delta;
                }
            }
        }
        if (col_block <= 0.0) continue;

        let col_idx: u32 = 0;
        let cur_pos: f32 = 0.0;
        let prev_m_end: f32 = 0.0;

        let cid = m_box.first_child;
        let guard: u32 = 0;
        while (cid != NULL_BOX && layout_tree.isValidBox(cid) && guard < 4096) : (guard += 1) {
            const c_next = layout_tree.boxes.items[@as(usize, cid)].next_sibling;
            const c_box = layout_tree.boxes.items[@as(usize, cid)];
            if (!c_box.is_out_of_flow && c_box.kind != .Inline && c_box.kind != .TextRun) {
                const bx = c_box.border_box.x;
                const by = c_box.border_box.y;
                const bw = c_box.border_box.width;
                const bh = c_box.border_box.height;

                const c_block = if (is_vert) bw else bh;
                const c_m_start = if (is_vert) (if (is_vrl) c_box.margin.right else c_box.margin.left) else c_box.margin.top;
                const c_m_end = if (is_vert) (if (is_vrl) c_box.margin.left else c_box.margin.right) else c_box.margin.bottom;
                const c_m_inline_start = if (is_vert) c_box.margin.top else c_box.margin.left;

                const avoid_inside = (c_box.dom_node != NULL_NODE
                    && @as(usize, c_box.dom_node) < ctx.grid_placements.len
                    && ctx.grid_placements[@as(usize, c_box.dom_node)].break_inside_avoid);

                let grid_breaks: [64]f32 = [0.0; 64];
                let grid_break_cnt: usize = 0;
                let is_grid_child = false;
                if (c_box.dom_node != NULL_NODE) {
                    if (c_cv := td_getComputedValues(ctx.styles, c_box.dom_node)) {
                        is_grid_child = (c_cv.box.display == .Grid || c_cv.box.display == .InlineGrid);
                    }
                }
                if (is_grid_child && c_block > 0.0) {
                    let band_s: [64]f32 = [0.0; 64];
                    let band_e: [64]f32 = [0.0; 64];
                    let band_cnt: usize = 0;
                    let gcid = c_box.first_child;
                    let gguard: u32 = 0;
                    while (gcid != NULL_BOX && layout_tree.isValidBox(gcid) && gguard < 4096) : (gguard += 1) {
                        const gc_box = layout_tree.boxes.items[@as(usize, gcid)];
                        if (!gc_box.is_out_of_flow && gc_box.kind != .Inline && gc_box.kind != .TextRun) {
                            const gc_b = if (is_vert) gc_box.border_box.width else gc_box.border_box.height;
                            if (gc_b > 0.0 && band_cnt < 64) {
                                const rel_s_raw = if (is_vert) (
                                    if (is_vrl) ((bx + bw) - (gc_box.border_box.x + gc_box.border_box.width)) else (gc_box.border_box.x - bx)
                                ) else (gc_box.border_box.y - by);
                                const rel_s = @max(0.0, rel_s_raw);
                                const rel_e = @min(c_block, rel_s_raw + gc_b);
                                if (rel_e > rel_s + 0.001) {
                                    let ins = band_cnt;
                                    while (ins > 0 && band_s[ins - 1] > rel_s) : (ins -= 1) {
                                        band_s[ins] = band_s[ins - 1];
                                        band_e[ins] = band_e[ins - 1];
                                    }
                                    band_s[ins] = rel_s;
                                    band_e[ins] = rel_e;
                                    band_cnt += 1;
                                }
                            }
                        }
                        const gc_next = gc_box.next_sibling;
                        if (gc_next == gcid) break;
                        gcid = gc_next;
                    }
                    if (band_cnt > 0) {
                        let cur_e = band_e[0];
                        let bi_m: usize = 1;
                        while (bi_m < band_cnt) : (bi_m += 1) {
                            if (band_s[bi_m] < cur_e - 0.5) {
                                cur_e = @max(cur_e, band_e[bi_m]);
                            } else {
                                if (band_s[bi_m] > 0.5 && band_s[bi_m] < c_block - 0.5 && grid_break_cnt < 63) {
                                    grid_breaks[grid_break_cnt] = band_s[bi_m];
                                    grid_break_cnt += 1;
                                }
                                cur_e = band_e[bi_m];
                            }
                        }
                        if (grid_break_cnt < 64) {
                            grid_breaks[grid_break_cnt] = c_block;
                            grid_break_cnt += 1;
                        }
                    }
                }

                if (cur_pos >= col_block - 0.001) {
                    col_idx += 1;
                    cur_pos = 0.0;
                    prev_m_end = 0.0;
                }

                // CSS Break 3 / CSS 2.1: collapse adjacent sibling block margins;
                // a column break truncates the trailing margin (prev_m_end = 0).
                const eff_m_start = if (cur_pos > 0.001) @max(0.0, c_m_start - prev_m_end) else c_m_start;
                if (eff_m_start > 0.0 && (cur_pos > 0.001 || col_idx == 0)) {
                    cur_pos += eff_m_start;
                    if (cur_pos >= col_block - 0.001) {
                        col_idx += 1;
                        cur_pos = 0.0;
                    }
                }
                prev_m_end = 0.0;

                if (avoid_inside && cur_pos > 0.001 && cur_pos + c_block > col_block + 0.001) {
                    col_idx += 1;
                    cur_pos = 0.0;
                    prev_m_end = 0.0;
                }

                if (grid_break_cnt > 0 && cur_pos > 0.001 && !avoid_inside) {
                    const first_break = grid_breaks[0];
                    if (first_break > (col_block - cur_pos) + 0.5) {
                        col_idx += 1;
                        cur_pos = 0.0;
                        prev_m_end = 0.0;
                    }
                }

                const col_off = @as(f32, @floatFromInt(col_idx)) * col_stride;
                const target_x = if (is_vert) (
                    if (is_vrl) (cx + col_block - cur_pos - c_block) else (cx + cur_pos)
                ) else (cx + col_off + c_m_inline_start);
                const target_y = if (is_vert) (cy + col_off + c_m_inline_start) else (cy + cur_pos);

                const dx = target_x - bx;
                const dy = target_y - by;
                if (@abs(dx) > 0.001 || @abs(dy) > 0.001) {
                    td_shiftSubtreeXY(layout_tree, cid, dx, dy, 0);
                }

                if (c_block > 0.0) {
                    const first_cap = @max(0.0, col_block - cur_pos);
                    if (c_block <= first_cap + 0.001) {
                        cur_pos += c_block;
                        if (cur_pos >= col_block - 0.001) {
                            col_idx += 1;
                            cur_pos = 0.0;
                        }
                    } else if (grid_break_cnt > 0) {
                        let consumed: f32 = 0.0;
                        let s_guard: u32 = 0;
                        while (consumed < c_block - 0.001 && s_guard < 64) : (s_guard += 1) {
                            const slice_cap = if (s_guard == 0) first_cap else col_block;
                            let best_bp: f32 = 0.0;
                            let bki: usize = 0;
                            while (bki < grid_break_cnt) : (bki += 1) {
                                const bp = grid_breaks[bki];
                                if (bp > consumed + 0.5 && bp - consumed <= slice_cap + 0.5) {
                                    best_bp = bp;
                                }
                            }
                            const slice_len = if (best_bp > consumed + 0.5) (best_bp - consumed) else @min(c_block - consumed, slice_cap);
                            if (slice_len <= 0.001) {
                                if (s_guard == 0) {
                                    col_idx += 1;
                                    cur_pos = 0.0;
                                    continue;
                                } else {
                                    break;
                                }
                            }
                            consumed += slice_len;
                            if (consumed < c_block - 0.001) {
                                col_idx += 1;
                                cur_pos = 0.0;
                            } else {
                                const end_pos = if (s_guard == 0) (cur_pos + slice_len) else slice_len;
                                if (end_pos >= col_block - 0.001) {
                                    col_idx += 1;
                                    cur_pos = 0.0;
                                } else {
                                    cur_pos = end_pos;
                                }
                            }
                        }
                    } else {
                        // Even break-inside:avoid boxes fragment when taller than a
                        // fragmentainer at the top of a column (CSS Break 3 §3.1).
                        let rem = c_block - first_cap;
                        col_idx += 1;
                        let s_guard: u32 = 0;
                        while (rem > col_block + 0.001 && s_guard < 64) : (s_guard += 1) {
                            rem -= col_block;
                            col_idx += 1;
                        }
                        if (rem >= col_block - 0.001) {
                            col_idx += 1;
                            cur_pos = 0.0;
                        } else {
                            cur_pos = rem;
                        }
                    }
                }

                if (c_m_end > 0.0 && cur_pos > 0.001) {
                    if (cur_pos + c_m_end >= col_block - 0.001) {
                        col_idx += 1;
                        cur_pos = 0.0;
                        prev_m_end = 0.0;
                    } else {
                        cur_pos += c_m_end;
                        prev_m_end = c_m_end;
                    }
                }
            }
            if (c_next == cid) break;
            cid = c_next;
        }
    }
}

/// Extracts `@page { size: ...; margin: ...; }` content height using `cap:css/pagerule.parseAtPageGeometry`.
fn td_parsePageContentHeightFromCss(css: []const u8): f32 {
    const geom = parseAtPageGeometry(css, 0.0, 0.0);
    if (geom.has_explicit_size) {
        const ch = geom.contentHeightPx();
        if (ch > 1.0) return ch;
    }
    return 0.0;
}

pub fn td_parsePageContentHeight(doc: *const Document): f32 {
    let page_h: f32 = 0.0;
    let ni: usize = 1;
    while (ni < doc.nodes.items.len) : (ni += 1) {
        const nd = &doc.nodes.items[ni];
        if (nd.node_type != NodeType.Element || !nd.hasTag("style")) continue;
        let cid = nd.first_child;
        let guard: u32 = 0;
        while (cid != NULL_NODE && @as(usize, cid) < doc.nodes.items.len && guard < 1024) : (guard += 1) {
            const cnd = &doc.nodes.items[@as(usize, cid)];
            if (cnd.node_type == NodeType.Text && cnd.text_content.len > 0) {
                const ph = td_parsePageContentHeightFromCss(cnd.text_content);
                if (ph > 0.0) page_h = ph;
            }
            cid = cnd.next_sibling;
        }
    }
    return page_h;
}

struct PagedFlexLine {
    start_idx: usize = 0,
    end_idx: usize = 0,
    orig_top: f32 = 0.0,
    orig_bot: f32 = 0.0,
}

/// Step 4a2b: Applies CSS Flexbox 1 §12 / CSS Break 3 pagination to horizontal row flex containers
/// when the document specifies an explicit `@page { size: ... }` page height:
/// - truncates `row-gap` crossing a page break,
/// - pushes individual flex items crossing a page break onto the next page and enlarges the flex line,
/// - propagates the container height delta to auto-height ancestors and following in-flow siblings.
pub fn td_layoutPagedRowFlexboxes(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const page_h = td_parsePageContentHeight(ctx.doc);
    if (page_h <= 1.0) return;

    let bi: usize = 0;
    while (bi < ctx.box_tree.nodes.items.len) : (bi += 1) {
        const bnode = &ctx.box_tree.nodes.items[bi];
        if (bnode.is_anonymous || bnode.dom_node == NULL_NODE) continue;
        if (bnode.style.display != .Flex && bnode.style.display != .InlineFlex) continue;
        const fd = bnode.style.taffy_style.flex_direction;
        if (fd != .Row && fd != .RowReverse) continue;
        const fcv = td_getComputedValues(ctx.styles, bnode.dom_node) ?? continue;
        if (fcv.inherited_box.writing_mode != .HorizontalTb) continue;

        const lbox_id = layout_tree.boxForDomNode(bnode.dom_node);
        if (!layout_tree.isValidBox(lbox_id)) continue;
        // Skip nested flex containers (outer flex with flex children, or inner flex inside flex)
        // which are handled by break-before propagation / nested flex fragmentation.
        if (bnode.parent != NULL_BOX_ID && @as(usize, bnode.parent) < ctx.box_tree.nodes.items.len) {
            const p_disp = ctx.box_tree.nodes.items[@as(usize, bnode.parent)].style.display;
            if (p_disp == .Flex || p_disp == .InlineFlex) continue;
        }
        let has_nested_flex_child = false;
        let chk_bc = bnode.first_child;
        while (chk_bc != NULL_BOX_ID && @as(usize, chk_bc) < ctx.box_tree.nodes.items.len) {
            const ch_b = &ctx.box_tree.nodes.items[@as(usize, chk_bc)];
            if (ch_b.style.display == .Flex || ch_b.style.display == .InlineFlex) {
                has_nested_flex_child = true;
                break;
            }
            if (ch_b.next_sibling == chk_bc) break;
            chk_bc = ch_b.next_sibling;
        }
        if (has_nested_flex_child) continue;
        const is_row_rev = (fd == .RowReverse);

        let items: [256]u32 = [0; 256];
        let item_count: usize = 0;
        let cid = layout_tree.boxes.items[@as(usize, lbox_id)].first_child;
        let cguard: u32 = 0;
        while (layout_tree.isValidBox(cid) && cguard < 1024) : (cguard += 1) {
            const cbox = layout_tree.boxes.items[@as(usize, cid)];
            if (!cbox.is_out_of_flow && !cbox.is_fixed) {
                if (item_count < 256) {
                    items[item_count] = cid;
                    item_count += 1;
                }
            }
            const next_c = cbox.next_sibling;
            if (next_c == cid) break;
            cid = next_c;
        }
        if (item_count == 0) continue;

        let lines: [128]PagedFlexLine = undefined;
        let line_count: usize = 0;
        let ii: usize = 0;
        while (ii < item_count && line_count < 128) {
            const line_start = ii;
            const first_b = layout_tree.boxes.items[@as(usize, items[ii])];
            let l_top = first_b.border_box.y - first_b.margin.top;
            let l_bot = first_b.border_box.bottom() + first_b.margin.bottom;
            let prev_x = first_b.border_box.x;
            let prev_r = first_b.border_box.right();
            ii += 1;
            while (ii < item_count) : (ii += 1) {
                const cb = layout_tree.boxes.items[@as(usize, items[ii])];
                const wrapped = if (is_row_rev)
                    (cb.border_box.right() > prev_x + 0.5)
                else
                    (cb.border_box.x < prev_r - 0.5);
                if (wrapped) break;
                const ct = cb.border_box.y - cb.margin.top;
                const cbot = cb.border_box.bottom() + cb.margin.bottom;
                if (ct < l_top) l_top = ct;
                if (cbot > l_bot) l_bot = cbot;
                prev_x = cb.border_box.x;
                prev_r = cb.border_box.right();
            }
            lines[line_count] = PagedFlexLine{
                start_idx: line_start,
                end_idx: ii,
                orig_top: l_top,
                orig_bot: l_bot,
            };
            line_count += 1;
        }
        if (line_count == 0) continue;

        let cum_dy: f32 = 0.0;
        let virt_y: f32 = lines[0].orig_top;
        let li: usize = 0;
        while (li < line_count) : (li += 1) {
            if (li > 0) {
                const gap = lines[li].orig_top - lines[li - 1].orig_bot;
                if (gap > 0.5) {
                    const prev_page = if (virt_y > 0.01) @floor((virt_y - 0.01) / page_h) else 0.0;
                    const page_end = (prev_page + 1.0) * page_h;
                    if (virt_y < page_end - 0.01 && virt_y + gap > page_end + 0.01) {
                        cum_dy -= gap;
                        virt_y = page_end;
                    } else {
                        virt_y += gap;
                    }
                }
            }

            if (@abs(cum_dy) > 0.01) {
                let k: usize = lines[li].start_idx;
                while (k < lines[li].end_idx) : (k += 1) {
                    td_shiftSubtreeXY(layout_tree, items[k], 0.0, cum_dy, 0);
                }
            }

            const cur_line_top = lines[li].orig_top + cum_dy;
            let cur_line_bot = lines[li].orig_bot + cum_dy;
            const n_in_line = lines[li].end_idx - lines[li].start_idx;

            if (n_in_line > 1) {
                let new_line_bot = cur_line_bot;
                let k: usize = lines[li].start_idx;
                while (k < lines[li].end_idx) : (k += 1) {
                    const it_box = layout_tree.boxes.items[@as(usize, items[k])];
                    const it_top = it_box.border_box.y;
                    const it_bot = it_box.border_box.bottom();
                    const it_h = it_box.border_box.height;
                    if (it_h > 0.0 && it_h <= page_h + 0.01) {
                        const it_page = if (it_top > -0.01) @floor((it_top + 0.01) / page_h) else 0.0;
                        const it_page_end = (it_page + 1.0) * page_h;
                        if (it_top < it_page_end - 0.01 && it_bot > it_page_end + 0.01) {
                            const push_dy = it_page_end - it_top;
                            td_shiftSubtreeXY(layout_tree, items[k], 0.0, push_dy, 0);
                            const pushed_outer_bot = it_page_end + it_h + it_box.margin.bottom;
                            if (pushed_outer_bot > new_line_bot) {
                                new_line_bot = pushed_outer_bot;
                            }
                        }
                    }
                }
                if (new_line_bot > cur_line_bot + 0.01) {
                    cum_dy += (new_line_bot - cur_line_bot);
                    cur_line_bot = new_line_bot;
                }
                if (cur_line_bot > virt_y) {
                    virt_y = cur_line_bot;
                }
            } else {
                const line_h = @max(0.0, cur_line_bot - cur_line_top);
                const vp = if (virt_y > -0.01) @floor((virt_y + 0.01) / page_h) else 0.0;
                const vp_start = vp * page_h;
                const vp_end = (vp + 1.0) * page_h;
                if (line_h > 0.0 && line_h <= page_h + 0.01 && virt_y > vp_start + 0.01 && virt_y + line_h > vp_end + 0.01) {
                    virt_y = vp_end + line_h;
                } else {
                    virt_y += line_h;
                }
            }
        }

        if (@abs(cum_dy) > 0.01 && fcv.box.height.kind == .Auto) {
            let cur_id = lbox_id;
            let pguard: u32 = 0;
            while (layout_tree.isValidBox(cur_id) && pguard < 64) : (pguard += 1) {
                {
                    let fb = *layout_tree.boxes.items[@as(usize, cur_id)];
                    fb.border_box.height = @max(0.0, fb.border_box.height + cum_dy);
                    fb.padding_box.height = @max(0.0, fb.padding_box.height + cum_dy);
                    fb.content_box.height = @max(0.0, fb.content_box.height + cum_dy);
                }
                let sib = layout_tree.boxes.items[@as(usize, cur_id)].next_sibling;
                let sguard: u32 = 0;
                while (layout_tree.isValidBox(sib) && sguard < 1024) : (sguard += 1) {
                    const sbox = layout_tree.boxes.items[@as(usize, sib)];
                    if (!sbox.is_out_of_flow && !sbox.is_fixed) {
                        td_shiftSubtreeXY(layout_tree, sib, 0.0, cum_dy, 0);
                    }
                    const next_s = sbox.next_sibling;
                    if (next_s == sib) break;
                    sib = next_s;
                }
                const par = layout_tree.boxes.items[@as(usize, cur_id)].parent;
                if (!layout_tree.isValidBox(par)) break;
                const par_dom = layout_tree.boxes.items[@as(usize, par)].dom_node;
                if (par_dom != NULL_DOM_NODE) {
                    if (pcv := td_getComputedValues(ctx.styles, par_dom)) {
                        if (pcv.box.height.kind != .Auto) break;
                    }
                }
                cur_id = par;
            }
        }
    }
}

fn td_rubyAnnotationHeight(ctx: *const TaffyDriverCtx, layout_tree: *const MoliLayoutTree, rt_box_id: u32): f32 {
    const rt_lb = layout_tree.boxes.items[@as(usize, rt_box_id)];
    const fallback_h: f32 = if (rt_lb.border_box.height > 0.0) rt_lb.border_box.height else 8.0;
    let has_visible_text = false;
    let has_elem = false;
    let max_elem_h: f32 = 0.0;
    let ch = rt_lb.first_child;
    while (ch != NULL_BOX) {
        const cbox = layout_tree.boxes.items[@as(usize, ch)];
        if (cbox.kind == .TextRun) {
            if (cbox.dom_node != NULL_NODE && @as(usize, cbox.dom_node) < ctx.doc.nodes.items.len) {
                const tnode = &ctx.doc.nodes.items[@as(usize, cbox.dom_node)];
                if (tnode.node_type == NodeType.Text) {
                    const txt = tnode.text_content;
                    for (b of txt) {
                        if (b != ' ' && b != '\t' && b != '\n' && b != '\r' && b != 0x0c) {
                            has_visible_text = true;
                            break;
                        }
                    }
                }
            }
        } else if (!cbox.is_out_of_flow && cbox.dom_node != NULL_NODE && @as(usize, cbox.dom_node) < ctx.doc.nodes.items.len) {
            const cnode = &ctx.doc.nodes.items[@as(usize, cbox.dom_node)];
            if (cnode.node_type == NodeType.Element) {
                has_elem = true;
                if (cbox.border_box.height > max_elem_h) {
                    max_elem_h = cbox.border_box.height;
                }
            }
        }
        ch = cbox.next_sibling;
    }
    if (!has_visible_text && has_elem && max_elem_h > 0.0 && max_elem_h < fallback_h) {
        return max_elem_h;
    }
    return fallback_h;
}

pub fn td_layoutRubyBoxes(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const n_boxes = layout_tree.boxes.items.len;
    let bi: usize = 1;
    while (bi < n_boxes) : (bi += 1) {
        const dom_id = layout_tree.boxes.items[bi].dom_node;
        if (dom_id == NULL_NODE || @as(usize, dom_id) >= ctx.doc.nodes.items.len) continue;
        const dnode = &ctx.doc.nodes.items[@as(usize, dom_id)];
        if (dnode.node_type != NodeType.Element || !dnode.hasTag("ruby")) continue;

        const ruby_rp: u8 = if (@as(usize, dom_id) < ctx.grid_placements.len)
            ctx.grid_placements[@as(usize, dom_id)].ruby_position
        else
            0;

        // Collect annotation containers (direct `<rtc>` or direct `<rt>` children, skipping out-of-flow).
        let ruby_box = layout_tree.boxes.items[bi];
        let over_cursor_y: f32 = ruby_box.border_box.y;
        let max_base_h: f32 = 0.0;
        let has_ruby_base = false;
        let bcid = ruby_box.first_child;
        while (bcid != NULL_BOX) {
            const b_next = layout_tree.boxes.items[@as(usize, bcid)].next_sibling;
            const b_box = layout_tree.boxes.items[@as(usize, bcid)];
            let b_is_annot = false;
            let b_skip = b_box.is_out_of_flow;
            if (b_box.dom_node != NULL_NODE && @as(usize, b_box.dom_node) < ctx.doc.nodes.items.len) {
                const b_dnode = &ctx.doc.nodes.items[@as(usize, b_box.dom_node)];
                if (b_dnode.node_type == NodeType.Element && (b_dnode.hasTag("rt") || b_dnode.hasTag("rtc"))) {
                    b_is_annot = true;
                }
                if (!b_skip) {
                    if (bcv := td_getComputedValues(ctx.styles, b_box.dom_node)) {
                        if (bcv.position.position == .Absolute || bcv.position.position == .Fixed || bcv.box.float_mode != .None) {
                            b_skip = true;
                        }
                    }
                }
            }
            if (!b_is_annot && !b_skip) {
                if (b_box.border_box.height > max_base_h) {
                    max_base_h = b_box.border_box.height;
                    has_ruby_base = true;
                }
            }
            bcid = b_next;
        }
        const ruby_old_h: f32 = ruby_box.border_box.height;
        const ruby_inflate: f32 = if (has_ruby_base && max_base_h > 0.0 && ruby_old_h > max_base_h) (ruby_old_h - max_base_h) else 0.0;
        if (ruby_inflate > 0.0) {
            let bcid2 = ruby_box.first_child;
            while (bcid2 != NULL_BOX) {
                const b_next2 = layout_tree.boxes.items[@as(usize, bcid2)].next_sibling;
                const b_box2 = layout_tree.boxes.items[@as(usize, bcid2)];
                let b_is_annot2 = false;
                let b_skip2 = b_box2.is_out_of_flow;
                if (b_box2.dom_node != NULL_NODE && @as(usize, b_box2.dom_node) < ctx.doc.nodes.items.len) {
                    const b_dnode2 = &ctx.doc.nodes.items[@as(usize, b_box2.dom_node)];
                    if (b_dnode2.node_type == NodeType.Element && (b_dnode2.hasTag("rt") || b_dnode2.hasTag("rtc"))) {
                        b_is_annot2 = true;
                    }
                    if (!b_skip2) {
                        if (bcv2 := td_getComputedValues(ctx.styles, b_box2.dom_node)) {
                            if (bcv2.position.position == .Absolute || bcv2.position.position == .Fixed || bcv2.box.float_mode != .None) {
                                b_skip2 = true;
                            }
                        }
                    }
                }
                if (!b_is_annot2 && !b_skip2 && b_box2.border_box.y > ruby_box.border_box.y) {
                    const max_up = b_box2.border_box.y - ruby_box.border_box.y;
                    const dy = if (ruby_inflate < max_up) ruby_inflate else max_up;
                    td_rubyShiftLayoutSubtree(layout_tree, bcid2, 0.0, -dy);
                }
                bcid2 = b_next2;
            }
            layout_tree.boxes.items[bi].content_box.height = @max(0.0, layout_tree.boxes.items[bi].content_box.height - ruby_inflate);
            layout_tree.boxes.items[bi].padding_box.height = @max(0.0, layout_tree.boxes.items[bi].padding_box.height - ruby_inflate);
            layout_tree.boxes.items[bi].border_box.height = @max(0.0, layout_tree.boxes.items[bi].border_box.height - ruby_inflate);
            ruby_box = layout_tree.boxes.items[bi];
        }
        let under_cursor_y: f32 = if (has_ruby_base && max_base_h > 0.0) (ruby_box.border_box.y + max_base_h) else (ruby_box.border_box.y + ruby_box.border_box.height);
        let prev_is_over: bool? = null;
        let has_positioned_rt = false;

        let cid = ruby_box.first_child;
        while (cid != NULL_BOX) {
            const c_next = layout_tree.boxes.items[@as(usize, cid)].next_sibling;
            const c_dom = layout_tree.boxes.items[@as(usize, cid)].dom_node;
            if (c_dom != NULL_NODE && @as(usize, c_dom) < ctx.doc.nodes.items.len) {
                const c_dnode = &ctx.doc.nodes.items[@as(usize, c_dom)];
                const is_rt = (c_dnode.node_type == NodeType.Element && c_dnode.hasTag("rt"));
                const is_rtc = (c_dnode.node_type == NodeType.Element && c_dnode.hasTag("rtc"));
                if (is_rt || is_rtc) {
                    let skip_oof = layout_tree.boxes.items[@as(usize, cid)].is_out_of_flow;
                    if (!skip_oof) {
                        if (cv := td_getComputedValues(ctx.styles, c_dom)) {
                            if (cv.position.position == .Absolute || cv.position.position == .Fixed || cv.box.float_mode != .None) {
                                skip_oof = true;
                            }
                        }
                    }
                    if (!skip_oof) {
                        const eff_rp: u8 = if (is_rtc && @as(usize, c_dom) < ctx.grid_placements.len)
                            ctx.grid_placements[@as(usize, c_dom)].ruby_position
                        else
                            ruby_rp;
                        let is_over = true;
                        if (eff_rp == 1) {
                            is_over = true;
                        } else if (eff_rp == 2) {
                            is_over = false;
                        } else if (eff_rp == 3) {
                            if (po := prev_is_over) {
                                is_over = !po;
                            } else {
                                is_over = false;
                            }
                        } else {
                            if (po := prev_is_over) {
                                is_over = !po;
                            } else {
                                is_over = true;
                            }
                        }
                        prev_is_over = is_over;

                        if (is_rt) {
                            let rel_dx: f32 = 0.0;
                            let rel_dy: f32 = 0.0;
                            if (cv := td_getComputedValues(ctx.styles, c_dom)) {
                                if (cv.position.position == .Relative) {
                                    const rel = td_computeRelativeOffsets(cv, ruby_box.content_box.width, null);
                                    rel_dx = rel.dx;
                                    rel_dy = rel.dy;
                                }
                            }
                            const rt_lb = layout_tree.boxes.items[@as(usize, cid)];
                            const rt_h = td_rubyAnnotationHeight(ctx, layout_tree, cid);
                            const target_x = ruby_box.content_box.x + rel_dx;
                            let target_y: f32 = 0.0;
                            if (is_over) {
                                target_y = over_cursor_y - rt_h + rel_dy;
                                over_cursor_y -= rt_h;
                            } else {
                                target_y = under_cursor_y + rel_dy;
                                under_cursor_y += rt_h;
                            }
                            td_rubyShiftLayoutSubtree(layout_tree, cid, target_x - rt_lb.border_box.x, target_y - rt_lb.border_box.y);
                            has_positioned_rt = true;
                        } else {
                            // `<rtc>`: position each in-flow `<rt>` child inside `<rtc>` on this container's level.
                            let max_level_h: f32 = 0.0;
                            let gcid = layout_tree.boxes.items[@as(usize, cid)].first_child;
                            while (gcid != NULL_BOX) {
                                const gc_next = layout_tree.boxes.items[@as(usize, gcid)].next_sibling;
                                const gc_dom = layout_tree.boxes.items[@as(usize, gcid)].dom_node;
                                if (gc_dom != NULL_NODE && @as(usize, gc_dom) < ctx.doc.nodes.items.len) {
                                    const gc_dnode = &ctx.doc.nodes.items[@as(usize, gc_dom)];
                                    if (gc_dnode.node_type == NodeType.Element && gc_dnode.hasTag("rt")) {
                                        let gc_skip = layout_tree.boxes.items[@as(usize, gcid)].is_out_of_flow;
                                        if (!gc_skip) {
                                            if (gcv := td_getComputedValues(ctx.styles, gc_dom)) {
                                                if (gcv.position.position == .Absolute || gcv.position.position == .Fixed || gcv.box.float_mode != .None) {
                                                    gc_skip = true;
                                                }
                                            }
                                        }
                                        if (!gc_skip) {
                                            const rt_lb = layout_tree.boxes.items[@as(usize, gcid)];
                                            const rt_h = if (rt_lb.border_box.height > 0.0) rt_lb.border_box.height else 8.0;
                                            if (rt_h > max_level_h) max_level_h = rt_h;
                                            const target_x = ruby_box.content_box.x;
                                            const target_y = if (is_over) (over_cursor_y - rt_h) else under_cursor_y;
                                            td_rubyShiftLayoutSubtree(layout_tree, gcid, target_x - rt_lb.border_box.x, target_y - rt_lb.border_box.y);
                                            has_positioned_rt = true;
                                        }
                                    }
                                }
                                gcid = gc_next;
                            }
                            if (max_level_h > 0.0) {
                                if (is_over) {
                                    over_cursor_y -= max_level_h;
                                } else {
                                    under_cursor_y += max_level_h;
                                }
                            }
                        }
                    }
                }
            }
            cid = c_next;
        }

        if (!has_positioned_rt) continue;

        // Expand enclosing block container so over/under ruby annotations do not overflow the block.
        let anc_id = layout_tree.boxes.items[bi].parent;
        while (anc_id != NULL_BOX) {
            const anc = &layout_tree.boxes.items[@as(usize, anc_id)];
            if (anc.kind != .Inline && anc.kind != .TextRun) {
                break;
            }
            anc_id = anc.parent;
        }
        if (anc_id != NULL_BOX) {
            const anc_dom = layout_tree.boxes.items[@as(usize, anc_id)].dom_node;
            let anc_auto_h = true;
            if (anc_dom != NULL_NODE) {
                if (acv := td_getComputedValues(ctx.styles, anc_dom)) {
                    anc_auto_h = (acv.box.height.kind == .Auto);
                }
            }
            if (anc_auto_h && ruby_inflate > 0.0) {
                const cur_cb_y = layout_tree.boxes.items[@as(usize, anc_id)].content_box.y;
                const cur_cb_h = layout_tree.boxes.items[@as(usize, anc_id)].content_box.height;
                let min_cb_h: f32 = @max(0.0, cur_cb_h - ruby_inflate);
                if (anc_dom != NULL_NODE) {
                    let anc_box_id: u32 = NULL_BOX_ID;
                    let sbi: usize = 1;
                    while (sbi < ctx.box_tree.nodes.items.len) : (sbi += 1) {
                        if (ctx.box_tree.nodes.items[sbi].dom_node == anc_dom && !ctx.box_tree.nodes.items[sbi].is_anonymous) {
                            anc_box_id = @intCast(sbi);
                            break;
                        }
                    }
                    if (anc_box_id != NULL_BOX_ID) {
                        if (cleared_b := td_maxClearedFloatBottom(ctx, layout_tree, anc_box_id)) {
                            if (cleared_b > cur_cb_y) {
                                const floor_h = cleared_b - cur_cb_y;
                                if (floor_h > min_cb_h) min_cb_h = floor_h;
                            }
                        }
                    }
                }
                const shrink = cur_cb_h - min_cb_h;
                if (shrink > 0.0) {
                    layout_tree.boxes.items[@as(usize, anc_id)].content_box.height -= shrink;
                    layout_tree.boxes.items[@as(usize, anc_id)].padding_box.height -= shrink;
                    layout_tree.boxes.items[@as(usize, anc_id)].border_box.height -= shrink;
                    let fsib = layout_tree.boxes.items[@as(usize, anc_id)].next_sibling;
                    while (fsib != NULL_BOX) {
                        if (!layout_tree.boxes.items[@as(usize, fsib)].is_out_of_flow) {
                            td_rubyShiftLayoutSubtree(layout_tree, fsib, 0.0, -shrink);
                        }
                        fsib = layout_tree.boxes.items[@as(usize, fsib)].next_sibling;
                    }
                }
            }
            const anc_top = layout_tree.boxes.items[@as(usize, anc_id)].content_box.y;
            const anc_bot = layout_tree.boxes.items[@as(usize, anc_id)].padding_box.y + layout_tree.boxes.items[@as(usize, anc_id)].padding_box.height;
            const ruby_top_cur = layout_tree.boxes.items[bi].border_box.y;
            const ruby_bot_cur = ruby_top_cur + layout_tree.boxes.items[bi].border_box.height;

            // Extract ruby line half-leading (for consuming leading with adjacent lines).
            let ruby_half_lead: f32 = 0.0;
            if (rcv := td_getComputedValues(ctx.styles, dom_id)) {
                if (!rcv.inherited_font.line_height_is_normal && std.math.isFinite(rcv.inherited_font.line_height_px) && std.math.isFinite(rcv.inherited_font.font_size_px)) {
                    const r_lead = rcv.inherited_font.line_height_px - rcv.inherited_font.font_size_px;
                    if (r_lead > 0.0) ruby_half_lead = r_lead * 0.5;
                }
            }
            // Extract max annotation half-leading (leading above/below rt glyph box).
            let annot_half_lead: f32 = 0.0;
            {
                let acid = layout_tree.boxes.items[bi].first_child;
                while (acid != NULL_BOX) {
                    const acb = layout_tree.boxes.items[@as(usize, acid)];
                    if (acb.dom_node != NULL_NODE && @as(usize, acb.dom_node) < ctx.doc.nodes.items.len) {
                        const adn = &ctx.doc.nodes.items[@as(usize, acb.dom_node)];
                        if (adn.node_type == NodeType.Element && adn.hasTag("rt")) {
                            if (acv := td_getComputedValues(ctx.styles, acb.dom_node)) {
                                if (!acv.inherited_font.line_height_is_normal && std.math.isFinite(acv.inherited_font.line_height_px) && std.math.isFinite(acv.inherited_font.font_size_px)) {
                                    const a_lead = acv.inherited_font.line_height_px - acv.inherited_font.font_size_px;
                                    if (a_lead > annot_half_lead) annot_half_lead = a_lead;
                                }
                            }
                        }
                    }
                    acid = acb.next_sibling;
                }
            }

            // Over-ruby inter-line spacing against earlier lines in `anc_id`.
            let has_prev_line = false;
            let prev_line_bot: f32 = anc_top;
            let prev_line_half_lead: f32 = 0.0;
            let prev_line_has_under_emp = false;
            {
                let pch = layout_tree.boxes.items[@as(usize, anc_id)].first_child;
                while (pch != NULL_BOX) {
                    const pcb = layout_tree.boxes.items[@as(usize, pch)];
                    if (!pcb.is_out_of_flow && pcb.border_box.height > 0.0 && pcb.border_box.y < ruby_top_cur - 0.5) {
                        const pb = pcb.border_box.y + pcb.border_box.height;
                        if (!has_prev_line || pb > prev_line_bot) {
                            has_prev_line = true;
                            prev_line_bot = pb;
                            prev_line_half_lead = 0.0;
                            prev_line_has_under_emp = false;
                            if (pcb.kind != .Block && pcb.kind != .Replaced && pcb.dom_node != NULL_NODE) {
                                if (pcv := td_getComputedValues(ctx.styles, pcb.dom_node)) {
                                    if (!pcv.inherited_font.line_height_is_normal && std.math.isFinite(pcv.inherited_font.line_height_px) && std.math.isFinite(pcv.inherited_font.font_size_px)) {
                                        const p_lead = pcv.inherited_font.line_height_px - pcv.inherited_font.font_size_px;
                                        if (p_lead > 0.0) prev_line_half_lead = p_lead * 0.5;
                                    }
                                }
                                if (@as(usize, pcb.dom_node) < ctx.grid_placements.len) {
                                    const pte = ctx.grid_placements[@as(usize, pcb.dom_node)].text_emphasis;
                                    if ((pte & @as(u8, 0x03)) == @as(u8, 0x03)) {
                                        prev_line_has_under_emp = true;
                                    }
                                }
                            }
                        } else if (@abs(pb - prev_line_bot) <= 0.5 && pcb.dom_node != NULL_NODE && @as(usize, pcb.dom_node) < ctx.grid_placements.len) {
                            const pte2 = ctx.grid_placements[@as(usize, pcb.dom_node)].text_emphasis;
                            if ((pte2 & @as(u8, 0x03)) == @as(u8, 0x03)) {
                                prev_line_has_under_emp = true;
                            }
                        }
                    }
                    pch = pcb.next_sibling;
                }
            }
            if (has_prev_line && over_cursor_y < prev_line_bot) {
                const raw_overlap = prev_line_bot - over_cursor_y;
                const consumable: f32 = if (prev_line_has_under_emp)
                    0.0
                else
                    (prev_line_half_lead + ruby_half_lead + annot_half_lead);
                const inter_push: f32 = @max(0.0, raw_overlap - consumable);
                if (inter_push > 0.0) {
                    let sch = layout_tree.boxes.items[@as(usize, anc_id)].first_child;
                    while (sch != NULL_BOX) {
                        const scb = layout_tree.boxes.items[@as(usize, sch)];
                        if (!scb.is_out_of_flow && scb.border_box.y >= ruby_top_cur - 0.5) {
                            td_rubyShiftLayoutSubtree(layout_tree, sch, 0.0, inter_push);
                        }
                        sch = scb.next_sibling;
                    }
                    over_cursor_y += inter_push;
                    under_cursor_y += inter_push;
                    if (anc_auto_h) {
                        layout_tree.boxes.items[@as(usize, anc_id)].content_box.height += inter_push;
                        layout_tree.boxes.items[@as(usize, anc_id)].padding_box.height += inter_push;
                        layout_tree.boxes.items[@as(usize, anc_id)].border_box.height += inter_push;
                        let fsib = layout_tree.boxes.items[@as(usize, anc_id)].next_sibling;
                        while (fsib != NULL_BOX) {
                            if (!layout_tree.boxes.items[@as(usize, fsib)].is_out_of_flow) {
                                td_rubyShiftLayoutSubtree(layout_tree, fsib, 0.0, inter_push);
                            }
                            fsib = layout_tree.boxes.items[@as(usize, fsib)].next_sibling;
                        }
                    }
                }
            }

            // Under-ruby inter-line spacing against later lines in `anc_id`.
            let has_next_line = false;
            let next_line_top: f32 = 0.0;
            let next_line_half_lead: f32 = 0.0;
            let next_line_has_over_emp = false;
            {
                let nch = layout_tree.boxes.items[@as(usize, anc_id)].first_child;
                while (nch != NULL_BOX) {
                    const ncb = layout_tree.boxes.items[@as(usize, nch)];
                    if (!ncb.is_out_of_flow && ncb.border_box.height > 0.0 && ncb.border_box.y >= ruby_bot_cur - 0.5) {
                        if (!has_next_line || ncb.border_box.y < next_line_top) {
                            has_next_line = true;
                            next_line_top = ncb.border_box.y;
                            next_line_half_lead = 0.0;
                            next_line_has_over_emp = false;
                            if (ncb.kind != .Block && ncb.kind != .Replaced && ncb.dom_node != NULL_NODE) {
                                if (ncv := td_getComputedValues(ctx.styles, ncb.dom_node)) {
                                    if (!ncv.inherited_font.line_height_is_normal && std.math.isFinite(ncv.inherited_font.line_height_px) && std.math.isFinite(ncv.inherited_font.font_size_px)) {
                                        const n_lead = ncv.inherited_font.line_height_px - ncv.inherited_font.font_size_px;
                                        if (n_lead > 0.0) next_line_half_lead = n_lead * 0.5;
                                    }
                                }
                                if (@as(usize, ncb.dom_node) < ctx.grid_placements.len) {
                                    const nte = ctx.grid_placements[@as(usize, ncb.dom_node)].text_emphasis;
                                    if ((nte & @as(u8, 0x03)) == @as(u8, 0x01)) {
                                        next_line_has_over_emp = true;
                                    }
                                }
                            }
                        } else if (@abs(ncb.border_box.y - next_line_top) <= 0.5 && ncb.dom_node != NULL_NODE && @as(usize, ncb.dom_node) < ctx.grid_placements.len) {
                            const nte2 = ctx.grid_placements[@as(usize, ncb.dom_node)].text_emphasis;
                            if ((nte2 & @as(u8, 0x03)) == @as(u8, 0x01)) {
                                next_line_has_over_emp = true;
                            }
                        }
                    }
                    nch = ncb.next_sibling;
                }
            }
            if (has_next_line && under_cursor_y > next_line_top) {
                const raw_overlap_u = under_cursor_y - next_line_top;
                const consumable_u: f32 = if (next_line_has_over_emp)
                    0.0
                else
                    (next_line_half_lead + ruby_half_lead + annot_half_lead);
                const under_push: f32 = @max(0.0, raw_overlap_u - consumable_u);
                if (under_push > 0.0) {
                    let sch_u = layout_tree.boxes.items[@as(usize, anc_id)].first_child;
                    while (sch_u != NULL_BOX) {
                        const scb_u = layout_tree.boxes.items[@as(usize, sch_u)];
                        if (!scb_u.is_out_of_flow && scb_u.border_box.y >= next_line_top - 0.5) {
                            td_rubyShiftLayoutSubtree(layout_tree, sch_u, 0.0, under_push);
                        }
                        sch_u = scb_u.next_sibling;
                    }
                    if (anc_auto_h) {
                        layout_tree.boxes.items[@as(usize, anc_id)].content_box.height += under_push;
                        layout_tree.boxes.items[@as(usize, anc_id)].padding_box.height += under_push;
                        layout_tree.boxes.items[@as(usize, anc_id)].border_box.height += under_push;
                        let fsib = layout_tree.boxes.items[@as(usize, anc_id)].next_sibling;
                        while (fsib != NULL_BOX) {
                            if (!layout_tree.boxes.items[@as(usize, fsib)].is_out_of_flow) {
                                td_rubyShiftLayoutSubtree(layout_tree, fsib, 0.0, under_push);
                            }
                            fsib = layout_tree.boxes.items[@as(usize, fsib)].next_sibling;
                        }
                    }
                }
            }

            if (over_cursor_y < anc_top) {
                const shift_down = anc_top - over_cursor_y;
                let ch = layout_tree.boxes.items[@as(usize, anc_id)].first_child;
                while (ch != NULL_BOX) {
                    td_rubyShiftLayoutSubtree(layout_tree, ch, 0.0, shift_down);
                    ch = layout_tree.boxes.items[@as(usize, ch)].next_sibling;
                }
                over_cursor_y += shift_down;
                under_cursor_y += shift_down;
                if (anc_auto_h) {
                    layout_tree.boxes.items[@as(usize, anc_id)].content_box.height += shift_down;
                    layout_tree.boxes.items[@as(usize, anc_id)].padding_box.height += shift_down;
                    layout_tree.boxes.items[@as(usize, anc_id)].border_box.height += shift_down;
                    let fsib = layout_tree.boxes.items[@as(usize, anc_id)].next_sibling;
                    while (fsib != NULL_BOX) {
                        if (!layout_tree.boxes.items[@as(usize, fsib)].is_out_of_flow) {
                            td_rubyShiftLayoutSubtree(layout_tree, fsib, 0.0, shift_down);
                        }
                        fsib = layout_tree.boxes.items[@as(usize, fsib)].next_sibling;
                    }
                }
            }
            const cur_anc_bot = layout_tree.boxes.items[@as(usize, anc_id)].padding_box.y + layout_tree.boxes.items[@as(usize, anc_id)].padding_box.height;
            const eff_bot = if (cur_anc_bot > anc_bot) cur_anc_bot else anc_bot;
            if (under_cursor_y > eff_bot) {
                const grow_down = under_cursor_y - eff_bot;
                if (anc_auto_h) {
                    layout_tree.boxes.items[@as(usize, anc_id)].content_box.height += grow_down;
                    layout_tree.boxes.items[@as(usize, anc_id)].padding_box.height += grow_down;
                    layout_tree.boxes.items[@as(usize, anc_id)].border_box.height += grow_down;
                    let fsib = layout_tree.boxes.items[@as(usize, anc_id)].next_sibling;
                    while (fsib != NULL_BOX) {
                        if (!layout_tree.boxes.items[@as(usize, fsib)].is_out_of_flow) {
                            td_rubyShiftLayoutSubtree(layout_tree, fsib, 0.0, grow_down);
                        }
                        fsib = layout_tree.boxes.items[@as(usize, fsib)].next_sibling;
                    }
                }
            }
        }
    }
}

fn td_propagateScrollbarShrink(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    parent_id: u32,
    old_cb_w: f32,
    old_cb_h: f32,
    dw: f32,
    dh: f32,
    depth: u32,
) {
    if (depth >= 64 || (dw <= 0.0 && dh <= 0.0)) return;
    const total = layout_tree.boxes.items.len;
    let gi: usize = @as(usize, parent_id) + 1;
    while (gi < total) : (gi += 1) {
        let g_old_cb_w: f32 = 0.0;
        let g_old_cb_h: f32 = 0.0;
        let g_dw: f32 = 0.0;
        let g_dh: f32 = 0.0;
        {
            const gbox = &layout_tree.boxes.items[gi];
            if (gbox.parent != parent_id || gbox.is_fixed) continue;
            const c_cv = td_getComputedValues(ctx.styles, gbox.dom_node);
            const allow_shrink_w = if (ccv := c_cv) (ccv.box.width.kind != .Px) else true;
            const allow_shrink_h = if (ccv := c_cv) (ccv.box.height.kind != .Px) else true;
            g_old_cb_w = gbox.content_box.width;
            g_old_cb_h = gbox.content_box.height;
            if (allow_shrink_w && dw > 0.0 && old_cb_w > dw && gbox.border_box.width >= old_cb_w - 0.5 && gbox.border_box.width <= old_cb_w + 0.5) {
                gbox.border_box.width = @max(0.0, gbox.border_box.width - dw);
                gbox.padding_box.width = @max(0.0, gbox.padding_box.width - dw);
                gbox.content_box.width = @max(0.0, gbox.content_box.width - dw);
                g_dw = dw;
            }
            if (allow_shrink_h && dh > 0.0 && old_cb_h > dh && gbox.border_box.height >= old_cb_h - 0.5 && gbox.border_box.height <= old_cb_h + 0.5) {
                gbox.border_box.height = @max(0.0, gbox.border_box.height - dh);
                gbox.padding_box.height = @max(0.0, gbox.padding_box.height - dh);
                gbox.content_box.height = @max(0.0, gbox.content_box.height - dh);
                g_dh = dh;
            }
        }
        if (g_dw > 0.0 || g_dh > 0.0) {
            const gid: u32 = @intCast(gi);
            * = layout_tree.refreshScrollMetrics(gid);
            td_propagateScrollbarShrink(ctx, layout_tree, gid, g_old_cb_w, g_old_cb_h, g_dw, g_dh, depth + 1);
        }
    }
}

fn td_accumulateSubtreeMinLeft(layout_tree: *const MoliLayoutTree, box_id: u32, min_left: *f32, depth: u32) {
    if (!layout_tree.isValidBox(box_id) || depth > 256) return;
    let child = layout_tree.boxes.items[@as(usize, box_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(child) && guard < 65536) : (guard += 1) {
        const cnode = layout_tree.boxes.items[@as(usize, child)];
        if (!cnode.is_fixed) {
            const cl = cnode.border_box.x;
            if (cl < min_left.*) {
                min_left.* = cl;
            }
            if (!cnode.clipsAnyOverflow()) {
                td_accumulateSubtreeMinLeft(layout_tree, child, min_left, depth + 1);
            }
        }
        const next = cnode.next_sibling;
        if (next == child) break;
        child = next;
    }
}

fn td_rtlScrollWidth(layout_tree: *const MoliLayoutTree, box_id: u32, sb_w: f32): f32 {
    if (!layout_tree.isValidBox(box_id)) return 0.0;
    const node = layout_tree.boxes.items[@as(usize, box_id)];
    const pb = node.padding_box;
    const pb_right = pb.x + pb.width;
    let min_left = pb.x + sb_w;
    td_accumulateSubtreeMinLeft(layout_tree, box_id, &min_left, 0);
    const pad_l = @max(0.0, node.content_box.x - pb.x);
    const extra_l = if (min_left < node.content_box.x - 0.5) pad_l else 0.0;
    const raw_scroll_w = pb_right - (min_left - extra_l);
    const client_w = @max(0.0, pb.width - sb_w);
    return if (raw_scroll_w > client_w) raw_scroll_w else client_w;
}

/// Refreshes scrollable overflow metrics for all clipping / scrolling containers in
/// bottom-up order (1:1 with `overflow.rs` post-projection pass).
pub fn td_refreshAllScrollMetrics(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const total = layout_tree.boxes.items.len;
    if (total <= 1) {
        return;
    }
    let idx: usize = total;
    while (idx > 1) {
        idx -= 1;
        const box_id: u32 = @intCast(idx);
        * = layout_tree.refreshScrollMetrics(box_id);
    }
    let si: usize = 1;
    while (si < total) : (si += 1) {
        const box_id: u32 = @intCast(si);
        let dom_node: u32 = NULL_NODE;
        let ov_x = stylo.OverflowKind.Visible;
        let ov_y = stylo.OverflowKind.Visible;
        let thickness: f32 = 0.0;
        let gutter_stable = false;
        let is_rtl = false;
        let pb_w: f32 = 0.0;
        let pb_h: f32 = 0.0;
        let cb_x: f32 = 0.0;
        let cb_w: f32 = 0.0;
        let is_root_box = false;
        let cur_scroll_w: f32 = 0.0;
        let cur_scroll_h: f32 = 0.0;
        {
            const lbox = &layout_tree.boxes.items[si];
            dom_node = lbox.dom_node;
            pb_w = lbox.padding_box.width;
            pb_h = lbox.padding_box.height;
            cb_x = lbox.content_box.x;
            cb_w = lbox.content_box.width;
            is_root_box = (lbox.parent == NULL_BOX);
            cur_scroll_w = lbox.scroll.scroll_width;
            cur_scroll_h = lbox.scroll.scroll_height;
        }
        if (cv := td_getComputedValues(ctx.styles, dom_node)) {
            ov_x = cv.box.overflow_x;
            ov_y = cv.box.overflow_y;
            const wm = cv.inherited_box.writing_mode;
            const is_vert_rl = (wm == .VerticalRl);
            is_rtl = (cv.inherited_box.direction == .Rtl && wm == .HorizontalTb) || is_vert_rl;
            // In vertical-rl writing mode, block containers are already laid out right-to-left
            // via Flex RowReverse; only apply the fallback right-alignment for non-block boxes.
            const self_kind = layout_tree.boxes.items[si].kind;
            if (!is_root_box && is_vert_rl && self_kind != .Block && self_kind != .AnonymousBlock && self_kind != .Inline) {
                const cb_right = cb_x + cb_w;
                let child = layout_tree.boxes.items[si].first_child;
                let guard: u32 = 0;
                while (layout_tree.isValidBox(child) && guard < 65536) : (guard += 1) {
                    let shift_dx: f32 = 0.0;
                    let next_c: u32 = NULL_BOX;
                    {
                        const cnode = &layout_tree.boxes.items[@as(usize, child)];
                        next_c = cnode.next_sibling;
                        if (!cnode.is_fixed && cnode.border_box.x >= cb_x - 0.5 && cnode.border_box.x <= cb_x + 0.5) {
                            const c_right = cnode.border_box.right();
                            if (@abs(c_right - cb_right) > 0.5) {
                                shift_dx = cb_right - c_right;
                            }
                        }
                    }
                    if (shift_dx != 0.0) {
                        td_shiftSubtreeX(layout_tree, child, shift_dx, 0);
                    }
                    if (next_c == child) break;
                    child = next_c;
                }
            }
            thickness = if (cv.containment.scrollbar_width == .None) 0.0 else if (cv.containment.scrollbar_width == .Thin) 8.0 else 15.0;
            if (thickness <= 0.0) {
                if (!is_root_box && is_rtl && (ov_x == .Scroll || ov_x == .Auto)) {
                    const rtl_sw = td_rtlScrollWidth(layout_tree, box_id, 0.0);
                    const rbox = &layout_tree.boxes.items[si];
                    if (rtl_sw > rbox.scroll.scroll_width) {
                        rbox.scroll.scroll_width = rtl_sw;
                    }
                }
                continue;
            }
            gutter_stable = cv.containment.scrollbar_gutter_stable;
            const has_explicit_sb = if (dom_node != NULL_NODE && @as(usize, dom_node) < ctx.grid_placements.len)
                ctx.grid_placements[@as(usize, dom_node)].has_explicit_scrollbar_style
            else
                false;
            if (is_root_box) {
                if (!has_explicit_sb) continue;
                let root_has_vbar = false;
                if (ov_y != .Hidden && ov_y != .Clip) {
                    root_has_vbar = (ov_y == .Scroll) || gutter_stable || (cur_scroll_h > ctx.viewport_h + 0.5);
                }
                if (root_has_vbar && pb_w > thickness) {
                    let old_root_cb_w: f32 = 0.0;
                    let old_root_cb_h: f32 = 0.0;
                    {
                        const rbox = &layout_tree.boxes.items[si];
                        old_root_cb_w = rbox.content_box.width;
                        old_root_cb_h = rbox.content_box.height;
                        rbox.border_box.width = @max(0.0, rbox.border_box.width - thickness);
                        rbox.padding_box.width = @max(0.0, rbox.padding_box.width - thickness);
                        rbox.content_box.width = @max(0.0, rbox.content_box.width - thickness);
                    }
                    td_propagateScrollbarShrink(ctx, layout_tree, box_id, old_root_cb_w, old_root_cb_h, thickness, 0.0, 0);
                    * = layout_tree.refreshScrollMetricsWithScrollbars(box_id, thickness, 0.0, is_rtl);
                }
                continue;
            }
            const sticky_mask: u8 = if (@as(usize, dom_node) < ctx.sticky_sb.len) ctx.sticky_sb[@as(usize, dom_node)] else 0;
            let has_vbar: bool = false;
            has_vbar = (ov_y == .Scroll) || (ov_y == .Auto && (gutter_stable || (sticky_mask & 1) != 0 || cur_scroll_h > pb_h + 0.5));
            const sb_w: f32 = if (has_vbar) thickness else 0.0;
            // Shrink auto-width direct children for the vertical scrollbar BEFORE testing
            // whether horizontal overflow still exists; otherwise `width: auto` children
            // still have `width == pb_w > pb_w - sb_w` and falsely trigger a horizontal scrollbar.
            if (sb_w > 0.0) {
                let bi_w: usize = si + 1;
                while (bi_w < total) : (bi_w += 1) {
                    let c_old_cb_w: f32 = 0.0;
                    let c_old_cb_h: f32 = 0.0;
                    let c_dw: f32 = 0.0;
                    {
                        const cbox = &layout_tree.boxes.items[bi_w];
                        if (cbox.parent != box_id || cbox.is_fixed) continue;
                        const c_cv = td_getComputedValues(ctx.styles, cbox.dom_node);
                        const allow_shrink_w = if (ccv := c_cv) (ccv.box.width.kind != .Px) else true;
                        c_old_cb_w = cbox.content_box.width;
                        c_old_cb_h = cbox.content_box.height;
                        if (allow_shrink_w && pb_w > sb_w && cbox.border_box.width >= pb_w - 0.5 && cbox.border_box.width <= pb_w + 0.5) {
                            cbox.border_box.width = @max(0.0, cbox.border_box.width - sb_w);
                            cbox.padding_box.width = @max(0.0, cbox.padding_box.width - sb_w);
                            cbox.content_box.width = @max(0.0, cbox.content_box.width - sb_w);
                            c_dw = sb_w;
                        }
                    }
                    if (c_dw > 0.0) {
                        const cid: u32 = @intCast(bi_w);
                        * = layout_tree.refreshScrollMetrics(cid);
                        td_propagateScrollbarShrink(ctx, layout_tree, cid, c_old_cb_w, c_old_cb_h, c_dw, 0.0, 0);
                    }
                }
                const after_v = layout_tree.refreshScrollMetricsWithScrollbars(box_id, sb_w, 0.0, is_rtl);
                cur_scroll_w = after_v.scroll_width;
            }
            let eff_scroll_w: f32 = cur_scroll_w;
            if (is_rtl) {
                const rtl_sw = td_rtlScrollWidth(layout_tree, box_id, sb_w);
                if (rtl_sw > eff_scroll_w) {
                    eff_scroll_w = rtl_sw;
                }
            }
            let has_hbar: bool = false;
            has_hbar = (ov_x == .Scroll) || (ov_x == .Auto && ((sticky_mask & 2) != 0 || eff_scroll_w > (pb_w - sb_w) + 0.5));
            const sb_h: f32 = if (has_hbar) thickness else 0.0;
            if (sb_h > 0.0) {
                let bi_h: usize = si + 1;
                while (bi_h < total) : (bi_h += 1) {
                    let c_old_cb_w: f32 = 0.0;
                    let c_old_cb_h: f32 = 0.0;
                    let c_dh: f32 = 0.0;
                    {
                        const cbox = &layout_tree.boxes.items[bi_h];
                        if (cbox.parent != box_id || cbox.is_fixed) continue;
                        const c_cv = td_getComputedValues(ctx.styles, cbox.dom_node);
                        const allow_shrink_h = if (ccv := c_cv) (ccv.box.height.kind != .Px) else true;
                        c_old_cb_w = cbox.content_box.width;
                        c_old_cb_h = cbox.content_box.height;
                        if (allow_shrink_h && pb_h > sb_h && cbox.border_box.height >= pb_h - 0.5 && cbox.border_box.height <= pb_h + 0.5) {
                            cbox.border_box.height = @max(0.0, cbox.border_box.height - sb_h);
                            cbox.padding_box.height = @max(0.0, cbox.padding_box.height - sb_h);
                            cbox.content_box.height = @max(0.0, cbox.content_box.height - sb_h);
                            c_dh = sb_h;
                        }
                    }
                    if (c_dh > 0.0) {
                        const cid: u32 = @intCast(bi_h);
                        * = layout_tree.refreshScrollMetrics(cid);
                        td_propagateScrollbarShrink(ctx, layout_tree, cid, c_old_cb_w, c_old_cb_h, 0.0, c_dh, 0);
                    }
                }
            }
            // In vertical-rl subgrids, reserve the vertical scrollbar gutter on the physical
            // right edge to match block/flex vertical-rl containers.
            if (sb_w > 0.0 && is_vert_rl && si < ctx.lbox_to_box.items.len) {
                const sg_bid = ctx.lbox_to_box.items[si];
                let is_vert_subgrid = false;
                if (sg_bid != NULL_BOX_ID && @as(usize, sg_bid) < ctx.box_to_taffy.items.len) {
                    const sg_tid = ctx.box_to_taffy.items[@as(usize, sg_bid)];
                    if (sg_tid != NULL_TAFFY_NODE) {
                        if (sg_st := ctx.taffy_tree.style(sg_tid) catch null) {
                            is_vert_subgrid = sg_st.grid_subgrid_columns || sg_st.grid_subgrid_rows;
                        }
                    }
                }
                if (is_vert_subgrid) {
                    let sg_child = layout_tree.boxes.items[si].first_child;
                    let sg_guard: u32 = 0;
                    while (layout_tree.isValidBox(sg_child) && sg_guard < 65536) : (sg_guard += 1) {
                        const cnode = &layout_tree.boxes.items[@as(usize, sg_child)];
                        const next_c = cnode.next_sibling;
                        if (!cnode.is_fixed) {
                            td_shiftSubtreeX(layout_tree, sg_child, -sb_w, 0);
                        }
                        if (next_c == sg_child) break;
                        sg_child = next_c;
                    }
                }
            }
            if (sb_w > 0.0 || sb_h > 0.0) {
                * = layout_tree.refreshScrollMetricsWithScrollbars(box_id, sb_w, sb_h, is_rtl);
                if (is_rtl) {
                    const rtl_sw = td_rtlScrollWidth(layout_tree, box_id, sb_w);
                    const rbox = &layout_tree.boxes.items[si];
                    if (rtl_sw > rbox.scroll.scroll_width) {
                        rbox.scroll.scroll_width = rtl_sw;
                    }
                }
            }
        }
    }
}

// ============================================================================
// Public Entry Point (`pass.rs`)
// ============================================================================
