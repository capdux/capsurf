// src/layout/td/project.cp
// Taffy layout -> MoliLayoutTree viewport projection (`td_projectSubtree`) and inline post-br/fragmented abspos.

import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { NodeId, NULL_NODE } from "../../dom/dom.cp";
import { LayoutDisplay } from "../style_bridge.cp";
import { BoxNode, NULL_BOX_ID } from "../box_builder.cp";
import {
    MoliLayoutTree,
    LayoutRect,
    EdgeSizes,
    NULL_BOX,
    NULL_DOM_NODE,
} from "../layout_model.cp";
import {
    NULL_TAFFY_NODE,
    MAX_DRIVER_DEPTH,
    ContainingBlockState,
    MoliGridItemPlacement,
    TaffyDriverCtx,
    td_eqlIgnoreCaseAscii,
    td_overflowClipsAxis,
    td_getComputedValues,
    td_measureLeafText,
    td_getNodeWritingMode,
    td_measureTaffyNodeWithBaselines,
    td_vifcBoxNodeForLbox,
    td_vifcDomIsDescendantOf,
    td_shiftSubtreeXY,
    td_shiftSubtreeX,
    td_computeInlineCbRect,
    td_applyGridBaselineAlignmentScoped,
} from "./ctx_measure.cp";
import { td_resolveDimValue } from "./measure_replaced.cp";
import { td_inlineHasVisibleInlineFlowChild } from "./build_style.cp";
import {
    td_mapBoxKindToLayoutKind,
    td_extractTransformMatrix,
    td_axisHasIntrinsicOrRepeat,
    td_resolveGridAxisForDescendant,
    td_alignAbsposInAxis,
    td_boxAxisReversed,
    td_shiftLayoutSubtree,
    td_applyGridSafeContentAlignment,
    td_resolveOofAxisPos,
    td_resolveOutOfFlowBox,
    td_computeRelativeOffsets,
    td_computeInlineAbsStaticX,
    td_computeInlineParentAbsStaticPos,
    td_effectiveBrClear,
    td_maxClearedFloatBottom,
    td_maxFloatedDescBottom,
} from "./project_oof.cp";

pub fn td_projectSubtree(
    ctx: *TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    box_id: u32,
    parent_lbox_id: u32,
    parent_tid: taffy.NodeId,
    parent_x: f32,
    parent_y: f32,
    cb: ContainingBlockState,
    parent_display: LayoutDisplay,
    parent_node_opt: (*const BoxNode)?,
    parent_is_abs_cb: bool,
    block_cb_h: f32?,
    is_root: bool,
    depth: u32,
)! {
    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    const tid = ctx.box_to_taffy.items[@as(usize, box_id)];
    if (tid == NULL_TAFFY_NODE) {
        return;
    }
    if (t_st_chk := ctx.taffy_tree.style(tid) catch null) {
        if (t_st_chk.display == .None) {
            return;
        }
    }

    // For `position: fixed`, Taffy defers layout until a fixed containing block claims it.
    // Run Taffy directly on this fixed subtree against its fixed containing block (`cb.fixed_*`),
    // then resolve viewport-relative insets (`top`/`right`/`bottom`/`left`) per CSS Position 3.
    let is_ifc_float = false;
    if (node.style.taffy_style.float != .None && parent_tid != NULL_TAFFY_NODE && parent_lbox_id != NULL_BOX) {
        if (pnode := parent_node_opt) {
            if (pnode.style.display == .Block || pnode.style.display == .Inline || pnode.style.display == .ListItem || pnode.style.display == .FlowRoot) {
                const p_wm = td_getNodeWritingMode(ctx, if (pnode.dom_node != NULL_NODE) pnode.dom_node else pnode.owner_dom_node);
                const p_is_vert_wm = (p_wm == .VerticalLr || p_wm == .VerticalRl);
                if (!p_is_vert_wm) {
                    if (pt_style := ctx.taffy_tree.style(parent_tid) catch null) {
                        if (pt_style.display == .Flex) {
                            is_ifc_float = true;
                        }
                    }
                }
            }
        }
    }
    let pre_fixed_loc: taffy.Point(f32) = { x: 0.0, y: 0.0 };
    if (node.style.position == .Fixed) {
        if (pre_lay := ctx.taffy_tree.layout(tid) catch null) {
            pre_fixed_loc = pre_lay.location;
        }
        const TSize = taffy.Size;
        const TAvail = taffy.AvailableSpace;
        const fixed_avail = TSize<TAvail>{
            width: TAvail.definite(cb.fixed_width),
            height: TAvail.definite(cb.fixed_height),
        };
        ctx.taffy_tree.computeLayoutWithBaselines(tid, fixed_avail, td_measureTaffyNodeWithBaselines, null)?;
    } else if (is_ifc_float) {
        const TSize = taffy.Size;
        const TAvail = taffy.AvailableSpace;
        const p_cb = layout_tree.boxes.items[@as(usize, parent_lbox_id)].content_box;
        const t_style_pre = ctx.taffy_tree.style(tid) catch node.style.taffy_style;
        const float_avail = TSize<TAvail>{
            width: if (t_style_pre.size.width.isAuto()) TAvail.maxContent() else TAvail.definite(p_cb.width),
            height: if (bh := block_cb_h) TAvail.definite(bh) else TAvail.maxContent(),
        };
        ctx.taffy_tree.computeLayoutWithBaselines(tid, float_avail, td_measureTaffyNodeWithBaselines, null)?;
        if (node.style.display.isGridContainer() && ctx.grid_baseline_items.items.len >= 2) {
            if (td_applyGridBaselineAlignmentScoped(ctx, box_id)?) {
                ctx.taffy_tree.computeLayoutWithBaselines(tid, float_avail, td_measureTaffyNodeWithBaselines, null)?;
            }
        }
    }

    let t_layout = ctx.taffy_tree.layout(tid)?;
    if (node.style.position == .Fixed) {
        t_layout.location = pre_fixed_loc;
    }
    let wrap_x: f32 = 0.0;
    let wrap_y: f32 = 0.0;
    const wrap_idx: usize = @as(usize, box_id);
    if (wrap_idx < ctx.box_row_wrapper.items.len) {
        const wrap_tid = ctx.box_row_wrapper.items[wrap_idx];
        if (wrap_tid != NULL_TAFFY_NODE) {
            const w_layout = ctx.taffy_tree.layout(wrap_tid)?;
            wrap_x = w_layout.location.x;
            wrap_y = w_layout.location.y;
        }
    }

    let abs_x: f32 = parent_x + wrap_x + t_layout.location.x;
    let abs_y: f32 = parent_y + wrap_y + t_layout.location.y;
    if (is_root && node.style.position != .Absolute && node.style.position != .Fixed && t_layout.location.x == 0.0 && t_layout.location.y == 0.0) {
        abs_x += node.style.taffy_style.margin.left.resolveOrZero(ctx.viewport_w);
        abs_y += node.style.taffy_style.margin.top.resolveOrZero(ctx.viewport_w);
    }
    let box_w: f32 = t_layout.size.width;
    let box_h: f32 = t_layout.size.height;
    const static_x: f32 = parent_x + wrap_x + t_layout.location.x;
    const static_y: f32 = parent_y + wrap_y + t_layout.location.y;

    if (node.style.position == .Fixed) {
        const res = td_resolveOutOfFlowBox(
            ctx,
            tid,
            node,
            parent_x,
            parent_y,
            cb.fixed_origin_x,
            cb.fixed_origin_y,
            cb.fixed_width,
            cb.fixed_height,
            true,
            parent_display.isGridContainer(),
            &t_layout,
        )?;
        abs_x = res.abs_x;
        abs_y = res.abs_y;
        box_w = res.box_w;
        box_h = res.box_h;
    } else if (is_ifc_float) {
        const p_cb = layout_tree.boxes.items[@as(usize, parent_lbox_id)].content_box;
        let float_base_y: f32 = p_cb.y;
        let row_max_bottom: f32 = p_cb.y;
        let left_cursor_x: f32 = p_cb.x;
        let right_cursor_x: f32 = p_cb.x + p_cb.width;
        if (pnode := parent_node_opt) {
            let sib_id = pnode.first_child;
            let sib_lbox = layout_tree.boxes.items[@as(usize, parent_lbox_id)].first_child;
            let sguard: u32 = 0;
            while (sib_id != NULL_BOX_ID && sib_id != box_id && sguard < 4096) : (sguard += 1) {
                const snode = &ctx.box_tree.nodes.items[@as(usize, sib_id)];
                const s_tid = ctx.box_to_taffy.items[@as(usize, sib_id)];
                const has_lbox = (s_tid != NULL_TAFFY_NODE && sib_lbox != NULL_BOX && @as(usize, sib_lbox) < layout_tree.boxes.items.len);
                if (snode.kind == .Replaced && td_eqlIgnoreCaseAscii(snode.tag_name, "br")) {
                    if (s_tid != NULL_TAFFY_NODE) {
                        if (s_layout := ctx.taffy_tree.layout(s_tid) catch null) {
                            const br_bottom = parent_y + s_layout.location.y + s_layout.size.height;
                            if (br_bottom > float_base_y) {
                                float_base_y = br_bottom;
                            }
                        }
                    }
                    if (td_effectiveBrClear(ctx, snode) != .None && row_max_bottom > float_base_y) {
                        float_base_y = row_max_bottom;
                    }
                    left_cursor_x = p_cb.x;
                    right_cursor_x = p_cb.x + p_cb.width;
                } else if (snode.style.taffy_style.float != .None && has_lbox) {
                    const sb = layout_tree.boxes.items[@as(usize, sib_lbox)];
                    const s_bottom = sb.border_box.y + sb.border_box.height + sb.margin.bottom;
                    if (s_bottom > row_max_bottom) {
                        row_max_bottom = s_bottom;
                    }
                    if (snode.style.taffy_style.float == .Left) {
                        const next_lx = sb.border_box.x + sb.border_box.width + sb.margin.right;
                        if (next_lx > left_cursor_x) {
                            left_cursor_x = next_lx;
                        }
                    } else {
                        const next_rx = sb.border_box.x - sb.margin.left;
                        if (next_rx < right_cursor_x) {
                            right_cursor_x = next_rx;
                        }
                    }
                }
                if (has_lbox) {
                    sib_lbox = layout_tree.boxes.items[@as(usize, sib_lbox)].next_sibling;
                }
                sib_id = snode.next_sibling;
            }
        }
        if (node.style.taffy_style.float == .Left) {
            abs_x = left_cursor_x + t_layout.margin.left;
        } else {
            abs_x = right_cursor_x - box_w - t_layout.margin.right;
        }
        abs_y = float_base_y + t_layout.margin.top;
        if (node.style.position == .Relative) {
            if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                const rel = td_computeRelativeOffsets(cv, p_cb.width, block_cb_h);
                abs_x += rel.dx;
                abs_y += rel.dy;
            }
        }
    } else if (node.style.position == .Absolute) {
        let p_gp_abs = MoliGridItemPlacement{};
        let c_gp_abs = MoliGridItemPlacement{};
        if (pnode := parent_node_opt) {
            if (pnode.dom_node != NULL_NODE && @as(usize, pnode.dom_node) < ctx.grid_placements.len) {
                p_gp_abs = ctx.grid_placements[@as(usize, pnode.dom_node)];
            }
        }
        if (node.dom_node != NULL_NODE && @as(usize, node.dom_node) < ctx.grid_placements.len) {
            c_gp_abs = ctx.grid_placements[@as(usize, node.dom_node)];
        }
        if (parent_display.isGridContainer() && parent_is_abs_cb) {
            if (p_gp_abs.writing_mode != 0 && parent_tid != NULL_TAFFY_NODE && parent_lbox_id != NULL_BOX && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len) {
                // Vertical writing-mode grid container (`vertical-rl` / `vertical-lr`):
                // rows map to physical X (right-to-left for vertical-rl, left-to-right for vertical-lr),
                // columns map to physical Y (top-to-bottom for LTR, bottom-to-top for RTL).
                const g_style = ctx.taffy_tree.style(parent_tid) catch taffy.Style{};
                const c_style = ctx.taffy_tree.style(tid) catch node.style.taffy_style;
                const p_lbox = layout_tree.boxes.items[@as(usize, parent_lbox_id)];
                const row_rev = (p_gp_abs.writing_mode == 1);
                const col_rev = p_gp_abs.is_rtl;
                const row_r = td_resolveGridAxisForDescendant(
                    g_style.grid_template_columns,
                    g_style.gap.width,
                    p_lbox.padding_box.x,
                    p_lbox.padding_box.width,
                    p_lbox.content_box.x,
                    p_lbox.content_box.width,
                    c_style.grid_column.start,
                    c_style.grid_column.end,
                    g_style.justify_content,
                    g_style.align_content,
                    true,
                    row_rev,
                );
                const col_r = td_resolveGridAxisForDescendant(
                    g_style.grid_template_rows,
                    g_style.gap.height,
                    p_lbox.padding_box.y,
                    p_lbox.padding_box.height,
                    p_lbox.content_box.y,
                    p_lbox.content_box.height,
                    c_style.grid_row.start,
                    c_style.grid_row.end,
                    g_style.justify_content,
                    g_style.align_content,
                    false,
                    col_rev,
                );
                const res = td_resolveOutOfFlowBox(
                    ctx,
                    tid,
                    node,
                    parent_x,
                    parent_y,
                    row_r.origin,
                    col_r.origin,
                    row_r.size,
                    col_r.size,
                    false,
                    parent_display.isGridContainer(),
                    &t_layout,
                )?;
                abs_x = res.abs_x;
                abs_y = res.abs_y;
                box_w = res.box_w;
                box_h = res.box_h;
                let auto_x = true;
                let auto_y = true;
                if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                    auto_x = (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto);
                    auto_y = (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Auto);
                }
                if (auto_x) {
                    const child_x_rev = td_boxAxisReversed(c_gp_abs.writing_mode, c_gp_abs.is_rtl, true);
                    abs_x = td_alignAbsposInAxis(
                        row_r.origin,
                        row_r.size,
                        box_w,
                        t_layout.margin.left,
                        t_layout.margin.right,
                        c_gp_abs.align_self_kind,
                        c_gp_abs.align_self_safe,
                        p_gp_abs.align_items_kind,
                        p_gp_abs.align_items_safe,
                        row_rev,
                        child_x_rev != row_rev,
                        false,
                        !row_rev,
                    );
                }
                if (auto_y) {
                    const child_y_rev = td_boxAxisReversed(c_gp_abs.writing_mode, c_gp_abs.is_rtl, false);
                    abs_y = td_alignAbsposInAxis(
                        col_r.origin,
                        col_r.size,
                        box_h,
                        t_layout.margin.top,
                        t_layout.margin.bottom,
                        c_gp_abs.justify_self_kind,
                        c_gp_abs.justify_self_safe,
                        p_gp_abs.justify_items_kind,
                        p_gp_abs.justify_items_safe,
                        col_rev,
                        child_y_rev != col_rev,
                        true,
                        !col_rev,
                    );
                }
            } else if (c_gp_abs.writing_mode != 0 && parent_tid != NULL_TAFFY_NODE && parent_lbox_id != NULL_BOX && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len) {
                // Horizontal-tb grid container with an orthogonal (vertical) abspos child:
                // re-resolve against the grid area only when tracks are definite/fr (preserve
                // Taffy's already-computed abspos layout for intrinsic/repeat tracks like fit-content()).
                const g_style = ctx.taffy_tree.style(parent_tid) catch taffy.Style{};
                const has_unresolved = td_axisHasIntrinsicOrRepeat(g_style.grid_template_rows) || td_axisHasIntrinsicOrRepeat(g_style.grid_template_columns);
                if (!has_unresolved) {
                const c_style = ctx.taffy_tree.style(tid) catch node.style.taffy_style;
                const p_lbox = layout_tree.boxes.items[@as(usize, parent_lbox_id)];
                const col_r = td_resolveGridAxisForDescendant(
                    g_style.grid_template_columns,
                    g_style.gap.width,
                    p_lbox.padding_box.x,
                    p_lbox.padding_box.width,
                    p_lbox.content_box.x,
                    p_lbox.content_box.width,
                    c_style.grid_column.start,
                    c_style.grid_column.end,
                    g_style.justify_content,
                    g_style.align_content,
                    true,
                    p_gp_abs.is_rtl,
                );
                const row_r = td_resolveGridAxisForDescendant(
                    g_style.grid_template_rows,
                    g_style.gap.height,
                    p_lbox.padding_box.y,
                    p_lbox.padding_box.height,
                    p_lbox.content_box.y,
                    p_lbox.content_box.height,
                    c_style.grid_row.start,
                    c_style.grid_row.end,
                    g_style.justify_content,
                    g_style.align_content,
                    false,
                    false,
                );
                const res = td_resolveOutOfFlowBox(
                    ctx,
                    tid,
                    node,
                    parent_x,
                    parent_y,
                    col_r.origin,
                    row_r.origin,
                    col_r.size,
                    row_r.size,
                    false,
                    parent_display.isGridContainer(),
                    &t_layout,
                )?;
                abs_x = res.abs_x;
                abs_y = res.abs_y;
                box_w = res.box_w;
                box_h = res.box_h;
                let auto_x = true;
                let auto_y = true;
                if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                    auto_x = (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto);
                    auto_y = (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Auto);
                }
                if (auto_x) {
                    const child_x_rev = td_boxAxisReversed(c_gp_abs.writing_mode, c_gp_abs.is_rtl, true);
                    abs_x = td_alignAbsposInAxis(
                        col_r.origin,
                        col_r.size,
                        box_w,
                        t_layout.margin.left,
                        t_layout.margin.right,
                        c_gp_abs.justify_self_kind,
                        c_gp_abs.justify_self_safe,
                        p_gp_abs.justify_items_kind,
                        p_gp_abs.justify_items_safe,
                        p_gp_abs.is_rtl,
                        child_x_rev != p_gp_abs.is_rtl,
                        true,
                        !p_gp_abs.is_rtl,
                    );
                }
                if (auto_y) {
                    const child_y_rev = td_boxAxisReversed(c_gp_abs.writing_mode, c_gp_abs.is_rtl, false);
                    abs_y = td_alignAbsposInAxis(
                        row_r.origin,
                        row_r.size,
                        box_h,
                        t_layout.margin.top,
                        t_layout.margin.bottom,
                        c_gp_abs.align_self_kind,
                        c_gp_abs.align_self_safe,
                        p_gp_abs.align_items_kind,
                        p_gp_abs.align_items_safe,
                        false,
                        child_y_rev,
                        false,
                        true,
                    );
                }
                } else {
                    abs_x = parent_x + t_layout.location.x;
                    abs_y = parent_y + t_layout.location.y;
                    box_w = t_layout.size.width;
                    box_h = t_layout.size.height;
                }
            } else {
                // Taffy's `layoutGridAbsoluteChildren` already resolved this abspos item against
                // its grid area (including auto-fit collapsing, content alignment, and gaps).
                abs_x = parent_x + t_layout.location.x;
                abs_y = parent_y + t_layout.location.y;
                box_w = t_layout.size.width;
                box_h = t_layout.size.height;
                // Apply `safe` overflow alignment fallback on horizontal-tb positioned grid abspos items.
                const eff_js_safe = if (c_gp_abs.justify_self_kind == .Auto) p_gp_abs.justify_items_safe else c_gp_abs.justify_self_safe;
                const eff_as_safe = if (c_gp_abs.align_self_kind == .Auto) p_gp_abs.align_items_safe else c_gp_abs.align_self_safe;
                if ((eff_js_safe || eff_as_safe) && parent_tid != NULL_TAFFY_NODE && parent_lbox_id != NULL_BOX && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len) {
                    let auto_x = true;
                    let auto_y = true;
                    if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                        auto_x = (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto);
                        auto_y = (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Auto);
                    }
                    const g_style = ctx.taffy_tree.style(parent_tid) catch taffy.Style{};
                    const c_style = ctx.taffy_tree.style(tid) catch node.style.taffy_style;
                    const p_lbox = layout_tree.boxes.items[@as(usize, parent_lbox_id)];
                    if (eff_js_safe && auto_x) {
                        const col_r = td_resolveGridAxisForDescendant(
                            g_style.grid_template_columns,
                            g_style.gap.width,
                            p_lbox.padding_box.x,
                            p_lbox.padding_box.width,
                            p_lbox.content_box.x,
                            p_lbox.content_box.width,
                            c_style.grid_column.start,
                            c_style.grid_column.end,
                            g_style.justify_content,
                            g_style.align_content,
                            true,
                            p_gp_abs.is_rtl,
                        );
                        if (box_w + t_layout.margin.left + t_layout.margin.right > col_r.size) {
                            abs_x = if (p_gp_abs.is_rtl)
                                (col_r.origin + col_r.size - box_w - t_layout.margin.right)
                            else
                                (col_r.origin + t_layout.margin.left);
                        }
                    }
                    if (eff_as_safe && auto_y) {
                        const row_r = td_resolveGridAxisForDescendant(
                            g_style.grid_template_rows,
                            g_style.gap.height,
                            p_lbox.padding_box.y,
                            p_lbox.padding_box.height,
                            p_lbox.content_box.y,
                            p_lbox.content_box.height,
                            c_style.grid_row.start,
                            c_style.grid_row.end,
                            g_style.justify_content,
                            g_style.align_content,
                            false,
                            false,
                        );
                        if (box_h + t_layout.margin.top + t_layout.margin.bottom > row_r.size) {
                            abs_y = row_r.origin + t_layout.margin.top;
                        }
                    }
                }
            }
        } else {
            let eff_cb_x = cb.abs_origin_x;
            let eff_cb_y = cb.abs_origin_y;
            let eff_cb_w = cb.abs_width;
            let eff_cb_h = cb.abs_height;
            if (cb.abs_grid_tid != NULL_TAFFY_NODE && !parent_display.isGridContainer()) {
                if (g_style := ctx.taffy_tree.style(cb.abs_grid_tid) catch null) {
                    const c_style = ctx.taffy_tree.style(tid) catch node.style.taffy_style;
                    const g_rtl = (g_style.direction == .Rtl);
                    const col_r = td_resolveGridAxisForDescendant(
                        g_style.grid_template_columns,
                        g_style.gap.width,
                        cb.abs_origin_x,
                        cb.abs_width,
                        cb.abs_grid_content_x,
                        cb.abs_grid_content_w,
                        c_style.grid_column.start,
                        c_style.grid_column.end,
                        g_style.justify_content,
                        g_style.align_content,
                        true,
                        g_rtl,
                    );
                    const row_r = td_resolveGridAxisForDescendant(
                        g_style.grid_template_rows,
                        g_style.gap.height,
                        cb.abs_origin_y,
                        cb.abs_height,
                        cb.abs_grid_content_y,
                        cb.abs_grid_content_h,
                        c_style.grid_row.start,
                        c_style.grid_row.end,
                        g_style.justify_content,
                        g_style.align_content,
                        false,
                        false,
                    );
                    eff_cb_x = col_r.origin;
                    eff_cb_w = col_r.size;
                    eff_cb_y = row_r.origin;
                    eff_cb_h = row_r.size;
                }
            }
            const res = td_resolveOutOfFlowBox(
                ctx,
                tid,
                node,
                parent_x,
                parent_y,
                eff_cb_x,
                eff_cb_y,
                eff_cb_w,
                eff_cb_h,
                false,
                parent_display.isGridContainer(),
                &t_layout,
            )?;
            abs_x = res.abs_x;
            abs_y = res.abs_y;
            box_w = res.box_w;
            box_h = res.box_h;
            // CSS Grid §9.1: When a grid container is NOT the containing block of its abspos child
            // (`position: static`), the child's static position aligns against the grid container's
            // content box (ignoring `grid-area`/`grid-column`/`grid-row`).
            if (parent_display.isGridContainer() && parent_lbox_id != NULL_BOX && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len) {
                let auto_x = true;
                let auto_y = true;
                if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                    auto_x = (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto);
                    auto_y = (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Auto);
                }
                const p_cb = layout_tree.boxes.items[@as(usize, parent_lbox_id)].content_box;
                if (p_gp_abs.writing_mode == 0) {
                    if (auto_x) {
                        const px_rev = p_gp_abs.is_rtl;
                        const cx_rev = td_boxAxisReversed(c_gp_abs.writing_mode, c_gp_abs.is_rtl, true);
                        abs_x = td_alignAbsposInAxis(
                            p_cb.x,
                            p_cb.width,
                            box_w,
                            t_layout.margin.left,
                            t_layout.margin.right,
                            c_gp_abs.justify_self_kind,
                            c_gp_abs.justify_self_safe,
                            p_gp_abs.justify_items_kind,
                            p_gp_abs.justify_items_safe,
                            px_rev,
                            cx_rev != px_rev,
                            true,
                            !px_rev,
                        );
                    }
                    if (auto_y) {
                        const cy_rev = td_boxAxisReversed(c_gp_abs.writing_mode, c_gp_abs.is_rtl, false);
                        abs_y = td_alignAbsposInAxis(
                            p_cb.y,
                            p_cb.height,
                            box_h,
                            t_layout.margin.top,
                            t_layout.margin.bottom,
                            c_gp_abs.align_self_kind,
                            c_gp_abs.align_self_safe,
                            p_gp_abs.align_items_kind,
                            p_gp_abs.align_items_safe,
                            false,
                            cy_rev,
                            false,
                            true,
                        );
                    }
                } else {
                    const row_rev = (p_gp_abs.writing_mode == 1);
                    const col_rev = p_gp_abs.is_rtl;
                    if (auto_x) {
                        const cx_rev = td_boxAxisReversed(c_gp_abs.writing_mode, c_gp_abs.is_rtl, true);
                        abs_x = td_alignAbsposInAxis(
                            p_cb.x,
                            p_cb.width,
                            box_w,
                            t_layout.margin.left,
                            t_layout.margin.right,
                            c_gp_abs.align_self_kind,
                            c_gp_abs.align_self_safe,
                            p_gp_abs.align_items_kind,
                            p_gp_abs.align_items_safe,
                            row_rev,
                            cx_rev != row_rev,
                            false,
                            !row_rev,
                        );
                    }
                    if (auto_y) {
                        const cy_rev = td_boxAxisReversed(c_gp_abs.writing_mode, c_gp_abs.is_rtl, false);
                        abs_y = td_alignAbsposInAxis(
                            p_cb.y,
                            p_cb.height,
                            box_h,
                            t_layout.margin.top,
                            t_layout.margin.bottom,
                            c_gp_abs.justify_self_kind,
                            c_gp_abs.justify_self_safe,
                            p_gp_abs.justify_items_kind,
                            p_gp_abs.justify_items_safe,
                            col_rev,
                            cy_rev != col_rev,
                            true,
                            !col_rev,
                        );
                    }
                }
            }
        }
        // CSS Align 3 §abspos-sizing (w3c/csswg-drafts#4659):
        // For an abspos child of a flex container with explicit `center` alignment and auto insets + auto size,
        // the available space in that axis is double the distance between the center of the static
        // position rectangle (parent flex container's content box) and the closest edge of the
        // containing block.
        if (parent_display.isFlexContainer()
            && !parent_is_abs_cb
            && parent_lbox_id != NULL_BOX
            && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len)
        {
            if (pnode := parent_node_opt) {
                if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                    const p_style = pnode.style.taffy_style;
                    const p_is_row = (p_style.flex_direction == .Row || p_style.flex_direction == .RowReverse);
                    const p_cb = layout_tree.boxes.items[@as(usize, parent_lbox_id)].content_box;
                    const auto_x = (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto && cv.box.width.kind == .Auto);
                    const auto_y = (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Auto && cv.box.height.kind == .Auto);
                    const align_x_center = if (p_is_row)
                        (p_gp_abs.justify_content_kind == .Center)
                    else
                        (c_gp_abs.align_self_kind == .Center || (c_gp_abs.align_self_kind == .Auto && p_gp_abs.align_items_kind == .Center));
                    const align_y_center = if (p_is_row)
                        (c_gp_abs.align_self_kind == .Center || (c_gp_abs.align_self_kind == .Auto && p_gp_abs.align_items_kind == .Center))
                    else
                        (p_gp_abs.justify_content_kind == .Center);
                    if (auto_x && align_x_center && std.math.isFinite(cb.abs_width) && cb.abs_width > 0.0) {
                        const static_cx = p_cb.x + p_cb.width * 0.5;
                        const min_dist_x = @min(static_cx - cb.abs_origin_x, (cb.abs_origin_x + cb.abs_width) - static_cx);
                        const avail_w = min_dist_x * 2.0 - t_layout.margin.left - t_layout.margin.right;
                        if (avail_w > 0.0) {
                            const TSize = taffy.Size;
                            const TAvail = taffy.AvailableSpace;
                            const h_avail_c = if (cv.box.height.kind != .Auto) TAvail.definite(box_h) else TAvail.maxContent();
                            ctx.taffy_tree.computeLayoutWithBaselines(tid, TSize<TAvail>{ width: TAvail.maxContent(), height: h_avail_c }, td_measureTaffyNodeWithBaselines, null)?;
                            const max_lay_c = ctx.taffy_tree.layout(tid)?;
                            const max_w_c = max_lay_c.size.width;
                            ctx.taffy_tree.computeLayoutWithBaselines(tid, TSize<TAvail>{ width: TAvail.minContent(), height: h_avail_c }, td_measureTaffyNodeWithBaselines, null)?;
                            const min_lay_c = ctx.taffy_tree.layout(tid)?;
                            const min_w_c = min_lay_c.size.width;
                            const fit_w_c = @min(max_w_c, @max(min_w_c, avail_w));
                            if (fit_w_c != box_w) {
                                const fit_avail = TSize<TAvail>{
                                    width: TAvail.definite(fit_w_c),
                                    height: h_avail_c,
                                };
                                ctx.taffy_tree.computeLayoutWithBaselines(tid, fit_avail, td_measureTaffyNodeWithBaselines, null)?;
                                const fit_lay = ctx.taffy_tree.layout(tid)?;
                                box_w = fit_w_c;
                                if (cv.box.height.kind == .Auto) {
                                    box_h = fit_lay.size.height;
                                }
                            }
                            abs_x = static_cx - box_w * 0.5;
                        }
                    }
                    if (auto_y && align_y_center && std.math.isFinite(cb.abs_height) && cb.abs_height > 0.0) {
                        const static_cy = p_cb.y + p_cb.height * 0.5;
                        const min_dist_y = @min(static_cy - cb.abs_origin_y, (cb.abs_origin_y + cb.abs_height) - static_cy);
                        const avail_h = min_dist_y * 2.0 - t_layout.margin.top - t_layout.margin.bottom;
                        if (avail_h > 0.0) {
                            const TSize = taffy.Size;
                            const TAvail = taffy.AvailableSpace;
                            const w_avail_c = if (cv.box.width.kind != .Auto) TAvail.definite(box_w) else TAvail.maxContent();
                            ctx.taffy_tree.computeLayoutWithBaselines(tid, TSize<TAvail>{ width: w_avail_c, height: TAvail.maxContent() }, td_measureTaffyNodeWithBaselines, null)?;
                            const max_lay_hc = ctx.taffy_tree.layout(tid)?;
                            const max_h_c = max_lay_hc.size.height;
                            ctx.taffy_tree.computeLayoutWithBaselines(tid, TSize<TAvail>{ width: w_avail_c, height: TAvail.minContent() }, td_measureTaffyNodeWithBaselines, null)?;
                            const min_lay_hc = ctx.taffy_tree.layout(tid)?;
                            const min_h_c = min_lay_hc.size.height;
                            const fit_h_c = @min(max_h_c, @max(min_h_c, avail_h));
                            if (fit_h_c != box_h) {
                                const fit_avail = TSize<TAvail>{
                                    width: w_avail_c,
                                    height: TAvail.definite(fit_h_c),
                                };
                                ctx.taffy_tree.computeLayoutWithBaselines(tid, fit_avail, td_measureTaffyNodeWithBaselines, null)?;
                                const fit_lay = ctx.taffy_tree.layout(tid)?;
                                box_h = fit_h_c;
                                if (cv.box.width.kind == .Auto) {
                                    box_w = fit_lay.size.width;
                                }
                            }
                            abs_y = static_cy - box_h * 0.5;
                        }
                    }
                }
            }
        }
        if (node.style.display.isInlineLevel()
            && !parent_display.isGridContainer()
            && !parent_display.isFlexContainer()
            && parent_display != .Inline
            && parent_lbox_id != NULL_BOX)
        {
            if (pnode := parent_node_opt) {
                if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                    if (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto) {
                        if (pcv := td_getComputedValues(ctx.styles, pnode.dom_node)) {
                            abs_x = td_computeInlineAbsStaticX(
                                ctx,
                                layout_tree,
                                pnode,
                                parent_lbox_id,
                                box_id,
                                box_w,
                                abs_y,
                                abs_x,
                                pcv,
                            );
                        }
                    }
                }
            }
        } else if (!node.style.display.isInlineLevel()
            && !parent_display.isGridContainer()
            && !parent_display.isFlexContainer()
            && parent_display != .Inline
            && parent_lbox_id != NULL_BOX
            && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len)
        {
            if (pnode := parent_node_opt) {
                if (pnode.establishes_ifc) {
                    if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                        const auto_x = (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto);
                        const auto_y = (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Auto);
                        if (auto_x || auto_y) {
                            const p_lbox = &layout_tree.boxes.items[@as(usize, parent_lbox_id)];
                            const p_cb = p_lbox.content_box;
                            let found_prev = false;
                            let max_prev_b: f32 = p_cb.y;
                            let cid = p_lbox.first_child;
                            let guard: u32 = 0;
                            while (cid != NULL_BOX && @as(usize, cid) < layout_tree.boxes.items.len && guard < 4096) : (guard += 1) {
                                const cbox = &layout_tree.boxes.items[@as(usize, cid)];
                                if (!cbox.is_out_of_flow) {
                                    found_prev = true;
                                    const cb_bottom = cbox.border_box.y + cbox.border_box.height;
                                    if (cb_bottom > max_prev_b) {
                                        max_prev_b = cb_bottom;
                                    }
                                }
                                cid = cbox.next_sibling;
                            }
                            if (found_prev) {
                                if (auto_y) {
                                    abs_y = max_prev_b + t_layout.margin.top;
                                }
                                if (auto_x) {
                                    let is_rtl = false;
                                    if (pcv := td_getComputedValues(ctx.styles, pnode.dom_node)) {
                                        is_rtl = (pcv.inherited_box.direction == .Rtl);
                                    }
                                    abs_x = if (is_rtl)
                                        (p_cb.x + p_cb.width - box_w - t_layout.margin.right)
                                    else
                                        (p_cb.x + t_layout.margin.left);
                                }
                            }
                        }
                    }
                }
            }
        } else if (parent_display == .Inline && parent_lbox_id != NULL_BOX) {
            if (pnode := parent_node_opt) {
                if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                    const auto_x = (cv.position.left.kind == .Auto && cv.position.right.kind == .Auto);
                    const auto_y = (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Auto);
                    if (auto_x || auto_y) {
                        const p_dom = if (pnode.dom_node != NULL_NODE) pnode.dom_node else pnode.owner_dom_node;
                        if (pcv := td_getComputedValues(ctx.styles, p_dom)) {
                            const spos = td_computeInlineParentAbsStaticPos(
                                ctx,
                                layout_tree,
                                parent_lbox_id,
                                parent_tid,
                                node.style.display.isInlineLevel(),
                                box_w,
                                box_h,
                                pcv,
                                auto_x,
                                auto_y,
                            );
                            if (spos.has_x) abs_x = spos.x;
                            if (spos.has_y) abs_y = spos.y;
                        }
                    }
                }
            }
        }
    } else if (node.style.position == .Relative && parent_display == .Inline) {
        // Block-level `position: relative` inside `display: inline` resolves percentage `top`/`bottom`
        // against the nearest block container ancestor's definite height rather than the inline box.
        if (bh := block_cb_h) {
            const gp_rel: MoliGridItemPlacement? = if (node.dom_node != NULL_NODE && @as(usize, node.dom_node) < ctx.grid_placements.len)
                ctx.grid_placements[@as(usize, node.dom_node)]
            else
                null;
            if (gp := gp_rel) {
                if (gp.top_calc.hasPctDependency()) {
                    abs_y += gp.top_calc.resolveSigned(bh);
                } else if (gp.bottom_calc.hasPctDependency()) {
                    abs_y -= gp.bottom_calc.resolveSigned(bh);
                } else if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                    if (cv.position.top.kind == .Percent && std.math.isFinite(cv.position.top.value)) {
                        abs_y += bh * (cv.position.top.value / 100.0);
                    } else if (cv.position.bottom.kind == .Percent && std.math.isFinite(cv.position.bottom.value)) {
                        abs_y -= bh * (cv.position.bottom.value / 100.0);
                    }
                }
            } else if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                if (cv.position.top.kind == .Percent && std.math.isFinite(cv.position.top.value)) {
                    abs_y += bh * (cv.position.top.value / 100.0);
                } else if (cv.position.bottom.kind == .Percent && std.math.isFinite(cv.position.bottom.value)) {
                    abs_y -= bh * (cv.position.bottom.value / 100.0);
                }
            }
        }
    } else if (node.style.position == .Relative
        && (node.style.display.isInternalTableContainmentIneligible() || node.style.display == .TableCell || node.style.display == .TableCaption))
    {
        // Taffy's table layout ignores `inset` on table-internal boxes (`tr`, `td`, `th`, `tbody`, etc.),
        // so apply CSS Position 3 relative offsets during projection.
        if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
            const rel = td_computeRelativeOffsets(cv, cb.abs_width, block_cb_h);
            abs_x += rel.dx;
            abs_y += rel.dy;
        }
    } else if (node.style.position == .Relative) {
        if (bh := block_cb_h) {
            const gp_rel: MoliGridItemPlacement? = if (node.dom_node != NULL_NODE && @as(usize, node.dom_node) < ctx.grid_placements.len)
                ctx.grid_placements[@as(usize, node.dom_node)]
            else
                null;
            if (gp := gp_rel) {
                if (gp.top_calc.hasPctDependency()) {
                    abs_y += gp.top_calc.resolveSigned(bh);
                } else if (gp.bottom_calc.hasPctDependency()) {
                    abs_y -= gp.bottom_calc.resolveSigned(bh);
                } else if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                    if (cv.position.top.kind == .Percent && std.math.isFinite(cv.position.top.value)) {
                        abs_y += bh * (cv.position.top.value / 100.0);
                    } else if (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Percent && std.math.isFinite(cv.position.bottom.value)) {
                        abs_y -= bh * (cv.position.bottom.value / 100.0);
                    }
                }
            } else if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
                if (cv.position.top.kind == .Percent && std.math.isFinite(cv.position.top.value)) {
                    abs_y += bh * (cv.position.top.value / 100.0);
                } else if (cv.position.top.kind == .Auto && cv.position.bottom.kind == .Percent && std.math.isFinite(cv.position.bottom.value)) {
                    abs_y -= bh * (cv.position.bottom.value / 100.0);
                }
            }
        }
    }

    if (!node.is_anonymous
        && !node.style.position.isOutOfFlow()
        && node.dom_node != NULL_NODE
        && node.owner_dom_node != NULL_NODE
        && node.owner_dom_node != node.dom_node)
    {
        // CSS Position 3 / Block-in-Inline: A block promoted out of an inline ancestor
        // by IB-split inherits any `position: relative` offsets of its enclosing inline ancestors.
        let p_dom_stop: u32 = NULL_NODE;
        if (pnode := parent_node_opt) {
            p_dom_stop = pnode.dom_node;
        }
        const rel_cb_w: f32 = if (parent_lbox_id != NULL_BOX && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len)
            layout_tree.boxes.items[@as(usize, parent_lbox_id)].content_box.width
        else
            cb.abs_width;
        let anc_dom: u32 = node.owner_dom_node;
        let anc_guard: u32 = 0;
        while (anc_dom != NULL_NODE && anc_dom != p_dom_stop && @as(usize, anc_dom) < ctx.doc.nodes.items.len && anc_guard < 64) : (anc_guard += 1) {
            if (acv := td_getComputedValues(ctx.styles, anc_dom)) {
                if (acv.box.display != .Inline) {
                    break;
                }
                if (acv.position.position == .Relative) {
                    const rel = td_computeRelativeOffsets(acv, rel_cb_w, block_cb_h);
                    abs_x += rel.dx;
                    abs_y += rel.dy;
                }
            } else {
                break;
            }
            anc_dom = ctx.doc.nodes.items[@as(usize, anc_dom)].parent;
        }
    }

    let va_shift: f32 = 0.0;
    if (@as(usize, box_id) < ctx.box_va_shift.items.len) {
        va_shift = ctx.box_va_shift.items[@as(usize, box_id)];
        abs_y -= va_shift;
    }

    // CSS Box Alignment §5.4: `safe` overflow alignment for in-flow grid items
    // (`align-self`/`align-items`/`justify-self`/`justify-items`).
    if (parent_display.isGridContainer() && !node.style.position.isOutOfFlow()
        && parent_tid != NULL_TAFFY_NODE && parent_lbox_id != NULL_BOX
        && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len)
    {
        let p_gp_s = MoliGridItemPlacement{};
        let c_gp_s = MoliGridItemPlacement{};
        if (pnode := parent_node_opt) {
            if (pnode.dom_node != NULL_NODE && @as(usize, pnode.dom_node) < ctx.grid_placements.len) {
                p_gp_s = ctx.grid_placements[@as(usize, pnode.dom_node)];
            }
        }
        if (node.dom_node != NULL_NODE && @as(usize, node.dom_node) < ctx.grid_placements.len) {
            c_gp_s = ctx.grid_placements[@as(usize, node.dom_node)];
        }
        const eff_js_safe = if (c_gp_s.justify_self_kind == .Auto) p_gp_s.justify_items_safe else c_gp_s.justify_self_safe;
        const eff_as_safe = if (c_gp_s.align_self_kind == .Auto) p_gp_s.align_items_safe else c_gp_s.align_self_safe;
        if (eff_js_safe || eff_as_safe) {
            const g_style = ctx.taffy_tree.style(parent_tid) catch taffy.Style{};
            const c_style = ctx.taffy_tree.style(tid) catch node.style.taffy_style;
            const p_lbox = layout_tree.boxes.items[@as(usize, parent_lbox_id)];
            if (eff_js_safe && !c_style.margin.left.isAuto() && !c_style.margin.right.isAuto()) {
                let col_start_p = c_style.grid_column.start;
                let col_end_p = c_style.grid_column.end;
                if (col_start_p.kind == .Line && col_end_p.kind == .Auto) {
                    col_end_p = taffy.GridPlacement.span(1);
                }
                if (col_start_p.kind != .Auto || col_end_p.kind != .Auto) {
                    const col_r = td_resolveGridAxisForDescendant(
                        g_style.grid_template_columns,
                        g_style.gap.width,
                        p_lbox.padding_box.x,
                        p_lbox.padding_box.width,
                        p_lbox.content_box.x,
                        p_lbox.content_box.width,
                        col_start_p,
                        col_end_p,
                        g_style.justify_content,
                        g_style.align_content,
                        true,
                        p_gp_s.is_rtl,
                    );
                    if (box_w + t_layout.margin.left + t_layout.margin.right > col_r.size) {
                        abs_x = if (p_gp_s.is_rtl)
                            (col_r.origin + col_r.size - box_w - t_layout.margin.right)
                        else
                            (col_r.origin + t_layout.margin.left);
                    }
                }
            }
            if (eff_as_safe && !c_style.margin.top.isAuto() && !c_style.margin.bottom.isAuto()) {
                let row_start_p = c_style.grid_row.start;
                let row_end_p = c_style.grid_row.end;
                if (row_start_p.kind == .Line && row_end_p.kind == .Auto) {
                    row_end_p = taffy.GridPlacement.span(1);
                }
                if (row_start_p.kind != .Auto || row_end_p.kind != .Auto) {
                    const row_r = td_resolveGridAxisForDescendant(
                        g_style.grid_template_rows,
                        g_style.gap.height,
                        p_lbox.padding_box.y,
                        p_lbox.padding_box.height,
                        p_lbox.content_box.y,
                        p_lbox.content_box.height,
                        row_start_p,
                        row_end_p,
                        g_style.justify_content,
                        g_style.align_content,
                        false,
                        false,
                    );
                    if (box_h + t_layout.margin.top + t_layout.margin.bottom > row_r.size) {
                        abs_y = row_r.origin + t_layout.margin.top;
                    }
                }
            }
        }
    }

    const lkind = td_mapBoxKindToLayoutKind(node.kind, node.style.display);
    const alloc_dom: u32 = if (!node.is_anonymous && node.dom_node != NULL_NODE)
        node.dom_node
    else
        NULL_DOM_NODE;

    const lbox_id = layout_tree.allocBox(alloc_dom, lkind)?;
    while (ctx.lbox_to_box.items.len <= @as(usize, lbox_id)) {
        ctx.lbox_to_box.push(NULL_BOX_ID)?;
    }
    ctx.lbox_to_box.items[@as(usize, lbox_id)] = box_id;
    if (parent_lbox_id != NULL_BOX) {
        layout_tree.appendChild(parent_lbox_id, lbox_id);
    }

    // Non-anonymous element boxes take priority in `dom_to_box` lookup.
    if (!node.is_anonymous && node.dom_node != NULL_NODE) {
        layout_tree.bindDomNode(node.dom_node, lbox_id)?;
    }

    // Stacking context & containment classification (`stacking.rs`).
    const is_flex_or_grid_item: bool = parent_display.isFlexContainer()
        || parent_display.isGridContainer();
    const containment_eligible: bool = node.style.isEligibleForPaintOrLayoutContainment();
    const establishes_sc: bool = node.style.establishesStackingContext(
        is_root,
        is_flex_or_grid_item,
        containment_eligible,
    );

    const has_xform: bool = node.style.transform_2d != null;
    const xform_m: [6]f32 = td_extractTransformMatrix(&node.style);

    if (node.style.display == .Inline && node.kind != .Replaced && node.kind != .Text && !node.is_anonymous && !node.style.out_of_flow && box_h > 0.0) {
        const fs: f32 = if (node.style.parley_style.font_size > 0.0) node.style.parley_style.font_size else 16.0;
        const content_h: f32 = @round(fs * (17.0 / 16.0)) + @round(fs * (5.0 / 16.0));
        const min_inline_h = content_h + t_layout.padding.top + t_layout.padding.bottom + t_layout.border.top + t_layout.border.bottom;
        if (box_h < min_inline_h) {
            box_h = min_inline_h;
        }
    }

    if (node.kind == .Replaced
        && parent_display.isFlexContainer()
        && !node.style.out_of_flow
        && parent_lbox_id != NULL_BOX
        && @as(usize, parent_lbox_id) < layout_tree.boxes.items.len
        && parent_tid != NULL_TAFFY_NODE)
    {
        if (pnode := parent_node_opt) {
            const p_tstyle = ctx.taffy_tree.style(parent_tid) catch pnode.style.taffy_style;
            if (p_tstyle.display == .Flex && p_tstyle.flex_wrap == .NoWrap) {
                const n_tstyle = ctx.taffy_tree.style(tid) catch node.style.taffy_style;
                const align_self = n_tstyle.align_self;
                const eff_stretch = (align_self == .Stretch)
                    || (align_self == .Auto && (p_tstyle.align_items == null || p_tstyle.align_items == .Stretch));
                if (eff_stretch) {
                    const p_cb = layout_tree.boxes.items[@as(usize, parent_lbox_id)].content_box;
                    const p_is_row = p_tstyle.flex_direction == .Row || p_tstyle.flex_direction == .RowReverse;
                    if (p_is_row && n_tstyle.size.height.isAuto() && node.style.taffy_style.size.height.isAuto() && !n_tstyle.margin.top.isAuto() && !n_tstyle.margin.bottom.isAuto()) {
                        let stretched_h = @max(0.0, p_cb.height - t_layout.margin.top - t_layout.margin.bottom);
                        if (mh := n_tstyle.min_size.height.resolve(p_cb.height)) {
                            if (stretched_h < mh) stretched_h = mh;
                        }
                        if (xh := n_tstyle.max_size.height.resolve(p_cb.height)) {
                            if (stretched_h > xh) stretched_h = xh;
                        }
                        const min_pb_h = t_layout.padding.top + t_layout.padding.bottom + t_layout.border.top + t_layout.border.bottom;
                        if (stretched_h < min_pb_h) stretched_h = min_pb_h;
                        if (stretched_h > box_h) {
                            box_h = stretched_h;
                        }
                    } else if (!p_is_row && n_tstyle.size.width.isAuto() && node.style.taffy_style.size.width.isAuto() && !n_tstyle.margin.left.isAuto() && !n_tstyle.margin.right.isAuto()) {
                        let stretched_w = @max(0.0, p_cb.width - t_layout.margin.left - t_layout.margin.right);
                        if (mw := n_tstyle.min_size.width.resolve(p_cb.width)) {
                            if (stretched_w < mw) stretched_w = mw;
                        }
                        if (xw := n_tstyle.max_size.width.resolve(p_cb.width)) {
                            if (stretched_w > xw) stretched_w = xw;
                        }
                        const min_pb_w = t_layout.padding.left + t_layout.padding.right + t_layout.border.left + t_layout.border.right;
                        if (stretched_w < min_pb_w) stretched_w = min_pb_w;
                        if (stretched_w > box_w) {
                            box_w = stretched_w;
                        }
                    }
                }
            }
        }
    }

    let lbox = *layout_tree.boxes.items[@as(usize, lbox_id)];
    lbox.border_box = LayoutRect{
        x: abs_x,
        y: abs_y,
        width: box_w,
        height: box_h,
        visible: node.style.visible,
    };
    lbox.margin = EdgeSizes{
        top: t_layout.margin.top - va_shift,
        right: t_layout.margin.right,
        bottom: t_layout.margin.bottom + va_shift,
        left: t_layout.margin.left,
    };
    lbox.padding = EdgeSizes{
        top: t_layout.padding.top,
        right: t_layout.padding.right,
        bottom: t_layout.padding.bottom,
        left: t_layout.padding.left,
    };
    lbox.border = EdgeSizes{
        top: t_layout.border.top,
        right: t_layout.border.right,
        bottom: t_layout.border.bottom,
        left: t_layout.border.left,
    };
    lbox.syncBoxesFromBorderBox();

    lbox.z_index = node.style.effectiveZIndex();
    lbox.establishes_stacking_context = establishes_sc;
    lbox.pointer_events = node.style.pointer_events;
    lbox.visible = node.style.visible;
    lbox.opacity = node.style.opacity;
    lbox.has_transform = has_xform;
    lbox.transform_matrix = xform_m;
    lbox.is_out_of_flow = node.style.out_of_flow;
    lbox.is_fixed = (node.style.position == .Fixed);
    lbox.clips_overflow = node.style.clipsDescendantPaint(containment_eligible);
    lbox.scroll.overflow_x_clips = td_overflowClipsAxis(node.style.overflow_x);
    lbox.scroll.overflow_y_clips = td_overflowClipsAxis(node.style.overflow_y);
    lbox.baseline_offset = ctx.box_baseline.items[@as(usize, box_id)];

    // Update containing-block state for descendants.
    let next_cb = ContainingBlockState{
        fixed_origin_x: cb.fixed_origin_x,
        fixed_origin_y: cb.fixed_origin_y,
        fixed_width: cb.fixed_width,
        fixed_height: cb.fixed_height,
        abs_origin_x: cb.abs_origin_x,
        abs_origin_y: cb.abs_origin_y,
        abs_width: cb.abs_width,
        abs_height: cb.abs_height,
        abs_grid_tid: cb.abs_grid_tid,
        abs_grid_content_x: cb.abs_grid_content_x,
        abs_grid_content_y: cb.abs_grid_content_y,
        abs_grid_content_w: cb.abs_grid_content_w,
        abs_grid_content_h: cb.abs_grid_content_h,
    };
    const is_css_box = node.style.isCssBox();
    const pad_x = lbox.padding_box.x;
    const pad_y = lbox.padding_box.y;
    const pad_w = lbox.padding_box.width;
    const pad_h = lbox.padding_box.height;

    if (node.style.establishesFixedContainingBlock(is_root, is_css_box, containment_eligible)) {
        next_cb.fixed_origin_x = pad_x;
        next_cb.fixed_origin_y = pad_y;
        next_cb.fixed_width = pad_w;
        next_cb.fixed_height = pad_h;
    }
    const establishes_abs_cb = node.style.establishesAbsoluteContainingBlock(is_root, is_css_box, containment_eligible);
    if (establishes_abs_cb) {
        next_cb.abs_origin_x = pad_x;
        next_cb.abs_origin_y = pad_y;
        if (node.style.display == .Inline
            && node.kind != .Replaced
            && !td_inlineHasVisibleInlineFlowChild(ctx, node, 0))
        {
            next_cb.abs_width = t_layout.padding.left + t_layout.padding.right;
            next_cb.abs_height = t_layout.padding.top + t_layout.padding.bottom;
        } else {
            next_cb.abs_width = pad_w;
            next_cb.abs_height = pad_h;
        }
        if (node.anonymous_reason == .InlineSplitContinuation
            && node.style.display == .Inline
            && node.owner_dom_node != NULL_NODE)
        {
            const first_lbox_id = layout_tree.boxForDomNode(node.owner_dom_node);
            if (first_lbox_id != NULL_BOX && @as(usize, first_lbox_id) < layout_tree.boxes.items.len) {
                let fpb = layout_tree.boxes.items[@as(usize, first_lbox_id)].padding_box;
                if (fpb.width == 0.0 && fpb.height == 0.0) {
                    const f_parent = layout_tree.boxes.items[@as(usize, first_lbox_id)].parent;
                    if (layout_tree.isValidBox(f_parent)) {
                        const fp_box = layout_tree.boxes.items[@as(usize, f_parent)];
                        let line_top = fp_box.content_box.y;
                        let psib = fp_box.first_child;
                        let pguard: u32 = 0;
                        while (layout_tree.isValidBox(psib) && psib != first_lbox_id && pguard < 512) : (pguard += 1) {
                            const sbox = layout_tree.boxes.items[@as(usize, psib)];
                            if (!sbox.is_out_of_flow && sbox.border_box.height > 0.0) {
                                line_top = sbox.border_box.y;
                            }
                            psib = sbox.next_sibling;
                        }
                        fpb.y = line_top;
                    }
                }
                const lpb = LayoutRect{
                    x: next_cb.abs_origin_x,
                    y: next_cb.abs_origin_y,
                    width: next_cb.abs_width,
                    height: next_cb.abs_height,
                };
                // Resolve writing mode & direction from enclosing non-inline block container.
                let split_is_rtl = false;
                let split_is_vert = false;
                let split_blk_id: u32 = parent_lbox_id;
                let split_guard: u32 = 0;
                while (layout_tree.isValidBox(split_blk_id) && split_guard < 64) : (split_guard += 1) {
                    const sb = &layout_tree.boxes.items[@as(usize, split_blk_id)];
                    if (sb.kind != .Inline) break;
                    split_blk_id = sb.parent;
                }
                if (layout_tree.isValidBox(split_blk_id)) {
                    const sb_dom = layout_tree.boxes.items[@as(usize, split_blk_id)].dom_node;
                    if (sb_dom != NULL_DOM_NODE) {
                        if (sbcv := td_getComputedValues(ctx.styles, sb_dom)) {
                            split_is_rtl = (sbcv.inherited_box.direction == .Rtl);
                            split_is_vert = (sbcv.inherited_box.writing_mode == .VerticalLr || sbcv.inherited_box.writing_mode == .VerticalRl);
                        }
                    }
                }
                const cb_rect = td_computeInlineCbRect(fpb, lpb, 0.0, 0.0, 0.0, 0.0, split_is_rtl, split_is_vert);
                next_cb.abs_origin_x = cb_rect.x;
                next_cb.abs_origin_y = cb_rect.y;
                next_cb.abs_width = cb_rect.width;
                next_cb.abs_height = cb_rect.height;
            } else {
                // When the leading inline fragment was empty/omitted during IB-split
                // (e.g. `<span style="position:relative"><div></div>AA<div class="abs"></div></span>`),
                // anchor the inline CB top to the earliest preceding sibling block sharing the split
                // (or the preceding anonymous inline run inside the same block container).
                let anchor_y = next_cb.abs_origin_y;
                if (layout_tree.isValidBox(parent_lbox_id)) {
                    let cur = layout_tree.boxes.items[@as(usize, parent_lbox_id)].prev_sibling;
                    let sguard: u32 = 0;
                    let found_owner = false;
                    while (layout_tree.isValidBox(cur) && sguard < 64) : (sguard += 1) {
                        const cbox = layout_tree.boxes.items[@as(usize, cur)];
                        if (cbox.is_out_of_flow) {
                            cur = cbox.prev_sibling;
                            continue;
                        }
                        if (bn := td_vifcBoxNodeForLbox(ctx, cur)) {
                            if (bn.owner_dom_node == node.owner_dom_node || (cbox.dom_node != NULL_DOM_NODE && td_vifcDomIsDescendantOf(ctx.doc, cbox.dom_node, node.owner_dom_node))) {
                                if (cbox.border_box.y < anchor_y) anchor_y = cbox.border_box.y;
                                found_owner = true;
                                cur = cbox.prev_sibling;
                                continue;
                            }
                            if (found_owner && bn.anonymous_reason == .MixedFlowInlineRun && cbox.border_box.height > 0.0) {
                                if (cbox.border_box.y < anchor_y) anchor_y = cbox.border_box.y;
                                break;
                            }
                        }
                        if (found_owner) break;
                        cur = cbox.prev_sibling;
                    }
                }
                if (anchor_y < next_cb.abs_origin_y) {
                    next_cb.abs_origin_y = anchor_y;
                }
            }
        }
        if (node.style.display.isGridContainer()) {
            next_cb.abs_grid_tid = tid;
            next_cb.abs_grid_content_x = lbox.content_box.x;
            next_cb.abs_grid_content_y = lbox.content_box.y;
            next_cb.abs_grid_content_w = lbox.content_box.width;
            next_cb.abs_grid_content_h = lbox.content_box.height;
        } else {
            next_cb.abs_grid_tid = NULL_TAFFY_NODE;
        }
    } else if (!node.is_anonymous
        && node.dom_node != NULL_NODE
        && node.owner_dom_node != NULL_NODE
        && node.owner_dom_node != node.dom_node)
    {
        // Block-in-Inline promoted block: restore nearest positioned inline ancestor as
        // the absolute containing block for descendants (CSS Position 3 §2.1).
        let p_dom_stop_cb: u32 = NULL_NODE;
        if (pnode := parent_node_opt) {
            p_dom_stop_cb = pnode.dom_node;
        }
        let anc_dom_cb: u32 = node.owner_dom_node;
        let anc_cb_guard: u32 = 0;
        while (anc_dom_cb != NULL_NODE && anc_dom_cb != p_dom_stop_cb && @as(usize, anc_dom_cb) < ctx.doc.nodes.items.len && anc_cb_guard < 64) : (anc_cb_guard += 1) {
            if (acv := td_getComputedValues(ctx.styles, anc_dom_cb)) {
                if (acv.box.display != .Inline) {
                    break;
                }
                const anc_is_cb = (acv.position.position == .Relative
                    || acv.position.position == .Absolute
                    || acv.position.position == .Fixed
                    || acv.position.position == .Sticky
                    || acv.visual.establishes_transform_containing_block
                    || acv.visual.establishes_filter_containing_block);
                if (anc_is_cb) {
                    const anc_lbox_id = layout_tree.boxForDomNode(anc_dom_cb);
                    if (anc_lbox_id != NULL_BOX && @as(usize, anc_lbox_id) < layout_tree.boxes.items.len) {
                        const anc_lbox = layout_tree.boxes.items[@as(usize, anc_lbox_id)];
                        const apb = anc_lbox.padding_box;
                        next_cb.abs_origin_x = apb.x;
                        next_cb.abs_origin_y = apb.y;
                        if (anc_lbox.kind == .Inline && anc_lbox.first_child == NULL_BOX) {
                            next_cb.abs_width = anc_lbox.padding.left + anc_lbox.padding.right;
                            next_cb.abs_height = anc_lbox.padding.top + anc_lbox.padding.bottom;
                        } else {
                            next_cb.abs_width = apb.width;
                            next_cb.abs_height = apb.height;
                        }
                        next_cb.abs_grid_tid = NULL_TAFFY_NODE;
                    } else {
                        next_cb.abs_origin_x = abs_x;
                        next_cb.abs_origin_y = abs_y;
                        next_cb.abs_width = 0.0;
                        next_cb.abs_height = 0.0;
                        next_cb.abs_grid_tid = NULL_TAFFY_NODE;
                    }
                    break;
                }
            } else {
                break;
            }
            anc_dom_cb = ctx.doc.nodes.items[@as(usize, anc_dom_cb)].parent;
        }
    }

    let next_block_cb_h: f32? = block_cb_h;
    if (node.style.display != .Inline) {
        next_block_cb_h = null;
        let is_stretch_h = false;
        if (node.dom_node != NULL_NODE) {
            const gp_idx: usize = @as(usize, node.dom_node);
            if (gp_idx < ctx.grid_placements.len) {
                is_stretch_h = (ctx.grid_placements[gp_idx].height_intrinsic == .Stretch);
            }
        }
        if (is_stretch_h) {
            if (block_cb_h != null) {
                next_block_cb_h = lbox.content_box.height;
            }
        } else if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
            if (cv.box.height.kind == .Px) {
                if ((node.style.display == .Table
                        || node.style.display == .InlineTable
                        || node.style.display.isInternalTableContainmentIneligible())
                    && std.math.isFinite(cv.box.height.value))
                {
                    next_block_cb_h = cv.box.height.value;
                } else {
                    next_block_cb_h = lbox.content_box.height;
                }
            } else if (cv.box.height.kind == .Percent) {
                if (block_cb_h != null || parent_display.isFlexContainer() || node.style.position == .Fixed || node.style.position == .Absolute) {
                    next_block_cb_h = lbox.content_box.height;
                }
            } else if ((node.style.position == .Fixed || node.style.position == .Absolute)
                && cv.position.top.kind != .Auto
                && cv.position.bottom.kind != .Auto)
            {
                next_block_cb_h = lbox.content_box.height;
            } else if (parent_display.isFlexContainer() && block_cb_h != null) {
                // CSS Flexbox §9.8: stretched flex items in a definite-height row flex container
                // and flexed/definite-basis items in a definite-height column flex container have definite heights.
                if (pnode := parent_node_opt) {
                    const p_style = pnode.style.taffy_style;
                    const p_is_row = p_style.flex_direction == .Row || p_style.flex_direction == .RowReverse;
                    if (p_is_row) {
                        const eff_align_stretch = (node.style.taffy_style.align_self == .Stretch)
                            || (node.style.taffy_style.align_self == .Auto && (p_style.align_items == null || p_style.align_items == .Stretch));
                        if (eff_align_stretch && p_style.flex_wrap == .NoWrap) {
                            next_block_cb_h = lbox.content_box.height;
                        }
                    } else {
                        const has_flex = node.style.taffy_style.flex_grow > 0.0
                            || node.style.taffy_style.flex_shrink > 0.0
                            || !node.style.taffy_style.flex_basis.isAuto();
                        if (has_flex) {
                            next_block_cb_h = lbox.content_box.height;
                        }
                    }
                }
            } else if (parent_display.isGridContainer() && !node.style.out_of_flow && block_cb_h != null) {
                // CSS Grid §6.6 / §12.7: stretched grid items in a grid container with a definite
                // block size have a definite height equal to their used grid area height.
                if (pnode := parent_node_opt) {
                    const p_style = if (parent_tid != NULL_TAFFY_NODE)
                        (ctx.taffy_tree.style(parent_tid) catch pnode.style.taffy_style)
                    else
                        pnode.style.taffy_style;
                    const eff_align_stretch = (node.style.taffy_style.align_self == .Stretch)
                        || (node.style.taffy_style.align_self == .Auto && (p_style.align_items == null || p_style.align_items == .Stretch));
                    if (eff_align_stretch) {
                        next_block_cb_h = lbox.content_box.height;
                    }
                }
            }
        } else if (is_root) {
            next_block_cb_h = lbox.content_box.height;
        }
    }

    if (depth < MAX_DRIVER_DEPTH) {
        let child_parent_x = abs_x;
        let child_parent_y = abs_y;
        let child_parent_tid = tid;
        if (@as(usize, box_id) < ctx.box_flat_ifc_flex.items.len) {
            const flat_flex_tid = ctx.box_flat_ifc_flex.items[@as(usize, box_id)];
            if (flat_flex_tid != NULL_TAFFY_NODE) {
                const flat_cb = layout_tree.boxes.items[@as(usize, lbox_id)].content_box;
                const TSize = taffy.Size;
                const TAvail = taffy.AvailableSpace;
                const flat_avail = TSize<TAvail>{
                    width: TAvail.definite(@max(0.0, flat_cb.width)),
                    height: TAvail.definite(@max(0.0, flat_cb.height)),
                };
                ctx.taffy_tree.computeLayoutWithBaselines(flat_flex_tid, flat_avail, td_measureTaffyNodeWithBaselines, null)?;
                child_parent_x = flat_cb.x;
                child_parent_y = flat_cb.y;
                child_parent_tid = flat_flex_tid;
            }
        }
        if (node.style.display == .TableCell && node.first_child != NULL_BOX_ID && ctx.taffy_tree.childCount(tid) == 1) {
            const sole_tid = ctx.taffy_tree.children(tid)[0];
            const first_child_tid = ctx.box_to_taffy.items[@as(usize, node.first_child)];
            if (sole_tid != first_child_tid) {
                if (w_style := ctx.taffy_tree.style(sole_tid) catch null) {
                    if (w_style.display == .Flex) {
                        if (w_lay := ctx.taffy_tree.layout(sole_tid) catch null) {
                            child_parent_x += w_lay.location.x;
                            child_parent_y += w_lay.location.y;
                        }
                    }
                }
            }
        }
        let child_id = node.first_child;
        const can_shift_float_clear = (node.style.display == .Block
            && td_getNodeWritingMode(ctx, if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node) == .HorizontalTb);
        let float_clear_shift_y: f32 = 0.0;
        while (child_id != NULL_BOX_ID) {
            const cnode_fc = &ctx.box_tree.nodes.items[@as(usize, child_id)];
            const shift_this_child = can_shift_float_clear
                && float_clear_shift_y > 0.0
                && !cnode_fc.style.out_of_flow
                && cnode_fc.style.taffy_style.float == .None;
            const eff_child_parent_y = if (shift_this_child) child_parent_y + float_clear_shift_y else child_parent_y;
            td_projectSubtree(
                ctx,
                layout_tree,
                child_id,
                lbox_id,
                child_parent_tid,
                child_parent_x,
                eff_child_parent_y,
                next_cb,
                node.style.display,
                node,
                establishes_abs_cb,
                next_block_cb_h,
                false,
                depth + 1,
            )?;
            if (can_shift_float_clear
                && cnode_fc.style.display == .Block
                && cnode_fc.style.taffy_style.size.height.isAuto()
                && !cnode_fc.style.out_of_flow
                && cnode_fc.style.taffy_style.float == .None
                && cnode_fc.dom_node != NULL_NODE)
            {
                const c_dom_idx: usize = @as(usize, cnode_fc.dom_node);
                if (c_dom_idx < layout_tree.dom_to_box.items.len) {
                    const c_lbox_fc = layout_tree.dom_to_box.items[c_dom_idx];
                    if (c_lbox_fc != NULL_BOX && @as(usize, c_lbox_fc) < layout_tree.boxes.items.len) {
                        if (cleared_b := td_maxClearedFloatBottom(ctx, layout_tree, child_id)) {
                            const cur_cb_b = layout_tree.boxes.items[@as(usize, c_lbox_fc)].content_box.y
                                + layout_tree.boxes.items[@as(usize, c_lbox_fc)].content_box.height;
                            if (cleared_b > cur_cb_b) {
                                const grow = cleared_b - cur_cb_b;
                                let clb_mut = *layout_tree.boxes.items[@as(usize, c_lbox_fc)];
                                clb_mut.content_box.height += grow;
                                clb_mut.padding_box.height += grow;
                                clb_mut.border_box.height += grow;
                                float_clear_shift_y += grow;
                            }
                        }
                    }
                }
            }
            child_id = ctx.box_tree.nodes.items[@as(usize, child_id)].next_sibling;
        }
        if (float_clear_shift_y > 0.0
            && node.style.taffy_style.size.height.isAuto()
            && lbox_id != NULL_BOX
            && @as(usize, lbox_id) < layout_tree.boxes.items.len)
        {
            let p_lb_mut = *layout_tree.boxes.items[@as(usize, lbox_id)];
            p_lb_mut.content_box.height += float_clear_shift_y;
            p_lb_mut.padding_box.height += float_clear_shift_y;
            p_lb_mut.border_box.height += float_clear_shift_y;
        }
        if (node.establishes_ifc && lbox_id != NULL_BOX) {
            td_alignInlineAfterWrappedText(ctx, layout_tree, node, lbox_id);
        }
        if (node.style.display == .Inline && node.kind != .Replaced && lbox_id != NULL_BOX) {
            td_alignInlinePostBrRows(ctx, layout_tree, node, lbox_id);
            td_adjustInlineWrapperAroundInlineBlock(ctx, layout_tree, node, lbox_id);
            if (establishes_abs_cb) {
                td_resolveFragmentedInlineAbspos(ctx, layout_tree, node, lbox_id);
            }
        }
        if (node.style.display.isGridContainer() && lbox_id != NULL_BOX) {
            td_applyGridSafeContentAlignment(ctx, layout_tree, node, tid, lbox_id);
            // Mirror in-flow grid items along the physical Y axis (inline axis) for
            // vertical writing-mode grids with `direction: rtl`, since Taffy reserves
            // `direction: .Rtl` for `vertical-rl` X-axis reversal.
            if (node.dom_node != NULL_NODE && @as(usize, node.dom_node) < ctx.grid_placements.len && @as(usize, lbox_id) < layout_tree.boxes.items.len) {
                const p_gp = ctx.grid_placements[@as(usize, node.dom_node)];
                let taffy_mirrored_y = false;
                if (tid != NULL_TAFFY_NODE) {
                    if (p_st := ctx.taffy_tree.style(tid) catch null) {
                        taffy_mirrored_y = p_st.grid_subgrid_logical_axes || (p_st.writing_mode == .VerticalLr && p_st.direction == .Rtl);
                    }
                }
                if (p_gp.is_vertical_wm && p_gp.is_rtl && !taffy_mirrored_y) {
                    const p_lbox = layout_tree.boxes.items[@as(usize, lbox_id)];
                    const cb_y = p_lbox.content_box.y;
                    const cb_h = p_lbox.content_box.height;
                    if (cb_h > 0.0) {
                        let c_lbox_id = p_lbox.first_child;
                        let guard_m: u32 = 0;
                        while (c_lbox_id != NULL_BOX && @as(usize, c_lbox_id) < layout_tree.boxes.items.len && guard_m < 4096) : (guard_m += 1) {
                            const clb = layout_tree.boxes.items[@as(usize, c_lbox_id)];
                            let is_oof_or_float = clb.is_out_of_flow;
                            if (ccv := td_getComputedValues(ctx.styles, clb.dom_node)) {
                                if (ccv.position.position == .Absolute || ccv.position.position == .Fixed || ccv.box.float_mode != .None) {
                                    is_oof_or_float = true;
                                }
                            }
                            if (!is_oof_or_float) {
                                const child_y = clb.border_box.y;
                                const child_h = clb.border_box.height;
                                const mt = clb.margin.top;
                                const mb = clb.margin.bottom;
                                const orig_m_bottom = child_y + child_h + mb;
                                const new_m_top = 2.0 * cb_y + cb_h - orig_m_bottom;
                                const mirrored_y = new_m_top + mt;
                                const dy = mirrored_y - child_y;
                                if (dy != 0.0) {
                                    td_shiftLayoutSubtree(layout_tree, c_lbox_id, 0.0, dy, 0);
                                }
                            }
                            c_lbox_id = clb.next_sibling;
                        }
                    }
                }
            }
        }
        if (!node.is_anonymous
            && td_eqlIgnoreCaseAscii(node.tag_name, "button")
            && !node.style.display.isFlexContainer()
            && !node.style.display.isGridContainer()
            && node.style.display != .Table
            && node.style.display != .InlineTable
            && lbox_id != NULL_BOX
            && @as(usize, lbox_id) < layout_tree.boxes.items.len)
        {
            const btn_lb = layout_tree.boxes.items[@as(usize, lbox_id)];
            let has_inflow = false;
            let min_top: f32 = 0.0;
            let max_bot: f32 = 0.0;
            let cid_b = btn_lb.first_child;
            let guard_b: u32 = 0;
            while (cid_b != NULL_BOX && @as(usize, cid_b) < layout_tree.boxes.items.len && guard_b < 4096) : (guard_b += 1) {
                const cbox = &layout_tree.boxes.items[@as(usize, cid_b)];
                if (!cbox.is_out_of_flow) {
                    const ct = cbox.border_box.y;
                    const cb_b = cbox.border_box.y + cbox.border_box.height;
                    if (!has_inflow) {
                        min_top = ct;
                        max_bot = cb_b;
                        has_inflow = true;
                    } else {
                        if (ct < min_top) min_top = ct;
                        if (cb_b > max_bot) max_bot = cb_b;
                    }
                }
                cid_b = cbox.next_sibling;
            }
            if (has_inflow && max_bot > min_top) {
                const content_h = max_bot - min_top;
                const avail_h = btn_lb.content_box.height;
                if (content_h < avail_h) {
                    const dy = (avail_h - content_h) * 0.5 - (min_top - btn_lb.content_box.y);
                    if (@abs(dy) > 0.01) {
                        let cid_s = btn_lb.first_child;
                        let guard_s: u32 = 0;
                        while (cid_s != NULL_BOX && @as(usize, cid_s) < layout_tree.boxes.items.len && guard_s < 4096) : (guard_s += 1) {
                            const cbox_s = &layout_tree.boxes.items[@as(usize, cid_s)];
                            const next_s = cbox_s.next_sibling;
                            if (!cbox_s.is_out_of_flow) {
                                td_shiftLayoutSubtree(layout_tree, cid_s, 0.0, dy, 0);
                            }
                            cid_s = next_s;
                        }
                    }
                }
            }
        }
    }
    if (!is_root
        && node.style.taffy_style.size.height.isAuto()
        && node.style.clipsDescendantPaint(containment_eligible))
    {
        if (max_fl_b := td_maxFloatedDescBottom(ctx, layout_tree, box_id, 0)) {
            const cur_bottom = layout_tree.boxes.items[@as(usize, lbox_id)].content_box.y
                + layout_tree.boxes.items[@as(usize, lbox_id)].content_box.height;
            if (max_fl_b > cur_bottom) {
                const grow = max_fl_b - cur_bottom;
                let lb = *layout_tree.boxes.items[@as(usize, lbox_id)];
                lb.content_box.height += grow;
                lb.padding_box.height += grow;
                lb.border_box.height += grow;
            }
        }
    }
}

// ============================================================================
// Step 4b: Grid Used Track Probing (after projection)
// ============================================================================

/// Aligns inline siblings immediately following a soft-wrapped multi-line text node
/// onto the tail of the text node's last line when they fit within the IFC content box.
fn td_alignInlineAfterWrappedText(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    pnode: *const BoxNode,
    parent_lbox_id: u32,
) {
    if (!layout_tree.isValidBox(parent_lbox_id)) return;
    if (pnode.style.parley_style.direction == .Rtl) return;
    const p_bb = layout_tree.boxes.items[@as(usize, parent_lbox_id)].border_box;
    const p_cb = layout_tree.boxes.items[@as(usize, parent_lbox_id)].content_box;
    if (p_cb.width <= 0.0) return;

    let cid = pnode.first_child;
    while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len) {
        const cnode = &ctx.box_tree.nodes.items[@as(usize, cid)];
        const next_id = cnode.next_sibling;
        if (cnode.kind == .Text && !cnode.style.out_of_flow && next_id != NULL_BOX_ID && @as(usize, next_id) < ctx.box_tree.nodes.items.len) {
            const first_sib = &ctx.box_tree.nodes.items[@as(usize, next_id)];
            if (!first_sib.style.out_of_flow && first_sib.style.display.isInlineLevel()) {
                const c_tid = ctx.box_to_taffy.items[@as(usize, cid)];
                if (c_tid != NULL_TAFFY_NODE) {
                    if (mc_opt := ctx.taffy_tree.nodeContext(c_tid)) {
                        const entry_idx: usize = @as(usize, mc_opt.tag);
                        if (mc_opt.flags == 0 && entry_idx < ctx.text_entries.items.len) {
                            const entry = ctx.text_entries.items[entry_idx];
                            const owner_dom = if (cnode.dom_node != NULL_NODE) cnode.dom_node else cnode.owner_dom_node;
                            const measured = td_measureLeafText(ctx, owner_dom, cnode, entry.text, p_cb.width);
                            if (measured.line_count > 1 && measured.last_line_width > 0.0) {
                                if (t_layout := ctx.taffy_tree.layout(c_tid) catch null) {
                                    const line_h = measured.height / @as(f32, @floatFromInt(measured.line_count));
                                    const last_line_y = p_bb.y + t_layout.location.y + @as(f32, @floatFromInt(measured.line_count - 1)) * line_h;
                                    let cur_x = p_cb.x + measured.last_line_width;
                                    let sib_id = next_id;
                                    while (sib_id != NULL_BOX_ID && @as(usize, sib_id) < ctx.box_tree.nodes.items.len) {
                                        const sib = &ctx.box_tree.nodes.items[@as(usize, sib_id)];
                                        if (sib.style.out_of_flow || !sib.style.display.isInlineLevel()) break;
                                        if (sib.dom_node == NULL_NODE) break;
                                        const sib_lbox_id = layout_tree.boxForDomNode(sib.dom_node);
                                        if (!layout_tree.isValidBox(sib_lbox_id)) break;
                                        const sib_bb = layout_tree.boxes.items[@as(usize, sib_lbox_id)].border_box;
                                        if (cur_x + sib_bb.width <= p_cb.x + p_cb.width + 0.5) {
                                            td_shiftSubtreeXY(layout_tree, sib_lbox_id, cur_x - sib_bb.x, last_line_y - sib_bb.y, 0);
                                            cur_x += sib_bb.width;
                                        } else {
                                            break;
                                        }
                                        sib_id = sib.next_sibling;
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        cid = next_id;
    }
}

/// CSS 2.1 §10.6.1 / §10.8.1: When a non-replaced `display: inline` element wraps only
/// `display: inline-block` children (e.g. `<span><div class="content">4</div></span>`),
/// its own inline box height is determined by its font metrics rather than the inline-block's
/// padding/border/height, and its top edge aligns with the baseline-aligned inline content area
/// without shifting the child boxes.
fn td_adjustInlineWrapperAroundInlineBlock(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    pnode: *const BoxNode,
    inline_lbox_id: u32,
) {
    if (pnode.style.display != .Inline || pnode.kind == .Replaced || pnode.kind == .Text || pnode.is_anonymous || pnode.style.out_of_flow) return;
    if (!layout_tree.isValidBox(inline_lbox_id)) return;
    if (pnode.first_child == NULL_BOX_ID) return;

    let inflow_cnt: usize = 0;
    let first_child_lbox_id: u32 = NULL_BOX;
    let cid = pnode.first_child;
    let guard: u32 = 0;
    while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len && guard < 256) : (guard += 1) {
        const cn = &ctx.box_tree.nodes.items[@as(usize, cid)];
        if (!cn.style.out_of_flow && cn.style.display != .None) {
            if (cn.style.display != .InlineBlock || cn.kind == .Replaced) return;
            if (inflow_cnt == 0 && cn.dom_node != NULL_NODE) {
                first_child_lbox_id = layout_tree.boxForDomNode(cn.dom_node);
            }
            inflow_cnt += 1;
        }
        cid = cn.next_sibling;
    }
    if (inflow_cnt == 0 || !layout_tree.isValidBox(first_child_lbox_id)) return;

    const c_lbox = layout_tree.boxes.items[@as(usize, first_child_lbox_id)];
    const c_pad_border_top = c_lbox.padding.top + c_lbox.border.top;
    if (c_pad_border_top <= 0.01) return;

    const fs: f32 = if (pnode.style.parley_style.font_size > 0.0) pnode.style.parley_style.font_size else 16.0;
    const is_mono = pnode.style.parley_style.is_monospace;
    const nat_ascent: f32 = if (is_mono) @round(fs * 0.80) else @round(fs * (17.0 / 16.0));
    const nat_descent: f32 = if (is_mono) @round(fs * 0.20) else @round(fs * (5.0 / 16.0));
    const content_h: f32 = nat_ascent + nat_descent;

    let lb = *layout_tree.boxes.items[@as(usize, inline_lbox_id)];
    const own_pb_top = lb.padding.top + lb.border.top;
    const own_pb_bot = lb.padding.bottom + lb.border.bottom;
    const new_h = content_h + own_pb_top + own_pb_bot;

    let content_top = c_lbox.content_box.y;
    if (c_lbox.baseline_offset >= c_pad_border_top
        && c_lbox.baseline_offset <= c_pad_border_top + c_lbox.content_box.height + 2.0)
    {
        content_top = (c_lbox.border_box.y + c_lbox.baseline_offset) - nat_ascent;
    }
    const new_y = content_top - own_pb_top;
    if (new_y > lb.border_box.y + 0.01 && new_h < lb.border_box.height - 0.01) {
        lb.border_box.y = new_y;
        lb.border_box.height = new_h;
        lb.syncBoxesFromBorderBox();
    }
}

/// Aligns in-flow lines following a `<br>` inside a `display: inline` wrapper to the
/// enclosing block container's start edge (per CSS 2.1 §9.4.2), rather than indenting
/// them to the inline wrapper's first-line X offset.
fn td_alignInlinePostBrRows(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    pnode: *const BoxNode,
    inline_lbox_id: u32,
) {
    if (!layout_tree.isValidBox(inline_lbox_id)) return;
    // Fast check: only run when the inline element has a direct `<br>` child.
    let has_br = false;
    let scan_id = pnode.first_child;
    let sguard: u32 = 0;
    while (scan_id != NULL_BOX_ID && @as(usize, scan_id) < ctx.box_tree.nodes.items.len && sguard < 4096) : (sguard += 1) {
        const sn = &ctx.box_tree.nodes.items[@as(usize, scan_id)];
        if (sn.dom_node != NULL_NODE && @as(usize, sn.dom_node) < ctx.doc.nodes.items.len) {
            if (ctx.doc.nodes.items[@as(usize, sn.dom_node)].hasTag("br")) {
                has_br = true;
                break;
            }
        }
        scan_id = sn.next_sibling;
    }
    if (!has_br) return;

    // Find enclosing non-inline block container.
    let block_id: u32 = layout_tree.boxes.items[@as(usize, inline_lbox_id)].parent;
    let bguard: u32 = 0;
    while (layout_tree.isValidBox(block_id) && bguard < 64) : (bguard += 1) {
        const bnode = &layout_tree.boxes.items[@as(usize, block_id)];
        if (bnode.kind != .Inline) break;
        block_id = bnode.parent;
    }
    if (!layout_tree.isValidBox(block_id)) return;
    const b_cb = layout_tree.boxes.items[@as(usize, block_id)].content_box;
    const b_dom = layout_tree.boxes.items[@as(usize, block_id)].dom_node;
    let block_is_rtl = false;
    let block_is_vert = false;
    let block_ta: stylo.TextAlignKind = .Start;
    if (b_dom != NULL_DOM_NODE) {
        if (bcv := td_getComputedValues(ctx.styles, b_dom)) {
            block_is_rtl = (bcv.inherited_box.direction == .Rtl);
            block_is_vert = (bcv.inherited_box.writing_mode == .VerticalLr || bcv.inherited_box.writing_mode == .VerticalRl);
            block_ta = bcv.inherited_text.text_align;
        }
    }
    let anc_rel_dy: f32 = 0.0;
    if (block_is_vert) {
        let aid: u32 = inline_lbox_id;
        let aguard: u32 = 0;
        while (layout_tree.isValidBox(aid) && aid != block_id && aguard < 64) : (aguard += 1) {
            const anode = &layout_tree.boxes.items[@as(usize, aid)];
            if (anode.dom_node != NULL_DOM_NODE) {
                if (acv := td_getComputedValues(ctx.styles, anode.dom_node)) {
                    if (acv.position.position == .Relative) {
                        const rel = td_computeRelativeOffsets(acv, b_cb.width, b_cb.height);
                        anc_rel_dy += rel.dy;
                    }
                }
            }
            aid = anode.parent;
        }
    }

    // Walk projected children of `inline_lbox_id`, shifting each post-<br> line segment.
    let seen_br = false;
    let seg_boxes: [128]u32 = [0; 128];
    let seg_len: usize = 0;
    let cid = layout_tree.boxes.items[@as(usize, inline_lbox_id)].first_child;
    let cguard: u32 = 0;
    while (layout_tree.isValidBox(cid) && cguard < 4096) : (cguard += 1) {
        const cbox = layout_tree.boxes.items[@as(usize, cid)];
        const next_c = cbox.next_sibling;
        let is_br_box = false;
        if (cbox.dom_node != NULL_DOM_NODE && @as(usize, cbox.dom_node) < ctx.doc.nodes.items.len) {
            is_br_box = ctx.doc.nodes.items[@as(usize, cbox.dom_node)].hasTag("br");
        }
        if (is_br_box) {
            if (seen_br && seg_len > 0) {
                td_flushInlinePostBrSeg(layout_tree, seg_boxes[0..seg_len], b_cb, block_is_rtl, block_is_vert, anc_rel_dy, block_ta);
                seg_len = 0;
            }
            seen_br = true;
        } else if (seen_br && !cbox.is_out_of_flow && !cbox.is_fixed) {
            if (seg_len < seg_boxes.len) {
                seg_boxes[seg_len] = cid;
                seg_len += 1;
            }
        }
        if (next_c == cid) break;
        cid = next_c;
    }
    if (seen_br && seg_len > 0) {
        td_flushInlinePostBrSeg(layout_tree, seg_boxes[0..seg_len], b_cb, block_is_rtl, block_is_vert, anc_rel_dy, block_ta);
    }
}

/// Recomputes `position: absolute` direct children of a fragmented `display: inline`
/// containing block (with `<br>` line breaks) after `td_alignInlinePostBrRows` shifts
/// post-`<br>` fragments to the enclosing block's start edge (CSS Position 3 §2.1).
fn td_resolveFragmentedInlineAbspos(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    pnode: *const BoxNode,
    inline_lbox_id: u32,
) {
    if (!layout_tree.isValidBox(inline_lbox_id)) return;
    let has_br = false;
    let scan_id = pnode.first_child;
    let sguard: u32 = 0;
    while (scan_id != NULL_BOX_ID && @as(usize, scan_id) < ctx.box_tree.nodes.items.len && sguard < 4096) : (sguard += 1) {
        const sn = &ctx.box_tree.nodes.items[@as(usize, scan_id)];
        if (sn.dom_node != NULL_NODE && @as(usize, sn.dom_node) < ctx.doc.nodes.items.len) {
            if (ctx.doc.nodes.items[@as(usize, sn.dom_node)].hasTag("br")) {
                has_br = true;
                break;
            }
        }
        scan_id = sn.next_sibling;
    }
    if (!has_br) return;

    let found_inflow = false;
    let has_abs_child = false;
    let first_rect = LayoutRect{ x: 0.0, y: 0.0, width: 0.0, height: 0.0 };
    let last_rect = LayoutRect{ x: 0.0, y: 0.0, width: 0.0, height: 0.0 };
    // For IB-split inline continuations, seed `first_rect` from the leading inline fragment.
    if (pnode.anonymous_reason == .InlineSplitContinuation && pnode.owner_dom_node != NULL_NODE) {
        const lead_lbox_id = layout_tree.boxForDomNode(pnode.owner_dom_node);
        if (lead_lbox_id != NULL_BOX && @as(usize, lead_lbox_id) < layout_tree.boxes.items.len) {
            first_rect = layout_tree.boxes.items[@as(usize, lead_lbox_id)].padding_box;
            last_rect = first_rect;
            found_inflow = true;
        }
    }
    let cid = layout_tree.boxes.items[@as(usize, inline_lbox_id)].first_child;
    let cguard: u32 = 0;
    while (layout_tree.isValidBox(cid) && cguard < 4096) : (cguard += 1) {
        const cbox = layout_tree.boxes.items[@as(usize, cid)];
        const next_c = cbox.next_sibling;
        if (cbox.is_out_of_flow && !cbox.is_fixed) {
            has_abs_child = true;
        } else if (!cbox.is_out_of_flow && !cbox.is_fixed) {
            let is_br_box = false;
            if (cbox.dom_node != NULL_DOM_NODE && @as(usize, cbox.dom_node) < ctx.doc.nodes.items.len) {
                is_br_box = ctx.doc.nodes.items[@as(usize, cbox.dom_node)].hasTag("br");
            }
            if (!is_br_box && (cbox.border_box.width > 0.0 || cbox.border_box.height > 0.0)) {
                if (!found_inflow) {
                    first_rect = cbox.border_box;
                    last_rect = cbox.border_box;
                    found_inflow = true;
                } else {
                    last_rect = cbox.border_box;
                }
            }
        }
        if (next_c == cid) break;
        cid = next_c;
    }
    if (!has_abs_child || !found_inflow) return;

    // Determine writing mode & direction from enclosing non-inline block container.
    let block_id: u32 = layout_tree.boxes.items[@as(usize, inline_lbox_id)].parent;
    let bguard: u32 = 0;
    while (layout_tree.isValidBox(block_id) && bguard < 64) : (bguard += 1) {
        const bnode = &layout_tree.boxes.items[@as(usize, block_id)];
        if (bnode.kind != .Inline) break;
        block_id = bnode.parent;
    }
    let block_is_rtl = false;
    let block_is_vert = false;
    if (layout_tree.isValidBox(block_id)) {
        const b_dom = layout_tree.boxes.items[@as(usize, block_id)].dom_node;
        if (b_dom != NULL_DOM_NODE) {
            if (bcv := td_getComputedValues(ctx.styles, b_dom)) {
                block_is_rtl = (bcv.inherited_box.direction == .Rtl);
                block_is_vert = (bcv.inherited_box.writing_mode == .VerticalLr || bcv.inherited_box.writing_mode == .VerticalRl);
            }
        }
    }

    const inl_pad = layout_tree.boxes.items[@as(usize, inline_lbox_id)].padding;
    const cb_rect = td_computeInlineCbRect(
        first_rect,
        last_rect,
        inl_pad.left,
        inl_pad.right,
        inl_pad.top,
        inl_pad.bottom,
        block_is_rtl,
        block_is_vert,
    );
    const cb_x: f32 = cb_rect.x;
    const cb_y: f32 = cb_rect.y;
    const cb_w: f32 = cb_rect.width;
    const cb_h: f32 = cb_rect.height;

    cid = layout_tree.boxes.items[@as(usize, inline_lbox_id)].first_child;
    cguard = 0;
    while (layout_tree.isValidBox(cid) && cguard < 4096) : (cguard += 1) {
        const cbox = layout_tree.boxes.items[@as(usize, cid)];
        const next_c = cbox.next_sibling;
        if (cbox.is_out_of_flow && !cbox.is_fixed && cbox.dom_node != NULL_DOM_NODE) {
            if (cv := td_getComputedValues(ctx.styles, cbox.dom_node)) {
                const top_px = td_resolveDimValue(cv.position.top, cb_h);
                const right_px = td_resolveDimValue(cv.position.right, cb_w);
                const bottom_px = td_resolveDimValue(cv.position.bottom, cb_h);
                const left_px = td_resolveDimValue(cv.position.left, cb_w);
                const has_x_inset = (left_px != null || right_px != null);
                const has_y_inset = (top_px != null || bottom_px != null);
                if (has_x_inset || has_y_inset) {
                    const old_bb = cbox.border_box;
                    let new_w = old_bb.width;
                    let new_h = old_bb.height;
                    if (cv.box.width.kind == .Auto) {
                        if (l := left_px) {
                            if (r := right_px) {
                                new_w = @max(0.0, cb_w - l - r - cbox.margin.left - cbox.margin.right);
                            }
                        }
                    } else if (cv.box.width.kind == .Percent) {
                        if (pw := td_resolveDimValue(cv.box.width, cb_w)) {
                            const pb_w = if (cv.box.box_sizing == .ContentBox)
                                (cbox.padding.left + cbox.padding.right + cbox.border.left + cbox.border.right)
                            else
                                0.0;
                            new_w = pw + pb_w;
                        }
                    }
                    if (cv.box.height.kind == .Auto) {
                        if (t := top_px) {
                            if (b := bottom_px) {
                                new_h = @max(0.0, cb_h - t - b - cbox.margin.top - cbox.margin.bottom);
                            }
                        }
                    } else if (cv.box.height.kind == .Percent) {
                        if (ph := td_resolveDimValue(cv.box.height, cb_h)) {
                            const pb_h = if (cv.box.box_sizing == .ContentBox)
                                (cbox.padding.top + cbox.padding.bottom + cbox.border.top + cbox.border.bottom)
                            else
                                0.0;
                            new_h = ph + pb_h;
                        }
                    }
                    const new_x = if (has_x_inset)
                        td_resolveOofAxisPos(
                            cb_x,
                            cb_w,
                            old_bb.x,
                            left_px,
                            right_px,
                            cv.mpb.margin_left.kind == .Auto,
                            cv.mpb.margin_right.kind == .Auto,
                            cbox.margin.left,
                            cbox.margin.right,
                            new_w,
                        )
                    else
                        old_bb.x;
                    const new_y = if (has_y_inset)
                        td_resolveOofAxisPos(
                            cb_y,
                            cb_h,
                            old_bb.y,
                            top_px,
                            bottom_px,
                            cv.mpb.margin_top.kind == .Auto,
                            cv.mpb.margin_bottom.kind == .Auto,
                            cbox.margin.top,
                            cbox.margin.bottom,
                            new_h,
                        )
                    else
                        old_bb.y;
                    const dw = new_w - old_bb.width;
                    const dh = new_h - old_bb.height;
                    const dx = new_x - old_bb.x;
                    const dy = new_y - old_bb.y;
                    if (@abs(dw) > 0.01 || @abs(dh) > 0.01) {
                        let mb = *layout_tree.boxes.items[@as(usize, cid)];
                        mb.border_box.width = @max(0.0, mb.border_box.width + dw);
                        mb.border_box.height = @max(0.0, mb.border_box.height + dh);
                        mb.padding_box.width = @max(0.0, mb.padding_box.width + dw);
                        mb.padding_box.height = @max(0.0, mb.padding_box.height + dh);
                        mb.content_box.width = @max(0.0, mb.content_box.width + dw);
                        mb.content_box.height = @max(0.0, mb.content_box.height + dh);
                    }
                    if (@abs(dx) > 0.01 || @abs(dy) > 0.01) {
                        td_shiftSubtreeXY(layout_tree, cid, dx, dy, 0);
                    }
                }
            }
        }
        if (next_c == cid) break;
        cid = next_c;
    }
}

fn td_flushInlinePostBrSeg(
    layout_tree: *MoliLayoutTree,
    seg_boxes: []const u32,
    b_cb: LayoutRect,
    block_is_rtl: bool,
    block_is_vert: bool,
    anc_rel_dy: f32,
    block_ta: stylo.TextAlignKind,
) {
    if (seg_boxes.len == 0) return;
    if (block_is_vert) {
        let min_y: f32 = layout_tree.boxes.items[@as(usize, seg_boxes[0])].border_box.y;
        let max_y: f32 = layout_tree.boxes.items[@as(usize, seg_boxes[0])].border_box.bottom();
        let i: usize = 1;
        while (i < seg_boxes.len) : (i += 1) {
            const bb = layout_tree.boxes.items[@as(usize, seg_boxes[i])].border_box;
            if (bb.y < min_y) min_y = bb.y;
            const b = bb.bottom();
            if (b > max_y) max_y = b;
        }
        const seg_h = @max(0.0, max_y - min_y);
        const phys_bottom = (block_ta == .Right) || ((block_ta == .Start || block_ta == .Justify) && block_is_rtl) || (block_ta == .End && !block_is_rtl);
        const target_y: f32 = (if (block_ta == .Center)
            (b_cb.y + (b_cb.height - seg_h) * 0.5)
        else if (phys_bottom)
            (b_cb.y + b_cb.height - seg_h)
        else
            b_cb.y) + anc_rel_dy;
        const dy = target_y - min_y;
        if (@abs(dy) > 0.01) {
            let j: usize = 0;
            while (j < seg_boxes.len) : (j += 1) {
                td_shiftSubtreeXY(layout_tree, seg_boxes[j], 0.0, dy, 0);
            }
        }
        return;
    }
    let min_x: f32 = layout_tree.boxes.items[@as(usize, seg_boxes[0])].border_box.x;
    let max_x: f32 = layout_tree.boxes.items[@as(usize, seg_boxes[0])].border_box.right();
    let i: usize = 1;
    while (i < seg_boxes.len) : (i += 1) {
        const bb = layout_tree.boxes.items[@as(usize, seg_boxes[i])].border_box;
        if (bb.x < min_x) min_x = bb.x;
        const r = bb.right();
        if (r > max_x) max_x = r;
    }
    const seg_w = @max(0.0, max_x - min_x);
    const phys_right = (block_ta == .Right) || ((block_ta == .Start || block_ta == .Justify) && block_is_rtl) || (block_ta == .End && !block_is_rtl);
    const target_x: f32 = if (block_ta == .Center)
        (b_cb.x + (b_cb.width - seg_w) * 0.5)
    else if (phys_right)
        (b_cb.x + b_cb.width - seg_w)
    else
        b_cb.x;
    const dx = target_x - min_x;
    if (@abs(dx) > 0.01) {
        let j: usize = 0;
        while (j < seg_boxes.len) : (j += 1) {
            td_shiftSubtreeX(layout_tree, seg_boxes[j], dx, 0);
        }
    }
}
