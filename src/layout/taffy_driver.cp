// src/layout/taffy_driver.cp
// End-to-end Moli layout driver facade in pure CP.
// Delegates modular passes to acyclic submodules under `src/layout/td/*.cp` while preserving
// 100% of existing public symbols (`Moli*` types and `computeMoliLayout*` entry points).

import { OwnedBytes, ManagedVec } from "cap:col";
import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { Document, NULL_NODE } from "../dom/dom.cp";
import { NULL_BOX_ID, buildBoxTreeWithListMarkers } from "./box_builder.cp";
import { normalizeBlockInInlineTree } from "./box_retained.cp";
import { PassDiagnostics, roundLayoutToCssSubpixels } from "./taffy_pass.cp";
import { MoliLayoutTree, NULL_BOX } from "./layout_model.cp";
import _ctx_pub from "./td/ctx_measure.cp";
import {
    NULL_TAFFY_NODE,
    ContainingBlockState,
    TaffyDriverCtx,
    td_measureTaffyNodeWithBaselines,
    td_setStylePreservingTracks,
} from "./td/ctx_measure.cp";
import { td_probeAllGridTracks } from "./td/grid.cp";
import {
    td_applyTableCellBaselineAlignment,
    td_applyTextBoxTrim,
    td_applyTableCellContentAlignment,
    td_applyEmptyInlineBlockBaselineAlignment,
    td_applyInlineTableBaselineAlignment,
    td_applyTableCaptionHeight,
    td_isPostLayoutGridPctHeightOnly,
    td_applyPostLayoutGridPctHeight,
    td_resolveGridPctItems,
    td_applyGridBaselineAlignment,
    td_applyVerticalIfcBaselineAlignment,
    td_applyAnchorPositioning,
} from "./td/post_align_anchor.cp";
import { td_buildTaffySubtree } from "./td/build_tree.cp";
import {
    td_balanceAutoMulticolContainers,
    td_layoutMulticolBoxes,
    td_parsePageContentHeight,
    td_layoutPagedRowFlexboxes,
    td_layoutRubyBoxes,
    td_refreshAllScrollMetrics,
} from "./td/fragment_ruby.cp";
import {
    td_layoutVerticalMultiLineIfc,
    td_layoutHorizontalMultiLineIfc,
} from "./td/ifc.cp";
import { td_projectSubtree } from "./td/project.cp";

// ============================================================================
// Public Type Re-exports (100% API compatibility)
// ============================================================================

pub const MoliIntrinsicKind = _ctx_pub.MoliIntrinsicKind;
pub const MoliAlignKind = _ctx_pub.MoliAlignKind;
pub const MoliContentAlignKind = _ctx_pub.MoliContentAlignKind;
pub const MoliCalcDim = _ctx_pub.MoliCalcDim;
pub const MoliGridItemPlacement = _ctx_pub.MoliGridItemPlacement;
pub const MoliGridUsedTracks = _ctx_pub.MoliGridUsedTracks;

/// Executes the full 5-stage Moli browser layout pipeline:
/// 1. Builds the normalized Arena `BoxTree` from DOM + `stylo.ComputedValues`.
/// 2. Mirrors `BoxTree` into `taffy.TaffyTree` with intrinsic leaf sizing and Grid track injection.
/// 3. Computes full Block / Flexbox / Grid / Table layout via Taffy.
/// 4. Projects local coordinates to viewport space with positioning, stacking contexts, and transforms.
/// 5. Refreshes scroll/overflow metrics and populates `MoliLayoutTree.stats`.
pub fn computeMoliLayout(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    viewport_w: f32,
    viewport_h: f32,
): MoliLayoutTree! {
    return computeMoliLayoutWithExtras(allocator, doc, styles, [], viewport_w, viewport_h);
}

/// Extended Moli layout pipeline entry point accepting optional per-DOM-node grid placements.
pub fn computeMoliLayoutWithExtras(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    grid_placements: []const MoliGridItemPlacement,
    viewport_w: f32,
    viewport_h: f32,
): MoliLayoutTree! {
    return computeMoliLayoutWithGridTracks(allocator, doc, styles, grid_placements, [], viewport_w, viewport_h);
}

/// Extended Moli layout pipeline entry point also outputting resolved Grid column/row track sizes.
pub fn computeMoliLayoutWithGridTracks(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    grid_placements: []const MoliGridItemPlacement,
    grid_tracks_out: []MoliGridUsedTracks,
    viewport_w: f32,
    viewport_h: f32,
): MoliLayoutTree! {
    return computeMoliLayoutWithGridTracksAndSticky(
        allocator,
        doc,
        styles,
        grid_placements,
        grid_tracks_out,
        viewport_w,
        viewport_h,
        [],
        "",
    );
}

/// Extended Moli layout pipeline entry point with sticky scrollbar mask for container query convergence.
pub fn computeMoliLayoutWithGridTracksAndSticky(
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    grid_placements: []const MoliGridItemPlacement,
    grid_tracks_out: []MoliGridUsedTracks,
    viewport_w: f32,
    viewport_h: f32,
    sticky_sb: []const u8,
    doc_url: []const u8,
): MoliLayoutTree! {
    const eff_vw: f32 = if (std.math.isFinite(viewport_w) && viewport_w > 0.0) viewport_w else 1280.0;
    const eff_vh: f32 = if (std.math.isFinite(viewport_h) && viewport_h > 0.0) viewport_h else 800.0;

    // Step 1: Build normalized BoxTree.
    let caption_flags = ManagedVec<bool>.init(allocator);
    defer caption_flags.deinit();
    let replaced_content_flags = ManagedVec<bool>.init(allocator);
    defer replaced_content_flags.deinit();
    let row_group_flags = OwnedBytes.init(allocator);
    defer row_group_flags.deinit();
    let list_item_flags = ManagedVec<bool>.init(allocator);
    defer list_item_flags.deinit();
    let marker_texts = ManagedVec<[]const u8>.init(allocator);
    defer marker_texts.deinit();
    let marker_font_sizes = ManagedVec<f32>.init(allocator);
    defer marker_font_sizes.deinit();
    if (grid_placements.len > 0) {
        caption_flags.reserve(grid_placements.len)?;
        replaced_content_flags.reserve(grid_placements.len)?;
        row_group_flags.reserve(grid_placements.len)?;
        list_item_flags.reserve(grid_placements.len)?;
        marker_texts.reserve(grid_placements.len)?;
        marker_font_sizes.reserve(grid_placements.len)?;
        let cfi: usize = 0;
        while (cfi < grid_placements.len) : (cfi += 1) {
            caption_flags.push(grid_placements[cfi].is_table_caption)?;
            replaced_content_flags.push(grid_placements[cfi].content_url.len > 0)?;
            row_group_flags.appendByte(grid_placements[cfi].table_row_group_kind)?;
            list_item_flags.push(grid_placements[cfi].is_list_item)?;
            marker_texts.push(grid_placements[cfi].marker_resolved_content)?;
            marker_font_sizes.push(grid_placements[cfi].marker_font_size_px)?;
        }
    }
    let box_tree = buildBoxTreeWithListMarkers(allocator, doc, styles, caption_flags.items, replaced_content_flags.items, row_group_flags.items, list_item_flags.items, marker_texts.items, marker_font_sizes.items)?;
    defer box_tree.deinit();
    * = normalizeBlockInInlineTree(allocator, &box_tree)?;

    let layout_tree = MoliLayoutTree.init(allocator, eff_vw, eff_vh)?;
    errdefer layout_tree.deinit();

    if (box_tree.root == NULL_BOX_ID || box_tree.nodes.items.len <= 1) {
        layout_tree.stats.total_boxes = 0;
        layout_tree.stats.taffy_nodes = 0;
        layout_tree.stats.inline_runs = 0;
        layout_tree.stats.viewport_width = eff_vw;
        layout_tree.stats.viewport_height = eff_vh;
        return layout_tree;
    }

    // Step 2: Mirror BoxTree into TaffyTree + intrinsic leaf measurement.
    let ctx = TaffyDriverCtx{
        allocator: allocator,
        doc: doc,
        styles: styles,
        grid_placements: grid_placements,
        grid_tracks_out: grid_tracks_out,
        sticky_sb: sticky_sb,
        box_tree: &box_tree,
        taffy_tree: taffy.TaffyTree.initWithAllocator(std.heap.c_allocator),
        viewport_w: eff_vw,
        viewport_h: eff_vh,
        page_content_height: td_parsePageContentHeight(doc),
        doc_url: doc_url,
    };
    defer ctx.deinit();

    const box_count = box_tree.nodes.items.len;
    ctx.box_to_taffy.reserve(box_count)?;
    ctx.box_row_wrapper.reserve(box_count)?;
    ctx.box_flat_ifc_flex.reserve(box_count)?;
    ctx.box_before_tid.reserve(box_count)?;
    ctx.box_baseline.reserve(box_count)?;
    ctx.box_line_height.reserve(box_count)?;
    ctx.box_va_shift.reserve(box_count)?;
    let k: usize = 0;
    while (k < box_count) : (k += 1) {
        ctx.box_to_taffy.appendAssumeCapacity(NULL_TAFFY_NODE);
        ctx.box_row_wrapper.appendAssumeCapacity(NULL_TAFFY_NODE);
        ctx.box_flat_ifc_flex.appendAssumeCapacity(NULL_TAFFY_NODE);
        ctx.box_before_tid.appendAssumeCapacity(NULL_TAFFY_NODE);
        ctx.box_baseline.appendAssumeCapacity(-1.0);
        ctx.box_line_height.appendAssumeCapacity(-1.0);
        ctx.box_va_shift.appendAssumeCapacity(0.0);
    }

    const root_taffy = td_buildTaffySubtree(&ctx, box_tree.root, eff_vw, eff_vw, eff_vh, 0, 0, 0, 0, [], [], false, false, false, false, true, null, .Normal, false, .Normal, false, false, NULL_BOX_ID, 0, eff_vh, false, 0)?;

    // Step 3: Execute Taffy full layout algorithm.
    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;
    const root_avail = TSize<TAvail>{
        width: TAvail.definite(eff_vw),
        height: TAvail.definite(eff_vh),
    };
    ctx.taffy_tree.computeLayoutWithBaselines(root_taffy, root_avail, td_measureTaffyNodeWithBaselines, null)?;

    // Second pass for:
    // (a) `flex-direction: column; flex-wrap: wrap` with `height: auto` and definite `max-height`;
    // (b) percentage-height children of stretched flex/grid items in indefinite-height containers;
    let needs_relayout = false;
    if (td_applyTableCellBaselineAlignment(&ctx)?) {
        needs_relayout = true;
    }
    if (td_applyInlineTableBaselineAlignment(&ctx)?) {
        needs_relayout = true;
    }
    if (td_applyEmptyInlineBlockBaselineAlignment(&ctx)?) {
        needs_relayout = true;
    }
    if (td_applyTableCaptionHeight(&ctx)?) {
        needs_relayout = true;
    }
    if (td_resolveGridPctItems(&ctx)?) {
        needs_relayout = true;
    }
    if (td_applyGridBaselineAlignment(&ctx)?) {
        needs_relayout = true;
    }
    if (td_applyVerticalIfcBaselineAlignment(&ctx)?) {
        needs_relayout = true;
    }
    if (ctx.multicol_boxes.items.len > 0) {
        if (td_balanceAutoMulticolContainers(&ctx)?) {
            needs_relayout = true;
        }
    }
    for (tid of ctx.box_to_taffy.items) {
        if (tid == NULL_TAFFY_NODE) continue;
        const st = ctx.taffy_tree.style(tid) catch continue;
        if (st.display == .Flex
            && (st.flex_direction == .Column || st.flex_direction == .ColumnReverse)
            && st.flex_wrap != .NoWrap
            && st.size.height.isAuto()
            && st.max_size.height.kind == .Length
            && ctx.taffy_tree.childCount(tid) > 1)
        {
            const lay = ctx.taffy_tree.layout(tid) catch continue;
            const inset_h: f32 = if (st.box_sizing == .ContentBox)
                lay.border.top + lay.border.bottom + lay.padding.top + lay.padding.bottom
            else
                0.0;
            if (lay.size.height - inset_h >= st.max_size.height.value - 0.01) {
                let mut_st = st;
                mut_st.size.height = st.max_size.height;
                td_setStylePreservingTracks(&ctx, tid, mut_st)?;
                needs_relayout = true;
            }
        }
    }
    if (ctx.cleared_pct_heights.items.len > 0) {
        for (cph of ctx.cleared_pct_heights.items) {
            if (@as(usize, cph.stretched_box_id) < ctx.box_to_taffy.items.len) {
                const anc_tid = ctx.box_to_taffy.items[@as(usize, cph.stretched_box_id)];
                if (anc_tid != NULL_TAFFY_NODE) {
                    const anc_lay = ctx.taffy_tree.layout(anc_tid) catch continue;
                    const anc_st = ctx.taffy_tree.style(anc_tid) catch continue;
                    if (anc_st.size.height.isAuto()) {
                        const inset_h: f32 = if (anc_st.box_sizing == .ContentBox)
                            anc_lay.border.top + anc_lay.border.bottom + anc_lay.padding.top + anc_lay.padding.bottom
                        else
                            0.0;
                        let mut_anc = anc_st;
                        mut_anc.size.height = taffy.Dimension.length(@max(0.0, anc_lay.size.height - inset_h));
                        td_setStylePreservingTracks(&ctx, anc_tid, mut_anc)?;
                    }
                    const child_st = ctx.taffy_tree.style(cph.tid) catch continue;
                    let mut_child = child_st;
                    if (cph.is_max_height) {
                        mut_child.max_size.height = taffy.Dimension.percent(cph.pct);
                    } else if (cph.replaced_auto_width) {
                        const anc_inner_h = @max(0.0, anc_lay.size.height - anc_lay.border.top - anc_lay.border.bottom - anc_lay.padding.top - anc_lay.padding.bottom);
                        const new_h = cph.pct * anc_inner_h;
                        mut_child.size.height = taffy.Dimension.length(new_h);
                        if (r := cph.aspect_ratio) {
                            if (r > 0.0) {
                                mut_child.size.width = taffy.Dimension.length(new_h * r);
                            }
                        }
                    } else {
                        mut_child.size.height = taffy.Dimension.percent(cph.pct);
                    }
                    td_setStylePreservingTracks(&ctx, cph.tid, mut_child)?;
                    needs_relayout = true;
                }
            }
        }
    }
    if (needs_relayout) {
        ctx.taffy_tree.computeLayoutWithBaselines(root_taffy, root_avail, td_measureTaffyNodeWithBaselines, null)?;
        if (ctx.grid_pct_items.items.len > 0) {
            for (rec of ctx.grid_pct_items.items) {
                if (td_isPostLayoutGridPctHeightOnly(&ctx, rec)) {
                    td_applyPostLayoutGridPctHeight(&ctx, rec);
                }
            }
        }
    }

    // Step 4: Project Taffy results into MoliLayoutTree with positioning, stacking & transforms.
    const initial_cb = ContainingBlockState{
        fixed_origin_x: 0.0,
        fixed_origin_y: 0.0,
        fixed_width: eff_vw,
        fixed_height: eff_vh,
        abs_origin_x: 0.0,
        abs_origin_y: 0.0,
        abs_width: eff_vw,
        abs_height: eff_vh,
    };
    td_projectSubtree(
        &ctx,
        &layout_tree,
        box_tree.root,
        NULL_BOX,
        NULL_TAFFY_NODE,
        0.0,
        0.0,
        initial_cb,
        .Block,
        null,
        true,
        eff_vh,
        true,
        0,
    )?;

    // Step 4a: Position CSS Ruby annotation boxes (`<rt>` / `<rtc>`) and expand enclosing blocks.
    td_layoutRubyBoxes(&ctx, &layout_tree);

    // Step 4a1: Flow multi-line vertical & horizontal IFC containers (with nested inline elements) across lines
    // and recompute fragmented inline containing blocks for abspos descendants.
    td_layoutVerticalMultiLineIfc(&ctx, &layout_tree);
    td_layoutHorizontalMultiLineIfc(&ctx, &layout_tree);

    // Step 4a1b: Align table-cell (`<td>`/`<th>`) in-flow children per `vertical-align` & `text-align`.
    td_applyTableCellContentAlignment(&ctx, &layout_tree);

    // Step 4a2: Position CSS Multi-column container children across columns (with `break-inside: avoid`).
    if (ctx.multicol_boxes.items.len > 0) {
        td_layoutMulticolBoxes(&ctx, &layout_tree);
    }

    // Step 4a2b: Paginate horizontal row flex containers under explicit `@page { size: ... }`.
    td_layoutPagedRowFlexboxes(&ctx, &layout_tree);

    // Step 4a2c: Apply CSS Inline 3 `text-box-trim` half-leading trimming.
    td_applyTextBoxTrim(&ctx, &layout_tree);

    // Step 4a3: Resolve CSS Anchor Positioning (anchor-name, anchor(), anchor-size(), @position-try).
    td_applyAnchorPositioning(&ctx, &layout_tree) catch {};

    // Step 4b0: Record computed `::before` pseudo-element rects before track probes mutate children.
    if (ctx.grid_tracks_out.len > 0) {
        let pbi: usize = 0;
        while (pbi < ctx.box_before_tid.items.len) : (pbi += 1) {
            const b_tid = ctx.box_before_tid.items[pbi];
            if (b_tid == NULL_TAFFY_NODE) continue;
            const bnode = &ctx.box_tree.nodes.items[pbi];
            if (bnode.dom_node == NULL_NODE) continue;
            const pdom_idx: usize = @as(usize, bnode.dom_node);
            if (pdom_idx >= ctx.grid_tracks_out.len) continue;
            if (bl := ctx.taffy_tree.layout(b_tid) catch null) {
                let gt_ref = &ctx.grid_tracks_out[pdom_idx];
                gt_ref.has_before_pseudo_rect = true;
                gt_ref.before_pseudo_x = bl.location.x;
                gt_ref.before_pseudo_y = bl.location.y;
                gt_ref.before_pseudo_w = if (bl.size.width > 0.0) bl.size.width else 0.0;
                gt_ref.before_pseudo_h = if (bl.size.height > 0.0) bl.size.height else 0.0;
            }
        }
        let mi: usize = 0;
        while (mi < ctx.box_tree.nodes.items.len) : (mi += 1) {
            const bnode = &ctx.box_tree.nodes.items[mi];
            if (bnode.kind != .ListMarker || bnode.owner_dom_node == NULL_NODE) continue;
            if (mi >= ctx.box_to_taffy.items.len) continue;
            const b_tid = ctx.box_to_taffy.items[mi];
            if (b_tid == NULL_TAFFY_NODE) continue;
            const mdom_idx: usize = @as(usize, bnode.owner_dom_node);
            if (mdom_idx >= ctx.grid_tracks_out.len) continue;
            if (ml := ctx.taffy_tree.layout(b_tid) catch null) {
                let gt_ref = &ctx.grid_tracks_out[mdom_idx];
                gt_ref.has_list_marker_rect = true;
                gt_ref.list_marker_x = ml.location.x;
                gt_ref.list_marker_y = ml.location.y;
                gt_ref.list_marker_w = if (ml.size.width > 0.0) ml.size.width else 0.0;
                gt_ref.list_marker_h = if (ml.size.height > 0.0) ml.size.height else 0.0;
                gt_ref.list_marker_outside = bnode.outside_list_marker;
                gt_ref.list_marker_font_size = bnode.style.parley_style.font_size;
            }
        }
    }

    // Step 4b: Probe exact used Grid track sizes into `grid_tracks_out`.
    td_probeAllGridTracks(&ctx, &layout_tree)?;

    // Step 5: Subpixel-round geometry first, then refresh overflow/scroll metrics
    // (syncBoxesFromBorderBox inside rounding resets scroll.client_width/height).
    let _round_diag = PassDiagnostics.init(allocator);
    roundLayoutToCssSubpixels(&layout_tree, &_round_diag);
    td_refreshAllScrollMetrics(&ctx, &layout_tree);
    layout_tree.stats.total_boxes = layout_tree.boxCount();
    layout_tree.stats.taffy_nodes = ctx.stats.taffy_nodes;
    layout_tree.stats.inline_runs = ctx.stats.inline_runs;
    layout_tree.stats.viewport_width = eff_vw;
    layout_tree.stats.viewport_height = eff_vh;

    return layout_tree;
}
