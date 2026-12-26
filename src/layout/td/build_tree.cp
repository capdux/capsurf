// src/layout/td/build_tree.cp
// BoxTree -> TaffyTree recursive child assembly (`td_buildTaffySubtree`) and IFC build helpers.

import { ManagedVec } from "cap:col";
import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { NodeId, NULL_NODE } from "../../dom/dom.cp";
import { NULL_BOX_ID } from "../box_builder.cp";
import {
    NULL_TAFFY_NODE,
    MAX_DRIVER_DEPTH,
    MoliIntrinsicKind,
    MoliAlignKind,
    MoliGridItemPlacement,
    ClearedPctHeight,
    GridBaselineItemRecord,
    TaffyDriverCtx,
    td_eqlIgnoreCaseAscii,
    td_getComputedValues,
    td_isWhitespaceOnly,
    td_measureLeafText,
    td_nodeIsCollapsibleWs,
    td_isInlineCollapsedEmpty,
    td_isClosingPunctNoBreakBefore,
    td_firstUtf8Len,
    td_decodeFirstUtf8Codepoint,
    td_isAtIfcStart,
    td_isAtIfcEnd,
    td_prevInIfcEndsWithWhitespace,
    td_tryBuildFlatHorizIfcMeasure,
    td_applyTextLeafMeasurement,
    td_getNodeWritingMode,
    td_measureTaffyNodeWithBaselines,
    td_applyListMarkerMeasurement,
    td_setStylePreservingTracks,
    td_setStyleWithNewTracks,
} from "./ctx_measure.cp";
import {
    td_resolveDefiniteSingleTrack,
    td_resolveDefiniteGridRowAreaHeight,
    td_resolveDefiniteGridColAreaWidth,
    td_resolveDefiniteFrGridColAreaWidth,
    td_gridAxisHasFixedZeroMax,
    TdFlexTrackSummary,
    td_collectAnyFlexTracksInfo,
    td_resolveIndefiniteFlexAxis,
    td_gridItemSpansMultiWithFlex,
    td_tracksHavePercent,
    td_makeAutoPercentTracks,
    td_hasAutoRepeatTrack,
    td_fixGridAutoPlacementOrder,
} from "./grid.cp";
import { td_applyReplacedMeasurement } from "./measure_replaced.cp";
import {
    td_applyTableVisibilityCollapse,
    td_applyTableColWidths,
    td_applyCollapsedTableBorders,
    td_applyQuirksTableCellImgMinWidth,
    td_clampZeroWidthFixedTableCells,
} from "./table_prep.cp";
import {
    td_isContentIntrinsic,
    td_measureContentSize,
    td_applyIntrinsicSizing,
    td_createPseudoGridItemLeaf,
    td_createPseudoTextLeaf,
    td_applyIfcChildVerticalAlign,
    td_prepareNodeTaffyStyle,
} from "./build_style.cp";
import { td_effectiveBrClear } from "./project_oof.cp";

/// Recursively mirrors `BoxTree` into `ctx.taffy_tree` in post-order, applying leaf intrinsic
/// measurements, grid template track injection, and grid item placement.
pub fn td_buildTaffySubtree(
    ctx: *TaffyDriverCtx,
    box_id: u32,
    parent_avail_w: f32,
    parent_cb_w: f32,
    parent_avail_h: f32?,
    parent_grid_cols: u32,
    parent_grid_rows: u32,
    parent_exp_col_lines: u32,
    parent_exp_row_lines: u32,
    parent_col_names: []const taffy.NamedGridLine,
    parent_row_names: []const taffy.NamedGridLine,
    parent_is_flex: bool,
    parent_in_grid: bool,
    parent_is_subgrid_cols: bool,
    parent_is_subgrid_rows: bool,
    parent_flex_is_row: bool,
    parent_align_items: taffy.AlignItems?,
    parent_align_items_kind: MoliAlignKind,
    parent_is_rtl: bool,
    parent_justify_items: MoliAlignKind,
    is_stretched_item: bool,
    is_definite_col_flex_item: bool,
    parent_stretched_box_id: u32,
    parent_grid_flags: u8,
    parent_quirk_avail_h: f32?,
    parent_cb_w_indefinite: bool,
    depth: u32,
): taffy.NodeId! {
    const prep = td_prepareNodeTaffyStyle(
        ctx,
        box_id,
        parent_avail_w,
        parent_cb_w,
        parent_avail_h,
        parent_grid_cols,
        parent_grid_rows,
        parent_exp_col_lines,
        parent_exp_row_lines,
        parent_col_names,
        parent_row_names,
        parent_is_flex,
        parent_in_grid,
        parent_is_subgrid_cols,
        parent_is_subgrid_rows,
        parent_flex_is_row,
        parent_align_items,
        parent_align_items_kind,
        parent_is_rtl,
        parent_justify_items,
        is_stretched_item,
        is_definite_col_flex_item,
        parent_stretched_box_id,
        parent_grid_flags,
        parent_quirk_avail_h,
        parent_cb_w_indefinite,
        depth,
    )?;
    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    let style: taffy.Style = prep.style;
    const is_non_replaced_inline = prep.is_non_replaced_inline;
    let before_text = prep.before_text;
    const after_text = prep.after_text;
    const has_before_pseudo = prep.has_before_pseudo;
    const has_after_pseudo = prep.has_after_pseudo;
    let before_display = prep.before_display;
    let after_display = prep.after_display;
    const has_gp = prep.has_gp;
    let gp_val = prep.gp_val;
    const child_grid_cols = prep.child_grid_cols;
    const child_grid_rows = prep.child_grid_rows;
    const child_exp_col_lines = prep.child_exp_col_lines;
    const child_exp_row_lines = prep.child_exp_row_lines;
    const child_col_names = prep.child_col_names;
    const child_row_names = prep.child_row_names;
    const pct_gap_resolved_w = prep.pct_gap_resolved_w;
    const pct_gap_resolved_h = prep.pct_gap_resolved_h;
    const orig_css_align_items = prep.orig_css_align_items;
    const cur_grid_is_vert_subgrid = prep.cur_grid_is_vert_subgrid;
    const cur_grid_pre_transposed = prep.cur_grid_pre_transposed;
    const is_subgrid_cols = prep.is_subgrid_cols;
    const is_subgrid_rows = prep.is_subgrid_rows;
    const orig_width_was_auto = prep.orig_width_was_auto;
    let grid_pct_rec = prep.grid_pct_rec;
    const has_grid_pct_rec = prep.has_grid_pct_rec;
    const is_grid_baseline_item = prep.is_grid_baseline_item;
    const is_grid_last_baseline = prep.is_grid_last_baseline;
    const is_grid_justify_baseline_item = prep.is_grid_justify_baseline_item;
    const is_grid_justify_last_baseline = prep.is_grid_justify_last_baseline;
    const is_grid_content_baseline_item = prep.is_grid_content_baseline_item;
    const is_grid_content_last_baseline = prep.is_grid_content_last_baseline;
    const is_grid_content_row_axis = prep.is_grid_content_row_axis;
    const cleared_pct_val = prep.cleared_pct_val;
    const cleared_max_pct_val = prep.cleared_max_pct_val;
    const cur_avail_w = prep.cur_avail_w;
    const cur_cb_w_indefinite = prep.cur_cb_w_indefinite;
    const cur_cb_w = prep.cur_cb_w;
    let cur_avail_h = prep.cur_avail_h;
    const cur_is_flex = prep.cur_is_flex;
    const cur_flex_is_row = prep.cur_flex_is_row;
    const child_stretched_parent_box_id = prep.child_stretched_parent_box_id;
    let cur_quirk_avail_h = prep.cur_quirk_avail_h;
    let child_taffy_ids = ManagedVec<taffy.NodeId>.init(ctx.allocator);
    defer child_taffy_ids.deinit();
    let child_box_ids = ManagedVec<u32>.init(ctx.allocator);
    defer child_box_ids.deinit();
    let child_orders = ManagedVec<i32>.init(ctx.allocator);
    defer child_orders.deinit();
    let child_is_br = ManagedVec<bool>.init(ctx.allocator);
    defer child_is_br.deinit();
    let child_is_text = ManagedVec<bool>.init(ctx.allocator);
    defer child_is_text.deinit();
    let child_is_box_only = ManagedVec<bool>.init(ctx.allocator);
    defer child_is_box_only.deinit();
    let has_br_child: bool = false;
    let has_inline_el_child: bool = false;
    let has_non_ws_direct_text_child: bool = false;
    let has_block_el_child: bool = false;
    let inflow_child_count: usize = 0;
    const is_flex_or_grid = node.style.display.isGridContainer() || node.style.display.isFlexContainer();
    const is_multicol_container = has_gp
        && gp_val.multicol_count >= 2
        && (node.style.display == .Block || node.style.display == .FlowRoot || node.style.display == .InlineBlock);
    let mcol_col_inline: f32 = 0.0;
    let mcol_is_vert: bool = false;
    if (is_multicol_container) {
        ctx.multicol_boxes.push(box_id)?;
        mcol_is_vert = gp_val.is_vertical_wm;
        const mcol_n_f: f32 = @as(f32, @floatFromInt(gp_val.multicol_count));
        const mcol_gap: f32 = @max(0.0, gp_val.multicol_gap_px);
        let mcol_container_inline: f32 = ctx.viewport_w;
        if (mcol_is_vert) {
            mcol_container_inline = ctx.viewport_h;
            if (ah := cur_avail_h) {
                if (std.math.isFinite(ah)) {
                    mcol_container_inline = ah;
                }
            }
            let mcol_ah_opt: f32? = null;
            if (ah2 := cur_avail_h) {
                if (std.math.isFinite(ah2)) {
                    mcol_ah_opt = ah2;
                }
            }
            if (def_h := style.size.height.resolve(mcol_ah_opt)) {
                if (std.math.isFinite(def_h) && def_h >= 0.0) {
                    mcol_container_inline = def_h;
                }
            }
        } else {
            mcol_container_inline = if (std.math.isFinite(cur_cb_w)) cur_cb_w else if (std.math.isFinite(cur_avail_w)) cur_avail_w else ctx.viewport_w;
            const mcol_aw_opt: f32? = if (std.math.isFinite(cur_cb_w)) cur_cb_w else null;
            if (def_w := style.size.width.resolve(mcol_aw_opt)) {
                if (std.math.isFinite(def_w) && def_w >= 0.0) {
                    mcol_container_inline = def_w;
                }
            }
        }
        mcol_col_inline = @max(0.0, (mcol_container_inline - (mcol_n_f - 1.0) * mcol_gap) / mcol_n_f);
    }

    const before_is_block: bool = (before_display == .Block
        || before_display == .ListItem
        || before_display == .Flex
        || before_display == .Grid
        || before_display == .Table);
    const after_is_block: bool = (after_display == .Block
        || after_display == .ListItem
        || after_display == .Flex
        || after_display == .Grid
        || after_display == .Table);

    if (depth < MAX_DRIVER_DEPTH && node.kind != .Replaced) {
        if (has_before_pseudo && (before_text.len > 0 || is_flex_or_grid)) {
            const b_tid = if (node.style.display.isGridContainer() && before_text.len == 0 && gp_val.before_grid_area_raw.len > 0)
                td_createPseudoGridItemLeaf(ctx, gp_val.before_grid_area_raw)?
            else
                td_createPseudoTextLeaf(ctx, node, before_text, cur_avail_w)?;
            if (@as(usize, box_id) < ctx.box_before_tid.items.len) {
                ctx.box_before_tid.items[@as(usize, box_id)] = b_tid;
            }
            child_taffy_ids.push(b_tid)?;
            child_box_ids.push(NULL_BOX_ID)?;
            child_orders.push(0)?;
            child_is_br.push(false)?;
            child_is_text.push(!before_is_block)?;
            child_is_box_only.push(false)?;
            if (before_is_block) {
                has_block_el_child = true;
            }
            inflow_child_count += 1;
        }
        let child_id = node.first_child;
        while (child_id != NULL_BOX_ID) {
            const c_node = &ctx.box_tree.nodes.items[@as(usize, child_id)];
            let child_is_stretched = false;
            let child_is_def_col = false;
            let child_avail_w: f32 = cur_avail_w;
            let child_cb_w: f32 = cur_cb_w;
            let child_avail_h: f32? = cur_avail_h;
            let child_quirk_avail_h: f32? = if (c_node.style.position.isOutOfFlow() || is_flex_or_grid) null else cur_quirk_avail_h;
            let child_grid_flags: u8 = if (cur_grid_pre_transposed) 128 else 0;
            let multi_flex_fr_col_w: f32? = null;
            if (is_multicol_container && !c_node.style.position.isOutOfFlow()) {
                if (mcol_is_vert) {
                    child_avail_h = mcol_col_inline;
                } else {
                    child_avail_w = mcol_col_inline;
                    child_cb_w = mcol_col_inline;
                }
            }
            if (node.style.display.isGridContainer() && !c_node.style.position.isOutOfFlow()) {
                let c_gp_opt: MoliGridItemPlacement? = null;
                if (c_node.dom_node != NULL_NODE) {
                    const c_gp_idx: usize = @as(usize, c_node.dom_node);
                    if (c_gp_idx < ctx.grid_placements.len) {
                        c_gp_opt = ctx.grid_placements[c_gp_idx];
                    }
                }
                if (style.grid_template_columns.len > 0) {
                    if (col_w := td_resolveDefiniteGridColAreaWidth(&style, c_gp_opt, cur_avail_w)) {
                        child_avail_w = col_w;
                        child_cb_w = col_w;
                        child_grid_flags |= 1;
                    }
                    if (td_gridAxisHasFixedZeroMax(style.grid_template_columns, c_gp_opt, true)) {
                        child_grid_flags |= 4;
                    }
                    if (td_gridItemSpansMultiWithFlex(style.grid_template_columns, c_gp_opt, true)) {
                        child_grid_flags |= 16;
                        if ((child_grid_flags & 1) == 0) {
                            multi_flex_fr_col_w = td_resolveDefiniteFrGridColAreaWidth(&style, c_gp_opt, cur_avail_w);
                        }
                    }
                } else if (auto_col_w := td_resolveDefiniteSingleTrack(style.grid_auto_columns, if (std.math.isFinite(cur_avail_w)) cur_avail_w else null)) {
                    let col_span: usize = 1;
                    if (gp := c_gp_opt) {
                        if (gp.col_start > 0 && gp.col_end > gp.col_start) {
                            col_span = @intCast(gp.col_end - gp.col_start);
                        } else if (gp.col_span > 1) {
                            col_span = @intCast(gp.col_span);
                        }
                    }
                    const c_gap = style.gap.width.resolveOrZero(if (std.math.isFinite(cur_avail_w)) cur_avail_w else 0.0);
                    child_avail_w = auto_col_w * @as(f32, @floatFromInt(col_span)) + c_gap * @as(f32, @floatFromInt(col_span - 1));
                    child_cb_w = child_avail_w;
                    child_grid_flags |= 1;
                }
                if (style.grid_template_rows.len > 0) {
                    if (row_h := td_resolveDefiniteGridRowAreaHeight(&style, c_gp_opt, cur_avail_h)) {
                        child_avail_h = row_h;
                        child_grid_flags |= 2;
                    }
                    if (td_gridAxisHasFixedZeroMax(style.grid_template_rows, c_gp_opt, false)) {
                        child_grid_flags |= 8;
                    }
                    if (td_gridItemSpansMultiWithFlex(style.grid_template_rows, c_gp_opt, false)) {
                        child_grid_flags |= 32;
                    }
                } else if (auto_row_h := td_resolveDefiniteSingleTrack(style.grid_auto_rows, cur_avail_h)) {
                    let row_span: usize = 1;
                    if (gp := c_gp_opt) {
                        if (gp.row_start > 0 && gp.row_end > gp.row_start) {
                            row_span = @intCast(gp.row_end - gp.row_start);
                        } else if (gp.row_span > 1) {
                            row_span = @intCast(gp.row_span);
                        }
                    }
                    const r_gap = style.gap.height.resolveOrZero(cur_avail_h ?? 0.0);
                    child_avail_h = auto_row_h * @as(f32, @floatFromInt(row_span)) + r_gap * @as(f32, @floatFromInt(row_span - 1));
                    child_grid_flags |= 2;
                } else if (cur_avail_h != null
                    && (style.align_content == null || style.align_content == .Stretch)
                    && style.grid_auto_rows.kind == .Auto)
                {
                    let inflow_cnt: usize = 0;
                    let sc_id = node.first_child;
                    while (sc_id != NULL_BOX_ID && inflow_cnt < 2) {
                        const sc_n = &ctx.box_tree.nodes.items[@as(usize, sc_id)];
                        if (!sc_n.style.position.isOutOfFlow()) {
                            inflow_cnt += 1;
                        }
                        sc_id = sc_n.next_sibling;
                    }
                    if (inflow_cnt == 1) {
                        child_avail_h = cur_avail_h;
                        child_grid_flags |= 64;
                    }
                }
            }
            if (!c_node.style.position.isOutOfFlow()
                && c_node.kind != .Replaced
                && (c_node.style.taffy_style.size.height.isAuto()
                    || (child_avail_h == null && c_node.style.taffy_style.size.height.kind == .Percent))
                && !c_node.style.taffy_style.margin.top.isAuto()
                && !c_node.style.taffy_style.margin.bottom.isAuto())
            {
                const c_align = c_node.style.taffy_style.align_self;
                const eff_stretch = (c_align == .Stretch)
                    || (c_align == .Auto && (style.align_items == null || style.align_items == .Stretch));
                if (eff_stretch) {
                    if (cur_is_flex && cur_flex_is_row) {
                        if (style.flex_wrap == .NoWrap) {
                            if (cur_avail_h != null) {
                                child_is_stretched = true;
                            }
                        } else if (cur_avail_h == null) {
                            child_is_def_col = true;
                        }
                    } else if (node.style.display.isGridContainer()) {
                        if (cur_avail_h != null) {
                            child_is_stretched = true;
                        }
                    }
                }
                if (cur_is_flex && !cur_flex_is_row && cur_avail_h != null) {
                    const c_ts = c_node.style.taffy_style;
                    if (c_ts.flex_grow > 0.0 || c_ts.flex_shrink > 0.0 || !c_ts.flex_basis.isAuto()) {
                        child_is_def_col = true;
                    }
                }
            }
            const c_tid = td_buildTaffySubtree(
                ctx,
                child_id,
                child_avail_w,
                child_cb_w,
                child_avail_h,
                child_grid_cols,
                child_grid_rows,
                child_exp_col_lines,
                child_exp_row_lines,
                child_col_names,
                child_row_names,
                cur_is_flex,
                node.style.display.isGridContainer(),
                is_subgrid_cols,
                is_subgrid_rows,
                cur_flex_is_row,
                if (cur_grid_pre_transposed) orig_css_align_items else style.align_items,
                if (has_gp) gp_val.align_items_kind else .Normal,
                if (has_gp) gp_val.is_rtl else parent_is_rtl,
                if (has_gp) gp_val.justify_items_kind else .Normal,
                child_is_stretched,
                child_is_def_col,
                child_stretched_parent_box_id,
                child_grid_flags,
                child_quirk_avail_h,
                cur_cb_w_indefinite && !(is_multicol_container && !c_node.style.position.isOutOfFlow() && !mcol_is_vert),
                depth + 1,
            )?;
            if (fr_w := multi_flex_fr_col_w) {
                if (!c_node.style.position.isOutOfFlow() && c_node.kind != .Replaced) {
                    if (fg_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                        let fg_style = fg_style_val;
                        const p_ji = if (has_gp) gp_val.justify_items_kind else .Normal;
                        const eff_j_stretch_fg = (fg_style.justify_self == .Stretch)
                            || (fg_style.justify_self == .Auto && (p_ji == .Normal || p_ji == .Auto || p_ji == .Stretch));
                        if (eff_j_stretch_fg
                            && fg_style.size.width.isAuto()
                            && fg_style.min_size.width.kind == .Length
                            && fg_style.min_size.width.value == 0.0
                            && fg_style.overflow.x == .Visible
                            && !fg_style.margin.left.isAuto()
                            && !fg_style.margin.right.isAuto())
                        {
                            const c_ml = fg_style.margin.left.resolveOrZero(fr_w);
                            const c_mr = fg_style.margin.right.resolveOrZero(fr_w);
                            const c_pb_w: f32 = if (fg_style.box_sizing == .ContentBox)
                                (fg_style.padding.left.resolveOrZero(fr_w) + fg_style.padding.right.resolveOrZero(fr_w)
                                    + fg_style.border.left.resolveOrZero(fr_w) + fg_style.border.right.resolveOrZero(fr_w))
                            else
                                0.0;
                            fg_style.size.width = taffy.Dimension.length(@max(0.0, fr_w - c_ml - c_mr - c_pb_w));
                            td_setStylePreservingTracks(ctx, c_tid, fg_style)?;
                        }
                    }
                }
            }
            if (is_multicol_container && !c_node.style.position.isOutOfFlow() && c_node.style.taffy_style.float == .None && c_node.kind != .Text) {
                if (mc_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                    let mc_style = mc_style_val;
                    let mc_changed = false;
                    if (!mcol_is_vert && mc_style.size.width.isAuto()) {
                        const c_ml = mc_style.margin.left.resolveOrZero(mcol_col_inline);
                        const c_mr = mc_style.margin.right.resolveOrZero(mcol_col_inline);
                        const c_pb_w: f32 = if (mc_style.box_sizing == .ContentBox)
                            (mc_style.padding.left.resolveOrZero(mcol_col_inline) + mc_style.padding.right.resolveOrZero(mcol_col_inline)
                                + mc_style.border.left.resolveOrZero(mcol_col_inline) + mc_style.border.right.resolveOrZero(mcol_col_inline))
                        else
                            0.0;
                        mc_style.size.width = taffy.Dimension.length(@max(0.0, mcol_col_inline - c_ml - c_mr - c_pb_w));
                        mc_changed = true;
                    } else if (mcol_is_vert && mc_style.size.height.isAuto()) {
                        const c_mt = mc_style.margin.top.resolveOrZero(mcol_col_inline);
                        const c_mb = mc_style.margin.bottom.resolveOrZero(mcol_col_inline);
                        const c_pb_h: f32 = if (mc_style.box_sizing == .ContentBox)
                            (mc_style.padding.top.resolveOrZero(mcol_col_inline) + mc_style.padding.bottom.resolveOrZero(mcol_col_inline)
                                + mc_style.border.top.resolveOrZero(mcol_col_inline) + mc_style.border.bottom.resolveOrZero(mcol_col_inline))
                        else
                            0.0;
                        mc_style.size.height = taffy.Dimension.length(@max(0.0, mcol_col_inline - c_mt - c_mb - c_pb_h));
                        mc_changed = true;
                    }
                    if (mc_changed) {
                        td_setStylePreservingTracks(ctx, c_tid, mc_style)?;
                    }
                }
            }
            // Include `position: fixed` boxes in `child_taffy_ids` (mirrored as `.Absolute` in
            // Taffy style) so Taffy excludes them from normal flow while still computing their
            // static position for `top`/`left`/`right`/`bottom: auto` during projection.
            let c_is_collapsed_text = (c_node.kind == .Text
                && (c_node.text_slice.len == 0
                    || (td_isWhitespaceOnly(c_node.text_slice)
                        && td_nodeIsCollapsibleWs(ctx, c_node)
                        && (is_flex_or_grid || td_isAtIfcStart(ctx, child_id) || td_isAtIfcEnd(ctx, child_id) || td_prevInIfcEndsWithWhitespace(ctx, child_id)))));
            if (!c_is_collapsed_text && is_flex_or_grid && c_node.is_anonymous && c_node.dom_node == NULL_NODE && c_node.first_child != NULL_BOX_ID) {
                let all_coll_ws = true;
                let ac_id = c_node.first_child;
                while (ac_id != NULL_BOX_ID && @as(usize, ac_id) < ctx.box_tree.nodes.items.len) {
                    const ac_node = &ctx.box_tree.nodes.items[@as(usize, ac_id)];
                    if (!(ac_node.kind == .Text && (ac_node.text_slice.len == 0 || (td_isWhitespaceOnly(ac_node.text_slice) && td_nodeIsCollapsibleWs(ctx, ac_node))))) {
                        all_coll_ws = false;
                        break;
                    }
                    ac_id = ac_node.next_sibling;
                }
                if (all_coll_ws) {
                    c_is_collapsed_text = true;
                }
            }
            if (!c_is_collapsed_text) {
                const parent_ws = node.style.parley_style.white_space;
                const preserves_nl = parent_ws == .Pre || parent_ws == .PreWrap || parent_ws == .PreLine;
                const is_nl_break = preserves_nl
                    && c_node.kind == .Text
                    && (std.mem.eql(u8, c_node.text_slice, "\n")
                        || std.mem.eql(u8, c_node.text_slice, "\r\n")
                        || std.mem.eql(u8, c_node.text_slice, "\r"));
                const is_br = (c_node.kind == .Replaced && td_eqlIgnoreCaseAscii(c_node.tag_name, "br")) || is_nl_break;
                if (is_br) {
                    has_br_child = true;
                }
                if (!c_node.style.out_of_flow && c_node.kind != .Text && c_node.style.display.isInlineLevel()) {
                    has_inline_el_child = true;
                }
                if (!c_node.style.out_of_flow && c_node.kind == .Text && c_node.text_slice.len > 0 && !td_isWhitespaceOnly(c_node.text_slice)) {
                    has_non_ws_direct_text_child = true;
                }
                if (!c_node.style.out_of_flow && c_node.kind != .Text && c_node.kind != .GeneratedContent && c_node.kind != .ListMarker && !c_node.style.display.isInlineLevel()) {
                    has_block_el_child = true;
                }
                const is_oof = c_node.style.out_of_flow;
                if (!is_oof) {
                    inflow_child_count += 1;
                }
                const is_button_ctrl = td_eqlIgnoreCaseAscii(c_node.tag_name, "button") && c_node.style.display.isInlineLevel();
                const is_box_only = !is_oof && !is_br && !is_button_ctrl && (c_node.kind == .Replaced
                    || c_node.style.display == .InlineBlock
                    || c_node.style.display == .InlineFlex
                    || c_node.style.display == .InlineGrid
                    || c_node.style.display == .InlineTable);
                const is_text_like = !is_oof && !is_br && !is_box_only
                    && (c_node.kind == .Text || c_node.kind == .GeneratedContent || c_node.kind == .ListMarker || c_node.style.display == .Inline || is_button_ctrl);
                const c_ord: i32 = if (is_flex_or_grid && !c_node.style.position.isOutOfFlow()) c_node.style.order else 0;
                child_taffy_ids.push(c_tid)?;
                child_box_ids.push(child_id)?;
                child_orders.push(c_ord)?;
                child_is_br.push(is_br)?;
                child_is_text.push(is_text_like)?;
                child_is_box_only.push(is_box_only)?;
            }
            child_id = c_node.next_sibling;
        }
        if (has_after_pseudo && (after_text.len > 0 || is_flex_or_grid)) {
            const a_tid = td_createPseudoTextLeaf(ctx, node, after_text, cur_avail_w)?;
            child_taffy_ids.push(a_tid)?;
            child_box_ids.push(NULL_BOX_ID)?;
            child_orders.push(0)?;
            child_is_br.push(false)?;
            child_is_text.push(!after_is_block)?;
            child_is_box_only.push(false)?;
            if (after_is_block) {
                has_block_el_child = true;
            }
            inflow_child_count += 1;
        }
        if (is_flex_or_grid && child_taffy_ids.items.len > 1) {
            let si: usize = 1;
            while (si < child_taffy_ids.items.len) : (si += 1) {
                const key_tid = child_taffy_ids.items[si];
                const key_ord = child_orders.items[si];
                let sj: usize = si;
                while (sj > 0 && child_orders.items[sj - 1] > key_ord) : (sj -= 1) {
                    child_taffy_ids.items[sj] = child_taffy_ids.items[sj - 1];
                    child_orders.items[sj] = child_orders.items[sj - 1];
                }
                child_taffy_ids.items[sj] = key_tid;
                child_orders.items[sj] = key_ord;
            }
        }
        // CSS 2.1 §17.2.1: `direction: rtl` on `table` / `inline-table` orders table columns right-to-left.
        if ((node.kind == .TableRow || node.style.display == .TableRow) && child_taffy_ids.items.len > 1) {
            let tbl_rtl = false;
            let anc_bid = node.parent;
            let anc_guard: usize = 0;
            while (anc_bid != NULL_BOX_ID && @as(usize, anc_bid) < ctx.box_tree.nodes.items.len && anc_guard < 8) : (anc_guard += 1) {
                const anc = &ctx.box_tree.nodes.items[@as(usize, anc_bid)];
                if (anc.style.display == .Table || anc.style.display == .InlineTable) {
                    if (tcv := td_getComputedValues(ctx.styles, anc.dom_node)) {
                        tbl_rtl = (tcv.inherited_box.direction == .Rtl);
                    } else {
                        tbl_rtl = (anc.style.taffy_style.direction == .Rtl);
                    }
                    break;
                }
                anc_bid = anc.parent;
            }
            if (tbl_rtl) {
                let lo: usize = 0;
                let hi: usize = child_taffy_ids.items.len - 1;
                while (lo < hi) {
                    const tmp_tid = child_taffy_ids.items[lo];
                    child_taffy_ids.items[lo] = child_taffy_ids.items[hi];
                    child_taffy_ids.items[hi] = tmp_tid;
                    if (lo < child_box_ids.items.len && hi < child_box_ids.items.len) {
                        const tmp_bid = child_box_ids.items[lo];
                        child_box_ids.items[lo] = child_box_ids.items[hi];
                        child_box_ids.items[hi] = tmp_bid;
                    }
                    lo += 1;
                    hi -= 1;
                }
            }
        }
    }

    const eff_wm_dom = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
    const node_wm = td_getNodeWritingMode(ctx, eff_wm_dom);
    const is_vert_wm = (node_wm == .VerticalLr || node_wm == .VerticalRl);
    const is_vrl_wm = (node_wm == .VerticalRl);

    // Inline `::before` pseudo-element preceding a leading `MixedFlowInlineRun` anonymous block
    // (e.g. `<li>Text<ul>...</ul></li>` with `li::before { content: ... }`): pair them into
    // a horizontal inline row so `::before` does not generate an extra block line above the text.
    if (style.display == .Block
        && !is_flex_or_grid
        && !is_vert_wm
        && !node.establishes_ifc
        && has_before_pseudo
        && !before_is_block
        && before_text.len > 0
        && child_taffy_ids.items.len >= 2
        && child_box_ids.items[0] == NULL_BOX_ID
        && child_box_ids.items[1] != NULL_BOX_ID)
    {
        const c1_bid = child_box_ids.items[1];
        if (@as(usize, c1_bid) < ctx.box_tree.nodes.items.len) {
            const c1_node = &ctx.box_tree.nodes.items[@as(usize, c1_bid)];
            if (c1_node.kind == .AnonymousBlock
                && c1_node.establishes_ifc
                && c1_node.anonymous_reason == .MixedFlowInlineRun
                && !c1_node.style.out_of_flow)
            {
                let before_row_style = taffy.Style{};
                before_row_style.display = .Flex;
                before_row_style.flex_direction = .Row;
                before_row_style.flex_wrap = .NoWrap;
                before_row_style.align_items = .Baseline;
                let pair_tids: [2]u32 = [ child_taffy_ids.items[0], child_taffy_ids.items[1] ];
                const before_row_tid = ctx.taffy_tree.newWithChildren(before_row_style, pair_tids[0..2])?;
                if (@as(usize, c1_bid) < ctx.box_row_wrapper.items.len) {
                    ctx.box_row_wrapper.items[@as(usize, c1_bid)] = before_row_tid;
                }
                child_taffy_ids.items[0] = before_row_tid;
                child_box_ids.items[0] = NULL_BOX_ID;
                let sh: usize = 1;
                while (sh + 1 < child_taffy_ids.items.len) : (sh += 1) {
                    child_taffy_ids.items[sh] = child_taffy_ids.items[sh + 1];
                    child_box_ids.items[sh] = child_box_ids.items[sh + 1];
                    child_orders.items[sh] = child_orders.items[sh + 1];
                    child_is_br.items[sh] = child_is_br.items[sh + 1];
                    child_is_text.items[sh] = child_is_text.items[sh + 1];
                    child_is_box_only.items[sh] = child_is_box_only.items[sh + 1];
                }
                * = child_taffy_ids.pop();
                * = child_box_ids.pop();
                * = child_orders.pop();
                * = child_is_br.pop();
                * = child_is_text.pop();
                * = child_is_box_only.pop();
            }
        }
    }

    let is_ifc_wrap_block: bool = false;
    let is_ifc_wrap_vert_block: bool = false;
    let flat_horiz_ifc_mc: taffy.MeasureContext? = null;
    const before_inline_len: usize = if (before_is_block) 0 else before_text.len;
    const after_inline_len: usize = if (after_is_block) 0 else after_text.len;
    const non_pseudo_inflow_count: usize = inflow_child_count
        - (if (has_before_pseudo && (before_text.len > 0 || is_flex_or_grid)) @as(usize, 1) else @as(usize, 0))
        - (if (has_after_pseudo && (after_text.len > 0 || is_flex_or_grid)) @as(usize, 1) else @as(usize, 0));
    // CSS Lists 3 §3.1: An `inside` list-item marker is an in-flow inline box, so an `<li>`
    // whose only DOM children are out-of-flow/floated still generates one strut line box height.
    if (inflow_child_count == 0
        && style.display == .Block
        && style.size.height.isAuto()
        && style.min_size.height.isAuto()
        && (node.is_list_item || td_eqlIgnoreCaseAscii(node.tag_name, "li"))
        && node.style.list_marker_position == .Inside
        && node.style.list_marker_type != .None)
    {
        const li_fs = if (node.style.font_size > 0.0) node.style.font_size else 16.0;
        const li_nat_lh = if (node.style.parley_style.is_monospace)
            (@round(li_fs * 0.80) + @round(li_fs * 0.20))
        else
            (@round(li_fs * (17.0 / 16.0)) + @round(li_fs * (5.0 / 16.0)));
        const li_lh = if (!node.style.parley_style.line_height_is_normal && node.style.line_height > 0.0)
            node.style.line_height
        else
            li_nat_lh;
        style.min_size.height = taffy.Dimension.length(li_lh);
    }
    if ((style.display == .Block
            && ((node.establishes_ifc && (non_pseudo_inflow_count > 1 || has_inline_el_child || before_inline_len > 0 || after_inline_len > 0 || has_br_child))
                || ((parent_in_grid || parent_is_flex) && node.kind == .Block && !has_block_el_child && inflow_child_count > 0 && (inflow_child_count > 1 || has_inline_el_child))
                || ((before_inline_len > 0 || after_inline_len > 0)
                    && (node.establishes_ifc || node.style.display == .InlineBlock || (inflow_child_count > 1 && !has_block_el_child)))))
        || (node.style.display == .Inline && node.kind != .Replaced && !has_block_el_child && inflow_child_count > 0 && (inflow_child_count > 1 || has_inline_el_child || has_br_child)))
    {
        // Floated children of an IFC-converted flex container are laid out out-of-flow in `td_projectSubtree`
        // rather than participating as flex items in the inline row.
        let w_idx: usize = 0;
        let r_idx: usize = 0;
        while (r_idx < child_taffy_ids.items.len) : (r_idx += 1) {
            const cb_id = child_box_ids.items[r_idx];
            const is_floated_child = cb_id != NULL_BOX_ID
                && ctx.box_tree.nodes.items[@as(usize, cb_id)].style.taffy_style.float != .None;
            if (!is_floated_child) {
                child_taffy_ids.items[w_idx] = child_taffy_ids.items[r_idx];
                child_box_ids.items[w_idx] = child_box_ids.items[r_idx];
                child_orders.items[w_idx] = child_orders.items[r_idx];
                child_is_br.items[w_idx] = child_is_br.items[r_idx];
                child_is_text.items[w_idx] = child_is_text.items[r_idx];
                child_is_box_only.items[w_idx] = child_is_box_only.items[r_idx];
                w_idx += 1;
            }
        }
        while (child_taffy_ids.len > w_idx) {
            * = child_taffy_ids.pop();
            * = child_box_ids.pop();
            * = child_orders.pop();
            * = child_is_br.pop();
            * = child_is_text.pop();
            * = child_is_box_only.pop();
        }

        const ifc_has_auto_h = style.size.height.isAuto() && style.min_size.height.isAuto();
        td_applyIfcChildVerticalAlign(ctx, node, cur_avail_w, ifc_has_auto_h, child_box_ids.items, child_taffy_ids.items)?;
        let ifc_nowrap: bool = false;
        if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
            const ws = cv.inherited_text.white_space;
            ifc_nowrap = ws == .NoWrap || ws == .Pre;
        }
        const ifc_wrap: taffy.FlexWrap = if (ifc_nowrap) .NoWrap else .Wrap;
        if (ifc_nowrap) {
            for (c_tid of child_taffy_ids.items) {
                if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                    let c_style = c_style_val;
                    if (c_style.flex_shrink != 0.0) {
                        c_style.flex_shrink = 0.0;
                        td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                    }
                }
            }
        } else {
            let ic_id = node.first_child;
            while (ic_id != NULL_BOX_ID) {
                const ic_node = &ctx.box_tree.nodes.items[@as(usize, ic_id)];
                if (ic_node.style.display == .Inline && ic_node.kind != .Replaced && !ic_node.style.position.isOutOfFlow()) {
                    const ic_tid = ctx.box_to_taffy.items[@as(usize, ic_id)];
                    if (ic_tid != NULL_TAFFY_NODE) {
                        if (ic_style_val := ctx.taffy_tree.style(ic_tid) catch null) {
                            let ic_style = ic_style_val;
                            if (!is_vert_wm && ic_style.max_size.width.isAuto()) {
                                ic_style.max_size.width = taffy.Dimension.percent(1.0);
                                td_setStylePreservingTracks(ctx, ic_tid, ic_style)?;
                            }
                        }
                    }
                } else if (ic_node.kind == .Replaced && !ic_node.style.position.isOutOfFlow()) {
                    const ic_tid = ctx.box_to_taffy.items[@as(usize, ic_id)];
                    if (ic_tid != NULL_TAFFY_NODE) {
                        if (ic_style_val := ctx.taffy_tree.style(ic_tid) catch null) {
                            let ic_style = ic_style_val;
                            if (ic_style.size.width.kind == .Length && ic_style.max_size.width.kind == .Length && ic_style.size.width.value > ic_style.max_size.width.value) {
                                const ic_min_w = if (ic_style.min_size.width.kind == .Length) ic_style.min_size.width.value else 0.0;
                                ic_style.size.width = taffy.Dimension.length(@max(ic_min_w, ic_style.max_size.width.value));
                            }
                            if (ic_style.flex_shrink != 0.0) {
                                ic_style.flex_shrink = 0.0;
                                td_setStylePreservingTracks(ctx, ic_tid, ic_style)?;
                            }
                        }
                    }
                }
                ic_id = ic_node.next_sibling;
            }
        }
        const zero_lh = !node.style.parley_style.line_height_is_normal && node.style.parley_style.line_height_px == 0.0;
        let parent_strut_h: f32 = 0.0;
        let parent_strut_bl: f32 = 0.0;
        if (!zero_lh) {
            const p_strut = td_measureLeafText(ctx, node.dom_node, node, " ", null);
            if (p_strut.line_count > 0 && p_strut.height > 0.0 && p_strut.first_baseline > 0.0) {
                parent_strut_h = p_strut.height;
                parent_strut_bl = p_strut.first_baseline;
            }
        }
        if (has_br_child) {
            let line_ids = ManagedVec<taffy.NodeId>.init(ctx.allocator);
            defer line_ids.deinit();
            let seg_start: usize = 0;
            let ci: usize = 0;
            while (ci <= child_taffy_ids.items.len) : (ci += 1) {
                const at_end = ci == child_taffy_ids.items.len;
                const is_break = !at_end && child_is_br.items[ci];
                if (at_end || is_break) {
                    const seg_len = ci - seg_start;
                    let seg_has_text: bool = false;
                    let seg_has_box_only: bool = false;
                    let sk: usize = seg_start;
                    while (sk < ci) : (sk += 1) {
                        if (child_is_text.items[sk]) seg_has_text = true;
                        if (child_is_box_only.items[sk]) seg_has_box_only = true;
                    }
                    const needs_strut = !ctx.doc.in_quirks_mode && !seg_has_text && seg_has_box_only && parent_strut_h > 0.0 && parent_strut_bl > 0.0;
                    if (seg_len == 1 && !needs_strut) {
                        line_ids.push(child_taffy_ids.items[seg_start])?;
                    } else if (seg_len > 1 || (seg_len == 1 && needs_strut)) {
                        let row_children = ManagedVec<taffy.NodeId>.init(ctx.allocator);
                        defer row_children.deinit();
                        if (needs_strut) {
                            let strut_s = taffy.Style{};
                            strut_s.size.width = taffy.Dimension.length(0.0);
                            strut_s.size.height = taffy.Dimension.length(parent_strut_bl);
                            strut_s.margin.bottom = taffy.LengthPercentageAuto.length(
                                if (parent_strut_h > parent_strut_bl) parent_strut_h - parent_strut_bl else 0.0,
                            );
                            strut_s.flex_shrink = 0.0;
                            const strut_tid = ctx.taffy_tree.newLeaf(strut_s)?;
                            row_children.push(strut_tid)?;
                        }
                        sk = seg_start;
                        while (sk < ci) : (sk += 1) {
                            const c_tid_br = child_taffy_ids.items[sk];
                            if (!is_vert_wm) {
                                const cb_id_br = child_box_ids.items[sk];
                                if (cb_id_br != NULL_BOX_ID && @as(usize, cb_id_br) < ctx.box_tree.nodes.items.len) {
                                    const cb_br = &ctx.box_tree.nodes.items[@as(usize, cb_id_br)];
                                    if (cb_br.kind == .Inline && td_isInlineCollapsedEmpty(ctx, cb_br, 0)) {
                                        if (es := ctx.taffy_tree.style(c_tid_br) catch null) {
                                            if (es.border.top.resolveOrZero(0.0) == 0.0 && es.border.bottom.resolveOrZero(0.0) == 0.0
                                                && es.padding.top.resolveOrZero(0.0) == 0.0 && es.padding.bottom.resolveOrZero(0.0) == 0.0
                                                && es.size.height.isAuto())
                                            {
                                                let es_mut = es;
                                                es_mut.align_self = .FlexStart;
                                                td_setStylePreservingTracks(ctx, c_tid_br, es_mut)?;
                                            }
                                        }
                                    }
                                }
                            }
                            row_children.push(c_tid_br)?;
                        }
                        let row_style = taffy.Style{};
                        row_style.display = .Flex;
                        let dir_rtl = false;
                        let ta: stylo.TextAlignKind = .Start;
                        let has_override = false;
                        if (cv := td_getComputedValues(ctx.styles, eff_wm_dom)) {
                            dir_rtl = (cv.inherited_box.direction == .Rtl);
                            ta = cv.inherited_text.text_align;
                            has_override = (cv.text_extra.unicode_bidi == .BidiOverride || cv.text_extra.unicode_bidi == .IsolateOverride);
                        }
                        if (is_vert_wm) {
                            const multi_inline = seg_len > 1 && has_inline_el_child;
                            const flex_is_rtl = dir_rtl && !(multi_inline && !has_override && td_ifcSliceHasPureLtrText(ctx, child_box_ids.items[seg_start..ci]));
                            row_style.flex_direction = if (flex_is_rtl) .ColumnReverse else .Column;
                            row_style.flex_wrap = .NoWrap;
                            row_style.align_items = .FlexStart;
                            row_style.flex_shrink = 0.0;
                            if (multi_inline && ((ta != .Start && ta != .Justify) || (dir_rtl && !flex_is_rtl))) {
                                if (jc := td_ifcRowJustifyContent(ta, dir_rtl, flex_is_rtl)) {
                                    row_style.justify_content = jc;
                                }
                            }
                        } else {
                            row_style.flex_direction = .Row;
                            row_style.flex_wrap = if (ifc_wrap == .NoWrap || seg_len <= 1) .NoWrap else .Wrap;
                            row_style.align_items = .Baseline;
                            const multi_inline = seg_len > 1 && has_inline_el_child;
                            const flex_is_rtl = dir_rtl && !(multi_inline && !has_override && td_ifcSliceHasPureLtrText(ctx, child_box_ids.items[seg_start..ci]));
                            if (flex_is_rtl) {
                                row_style.direction = .Rtl;
                            }
                            if (multi_inline && ta != .Start && ta != .Justify) {
                                if (jc := td_ifcRowJustifyContent(ta, dir_rtl, flex_is_rtl)) {
                                    row_style.justify_content = jc;
                                }
                            }
                        }
                        const row_tid = ctx.taffy_tree.newWithChildren(row_style, row_children.items)?;
                        sk = seg_start;
                        while (sk < ci) : (sk += 1) {
                            const cb_id = child_box_ids.items[sk];
                            if (cb_id != NULL_BOX_ID && @as(usize, cb_id) < ctx.box_row_wrapper.items.len) {
                                ctx.box_row_wrapper.items[@as(usize, cb_id)] = row_tid;
                            }
                        }
                        line_ids.push(row_tid)?;
                    }
                    if (is_break) {
                        let br_clears_prev_float = false;
                        if (ci == 0
                            && seg_len == 0
                            && !is_vert_wm
                            && node.kind == .AnonymousBlock
                            && node.anonymous_reason == .MixedFlowInlineRun
                            && ci < child_box_ids.items.len)
                        {
                            const br_bid = child_box_ids.items[ci];
                            if (br_bid != NULL_BOX_ID && @as(usize, br_bid) < ctx.box_tree.nodes.items.len) {
                                const br_clear = td_effectiveBrClear(ctx, &ctx.box_tree.nodes.items[@as(usize, br_bid)]);
                                if (br_clear != .None && td_hasPrecedingMatchingFloat(ctx, node.parent, box_id, br_clear)) {
                                    style.clear = br_clear;
                                    br_clears_prev_float = true;
                                }
                            }
                        }
                        let br_s = taffy.Style{};
                        if (is_vert_wm) {
                            br_s.size.width = taffy.Dimension.length(
                                if (seg_len == 0 && parent_strut_h > 0.0) parent_strut_h else 0.0,
                            );
                            br_s.size.height = taffy.Dimension.length(0.0);
                        } else {
                            br_s.size.width = taffy.Dimension.length(0.0);
                            br_s.size.height = taffy.Dimension.length(
                                if (seg_len == 0 && !br_clears_prev_float && parent_strut_h > 0.0) parent_strut_h else 0.0,
                            );
                        }
                        td_setStylePreservingTracks(ctx, child_taffy_ids.items[ci], br_s)?;
                        line_ids.push(child_taffy_ids.items[ci])?;
                    }
                    seg_start = ci + 1;
                }
            }
            child_taffy_ids.clearRetainingCapacity();
            let li: usize = 0;
            while (li < line_ids.items.len) : (li += 1) {
                child_taffy_ids.push(line_ids.items[li])?;
            }
            style.display = .Flex;
            style.is_block_container = true;
            if (is_vert_wm) {
                let p_dir_rtl = false;
                if (cv := td_getComputedValues(ctx.styles, eff_wm_dom)) {
                    p_dir_rtl = (cv.inherited_box.direction == .Rtl);
                }
                // CSS Writing Modes §3.1: Horizontal axis is the block axis in vertical modes
                // and must not be flipped by Taffy's inline `direction: .Rtl`.
                style.direction = .Ltr;
                style.flex_direction = if (is_vrl_wm) .RowReverse else .Row;
                style.flex_wrap = .NoWrap;
                style.align_items = if (p_dir_rtl) .FlexEnd else .FlexStart;
            } else {
                style.flex_direction = .Column;
                style.flex_wrap = .NoWrap;
                style.align_items = .FlexStart;
            }
        } else {
            const orig_child_count = child_taffy_ids.items.len;
            const orig_was_block = style.display == .Block;
            style.display = .Flex;
            style.is_block_container = orig_was_block || node.style.display == .InlineBlock || node.style.display == .ListItem;
            let dir_rtl = false;
            let ta: stylo.TextAlignKind = .Start;
            let has_override = false;
            if (cv := td_getComputedValues(ctx.styles, eff_wm_dom)) {
                dir_rtl = (cv.inherited_box.direction == .Rtl);
                ta = cv.inherited_text.text_align;
                has_override = (cv.text_extra.unicode_bidi == .BidiOverride || cv.text_extra.unicode_bidi == .IsolateOverride);
            }
            if (is_vert_wm) {
                const multi_inline = inflow_child_count > 1 && has_inline_el_child;
                const flex_is_rtl = dir_rtl && !(multi_inline && !has_override && td_ifcSliceHasPureLtrText(ctx, child_box_ids.items));
                style.direction = .Ltr;
                style.flex_direction = if (flex_is_rtl) .ColumnReverse else .Column;
                style.flex_wrap = if (ifc_wrap == .NoWrap || orig_child_count <= 1) .NoWrap else .Wrap;
                // CSS Writing Modes §4.2: Vertical IFC items of differing font sizes align along the
                // central baseline when the line box sizes to its content (auto block-size).
                const vert_auto_block_size = style.size.width.isAuto() && style.min_size.width.isAuto();
                style.align_items = if (vert_auto_block_size && inflow_child_count > 1)
                    .Center
                else if (is_vrl_wm)
                    .FlexEnd
                else
                    .FlexStart;
                if (multi_inline && ((ta != .Start && ta != .Justify) || (dir_rtl && !flex_is_rtl))) {
                    if (jc := td_ifcRowJustifyContent(ta, dir_rtl, flex_is_rtl)) {
                        style.justify_content = jc;
                    }
                }
                for (c_tid of child_taffy_ids.items) {
                    if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                        let c_style = c_style_val;
                        if (c_style.flex_shrink != 0.0) {
                            c_style.flex_shrink = 0.0;
                            td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                        }
                    }
                }
            } else {
                style.flex_direction = .Row;
                style.flex_wrap = if (ifc_wrap == .NoWrap || orig_child_count <= 1) .NoWrap else .Wrap;
                style.align_items = .Baseline;
                const multi_inline = inflow_child_count > 1 && has_inline_el_child;
                const flex_is_rtl = dir_rtl && !(multi_inline && !has_override && td_ifcSliceHasPureLtrText(ctx, child_box_ids.items));
                if (flex_is_rtl) {
                    style.direction = .Rtl;
                }
                if (multi_inline && ta != .Start && ta != .Justify) {
                    if (jc := td_ifcRowJustifyContent(ta, dir_rtl, flex_is_rtl)) {
                        style.justify_content = jc;
                    }
                }
                // CSS Text 3 §4.1.3: Collapsible whitespace-only text nodes at a guaranteed line break
                // (e.g. between 50%+50% inline-blocks filling 100% of the line) collapse to zero width
                // rather than wrapping onto the start of the next flex line and pushing items to line 3.
                if (style.flex_wrap == .Wrap
                    && std.math.isFinite(cur_cb_w)
                    && cur_cb_w > 0.0
                    && child_taffy_ids.items.len >= 2
                    && child_box_ids.items.len == child_taffy_ids.items.len)
                {
                    let line_w: f32 = 0.0;
                    let line_known: bool = true;
                    let w_ws: usize = 0;
                    let r_ws: usize = 0;
                    while (r_ws < child_taffy_ids.items.len) : (r_ws += 1) {
                        const c_tid_ws = child_taffy_ids.items[r_ws];
                        const c_bid_ws = child_box_ids.items[r_ws];
                        let drop_ws = false;
                        if (c_bid_ws != NULL_BOX_ID && @as(usize, c_bid_ws) < ctx.box_tree.nodes.items.len) {
                            const c_node_ws = &ctx.box_tree.nodes.items[@as(usize, c_bid_ws)];
                            if (!c_node_ws.style.out_of_flow) {
                                if (c_node_ws.kind == .Text
                                    && td_isWhitespaceOnly(c_node_ws.text_slice)
                                    && td_nodeIsCollapsibleWs(ctx, c_node_ws))
                                {
                                    if (line_known) {
                                        if (line_w > 0.0) {
                                            if (line_w >= cur_cb_w - 0.5) {
                                                drop_ws = true;
                                                line_w = 0.0;
                                            } else if (r_ws + 1 < child_taffy_ids.items.len) {
                                                if (nw := td_resolveKnownIfcChildOuterWidth(ctx, child_taffy_ids.items[r_ws + 1], cur_cb_w)) {
                                                    if (nw > 0.0 && line_w + nw > cur_cb_w + 0.5) {
                                                        drop_ws = true;
                                                        line_w = 0.0;
                                                    }
                                                }
                                            }
                                        } else if (r_ws + 1 < child_taffy_ids.items.len) {
                                            if (nw := td_resolveKnownIfcChildOuterWidth(ctx, child_taffy_ids.items[r_ws + 1], cur_cb_w)) {
                                                if (nw > 0.0 && nw >= cur_cb_w - 0.5) {
                                                    drop_ws = true;
                                                    line_w = 0.0;
                                                }
                                            }
                                        }
                                    }
                                    if (!drop_ws) {
                                        line_known = false;
                                    }
                                } else {
                                    if (cw := td_resolveKnownIfcChildOuterWidth(ctx, c_tid_ws, cur_cb_w)) {
                                        if (line_known) {
                                            if (line_w > 0.0 && line_w + cw > cur_cb_w + 0.5) {
                                                line_w = cw;
                                            } else {
                                                line_w += cw;
                                            }
                                        }
                                    } else {
                                        line_known = false;
                                    }
                                }
                            }
                        } else {
                            line_known = false;
                        }
                        if (!drop_ws) {
                            child_taffy_ids.items[w_ws] = child_taffy_ids.items[r_ws];
                            child_box_ids.items[w_ws] = child_box_ids.items[r_ws];
                            child_orders.items[w_ws] = child_orders.items[r_ws];
                            child_is_br.items[w_ws] = child_is_br.items[r_ws];
                            child_is_text.items[w_ws] = child_is_text.items[r_ws];
                            child_is_box_only.items[w_ws] = child_is_box_only.items[r_ws];
                            w_ws += 1;
                        }
                    }
                    while (child_taffy_ids.len > w_ws) {
                        * = child_taffy_ids.pop();
                        * = child_box_ids.pop();
                        * = child_orders.pop();
                        * = child_is_br.pop();
                        * = child_is_text.pop();
                        * = child_is_box_only.pop();
                    }
                }
                // CSS Text 3 §5 / UAX #14: Prevent soft line breaks before closing punctuation (CL)
                // across inline element boundaries (e.g. `あ<span>す</span>）か`).
                if (style.flex_wrap == .Wrap && child_taffy_ids.items.len >= 2 && child_box_ids.items.len == child_taffy_ids.items.len) {
                    let ki: usize = 0;
                    while (ki + 1 < child_taffy_ids.items.len) : (ki += 1) {
                        const prev_bid = child_box_ids.items[ki];
                        const next_bid = child_box_ids.items[ki + 1];
                        if (prev_bid == NULL_BOX_ID || next_bid == NULL_BOX_ID) continue;
                        if (@as(usize, prev_bid) >= ctx.box_tree.nodes.items.len || @as(usize, next_bid) >= ctx.box_tree.nodes.items.len) continue;
                        const prev_node = &ctx.box_tree.nodes.items[@as(usize, prev_bid)];
                        const next_node = &ctx.box_tree.nodes.items[@as(usize, next_bid)];
                        if (prev_node.style.out_of_flow || next_node.style.out_of_flow) continue;
                        if (prev_node.kind != .Inline && prev_node.kind != .Replaced) continue;
                        if (next_node.kind != .Text || next_node.text_slice.len == 0) continue;
                        const first_cp = td_decodeFirstUtf8Codepoint(next_node.text_slice);
                        if (!td_isClosingPunctNoBreakBefore(first_cp)) continue;
                        const first_len = td_firstUtf8Len(next_node.text_slice);
                        if (first_len == 0 || first_len >= next_node.text_slice.len) continue;
                        const punct_slice = next_node.text_slice[0..first_len];
                        const rest_slice = next_node.text_slice[first_len..];
                        const p_meas = td_measureLeafText(ctx, next_node.dom_node, next_node, punct_slice, null);
                        const r_meas = td_measureLeafText(ctx, next_node.dom_node, next_node, rest_slice, null);
                        if (p_meas.width > 0.0 && p_meas.height > 0.0 && r_meas.width > 0.0 && r_meas.height > 0.0) {
                            let punct_s = taffy.Style{};
                            punct_s.size.width = taffy.Dimension.length(p_meas.width);
                            punct_s.size.height = taffy.Dimension.length(p_meas.height);
                            punct_s.flex_shrink = 0.0;
                            const punct_tid = ctx.taffy_tree.newLeaf(punct_s)?;
                            let rest_s = taffy.Style{};
                            rest_s.size.width = taffy.Dimension.length(r_meas.width);
                            rest_s.size.height = taffy.Dimension.length(r_meas.height);
                            rest_s.flex_shrink = 0.0;
                            const rest_tid = ctx.taffy_tree.newLeaf(rest_s)?;
                            let pair_s = taffy.Style{};
                            pair_s.display = .Flex;
                            pair_s.flex_direction = .Row;
                            pair_s.flex_wrap = .NoWrap;
                            // Use .FlexStart instead of .Baseline because `punct_tid` is a bare
                            // sized leaf without a text baseline; .Baseline aligns it by its bottom
                            // edge against the inline element's text baseline, adding ~0.3125em.
                            pair_s.align_items = .FlexStart;
                            pair_s.flex_shrink = 0.0;
                            let pair_children: [2]taffy.NodeId = [ child_taffy_ids.items[ki], punct_tid ];
                            const pair_tid = ctx.taffy_tree.newWithChildren(pair_s, pair_children[0..2])?;
                            if (@as(usize, prev_bid) < ctx.box_row_wrapper.items.len) {
                                ctx.box_row_wrapper.items[@as(usize, prev_bid)] = pair_tid;
                            }
                            child_taffy_ids.items[ki] = pair_tid;
                            child_taffy_ids.items[ki + 1] = rest_tid;
                        }
                    }
                }
            }
            let used_flat_horiz_ifc = false;
            if (orig_was_block
                && !is_vert_wm
                && style.flex_wrap == .Wrap
                && node.style.display == .Block
                && !node.is_list_item
                && style.size.height.isAuto()
                && style.direction != .Rtl
                && has_non_ws_direct_text_child
                && !has_override
                && before_inline_len == 0
                && after_inline_len == 0
                && !has_before_pseudo
                && !has_after_pseudo
                && has_inline_el_child
                && non_pseudo_inflow_count > 1
                && child_taffy_ids.items.len > 1
                && node.style.parley_style.white_space == .Normal)
            {
                const flat_mc_opt = td_tryBuildFlatHorizIfcMeasure(ctx, box_id, node)?;
                if (flat_mc := flat_mc_opt) {
                    let flat_flex_style = taffy.Style{};
                    flat_flex_style.display = .Flex;
                    flat_flex_style.flex_direction = .Row;
                    flat_flex_style.flex_wrap = .Wrap;
                    flat_flex_style.align_items = .Baseline;
                    flat_flex_style.justify_content = style.justify_content;
                    const flat_flex_tid = ctx.taffy_tree.newWithChildren(flat_flex_style, child_taffy_ids.items)?;
                    if (@as(usize, box_id) < ctx.box_flat_ifc_flex.items.len) {
                        ctx.box_flat_ifc_flex.items[@as(usize, box_id)] = flat_flex_tid;
                    }
                    style.display = .Block;
                    style.flex_direction = .Row;
                    style.flex_wrap = .NoWrap;
                    style.align_items = null;
                    style.justify_content = null;
                    child_taffy_ids.clearRetainingCapacity();
                    flat_horiz_ifc_mc = flat_mc;
                    used_flat_horiz_ifc = true;
                }
            }
            if (!used_flat_horiz_ifc && orig_was_block && !is_vert_wm && style.flex_wrap == .Wrap) {
                is_ifc_wrap_block = true;
                const parent_is_grid = node.parent != NULL_BOX_ID
                    && ctx.box_tree.nodes.items[@as(usize, node.parent)].style.display.isGridContainer();
                if ((parent_is_flex || parent_is_grid) && style.min_size.width.isAuto()) {
                    style.min_size.width = taffy.Dimension.length(0.0);
                }
                if (parent_is_grid
                    && parent_grid_cols == 0
                    && style.size.width.isAuto()
                    && style.max_size.width.isAuto()
                    && std.math.isFinite(parent_avail_w)
                    && parent_avail_w > 0.0)
                {
                    style.max_size.width = taffy.Dimension.length(parent_avail_w);
                }
            } else if (orig_was_block && is_vert_wm && style.flex_wrap == .Wrap) {
                is_ifc_wrap_vert_block = true;
                const parent_is_grid = node.parent != NULL_BOX_ID
                    && ctx.box_tree.nodes.items[@as(usize, node.parent)].style.display.isGridContainer();
                if ((parent_is_flex || parent_is_grid) && style.min_size.height.isAuto()) {
                    style.min_size.height = taffy.Dimension.length(0.0);
                }
                if (parent_is_grid
                    && parent_grid_rows == 0
                    && style.size.height.isAuto()
                    && style.max_size.height.isAuto())
                {
                    if (ph := parent_avail_h) {
                        if (std.math.isFinite(ph) && ph > 0.0) {
                            style.max_size.height = taffy.Dimension.length(ph);
                        }
                    }
                }
            }
            let any_text: bool = false;
            let any_box_only: bool = false;
            let strut_covered_by_inline_flex: bool = false;
            const strut_desc = if (parent_strut_h > parent_strut_bl) (parent_strut_h - parent_strut_bl) else 0.0;
            let ak: usize = 0;
            while (ak < child_is_text.items.len) : (ak += 1) {
                if (child_is_text.items[ak]) any_text = true;
                if (child_is_box_only.items[ak]) {
                    any_box_only = true;
                    if (!strut_covered_by_inline_flex && ak < child_box_ids.items.len && ak < child_taffy_ids.items.len) {
                        const b_id = child_box_ids.items[ak];
                        if (b_id != NULL_BOX_ID && @as(usize, b_id) < ctx.box_tree.nodes.items.len) {
                            const b_node = &ctx.box_tree.nodes.items[@as(usize, b_id)];
                            if (b_node.style.display == .InlineFlex || b_node.style.display == .InlineGrid) {
                                const b_tid = child_taffy_ids.items[ak];
                                if (b_st := ctx.taffy_tree.style(b_tid) catch null) {
                                    const b_bl = if (@as(usize, b_id) < ctx.box_baseline.items.len) ctx.box_baseline.items[@as(usize, b_id)] else -1.0;
                                    let b_h: f32 = 0.0;
                                    if (b_st.size.height.kind == .Length) {
                                        b_h = b_st.size.height.value;
                                    } else if (b_node.style.display == .InlineGrid) {
                                        if (b_st.min_size.height.kind == .Length) {
                                            b_h = b_st.min_size.height.value;
                                        }
                                        let row_sum: f32 = 0.0;
                                        for (tf of b_st.grid_template_rows) {
                                            if (tf.kind == .Length) {
                                                row_sum += tf.value;
                                            } else if (tf.kind == .MinMax && tf.min_kind == .Length) {
                                                row_sum += tf.min_value;
                                            }
                                        }
                                        if (row_sum > b_h) b_h = row_sum;
                                    }
                                    if (b_h >= parent_strut_h) {
                                        if (b_bl < 0.0 || (b_h - b_bl) >= strut_desc) {
                                            strut_covered_by_inline_flex = true;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
            if (!is_vert_wm && !ctx.doc.in_quirks_mode && !any_text && any_box_only && !strut_covered_by_inline_flex && parent_strut_h > 0.0 && parent_strut_bl > 0.0) {
                let strut_s = taffy.Style{};
                strut_s.size.width = taffy.Dimension.length(0.0);
                strut_s.size.height = taffy.Dimension.length(parent_strut_bl);
                strut_s.margin.bottom = taffy.LengthPercentageAuto.length(
                    if (parent_strut_h > parent_strut_bl) parent_strut_h - parent_strut_bl else 0.0,
                );
                strut_s.flex_shrink = 0.0;
                const strut_tid = ctx.taffy_tree.newLeaf(strut_s)?;
                child_taffy_ids.insert(0, strut_tid)?;
            }
            if (ifc_nowrap && style.size.height.isAuto() && style.min_size.height.isAuto()) {
                const strut = td_measureLeafText(ctx, node.dom_node, node, " ", null);
                if (strut.line_count > 0 && strut.height > strut.first_baseline) {
                    let max_above: f32 = strut.first_baseline;
                    let max_below: f32 = strut.height - strut.first_baseline;
                    let max_line_aligned_h: f32 = 0.0;
                    let sc_id = node.first_child;
                    while (sc_id != NULL_BOX_ID) {
                        const sc_node = &ctx.box_tree.nodes.items[@as(usize, sc_id)];
                        if (sc_node.style.position != .Fixed && !sc_node.style.out_of_flow) {
                            const sc_tid = ctx.box_to_taffy.items[@as(usize, sc_id)];
                            if (sc_tid != NULL_TAFFY_NODE) {
                                const sc_bl = ctx.box_baseline.items[@as(usize, sc_id)];
                                if (sc_style := ctx.taffy_tree.style(sc_tid) catch null) {
                                    if (sc_style.size.height.kind == .Length) {
                                        const ch = sc_style.size.height.value;
                                        let is_line_aligned = false;
                                        if (sc_cv := td_getComputedValues(ctx.styles, sc_node.dom_node)) {
                                            if (sc_cv.text_extra.vertical_align == .Top || sc_cv.text_extra.vertical_align == .Bottom) {
                                                is_line_aligned = true;
                                            }
                                        }
                                        if (is_line_aligned) {
                                            if (ch > max_line_aligned_h) max_line_aligned_h = ch;
                                        } else if (sc_bl >= 0.0 && sc_bl <= ch) {
                                            if (sc_bl > max_above) max_above = sc_bl;
                                            if (ch - sc_bl > max_below) max_below = ch - sc_bl;
                                        } else if (sc_node.style.display == .InlineBlock || sc_node.style.display == .InlineTable || sc_node.kind == .Replaced) {
                                            if (ch > max_above) max_above = ch;
                                        }
                                    }
                                }
                            }
                        }
                        sc_id = sc_node.next_sibling;
                    }
                    let min_line_h = @max(max_above + max_below, max_line_aligned_h);
                    if (style.box_sizing == .BorderBox) {
                        const pad_t = style.padding.top.resolveOrZero(parent_avail_w);
                        const pad_b = style.padding.bottom.resolveOrZero(parent_avail_w);
                        const bdr_t = style.border.top.resolveOrZero(parent_avail_w);
                        const bdr_b = style.border.bottom.resolveOrZero(parent_avail_w);
                        min_line_h += pad_t + pad_b + bdr_t + bdr_b;
                    }
                    if (min_line_h > 0.0) {
                        style.min_size.height = taffy.Dimension.length(min_line_h);
                    }
                }
            }
        }
    } else if (style.display == .Block && is_vert_wm && child_taffy_ids.items.len > 0) {
        // Keep vertical `.Block` containers that have floated children or live inside a Grid
        // on `.Block` so `cap:taffy`'s native `computeVerticalBlockLayout` handles them
        // (preserving `MinContent` height probes for `fit-content()`/`min-content` grid rows
        // instead of Row Flex degrading cross-axis `MinContent` to `MaxContent`).
        let vert_has_float_child = false;
        if (!parent_in_grid) {
            for (c_tid of child_taffy_ids.items) {
                if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                    if (c_style_val.float != .None) {
                        vert_has_float_child = true;
                        break;
                    }
                }
            }
        }
        if (!parent_in_grid && !vert_has_float_child) {
            // CSS Writing Modes §3.1: Vertical block formatting context stacks block children
            // horizontally (left-to-right for `vertical-lr`, right-to-left for `vertical-rl`).
            let p_dir_rtl = false;
            if (cv := td_getComputedValues(ctx.styles, eff_wm_dom)) {
                p_dir_rtl = (cv.inherited_box.direction == .Rtl);
            }
            style.display = .Flex;
            style.direction = .Ltr;
            style.flex_direction = if (is_vrl_wm) .RowReverse else .Row;
            style.flex_wrap = .NoWrap;
            style.align_items = if (p_dir_rtl) .FlexEnd else .FlexStart;
            // Keep `flex_shrink = 0.0` for multi-child vertical BFCs so sibling blocks do not compress
            // below intrinsic width, but allow a single child inside an explicit `min-content` vertical
            // block to shrink down to the container's min-content width.
            const keep_no_shrink = !(child_taffy_ids.items.len == 1 && has_gp && gp_val.width_intrinsic == .MinContent);
            if (keep_no_shrink) {
                for (c_tid of child_taffy_ids.items) {
                    if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                        let c_style = c_style_val;
                        if (c_style.flex_shrink != 0.0) {
                            c_style.flex_shrink = 0.0;
                            td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                        }
                    }
                }
            }
        }
    } else if (style.display == .TableCell
        && !is_vert_wm
        && has_br_child
        && child_taffy_ids.items.len > 0)
    {
        // CSS 2.1 §17.5 / HTML: handle `<br>` line breaks inside a `table-cell`
        // without overwriting `style.display = .TableCell` (which Taffy requires
        // for row-height expansion, column sizing, and vertical-align).
        const cell_zero_lh = !node.style.parley_style.line_height_is_normal && node.style.parley_style.line_height_px == 0.0;
        let cell_strut_h: f32 = 0.0;
        let cell_strut_bl: f32 = 0.0;
        if (!cell_zero_lh) {
            const p_strut = td_measureLeafText(ctx, node.dom_node, node, " ", null);
            if (p_strut.line_count > 0 && p_strut.height > 0.0 && p_strut.first_baseline > 0.0) {
                cell_strut_h = p_strut.height;
                cell_strut_bl = p_strut.first_baseline;
            }
        }
        let cell_ifc_nowrap: bool = false;
        let cell_dir_rtl: bool = false;
        let cell_ta: stylo.TextAlignKind = .Start;
        let cell_has_override: bool = false;
        if (cv := td_getComputedValues(ctx.styles, eff_wm_dom)) {
            const ws = cv.inherited_text.white_space;
            cell_ifc_nowrap = ws == .NoWrap || ws == .Pre;
            cell_dir_rtl = (cv.inherited_box.direction == .Rtl);
            cell_ta = cv.inherited_text.text_align;
            cell_has_override = (cv.text_extra.unicode_bidi == .BidiOverride || cv.text_extra.unicode_bidi == .IsolateOverride);
        }
        let line_ids = ManagedVec<taffy.NodeId>.init(ctx.allocator);
        defer line_ids.deinit();
        let seg_start: usize = 0;
        let ci: usize = 0;
        while (ci <= child_taffy_ids.items.len) : (ci += 1) {
            const at_end = ci == child_taffy_ids.items.len;
            const is_break = !at_end && ci < child_is_br.items.len && child_is_br.items[ci];
            if (at_end || is_break) {
                const seg_len = ci - seg_start;
                let seg_has_text: bool = false;
                let seg_has_box_only: bool = false;
                let sk: usize = seg_start;
                while (sk < ci) : (sk += 1) {
                    if (sk < child_is_text.items.len && child_is_text.items[sk]) seg_has_text = true;
                    if (sk < child_is_box_only.items.len && child_is_box_only.items[sk]) seg_has_box_only = true;
                }
                const needs_strut = !ctx.doc.in_quirks_mode && !seg_has_text && seg_has_box_only && cell_strut_h > 0.0 && cell_strut_bl > 0.0;
                if (seg_len == 1 && !needs_strut) {
                    line_ids.push(child_taffy_ids.items[seg_start])?;
                } else if (seg_len > 1 || (seg_len == 1 && needs_strut)) {
                    let row_children = ManagedVec<taffy.NodeId>.init(ctx.allocator);
                    defer row_children.deinit();
                    if (needs_strut) {
                        let strut_s = taffy.Style{};
                        strut_s.size.width = taffy.Dimension.length(0.0);
                        strut_s.size.height = taffy.Dimension.length(cell_strut_bl);
                        strut_s.margin.bottom = taffy.LengthPercentageAuto.length(
                            if (cell_strut_h > cell_strut_bl) cell_strut_h - cell_strut_bl else 0.0,
                        );
                        strut_s.flex_shrink = 0.0;
                        const strut_tid = ctx.taffy_tree.newLeaf(strut_s)?;
                        row_children.push(strut_tid)?;
                    }
                    sk = seg_start;
                    while (sk < ci) : (sk += 1) {
                        row_children.push(child_taffy_ids.items[sk])?;
                    }
                    let row_style = taffy.Style{};
                    row_style.display = .Flex;
                    row_style.flex_direction = .Row;
                    row_style.flex_wrap = if (cell_ifc_nowrap || seg_len <= 1) .NoWrap else .Wrap;
                    row_style.align_items = .Baseline;
                    const cell_multi_inline = seg_len > 1 && has_inline_el_child;
                    const cell_flex_is_rtl = cell_dir_rtl && !(cell_multi_inline && !cell_has_override && td_ifcSliceHasPureLtrText(ctx, child_box_ids.items[seg_start..ci]));
                    if (cell_flex_is_rtl) {
                        row_style.direction = .Rtl;
                    }
                    if (cell_multi_inline && cell_ta != .Start && cell_ta != .Justify) {
                        if (jc := td_ifcRowJustifyContent(cell_ta, cell_dir_rtl, cell_flex_is_rtl)) {
                            row_style.justify_content = jc;
                        }
                    }
                    const row_tid = ctx.taffy_tree.newWithChildren(row_style, row_children.items)?;
                    sk = seg_start;
                    while (sk < ci) : (sk += 1) {
                        const cb_id = child_box_ids.items[sk];
                        if (cb_id != NULL_BOX_ID && @as(usize, cb_id) < ctx.box_row_wrapper.items.len) {
                            ctx.box_row_wrapper.items[@as(usize, cb_id)] = row_tid;
                        }
                    }
                    line_ids.push(row_tid)?;
                }
                if (is_break) {
                    let br_s = taffy.Style{};
                    br_s.size.width = taffy.Dimension.length(0.0);
                    br_s.size.height = taffy.Dimension.length(
                        if (seg_len == 0 && cell_strut_h > 0.0) cell_strut_h else 0.0,
                    );
                    td_setStylePreservingTracks(ctx, child_taffy_ids.items[ci], br_s)?;
                    line_ids.push(child_taffy_ids.items[ci])?;
                }
                seg_start = ci + 1;
            }
        }
        let cell_col_style = taffy.Style{};
        cell_col_style.display = .Flex;
        cell_col_style.flex_direction = .Column;
        cell_col_style.flex_wrap = .NoWrap;
        cell_col_style.align_items = .FlexStart;
        const cell_col_tid = ctx.taffy_tree.newWithChildren(cell_col_style, line_ids.items)?;
        child_taffy_ids.clearRetainingCapacity();
        child_taffy_ids.push(cell_col_tid)?;
    } else if (style.display == .TableCell
        && !is_vert_wm
        && !has_br_child
        && node.establishes_ifc
        && child_taffy_ids.items.len > 0
        && (inflow_child_count > 1 || has_inline_el_child))
    {
        const ifc_has_auto_h = style.size.height.isAuto() && style.min_size.height.isAuto();
        td_applyIfcChildVerticalAlign(ctx, node, cur_avail_w, ifc_has_auto_h, child_box_ids.items, child_taffy_ids.items)?;
        let cell_ifc_nowrap: bool = false;
        let cell_dir_rtl: bool = false;
        let cell_ta: stylo.TextAlignKind = .Start;
        let cell_has_override: bool = false;
        if (cv := td_getComputedValues(ctx.styles, eff_wm_dom)) {
            const ws = cv.inherited_text.white_space;
            cell_ifc_nowrap = ws == .NoWrap || ws == .Pre;
            cell_dir_rtl = (cv.inherited_box.direction == .Rtl);
            cell_ta = cv.inherited_text.text_align;
            cell_has_override = (cv.text_extra.unicode_bidi == .BidiOverride || cv.text_extra.unicode_bidi == .IsolateOverride);
        }
        let cell_row_style = taffy.Style{};
        cell_row_style.display = .Flex;
        cell_row_style.flex_direction = .Row;
        cell_row_style.flex_wrap = if (cell_ifc_nowrap || child_taffy_ids.items.len <= 1) .NoWrap else .Wrap;
        cell_row_style.align_items = .Baseline;
        const cell_multi_inline = inflow_child_count > 1 && has_inline_el_child;
        const cell_flex_is_rtl = cell_dir_rtl && !(cell_multi_inline && !cell_has_override && td_ifcSliceHasPureLtrText(ctx, child_box_ids.items));
        if (cell_flex_is_rtl) {
            cell_row_style.direction = .Rtl;
        }
        if (cell_multi_inline && cell_ta != .Start && cell_ta != .Justify) {
            if (jc := td_ifcRowJustifyContent(cell_ta, cell_dir_rtl, cell_flex_is_rtl)) {
                cell_row_style.justify_content = jc;
            }
        }
        if (cell_ifc_nowrap) {
            for (c_tid of child_taffy_ids.items) {
                if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                    let c_style = c_style_val;
                    if (c_style.flex_shrink != 0.0) {
                        c_style.flex_shrink = 0.0;
                        td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                    }
                }
            }
        } else {
            let ic_id = node.first_child;
            while (ic_id != NULL_BOX_ID) {
                const ic_node = &ctx.box_tree.nodes.items[@as(usize, ic_id)];
                if (ic_node.style.display == .Inline && ic_node.kind != .Replaced && !ic_node.style.position.isOutOfFlow()) {
                    const ic_tid = ctx.box_to_taffy.items[@as(usize, ic_id)];
                    if (ic_tid != NULL_TAFFY_NODE) {
                        if (ic_style_val := ctx.taffy_tree.style(ic_tid) catch null) {
                            let ic_style = ic_style_val;
                            if (ic_style.max_size.width.isAuto()) {
                                ic_style.max_size.width = taffy.Dimension.percent(1.0);
                                td_setStylePreservingTracks(ctx, ic_tid, ic_style)?;
                            }
                        }
                    }
                } else if (ic_node.kind == .Replaced && !ic_node.style.position.isOutOfFlow()) {
                    const ic_tid = ctx.box_to_taffy.items[@as(usize, ic_id)];
                    if (ic_tid != NULL_TAFFY_NODE) {
                        if (ic_style_val := ctx.taffy_tree.style(ic_tid) catch null) {
                            let ic_style = ic_style_val;
                            if (ic_style.flex_shrink != 0.0) {
                                ic_style.flex_shrink = 0.0;
                                td_setStylePreservingTracks(ctx, ic_tid, ic_style)?;
                            }
                        }
                    }
                }
                ic_id = ic_node.next_sibling;
            }
        }
        const cell_row_tid = ctx.taffy_tree.newWithChildren(cell_row_style, child_taffy_ids.items)?;
        child_taffy_ids.clearRetainingCapacity();
        child_taffy_ids.push(cell_row_tid)?;
    }

    // WHATWG Quirks Mode §3.7: Table cell width calculation quirk.
    // When a table cell has `width: auto` in quirks mode, contiguous runs of `<img>`
    // elements whose containing block is the cell do not wrap for min-width calculation.
    if (ctx.doc.in_quirks_mode
        && style.display == .TableCell
        && !is_vert_wm
        && style.size.width.isAuto())
    {
        td_applyQuirksTableCellImgMinWidth(ctx, box_id, &style, parent_avail_w);
    }

    // Round explicit pixel widths on table cells to whole CSS pixels to avoid sub-pixel
    // rounding drift across adjacent sticky/non-sticky table cell boundaries.
    if (style.display == .TableCell
        && style.size.width.kind == .Length
        && std.math.isFinite(style.size.width.value)
        && style.size.width.value >= 0.0)
    {
        style.size.width.value = @round(style.size.width.value);
    }

    // Apply intrinsic leaf sizing for text, generated content, list markers, and replaced elements.
    let text_measure_ctx: taffy.MeasureContext? = flat_horiz_ifc_mc;
    if (node.kind == .Text || node.kind == .GeneratedContent) {
        text_measure_ctx = td_applyTextLeafMeasurement(ctx, box_id, node)?;
    } else if (node.kind == .ListMarker) {
        text_measure_ctx = td_applyListMarkerMeasurement(ctx, box_id, node, &style)?;
    } else if (node.kind == .Replaced) {
        text_measure_ctx = td_applyReplacedMeasurement(
            ctx,
            box_id,
            node,
            &style,
            parent_avail_w,
            parent_avail_h,
            parent_is_flex,
            parent_in_grid,
            parent_flex_is_row,
            parent_align_items,
            parent_align_items_kind,
            parent_justify_items,
            has_gp && gp_val.min_width_is_auto,
            has_gp && gp_val.min_height_is_auto,
            has_gp && td_isContentIntrinsic(gp_val.width_intrinsic),
            has_gp && td_isContentIntrinsic(gp_val.height_intrinsic),
            has_gp && gp_val.width_reverted_to_ua,
            has_gp && gp_val.height_reverted_to_ua,
            parent_in_grid && (parent_grid_flags & 2) != 0,
            parent_in_grid && (parent_grid_flags & 64) != 0,
            parent_in_grid && (parent_grid_flags & 4) != 0,
            parent_in_grid && (parent_grid_flags & 8) != 0,
        )?;
    }

    if (node.style.display.isGridContainer() && child_taffy_ids.items.len == 0 && (style.grid_template_columns.len > 0 || style.grid_template_rows.len > 0)) {
        let dummy_s = taffy.Style{};
        dummy_s.position = .Absolute;
        dummy_s.size.width = taffy.Dimension.length(0.0);
        dummy_s.size.height = taffy.Dimension.length(0.0);
        const dummy_tid = ctx.taffy_tree.newLeaf(dummy_s)?;
        child_taffy_ids.push(dummy_tid)?;
    }

    if ((node.style.display == .Table || node.style.display == .InlineTable) && child_taffy_ids.items.len > 0) {
        td_applyTableVisibilityCollapse(ctx, node, child_box_ids.items)?;
        td_applyTableColWidths(ctx, node, &style, child_box_ids.items)?;
        td_applyCollapsedTableBorders(ctx, node, &style, child_box_ids.items)?;
        td_clampZeroWidthFixedTableCells(ctx, &style, child_box_ids.items)?;
    }

    if (node.style.display.isGridContainer() && child_taffy_ids.items.len > 1) {
        const eff_exp_cols: u32 = if (child_exp_col_lines > 1) child_exp_col_lines - 1 else 0;
        const eff_exp_rows: u32 = if (child_exp_row_lines > 1) child_exp_row_lines - 1 else 0;
        // CSS Grid §8.3 / §9.1: When an implicit-only grid axis (0 explicit tracks) has negative
        // implicit tracks created by in-flow items AND an abspos child referencing negative lines,
        // normalize both in-flow and abspos line indices into 1-based positive coordinates so Taffy's
        // abspos resolver maps negative lines onto the implicit tracks rather than clamping to auto.
        if (eff_exp_cols == 0) {
            let neg_cols: i32 = 0;
            let has_abs_neg_col = false;
            for (c_tid of child_taffy_ids.items) {
                if (cs := ctx.taffy_tree.style(c_tid) catch null) {
                    if (cs.position == .Absolute) {
                        if ((cs.grid_column.start.kind == .Line && cs.grid_column.start.value < 0)
                            || (cs.grid_column.end.kind == .Line && cs.grid_column.end.value < 0))
                        {
                            has_abs_neg_col = true;
                        }
                    } else if (cs.position != .Fixed) {
                        if (cs.grid_column.start.kind == .Line && cs.grid_column.start.value < -1) {
                            const need: i32 = -@as(i32, cs.grid_column.start.value) - 1;
                            if (need > neg_cols) neg_cols = need;
                        }
                        if (cs.grid_column.end.kind == .Line && cs.grid_column.end.value < -1) {
                            const need: i32 = -@as(i32, cs.grid_column.end.value) - 1;
                            if (need > neg_cols) neg_cols = need;
                        }
                    }
                }
            }
            if (neg_cols > 0 && has_abs_neg_col) {
                for (c_tid of child_taffy_ids.items) {
                    if (cs := ctx.taffy_tree.style(c_tid) catch null) {
                        let mut_cs = cs;
                        let changed = false;
                        if (mut_cs.grid_column.start.kind == .Line) {
                            const v: i32 = @as(i32, mut_cs.grid_column.start.value);
                            if (v < 0) {
                                const mapped: i32 = neg_cols + 2 + v;
                                mut_cs.grid_column.start = if (mapped >= 1) taffy.GridPlacement.line(@intCast(mapped)) else taffy.GridPlacement.auto();
                                changed = true;
                            } else if (v > 0) {
                                mut_cs.grid_column.start = taffy.GridPlacement.line(@intCast(v + neg_cols));
                                changed = true;
                            }
                        }
                        if (mut_cs.grid_column.end.kind == .Line) {
                            const v: i32 = @as(i32, mut_cs.grid_column.end.value);
                            if (v < 0) {
                                const mapped: i32 = neg_cols + 2 + v;
                                mut_cs.grid_column.end = if (mapped >= 1) taffy.GridPlacement.line(@intCast(mapped)) else taffy.GridPlacement.auto();
                                changed = true;
                            } else if (v > 0) {
                                mut_cs.grid_column.end = taffy.GridPlacement.line(@intCast(v + neg_cols));
                                changed = true;
                            }
                        }
                        if (mut_cs.position == .Absolute) {
                            if (mut_cs.grid_column.start.kind == .Line && mut_cs.grid_column.end.kind == .Span) {
                                const sv: i32 = @as(i32, mut_cs.grid_column.start.value);
                                const sp: i32 = @as(i32, mut_cs.grid_column.end.value);
                                if (sv >= 1 && sp >= 1) {
                                    mut_cs.grid_column.end = taffy.GridPlacement.line(@intCast(sv + sp));
                                    changed = true;
                                }
                            } else if (mut_cs.grid_column.start.kind == .Span && mut_cs.grid_column.end.kind == .Line) {
                                const ev: i32 = @as(i32, mut_cs.grid_column.end.value);
                                const sp: i32 = @as(i32, mut_cs.grid_column.start.value);
                                if (ev - sp >= 1 && sp >= 1) {
                                    mut_cs.grid_column.start = taffy.GridPlacement.line(@intCast(ev - sp));
                                    changed = true;
                                }
                            }
                        }
                        if (changed) {
                            td_setStylePreservingTracks(ctx, c_tid, mut_cs)?;
                        }
                    }
                }
            }
        }
        if (eff_exp_rows == 0) {
            let neg_rows: i32 = 0;
            let has_abs_neg_row = false;
            for (c_tid of child_taffy_ids.items) {
                if (cs := ctx.taffy_tree.style(c_tid) catch null) {
                    if (cs.position == .Absolute) {
                        if ((cs.grid_row.start.kind == .Line && cs.grid_row.start.value < 0)
                            || (cs.grid_row.end.kind == .Line && cs.grid_row.end.value < 0))
                        {
                            has_abs_neg_row = true;
                        }
                    } else if (cs.position != .Fixed) {
                        if (cs.grid_row.start.kind == .Line && cs.grid_row.start.value < -1) {
                            const need: i32 = -@as(i32, cs.grid_row.start.value) - 1;
                            if (need > neg_rows) neg_rows = need;
                        }
                        if (cs.grid_row.end.kind == .Line && cs.grid_row.end.value < -1) {
                            const need: i32 = -@as(i32, cs.grid_row.end.value) - 1;
                            if (need > neg_rows) neg_rows = need;
                        }
                    }
                }
            }
            if (neg_rows > 0 && has_abs_neg_row) {
                for (c_tid of child_taffy_ids.items) {
                    if (cs := ctx.taffy_tree.style(c_tid) catch null) {
                        let mut_cs = cs;
                        let changed = false;
                        if (mut_cs.grid_row.start.kind == .Line) {
                            const v: i32 = @as(i32, mut_cs.grid_row.start.value);
                            if (v < 0) {
                                const mapped: i32 = neg_rows + 2 + v;
                                mut_cs.grid_row.start = if (mapped >= 1) taffy.GridPlacement.line(@intCast(mapped)) else taffy.GridPlacement.auto();
                                changed = true;
                            } else if (v > 0) {
                                mut_cs.grid_row.start = taffy.GridPlacement.line(@intCast(v + neg_rows));
                                changed = true;
                            }
                        }
                        if (mut_cs.grid_row.end.kind == .Line) {
                            const v: i32 = @as(i32, mut_cs.grid_row.end.value);
                            if (v < 0) {
                                const mapped: i32 = neg_rows + 2 + v;
                                mut_cs.grid_row.end = if (mapped >= 1) taffy.GridPlacement.line(@intCast(mapped)) else taffy.GridPlacement.auto();
                                changed = true;
                            } else if (v > 0) {
                                mut_cs.grid_row.end = taffy.GridPlacement.line(@intCast(v + neg_rows));
                                changed = true;
                            }
                        }
                        if (mut_cs.position == .Absolute) {
                            if (mut_cs.grid_row.start.kind == .Line && mut_cs.grid_row.end.kind == .Span) {
                                const sv: i32 = @as(i32, mut_cs.grid_row.start.value);
                                const sp: i32 = @as(i32, mut_cs.grid_row.end.value);
                                if (sv >= 1 && sp >= 1) {
                                    mut_cs.grid_row.end = taffy.GridPlacement.line(@intCast(sv + sp));
                                    changed = true;
                                }
                            } else if (mut_cs.grid_row.start.kind == .Span && mut_cs.grid_row.end.kind == .Line) {
                                const ev: i32 = @as(i32, mut_cs.grid_row.end.value);
                                const sp: i32 = @as(i32, mut_cs.grid_row.start.value);
                                if (ev - sp >= 1 && sp >= 1) {
                                    mut_cs.grid_row.start = taffy.GridPlacement.line(@intCast(ev - sp));
                                    changed = true;
                                }
                            }
                        }
                        if (changed) {
                            td_setStylePreservingTracks(ctx, c_tid, mut_cs)?;
                        }
                    }
                }
            }
        }
        if (!style.grid_subgrid_columns && !style.grid_subgrid_rows) {
            td_fixGridAutoPlacementOrder(ctx, &style, child_taffy_ids.items, eff_exp_cols, eff_exp_rows)?;
        }
    }

    if (child_taffy_ids.items.len == 0
        && text_measure_ctx == null
        && node.kind != .Replaced
        && node.kind != .Text
        && node.dom_node != NULL_NODE
        && style.min_size.height.isAuto()
        && style.size.height.isAuto())
    {
        if (ce := ctx.doc.getAttribute(node.dom_node, "contenteditable")) {
            if (!std.ascii.eqlIgnoreCase(ce, "false") && !std.ascii.eqlIgnoreCase(ce, "inherit")) {
                const zero_lh = !node.style.parley_style.line_height_is_normal && node.style.parley_style.line_height_px == 0.0;
                if (!zero_lh) {
                    const p_strut = td_measureLeafText(ctx, node.dom_node, node, " ", null);
                    if (p_strut.line_count > 0 && p_strut.height > 0.0) {
                        style.min_size.height = taffy.Dimension.length(p_strut.height);
                    }
                }
            }
        }
    }

    const tid = if (child_taffy_ids.items.len == 0)
        ctx.taffy_tree.newLeaf(style)?
    else
        ctx.taffy_tree.newWithChildren(style, child_taffy_ids.items)?;

    if (child_taffy_ids.items.len == 0) {
        if (mc := text_measure_ctx) {
            ctx.taffy_tree.setNodeContext(tid, mc)?;
        }
    }

    // CSS Grid §7.2.1: Percentage track sizes in an indefinite-size grid container
    // behave as `auto` during intrinsic sizing (Pass 1), then resolve against the
    // resulting intrinsic container size during final layout (Pass 2).
    let pct_grid_resolved_w = false;
    let pct_grid_resolved_h = false;
    if (node.style.display.isGridContainer()
        && child_taffy_ids.items.len > 0
        && !(is_subgrid_cols && is_subgrid_rows))
    {
        const has_pct_cols = !is_subgrid_cols && td_tracksHavePercent(style.grid_template_columns);
        const has_pct_rows = !is_subgrid_rows && td_tracksHavePercent(style.grid_template_rows);
        const has_pct_col_gap = !is_subgrid_cols && style.gap.width.kind == .Percent;
        const has_pct_row_gap = !is_subgrid_rows && style.gap.height.kind == .Percent;
        if (has_pct_cols || has_pct_rows || has_pct_col_gap || has_pct_row_gap) {
            const is_oof_both_x = (style.position == .Absolute || style.position == .Fixed)
                && !style.inset.left.isAuto() && !style.inset.right.isAuto();
            const is_oof_both_y = (style.position == .Absolute || style.position == .Fixed)
                && !style.inset.top.isAuto() && !style.inset.bottom.isAuto();
            const w_intr_k: MoliIntrinsicKind = if (has_gp) gp_val.width_intrinsic else .None;
            const indef_w = style.size.width.isAuto()
                && !is_oof_both_x
                && (node.style.display == .InlineGrid
                    || style.float != .None
                    || td_isContentIntrinsic(w_intr_k)
                    || style.position == .Absolute
                    || style.position == .Fixed);
            const indef_h = style.size.height.isAuto()
                && cur_avail_h == null
                && !is_oof_both_y;
            const need_pct_cols = (has_pct_cols || has_pct_col_gap) && indef_w;
            const need_pct_rows = (has_pct_rows || has_pct_row_gap) && indef_h;
            if (need_pct_cols || need_pct_rows) {
                let probe_s = style;
                let probe_cols_opt: ([]taffy.TrackSizingFunction)? = null;
                defer {
                    if (pc := probe_cols_opt) {
                        unsafe { ctx.allocator.free(pc); }
                    }
                }
                let probe_rows_opt: ([]taffy.TrackSizingFunction)? = null;
                defer {
                    if (pr := probe_rows_opt) {
                        unsafe { ctx.allocator.free(pr); }
                    }
                }
                if (has_pct_cols && indef_w) {
                    const pc = td_makeAutoPercentTracks(ctx.allocator, style.grid_template_columns)?;
                    probe_cols_opt = pc;
                    probe_s.grid_template_columns = pc;
                }
                if (has_pct_col_gap && indef_w) {
                    probe_s.gap.width = taffy.LengthPercentage.length(0.0);
                }
                if (has_pct_rows && indef_h) {
                    const pr = td_makeAutoPercentTracks(ctx.allocator, style.grid_template_rows)?;
                    probe_rows_opt = pr;
                    probe_s.grid_template_rows = pr;
                }
                if (has_pct_row_gap && indef_h) {
                    probe_s.gap.height = taffy.LengthPercentage.length(0.0);
                }
                td_setStyleWithNewTracks(ctx, tid, probe_s)?;
                const TSize = taffy.Size;
                const TAvail = taffy.AvailableSpace;
                if (need_pct_cols || (need_pct_rows && td_isContentIntrinsic(w_intr_k))) {
                    const max_avail = TSize<TAvail>{
                        width: TAvail.maxContent(),
                        height: TAvail.maxContent(),
                    };
                    ctx.taffy_tree.computeLayoutWithBaselines(tid, max_avail, td_measureTaffyNodeWithBaselines, null)?;
                    const max_lay = ctx.taffy_tree.layout(tid)?;
                    const pb_w = max_lay.padding.left + max_lay.padding.right + max_lay.border.left + max_lay.border.right;
                    const max_w = @max(0.0, max_lay.size.width - pb_w);
                    let resolved_w = max_w;
                    if (w_intr_k == .MinContent) {
                        const min_avail = TSize<TAvail>{
                            width: TAvail.minContent(),
                            height: TAvail.maxContent(),
                        };
                        ctx.taffy_tree.computeLayoutWithBaselines(tid, min_avail, td_measureTaffyNodeWithBaselines, null)?;
                        const min_lay = ctx.taffy_tree.layout(tid)?;
                        resolved_w = @max(0.0, min_lay.size.width - pb_w);
                    } else if (w_intr_k != .MaxContent) {
                        const ml = style.margin.left.resolveOrZero(parent_avail_w);
                        const mr = style.margin.right.resolveOrZero(parent_avail_w);
                        const eff_avail = if (std.math.isFinite(parent_avail_w) && parent_avail_w >= 0.0)
                            @max(0.0, parent_avail_w - ml - mr - pb_w)
                        else
                            max_w;
                        if (max_w > eff_avail) {
                            const min_avail = TSize<TAvail>{
                                width: TAvail.minContent(),
                                height: TAvail.maxContent(),
                            };
                            ctx.taffy_tree.computeLayoutWithBaselines(tid, min_avail, td_measureTaffyNodeWithBaselines, null)?;
                            const min_lay = ctx.taffy_tree.layout(tid)?;
                            const min_w = @max(0.0, min_lay.size.width - pb_w);
                            resolved_w = @min(max_w, @max(min_w, eff_avail));
                        }
                    }
                    if (style.max_size.width.kind == .Length && std.math.isFinite(style.max_size.width.value)) {
                        const mx_cw = if (style.box_sizing == .BorderBox) @max(0.0, style.max_size.width.value - pb_w) else style.max_size.width.value;
                        if (resolved_w > mx_cw) resolved_w = mx_cw;
                    }
                    if (style.min_size.width.kind == .Length && std.math.isFinite(style.min_size.width.value)) {
                        const mn_cw = if (style.box_sizing == .BorderBox) @max(0.0, style.min_size.width.value - pb_w) else style.min_size.width.value;
                        if (resolved_w < mn_cw) resolved_w = mn_cw;
                    }
                    style.size.width = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (resolved_w + pb_w) else resolved_w);
                    probe_s.size.width = style.size.width;
                    pct_grid_resolved_w = true;
                }
                if (need_pct_rows) {
                    if (pct_grid_resolved_w) {
                        if (has_pct_col_gap) {
                            probe_s.gap.width = style.gap.width;
                        }
                        if (has_pct_cols) {
                            probe_s.grid_template_columns = style.grid_template_columns;
                        }
                        td_setStyleWithNewTracks(ctx, tid, probe_s)?;
                    }
                    const w_av = if (style.size.width.kind == .Length)
                        TAvail.definite(style.size.width.value)
                    else if (!indef_w && std.math.isFinite(cur_avail_w))
                        TAvail.definite(cur_avail_w)
                    else
                        TAvail.maxContent();
                    const h_avail = TSize<TAvail>{
                        width: w_av,
                        height: TAvail.maxContent(),
                    };
                    ctx.taffy_tree.computeLayoutWithBaselines(tid, h_avail, td_measureTaffyNodeWithBaselines, null)?;
                    const h_lay = ctx.taffy_tree.layout(tid)?;
                    const pb_h = h_lay.padding.top + h_lay.padding.bottom + h_lay.border.top + h_lay.border.bottom;
                    let intr_h = @max(0.0, h_lay.size.height - pb_h);
                    if (style.max_size.height.kind == .Length && std.math.isFinite(style.max_size.height.value)) {
                        const mx_ch = if (style.box_sizing == .BorderBox) @max(0.0, style.max_size.height.value - pb_h) else style.max_size.height.value;
                        if (intr_h > mx_ch) intr_h = mx_ch;
                    }
                    if (style.min_size.height.kind == .Length && std.math.isFinite(style.min_size.height.value)) {
                        const mn_ch = if (style.box_sizing == .BorderBox) @max(0.0, style.min_size.height.value - pb_h) else style.min_size.height.value;
                        if (intr_h < mn_ch) intr_h = mn_ch;
                    }
                    style.size.height = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (intr_h + pb_h) else intr_h);
                    pct_grid_resolved_h = true;
                }
                td_setStyleWithNewTracks(ctx, tid, style)?;
            }
        }

        // CSS Grid §11.7.1: Indefinite-size grid container with flexible (`fr`) tracks.
        // Taffy's `resolveFrTracks` returns early when `container_inner == null`, so we compute
        // the §11.7 used flex fraction and pass-1 container size (plus pass-2 rerun when sum_fr < 1).
        {
            const is_oof_both_x_fl = (style.position == .Absolute || style.position == .Fixed)
                && !style.inset.left.isAuto() && !style.inset.right.isAuto();
            const is_oof_both_y_fl = (style.position == .Absolute || style.position == .Fixed)
                && !style.inset.top.isAuto() && !style.inset.bottom.isAuto();
            const w_intr_fl: MoliIntrinsicKind = if (has_gp) gp_val.width_intrinsic else .None;
            const col_fl_info = if (!is_subgrid_cols) td_collectAnyFlexTracksInfo(style.grid_template_columns) else TdFlexTrackSummary{ all_flex: false, has_flex: false, count: 0, sum_fr: 0.0 };
            const row_fl_info = if (!is_subgrid_rows) td_collectAnyFlexTracksInfo(style.grid_template_rows) else TdFlexTrackSummary{ all_flex: false, has_flex: false, count: 0, sum_fr: 0.0 };
            const need_flex_cols = !pct_grid_resolved_w
                && col_fl_info.has_flex
                && col_fl_info.sum_fr > 0.0
                && style.size.width.isAuto()
                && !is_oof_both_x_fl
                && w_intr_fl != .MinContent
                && (node.style.display == .InlineGrid
                    || style.float != .None
                    || w_intr_fl == .MaxContent
                    || w_intr_fl == .FitContent
                    || style.position == .Absolute
                    || style.position == .Fixed
                    || !std.math.isFinite(cur_avail_w));
            const row_indef = style.size.height.isAuto()
                && !is_oof_both_y_fl
                && (cur_avail_h == null || (!parent_in_grid && !parent_is_flex));
            const need_flex_rows = !pct_grid_resolved_h
                && row_fl_info.has_flex
                && row_fl_info.sum_fr > 0.0
                && row_indef;
            if (need_flex_cols || need_flex_rows) {
                const TAvailFl = taffy.AvailableSpace;
                let fl_changed = false;
                if (need_flex_cols) {
                    if (td_resolveIndefiniteFlexAxis(ctx, &style, child_taffy_ids.items, false, col_fl_info.sum_fr, TAvailFl.maxContent(), cur_avail_w, parent_avail_w)?) {
                        fl_changed = true;
                    }
                }
                if (need_flex_rows) {
                    const row_w_av = if (style.size.width.kind == .Length)
                        TAvailFl.definite(style.size.width.value)
                    else if (std.math.isFinite(cur_avail_w))
                        TAvailFl.definite(cur_avail_w)
                    else
                        TAvailFl.maxContent();
                    if (td_resolveIndefiniteFlexAxis(ctx, &style, child_taffy_ids.items, true, row_fl_info.sum_fr, row_w_av, cur_avail_w, parent_avail_w)?) {
                        fl_changed = true;
                    }
                }
                if (fl_changed) {
                    td_setStyleWithNewTracks(ctx, tid, style)?;
                }
            }
        }

        // CSS Grid §7.2 / §11.8: Single `fit-content(<limit>)` tracks are delegated to `cap:taffy`.

        // CSS Sizing 4 §4.1: For a non-replaced grid container with `aspect-ratio`, definite
        // width, `height: auto`, `min-height: auto`, and `overflow-y: visible`, the automatic
        // minimum height prevents the container from shrinking below its content height.
        if (node.kind != .Replaced
            && style.aspect_ratio != null
            && style.size.height.isAuto()
            && style.min_size.height.isAuto()
            && style.overflow.y == .Visible
            && !style.size.width.isAuto()
            && !(has_gp && gp_val.contain_height))
        {
            const TSize = taffy.Size;
            const TAvail = taffy.AvailableSpace;
            let probe_ar = style;
            probe_ar.aspect_ratio = null;
            probe_ar.size.height = taffy.Dimension.auto();
            probe_ar.align_content = .Start;
            td_setStylePreservingTracks(ctx, tid, probe_ar)?;
            const w_av_ar = if (std.math.isFinite(parent_avail_w)) TAvail.definite(parent_avail_w) else TAvail.maxContent();
            ctx.taffy_tree.computeLayoutWithBaselines(tid, TSize<TAvail>{ width: w_av_ar, height: TAvail.maxContent() }, td_measureTaffyNodeWithBaselines, null)?;
            const ar_lay = ctx.taffy_tree.layout(tid)?;
            const pb_h_ar = ar_lay.padding.top + ar_lay.padding.bottom + ar_lay.border.top + ar_lay.border.bottom;
            const content_min_h = @max(0.0, ar_lay.size.height - pb_h_ar);
            if (content_min_h > 0.0 && std.math.isFinite(content_min_h)) {
                style.min_size.height = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (content_min_h + pb_h_ar) else content_min_h);
            }
            td_setStylePreservingTracks(ctx, tid, style)?;
        }
    }

    if (has_gp && !is_non_replaced_inline && node.kind != .Replaced && !(is_subgrid_cols && is_subgrid_rows)) {
        let intr_gp = gp_val;
        if (pct_grid_resolved_w || pct_gap_resolved_w) {
            intr_gp.width_intrinsic = .None;
        }
        if (pct_grid_resolved_h || pct_gap_resolved_h) {
            intr_gp.height_intrinsic = .None;
        }
        const is_shrink_w_cs = (node.style.display == .InlineBlock || node.style.display == .InlineFlex || node.style.display == .InlineGrid || node.style.display == .InlineTable || style.float != .None || style.position == .Absolute || style.position == .Fixed);
        td_applyIntrinsicSizing(ctx, tid, &style, intr_gp, cur_avail_w, parent_avail_h, parent_is_flex, parent_flex_is_row, is_shrink_w_cs)?;
        if (is_subgrid_cols || is_subgrid_rows) {
            const clear_w = if (cur_grid_is_vert_subgrid) is_subgrid_rows else is_subgrid_cols;
            const clear_h = if (cur_grid_is_vert_subgrid) is_subgrid_cols else is_subgrid_rows;
            if (clear_w) {
                style.size.width = taffy.Dimension.auto();
                style.min_size.width = taffy.Dimension.auto();
                style.max_size.width = taffy.Dimension.auto();
            }
            if (clear_h) {
                style.size.height = taffy.Dimension.auto();
                style.min_size.height = taffy.Dimension.auto();
                style.max_size.height = taffy.Dimension.auto();
            }
            td_setStylePreservingTracks(ctx, tid, style)?;
        }
    }

    // CSS Grid §10.1 / CSS Align 3: General two-pass resolution for percentage gaps on auto-sized
    // grid containers whose tracks are not all fixed lengths (e.g. `grid: auto auto / auto auto; float: left;`).
    if (node.style.display.isGridContainer() && has_gp && child_taffy_ids.items.len > 0 && !(is_subgrid_cols || is_subgrid_rows)) {
        const need_probe_cg = (gp_val.column_gap_pct >= 0.0 || (gp_val.column_gap_calc.has_calc && gp_val.column_gap_calc.pct_ratio != 0.0))
            && style.size.width.isAuto()
            && (node.style.display == .InlineGrid || style.float != .None);
        const need_probe_rg = (gp_val.row_gap_pct >= 0.0 || (gp_val.row_gap_calc.has_calc && gp_val.row_gap_calc.pct_ratio != 0.0))
            && style.size.height.isAuto();
        if (need_probe_cg || need_probe_rg) {
            let probe_s = style;
            if (need_probe_cg) {
                const base_cg = if (gp_val.column_gap_calc.has_calc) @max(0.0, gp_val.column_gap_calc.px) else 0.0;
                probe_s.gap.width = taffy.LengthPercentage.length(base_cg);
            } else if (style.size.width.kind == .Length
                && (gp_val.column_gap_pct >= 0.0 || (gp_val.column_gap_calc.has_calc && gp_val.column_gap_calc.pct_ratio != 0.0)))
            {
                const probe_pb_w = if (style.box_sizing == .BorderBox)
                    (style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                        + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w))
                else
                    0.0;
                const probe_cw = @max(0.0, style.size.width.value - probe_pb_w);
                const resolved_cg = if (gp_val.column_gap_calc.has_calc)
                    gp_val.column_gap_calc.resolve(probe_cw)
                else
                    probe_cw * (gp_val.column_gap_pct / 100.0);
                probe_s.gap.width = taffy.LengthPercentage.length(if (resolved_cg > 0.0) resolved_cg else 0.0);
            }
            if (need_probe_rg) {
                const base_rg = if (gp_val.row_gap_calc.has_calc) @max(0.0, gp_val.row_gap_calc.px) else 0.0;
                probe_s.gap.height = taffy.LengthPercentage.length(base_rg);
            }
            td_setStylePreservingTracks(ctx, tid, probe_s)?;
            const TSize = taffy.Size;
            const TAvail = taffy.AvailableSpace;
            const probe_avail = TSize<TAvail>{
                width: if (need_probe_cg) TAvail.maxContent()
                    else if (style.size.width.kind == .Length) TAvail.definite(style.size.width.value)
                    else if (std.math.isFinite(parent_avail_w)) TAvail.definite(parent_avail_w)
                    else TAvail.maxContent(),
                height: TAvail.maxContent(),
            };
            ctx.taffy_tree.computeLayoutWithBaselines(tid, probe_avail, td_measureTaffyNodeWithBaselines, null)?;
            const probe_lay = ctx.taffy_tree.layout(tid)?;
            const pad_bdr_w = probe_lay.padding.left + probe_lay.padding.right + probe_lay.border.left + probe_lay.border.right;
            const pad_bdr_h = probe_lay.padding.top + probe_lay.padding.bottom + probe_lay.border.top + probe_lay.border.bottom;
            const intr_w = @max(0.0, probe_lay.size.width - pad_bdr_w);
            const intr_h = @max(0.0, probe_lay.size.height - pad_bdr_h);
            if (need_probe_cg) {
                const final_cg = if (gp_val.column_gap_calc.has_calc)
                    gp_val.column_gap_calc.resolve(intr_w)
                else
                    intr_w * (gp_val.column_gap_pct / 100.0);
                style.gap.width = taffy.LengthPercentage.length(if (final_cg > 0.0) final_cg else 0.0);
                style.size.width = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (intr_w + pad_bdr_w) else intr_w);
            }
            if (need_probe_rg) {
                const final_rg = if (gp_val.row_gap_calc.has_calc)
                    gp_val.row_gap_calc.resolve(intr_h)
                else
                    intr_h * (gp_val.row_gap_pct / 100.0);
                style.gap.height = taffy.LengthPercentage.length(if (final_rg > 0.0) final_rg else 0.0);
                style.size.height = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (intr_h + pad_bdr_h) else intr_h);
            }
            td_setStylePreservingTracks(ctx, tid, style)?;
        }
    }
    const is_atomic_inline = (node.style.display == .InlineBlock
        || node.style.display == .InlineFlex
        || node.style.display == .InlineGrid
        || node.style.display == .InlineTable);
    let is_non_stretched_col_flex_item = false;
    if (is_ifc_wrap_block && parent_is_flex && !parent_flex_is_row && style.position != .Absolute && style.position != .Fixed) {
        const eff_stretch_w = ((style.align_self == .Stretch)
            || (style.align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch)))
            && !style.margin.left.isAuto()
            && !style.margin.right.isAuto();
        if (!eff_stretch_w) {
            is_non_stretched_col_flex_item = true;
        }
    }
    const is_floated_ifc_wrap = is_ifc_wrap_block
        && style.float != .None
        && style.position != .Absolute
        && style.position != .Fixed;
    const has_w_intr = has_gp && (td_isContentIntrinsic(gp_val.width_intrinsic) || gp_val.width_intrinsic == .Stretch);
    if ((is_atomic_inline || is_non_stretched_col_flex_item || is_floated_ifc_wrap) && style.size.width.isAuto() && !has_w_intr) {
        if (has_gp && gp_val.contain_width && style.aspect_ratio == null) {
            style.size.width = taffy.Dimension.length(0.0);
            if (!parent_is_flex && style.min_size.width.isAuto()) {
                style.min_size.width = taffy.Dimension.length(0.0);
                style.flex_shrink = 0.0;
            }
            td_setStylePreservingTracks(ctx, tid, style)?;
        } else {
            const TAvail = taffy.AvailableSpace;
            let probe_style = style;
            if (probe_style.display == .Grid && td_hasAutoRepeatTrack(probe_style.grid_template_columns)) {
                if (probe_style.min_size.width.kind == .Percent && std.math.isFinite(parent_avail_w)) {
                    probe_style.min_size.width = taffy.Dimension.length(@max(0.0, probe_style.min_size.width.value * parent_avail_w));
                }
            }
            const min_sz = td_measureContentSize(ctx, tid, &probe_style, TAvail.minContent(), TAvail.maxContent(), true, false)?;
            const max_sz = td_measureContentSize(ctx, tid, &probe_style, TAvail.maxContent(), TAvail.maxContent(), true, false)?;
            const inset_w: f32 = if (style.box_sizing == .ContentBox)
                (style.padding.left.resolveOrZero(cur_avail_w) + style.padding.right.resolveOrZero(cur_avail_w)
                    + style.border.left.resolveOrZero(cur_avail_w) + style.border.right.resolveOrZero(cur_avail_w))
            else
                0.0;
            const min_w = @max(0.0, min_sz[0] - inset_w);
            const max_w = @max(0.0, max_sz[0] - inset_w);
            const ml = style.margin.left.resolveOrZero(parent_avail_w);
            const mr = style.margin.right.resolveOrZero(parent_avail_w);
            const eff_avail = if (std.math.isFinite(parent_avail_w) && parent_avail_w >= 0.0)
                @max(0.0, parent_avail_w - ml - mr - inset_w)
            else
                max_w;
            const fit_w = @min(max_w, @max(min_w, eff_avail));
            style.size.width = taffy.Dimension.length(fit_w);
            if (!parent_is_flex && style.min_size.width.isAuto()) {
                style.min_size.width = taffy.Dimension.length(0.0);
                style.flex_shrink = 0.0;
            }
            td_setStylePreservingTracks(ctx, tid, style)?;
        }
    }

    // CSS Inline Layout / Firefox bug 1881671: When a block inside a grid container is lowered
    // to a wrapping flex row (`is_ifc_wrap_block`) with a shrink-to-fit inline-size (e.g.
    // `justify-items: start`), a trailing negative `margin-inline-end` on an inline child shrinks
    // the item's max-content size (and thus the item box), while in CSS Inline Layout the line
    // still wraps when the glyph box itself overflows that shrunken box. Clear the negative
    // trailing margin on the flex child so flex line-wrapping sees the glyph edge, and apply the
    // negative delta to the item's computed fit-content width.
    if (is_ifc_wrap_block
        && !is_vert_wm
        && parent_in_grid
        && parent_grid_cols <= 1
        && style.display == .Flex
        && style.flex_direction == .Row
        && style.flex_wrap == .Wrap
        && style.direction != .Rtl
        && style.size.width.isAuto()
        && !has_w_intr
        && style.position != .Absolute
        && style.position != .Fixed
        && child_box_ids.items.len >= 2
        && child_taffy_ids.items.len >= child_box_ids.items.len)
    {
        const eff_stretch_w = ((style.justify_self == .Stretch)
            || (style.justify_self == .Auto && (parent_justify_items == .Normal || parent_justify_items == .Auto || parent_justify_items == .Stretch)))
            && !style.margin.left.isAuto()
            && !style.margin.right.isAuto();
        if (!eff_stretch_w) {
            const tid_offset = child_taffy_ids.items.len - child_box_ids.items.len;
            let trail_idx = child_box_ids.items.len;
            let neg_end: f32 = 0.0;
            let neg_tid: u32 = NULL_TAFFY_NODE;
            let neg_style = taffy.Style{};
            while (trail_idx > 0) {
                trail_idx -= 1;
                const tb_id = child_box_ids.items[trail_idx];
                if (tb_id == NULL_BOX_ID || @as(usize, tb_id) >= ctx.box_tree.nodes.items.len) continue;
                const t_node = &ctx.box_tree.nodes.items[@as(usize, tb_id)];
                if (t_node.style.out_of_flow) continue;
                if (t_node.kind == .Text && td_isWhitespaceOnly(t_node.text_slice) && td_nodeIsCollapsibleWs(ctx, t_node)) continue;
                if (t_node.kind == .Inline && t_node.style.display == .Inline) {
                    const candidate_tid = child_taffy_ids.items[tid_offset + trail_idx];
                    if (ts := ctx.taffy_tree.style(candidate_tid) catch null) {
                        if (ts.margin.right.kind == .Length && ts.margin.right.value < 0.0) {
                            neg_end = -ts.margin.right.value;
                            neg_tid = candidate_tid;
                            neg_style = ts;
                        }
                    }
                }
                break;
            }
            if (neg_end > 0.0 && neg_tid != NULL_TAFFY_NODE) {
                neg_style.margin.right = taffy.LengthPercentageAuto.length(0.0);
                td_setStylePreservingTracks(ctx, neg_tid, neg_style)?;
                const TAvail = taffy.AvailableSpace;
                const min_sz = td_measureContentSize(ctx, tid, &style, TAvail.minContent(), TAvail.maxContent(), true, false)?;
                const max_sz = td_measureContentSize(ctx, tid, &style, TAvail.maxContent(), TAvail.maxContent(), true, false)?;
                const inset_w: f32 = if (style.box_sizing == .ContentBox)
                    (style.padding.left.resolveOrZero(cur_avail_w) + style.padding.right.resolveOrZero(cur_avail_w)
                        + style.border.left.resolveOrZero(cur_avail_w) + style.border.right.resolveOrZero(cur_avail_w))
                else
                    0.0;
                const min_w = @max(0.0, min_sz[0] - inset_w);
                const max_w = @max(0.0, max_sz[0] - inset_w);
                const max_w_adj = @max(min_w, max_w - neg_end);
                const ml = style.margin.left.resolveOrZero(parent_avail_w);
                const mr = style.margin.right.resolveOrZero(parent_avail_w);
                const eff_avail = if (std.math.isFinite(parent_avail_w) && parent_avail_w >= 0.0)
                    @max(0.0, parent_avail_w - ml - mr - inset_w)
                else
                    max_w_adj;
                const fit_w = @min(max_w_adj, @max(min_w, eff_avail));
                style.size.width = taffy.Dimension.length(fit_w);
                if (style.min_size.width.isAuto()) {
                    style.min_size.width = taffy.Dimension.length(0.0);
                }
                td_setStylePreservingTracks(ctx, tid, style)?;
            }
        }
    }
    const has_h_intr = has_gp && (td_isContentIntrinsic(gp_val.height_intrinsic) || gp_val.height_intrinsic == .Stretch);
    if (is_ifc_wrap_vert_block
        && is_vert_wm
        && parent_in_grid
        && parent_grid_rows <= 1
        && style.display == .Flex
        && style.flex_direction == .Column
        && style.flex_wrap == .Wrap
        && style.size.height.isAuto()
        && !has_h_intr
        && style.position != .Absolute
        && style.position != .Fixed
        && child_box_ids.items.len >= 2
        && child_taffy_ids.items.len >= child_box_ids.items.len)
    {
        const eff_stretch_h = ((style.justify_self == .Stretch)
            || (style.justify_self == .Auto && (parent_justify_items == .Normal || parent_justify_items == .Auto || parent_justify_items == .Stretch)))
            && !style.margin.top.isAuto()
            && !style.margin.bottom.isAuto();
        if (!eff_stretch_h) {
            const tid_offset = child_taffy_ids.items.len - child_box_ids.items.len;
            let trail_idx = child_box_ids.items.len;
            let neg_end: f32 = 0.0;
            let neg_tid: u32 = NULL_TAFFY_NODE;
            let neg_style = taffy.Style{};
            while (trail_idx > 0) {
                trail_idx -= 1;
                const tb_id = child_box_ids.items[trail_idx];
                if (tb_id == NULL_BOX_ID || @as(usize, tb_id) >= ctx.box_tree.nodes.items.len) continue;
                const t_node = &ctx.box_tree.nodes.items[@as(usize, tb_id)];
                if (t_node.style.out_of_flow) continue;
                if (t_node.kind == .Text && td_isWhitespaceOnly(t_node.text_slice) && td_nodeIsCollapsibleWs(ctx, t_node)) continue;
                if (t_node.kind == .Inline && t_node.style.display == .Inline) {
                    const candidate_tid = child_taffy_ids.items[tid_offset + trail_idx];
                    if (ts := ctx.taffy_tree.style(candidate_tid) catch null) {
                        if (ts.margin.bottom.kind == .Length && ts.margin.bottom.value < 0.0) {
                            neg_end = -ts.margin.bottom.value;
                            neg_tid = candidate_tid;
                            neg_style = ts;
                        }
                    }
                }
                break;
            }
            if (neg_end > 0.0 && neg_tid != NULL_TAFFY_NODE) {
                neg_style.margin.bottom = taffy.LengthPercentageAuto.length(0.0);
                td_setStylePreservingTracks(ctx, neg_tid, neg_style)?;
                const TAvail = taffy.AvailableSpace;
                const min_sz = td_measureContentSize(ctx, tid, &style, TAvail.maxContent(), TAvail.minContent(), false, true)?;
                const max_sz = td_measureContentSize(ctx, tid, &style, TAvail.maxContent(), TAvail.maxContent(), false, true)?;
                const inset_h: f32 = if (style.box_sizing == .ContentBox)
                    (style.padding.top.resolveOrZero(cur_avail_w) + style.padding.bottom.resolveOrZero(cur_avail_w)
                        + style.border.top.resolveOrZero(cur_avail_w) + style.border.bottom.resolveOrZero(cur_avail_w))
                else
                    0.0;
                const min_h = @max(0.0, min_sz[1] - inset_h);
                const max_h = @max(0.0, max_sz[1] - inset_h);
                const max_h_adj = @max(min_h, max_h - neg_end);
                const mt = style.margin.top.resolveOrZero(parent_avail_w);
                const mb = style.margin.bottom.resolveOrZero(parent_avail_w);
                let eff_avail = max_h_adj;
                if (ph := parent_avail_h) {
                    if (std.math.isFinite(ph) && ph >= 0.0) {
                        eff_avail = @max(0.0, ph - mt - mb - inset_h);
                    }
                }
                const fit_h = @min(max_h_adj, @max(min_h, eff_avail));
                style.size.height = taffy.Dimension.length(fit_h);
                if (style.min_size.height.isAuto()) {
                    style.min_size.height = taffy.Dimension.length(0.0);
                }
                td_setStylePreservingTracks(ctx, tid, style)?;
            }
        }
    }

    if (cpct := cleared_pct_val) {
        if (parent_stretched_box_id != NULL_BOX_ID) {
            ctx.cleared_pct_heights.push(ClearedPctHeight{
                tid: tid,
                pct: cpct,
                stretched_box_id: parent_stretched_box_id,
                is_max_height: false,
                replaced_auto_width: node.kind == .Replaced && orig_width_was_auto,
                aspect_ratio: style.aspect_ratio,
            })?;
        }
    }
    if (mpct := cleared_max_pct_val) {
        if (parent_stretched_box_id != NULL_BOX_ID) {
            ctx.cleared_pct_heights.push(ClearedPctHeight{
                tid: tid,
                pct: mpct,
                stretched_box_id: parent_stretched_box_id,
                is_max_height: true,
            })?;
        }
    }
    if (has_grid_pct_rec) {
        grid_pct_rec.tid = tid;
        ctx.grid_pct_items.push(grid_pct_rec)?;
    }
    if (is_grid_baseline_item && node.parent != NULL_BOX_ID) {
        ctx.grid_baseline_items.push(GridBaselineItemRecord{
            grid_box_id: node.parent,
            item_box_id: box_id,
            item_tid: tid,
            is_last_baseline: is_grid_last_baseline,
            is_row_axis: false,
        })?;
    }
    if (is_grid_justify_baseline_item && node.parent != NULL_BOX_ID) {
        ctx.grid_baseline_items.push(GridBaselineItemRecord{
            grid_box_id: node.parent,
            item_box_id: box_id,
            item_tid: tid,
            is_last_baseline: is_grid_justify_last_baseline,
            is_row_axis: true,
        })?;
    }
    if (is_grid_content_baseline_item && node.parent != NULL_BOX_ID) {
        ctx.grid_baseline_items.push(GridBaselineItemRecord{
            grid_box_id: node.parent,
            item_box_id: box_id,
            item_tid: tid,
            is_last_baseline: is_grid_content_last_baseline,
            is_row_axis: is_grid_content_row_axis,
            is_content_baseline: true,
        })?;
    }

    ctx.box_to_taffy.items[@as(usize, box_id)] = tid;
    ctx.stats.taffy_nodes += 1;
    return tid;
}

fn td_boxSubtreeHasPureLtrText(ctx: *const TaffyDriverCtx, box_id: u32, depth: u32, found_ltr: *bool): bool {
    if (box_id == NULL_BOX_ID || @as(usize, box_id) >= ctx.box_tree.nodes.items.len || depth > 32) return true;
    const bnode = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    if (bnode.style.out_of_flow || bnode.style.taffy_style.float != .None) return true;
    if (bnode.kind == .Text) {
        let i: usize = 0;
        while (i < bnode.text_slice.len) : (i += 1) {
            const ch = bnode.text_slice[i];
            if (ch >= 0x80) return false;
            if ((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z')) {
                found_ltr.* = true;
            }
        }
        return true;
    }
    if (bnode.style.display == .Inline && bnode.kind != .Replaced) {
        let cid = bnode.first_child;
        let guard: u32 = 0;
        while (cid != NULL_BOX_ID && guard < 1024) : (guard += 1) {
            if (!td_boxSubtreeHasPureLtrText(ctx, cid, depth + 1, found_ltr)) return false;
            cid = ctx.box_tree.nodes.items[@as(usize, cid)].next_sibling;
        }
    }
    return true;
}

fn td_ifcSliceHasPureLtrText(ctx: *const TaffyDriverCtx, box_ids: []const u32): bool {
    let found_ltr = false;
    let i: usize = 0;
    while (i < box_ids.len) : (i += 1) {
        const bid = box_ids[i];
        if (bid == NULL_BOX_ID) continue;
        if (!td_boxSubtreeHasPureLtrText(ctx, bid, 0, &found_ltr)) return false;
    }
    return found_ltr;
}

fn td_resolveKnownIfcChildOuterWidth(ctx: *const TaffyDriverCtx, c_tid: taffy.NodeId, cb_w: f32): f32? {
    const cs = ctx.taffy_tree.style(c_tid) catch return null;
    if (cs.position == .Absolute || cs.position == .Fixed) return 0.0;
    let w: f32 = 0.0;
    if (w_val := cs.size.width.resolve(cb_w)) {
        w = w_val;
    } else {
        return null;
    }
    if (!std.math.isFinite(w) || w < 0.0) return null;
    const ml = cs.margin.left.resolveOrZero(cb_w);
    const mr = cs.margin.right.resolveOrZero(cb_w);
    const pb: f32 = if (cs.box_sizing == .ContentBox)
        (cs.padding.left.resolveOrZero(cb_w) + cs.padding.right.resolveOrZero(cb_w)
            + cs.border.left.resolveOrZero(cb_w) + cs.border.right.resolveOrZero(cb_w))
    else
        0.0;
    return @max(0.0, w + ml + mr + pb);
}

fn td_hasPrecedingMatchingFloat(ctx: *const TaffyDriverCtx, parent_bid: u32, cur_bid: u32, clear_kind: taffy.Clear): bool {
    if (parent_bid == NULL_BOX_ID || @as(usize, parent_bid) >= ctx.box_tree.nodes.items.len) return false;
    const pnode = &ctx.box_tree.nodes.items[@as(usize, parent_bid)];
    let sid = pnode.first_child;
    let guard: u32 = 0;
    while (sid != NULL_BOX_ID && sid != cur_bid && @as(usize, sid) < ctx.box_tree.nodes.items.len && guard < 4096) : (guard += 1) {
        const snode = &ctx.box_tree.nodes.items[@as(usize, sid)];
        const fl = snode.style.taffy_style.float;
        if (fl != .None) {
            if (clear_kind == .Both || (clear_kind == .Left && fl == .Left) || (clear_kind == .Right && fl == .Right)) {
                return true;
            }
        }
        sid = snode.next_sibling;
    }
    return false;
}

fn td_ifcRowJustifyContent(ta: stylo.TextAlignKind, is_rtl: bool, flex_is_rtl: bool): taffy.JustifyContent? {
    if (ta == .Center) return .Center;
    const phys_right = (ta == .Right) || ((ta == .Start || ta == .Justify) && is_rtl) || (ta == .End && !is_rtl);
    if (flex_is_rtl) {
        return if (phys_right) .FlexStart else .FlexEnd;
    }
    if (phys_right) return .FlexEnd;
    return null;
}
