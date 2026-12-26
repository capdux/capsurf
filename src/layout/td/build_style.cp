// src/layout/td/build_style.cp
// Intrinsic sizing, pseudo leaves, alignment/vertical-align, and `td_prepareNodeTaffyStyle`.

import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { NodeId, NULL_NODE } from "../../dom/dom.cp";
import { BoxNode, NULL_BOX_ID } from "../box_builder.cp";
import { TextMeasureResult } from "../inline_text.cp";
import {
    NULL_TAFFY_NODE,
    MoliIntrinsicKind,
    MoliAlignKind,
    MoliContentAlignKind,
    MoliGridItemPlacement,
    GridPctItemRecord,
    PseudoTextMeasureEntry,
    CalcSizeContribEntry,
    TaffyDriverCtx,
    td_eqlIgnoreCaseAscii,
    td_trimAscii,
    td_parseUintAttr,
    td_getComputedValues,
    td_isWhitespaceOnly,
    td_measureLeafText,
    td_nodeIsCollapsibleWs,
    td_nodeHasBeforeContent,
    td_nodeHasAfterContent,
    td_getNodeWritingMode,
    td_toTaffyWritingMode,
    td_measureTaffyNodeWithBaselines,
    td_setStylePreservingTracks,
    td_setStyleWithNewTracks,
    TdCalcSizeBasis,
    td_calcSizeHasIntrinsicBasis,
    td_calcSizeNeedsAutoFitContrib,
    td_evalCalcSize,
} from "./ctx_measure.cp";
import {
    td_resolveDefiniteTrackSize,
    td_tracksHaveFlexible,
    td_makeIntrinsicFlexTracks,
    td_gridItemSpansFlexWithAutoMin,
    td_hasAutoRepeatTrack,
    td_resolveNamedPlacementWithAreaLines,
    td_isPureAreaIdent,
    td_injectGridTemplateTracks,
    td_countStaticTrackList,
    td_resolveSubtreeAvailWidth,
    td_resolveSubtreeAvailHeight,
    td_resolveOverflowNamedPlacement,
    td_resolveOverflowNamedSpan,
    td_resolveSubgridSpanInParent,
} from "./grid.cp";

pub fn td_isContentIntrinsic(k: MoliIntrinsicKind): bool {
    return k == .MinContent || k == .MaxContent || k == .FitContent;
}

fn td_hasIntrinsicSizing(gp: MoliGridItemPlacement): bool {
    return td_isContentIntrinsic(gp.width_intrinsic)
        || td_isContentIntrinsic(gp.height_intrinsic)
        || td_isContentIntrinsic(gp.min_width_intrinsic)
        || td_isContentIntrinsic(gp.min_height_intrinsic)
        || td_isContentIntrinsic(gp.max_width_intrinsic)
        || td_isContentIntrinsic(gp.max_height_intrinsic)
        || gp.flex_basis_intrinsic != .None
        || gp.width_calc_size.len > 0
        || gp.height_calc_size.len > 0
        || gp.min_width_calc_size.len > 0
        || gp.max_width_calc_size.len > 0
        || gp.min_height_calc_size.len > 0
        || gp.max_height_calc_size.len > 0
        || gp.flex_basis_calc_size.len > 0;
}

pub fn td_measureContentSize(
    ctx: *TaffyDriverCtx,
    tid: taffy.NodeId,
    base_style: *const taffy.Style,
    w_avail: taffy.AvailableSpace,
    h_avail: taffy.AvailableSpace,
    clear_w_constraints: bool,
    clear_h_constraints: bool,
): [2]f32! {
    let meas_style = base_style.*;
    if (clear_w_constraints) {
        meas_style.size.width = taffy.Dimension.auto();
        if (!(base_style.display == .Grid && td_hasAutoRepeatTrack(base_style.grid_template_columns))) {
            meas_style.min_size.width = taffy.Dimension.auto();
        }
        meas_style.max_size.width = taffy.Dimension.auto();
        meas_style.inset.left = taffy.LengthPercentageAuto.auto();
        meas_style.inset.right = taffy.LengthPercentageAuto.auto();
    }
    if (clear_h_constraints) {
        meas_style.size.height = taffy.Dimension.auto();
        if (!(base_style.display == .Grid && td_hasAutoRepeatTrack(base_style.grid_template_rows))) {
            meas_style.min_size.height = taffy.Dimension.auto();
        }
        meas_style.max_size.height = taffy.Dimension.auto();
        meas_style.inset.top = taffy.LengthPercentageAuto.auto();
        meas_style.inset.bottom = taffy.LengthPercentageAuto.auto();
    }
    let intr_flex_cols_opt: ([]taffy.TrackSizingFunction)? = null;
    defer {
        if (ifc := intr_flex_cols_opt) {
            unsafe { ctx.allocator.free(ifc); }
        }
    }
    if (clear_w_constraints
        && meas_style.display == .Grid
        && meas_style.grid_template_columns.len > 0
        && (w_avail.isMinContent() || w_avail.isMaxContent())
        && td_tracksHaveFlexible(meas_style.grid_template_columns))
    {
        if (ifc := td_makeIntrinsicFlexTracks(ctx.allocator, meas_style.grid_template_columns, w_avail.isMinContent())) {
            intr_flex_cols_opt = ifc;
            meas_style.grid_template_columns = ifc;
            td_setStyleWithNewTracks(ctx, tid, meas_style)?;
        } else {
            td_setStylePreservingTracks(ctx, tid, meas_style)?;
        }
    } else {
        td_setStylePreservingTracks(ctx, tid, meas_style)?;
    }
    // Temporarily substitute min/max contributions of direct children using calc-size(auto|fit-content, ...)
    let saved_cs_count: usize = 0;
    let saved_cs_tids: [8]taffy.NodeId = std.mem.zeroes([8]taffy.NodeId);
    let saved_cs_styles: [8]taffy.Style = [taffy.Style{}; 8];
    if (clear_w_constraints && (w_avail.isMinContent() || w_avail.isMaxContent()) && ctx.calc_size_contribs.items.len > 0) {
        const n_ch_cs = ctx.taffy_tree.childCount(tid);
        let ci_cs: usize = 0;
        while (ci_cs < n_ch_cs && saved_cs_count < 8) : (ci_cs += 1) {
            const c_tid = ctx.taffy_tree.children(tid)[ci_cs];
            for (ent of ctx.calc_size_contribs.items) {
                if (ent.tid == c_tid) {
                    if (orig_cs := ctx.taffy_tree.style(c_tid) catch null) {
                        saved_cs_tids[saved_cs_count] = c_tid;
                        saved_cs_styles[saved_cs_count] = orig_cs;
                        saved_cs_count += 1;
                        let tmp_cs = orig_cs;
                        tmp_cs.size.width = taffy.Dimension.length(if (w_avail.isMinContent()) ent.min_w else ent.max_w);
                        td_setStylePreservingTracks(ctx, c_tid, tmp_cs)?;
                    }
                    break;
                }
            }
        }
    }
    if (clear_w_constraints && w_avail.isMinContent() && meas_style.display == .Grid) {
        const n_ch_g = ctx.taffy_tree.childCount(tid);
        let ci_g: usize = 0;
        while (ci_g < n_ch_g && saved_cs_count < 8) : (ci_g += 1) {
            const c_tid = ctx.taffy_tree.children(tid)[ci_g];
            let already_saved = false;
            let si_g: usize = 0;
            while (si_g < saved_cs_count) : (si_g += 1) {
                if (saved_cs_tids[si_g] == c_tid) {
                    already_saved = true;
                    break;
                }
            }
            if (already_saved) continue;
            const c_style = ctx.taffy_tree.style(c_tid) catch continue;
            if (!c_style.position.isOutOfFlow()
                && c_style.display != .None
                && c_style.size.width.isAuto()
                && c_style.min_size.width.kind == .Length
                && base_style.grid_template_columns.len >= 2
                && td_tracksHaveFlexible(base_style.grid_template_columns)
                && td_gridItemSpansFlexWithAutoMin(base_style.grid_template_columns, c_style.grid_column.start, c_style.grid_column.end))
            {
                saved_cs_tids[saved_cs_count] = c_tid;
                saved_cs_styles[saved_cs_count] = c_style;
                saved_cs_count += 1;
                let tmp_c = c_style;
                tmp_c.size.width = c_style.min_size.width;
                td_setStylePreservingTracks(ctx, c_tid, tmp_c)?;
                continue;
            }
            if (!c_style.position.isOutOfFlow()
                && c_style.display == .Flex
                && (c_style.flex_direction == .Row || c_style.flex_direction == .RowReverse)
                && c_style.flex_wrap != .NoWrap
                && c_style.size.width.isAuto())
            {
                const n_gc = ctx.taffy_tree.childCount(c_tid);
                if (n_gc > 0) {
                    let max_gc_w: f32 = 0.0;
                    const TSizeG = taffy.Size;
                    const TAvailG = taffy.AvailableSpace;
                    const gc_avail = TSizeG<TAvailG>{ width: TAvailG.minContent(), height: h_avail };
                    let gci: usize = 0;
                    while (gci < n_gc) : (gci += 1) {
                        const gcid = ctx.taffy_tree.children(c_tid)[gci];
                        const gc_style = ctx.taffy_tree.style(gcid) catch continue;
                        if (gc_style.position.isOutOfFlow() || gc_style.display == .None) continue;
                        ctx.taffy_tree.computeLayoutWithBaselines(gcid, gc_avail, td_measureTaffyNodeWithBaselines, null) catch continue;
                        const gc_lay = ctx.taffy_tree.layout(gcid) catch continue;
                        const gc_outer_w = gc_lay.size.width + gc_style.margin.left.resolveOrZero(0.0) + gc_style.margin.right.resolveOrZero(0.0);
                        if (gc_outer_w > max_gc_w) max_gc_w = gc_outer_w;
                    }
                    const c_pb_w = c_style.padding.left.resolveOrZero(0.0) + c_style.padding.right.resolveOrZero(0.0)
                        + c_style.border.left.resolveOrZero(0.0) + c_style.border.right.resolveOrZero(0.0);
                    saved_cs_tids[saved_cs_count] = c_tid;
                    saved_cs_styles[saved_cs_count] = c_style;
                    saved_cs_count += 1;
                    let tmp_c = c_style;
                    const c_min_w_val = if (c_style.box_sizing == .BorderBox) (max_gc_w + c_pb_w) else max_gc_w;
                    tmp_c.size.width = taffy.Dimension.length(c_min_w_val);
                    tmp_c.min_size.width = taffy.Dimension.length(c_min_w_val);
                    td_setStylePreservingTracks(ctx, c_tid, tmp_c)?;
                }
            }
        }
    }
    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;
    const avail = TSize<TAvail>{ width: w_avail, height: h_avail };
    ctx.taffy_tree.computeLayoutWithBaselines(tid, avail, td_measureTaffyNodeWithBaselines, null)?;
    const lay = ctx.taffy_tree.layout(tid)?;
    let ri_cs: usize = 0;
    while (ri_cs < saved_cs_count) : (ri_cs += 1) {
        td_setStylePreservingTracks(ctx, saved_cs_tids[ri_cs], saved_cs_styles[ri_cs])?;
    }
    if (intr_flex_cols_opt != null) {
        td_setStyleWithNewTracks(ctx, tid, base_style.*)?;
    }
    if (w_avail.isMinContent()
        && meas_style.display == .Flex
        && (meas_style.flex_direction == .Row || meas_style.flex_direction == .RowReverse)
        && meas_style.flex_wrap != .NoWrap)
    {
        const n_children = ctx.taffy_tree.childCount(tid);
        if (n_children > 0) {
            let max_child_w: f32 = 0.0;
            const child_avail = TSize<TAvail>{ width: TAvail.minContent(), height: h_avail };
            let ci: usize = 0;
            while (ci < n_children) : (ci += 1) {
                const cid = ctx.taffy_tree.children(tid)[ci];
                const c_style = ctx.taffy_tree.style(cid) catch continue;
                if (c_style.position.isOutOfFlow() || c_style.display == .None) {
                    continue;
                }
                ctx.taffy_tree.computeLayoutWithBaselines(cid, child_avail, td_measureTaffyNodeWithBaselines, null)?;
                const c_lay = ctx.taffy_tree.layout(cid)?;
                const c_ml = c_style.margin.left.resolveOrZero(0.0);
                const c_mr = c_style.margin.right.resolveOrZero(0.0);
                const c_outer_w = c_lay.size.width + c_ml + c_mr;
                if (c_outer_w > max_child_w) {
                    max_child_w = c_outer_w;
                }
            }
            const pb_w = meas_style.padding.left.resolveOrZero(0.0) + meas_style.padding.right.resolveOrZero(0.0)
                + meas_style.border.left.resolveOrZero(0.0) + meas_style.border.right.resolveOrZero(0.0);
            const flex_min_res: [2]f32 = [max_child_w + pb_w, lay.size.height];
            return flex_min_res;
        }
    }
    if (h_avail.isMinContent()
        && meas_style.display == .Flex
        && (meas_style.flex_direction == .Column || meas_style.flex_direction == .ColumnReverse)
        && meas_style.flex_wrap != .NoWrap)
    {
        const n_children = ctx.taffy_tree.childCount(tid);
        if (n_children > 0) {
            let max_child_h: f32 = 0.0;
            const child_avail = TSize<TAvail>{ width: w_avail, height: TAvail.minContent() };
            let ci: usize = 0;
            while (ci < n_children) : (ci += 1) {
                const cid = ctx.taffy_tree.children(tid)[ci];
                const c_style = ctx.taffy_tree.style(cid) catch continue;
                if (c_style.position.isOutOfFlow() || c_style.display == .None) {
                    continue;
                }
                ctx.taffy_tree.computeLayoutWithBaselines(cid, child_avail, td_measureTaffyNodeWithBaselines, null)?;
                const c_lay = ctx.taffy_tree.layout(cid)?;
                const c_mt = c_style.margin.top.resolveOrZero(0.0);
                const c_mb = c_style.margin.bottom.resolveOrZero(0.0);
                const c_outer_h = c_lay.size.height + c_mt + c_mb;
                if (c_outer_h > max_child_h) {
                    max_child_h = c_outer_h;
                }
            }
            const pb_h = meas_style.padding.top.resolveOrZero(0.0) + meas_style.padding.bottom.resolveOrZero(0.0)
                + meas_style.border.top.resolveOrZero(0.0) + meas_style.border.bottom.resolveOrZero(0.0);
            const flex_min_res_v: [2]f32 = [lay.size.width, max_child_h + pb_h];
            return flex_min_res_v;
        }
    }
    const res: [2]f32 = [lay.size.width, lay.size.height];
    return res;
}

pub fn td_applyIntrinsicSizing(
    ctx: *TaffyDriverCtx,
    tid: taffy.NodeId,
    style: *taffy.Style,
    gp: MoliGridItemPlacement,
    avail_w: f32,
    parent_avail_h: f32?,
    parent_is_flex: bool,
    parent_flex_is_row: bool,
    is_shrink_w: bool,
)! {
    if (!td_hasIntrinsicSizing(gp)) {
        return;
    }
    const is_col_flow = (style.grid_auto_flow == .Column || style.grid_auto_flow == .ColumnDense);
    if ((style.grid_subgrid_rows && is_col_flow) || (style.grid_subgrid_columns && !is_col_flow)) {
        return;
    }
    const TAvail = taffy.AvailableSpace;
    let changed = false;

    const has_w_calc_size = gp.width_calc_size.len > 0 || gp.min_width_calc_size.len > 0 || gp.max_width_calc_size.len > 0;
    const has_row_fb_intr = parent_is_flex && parent_flex_is_row && (gp.flex_basis_calc_size.len > 0 || gp.flex_basis_intrinsic != .None);
    const has_w_intr = td_isContentIntrinsic(gp.width_intrinsic)
        || td_isContentIntrinsic(gp.min_width_intrinsic)
        || td_isContentIntrinsic(gp.max_width_intrinsic)
        || has_w_calc_size
        || has_row_fb_intr;
    if (has_w_intr) {
        let min_w: f32 = 0.0;
        let max_w: f32 = 0.0;
        let fit_w: f32 = 0.0;
        const inset_w: f32 = if (style.box_sizing == .ContentBox)
            (style.padding.left.resolveOrZero(avail_w) + style.padding.right.resolveOrZero(avail_w)
                + style.border.left.resolveOrZero(avail_w) + style.border.right.resolveOrZero(avail_w))
        else
            0.0;
        const ml = style.margin.left.resolveOrZero(avail_w);
        const mr = style.margin.right.resolveOrZero(avail_w);
        const eff_avail_w = if (std.math.isFinite(avail_w) && avail_w > 0.0)
            @max(0.0, avail_w - ml - mr - inset_w)
        else
            0.0;
        if (!(gp.contain_width && style.aspect_ratio == null)) {
            const min_sz = td_measureContentSize(ctx, tid, style, TAvail.minContent(), TAvail.maxContent(), true, false)?;
            const max_sz = td_measureContentSize(ctx, tid, style, TAvail.maxContent(), TAvail.maxContent(), true, false)?;
            min_w = @max(0.0, min_sz[0] - inset_w);
            max_w = @max(0.0, max_sz[0] - inset_w);
            const eff_avail = if (std.math.isFinite(avail_w) && avail_w > 0.0)
                eff_avail_w
            else
                max_w;
            fit_w = @min(max_w, @max(min_w, eff_avail));
        }

        if (gp.width_intrinsic == .MinContent) { style.size.width = taffy.Dimension.length(min_w); changed = true; }
        else if (gp.width_intrinsic == .MaxContent) { style.size.width = taffy.Dimension.length(max_w); changed = true; }
        else if (gp.width_intrinsic == .FitContent) { style.size.width = taffy.Dimension.length(fit_w); changed = true; }

        if (gp.min_width_intrinsic == .MinContent) { style.min_size.width = taffy.Dimension.length(min_w); changed = true; }
        else if (gp.min_width_intrinsic == .MaxContent) { style.min_size.width = taffy.Dimension.length(max_w); changed = true; }
        else if (gp.min_width_intrinsic == .FitContent) { style.min_size.width = taffy.Dimension.length(fit_w); changed = true; }

        if (gp.max_width_intrinsic == .MinContent) { style.max_size.width = taffy.Dimension.length(min_w); changed = true; }
        else if (gp.max_width_intrinsic == .MaxContent) { style.max_size.width = taffy.Dimension.length(max_w); changed = true; }
        else if (gp.max_width_intrinsic == .FitContent) { style.max_size.width = taffy.Dimension.length(fit_w); changed = true; }

        const w_pct_def = std.math.isFinite(avail_w) && avail_w > 0.0;
        const w_auto_px: f32 = if (parent_is_flex && parent_flex_is_row)
            max_w
        else if (is_shrink_w)
            fit_w
        else if (w_pct_def)
            eff_avail_w
        else
            fit_w;
        const w_basis = TdCalcSizeBasis{
            auto_px: w_auto_px,
            min_px: min_w,
            max_px: max_w,
            fit_px: fit_w,
            stretch_px: if (w_pct_def) eff_avail_w else max_w,
            content_px: max_w,
            pct_base: if (w_pct_def) avail_w else 0.0,
            pct_definite: w_pct_def,
            font_px: gp.calc_size_font_px,
            root_font_px: gp.calc_size_root_font_px,
        };
        if (gp.width_calc_size.len > 0) {
            if (wv := td_evalCalcSize(gp.width_calc_size, w_basis, 0)) {
                style.size.width = taffy.Dimension.length(wv);
                changed = true;
                if (td_calcSizeNeedsAutoFitContrib(gp.width_calc_size, 0)) {
                    let min_b = w_basis;
                    min_b.auto_px = min_w;
                    min_b.fit_px = min_w;
                    let max_b = w_basis;
                    max_b.auto_px = max_w;
                    max_b.fit_px = max_w;
                    const mc = td_evalCalcSize(gp.width_calc_size, min_b, 0) ?? wv;
                    const xc = td_evalCalcSize(gp.width_calc_size, max_b, 0) ?? wv;
                    ctx.calc_size_contribs.push(CalcSizeContribEntry{ tid: tid, min_w: mc, max_w: xc }) catch {};
                }
            }
        }
        if (gp.min_width_calc_size.len > 0) {
            if (mwv := td_evalCalcSize(gp.min_width_calc_size, w_basis, 0)) {
                style.min_size.width = taffy.Dimension.length(mwv);
                changed = true;
            }
        }
        if (gp.max_width_calc_size.len > 0) {
            if (xwv := td_evalCalcSize(gp.max_width_calc_size, w_basis, 0)) {
                style.max_size.width = taffy.Dimension.length(xwv);
                changed = true;
            }
        }
        if (has_row_fb_intr) {
            if (gp.flex_basis_calc_size.len > 0) {
                let fb_basis = w_basis;
                if (style.size.width.kind == .Length) {
                    fb_basis.auto_px = style.size.width.value;
                } else if (style.size.width.kind == .Percent && w_pct_def) {
                    fb_basis.auto_px = style.size.width.value * avail_w;
                } else {
                    fb_basis.auto_px = max_w;
                }
                if (fbv := td_evalCalcSize(gp.flex_basis_calc_size, fb_basis, 0)) {
                    style.flex_basis = taffy.Dimension.length(fbv);
                    changed = true;
                }
            } else if (gp.flex_basis_intrinsic == .MinContent) {
                style.flex_basis = taffy.Dimension.length(min_w);
                changed = true;
            } else if (gp.flex_basis_intrinsic == .MaxContent || gp.flex_basis_intrinsic == .Content) {
                style.flex_basis = taffy.Dimension.length(max_w);
                changed = true;
            } else if (gp.flex_basis_intrinsic == .FitContent) {
                style.flex_basis = taffy.Dimension.length(fit_w);
                changed = true;
            } else if (gp.flex_basis_intrinsic == .Stretch) {
                style.flex_basis = taffy.Dimension.length(if (w_pct_def) eff_avail_w else max_w);
                changed = true;
            }
        }
    }

    const has_h_calc_size = gp.height_calc_size.len > 0 || gp.min_height_calc_size.len > 0 || gp.max_height_calc_size.len > 0;
    const has_col_fb_intr = parent_is_flex && !parent_flex_is_row && (gp.flex_basis_calc_size.len > 0 || gp.flex_basis_intrinsic != .None);
    const has_h_intr = td_isContentIntrinsic(gp.height_intrinsic)
        || td_isContentIntrinsic(gp.min_height_intrinsic)
        || td_isContentIntrinsic(gp.max_height_intrinsic)
        || has_h_calc_size
        || has_col_fb_intr;
    if (has_h_intr) {
        let content_h: f32 = 0.0;
        const inset_h: f32 = if (style.box_sizing == .ContentBox)
            (style.padding.top.resolveOrZero(avail_w) + style.padding.bottom.resolveOrZero(avail_w)
                + style.border.top.resolveOrZero(avail_w) + style.border.bottom.resolveOrZero(avail_w))
        else
            0.0;
        if (!(gp.contain_height && style.aspect_ratio == null)) {
            const w_avail = if (style.size.width.kind == .Length)
                TAvail.definite(style.size.width.value)
            else if (std.math.isFinite(avail_w) && avail_w > 0.0)
                TAvail.definite(avail_w)
            else
                TAvail.maxContent();
            const h_sz = td_measureContentSize(ctx, tid, style, w_avail, TAvail.maxContent(), false, true)?;
            content_h = @max(0.0, h_sz[1] - inset_h);
        }

        if (td_isContentIntrinsic(gp.height_intrinsic)) { style.size.height = taffy.Dimension.length(content_h); changed = true; }
        if (td_isContentIntrinsic(gp.min_height_intrinsic)) { style.min_size.height = taffy.Dimension.length(content_h); changed = true; }
        if (td_isContentIntrinsic(gp.max_height_intrinsic)) { style.max_size.height = taffy.Dimension.length(content_h); changed = true; }

        let h_pct_def = false;
        let h_pct_base: f32 = 0.0;
        if (ph := parent_avail_h) {
            if (std.math.isFinite(ph)) {
                h_pct_def = true;
                h_pct_base = ph;
            }
        }
        const mt = style.margin.top.resolveOrZero(avail_w);
        const mb = style.margin.bottom.resolveOrZero(avail_w);
        const h_stretch = if (h_pct_def) @max(0.0, h_pct_base - mt - mb - inset_h) else content_h;
        const h_basis = TdCalcSizeBasis{
            auto_px: content_h,
            min_px: content_h,
            max_px: content_h,
            fit_px: content_h,
            stretch_px: h_stretch,
            content_px: content_h,
            pct_base: h_pct_base,
            pct_definite: h_pct_def,
            font_px: gp.calc_size_font_px,
            root_font_px: gp.calc_size_root_font_px,
        };
        if (gp.height_calc_size.len > 0) {
            if (hv := td_evalCalcSize(gp.height_calc_size, h_basis, 0)) {
                style.size.height = taffy.Dimension.length(hv);
                changed = true;
                // CSS Values 5: calc-size() with an intrinsic basis is indefinite for percentage children.
                if (td_calcSizeHasIntrinsicBasis(gp.height_calc_size, 0)) {
                    const n_ch_h = ctx.taffy_tree.childCount(tid);
                    let ci_h: usize = 0;
                    while (ci_h < n_ch_h) : (ci_h += 1) {
                        const c_tid = ctx.taffy_tree.children(tid)[ci_h];
                        if (cst := ctx.taffy_tree.style(c_tid) catch null) {
                            if (cst.size.height.kind == .Percent && cst.position != .Absolute && cst.position != .Fixed) {
                                let mut_cst = cst;
                                mut_cst.size.height = taffy.Dimension.auto();
                                td_setStylePreservingTracks(ctx, c_tid, mut_cst)?;
                            }
                        }
                    }
                }
            }
        }
        if (gp.min_height_calc_size.len > 0) {
            if (mhv := td_evalCalcSize(gp.min_height_calc_size, h_basis, 0)) {
                style.min_size.height = taffy.Dimension.length(mhv);
                changed = true;
            }
        }
        if (gp.max_height_calc_size.len > 0) {
            if (xhv := td_evalCalcSize(gp.max_height_calc_size, h_basis, 0)) {
                style.max_size.height = taffy.Dimension.length(xhv);
                changed = true;
            }
        }
        if (has_col_fb_intr) {
            if (gp.flex_basis_calc_size.len > 0) {
                let fb_basis = h_basis;
                if (style.size.height.kind == .Length) {
                    fb_basis.auto_px = style.size.height.value;
                } else if (style.size.height.kind == .Percent && h_pct_def) {
                    fb_basis.auto_px = style.size.height.value * h_pct_base;
                } else {
                    fb_basis.auto_px = content_h;
                }
                if (fbv := td_evalCalcSize(gp.flex_basis_calc_size, fb_basis, 0)) {
                    style.flex_basis = taffy.Dimension.length(fbv);
                    changed = true;
                }
            } else if (gp.flex_basis_intrinsic == .MinContent || gp.flex_basis_intrinsic == .MaxContent || gp.flex_basis_intrinsic == .FitContent || gp.flex_basis_intrinsic == .Content) {
                style.flex_basis = taffy.Dimension.length(content_h);
                changed = true;
            } else if (gp.flex_basis_intrinsic == .Stretch) {
                style.flex_basis = taffy.Dimension.length(h_stretch);
                changed = true;
            }
        }
    }

    if (changed) {
        td_setStylePreservingTracks(ctx, tid, style.*)?;
    }
}

pub fn td_createPseudoGridItemLeaf(
    ctx: *TaffyDriverCtx,
    grid_area_raw: []const u8,
): taffy.NodeId! {
    let leaf_style = taffy.Style{};
    leaf_style.display = .Block;
    if (grid_area_raw.len > 0) {
        leaf_style.grid_area = grid_area_raw;
    }
    const tid = ctx.taffy_tree.newLeaf(leaf_style)?;
    ctx.stats.taffy_nodes += 1;
    return tid;
}

pub fn td_createPseudoTextLeaf(
    ctx: *TaffyDriverCtx,
    node: *const BoxNode,
    text: []const u8,
    avail_w: f32,
): taffy.NodeId! {
    let leaf_style = taffy.Style{};
    leaf_style.display = .Block;
    let max_w_opt: f32? = null;
    if (std.math.isFinite(avail_w) && avail_w > 0.0) {
        max_w_opt = avail_w;
    }
    const owner_dom = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
    const measured: TextMeasureResult = td_measureLeafText(ctx, owner_dom, node, text, max_w_opt);
    ctx.stats.inline_runs += 1;
    const w = if (measured.width > 0.0) measured.width else 0.0;
    const h = if (measured.height > 0.0) measured.height else 0.0;
    leaf_style.size.width = taffy.Dimension.length(w);
    leaf_style.size.height = taffy.Dimension.length(h);
    const tid = ctx.taffy_tree.newLeaf(leaf_style)?;
    if (measured.line_count > 0) {
        const entry_idx = ctx.pseudo_text_entries.items.len;
        ctx.pseudo_text_entries.push(PseudoTextMeasureEntry{
            width: w,
            height: h,
            first_baseline: measured.first_baseline,
            last_baseline: measured.last_baseline,
        })?;
        ctx.taffy_tree.setNodeContext(tid, taffy.MeasureContext{
            user_data: unsafe { @intFromPtr(ctx) },
            tag: @as(u32, @intCast(entry_idx)),
            flags: 2,
        })?;
    }
    ctx.stats.taffy_nodes += 1;
    return tid;
}

fn td_resolveAlignItems(k: MoliAlignKind, container_is_rtl: bool, is_justify: bool): taffy.AlignItems? {
    switch (k) {
        .Auto, .Normal => return null,
        .Stretch => return .Stretch,
        .Start, .SelfStart => return .Start,
        .End, .SelfEnd => return .End,
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .Baseline => return .Baseline,
        .LastBaseline => return .LastBaseline,
        .Left => return if (!is_justify) .Start else if (container_is_rtl) .End else .Start,
        .Right => return if (!is_justify) .Start else if (container_is_rtl) .Start else .End,
    }
}

fn td_resolveAlignSelf(
    k: MoliAlignKind,
    container_justify_items: MoliAlignKind,
    container_is_rtl: bool,
    item_is_rtl: bool,
    is_justify: bool,
    is_abspos: bool,
): taffy.AlignSelf {
    switch (k) {
        .Auto => {
            if (is_justify && (container_justify_items == .SelfStart || container_justify_items == .SelfEnd)) {
                const same_dir = (item_is_rtl == container_is_rtl);
                if (container_justify_items == .SelfStart) {
                    return if (same_dir) .Start else .End;
                }
                return if (same_dir) .End else .Start;
            }
            return .Auto;
        },
        .Normal => return if (is_abspos) .Start else .Auto,
        .Stretch => return .Stretch,
        .Start => return .Start,
        .End => return .End,
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .Baseline => return .Baseline,
        .LastBaseline => return .LastBaseline,
        .Left => return if (!is_justify) .Start else if (container_is_rtl) .End else .Start,
        .Right => return if (!is_justify) .Start else if (container_is_rtl) .Start else .End,
        .SelfStart => return if (!is_justify || item_is_rtl == container_is_rtl) .Start else .End,
        .SelfEnd => return if (!is_justify || item_is_rtl == container_is_rtl) .End else .Start,
    }
}

fn td_resolveContentAlign(k: MoliContentAlignKind, container_is_rtl: bool): taffy.AlignContent? {
    switch (k) {
        .Normal => return null,
        .Stretch => return .Stretch,
        .Start => return .Start,
        .End => return .End,
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .SpaceBetween => return .SpaceBetween,
        .SpaceAround => return .SpaceAround,
        .SpaceEvenly => return .SpaceEvenly,
        .Left => return if (container_is_rtl) .End else .Start,
        .Right => return if (container_is_rtl) .Start else .End,
        .SelfStart => return .Start,
        .SelfEnd => return .End,
        .Baseline => return .Baseline,
        .LastBaseline => return .LastBaseline,
    }
}

fn td_resolveJustifyContent(k: MoliContentAlignKind, container_is_rtl: bool): taffy.JustifyContent? {
    switch (k) {
        .Normal => return null,
        .Stretch => return .Stretch,
        .Start => return .Start,
        .End => return .End,
        .FlexStart => return .FlexStart,
        .FlexEnd => return .FlexEnd,
        .Center => return .Center,
        .SpaceBetween => return .SpaceBetween,
        .SpaceAround => return .SpaceAround,
        .SpaceEvenly => return .SpaceEvenly,
        .Left => return if (container_is_rtl) .End else .Start,
        .Right => return if (container_is_rtl) .Start else .End,
        .SelfStart => return .Start,
        .SelfEnd => return .End,
        .Baseline => return .Start,
        .LastBaseline => return .End,
    }
}

/// Applies CSS2.1 §10.8.1 `vertical-align` baseline shifts (`Length`/`Percent`/`Super`/`Sub`/`Middle`)
/// to inline-level children of a baseline-aligned IFC flex row by adjusting their Taffy vertical margins
/// (so line box ascent/descent expand accurately) and recording `box_va_shift` for extraction.
fn td_inlineHasVisibleInFlowContent(ctx: *const TaffyDriverCtx, node: *const BoxNode, depth: u32): bool {
    if (depth > 64) return false;
    if (td_nodeHasBeforeContent(ctx, node) || td_nodeHasAfterContent(ctx, node)) {
        return true;
    }
    let cid = node.first_child;
    let guard: u32 = 0;
    while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len && guard < 4096) : (guard += 1) {
        const cn = &ctx.box_tree.nodes.items[@as(usize, cid)];
        if (!cn.style.out_of_flow) {
            if (cn.kind == .Text || cn.kind == .GeneratedContent) {
                const c_tid = ctx.box_to_taffy.items[@as(usize, cid)];
                if (c_tid != NULL_TAFFY_NODE && ctx.taffy_tree.nodeContext(c_tid) != null) {
                    return true;
                }
            } else if (cn.style.display == .Inline && cn.kind != .Replaced) {
                if (td_inlineHasVisibleInFlowContent(ctx, cn, depth + 1)) {
                    return true;
                }
            } else {
                return true;
            }
        }
        cid = cn.next_sibling;
    }
    return false;
}

pub fn td_inlineHasVisibleInlineFlowChild(ctx: *const TaffyDriverCtx, node: *const BoxNode, depth: u32): bool {
    if (depth > 64) return false;
    if (td_nodeHasBeforeContent(ctx, node) || td_nodeHasAfterContent(ctx, node)) {
        return true;
    }
    let cid = node.first_child;
    let guard: u32 = 0;
    while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len && guard < 4096) : (guard += 1) {
        const cn = &ctx.box_tree.nodes.items[@as(usize, cid)];
        if (!cn.style.out_of_flow) {
            if (cn.kind == .Text || cn.kind == .GeneratedContent) {
                const c_tid = ctx.box_to_taffy.items[@as(usize, cid)];
                if (c_tid != NULL_TAFFY_NODE && ctx.taffy_tree.nodeContext(c_tid) != null) {
                    return true;
                }
            } else if (cn.style.display == .Inline && cn.kind != .Replaced) {
                if (td_inlineHasVisibleInlineFlowChild(ctx, cn, depth + 1)) {
                    return true;
                }
            } else if (cn.style.display.isInlineLevel() || cn.kind == .Replaced) {
                return true;
            }
        }
        cid = cn.next_sibling;
    }
    return false;
}

pub fn td_applyIfcChildVerticalAlign(
    ctx: *TaffyDriverCtx,
    parent_node: *const BoxNode,
    parent_avail_w: f32,
    parent_has_auto_h: bool,
    child_box_ids: []const u32,
    child_taffy_ids: []const taffy.NodeId,
)! {
    const parent_dom_va = if (parent_node.dom_node != NULL_NODE) parent_node.dom_node else parent_node.owner_dom_node;
    const parent_wm_va = td_getNodeWritingMode(ctx, parent_dom_va);
    const parent_is_vert_va = (parent_wm_va == .VerticalLr || parent_wm_va == .VerticalRl);
    const parent_font_sz: f32 = if (parent_node.style.font_size > 0.0) parent_node.style.font_size else 16.0;
    let parent_x_ratio: f32 = 0.50;
    if (parent_node.dom_node != NULL_NODE) {
        const pgp_idx: usize = @as(usize, parent_node.dom_node);
        if (pgp_idx < ctx.grid_placements.len) {
            parent_x_ratio = ctx.grid_placements[pgp_idx].x_height_ratio;
        }
    }
    const parent_x_height: f32 = parent_font_sz * parent_x_ratio;

    let ci: usize = 0;
    while (ci < child_box_ids.len && ci < child_taffy_ids.len) : (ci += 1) {
        const cb_id = child_box_ids[ci];
        if (cb_id == NULL_BOX_ID || @as(usize, cb_id) >= ctx.box_tree.nodes.items.len) continue;
        const c_node = &ctx.box_tree.nodes.items[@as(usize, cb_id)];
        if (c_node.style.out_of_flow) continue;
        if (c_node.kind == .Text || c_node.kind == .GeneratedContent) {
            // `td_measureTaffyNodeWithBaselines` already returns `first_baseline_y = measured.first_baseline`
            // (and `last_baseline_y`), which `cap:taffy` `store.cp:1029` forwards as `y_origin + by` and
            // `block.cp:1220` / `flexbox.cp` consume natively for baseline alignment.
            // Applying the legacy `mt - descent; mb + descent` margin shift and `box_va_shift = -descent`
            // here double-applies the descent offset.
            continue;
        }
        if (c_node.kind == .Replaced && td_eqlIgnoreCaseAscii(c_node.tag_name, "br")) continue;
        const c_dom = if (c_node.dom_node != NULL_NODE) c_node.dom_node else c_node.owner_dom_node;
        const is_anon_inline_table = (c_node.dom_node == NULL_NODE
            && c_node.style.display == .InlineTable
            && c_node.kind == .Table);
        if (c_node.dom_node == NULL_NODE && !is_anon_inline_table) continue;
        const cv_opt = if (c_node.dom_node != NULL_NODE) td_getComputedValues(ctx.styles, c_node.dom_node) else null;
        if (cv_opt != null || is_anon_inline_table) {
            let va_kind: stylo.VerticalAlignKind = .Baseline;
            let va_px: f32 = 0.0;
            if (cv := cv_opt) {
                va_kind = cv.text_extra.vertical_align;
                va_px = cv.text_extra.vertical_align_px;
            }
            const c_tid = child_taffy_ids[ci];
            if (va_kind == .Baseline) {
                const is_inline_container = (c_node.style.display == .Inline
                    && c_node.kind != .Replaced
                    && td_inlineHasVisibleInFlowContent(ctx, c_node, 0));
                let is_inline_block_single_text = false;
                if (c_node.style.display == .InlineBlock
                    && c_node.kind != .Replaced
                    && c_node.first_child != NULL_BOX_ID)
                {
                    const c_wm_ib = td_getNodeWritingMode(ctx, c_dom);
                    if (c_wm_ib != .VerticalLr && c_wm_ib != .VerticalRl) {
                        let ib_cur_id = c_node.first_child;
                        let ib_depth: u32 = 0;
                        while (ib_cur_id != NULL_BOX_ID && @as(usize, ib_cur_id) < ctx.box_tree.nodes.items.len && ib_depth < 8) : (ib_depth += 1) {
                            let ib_single_id: u32 = NULL_BOX_ID;
                            let ib_inflow_cnt: usize = 0;
                            let ib_cid = ib_cur_id;
                            let ib_guard: u32 = 0;
                            while (ib_cid != NULL_BOX_ID && @as(usize, ib_cid) < ctx.box_tree.nodes.items.len && ib_guard < 64) : (ib_guard += 1) {
                                const ib_cn = &ctx.box_tree.nodes.items[@as(usize, ib_cid)];
                                if (ib_cn.kind == .ListMarker && ib_cn.style.out_of_flow) {
                                    ib_cid = ib_cn.next_sibling;
                                    continue;
                                }
                                ib_inflow_cnt += 1;
                                if (ib_inflow_cnt == 1) {
                                    ib_single_id = ib_cid;
                                } else {
                                    break;
                                }
                                ib_cid = ib_cn.next_sibling;
                            }
                            if (ib_inflow_cnt != 1 || ib_single_id == NULL_BOX_ID) break;
                            const fc = &ctx.box_tree.nodes.items[@as(usize, ib_single_id)];
                            if (fc.kind == .Text
                                && fc.text_slice.len > 0
                                && (!td_isWhitespaceOnly(fc.text_slice) || !td_nodeIsCollapsibleWs(ctx, fc)))
                            {
                                is_inline_block_single_text = true;
                                break;
                            }
                            if (!c_node.establishes_ifc
                                && fc.kind != .Replaced
                                && fc.kind != .Table
                                && (fc.style.display == .Block || fc.style.display == .ListItem || fc.style.display == .FlowRoot)
                                && fc.first_child != NULL_BOX_ID)
                            {
                                ib_cur_id = fc.first_child;
                                continue;
                            }
                            break;
                        }
                    }
                }
                const is_inline_table = (c_node.style.display == .InlineTable && c_node.kind == .Table);
                if (is_inline_container || is_inline_block_single_text || is_inline_table) {
                    if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                        const ib_ok = !is_inline_block_single_text
                            || (c_style_val.overflow.y == .Visible && c_style_val.size.height.isAuto());
                        if ((c_style_val.display == .Block || is_inline_table) && ib_ok) {
                            const p_strut = td_measureLeafText(ctx, c_dom, c_node, " ", null);
                            if (p_strut.line_count > 0 && p_strut.height > p_strut.first_baseline && p_strut.first_baseline >= 0.0) {
                                // Taffy's `compute_block_layout` already computes `first_baseline` from the
                                // first in-flow text leaf (excluding bottom padding/border), so only add
                                // `pb_bottom` for non-Block inline-tables whose baseline falls back to border-box height.
                                const pb_bottom: f32 = if (is_inline_table && c_style_val.display != .Block)
                                    (c_style_val.padding.bottom.resolveOrZero(parent_avail_w)
                                        + c_style_val.border.bottom.resolveOrZero(parent_avail_w))
                                else
                                    0.0;
                                const descent = (p_strut.height - p_strut.first_baseline) + pb_bottom;
                                if (descent > 0.0 && std.math.isFinite(descent)) {
                                    // `computeLayoutWithBaselines` now natively propagates `first_baseline_y`
                                    // through `.Block` containers (`store.cp` -> `block.cp`), so applying the
                                    // legacy `mt - descent; mb + descent` margin shift to `inline-block` or
                                    // single-text `inline` `.Block` nodes double-shifts the baseline by `descent`
                                    // (turning `0.8 * em` into `0.6 * em`). Only `inline-table` still lacks
                                    // native `first_baseline_y` propagation in `table.cp`.
                                    if (is_inline_table) {
                                        let c_style = c_style_val;
                                        const mt = c_style.margin.top.resolveOrZero(parent_avail_w);
                                        const mb = c_style.margin.bottom.resolveOrZero(parent_avail_w);
                                        c_style.margin.top = taffy.LengthPercentageAuto.length(mt - descent);
                                        c_style.margin.bottom = taffy.LengthPercentageAuto.length(mb + descent);
                                        td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                                        if (@as(usize, cb_id) < ctx.box_va_shift.items.len) {
                                            ctx.box_va_shift.items[@as(usize, cb_id)] = 0.0 - descent;
                                        }
                                    }
                                    if (@as(usize, cb_id) < ctx.box_baseline.items.len && ctx.box_baseline.items[@as(usize, cb_id)] < 0.0) {
                                        const pt_top = c_style_val.padding.top.resolveOrZero(parent_avail_w)
                                            + c_style_val.border.top.resolveOrZero(parent_avail_w);
                                        ctx.box_baseline.items[@as(usize, cb_id)] = pt_top + p_strut.first_baseline;
                                    }
                                }
                            }
                        }
                    }
                }
                // CSS Writing Modes 3 §4.2 / CSS Box Alignment 3 §9.3:
                // An orthogonal vertical `inline-block` inside a horizontal IFC has no horizontal
                // baseline; its baseline is synthesized from its border-box under edge (`height`,
                // including bottom padding & border). Setting `overflow.y = .Clip` (non-scroll,
                // layout-only in Taffy) makes `flexbox.cp` synthesize `height` rather than
                // propagating the inner child's box height without bottom padding/border.
                if (!parent_is_vert_va
                    && c_node.style.display == .InlineBlock
                    && c_node.kind != .Replaced)
                {
                    const c_wm_ortho = td_getNodeWritingMode(ctx, c_dom);
                    if (c_wm_ortho == .VerticalLr || c_wm_ortho == .VerticalRl) {
                        if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                            if (c_style_val.overflow.y == .Visible) {
                                let c_style = c_style_val;
                                c_style.overflow.y = .Clip;
                                td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                            }
                        }
                    }
                }
                // CSS 2.1 §10.8.1: In a horizontal IFC, a non-empty `inline-block` with
                // `vertical-align: baseline` and non-suppressed baseline aligns by its last line box.
                // Guard with `parent_has_auto_h`: in Taffy Flexbox, `align_self = .LastBaseline`
                // aligns toward the cross-end (bottom) of the flex line, which would push
                // `inline-block` children to the bottom of a definite-height IFC container.
                if (!parent_is_vert_va
                    && parent_has_auto_h
                    && c_node.style.display == .InlineBlock
                    && c_node.kind != .Replaced
                    && c_node.first_child != NULL_BOX_ID
                    && c_node.style.overflow_x == .Visible
                    && c_node.style.overflow_y == .Visible)
                {
                    if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                        if (!c_style_val.contain.suppressesBaseline() && c_style_val.align_self == .Auto) {
                            let c_style = c_style_val;
                            c_style.align_self = .LastBaseline;
                            td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                        }
                    }
                }
                continue;
            }
            if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                let c_style = c_style_val;
                if (va_kind == .Top) {
                    c_style.align_self = if (parent_is_vert_va) .FlexEnd else .FlexStart;
                    td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                    continue;
                }
                if (va_kind == .Bottom) {
                    c_style.align_self = if (parent_is_vert_va) .FlexStart else .FlexEnd;
                    td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                    continue;
                }
                let shift: f32 = 0.0;
                const c_font_sz: f32 = if (c_node.style.font_size > 0.0) c_node.style.font_size else 16.0;
                if (va_kind == .Length) {
                    shift = va_px;
                } else if (va_kind == .Super) {
                    shift = c_font_sz * 0.3835;
                } else if (va_kind == .Sub) {
                    shift = 0.0 - c_font_sz * 0.25;
                } else if (va_kind == .Middle) {
                    let outer_h: f32 = 0.0;
                    if (c_style.size.height.kind == .Length) {
                        outer_h = c_style.size.height.value;
                        if (c_style.box_sizing == .ContentBox) {
                            outer_h += c_style.padding.top.resolveOrZero(parent_avail_w)
                                + c_style.padding.bottom.resolveOrZero(parent_avail_w)
                                + c_style.border.top.resolveOrZero(parent_avail_w)
                                + c_style.border.bottom.resolveOrZero(parent_avail_w);
                        }
                    }
                    let item_bl: f32 = outer_h;
                    if (c_node.kind != .Replaced && @as(usize, cb_id) < ctx.box_baseline.items.len) {
                        const bl = ctx.box_baseline.items[@as(usize, cb_id)];
                        if (bl >= 0.0) item_bl = bl;
                    }
                    shift = (0.5 * parent_x_height + 0.5 * outer_h) - item_bl;
                }
                if (shift != 0.0 && std.math.isFinite(shift)) {
                    const mt = c_style.margin.top.resolveOrZero(parent_avail_w);
                    const mb = c_style.margin.bottom.resolveOrZero(parent_avail_w);
                    c_style.margin.top = taffy.LengthPercentageAuto.length(mt + shift);
                    c_style.margin.bottom = taffy.LengthPercentageAuto.length(mb - shift);
                    td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                    if (@as(usize, cb_id) < ctx.box_va_shift.items.len) {
                        ctx.box_va_shift.items[@as(usize, cb_id)] = shift;
                    }
                }
            }
        }
    }
}

// ============================================================================
// CSS Grid Level 2: Subgrid Placement Helpers (retained)
// ============================================================================

/// Prepared Taffy style and inherited subtree state produced by `td_prepareNodeTaffyStyle`
/// for the child-assembly phase of `td_buildTaffySubtree`.
pub struct TdPreparedNodeStyle {
    style: taffy.Style,
    is_non_replaced_inline: bool = false,
    before_text: []const u8 = "",
    after_text: []const u8 = "",
    has_before_pseudo: bool = false,
    has_after_pseudo: bool = false,
    before_display: stylo.DisplayKind = .Inline,
    after_display: stylo.DisplayKind = .Inline,
    has_gp: bool = false,
    gp_val: MoliGridItemPlacement = MoliGridItemPlacement{},
    child_grid_cols: u32 = 0,
    child_grid_rows: u32 = 0,
    child_exp_col_lines: u32 = 0,
    child_exp_row_lines: u32 = 0,
    child_col_names: []const taffy.NamedGridLine = [],
    child_row_names: []const taffy.NamedGridLine = [],
    pct_gap_resolved_w: bool = false,
    pct_gap_resolved_h: bool = false,
    orig_css_align_items: taffy.AlignItems? = null,
    cur_grid_is_vert_subgrid: bool = false,
    cur_grid_pre_transposed: bool = false,
    is_subgrid_cols: bool = false,
    is_subgrid_rows: bool = false,
    orig_width_was_auto: bool = false,
    grid_pct_rec: GridPctItemRecord = GridPctItemRecord{ tid: NULL_TAFFY_NODE, box_id: NULL_BOX_ID },
    has_grid_pct_rec: bool = false,
    is_grid_baseline_item: bool = false,
    is_grid_last_baseline: bool = false,
    is_grid_justify_baseline_item: bool = false,
    is_grid_justify_last_baseline: bool = false,
    is_grid_content_baseline_item: bool = false,
    is_grid_content_last_baseline: bool = false,
    is_grid_content_row_axis: bool = false,
    cleared_pct_val: f32? = null,
    cleared_max_pct_val: f32? = null,
    cur_avail_w: f32 = 0.0,
    cur_cb_w_indefinite: bool = false,
    cur_cb_w: f32 = 0.0,
    cur_avail_h: f32? = null,
    cur_is_flex: bool = false,
    cur_flex_is_row: bool = false,
    child_stretched_parent_box_id: u32 = NULL_BOX_ID,
    cur_quirk_avail_h: f32? = null,
}

/// Top half of `td_buildTaffySubtree`: resolves Taffy style, quirks viewport sizing,
/// grid template/subgrid/item placement, calc()/stretch/containment/percentage-height rules,
/// and child available space propagation.
pub fn td_prepareNodeTaffyStyle(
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
): TdPreparedNodeStyle! {
    * = depth;
    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    let style: taffy.Style = node.style.taffy_style;
    const eff_dom_wm = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
    style.writing_mode = td_toTaffyWritingMode(td_getNodeWritingMode(ctx, eff_dom_wm));
    // Taffy's block/grid/table passes check `position == .Absolute` rather than `isOutOfFlow()`.
    // Mirror `position: fixed` as `.Absolute` inside Taffy so it stays out of normal flow while
    // receiving its CSS static position; `node.style.position` remains `.Fixed` for projection/paint.
    if (style.position == .Fixed) {
        style.position = .Absolute;
    }

    // CSS 2.1 §10.2 / §10.4 / §10.5 / §10.7 & CSS Sizing 4 §4:
    // `width`, `min-width`, `max-width`, `height`, `min-height`, `max-height`, and `aspect-ratio`
    // do not apply to non-replaced in-flow `display: inline` boxes.
    const is_non_replaced_inline: bool = (node.style.display == .Inline
        && node.kind != .Replaced
        && node.kind != .ListMarker
        && !node.style.position.isOutOfFlow()
        && style.float == .None
        && !parent_is_flex
        && !parent_in_grid);
    if (is_non_replaced_inline) {
        style.size.width = taffy.Dimension.auto();
        style.size.height = taffy.Dimension.auto();
        style.min_size.width = taffy.Dimension.auto();
        style.min_size.height = taffy.Dimension.auto();
        style.max_size.width = taffy.Dimension.auto();
        style.max_size.height = taffy.Dimension.auto();
        style.aspect_ratio = null;
    }

    // Root block box defaults to viewport width minus margins (and padding/border for content-box)
    // when width is `auto` (CSS 2.1 §10.3.3 initial containing block).
    if (box_id == ctx.box_tree.root && style.size.width.isAuto()) {
        const r_ml = style.margin.left.resolveOrZero(ctx.viewport_w);
        const r_mr = style.margin.right.resolveOrZero(ctx.viewport_w);
        const r_pb_w: f32 = if (style.box_sizing == .ContentBox)
            (style.padding.left.resolveOrZero(ctx.viewport_w) + style.padding.right.resolveOrZero(ctx.viewport_w)
                + style.border.left.resolveOrZero(ctx.viewport_w) + style.border.right.resolveOrZero(ctx.viewport_w))
        else
            0.0;
        style.size.width = taffy.Dimension.length(@max(0.0, ctx.viewport_w - r_ml - r_mr - r_pb_w));
    }

    // WHATWG Quirks Mode §3.10: The `html` element fills the viewport quirk.
    if (ctx.doc.in_quirks_mode
        && box_id == ctx.box_tree.root
        && style.display != .None
        && !node.style.position.isOutOfFlow()
        && node.style.taffy_style.float == .None)
    {
        if (style.size.height.isAuto()) {
            const r_mt = style.margin.top.resolveOrZero(ctx.viewport_w);
            const r_mb = style.margin.bottom.resolveOrZero(ctx.viewport_w);
            const r_pb_h: f32 = if (style.box_sizing == .ContentBox)
                (style.padding.top.resolveOrZero(ctx.viewport_w) + style.padding.bottom.resolveOrZero(ctx.viewport_w)
                    + style.border.top.resolveOrZero(ctx.viewport_w) + style.border.bottom.resolveOrZero(ctx.viewport_w))
            else
                0.0;
            style.size.height = taffy.Dimension.length(@max(0.0, ctx.viewport_h - r_mt - r_mb - r_pb_h));
        }
    }

    // WHATWG Quirks Mode §3.11: The `body` element fills the `html` element quirk.
    if (ctx.doc.in_quirks_mode
        && node.parent == ctx.box_tree.root
        && node.dom_node != NULL_NODE
        && @as(usize, node.dom_node) < ctx.doc.nodes.items.len
        && ctx.doc.nodes.items[@as(usize, node.dom_node)].hasTag("body")
        && (node.style.display == .Block || node.style.display == .FlowRoot || node.style.display == .ListItem)
        && !node.style.position.isOutOfFlow()
        && node.style.taffy_style.float == .None)
    {
        const b_m_basis = if (std.math.isFinite(parent_avail_w)) parent_avail_w else ctx.viewport_w;
        if (style.size.width.isAuto() && std.math.isFinite(parent_avail_w)) {
            const b_ml = style.margin.left.resolveOrZero(b_m_basis);
            const b_mr = style.margin.right.resolveOrZero(b_m_basis);
            const b_pb_w: f32 = if (style.box_sizing == .ContentBox)
                (style.padding.left.resolveOrZero(b_m_basis) + style.padding.right.resolveOrZero(b_m_basis)
                    + style.border.left.resolveOrZero(b_m_basis) + style.border.right.resolveOrZero(b_m_basis))
            else
                0.0;
            style.size.width = taffy.Dimension.length(@max(0.0, parent_avail_w - b_ml - b_mr - b_pb_w));
        }
        if (style.size.height.isAuto()) {
            if (bh_avail := parent_avail_h) {
                if (std.math.isFinite(bh_avail)) {
                    const b_mt = style.margin.top.resolveOrZero(b_m_basis);
                    const b_mb = style.margin.bottom.resolveOrZero(b_m_basis);
                    const b_pb_h: f32 = if (style.box_sizing == .ContentBox)
                        (style.padding.top.resolveOrZero(b_m_basis) + style.padding.bottom.resolveOrZero(b_m_basis)
                            + style.border.top.resolveOrZero(b_m_basis) + style.border.bottom.resolveOrZero(b_m_basis))
                    else
                        0.0;
                    style.size.height = taffy.Dimension.length(@max(0.0, bh_avail - b_mt - b_mb - b_pb_h));
                }
            }
        }
    }

    let before_text: []const u8 = "";
    let after_text: []const u8 = "";
    let has_before_pseudo: bool = false;
    let has_after_pseudo: bool = false;
    let before_display: stylo.DisplayKind = .Inline;
    let after_display: stylo.DisplayKind = .Inline;
    let has_gp: bool = false;
    let gp_val: MoliGridItemPlacement = MoliGridItemPlacement{};
    if (node.dom_node != NULL_NODE) {
        if (node.kind == .TableCell || node.style.display == .TableCell) {
            if (cs_raw := ctx.doc.getAttribute(node.dom_node, "colspan")) {
                const cs = td_parseUintAttr(cs_raw);
                if (cs >= 1) {
                    style.colspan = @as(u16, @intCast(if (cs > 1000) @as(u32, 1000) else cs));
                }
            }
            if (rs_raw := ctx.doc.getAttribute(node.dom_node, "rowspan")) {
                const rs = td_parseUintAttr(rs_raw);
                if (rs >= 1) {
                    style.rowspan = @as(u16, @intCast(if (rs > 1000) @as(u32, 1000) else rs));
                }
            }
        }
        const gp_idx: usize = @as(usize, node.dom_node);
        if (gp_idx < ctx.grid_placements.len) {
            has_gp = true;
            gp_val = ctx.grid_placements[gp_idx];
        }
    }

    if (has_gp) {
        if (gp_val.column_gap_pct >= 0.0) {
            style.gap.width = taffy.LengthPercentage.percent(gp_val.column_gap_pct / 100.0);
        } else if (gp_val.column_gap_calc.has_calc) {
            let inner_w = td_resolveSubtreeAvailWidth(&style, parent_avail_w);
            if (!style.size.width.isAuto() && style.box_sizing == .BorderBox) {
                const pad_l = style.padding.left.resolveOrZero(parent_avail_w);
                const pad_r = style.padding.right.resolveOrZero(parent_avail_w);
                const bdr_l = style.border.left.resolveOrZero(parent_avail_w);
                const bdr_r = style.border.right.resolveOrZero(parent_avail_w);
                inner_w = @max(0.0, inner_w - pad_l - pad_r - bdr_l - bdr_r);
            }
            const resolved_cg = gp_val.column_gap_calc.resolve(inner_w);
            style.gap.width = taffy.LengthPercentage.length(if (resolved_cg > 0.0) resolved_cg else 0.0);
        }
        if (gp_val.row_gap_pct >= 0.0) {
            style.gap.height = taffy.LengthPercentage.percent(gp_val.row_gap_pct / 100.0);
        } else if (gp_val.row_gap_calc.has_calc) {
            if (ah := td_resolveSubtreeAvailHeight(&style, parent_avail_w, parent_avail_h)) {
                const resolved_rg = gp_val.row_gap_calc.resolve(ah);
                style.gap.height = taffy.LengthPercentage.length(if (resolved_rg > 0.0) resolved_rg else 0.0);
            }
        }
    }

    // Inject grid template tracks when container is a CSS Grid.
    let child_grid_cols: u32 = 0;
    let child_grid_rows: u32 = 0;
    let child_exp_col_lines: u32 = 0;
    let child_exp_row_lines: u32 = 0;
    let child_col_names: []const taffy.NamedGridLine = [];
    let child_row_names: []const taffy.NamedGridLine = [];
    let pct_gap_resolved_w = false;
    let pct_gap_resolved_h = false;
    if (node.style.display.isGridContainer() && node.dom_node != NULL_NODE) {
        const is_inline_grid = node.style.display == .InlineGrid;
        const exp_lines = td_injectGridTemplateTracks(
            ctx,
            &style,
            node.dom_node,
            if (has_gp) gp_val else null,
            parent_avail_w,
            parent_avail_h,
            is_inline_grid,
        )?;
        child_grid_cols = if (exp_lines.cols > 1) (exp_lines.cols - 1) else @intCast(td_countStaticTrackList(style.grid_template_columns));
        child_grid_rows = if (exp_lines.rows > 1) (exp_lines.rows - 1) else @intCast(td_countStaticTrackList(style.grid_template_rows));
        child_exp_col_lines = exp_lines.cols;
        child_exp_row_lines = exp_lines.rows;
        child_col_names = style.grid_template_column_names;
        child_row_names = style.grid_template_row_names;
        // CSS Grid §7.2.3.2: For a block-level `width: auto` grid container with `repeat(auto-fill|auto-fit)`
        // and `max-width` exceeding the available space from its containing block, auto-repeat count
        // must respect the actual available width (not an unreachable `max-width`).
        if (!is_inline_grid && !node.style.position.isOutOfFlow()
            && style.size.width.isAuto()
            && td_hasAutoRepeatTrack(style.grid_template_columns)
            && std.math.isFinite(parent_avail_w))
        {
            if (max_w_raw := style.max_size.width.resolve(parent_avail_w)) {
                if (std.math.isFinite(max_w_raw)) {
                    const mar_lr = style.margin.left.resolveOrZero(parent_avail_w) + style.margin.right.resolveOrZero(parent_avail_w);
                    const pb_lr = style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                        + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w);
                    const avail_outer = @max(0.0, parent_avail_w - mar_lr);
                    const avail_for_max = if (style.box_sizing == .BorderBox) avail_outer else @max(0.0, avail_outer - pb_lr);
                    const min_w_floor = style.min_size.width.resolve(parent_avail_w) ?? 0.0;
                    const clamped_max = @max(avail_for_max, min_w_floor);
                    if (max_w_raw > clamped_max) {
                        style.max_size.width = taffy.Dimension.length(clamped_max);
                    }
                }
            }
        }
        if (style.size.width.isAuto() && style.min_size.width.isAuto() && td_hasAutoRepeatTrack(style.grid_template_columns)) {
            if (ar := style.aspect_ratio) {
                if (std.math.isFinite(ar) && ar > 0.0) {
                    let eff_min_h: f32? = null;
                    if (style.min_size.height.kind == .Length && std.math.isFinite(style.min_size.height.value)) {
                        eff_min_h = style.min_size.height.value;
                    } else if (style.min_size.height.kind == .Percent) {
                        if (pah := parent_avail_h) {
                            if (std.math.isFinite(pah)) {
                                eff_min_h = style.min_size.height.value * pah;
                            }
                        }
                    }
                    if (mh := eff_min_h) {
                        if (mh > 0.0) {
                            style.min_size.width = taffy.Dimension.length(mh * ar);
                        }
                    }
                }
            }
        }
        // CSS Grid §10.1 / CSS Align 3: percentage / `calc(px + %)` gaps on an auto-sized grid container
        // resolve `%` as 0 during intrinsic sizing, then resolve `%` against the resulting
        // container size during final layout.
        if (has_gp) {
            const has_pct_cg = (gp_val.column_gap_pct >= 0.0)
                || (gp_val.column_gap_calc.has_calc && gp_val.column_gap_calc.pct_ratio != 0.0);
            if (has_pct_cg && style.size.width.isAuto() && (is_inline_grid || style.float != .None) && style.grid_template_columns.len > 0) {
                let all_fixed = true;
                let fixed_sum: f32 = 0.0;
                for (tf of style.grid_template_columns) {
                    if (tf.kind == .Length) {
                        fixed_sum += tf.value;
                    } else {
                        all_fixed = false;
                        break;
                    }
                }
                if (all_fixed) {
                    const n_gaps: f32 = if (style.grid_template_columns.len > 1)
                        @as(f32, @floatFromInt(style.grid_template_columns.len - 1))
                    else
                        0.0;
                    const base_px = if (gp_val.column_gap_calc.has_calc) @max(0.0, gp_val.column_gap_calc.px) else 0.0;
                    const total_pb_w: f32 = style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                        + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w);
                    let intr_w = fixed_sum + n_gaps * base_px;
                    if (style.max_size.width.kind == .Length && std.math.isFinite(style.max_size.width.value)) {
                        const mx_cw = if (style.box_sizing == .BorderBox) @max(0.0, style.max_size.width.value - total_pb_w) else style.max_size.width.value;
                        if (intr_w > mx_cw) intr_w = mx_cw;
                    }
                    if (style.min_size.width.kind == .Length && std.math.isFinite(style.min_size.width.value)) {
                        const mn_cw = if (style.box_sizing == .BorderBox) @max(0.0, style.min_size.width.value - total_pb_w) else style.min_size.width.value;
                        if (intr_w < mn_cw) intr_w = mn_cw;
                    }
                    const final_cg = if (gp_val.column_gap_calc.has_calc)
                        gp_val.column_gap_calc.resolve(intr_w)
                    else
                        intr_w * (gp_val.column_gap_pct / 100.0);
                    style.gap.width = taffy.LengthPercentage.length(if (final_cg > 0.0) final_cg else 0.0);
                    const pad_bdr_w: f32 = if (style.box_sizing == .BorderBox) total_pb_w else 0.0;
                    style.size.width = taffy.Dimension.length(intr_w + pad_bdr_w);
                    pct_gap_resolved_w = true;
                }
            }
            const has_pct_rg = (gp_val.row_gap_pct >= 0.0)
                || (gp_val.row_gap_calc.has_calc && gp_val.row_gap_calc.pct_ratio != 0.0);
            if (has_pct_rg && style.size.height.isAuto() && style.grid_template_rows.len > 0) {
                let all_fixed = true;
                let fixed_sum: f32 = 0.0;
                for (tf of style.grid_template_rows) {
                    if (tf.kind == .Length) {
                        fixed_sum += tf.value;
                    } else {
                        all_fixed = false;
                        break;
                    }
                }
                if (all_fixed) {
                    const n_gaps: f32 = if (style.grid_template_rows.len > 1)
                        @as(f32, @floatFromInt(style.grid_template_rows.len - 1))
                    else
                        0.0;
                    const base_px = if (gp_val.row_gap_calc.has_calc) @max(0.0, gp_val.row_gap_calc.px) else 0.0;
                    const total_pb_h: f32 = style.padding.top.resolveOrZero(parent_avail_w) + style.padding.bottom.resolveOrZero(parent_avail_w)
                        + style.border.top.resolveOrZero(parent_avail_w) + style.border.bottom.resolveOrZero(parent_avail_w);
                    let intr_h = fixed_sum + n_gaps * base_px;
                    if (style.max_size.height.kind == .Length && std.math.isFinite(style.max_size.height.value)) {
                        const mx_ch = if (style.box_sizing == .BorderBox) @max(0.0, style.max_size.height.value - total_pb_h) else style.max_size.height.value;
                        if (intr_h > mx_ch) intr_h = mx_ch;
                    }
                    if (style.min_size.height.kind == .Length && std.math.isFinite(style.min_size.height.value)) {
                        const mn_ch = if (style.box_sizing == .BorderBox) @max(0.0, style.min_size.height.value - total_pb_h) else style.min_size.height.value;
                        if (intr_h < mn_ch) intr_h = mn_ch;
                    }
                    const final_rg = if (gp_val.row_gap_calc.has_calc)
                        gp_val.row_gap_calc.resolve(intr_h)
                    else
                        intr_h * (gp_val.row_gap_pct / 100.0);
                    style.gap.height = taffy.LengthPercentage.length(if (final_rg > 0.0) final_rg else 0.0);
                    const pad_bdr_h: f32 = if (style.box_sizing == .BorderBox) total_pb_h else 0.0;
                    style.size.height = taffy.Dimension.length(intr_h + pad_bdr_h);
                    pct_gap_resolved_h = true;
                } else if (gp_val.row_gap_calc.has_calc) {
                    const base_rg = gp_val.row_gap_calc.px;
                    style.gap.height = taffy.LengthPercentage.length(if (base_rg > 0.0) base_rg else 0.0);
                }
            }
        }
    }

    // Inject per-item grid placement (`grid-column`, `grid-row`, `grid-area`, named lines) and alignment.
    const parent_is_vert_wm = (parent_grid_flags & 128) != 0;
    const eff_p_col_names = if (parent_is_vert_wm) parent_row_names else parent_col_names;
    const eff_p_row_names = if (parent_is_vert_wm) parent_col_names else parent_row_names;
    const eff_p_is_subgrid_cols = if (parent_is_vert_wm) parent_is_subgrid_rows else parent_is_subgrid_cols;
    const eff_p_is_subgrid_rows = if (parent_is_vert_wm) parent_is_subgrid_cols else parent_is_subgrid_rows;
    if (has_gp) {
        const gp = gp_val;
        if (!node.is_anonymous && node.kind != .Replaced && node.kind != .Text && node.kind != .GeneratedContent && node.kind != .ListMarker) {
            before_text = gp.before_content;
            after_text = gp.after_content;
            before_display = gp.before_display;
            after_display = gp.after_display;
            has_before_pseudo = (before_display != .None) && (gp.has_before_content || gp.before_content.len > 0);
            has_after_pseudo = (after_display != .None) && (gp.has_after_content || gp.after_content.len > 0);
        }
        if (gp.grid_area_raw.len > 0) {
            const area_trim = td_trimAscii(gp.grid_area_raw);
            if (parent_in_grid && (eff_p_is_subgrid_cols || eff_p_is_subgrid_rows) && td_isPureAreaIdent(area_trim)) {
                if (gp.col_start_raw.len == 0 && gp.col_start == 0) {
                    if (ps := td_resolveNamedPlacementWithAreaLines(ctx.allocator, area_trim, false, eff_p_col_names, &ctx.owned_grid)) {
                        style.grid_column.start = ps;
                    }
                }
                if (gp.col_end_raw.len == 0 && gp.col_end == 0) {
                    if (pe := td_resolveNamedPlacementWithAreaLines(ctx.allocator, area_trim, true, eff_p_col_names, &ctx.owned_grid)) {
                        style.grid_column.end = pe;
                    }
                }
                if (gp.row_start_raw.len == 0 && gp.row_start == 0) {
                    if (ps := td_resolveNamedPlacementWithAreaLines(ctx.allocator, area_trim, false, eff_p_row_names, &ctx.owned_grid)) {
                        style.grid_row.start = ps;
                    }
                }
                if (gp.row_end_raw.len == 0 && gp.row_end == 0) {
                    if (pe := td_resolveNamedPlacementWithAreaLines(ctx.allocator, area_trim, true, eff_p_row_names, &ctx.owned_grid)) {
                        style.grid_row.end = pe;
                    }
                }
                style.grid_area = "";
            } else {
                style.grid_area = gp.grid_area_raw;
            }
        }
        if (gp.col_start_raw.len > 0) {
            if (p := td_resolveNamedPlacementWithAreaLines(ctx.allocator, gp.col_start_raw, false, eff_p_col_names, &ctx.owned_grid)) {
                style.grid_column.start = p;
                if (parent_in_grid && eff_p_is_subgrid_cols && gp.col_end_raw.len == 0 && gp.col_end == 0 && gp.col_span <= 1) {
                    const c_trim = td_trimAscii(gp.col_start_raw);
                    if (td_isPureAreaIdent(c_trim) && p.kind == .NamedLine) {
                        if (pe := td_resolveNamedPlacementWithAreaLines(ctx.allocator, c_trim, true, eff_p_col_names, &ctx.owned_grid)) {
                            if (std.mem.endsWith(u8, p.name, "-start") || std.mem.endsWith(u8, pe.name, "-end")) {
                                style.grid_column.end = pe;
                            }
                        }
                    }
                }
            }
        } else if (gp.col_start != 0) {
            style.grid_column.start = taffy.GridPlacement.line(@intCast(gp.col_start));
        } else if (gp.col_end_raw.len == 0 && gp.col_end == 0 && gp.col_span > 1) {
            style.grid_column.start = taffy.GridPlacement.span(@intCast(gp.col_span));
        }
        if (gp.col_end_raw.len > 0) {
            if (p := td_resolveNamedPlacementWithAreaLines(ctx.allocator, gp.col_end_raw, true, eff_p_col_names, &ctx.owned_grid)) {
                style.grid_column.end = p;
            }
        } else if (gp.col_end != 0) {
            style.grid_column.end = taffy.GridPlacement.line(@intCast(gp.col_end));
        }

        if (gp.row_start_raw.len > 0) {
            if (p := td_resolveNamedPlacementWithAreaLines(ctx.allocator, gp.row_start_raw, false, eff_p_row_names, &ctx.owned_grid)) {
                style.grid_row.start = p;
                if (parent_in_grid && eff_p_is_subgrid_rows && gp.row_end_raw.len == 0 && gp.row_end == 0 && gp.row_span <= 1) {
                    const r_trim = td_trimAscii(gp.row_start_raw);
                    if (td_isPureAreaIdent(r_trim) && p.kind == .NamedLine) {
                        if (pe := td_resolveNamedPlacementWithAreaLines(ctx.allocator, r_trim, true, eff_p_row_names, &ctx.owned_grid)) {
                            if (std.mem.endsWith(u8, p.name, "-start") || std.mem.endsWith(u8, pe.name, "-end")) {
                                style.grid_row.end = pe;
                            }
                        }
                    }
                }
            }
        } else if (gp.row_start != 0) {
            style.grid_row.start = taffy.GridPlacement.line(@intCast(gp.row_start));
        } else if (gp.row_end_raw.len == 0 && gp.row_end == 0 && gp.row_span > 1) {
            style.grid_row.start = taffy.GridPlacement.span(@intCast(gp.row_span));
        }
        if (gp.row_end_raw.len > 0) {
            if (p := td_resolveNamedPlacementWithAreaLines(ctx.allocator, gp.row_end_raw, true, eff_p_row_names, &ctx.owned_grid)) {
                style.grid_row.end = p;
            }
        } else if (gp.row_end != 0) {
            style.grid_row.end = taffy.GridPlacement.line(@intCast(gp.row_end));
        }

        if (parent_in_grid && parent_is_vert_wm) {
            const tmp_gc = style.grid_column;
            style.grid_column = style.grid_row;
            style.grid_row = tmp_gc;
        }

        if (parent_in_grid && !parent_is_subgrid_cols) {
            const p_exp_c: i32 = if (parent_exp_col_lines > 1) @intCast(parent_exp_col_lines) else 1;
            td_resolveOverflowNamedPlacement(&style.grid_column.start, p_exp_c, parent_col_names);
            td_resolveOverflowNamedPlacement(&style.grid_column.end, p_exp_c, parent_col_names);
            td_resolveOverflowNamedSpan(style.grid_column.start, &style.grid_column.end, p_exp_c, parent_col_names);
        }
        if (parent_in_grid && !parent_is_subgrid_rows) {
            const p_exp_r: i32 = if (parent_exp_row_lines > 1) @intCast(parent_exp_row_lines) else 1;
            td_resolveOverflowNamedPlacement(&style.grid_row.start, p_exp_r, parent_row_names);
            td_resolveOverflowNamedPlacement(&style.grid_row.end, p_exp_r, parent_row_names);
            td_resolveOverflowNamedSpan(style.grid_row.start, &style.grid_row.end, p_exp_r, parent_row_names);
        }

        const is_abspos_item = (node.style.position == .Absolute);
        if (style.grid_column.start.kind == .Line && style.grid_column.end.kind == .Line) {
            const cs = style.grid_column.start.value;
            const ce = style.grid_column.end.value;
            if (cs == ce) {
                style.grid_column.end = taffy.GridPlacement.auto();
            } else if (!is_abspos_item && ((cs > 0 && ce > 0 && cs > ce) || (cs < 0 && ce < 0 && cs > ce))) {
                const tmp_p = style.grid_column.start;
                style.grid_column.start = style.grid_column.end;
                style.grid_column.end = tmp_p;
            }
        }
        if (style.grid_row.start.kind == .Line && style.grid_row.end.kind == .Line) {
            const rs = style.grid_row.start.value;
            const re = style.grid_row.end.value;
            if (rs == re) {
                style.grid_row.end = taffy.GridPlacement.auto();
            } else if (!is_abspos_item && ((rs > 0 && re > 0 && rs > re) || (rs < 0 && re < 0 && rs > re))) {
                const tmp_p = style.grid_row.start;
                style.grid_row.start = style.grid_row.end;
                style.grid_row.end = tmp_p;
            }
        }
        if (gp.align_items_kind != .Normal && gp.align_items_kind != .Auto) {
            style.align_items = td_resolveAlignItems(gp.align_items_kind, gp.is_rtl, false);
        }
        if (gp.justify_items_kind != .Normal && gp.justify_items_kind != .Auto) {
            style.justify_items = td_resolveAlignItems(gp.justify_items_kind, gp.is_rtl, true);
        }
        const allow_self_align = parent_is_flex || parent_in_grid || node.style.position.isOutOfFlow();
        if (allow_self_align) {
            if (gp.align_self_kind != .Auto) {
                style.align_self = td_resolveAlignSelf(gp.align_self_kind, parent_justify_items, parent_is_rtl, gp.is_rtl, false, is_abspos_item);
            }
            if (gp.justify_self_kind != .Auto || parent_justify_items == .SelfStart || parent_justify_items == .SelfEnd) {
                style.justify_self = td_resolveAlignSelf(gp.justify_self_kind, parent_justify_items, parent_is_rtl, gp.is_rtl, true, is_abspos_item);
            }
        } else {
            style.align_self = .Auto;
            style.justify_self = .Auto;
        }
        if (gp_val.align_content_kind != .Normal) {
            style.align_content = td_resolveContentAlign(gp_val.align_content_kind, false);
            style.align_content_unsafe = gp_val.align_content_unsafe;
        } else if (node.style.display.isGridContainer()) {
            style.align_content = .Stretch;
        }
        if (gp_val.justify_content_kind != .Normal) {
            style.justify_content = td_resolveJustifyContent(gp_val.justify_content_kind, gp_val.is_rtl);
        } else if (node.style.display.isGridContainer()) {
            style.justify_content = .Stretch;
        }
    } else if (node.style.display.isGridContainer()) {
        if (style.align_content == null) {
            style.align_content = .Stretch;
        }
        if (style.justify_content == null) {
            style.justify_content = .Stretch;
        }
    }
    if (!parent_is_flex && !parent_in_grid && !node.style.position.isOutOfFlow()) {
        style.align_self = .Auto;
        style.justify_self = .Auto;
    }

    // CSS Grid §2.1 / Writing Modes §7: Transpose vertical writing-mode grid containers
    // (`vertical-lr` / `vertical-rl`) onto Taffy's physical X/Y axes (logical rows -> Taffy
    // columns/X, logical columns -> Taffy rows/Y; `vertical-rl` reverses Taffy X via `.Rtl`).
    const orig_css_align_items = style.align_items;
    const cur_grid_is_vert = node.style.display.isGridContainer() && has_gp && gp_val.is_vertical_wm;
    let cur_grid_is_vert_subgrid = false;
    if (cur_grid_is_vert
        && parent_in_grid
        && !node.style.position.isOutOfFlow()
        && node.dom_node != NULL_NODE
        && !(has_gp && gp_val.prohibits_subgrid))
    {
        if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
            const raw_c = td_trimAscii(cv.grid_extra.grid_template_columns_raw);
            const raw_r = td_trimAscii(cv.grid_extra.grid_template_rows_raw);
            cur_grid_is_vert_subgrid = taffy.isSubgridTemplate(raw_c) || taffy.isSubgridTemplate(raw_r);
        }
    }
    const cur_grid_pre_transposed = cur_grid_is_vert && !cur_grid_is_vert_subgrid;
    if (cur_grid_pre_transposed) {
        const tmp_tracks = style.grid_template_columns;
        style.grid_template_columns = style.grid_template_rows;
        style.grid_template_rows = tmp_tracks;

        const tmp_names = style.grid_template_column_names;
        style.grid_template_column_names = style.grid_template_row_names;
        style.grid_template_row_names = tmp_names;

        const tmp_auto = style.grid_auto_columns;
        style.grid_auto_columns = style.grid_auto_rows;
        style.grid_auto_rows = tmp_auto;

        const tmp_auto_list = style.grid_auto_columns_list;
        style.grid_auto_columns_list = style.grid_auto_rows_list;
        style.grid_auto_rows_list = tmp_auto_list;

        const tmp_cnt = child_grid_cols;
        child_grid_cols = child_grid_rows;
        child_grid_rows = tmp_cnt;

        const tmp_exp = child_exp_col_lines;
        child_exp_col_lines = child_exp_row_lines;
        child_exp_row_lines = tmp_exp;

        const tmp_cn = child_col_names;
        child_col_names = child_row_names;
        child_row_names = tmp_cn;

        style.grid_auto_flow = switch (style.grid_auto_flow) {
            .Row => .Column,
            .Column => .Row,
            .RowDense => .ColumnDense,
            .ColumnDense => .RowDense,
        };

        const tmp_gap = style.gap.width;
        style.gap.width = style.gap.height;
        style.gap.height = tmp_gap;

        const tmp_ai = style.align_items;
        style.align_items = style.justify_items;
        style.justify_items = tmp_ai;

        if (gp_val.align_content_kind != .Normal) {
            style.justify_content = td_resolveJustifyContent(gp_val.align_content_kind, gp_val.is_rtl);
        } else {
            style.justify_content = .Stretch;
        }
        if (gp_val.justify_content_kind != .Normal) {
            style.align_content = td_resolveContentAlign(gp_val.justify_content_kind, false);
        } else {
            style.align_content = .Stretch;
        }
        style.direction = if (gp_val.writing_mode == 1 || gp_val.is_rtl) .Rtl else .Ltr;
    } else if (cur_grid_is_vert) {
        style.direction = if (gp_val.is_rtl) .Rtl else .Ltr;
    }

    // Out-of-flow subgrid named-line resolution is delegated to `cap:taffy`'s `normalizeAbsoluteSubgridAxis`.

    // CSS Grid Level 2: Delegate eligible subgrid axes directly to upstream `taffy`.
    let is_subgrid_cols = false;
    let is_subgrid_rows = false;
    if (parent_in_grid
        && node.style.display.isGridContainer()
        && !node.style.position.isOutOfFlow()
        && node.dom_node != NULL_NODE
        && !(has_gp && gp_val.prohibits_subgrid))
    {
        if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
            const raw_c = td_trimAscii(cv.grid_extra.grid_template_columns_raw);
            const raw_r = td_trimAscii(cv.grid_extra.grid_template_rows_raw);
            const cols_raw = if (cur_grid_pre_transposed) raw_r else raw_c;
            const rows_raw = if (cur_grid_pre_transposed) raw_c else raw_r;
            is_subgrid_cols = taffy.isSubgridTemplate(cols_raw);
            is_subgrid_rows = taffy.isSubgridTemplate(rows_raw);
            if (is_subgrid_cols || is_subgrid_rows) {
                const col_sp = td_resolveSubgridSpanInParent(style.grid_column.start, style.grid_column.end, parent_grid_cols, parent_col_names);
                const row_sp = td_resolveSubgridSpanInParent(style.grid_row.start, style.grid_row.end, parent_grid_rows, parent_row_names);
                style.grid_subgrid_columns = is_subgrid_cols;
                style.grid_subgrid_rows = is_subgrid_rows;
                style.grid_subgrid_logical_axes = cur_grid_is_vert_subgrid;
                if (is_subgrid_cols) {
                    style.grid_subgrid_column_gap_inherit = if (has_gp) (if (cur_grid_pre_transposed) gp_val.row_gap_is_normal else gp_val.column_gap_is_normal) else true;
                    style.grid_subgrid_column_line_names_raw = taffy.subgridLineNamesAfterKeyword(cols_raw);
                    if (cur_grid_is_vert_subgrid) {
                        // Logical columns map to physical Y when `taffy` handles vertical-wm transpose.
                        style.size.height = taffy.Dimension.auto();
                        style.min_size.height = taffy.Dimension.auto();
                        style.max_size.height = taffy.Dimension.auto();
                        if (style.align_self != .Baseline && style.align_self != .LastBaseline) {
                            style.align_self = .Stretch;
                        }
                        if (style.margin.top.isAuto()) style.margin.top = taffy.LengthPercentageAuto.length(0.0);
                        if (style.margin.bottom.isAuto()) style.margin.bottom = taffy.LengthPercentageAuto.length(0.0);
                        if (style.align_content == null || style.align_content == .Stretch) {
                            style.align_content = .Start;
                        }
                    } else {
                        style.size.width = taffy.Dimension.auto();
                        style.min_size.width = taffy.Dimension.auto();
                        style.max_size.width = taffy.Dimension.auto();
                        if (style.justify_self != .Baseline && style.justify_self != .LastBaseline) {
                            style.justify_self = .Stretch;
                        }
                        if (style.margin.left.isAuto()) style.margin.left = taffy.LengthPercentageAuto.length(0.0);
                        if (style.margin.right.isAuto()) style.margin.right = taffy.LengthPercentageAuto.length(0.0);
                        if (style.justify_content == null || style.justify_content == .Stretch) {
                            style.justify_content = .Start;
                        }
                    }
                    child_grid_cols = col_sp.span;
                }
                if (is_subgrid_rows) {
                    style.grid_subgrid_row_gap_inherit = if (has_gp) (if (cur_grid_pre_transposed) gp_val.column_gap_is_normal else gp_val.row_gap_is_normal) else true;
                    style.grid_subgrid_row_line_names_raw = taffy.subgridLineNamesAfterKeyword(rows_raw);
                    if (cur_grid_is_vert_subgrid) {
                        // Logical rows map to physical X when `taffy` handles vertical-wm transpose.
                        style.size.width = taffy.Dimension.auto();
                        style.min_size.width = taffy.Dimension.auto();
                        style.max_size.width = taffy.Dimension.auto();
                        if (style.justify_self != .Baseline && style.justify_self != .LastBaseline) {
                            style.justify_self = .Stretch;
                        }
                        if (style.margin.left.isAuto()) style.margin.left = taffy.LengthPercentageAuto.length(0.0);
                        if (style.margin.right.isAuto()) style.margin.right = taffy.LengthPercentageAuto.length(0.0);
                        if (style.justify_content == null || style.justify_content == .Stretch) {
                            style.justify_content = .Start;
                        }
                    } else {
                        style.size.height = taffy.Dimension.auto();
                        style.min_size.height = taffy.Dimension.auto();
                        style.max_size.height = taffy.Dimension.auto();
                        if (style.align_self != .Baseline && style.align_self != .LastBaseline) {
                            style.align_self = .Stretch;
                        }
                        if (style.margin.top.isAuto()) style.margin.top = taffy.LengthPercentageAuto.length(0.0);
                        if (style.margin.bottom.isAuto()) style.margin.bottom = taffy.LengthPercentageAuto.length(0.0);
                        if (style.align_content == null || style.align_content == .Stretch) {
                            style.align_content = .Start;
                        }
                    }
                    child_grid_rows = row_sp.span;
                }
            }
        }
    }

    // Map `height: stretch` / `width: stretch` (CSS Sizing 4) to 100% of containing block,
    // and resolve mixed percentage+pixel `calc()` dimensions against parent available sizes.
    if (has_gp) {
        if (gp_val.is_flow_root && style.align_content == null && style.display == .Block) {
            style.align_content = .Start;
        }
        if (gp_val.height_intrinsic == .Stretch && style.size.height.isAuto()) {
            let resolved_stretch_h = false;
            if (h_avail := parent_avail_h) {
                if (std.math.isFinite(h_avail)) {
                    const m_basis = if (std.math.isFinite(parent_avail_w)) parent_avail_w else 0.0;
                    const mt = style.margin.top.resolveOrZero(m_basis);
                    const mb = style.margin.bottom.resolveOrZero(m_basis);
                    const pb_h: f32 = if (style.box_sizing == .ContentBox)
                        (style.padding.top.resolveOrZero(m_basis) + style.padding.bottom.resolveOrZero(m_basis)
                            + style.border.top.resolveOrZero(m_basis) + style.border.bottom.resolveOrZero(m_basis))
                    else
                        0.0;
                    style.size.height = taffy.Dimension.length(@max(0.0, h_avail - mt - mb - pb_h));
                    resolved_stretch_h = true;
                }
            }
            if (!resolved_stretch_h) {
                style.size.height = taffy.Dimension.percent(1.0);
            }
        }
        if (gp_val.width_intrinsic == .Stretch && style.size.width.isAuto()) {
            if (std.math.isFinite(parent_avail_w)) {
                const ml = style.margin.left.resolveOrZero(parent_avail_w);
                const mr = style.margin.right.resolveOrZero(parent_avail_w);
                const pb_w: f32 = if (style.box_sizing == .ContentBox)
                    (style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                        + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w))
                else
                    0.0;
                style.size.width = taffy.Dimension.length(@max(0.0, parent_avail_w - ml - mr - pb_w));
            } else {
                style.size.width = taffy.Dimension.percent(1.0);
            }
        }
        const cb_w_definite = !parent_cb_w_indefinite && std.math.isFinite(parent_avail_w);
        if (gp_val.width_calc.has_calc) {
            if (gp_val.width_calc.hasPctDependency()) {
                if (cb_w_definite) {
                    style.size.width = taffy.Dimension.length(gp_val.width_calc.resolve(parent_avail_w));
                } else {
                    style.size.width = taffy.Dimension.auto();
                }
            } else {
                style.size.width = taffy.Dimension.length(gp_val.width_calc.resolve(if (std.math.isFinite(parent_avail_w)) parent_avail_w else 0.0));
            }
        }
        if (gp_val.min_width_calc.has_calc) {
            if (gp_val.min_width_calc.hasPctDependency()) {
                if (cb_w_definite) {
                    style.min_size.width = taffy.Dimension.length(gp_val.min_width_calc.resolve(parent_avail_w));
                } else {
                    style.min_size.width = taffy.Dimension.auto();
                }
            } else {
                style.min_size.width = taffy.Dimension.length(gp_val.min_width_calc.resolve(if (std.math.isFinite(parent_avail_w)) parent_avail_w else 0.0));
            }
        }
        if (gp_val.max_width_calc.has_calc) {
            if (gp_val.max_width_calc.hasPctDependency()) {
                if (cb_w_definite) {
                    style.max_size.width = taffy.Dimension.length(gp_val.max_width_calc.resolve(parent_avail_w));
                } else {
                    style.max_size.width = taffy.Dimension.auto();
                }
            } else {
                style.max_size.width = taffy.Dimension.length(gp_val.max_width_calc.resolve(if (std.math.isFinite(parent_avail_w)) parent_avail_w else 0.0));
            }
        }
        let margin_cb_w = if (std.math.isFinite(parent_cb_w)) parent_cb_w else parent_avail_w;
        // CSS Grid §6.4: Percentage margins/paddings on in-flow grid items resolve against the inline size
        // of the item's grid area rather than the grid container's width.
        if (parent_in_grid && !node.style.position.isOutOfFlow()
            && (gp_val.margin_left_calc.has_calc || gp_val.margin_right_calc.has_calc
                || gp_val.margin_top_calc.has_calc || gp_val.margin_bottom_calc.has_calc
                || gp_val.padding_left_calc.has_calc || gp_val.padding_right_calc.has_calc
                || gp_val.padding_top_calc.has_calc || gp_val.padding_bottom_calc.has_calc))
        {
            if (node.parent != NULL_BOX_ID && @as(usize, node.parent) < ctx.box_tree.nodes.items.len) {
                const p_bnode = &ctx.box_tree.nodes.items[@as(usize, node.parent)];
                if (p_bnode.dom_node != NULL_NODE) {
                    if (pcv := td_getComputedValues(ctx.styles, p_bnode.dom_node)) {
                        const cols_raw_m = td_trimAscii(pcv.grid_extra.grid_template_columns_raw);
                        if (cols_raw_m.len > 0 && !td_eqlIgnoreCaseAscii(cols_raw_m, "none") && !taffy.isSubgridTemplate(cols_raw_m)) {
                            if (pc_m := taffy.parseGridTemplateTracks(cols_raw_m) catch null) {
                                if (pc_m.track_len > 0) {
                                    let c0: usize = 0;
                                    let c1: usize = 1;
                                    if (style.grid_column.start.kind == .Line && style.grid_column.start.value > 0) {
                                        c0 = @as(usize, @intCast(style.grid_column.start.value - 1));
                                        c1 = c0 + 1;
                                        if (style.grid_column.end.kind == .Line && style.grid_column.end.value > style.grid_column.start.value) {
                                            c1 = @as(usize, @intCast(style.grid_column.end.value - 1));
                                        } else if (style.grid_column.end.kind == .Span && style.grid_column.end.value > 0) {
                                            c1 = c0 + @as(usize, @intCast(style.grid_column.end.value));
                                        }
                                    }
                                    if (c0 < pc_m.track_len && c1 <= pc_m.track_len) {
                                        let area_w_sum: f32 = 0.0;
                                        let all_def = true;
                                        let ci_m: usize = c0;
                                        while (ci_m < c1) : (ci_m += 1) {
                                            if (dw := td_resolveDefiniteTrackSize(pc_m.tracks[ci_m], margin_cb_w)) {
                                                area_w_sum += dw;
                                            } else {
                                                all_def = false;
                                                break;
                                            }
                                        }
                                        if (all_def && area_w_sum > 0.0) {
                                            margin_cb_w = area_w_sum;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        if (std.math.isFinite(margin_cb_w)) {
            if (gp_val.margin_left_calc.has_calc) {
                style.margin.left = taffy.LengthPercentageAuto.length(gp_val.margin_left_calc.resolveSigned(margin_cb_w));
            }
            if (gp_val.margin_right_calc.has_calc) {
                style.margin.right = taffy.LengthPercentageAuto.length(gp_val.margin_right_calc.resolveSigned(margin_cb_w));
            }
            if (gp_val.margin_top_calc.has_calc) {
                style.margin.top = taffy.LengthPercentageAuto.length(gp_val.margin_top_calc.resolveSigned(margin_cb_w));
            }
            if (gp_val.margin_bottom_calc.has_calc) {
                style.margin.bottom = taffy.LengthPercentageAuto.length(gp_val.margin_bottom_calc.resolveSigned(margin_cb_w));
            }
            if (gp_val.padding_left_calc.has_calc) {
                style.padding.left = taffy.LengthPercentage.length(gp_val.padding_left_calc.resolve(margin_cb_w));
            }
            if (gp_val.padding_right_calc.has_calc) {
                style.padding.right = taffy.LengthPercentage.length(gp_val.padding_right_calc.resolve(margin_cb_w));
            }
            if (gp_val.padding_top_calc.has_calc) {
                style.padding.top = taffy.LengthPercentage.length(gp_val.padding_top_calc.resolve(margin_cb_w));
            }
            if (gp_val.padding_bottom_calc.has_calc) {
                style.padding.bottom = taffy.LengthPercentage.length(gp_val.padding_bottom_calc.resolve(margin_cb_w));
            }
        }
        if (ph := parent_avail_h) {
            if (gp_val.height_calc.has_calc) {
                style.size.height = taffy.Dimension.length(gp_val.height_calc.resolve(ph));
            }
            if (gp_val.min_height_calc.has_calc) {
                style.min_size.height = taffy.Dimension.length(gp_val.min_height_calc.resolve(ph));
            }
            if (gp_val.max_height_calc.has_calc) {
                style.max_size.height = taffy.Dimension.length(gp_val.max_height_calc.resolve(ph));
            }
        } else if (!parent_in_grid) {
            if (gp_val.height_calc.hasPctDependency()) {
                style.size.height = taffy.Dimension.auto();
            }
            if (gp_val.min_height_calc.hasPctDependency()) {
                style.min_size.height = taffy.Dimension.auto();
            }
            if (gp_val.max_height_calc.hasPctDependency()) {
                style.max_size.height = taffy.Dimension.auto();
            }
        }
    }
    if (is_non_replaced_inline) {
        style.size.width = taffy.Dimension.auto();
        style.size.height = taffy.Dimension.auto();
        style.min_size.width = taffy.Dimension.auto();
        style.min_size.height = taffy.Dimension.auto();
        style.max_size.width = taffy.Dimension.auto();
        style.max_size.height = taffy.Dimension.auto();
    }

    // Enforce size / inline-size containment (including `container-type: size | inline-size`)
    // on flex items so `flex-basis: auto` and automatic `min-size: auto` do not measure
    // descendants on contained axes, while preserving `aspect-ratio` transfer from a definite cross size.
    if (has_gp && parent_is_flex && style.position != .Absolute && style.position != .Fixed
        && (gp_val.contain_width || gp_val.contain_height))
    {
        const contain_main = if (parent_flex_is_row) gp_val.contain_width else gp_val.contain_height;
        const contain_cross = if (parent_flex_is_row) gp_val.contain_height else gp_val.contain_width;
        const eff_stretch = ((style.align_self == .Stretch)
            || (style.align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch)))
            && (if (parent_flex_is_row)
                (!style.margin.top.isAuto() && !style.margin.bottom.isAuto())
            else
                (!style.margin.left.isAuto() && !style.margin.right.isAuto()));
        if (contain_main) {
            if (parent_flex_is_row) {
                if (style.min_size.width.isAuto() && !gp_val.min_width_calc.has_calc) {
                    style.min_size.width = taffy.Dimension.length(0.0);
                }
                if (style.flex_basis.isAuto() && style.size.width.isAuto() && !gp_val.width_calc.has_calc) {
                    if (style.aspect_ratio == null || (!eff_stretch && style.size.height.isAuto() && contain_cross)) {
                        style.flex_basis = taffy.Dimension.length(0.0);
                    }
                }
            } else {
                if (style.min_size.height.isAuto() && !gp_val.min_height_calc.has_calc) {
                    style.min_size.height = taffy.Dimension.length(0.0);
                }
                if (style.flex_basis.isAuto() && style.size.height.isAuto() && !gp_val.height_calc.has_calc) {
                    if (style.aspect_ratio == null || (!eff_stretch && style.size.width.isAuto() && contain_cross)) {
                        style.flex_basis = taffy.Dimension.length(0.0);
                    }
                }
            }
        }
        if (contain_cross && !eff_stretch && style.aspect_ratio == null) {
            if (parent_flex_is_row) {
                if (style.size.height.isAuto() && !gp_val.height_calc.has_calc) {
                    style.size.height = taffy.Dimension.length(0.0);
                }
            } else {
                if (style.size.width.isAuto() && !gp_val.width_calc.has_calc) {
                    style.size.width = taffy.Dimension.length(0.0);
                }
            }
        }
    }

    // CSS 2.1 §10.5: A percentage height on an in-flow box whose containing block has an
    // indefinite height (`parent_avail_h == null`, e.g. `height: auto` with `min-height`)
    // computes to `auto` on Pass 1. If its containing block is a stretched flex/grid item,
    // record it so Pass 2 can resolve the percentage against the stretched height (CSS Flexbox §9.8).
    const orig_width_was_auto = style.size.width.isAuto();
    let grid_pct_rec = GridPctItemRecord{ tid: NULL_TAFFY_NODE, box_id: box_id };
    let has_grid_pct_rec = false;
    let is_grid_baseline_item = false;
    let is_grid_last_baseline = false;
    let is_grid_justify_baseline_item = false;
    let is_grid_justify_last_baseline = false;
    let is_grid_content_baseline_item = false;
    let is_grid_content_last_baseline = false;
    let is_grid_content_row_axis = false;

    if (parent_in_grid && style.position != .Absolute && style.position != .Fixed) {
        const def_col = (parent_grid_flags & 1) != 0;
        const def_row = (parent_grid_flags & 2) != 0;
        const zero_max_col = (parent_grid_flags & 4) != 0;
        const zero_max_row = (parent_grid_flags & 8) != 0;
        const multi_flex_col = (parent_grid_flags & 16) != 0;
        const multi_flex_row = (parent_grid_flags & 32) != 0;

        // CSS Grid §6.6: Automatic minimum size is 0 when spanning >1 track with >=1 flexible track.
        if (multi_flex_col && style.min_size.width.isAuto() && style.overflow.x == .Visible) {
            style.min_size.width = taffy.Dimension.length(0.0);
        }
        if (multi_flex_row && style.min_size.height.isAuto() && style.overflow.y == .Visible) {
            style.min_size.height = taffy.Dimension.length(0.0);
        }

        // CSS Grid §4 / §11.5: Grid item percentage sizes resolve against the grid AREA,
        // NOT the grid container. Materialize when the spanned tracks are definite in Pass 1;
        // otherwise defer to Pass 2 so Taffy does not resolve against the grid container size.
        if (def_col && std.math.isFinite(parent_avail_w) && parent_avail_w >= 0.0) {
            if (style.size.width.kind == .Percent) {
                style.size.width = taffy.Dimension.length(style.size.width.value * parent_avail_w);
            }
            if (style.min_size.width.kind == .Percent) {
                style.min_size.width = taffy.Dimension.length(style.min_size.width.value * parent_avail_w);
            }
            if (style.max_size.width.kind == .Percent) {
                style.max_size.width = taffy.Dimension.length(style.max_size.width.value * parent_avail_w);
            }
        } else if (!def_col && parent_grid_cols >= 1) {
            let deferred_w_pct = false;
            if (has_gp && gp_val.width_calc.hasPctDependency()) {
                grid_pct_rec.calc_w = gp_val.width_calc;
                style.size.width = taffy.Dimension.auto();
                has_grid_pct_rec = true;
                deferred_w_pct = true;
            } else if (style.size.width.kind == .Percent) {
                grid_pct_rec.pct_w = style.size.width.value;
                style.size.width = taffy.Dimension.auto();
                has_grid_pct_rec = true;
                deferred_w_pct = true;
            }
            if (has_gp && gp_val.min_width_calc.hasPctDependency()) {
                grid_pct_rec.calc_min_w = gp_val.min_width_calc;
                style.min_size.width = taffy.Dimension.length(0.0);
                has_grid_pct_rec = true;
                deferred_w_pct = true;
            } else if (style.min_size.width.kind == .Percent) {
                grid_pct_rec.pct_min_w = style.min_size.width.value;
                style.min_size.width = taffy.Dimension.length(0.0);
                has_grid_pct_rec = true;
                deferred_w_pct = true;
            }
            if (has_gp && gp_val.max_width_calc.hasPctDependency()) {
                grid_pct_rec.calc_max_w = gp_val.max_width_calc;
                style.max_size.width = taffy.Dimension.auto();
                has_grid_pct_rec = true;
                deferred_w_pct = true;
            } else if (style.max_size.width.kind == .Percent) {
                grid_pct_rec.pct_max_w = style.max_size.width.value;
                style.max_size.width = taffy.Dimension.auto();
                has_grid_pct_rec = true;
                deferred_w_pct = true;
            }
            if (deferred_w_pct && node.kind != .Replaced && !style.margin.left.isAuto() && !style.margin.right.isAuto()) {
                const eff_j_stretch_pct = (style.justify_self == .Stretch)
                    || (style.justify_self == .Auto
                        && (parent_justify_items == .Normal || parent_justify_items == .Auto || parent_justify_items == .Stretch));
                if (!eff_j_stretch_pct) {
                    grid_pct_rec.orig_justify_self = style.justify_self;
                    grid_pct_rec.restore_justify_self = true;
                    if (parent_is_vert_wm) {
                        style.align_self = .Stretch;
                    } else {
                        style.justify_self = .Stretch;
                    }
                }
            }
        }

        if (def_row) {
            if (ph := parent_avail_h) {
                if (std.math.isFinite(ph) && ph >= 0.0) {
                    if (style.size.height.kind == .Percent) {
                        style.size.height = taffy.Dimension.length(style.size.height.value * ph);
                    }
                    if (style.min_size.height.kind == .Percent) {
                        style.min_size.height = taffy.Dimension.length(style.min_size.height.value * ph);
                    }
                    if (style.max_size.height.kind == .Percent) {
                        style.max_size.height = taffy.Dimension.length(style.max_size.height.value * ph);
                    }
                }
            }
        } else if (!def_row && parent_grid_rows >= 1 && (parent_avail_h != null || is_subgrid_cols || is_subgrid_rows || (node.kind == .Replaced && style.size.height.kind == .Percent))) {
            let deferred_h_pct = false;
            if (has_gp && gp_val.height_calc.hasPctDependency()) {
                grid_pct_rec.calc_h = gp_val.height_calc;
                style.size.height = taffy.Dimension.auto();
                has_grid_pct_rec = true;
                deferred_h_pct = true;
            } else if (style.size.height.kind == .Percent) {
                grid_pct_rec.pct_h = style.size.height.value;
                style.size.height = taffy.Dimension.auto();
                has_grid_pct_rec = true;
                deferred_h_pct = true;
            }
            if (has_gp && gp_val.min_height_calc.hasPctDependency()) {
                grid_pct_rec.calc_min_h = gp_val.min_height_calc;
                style.min_size.height = taffy.Dimension.length(0.0);
                has_grid_pct_rec = true;
                deferred_h_pct = true;
            } else if (style.min_size.height.kind == .Percent) {
                grid_pct_rec.pct_min_h = style.min_size.height.value;
                style.min_size.height = taffy.Dimension.length(0.0);
                has_grid_pct_rec = true;
                deferred_h_pct = true;
            }
            if (has_gp && gp_val.max_height_calc.hasPctDependency()) {
                grid_pct_rec.calc_max_h = gp_val.max_height_calc;
                style.max_size.height = taffy.Dimension.auto();
                has_grid_pct_rec = true;
                deferred_h_pct = true;
            } else if (style.max_size.height.kind == .Percent) {
                grid_pct_rec.pct_max_h = style.max_size.height.value;
                style.max_size.height = taffy.Dimension.auto();
                has_grid_pct_rec = true;
                deferred_h_pct = true;
            }
            if (deferred_h_pct && node.kind != .Replaced && !style.margin.top.isAuto() && !style.margin.bottom.isAuto()) {
                const eff_a_stretch_pct = (style.align_self == .Stretch)
                    || (style.align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch));
                if (!eff_a_stretch_pct) {
                    grid_pct_rec.orig_align_self = style.align_self;
                    grid_pct_rec.restore_align_self = true;
                    if (parent_is_vert_wm) {
                        style.justify_self = .Stretch;
                    } else {
                        style.align_self = .Stretch;
                    }
                }
            }
        }

        // CSS Grid §6.6: Automatic minimum size is clamped by fixed max track sizing functions (e.g. `minmax(auto, 0px)`).
        if (zero_max_col && node.kind != .Replaced && style.size.width.isAuto() && style.min_size.width.isAuto()
            && !style.margin.left.isAuto() && !style.margin.right.isAuto())
        {
            const eff_j_stretch = (style.justify_self == .Stretch)
                || (style.justify_self == .Auto
                    && (parent_justify_items == .Normal || parent_justify_items == .Auto || parent_justify_items == .Stretch));
            if (eff_j_stretch) {
                style.min_size.width = taffy.Dimension.length(0.0);
                if (style.overflow.x == .Visible) {
                    style.overflow.x = .Hidden;
                }
            }
        }
        if (zero_max_row && node.kind != .Replaced && style.size.height.isAuto() && style.min_size.height.isAuto()
            && !style.margin.top.isAuto() && !style.margin.bottom.isAuto())
        {
            const eff_a_stretch = (style.align_self == .Stretch)
                || (style.align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch));
            if (eff_a_stretch) {
                style.min_size.height = taffy.Dimension.length(0.0);
                if (style.overflow.y == .Visible) {
                    style.overflow.y = .Hidden;
                }
            }
        }

        // CSS Grid §6.1 / Writing Modes: When an orthogonal vertical-writing-mode grid item
        // has `height: auto` and is stretched into a definite row track (e.g. `grid-auto-rows: 50px`
        // or a single implicit `auto` row stretched to a definite grid height),
        // materialize its definite stretched height so vertical text wraps at the row track height
        // during column track sizing.
        if ((def_row || (parent_grid_flags & 64) != 0) && node.kind != .Replaced && style.size.height.isAuto()
            && !style.margin.top.isAuto() && !style.margin.bottom.isAuto())
        {
            const item_wm_g = td_getNodeWritingMode(ctx, if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node);
            if (item_wm_g == .VerticalLr || item_wm_g == .VerticalRl) {
                const eff_a_stretch_v = if (parent_is_vert_wm)
                    ((style.justify_self == .Stretch)
                        || (style.justify_self == .Auto && (parent_justify_items == .Normal || parent_justify_items == .Auto || parent_justify_items == .Stretch)))
                else
                    ((style.align_self == .Stretch)
                        || (style.align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch)));
                if (eff_a_stretch_v) {
                    if (ph := parent_avail_h) {
                        if (std.math.isFinite(ph) && ph >= 0.0) {
                            const m_basis_v = if (std.math.isFinite(parent_avail_w)) parent_avail_w else 0.0;
                            const mt_v = style.margin.top.resolveOrZero(m_basis_v);
                            const mb_v = style.margin.bottom.resolveOrZero(m_basis_v);
                            const pb_h_v: f32 = if (style.box_sizing == .ContentBox)
                                (style.padding.top.resolveOrZero(m_basis_v) + style.padding.bottom.resolveOrZero(m_basis_v)
                                    + style.border.top.resolveOrZero(m_basis_v) + style.border.bottom.resolveOrZero(m_basis_v))
                            else
                                0.0;
                            style.size.height = taffy.Dimension.length(@max(0.0, ph - mt_v - mb_v - pb_h_v));
                        }
                    }
                }
            }
        }

        // CSS Align 3 / CSS Grid §10.6: Intercept grid item baseline alignment so Pass 2 applies
        // true first/last text baseline shims instead of Taffy's synthesized bottom-edge fallback.
        let parent_grid_is_vert = false;
        let parent_grid_is_vrl = false;
        if (node.parent != NULL_BOX_ID && @as(usize, node.parent) < ctx.box_tree.nodes.items.len) {
            const pg_node = &ctx.box_tree.nodes.items[@as(usize, node.parent)];
            const pg_dom = if (pg_node.dom_node != NULL_NODE) pg_node.dom_node else pg_node.owner_dom_node;
            const pg_wm = td_getNodeWritingMode(ctx, pg_dom);
            parent_grid_is_vrl = (pg_wm == .VerticalRl);
            parent_grid_is_vert = (pg_wm == .VerticalLr || parent_grid_is_vrl);
        }
        let eff_is_first_bl = false;
        let eff_is_last_bl = false;
        if (style.align_self != .Auto) {
            eff_is_first_bl = (style.align_self == .Baseline);
            eff_is_last_bl = (style.align_self == .LastBaseline);
        } else if (pai := parent_align_items) {
            eff_is_first_bl = (pai == .Baseline);
            eff_is_last_bl = (pai == .LastBaseline);
        }
        const align_no_auto_m = if (parent_grid_is_vert)
            (!style.margin.left.isAuto() && !style.margin.right.isAuto())
        else
            (!style.margin.top.isAuto() && !style.margin.bottom.isAuto());
        if ((eff_is_first_bl || eff_is_last_bl) && align_no_auto_m) {
            // CSS Align 3 §9.3: Grid items whose block size depends on an intrinsically-sized
            // row track (e.g. percentage height in an `auto` row) do not participate in baseline
            // alignment and fall back to start/end alignment.
            const has_cyclic_pct_align = if (parent_grid_is_vert)
                (!def_col && (style.size.width.kind == .Percent || grid_pct_rec.pct_w != null))
            else
                (!def_row && (style.size.height.kind == .Percent || grid_pct_rec.pct_h != null));
            if (has_cyclic_pct_align) {
                if (parent_grid_is_vert) {
                    const item_eff_dom_ab = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
                    const item_wm_ab = td_getNodeWritingMode(ctx, item_eff_dom_ab);
                    const want_phys_right_ab = if (item_wm_ab == .VerticalRl)
                        !eff_is_last_bl
                    else if (item_wm_ab == .VerticalLr)
                        eff_is_last_bl
                    else
                        (if (parent_grid_is_vrl) !eff_is_last_bl else eff_is_last_bl);
                    style.align_self = if (want_phys_right_ab != parent_grid_is_vrl) .End else .Start;
                } else {
                    style.align_self = if (eff_is_last_bl) .End else .Start;
                }
            }
        }
        let eff_j_first_bl = false;
        let eff_j_last_bl = false;
        if (style.justify_self != .Auto) {
            eff_j_first_bl = (style.justify_self == .Baseline);
            eff_j_last_bl = (style.justify_self == .LastBaseline);
        } else {
            eff_j_first_bl = (parent_justify_items == .Baseline);
            eff_j_last_bl = (parent_justify_items == .LastBaseline);
        }
        const justify_no_auto_m = if (parent_grid_is_vert)
            (!style.margin.top.isAuto() && !style.margin.bottom.isAuto())
        else
            (!style.margin.left.isAuto() && !style.margin.right.isAuto());
        if ((eff_j_first_bl || eff_j_last_bl) && justify_no_auto_m) {
            const has_cyclic_pct_justify = if (parent_grid_is_vert)
                (!def_row && (style.size.height.kind == .Percent || grid_pct_rec.pct_h != null))
            else
                (!def_col && (style.size.width.kind == .Percent || grid_pct_rec.pct_w != null));
            if (has_cyclic_pct_justify) {
                const item_eff_dom_jb = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
                const item_wm_jb = td_getNodeWritingMode(ctx, item_eff_dom_jb);
                if (!parent_grid_is_vert && (item_wm_jb == .VerticalRl || item_wm_jb == .VerticalLr)) {
                    const want_phys_right = if (item_wm_jb == .VerticalRl) !eff_j_last_bl else eff_j_last_bl;
                    style.justify_self = if (want_phys_right != parent_is_rtl) .End else .Start;
                } else {
                    style.justify_self = if (eff_j_last_bl) .End else .Start;
                }
            }
        }
        // CSS Align 3 §5.3 / §9.2: Block-container grid items with `align-content: baseline` / `last baseline`.
        if (has_gp
            && (gp_val.align_content_kind == .Baseline || gp_val.align_content_kind == .LastBaseline)
            && node.kind != .Replaced
            && !node.style.display.isFlexContainer()
            && !node.style.display.isGridContainer())
        {
            const item_eff_dom_cb = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
            const item_wm_cb = td_getNodeWritingMode(ctx, item_eff_dom_cb);
            const item_is_vert_cb = (item_wm_cb == .VerticalLr || item_wm_cb == .VerticalRl);
            const is_ortho_cb = (item_is_vert_cb != parent_grid_is_vert);
            const already_on_axis = if (is_ortho_cb) is_grid_justify_baseline_item else is_grid_baseline_item;
            if (!already_on_axis) {
                is_grid_content_baseline_item = true;
                is_grid_content_last_baseline = (gp_val.align_content_kind == .LastBaseline);
                is_grid_content_row_axis = is_ortho_cb;
            }
        }
        // CSS Align 3 §5.1 / Writing Modes §7.1: `align-self: self-start / self-end` flips when
        // both the grid container and item are vertical with opposite block flow (`vl` vs `vr`).
        if (has_gp && parent_grid_is_vert && (gp_val.align_self_kind == .SelfStart || gp_val.align_self_kind == .SelfEnd)) {
            const item_eff_dom_ss = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
            const item_wm_ss = td_getNodeWritingMode(ctx, item_eff_dom_ss);
            const item_is_vert_ss = (item_wm_ss == .VerticalLr || item_wm_ss == .VerticalRl);
            if (item_is_vert_ss && (item_wm_ss == .VerticalRl) != parent_grid_is_vrl) {
                if (style.align_self == .Start) {
                    style.align_self = .End;
                } else if (style.align_self == .End) {
                    style.align_self = .Start;
                }
            }
        }
        // CSS Align 3 §5.1 / Writing Modes §7.1: `justify-self: self-start / self-end` flips when
        // a horizontal grid container holds a vertical item whose block-start opposes the grid's
        // inline-start (e.g. `vertical-rl` in `horizontal-tb ltr`, or `vertical-lr` in `rtl`).
        if (has_gp && !parent_grid_is_vert && (gp_val.justify_self_kind == .SelfStart || gp_val.justify_self_kind == .SelfEnd)) {
            const item_eff_dom_js = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
            const item_wm_js = td_getNodeWritingMode(ctx, item_eff_dom_js);
            if (item_wm_js == .VerticalLr || item_wm_js == .VerticalRl) {
                const is_self_end_js = (gp_val.justify_self_kind == .SelfEnd);
                const want_phys_right_js = (item_wm_js == .VerticalRl) != is_self_end_js;
                style.justify_self = if (want_phys_right_js != parent_is_rtl) .End else .Start;
            }
        }
        if (parent_grid_is_vert) {
            if (!has_gp) {
                const tmp_gcol = style.grid_column;
                style.grid_column = style.grid_row;
                style.grid_row = tmp_gcol;
            }
            const tmp_as = style.align_self;
            style.align_self = style.justify_self;
            style.justify_self = tmp_as;
        }
    }

    let cleared_pct_val: f32? = null;
    let cleared_max_pct_val: f32? = null;
    if (parent_avail_h == null && !parent_is_subgrid_rows && style.position != .Absolute && style.position != .Fixed) {
        if (style.size.height.kind == .Percent) {
            let resolved_quirk_h = false;
            if (ctx.doc.in_quirks_mode && !parent_is_flex && !parent_in_grid) {
                if (qh := parent_quirk_avail_h) {
                    if (std.math.isFinite(qh) && qh >= 0.0) {
                        style.size.height = taffy.Dimension.length(style.size.height.value * qh);
                        resolved_quirk_h = true;
                    }
                }
            }
            if (!resolved_quirk_h) {
                if (parent_stretched_box_id != NULL_BOX_ID) {
                    cleared_pct_val = style.size.height.value;
                }
                style.size.height = taffy.Dimension.auto();
            }
        }
        if (style.max_size.height.kind == .Percent) {
            if (parent_stretched_box_id != NULL_BOX_ID) {
                cleared_max_pct_val = style.max_size.height.value;
            }
            style.max_size.height = taffy.Dimension.auto();
        }
    }

    // CSS Grid §11.1 / §12.5: When a non-replaced grid item has an explicit `aspect-ratio`,
    // `width: auto`, and a percentage `height` against a definite grid row area (`parent_avail_h`),
    // materialize the definite height when `justify-self` is NOT stretching so column track sizing
    // transfers it through `aspect-ratio`. When `justify-self` IS stretching (`normal`/`stretch`)
    // against an auto row, clear percentage `height` so stretched width transfers via `aspect-ratio`.
    if (parent_in_grid
        && node.kind != .Replaced
        && style.position != .Absolute
        && style.position != .Fixed
        && style.aspect_ratio != null
        && style.size.width.isAuto()
        && style.size.height.kind == .Percent)
    {
        const item_eff_justify_stretch = ((style.justify_self == .Stretch)
            || (style.justify_self == .Auto
                && (parent_justify_items == .Normal || parent_justify_items == .Auto || parent_justify_items == .Stretch)))
            && !style.margin.left.isAuto()
            && !style.margin.right.isAuto();
        if (!item_eff_justify_stretch) {
            if (ph := parent_avail_h) {
                if (std.math.isFinite(ph) && ph >= 0.0) {
                    style.size.height = taffy.Dimension.length(style.size.height.value * ph);
                }
            }
        } else if (parent_grid_rows == 0) {
            style.size.height = taffy.Dimension.auto();
        }
    }

    // CSS Sizing 3: percentage `min-height` and `max-height` on a flex item in an indefinite-height
    // flex container behave as `0` and `none` (`auto`) respectively.
    if (parent_is_flex && parent_avail_h == null) {
        if (style.min_size.height.kind == .Percent) {
            style.min_size.height = taffy.Dimension.length(0.0);
        }
        if (style.max_size.height.kind == .Percent) {
            style.max_size.height = taffy.Dimension.auto();
        }
    }

    // Clear percentage `top`/`bottom` (and `calc(...)` with percentage) on `position: relative` so Taffy
    // does not resolve them against an indefinite layout height; `td_projectSubtree` resolves them via `block_cb_h`.
    if (node.style.position == .Relative) {
        if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
            if (cv.position.top.kind == .Percent) {
                style.inset.top = taffy.LengthPercentageAuto.auto();
            }
            if (cv.position.bottom.kind == .Percent) {
                style.inset.bottom = taffy.LengthPercentageAuto.auto();
            }
        }
        if (has_gp) {
            if (gp_val.top_calc.hasPctDependency()) {
                style.inset.top = taffy.LengthPercentageAuto.auto();
            }
            if (gp_val.bottom_calc.hasPctDependency()) {
                style.inset.bottom = taffy.LengthPercentageAuto.auto();
            }
            const rel_cb_w = if (std.math.isFinite(parent_cb_w)) parent_cb_w else parent_avail_w;
            if (std.math.isFinite(rel_cb_w)) {
                if (gp_val.left_calc.has_calc) {
                    style.inset.left = taffy.LengthPercentageAuto.length(gp_val.left_calc.resolveSigned(rel_cb_w));
                }
                if (gp_val.right_calc.has_calc) {
                    style.inset.right = taffy.LengthPercentageAuto.length(gp_val.right_calc.resolveSigned(rel_cb_w));
                }
            }
        }
    }

    const cur_avail_w = td_resolveSubtreeAvailWidth(&style, parent_avail_w);
    let cur_cb_w_indefinite = false;
    if (box_id == ctx.box_tree.root) {
        if (has_gp && (gp_val.width_intrinsic == .MinContent || gp_val.width_intrinsic == .MaxContent || gp_val.width_intrinsic == .FitContent)) {
            cur_cb_w_indefinite = true;
        }
    } else if (style.size.width.kind == .Length) {
        cur_cb_w_indefinite = false;
    } else if (style.size.width.kind == .Percent) {
        cur_cb_w_indefinite = parent_cb_w_indefinite || !std.math.isFinite(parent_avail_w);
    } else if (has_gp && (gp_val.width_intrinsic == .MinContent || gp_val.width_intrinsic == .MaxContent || gp_val.width_intrinsic == .FitContent)) {
        cur_cb_w_indefinite = true;
    } else if (has_gp && gp_val.width_calc.has_calc && gp_val.width_calc.hasPctDependency()) {
        cur_cb_w_indefinite = parent_cb_w_indefinite || !std.math.isFinite(parent_avail_w);
    } else if (style.float != .None
        || node.style.display == .InlineBlock
        || node.style.display == .InlineFlex
        || node.style.display == .InlineGrid
        || node.style.display == .InlineTable
        || node.style.display == .Table
        || node.style.display == .TableCell)
    {
        cur_cb_w_indefinite = true;
    } else if (style.position == .Absolute || style.position == .Fixed) {
        if (!style.inset.left.isAuto() && !style.inset.right.isAuto()) {
            cur_cb_w_indefinite = parent_cb_w_indefinite || !std.math.isFinite(parent_avail_w);
        } else {
            cur_cb_w_indefinite = true;
        }
    } else if (parent_is_flex) {
        if (parent_flex_is_row) {
            cur_cb_w_indefinite = true;
        } else {
            const col_stretch = (style.align_self == .Stretch)
                || (style.align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch));
            cur_cb_w_indefinite = if (col_stretch) (parent_cb_w_indefinite || !std.math.isFinite(parent_avail_w)) else true;
        }
    } else if (parent_in_grid && style.position != .Absolute && style.position != .Fixed) {
        cur_cb_w_indefinite = ((parent_grid_flags & 1) == 0);
    } else {
        cur_cb_w_indefinite = parent_cb_w_indefinite || !std.math.isFinite(parent_avail_w);
    }
    let cur_cb_w = parent_cb_w;
    if (std.math.isFinite(parent_cb_w)) {
        const pad_l = style.padding.left.resolveOrZero(parent_cb_w);
        const pad_r = style.padding.right.resolveOrZero(parent_cb_w);
        const bdr_l = style.border.left.resolveOrZero(parent_cb_w);
        const bdr_r = style.border.right.resolveOrZero(parent_cb_w);
        if (w := style.size.width.resolve(parent_cb_w)) {
            if (std.math.isFinite(w) && w >= 0.0) {
                cur_cb_w = if (style.box_sizing == .BorderBox) @max(0.0, w - pad_l - pad_r - bdr_l - bdr_r) else w;
            } else {
                const mar_l = style.margin.left.resolveOrZero(parent_cb_w);
                const mar_r = style.margin.right.resolveOrZero(parent_cb_w);
                cur_cb_w = @max(0.0, parent_cb_w - pad_l - pad_r - bdr_l - bdr_r - mar_l - mar_r);
            }
        } else {
            const mar_l = style.margin.left.resolveOrZero(parent_cb_w);
            const mar_r = style.margin.right.resolveOrZero(parent_cb_w);
            cur_cb_w = @max(0.0, parent_cb_w - pad_l - pad_r - bdr_l - bdr_r - mar_l - mar_r);
        }
    }
    let cur_avail_h = td_resolveSubtreeAvailHeight(&style, parent_avail_w, parent_avail_h);
    if (cur_avail_h == null && is_stretched_item) {
        if (ph := parent_avail_h) {
            if (std.math.isFinite(ph)) {
                const m_basis = if (std.math.isFinite(parent_avail_w)) parent_avail_w else 0.0;
                const mt = style.margin.top.resolveOrZero(m_basis);
                const mb = style.margin.bottom.resolveOrZero(m_basis);
                const pb_h: f32 = if (style.box_sizing == .ContentBox)
                    (style.padding.top.resolveOrZero(m_basis) + style.padding.bottom.resolveOrZero(m_basis)
                        + style.border.top.resolveOrZero(m_basis) + style.border.bottom.resolveOrZero(m_basis))
                else
                    0.0;
                cur_avail_h = @max(0.0, ph - mt - mb - pb_h);
            }
        }
    }
    const cur_is_flex = node.style.display.isFlexContainer();
    const cur_flex_is_row = style.flex_direction == .Row || style.flex_direction == .RowReverse;
    const is_deferred_definite_h_abs = (style.position == .Absolute || style.position == .Fixed)
        && cur_avail_h == null
        && (style.size.height.kind == .Percent
            || (!style.inset.top.isAuto() && !style.inset.bottom.isAuto()));
    const child_stretched_parent_box_id: u32 = if (is_stretched_item || is_definite_col_flex_item || is_deferred_definite_h_abs) box_id else NULL_BOX_ID;
    let cur_quirk_avail_h: f32? = null;
    if (ctx.doc.in_quirks_mode) {
        if (ah := cur_avail_h) {
            if (std.math.isFinite(ah) && ah >= 0.0) {
                cur_quirk_avail_h = ah;
            }
        } else if (qh := parent_quirk_avail_h) {
            if (std.math.isFinite(qh) && qh >= 0.0
                && (node.style.display == .Block || node.style.display == .FlowRoot || node.style.display == .ListItem)
                && !node.style.position.isOutOfFlow()
                && node.style.taffy_style.float == .None)
            {
                const q_basis = if (std.math.isFinite(parent_avail_w)) parent_avail_w else ctx.viewport_w;
                const q_mt = style.margin.top.resolveOrZero(q_basis);
                const q_mb = style.margin.bottom.resolveOrZero(q_basis);
                const q_pt = style.padding.top.resolveOrZero(q_basis);
                const q_pb = style.padding.bottom.resolveOrZero(q_basis);
                const q_bt = style.border.top.resolveOrZero(q_basis);
                const q_bb = style.border.bottom.resolveOrZero(q_basis);
                cur_quirk_avail_h = @max(0.0, qh - q_mt - q_mb - q_pt - q_pb - q_bt - q_bb);
            }
        }
    }
    return TdPreparedNodeStyle{
        style: style,
        is_non_replaced_inline: is_non_replaced_inline,
        before_text: before_text,
        after_text: after_text,
        has_before_pseudo: has_before_pseudo,
        has_after_pseudo: has_after_pseudo,
        before_display: before_display,
        after_display: after_display,
        has_gp: has_gp,
        gp_val: gp_val,
        child_grid_cols: child_grid_cols,
        child_grid_rows: child_grid_rows,
        child_exp_col_lines: child_exp_col_lines,
        child_exp_row_lines: child_exp_row_lines,
        child_col_names: child_col_names,
        child_row_names: child_row_names,
        pct_gap_resolved_w: pct_gap_resolved_w,
        pct_gap_resolved_h: pct_gap_resolved_h,
        orig_css_align_items: orig_css_align_items,
        cur_grid_is_vert_subgrid: cur_grid_is_vert_subgrid,
        cur_grid_pre_transposed: cur_grid_pre_transposed,
        is_subgrid_cols: is_subgrid_cols,
        is_subgrid_rows: is_subgrid_rows,
        orig_width_was_auto: orig_width_was_auto,
        grid_pct_rec: grid_pct_rec,
        has_grid_pct_rec: has_grid_pct_rec,
        is_grid_baseline_item: is_grid_baseline_item,
        is_grid_last_baseline: is_grid_last_baseline,
        is_grid_justify_baseline_item: is_grid_justify_baseline_item,
        is_grid_justify_last_baseline: is_grid_justify_last_baseline,
        is_grid_content_baseline_item: is_grid_content_baseline_item,
        is_grid_content_last_baseline: is_grid_content_last_baseline,
        is_grid_content_row_axis: is_grid_content_row_axis,
        cleared_pct_val: cleared_pct_val,
        cleared_max_pct_val: cleared_max_pct_val,
        cur_avail_w: cur_avail_w,
        cur_cb_w_indefinite: cur_cb_w_indefinite,
        cur_cb_w: cur_cb_w,
        cur_avail_h: cur_avail_h,
        cur_is_flex: cur_is_flex,
        cur_flex_is_row: cur_flex_is_row,
        child_stretched_parent_box_id: child_stretched_parent_box_id,
        cur_quirk_avail_h: cur_quirk_avail_h,
    };
}
