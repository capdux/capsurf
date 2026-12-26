// src/layout/td/project_oof.cp
// Out-of-flow abspos/fixed resolution, relative offsets, inline-abs static pos, and float clearance helpers.

import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { NodeId, NULL_NODE } from "../../dom/dom.cp";
import { LayoutDisplay, ResolvedLayoutStyle } from "../style_bridge.cp";
import { BoxNode, BoxKind, NULL_BOX_ID } from "../box_builder.cp";
import { MoliLayoutTree, LayoutNodeKind, NULL_BOX, NULL_DOM_NODE } from "../layout_model.cp";
import {
    NULL_TAFFY_NODE,
    MAX_DRIVER_DEPTH,
    MoliAlignKind,
    MoliGridItemPlacement,
    TaffyDriverCtx,
    td_eqlIgnoreCaseAscii,
    td_getComputedValues,
    td_measureTaffyNodeWithBaselines,
    td_setStylePreservingTracks,
} from "./ctx_measure.cp";
import { td_resolveTrackBound, td_resolveDefiniteTrackSize } from "./grid.cp";
import { td_resolveDimValue } from "./measure_replaced.cp";
import { td_isContentIntrinsic, td_measureContentSize } from "./build_style.cp";

pub fn td_mapBoxKindToLayoutKind(kind: BoxKind, display: LayoutDisplay): LayoutNodeKind {
    if (display == .ListItem) {
        return LayoutNodeKind.ListItem;
    }
    switch (kind) {
        .Block => return LayoutNodeKind.Block,
        .Inline, .AnonymousInline => return LayoutNodeKind.Inline,
        .AnonymousBlock => return LayoutNodeKind.AnonymousBlock,
        .Text, .GeneratedContent, .ListMarker => return LayoutNodeKind.TextRun,
        .Replaced => return LayoutNodeKind.Replaced,
        .Table, .TableRowGroup, .TableCaption => return LayoutNodeKind.Table,
        .TableRow => return LayoutNodeKind.TableRow,
        .TableCell => return LayoutNodeKind.TableCell,
    }
}

/// Computes the CSS 2D transform matrix array `[a, b, c, d, e, f]` if present on `style`.
pub fn td_extractTransformMatrix(style: *const ResolvedLayoutStyle): [6]f32 {
    if (t := style.transform_2d) {
        const m: [6]f32 = [t.a, t.b, t.c, t.d, t.e, t.f];
        return m;
    }
    const id: [6]f32 = [1.0, 0.0, 0.0, 1.0, 0.0, 0.0];
    return id;
}

struct OofProjectionResult {
    abs_x: f32,
    abs_y: f32,
    box_w: f32,
    box_h: f32,
}

struct GridAxisRange {
    origin: f32,
    size: f32,
}

pub fn td_axisHasIntrinsicOrRepeat(tracks: []const taffy.TrackSizingFunction): bool {
    for (tf of tracks) {
        if (tf.kind == .RepeatCount || tf.kind == .RepeatAutoFill || tf.kind == .RepeatAutoFit) return true;
        if (tf.kind == .Auto || tf.kind == .MinContent || tf.kind == .MaxContent || tf.kind == .FitContentPx || tf.kind == .FitContentPercent) return true;
    }
    return false;
}

pub fn td_resolveGridAxisForDescendant(
    tracks: []const taffy.TrackSizingFunction,
    gap_lp: taffy.LengthPercentage,
    pad_origin: f32,
    pad_size: f32,
    content_origin: f32,
    content_size: f32,
    placement_start: taffy.GridPlacement,
    placement_end: taffy.GridPlacement,
    justify_content: taffy.JustifyContent?,
    align_content: taffy.AlignContent?,
    is_column: bool,
    is_rtl: bool,
): GridAxisRange {
    const n = tracks.len;
    if (n == 0 || n > 64) {
        return GridAxisRange{ origin: pad_origin, size: pad_size };
    }
    if (placement_start.kind == .Auto && placement_end.kind == .Auto) {
        return GridAxisRange{ origin: pad_origin, size: pad_size };
    }

    let sizes: [64]f32 = [0.0; 64];
    let is_fr: [64]bool = [false; 64];
    let fr_vals: [64]f32 = [0.0; 64];
    let fixed_sum: f32 = 0.0;
    let fr_sum: f32 = 0.0;
    let ti: usize = 0;
    while (ti < n) : (ti += 1) {
        const tf = tracks[ti];
        if (tf.kind == .Fr) {
            is_fr[ti] = true;
            fr_vals[ti] = tf.value;
            fr_sum += tf.value;
        } else if (tf.kind == .MinMax && tf.max_kind == .Fr) {
            is_fr[ti] = true;
            fr_vals[ti] = tf.max_value;
            fr_sum += tf.max_value;
            if (mn := td_resolveTrackBound(tf.min_kind, tf.min_value, content_size)) {
                sizes[ti] = mn;
            }
        } else if (sz := td_resolveDefiniteTrackSize(tf, content_size)) {
            sizes[ti] = sz;
            fixed_sum += sz;
        }
    }

    const base_gap: f32 = switch (gap_lp.kind) {
        .Length => gap_lp.value,
        .Percent => gap_lp.value * content_size,
    };
    const gap_count: f32 = if (n > 1) @as(f32, @floatFromInt(n - 1)) else 0.0;
    const total_base_gap = base_gap * gap_count;
    if (fr_sum > 0.0) {
        const rem = @max(0.0, content_size - fixed_sum - total_base_gap);
        const unit = rem / fr_sum;
        ti = 0;
        while (ti < n) : (ti += 1) {
            if (is_fr[ti]) {
                sizes[ti] = @max(sizes[ti], unit * fr_vals[ti]);
            }
        }
    }

    let total_tracks: f32 = total_base_gap;
    ti = 0;
    while (ti < n) : (ti += 1) {
        total_tracks += sizes[ti];
    }
    const free = content_size - total_tracks;
    let start_off: f32 = 0.0;
    let extra_gap: f32 = 0.0;
    if (is_column) {
        if (jc := justify_content) {
            switch (jc) {
                .End, .FlexEnd => start_off = free,
                .Center => start_off = free * 0.5,
                .SpaceBetween => {
                    if (n > 1 && free > 0.0) extra_gap = free / gap_count;
                }
                .SpaceAround => {
                    if (free > 0.0) {
                        const step = free / @as(f32, @floatFromInt(n));
                        start_off = step * 0.5;
                        extra_gap = step;
                    }
                }
                .SpaceEvenly => {
                    if (free > 0.0) {
                        const step = free / @as(f32, @floatFromInt(n + 1));
                        start_off = step;
                        extra_gap = step;
                    }
                }
                else => {}
            }
        }
    } else {
        if (ac := align_content) {
            switch (ac) {
                .End, .FlexEnd => start_off = free,
                .Center => start_off = free * 0.5,
                .SpaceBetween => {
                    if (n > 1 && free > 0.0) extra_gap = free / gap_count;
                }
                .SpaceAround => {
                    if (free > 0.0) {
                        const step = free / @as(f32, @floatFromInt(n));
                        start_off = step * 0.5;
                        extra_gap = step;
                    }
                }
                .SpaceEvenly => {
                    if (free > 0.0) {
                        const step = free / @as(f32, @floatFromInt(n + 1));
                        start_off = step;
                        extra_gap = step;
                    }
                }
                else => {}
            }
        }
    }

    const eff_gap = base_gap + extra_gap;
    let track_starts: [64]f32 = [0.0; 64];
    let track_ends: [64]f32 = [0.0; 64];
    let cursor: f32 = start_off;
    ti = 0;
    while (ti < n) : (ti += 1) {
        track_starts[ti] = cursor;
        track_ends[ti] = cursor + sizes[ti];
        cursor += sizes[ti] + eff_gap;
    }

    const n_i32: i32 = @intCast(n);
    let s_idx: i32? = null;
    let e_idx: i32? = null;
    if (placement_start.kind == .Line && placement_start.value != 0) {
        const v: i32 = placement_start.value;
        const idx = if (v > 0) (v - 1) else (n_i32 + 1 + v);
        if (idx >= 0 && idx <= n_i32) {
            s_idx = idx;
        }
    }
    if (placement_end.kind == .Line && placement_end.value != 0) {
        const v: i32 = placement_end.value;
        const idx = if (v > 0) (v - 1) else (n_i32 + 1 + v);
        if (idx >= 0 && idx <= n_i32) {
            e_idx = idx;
        }
    }
    if (s_idx != null && placement_end.kind == .Span) {
        const idx = s_idx.? + @as(i32, placement_end.value);
        if (idx >= 0 && idx <= n_i32) {
            e_idx = idx;
        }
    } else if (e_idx != null && placement_start.kind == .Span) {
        const idx = e_idx.? - @as(i32, placement_start.value);
        if (idx >= 0 && idx <= n_i32) {
            s_idx = idx;
        }
    }
    if (s_idx != null && e_idx != null) {
        if (s_idx.? == e_idx.?) {
            // CSS Grid §8.3: If start line equals end line, remove the end line (treated as auto).
            e_idx = null;
        } else if (s_idx.? > e_idx.?) {
            const tmp_i = s_idx;
            s_idx = e_idx;
            e_idx = tmp_i;
        }
    }

    let start_pos: f32 = if (is_rtl) (pad_origin + pad_size) else pad_origin;
    let end_pos: f32 = if (is_rtl) pad_origin else (pad_origin + pad_size);
    if (si := s_idx) {
        const off: f32 = if (si < n_i32) track_starts[@as(usize, @intCast(si))] else track_ends[n - 1];
        start_pos = if (is_rtl) (content_origin + content_size - off) else (content_origin + off);
    }
    if (ei := e_idx) {
        const off: f32 = if (ei == 0) track_starts[0] else track_ends[@as(usize, @intCast(ei - 1))];
        end_pos = if (is_rtl) (content_origin + content_size - off) else (content_origin + off);
    }
    if (is_rtl) {
        const left_e = end_pos;
        const right_e = start_pos;
        return GridAxisRange{ origin: left_e, size: @max(0.0, right_e - left_e) };
    }
    return GridAxisRange{ origin: start_pos, size: @max(0.0, end_pos - start_pos) };
}

pub fn td_alignAbsposInAxis(
    rect_origin: f32,
    rect_size: f32,
    box_size: f32,
    margin_phys_start: f32,
    margin_phys_end: f32,
    self_kind: MoliAlignKind,
    self_safe: bool,
    items_kind: MoliAlignKind,
    items_safe: bool,
    axis_reversed: bool,
    self_reversed: bool,
    is_inline_axis: bool,
    phys_left_is_start: bool,
): f32 {
    const eff_kind = if (self_kind == .Auto) items_kind else self_kind;
    const eff_safe = if (self_kind == .Auto) items_safe else self_safe;
    // 0 = Start, 1 = Center, 2 = End
    let pos_mode: u8 = 0;
    switch (eff_kind) {
        .Auto, .Normal, .Stretch, .Start, .FlexStart, .Baseline => pos_mode = 0,
        .End, .FlexEnd, .LastBaseline => pos_mode = 2,
        .Center => pos_mode = 1,
        .SelfStart => pos_mode = if (self_reversed) 2 else 0,
        .SelfEnd => pos_mode = if (self_reversed) 0 else 2,
        .Left => {
            if (!is_inline_axis) {
                pos_mode = 0;
            } else {
                pos_mode = if (phys_left_is_start) 0 else 2;
            }
        }
        .Right => {
            if (!is_inline_axis) {
                pos_mode = 0;
            } else {
                pos_mode = if (phys_left_is_start) 2 else 0;
            }
        }
    }
    const free = rect_size - box_size - margin_phys_start - margin_phys_end;
    if (eff_safe && free < 0.0) {
        pos_mode = 0;
    }
    if (!axis_reversed) {
        if (pos_mode == 1) return rect_origin + margin_phys_start + free * 0.5;
        if (pos_mode == 2) return rect_origin + margin_phys_start + free;
        return rect_origin + margin_phys_start;
    }
    if (pos_mode == 1) return rect_origin + margin_phys_start + free * 0.5;
    if (pos_mode == 2) return rect_origin + margin_phys_start;
    return rect_origin + margin_phys_start + free;
}

/// Returns whether a box's own axis parallel to the given physical axis (`is_phys_x`) runs
/// in the reversed physical direction (right-to-left for X, bottom-to-top for Y).
pub fn td_boxAxisReversed(wm: u8, is_rtl: bool, is_phys_x: bool): bool {
    if (is_phys_x) {
        if (wm == 0) return is_rtl; // horizontal-tb: X is inline axis
        return wm == 1; // vertical-rl: X is block axis (right-to-left); vertical-lr: left-to-right
    }
    if (wm == 0) return false; // horizontal-tb: Y is block axis (top-to-bottom)
    return is_rtl; // vertical-rl/lr: Y is inline axis (LTR: top-to-bottom, RTL: bottom-to-top)
}

pub fn td_shiftLayoutSubtree(layout_tree: *MoliLayoutTree, lbox_id: u32, dx: f32, dy: f32, depth: u32) {
    if (lbox_id == NULL_BOX || @as(usize, lbox_id) >= layout_tree.boxes.items.len || depth > MAX_DRIVER_DEPTH) {
        return;
    }
    const lb = &layout_tree.boxes.items[@as(usize, lbox_id)];
    lb.border_box.x += dx;
    lb.border_box.y += dy;
    lb.padding_box.x += dx;
    lb.padding_box.y += dy;
    lb.content_box.x += dx;
    lb.content_box.y += dy;
    let cid = lb.first_child;
    let guard: u32 = 0;
    while (cid != NULL_BOX && guard < 4096) : (guard += 1) {
        td_shiftLayoutSubtree(layout_tree, cid, dx, dy, depth + 1);
        cid = layout_tree.boxes.items[@as(usize, cid)].next_sibling;
    }
}

pub fn td_applyGridSafeContentAlignment(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    node: *const BoxNode,
    tid: taffy.NodeId,
    lbox_id: u32,
) {
    if (node.dom_node == NULL_NODE || @as(usize, node.dom_node) >= ctx.grid_placements.len) {
        return;
    }
    const gp = ctx.grid_placements[@as(usize, node.dom_node)];
    const is_align_end_or_center = (gp.align_content_kind == .End || gp.align_content_kind == .FlexEnd || gp.align_content_kind == .Center || gp.align_content_kind == .LastBaseline);
    if (!gp.justify_content_safe && !gp.align_content_safe && !(!gp.is_vertical_wm && is_align_end_or_center)) {
        return;
    }
    const g_style = ctx.taffy_tree.style(tid) catch return;
    const need_auto_h_align = !gp.is_vertical_wm
        && is_align_end_or_center
        && g_style.size.height.isAuto()
        && (!g_style.min_size.height.isAuto() || !g_style.max_size.height.isAuto());
    if (!gp.justify_content_safe && !gp.align_content_safe && !need_auto_h_align) {
        return;
    }
    const lbox = layout_tree.boxes.items[@as(usize, lbox_id)];
    const cb_x = lbox.content_box.x;
    const cb_y = lbox.content_box.y;
    const cb_w = lbox.content_box.width;
    const cb_h = lbox.content_box.height;

    let min_x: f32 = std.math.inf(f32);
    let max_x: f32 = -std.math.inf(f32);
    let min_y: f32 = std.math.inf(f32);
    let max_y: f32 = -std.math.inf(f32);
    let has_inflow = false;
    let c_lbox_id = lbox.first_child;
    let guard: u32 = 0;
    while (c_lbox_id != NULL_BOX && @as(usize, c_lbox_id) < layout_tree.boxes.items.len && guard < 4096) : (guard += 1) {
        const clb = layout_tree.boxes.items[@as(usize, c_lbox_id)];
        let clb_inflow = true;
        if (ccv := td_getComputedValues(ctx.styles, clb.dom_node)) {
            if (ccv.position.position == .Absolute || ccv.position.position == .Fixed) clb_inflow = false;
        }
        if (clb_inflow) {
            has_inflow = true;
            const lx = clb.border_box.x - clb.margin.left;
            const rx = clb.border_box.x + clb.border_box.width + clb.margin.right;
            const ty = clb.border_box.y - clb.margin.top;
            const by = clb.border_box.y + clb.border_box.height + clb.margin.bottom;
            if (lx < min_x) min_x = lx;
            if (rx > max_x) max_x = rx;
            if (ty < min_y) min_y = ty;
            if (by > max_y) max_y = by;
        }
        c_lbox_id = clb.next_sibling;
    }
    if (!has_inflow) return;

    let shift_x: f32 = 0.0;
    let shift_y: f32 = 0.0;
    if (gp.justify_content_safe) {
        const span_w = max_x - min_x;
        let tracks_w = span_w;
        if (g_style.grid_template_columns.len > 0) {
            let all_def = true;
            let s_w: f32 = 0.0;
            for (tf of g_style.grid_template_columns) {
                if (dw := td_resolveDefiniteTrackSize(tf, cb_w)) {
                    s_w += dw;
                } else {
                    all_def = false;
                    break;
                }
            }
            if (all_def) {
                const gap_w: f32 = switch (g_style.gap.width.kind) {
                    .Length => g_style.gap.width.value,
                    .Percent => g_style.gap.width.value * cb_w,
                };
                const ng: f32 = if (g_style.grid_template_columns.len > 1)
                    @as(f32, @floatFromInt(g_style.grid_template_columns.len - 1))
                else
                    0.0;
                tracks_w = s_w + gap_w * ng;
            }
        }
        const free_x = cb_w - tracks_w;
        if (free_x < -0.01) {
            if (!gp.is_rtl && min_x < cb_x - 0.01) {
                shift_x = cb_x - min_x;
            } else if (gp.is_rtl && max_x > cb_x + cb_w + 0.01) {
                shift_x = (cb_x + cb_w) - max_x;
            }
        }
    }
    if (gp.align_content_safe || need_auto_h_align) {
        const span_h = max_y - min_y;
        let tracks_h = span_h;
        if (g_style.grid_template_rows.len > 0) {
            let all_def = true;
            let s_h: f32 = 0.0;
            for (tf of g_style.grid_template_rows) {
                if (dh := td_resolveDefiniteTrackSize(tf, cb_h)) {
                    s_h += dh;
                } else {
                    all_def = false;
                    break;
                }
            }
            if (all_def) {
                const gap_h: f32 = switch (g_style.gap.height.kind) {
                    .Length => g_style.gap.height.value,
                    .Percent => g_style.gap.height.value * cb_h,
                };
                const ng: f32 = if (g_style.grid_template_rows.len > 1)
                    @as(f32, @floatFromInt(g_style.grid_template_rows.len - 1))
                else
                    0.0;
                tracks_h = s_h + gap_h * ng;
            }
        }
        const free_y = cb_h - tracks_h;
        if (need_auto_h_align && @abs(min_y - cb_y) < 0.5) {
            if (free_y > 0.01 || (free_y < -0.01 && !gp.align_content_safe)) {
                shift_y = if (gp.align_content_kind == .Center) (free_y * 0.5) else free_y;
            }
        } else if (gp.align_content_safe && free_y < -0.01 && min_y < cb_y - 0.01) {
            shift_y = cb_y - min_y;
        }
    }
    if (shift_x != 0.0 || shift_y != 0.0) {
        c_lbox_id = lbox.first_child;
        guard = 0;
        while (c_lbox_id != NULL_BOX && @as(usize, c_lbox_id) < layout_tree.boxes.items.len && guard < 4096) : (guard += 1) {
            const clb = layout_tree.boxes.items[@as(usize, c_lbox_id)];
            let clb_inflow = true;
            if (ccv := td_getComputedValues(ctx.styles, clb.dom_node)) {
                if (ccv.position.position == .Absolute || ccv.position.position == .Fixed) clb_inflow = false;
            }
            if (clb_inflow) {
                td_shiftLayoutSubtree(layout_tree, c_lbox_id, shift_x, shift_y, 0);
            }
            c_lbox_id = clb.next_sibling;
        }
    }
}

pub fn td_resolveOofAxisPos(
    cb_origin: f32,
    cb_size: f32,
    static_pos: f32,
    start_px: f32?,
    end_px: f32?,
    margin_start_auto: bool,
    margin_end_auto: bool,
    margin_start: f32,
    margin_end: f32,
    box_size: f32,
): f32 {
    if (s := start_px) {
        if (e := end_px) {
            if (margin_start_auto && margin_end_auto) {
                const free = cb_size - s - e - box_size;
                return cb_origin + s + (if (free > 0.0) free * 0.5 else 0.0);
            }
            if (margin_start_auto) {
                return cb_origin + cb_size - e - box_size - margin_end;
            }
            return cb_origin + s + margin_start;
        }
        return cb_origin + s + margin_start;
    }
    if (e := end_px) {
        return cb_origin + cb_size - e - box_size - margin_end;
    }
    return static_pos;
}

pub fn td_resolveOutOfFlowBox(
    ctx: *TaffyDriverCtx,
    tid: taffy.NodeId,
    node: *const BoxNode,
    parent_x: f32,
    parent_y: f32,
    cb_x: f32,
    cb_y: f32,
    cb_w: f32,
    cb_h: f32,
    is_fixed: bool,
    parent_is_grid: bool,
    t_layout: *taffy.Layout,
): OofProjectionResult! {
    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;

    let top_px: f32? = null;
    let right_px: f32? = null;
    let bottom_px: f32? = null;
    let left_px: f32? = null;
    let has_def_w: bool = false;
    let has_def_h: bool = false;
    let margin_l_auto: bool = false;
    let margin_r_auto: bool = false;
    let margin_t_auto: bool = false;
    let margin_b_auto: bool = false;

    let box_w: f32 = t_layout.size.width;
    let box_h: f32 = t_layout.size.height;
    let static_x: f32 = parent_x + t_layout.location.x;
    const static_y: f32 = parent_y + t_layout.location.y;
    const orig_box_w: f32 = box_w;

    let has_gp_oof: bool = false;
    let gp_oof = MoliGridItemPlacement{};
    if (node.dom_node != NULL_NODE) {
        const gp_idx: usize = @as(usize, node.dom_node);
        if (gp_idx < ctx.grid_placements.len) {
            has_gp_oof = true;
            gp_oof = ctx.grid_placements[gp_idx];
        }
    }

    if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
        top_px = td_resolveDimValue(cv.position.top, cb_h);
        right_px = td_resolveDimValue(cv.position.right, cb_w);
        bottom_px = td_resolveDimValue(cv.position.bottom, cb_h);
        left_px = td_resolveDimValue(cv.position.left, cb_w);
        if (has_gp_oof) {
            if (gp_oof.top_calc.has_calc) { top_px = gp_oof.top_calc.resolveSigned(cb_h); }
            if (gp_oof.bottom_calc.has_calc) { bottom_px = gp_oof.bottom_calc.resolveSigned(cb_h); }
            if (gp_oof.left_calc.has_calc) { left_px = gp_oof.left_calc.resolveSigned(cb_w); }
            if (gp_oof.right_calc.has_calc) { right_px = gp_oof.right_calc.resolveSigned(cb_w); }
        }
        has_def_w = cv.box.width.kind != .Auto;
        has_def_h = cv.box.height.kind != .Auto;
        margin_l_auto = cv.mpb.margin_left.kind == .Auto;
        margin_r_auto = cv.mpb.margin_right.kind == .Auto;
        margin_t_auto = cv.mpb.margin_top.kind == .Auto;
        margin_b_auto = cv.mpb.margin_bottom.kind == .Auto;

        if (cv.box.width.kind == .Percent) {
            if (pw := td_resolveDimValue(cv.box.width, cb_w)) {
                const pad_bdr_w = if (node.style.taffy_style.box_sizing == .ContentBox)
                    t_layout.padding.left + t_layout.padding.right + t_layout.border.left + t_layout.border.right
                else
                    0.0;
                box_w = pw + pad_bdr_w;
            }
        }
        if (cv.box.height.kind == .Percent) {
            if (ph := td_resolveDimValue(cv.box.height, cb_h)) {
                const pad_bdr_h = if (node.style.taffy_style.box_sizing == .ContentBox)
                    t_layout.padding.top + t_layout.padding.bottom + t_layout.border.top + t_layout.border.bottom
                else
                    0.0;
                box_h = ph + pad_bdr_h;
            }
        }

        const is_table_box = (node.style.display == .Table || node.style.display == .InlineTable);
        let is_semi_replaced = false;
        if (node.kind == .Replaced) {
            if (td_eqlIgnoreCaseAscii(node.tag_name, "select")
                || td_eqlIgnoreCaseAscii(node.tag_name, "textarea")
                || td_eqlIgnoreCaseAscii(node.tag_name, "progress")
                || td_eqlIgnoreCaseAscii(node.tag_name, "meter")
                || td_eqlIgnoreCaseAscii(node.tag_name, "button"))
            {
                is_semi_replaced = true;
            } else if (td_eqlIgnoreCaseAscii(node.tag_name, "input")) {
                is_semi_replaced = true;
                if (node.dom_node != NULL_NODE) {
                    if (t_attr := ctx.doc.getAttribute(node.dom_node, "type")) {
                        if (td_eqlIgnoreCaseAscii(t_attr, "checkbox")
                            || td_eqlIgnoreCaseAscii(t_attr, "radio")
                            || td_eqlIgnoreCaseAscii(t_attr, "image"))
                        {
                            is_semi_replaced = false;
                        }
                    }
                }
            }
        }
        const is_replaced_box = (node.kind == .Replaced) && !is_semi_replaced;
        const is_intrinsic_w = has_gp_oof && td_isContentIntrinsic(gp_oof.width_intrinsic);
        const is_intrinsic_h = has_gp_oof && td_isContentIntrinsic(gp_oof.height_intrinsic);
        if (!has_def_w) {
            if (l := left_px) {
                if (r := right_px) {
                    if (!is_table_box && !is_replaced_box && !is_intrinsic_w) {
                        const span_w = cb_w - l - r - t_layout.margin.left - t_layout.margin.right;
                        box_w = if (span_w > 0.0) span_w else 0.0;
                    }
                }
            } else if (!is_fixed && right_px == null && !node.style.display.isGridContainer() && !node.style.display.isFlexContainer()) {
                // Static-position abspos without horizontal insets: avoid wrapping inside a narrower static parent,
                // while still clamping shrink-to-fit width to the containing block's available space (CSS 2.1 §10.3.7).
                const orig_margin_l = t_layout.margin.left;
                const orig_margin_r = t_layout.margin.right;
                const use_def_cb_h = has_gp_oof && gp_oof.writing_mode != 0 && top_px == null && bottom_px == null && cb_h > 0.0 && std.math.isFinite(cb_h);
                const avail_h_val = if (use_def_cb_h) TAvail.definite(cb_h) else TAvail.maxContent();
                const max_avail = TSize<TAvail>{ width: TAvail.maxContent(), height: avail_h_val };
                ctx.taffy_tree.computeLayoutWithBaselines(tid, max_avail, td_measureTaffyNodeWithBaselines, null)?;
                t_layout.* = ctx.taffy_tree.layout(tid)?;
                const max_w = t_layout.size.width;
                const is_rtl = (cv.inherited_box.direction == .Rtl);
                const orig_static_right = static_x + orig_box_w;
                const raw_avail_w = if (parent_is_grid)
                    (cb_w - orig_margin_l - orig_margin_r)
                else if (is_rtl)
                    (orig_static_right - cb_x - orig_margin_l - orig_margin_r)
                else
                    ((cb_x + cb_w) - static_x - orig_margin_l - orig_margin_r);
                const cb_avail_w = if (raw_avail_w > 0.0) raw_avail_w else cb_w;
                let fit_w_floor: f32 = 0.0;
                if (cb_avail_w > 0.0 && std.math.isFinite(cb_avail_w) && max_w > cb_avail_w) {
                    const min_avail = TSize<TAvail>{ width: TAvail.minContent(), height: avail_h_val };
                    ctx.taffy_tree.computeLayoutWithBaselines(tid, min_avail, td_measureTaffyNodeWithBaselines, null)?;
                    const min_lay = ctx.taffy_tree.layout(tid)?;
                    const min_w = min_lay.size.width;
                    const fit_w = @min(max_w, @max(min_w, cb_avail_w));
                    const fit_avail = if (fit_w < max_w)
                        TSize<TAvail>{ width: TAvail.definite(fit_w), height: avail_h_val }
                    else
                        max_avail;
                    ctx.taffy_tree.computeLayoutWithBaselines(tid, fit_avail, td_measureTaffyNodeWithBaselines, null)?;
                    t_layout.* = ctx.taffy_tree.layout(tid)?;
                    if (fit_w < max_w) {
                        fit_w_floor = fit_w;
                    }
                }
                box_w = if (fit_w_floor > 0.0) @max(t_layout.size.width, fit_w_floor) else t_layout.size.width;
                box_h = t_layout.size.height;
                if (is_rtl) {
                    static_x = orig_static_right - box_w;
                }
            }
        }
        if (!has_def_h) {
            if (t := top_px) {
                if (b := bottom_px) {
                    if (!is_table_box && !is_replaced_box && !is_intrinsic_h) {
                        const span_h = cb_h - t - b - t_layout.margin.top - t_layout.margin.bottom;
                        box_h = if (span_h > 0.0) span_h else 0.0;
                        if (has_gp_oof && gp_oof.writing_mode != 0 && !has_def_w && (left_px == null || right_px == null)
                            && !is_table_box && !is_replaced_box && !is_intrinsic_w
                            && !node.style.display.isGridContainer() && !node.style.display.isFlexContainer()
                            && box_h != t_layout.size.height && box_h > 0.0)
                        {
                            if (orig_st := ctx.taffy_tree.style(tid) catch null) {
                                let pinned_st = orig_st;
                                const p_pb_h = if (orig_st.box_sizing == .ContentBox)
                                    (t_layout.padding.top + t_layout.padding.bottom + t_layout.border.top + t_layout.border.bottom)
                                else
                                    0.0;
                                pinned_st.size.height = taffy.Dimension.length(@max(0.0, box_h - p_pb_h));
                                td_setStylePreservingTracks(ctx, tid, pinned_st) catch {};
                                const re_avail = TSize<TAvail>{ width: TAvail.maxContent(), height: TAvail.definite(box_h) };
                                ctx.taffy_tree.computeLayoutWithBaselines(tid, re_avail, td_measureTaffyNodeWithBaselines, null) catch {};
                                if (re_lay := ctx.taffy_tree.layout(tid) catch null) {
                                    t_layout.* = re_lay;
                                    box_w = re_lay.size.width;
                                }
                                td_setStylePreservingTracks(ctx, tid, orig_st) catch {};
                            }
                        }
                    }
                }
            }
        }

        const abs_pad_bdr_w = if (node.style.taffy_style.box_sizing == .ContentBox)
            t_layout.padding.left + t_layout.padding.right + t_layout.border.left + t_layout.border.right
        else
            0.0;
        const abs_pad_bdr_h = if (node.style.taffy_style.box_sizing == .ContentBox)
            t_layout.padding.top + t_layout.padding.bottom + t_layout.border.top + t_layout.border.bottom
        else
            0.0;
        if (max_w := td_resolveDimValue(cv.box.max_width, cb_w)) {
            if (box_w > max_w + abs_pad_bdr_w) { box_w = max_w + abs_pad_bdr_w; }
        }
        if (min_w := td_resolveDimValue(cv.box.min_width, cb_w)) {
            if (box_w < min_w + abs_pad_bdr_w) { box_w = min_w + abs_pad_bdr_w; }
        }
        if (max_h := td_resolveDimValue(cv.box.max_height, cb_h)) {
            if (box_h > max_h + abs_pad_bdr_h) { box_h = max_h + abs_pad_bdr_h; }
        }
        if (min_h := td_resolveDimValue(cv.box.min_height, cb_h)) {
            if (box_h < min_h + abs_pad_bdr_h) { box_h = min_h + abs_pad_bdr_h; }
        }
    }

    if (node.dom_node != NULL_NODE) {
        const gp_idx: usize = @as(usize, node.dom_node);
        if (gp_idx < ctx.grid_placements.len) {
            const gp = ctx.grid_placements[gp_idx];
            const pad_bdr_w = if (node.style.taffy_style.box_sizing == .ContentBox)
                t_layout.padding.left + t_layout.padding.right + t_layout.border.left + t_layout.border.right
            else
                0.0;
            const pad_bdr_h = if (node.style.taffy_style.box_sizing == .ContentBox)
                t_layout.padding.top + t_layout.padding.bottom + t_layout.border.top + t_layout.border.bottom
            else
                0.0;
            if (gp.width_calc.has_calc) {
                box_w = gp.width_calc.resolve(cb_w) + pad_bdr_w;
            }
            if (gp.height_calc.has_calc) {
                box_h = gp.height_calc.resolve(cb_h) + pad_bdr_h;
            }
            if (gp.max_width_calc.has_calc) {
                const mw = gp.max_width_calc.resolve(cb_w) + pad_bdr_w;
                if (box_w > mw) { box_w = mw; }
            }
            if (gp.min_width_calc.has_calc) {
                const mnw = gp.min_width_calc.resolve(cb_w) + pad_bdr_w;
                if (box_w < mnw) { box_w = mnw; }
            }
            if (gp.max_height_calc.has_calc) {
                const mh = gp.max_height_calc.resolve(cb_h) + pad_bdr_h;
                if (box_h > mh) { box_h = mh; }
            }
            if (gp.min_height_calc.has_calc) {
                const mnh = gp.min_height_calc.resolve(cb_h) + pad_bdr_h;
                if (box_h < mnh) { box_h = mnh; }
            }
            if (node.kind != .Replaced && (td_isContentIntrinsic(gp.max_height_intrinsic) || td_isContentIntrinsic(gp.height_intrinsic))) {
                const cur_style = node.style.taffy_style;
                const h_sz = td_measureContentSize(ctx, tid, &cur_style, TAvail.definite(box_w), TAvail.maxContent(), false, true)?;
                if (td_isContentIntrinsic(gp.height_intrinsic)) {
                    box_h = h_sz[1];
                } else if (td_isContentIntrinsic(gp.max_height_intrinsic) && box_h > h_sz[1]) {
                    box_h = h_sz[1];
                }
            }
        }
    }

    if (box_w != t_layout.size.width || box_h != t_layout.size.height) {
        const exact_avail = TSize<TAvail>{
            width: TAvail.definite(box_w),
            height: TAvail.definite(box_h),
        };
        if (orig_style := ctx.taffy_tree.style(tid) catch null) {
            let forced_style = orig_style;
            forced_style.box_sizing = .BorderBox;
            forced_style.size.width = taffy.Dimension.length(box_w);
            forced_style.size.height = taffy.Dimension.length(box_h);
            forced_style.min_size.width = taffy.Dimension.auto();
            forced_style.min_size.height = taffy.Dimension.auto();
            forced_style.max_size.width = taffy.Dimension.auto();
            forced_style.max_size.height = taffy.Dimension.auto();
            td_setStylePreservingTracks(ctx, tid, forced_style)?;
            ctx.taffy_tree.computeLayoutWithBaselines(tid, exact_avail, td_measureTaffyNodeWithBaselines, null)?;
            td_setStylePreservingTracks(ctx, tid, orig_style)?;
        } else {
            ctx.taffy_tree.computeLayoutWithBaselines(tid, exact_avail, td_measureTaffyNodeWithBaselines, null)?;
        }
        t_layout.* = ctx.taffy_tree.layout(tid)?;
    }

    const fallback_x = if (is_fixed && left_px == null && right_px == null)
        static_x
    else if (is_fixed)
        cb_x + t_layout.location.x
    else
        static_x;
    const fallback_y = if (is_fixed && top_px == null && bottom_px == null)
        static_y
    else if (is_fixed)
        cb_y + t_layout.location.y
    else
        static_y;

    const abs_x = td_resolveOofAxisPos(
        cb_x,
        cb_w,
        fallback_x,
        left_px,
        right_px,
        margin_l_auto,
        margin_r_auto,
        t_layout.margin.left,
        t_layout.margin.right,
        box_w,
    );
    const abs_y = td_resolveOofAxisPos(
        cb_y,
        cb_h,
        fallback_y,
        top_px,
        bottom_px,
        margin_t_auto,
        margin_b_auto,
        t_layout.margin.top,
        t_layout.margin.bottom,
        box_h,
    );

    return OofProjectionResult{
        abs_x: abs_x,
        abs_y: abs_y,
        box_w: box_w,
        box_h: box_h,
    };
}

/// Recursively projects Taffy local coordinates into viewport-space `MoliLayoutTree` boxes,
/// applying `position: fixed` / `absolute` containing-block origins, stacking-context rules,
/// overflow clipping flags, transforms, and non-anonymous DOM-to-box bindings.
struct RelOffset {
    dx: f32,
    dy: f32,
}

pub fn td_computeRelativeOffsets(cv: *const stylo.ComputedValues, cb_w: f32, block_cb_h: f32?): RelOffset {
    let dx: f32 = 0.0;
    let dy: f32 = 0.0;
    const is_rtl = (cv.inherited_box.direction == .Rtl);
    if (!is_rtl) {
        if (cv.position.left.kind == .Px && std.math.isFinite(cv.position.left.value)) {
            dx += cv.position.left.value;
        } else if (cv.position.left.kind == .Percent && std.math.isFinite(cv.position.left.value)) {
            dx += cb_w * (cv.position.left.value / 100.0);
        } else if (cv.position.right.kind == .Px && std.math.isFinite(cv.position.right.value)) {
            dx -= cv.position.right.value;
        } else if (cv.position.right.kind == .Percent && std.math.isFinite(cv.position.right.value)) {
            dx -= cb_w * (cv.position.right.value / 100.0);
        }
    } else {
        if (cv.position.right.kind == .Px && std.math.isFinite(cv.position.right.value)) {
            dx -= cv.position.right.value;
        } else if (cv.position.right.kind == .Percent && std.math.isFinite(cv.position.right.value)) {
            dx -= cb_w * (cv.position.right.value / 100.0);
        } else if (cv.position.left.kind == .Px && std.math.isFinite(cv.position.left.value)) {
            dx += cv.position.left.value;
        } else if (cv.position.left.kind == .Percent && std.math.isFinite(cv.position.left.value)) {
            dx += cb_w * (cv.position.left.value / 100.0);
        }
    }
    if (cv.position.top.kind == .Px && std.math.isFinite(cv.position.top.value)) {
        dy += cv.position.top.value;
    } else if (cv.position.top.kind == .Percent && std.math.isFinite(cv.position.top.value)) {
        if (bh := block_cb_h) {
            dy += bh * (cv.position.top.value / 100.0);
        }
    } else if (cv.position.bottom.kind == .Px && std.math.isFinite(cv.position.bottom.value)) {
        dy -= cv.position.bottom.value;
    } else if (cv.position.bottom.kind == .Percent && std.math.isFinite(cv.position.bottom.value)) {
        if (bh := block_cb_h) {
            dy -= bh * (cv.position.bottom.value / 100.0);
        }
    }
    return RelOffset{ dx: dx, dy: dy };
}

pub fn td_computeInlineAbsStaticX(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    pnode: *const BoxNode,
    parent_lbox_id: u32,
    box_id: u32,
    box_w: f32,
    static_y: f32,
    cur_abs_x: f32,
    pcv: *const stylo.ComputedValues,
): f32 {
    if (parent_lbox_id == NULL_BOX || @as(usize, parent_lbox_id) >= layout_tree.boxes.items.len) {
        return cur_abs_x;
    }
    const p_cb = layout_tree.boxes.items[@as(usize, parent_lbox_id)].content_box;
    let line_left: f32 = p_cb.x;
    let line_right: f32 = p_cb.x + p_cb.width;
    let has_float: bool = false;

    let sib_id = pnode.first_child;
    while (sib_id != NULL_BOX_ID && sib_id != box_id) {
        const sib_node = &ctx.box_tree.nodes.items[@as(usize, sib_id)];
        const fl = sib_node.style.taffy_style.float;
        if (fl != .None && sib_node.dom_node != NULL_NODE) {
            const sib_lbox_id = layout_tree.boxForDomNode(sib_node.dom_node);
            if (sib_lbox_id != NULL_BOX && @as(usize, sib_lbox_id) < layout_tree.boxes.items.len) {
                const sbox = layout_tree.boxes.items[@as(usize, sib_lbox_id)].border_box;
                const sm = layout_tree.boxes.items[@as(usize, sib_lbox_id)].margin;
                const top_edge = sbox.y - sm.top;
                const bot_edge = sbox.y + sbox.height + sm.bottom;
                if (static_y >= top_edge && static_y < bot_edge) {
                    has_float = true;
                    if (fl == .Left) {
                        const r_edge = sbox.x + sbox.width + sm.right;
                        if (r_edge > line_left) line_left = r_edge;
                    } else if (fl == .Right) {
                        const l_edge = sbox.x - sm.left;
                        if (l_edge < line_right) line_right = l_edge;
                    }
                }
            }
        } else if (!sib_node.style.out_of_flow && (sib_node.kind == .Text || sib_node.style.display.isInlineLevel())) {
            // Inline content already precedes this box on the line; keep its measured static X.
            return cur_abs_x;
        }
        sib_id = sib_node.next_sibling;
    }

    if (!has_float && pcv.inherited_box.direction != .Rtl && pcv.inherited_text.text_align == .Left) {
        return cur_abs_x;
    }
    if (line_right < line_left) {
        line_right = line_left;
    }

    const is_rtl = (pcv.inherited_box.direction == .Rtl);
    const ta = pcv.inherited_text.text_align;
    let anchor_x: f32 = line_left;
    switch (ta) {
        .Left => anchor_x = line_left,
        .Right => anchor_x = line_right,
        .Center => anchor_x = (line_left + line_right) * 0.5,
        .Start, .Justify => anchor_x = if (is_rtl) line_right else line_left,
        .End => anchor_x = if (is_rtl) line_left else line_right,
    }

    return if (is_rtl) (anchor_x - box_w) else anchor_x;
}

struct StaticPosOverride {
    has_x: bool = false,
    x: f32 = 0.0,
    has_y: bool = false,
    y: f32 = 0.0,
}

pub fn td_computeInlineParentAbsStaticPos(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    parent_lbox_id: u32,
    parent_tid: taffy.NodeId,
    is_inline_abs: bool,
    box_w: f32,
    box_h: f32,
    pcv: *const stylo.ComputedValues,
    auto_x: bool,
    auto_y: bool,
): StaticPosOverride {
    let out = StaticPosOverride{};
    if (!auto_x && !auto_y) {
        return out;
    }
    if (parent_lbox_id == NULL_BOX || @as(usize, parent_lbox_id) >= layout_tree.boxes.items.len) {
        return out;
    }
    const p_lbox = &layout_tree.boxes.items[@as(usize, parent_lbox_id)];
    const p_cb = p_lbox.content_box;
    let found_prev: bool = false;
    let prev_x: f32 = p_cb.x;
    let prev_y: f32 = p_cb.y;
    let prev_r: f32 = p_cb.x;
    let prev_b: f32 = p_cb.y;

    let cid = p_lbox.first_child;
    let guard: u32 = 0;
    while (cid != NULL_BOX && @as(usize, cid) < layout_tree.boxes.items.len && guard < 4096) : (guard += 1) {
        const cbox = &layout_tree.boxes.items[@as(usize, cid)];
        if (!cbox.is_out_of_flow) {
            found_prev = true;
            prev_x = cbox.border_box.x;
            prev_y = cbox.border_box.y;
            prev_r = cbox.border_box.x + cbox.border_box.width;
            prev_b = cbox.border_box.y + cbox.border_box.height;
        }
        cid = cbox.next_sibling;
    }
    if (!found_prev) {
        return out;
    }

    const is_rtl = (pcv.inherited_box.direction == .Rtl);
    const wm = pcv.inherited_box.writing_mode;
    const is_vert = (wm == .VerticalLr || wm == .VerticalRl);

    if (is_vert) {
        if (is_inline_abs) {
            let inline_visual_rtl = is_rtl;
            if (parent_tid != NULL_TAFFY_NODE) {
                if (pts := ctx.taffy_tree.style(parent_tid) catch null) {
                    if (pts.display == .Flex) {
                        if (pts.flex_direction == .ColumnReverse) {
                            inline_visual_rtl = true;
                        } else if (pts.flex_direction == .Column) {
                            inline_visual_rtl = false;
                        }
                    }
                }
            }
            if (auto_x) {
                out.has_x = true;
                out.x = prev_x;
            }
            if (auto_y) {
                out.has_y = true;
                out.y = if (inline_visual_rtl) (prev_y - box_h) else prev_b;
            }
        } else {
            let block_id: u32 = parent_lbox_id;
            let bguard: u32 = 0;
            while (block_id != NULL_BOX && @as(usize, block_id) < layout_tree.boxes.items.len && bguard < 64) : (bguard += 1) {
                const bnode = &layout_tree.boxes.items[@as(usize, block_id)];
                if (bnode.kind != .Inline) {
                    break;
                }
                if (bnode.parent == NULL_BOX) {
                    break;
                }
                block_id = bnode.parent;
            }
            const b_lbox = if (block_id != NULL_BOX && @as(usize, block_id) < layout_tree.boxes.items.len)
                &layout_tree.boxes.items[@as(usize, block_id)]
            else
                p_lbox;
            const b_cb = b_lbox.content_box;
            let block_is_rtl = is_rtl;
            let block_is_vrl = (wm == .VerticalRl);
            if (b_lbox.dom_node != NULL_DOM_NODE) {
                if (bcv := td_getComputedValues(ctx.styles, b_lbox.dom_node)) {
                    block_is_rtl = (bcv.inherited_box.direction == .Rtl);
                    block_is_vrl = (bcv.inherited_box.writing_mode == .VerticalRl);
                }
            }
            let anc_rel_dy: f32 = 0.0;
            let aid: u32 = parent_lbox_id;
            let aguard: u32 = 0;
            while (aid != NULL_BOX && aid != block_id && @as(usize, aid) < layout_tree.boxes.items.len && aguard < 64) : (aguard += 1) {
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
            if (auto_x) {
                out.has_x = true;
                out.x = if (block_is_vrl) (prev_x - box_w) else prev_r;
            }
            if (auto_y) {
                out.has_y = true;
                out.y = (if (block_is_rtl) (b_cb.y + b_cb.height - box_h) else b_cb.y) + anc_rel_dy;
            }
        }
        return out;
    }

    if (is_inline_abs) {
        let inline_visual_rtl = is_rtl;
        if (parent_tid != NULL_TAFFY_NODE) {
            if (pts := ctx.taffy_tree.style(parent_tid) catch null) {
                if (pts.display == .Flex) {
                    inline_visual_rtl = (pts.direction == .Rtl);
                }
            }
        }
        if (auto_x) {
            out.has_x = true;
            out.x = if (inline_visual_rtl) (prev_x - box_w) else prev_r;
        }
        if (auto_y) {
            out.has_y = true;
            out.y = prev_y;
        }
    } else {
        // Walk up through nested inline ancestors to the enclosing block-level box so
        // block-level static X aligns to the block container's start edge rather than
        // the inline parent's content box (which is offset by preceding inline content
        // and shrunk when split by <br>).
        let block_id: u32 = parent_lbox_id;
        let bguard: u32 = 0;
        while (block_id != NULL_BOX && @as(usize, block_id) < layout_tree.boxes.items.len && bguard < 64) : (bguard += 1) {
            const bnode = &layout_tree.boxes.items[@as(usize, block_id)];
            if (bnode.kind != .Inline) {
                break;
            }
            if (bnode.parent == NULL_BOX) {
                break;
            }
            block_id = bnode.parent;
        }
        const b_lbox = if (block_id != NULL_BOX && @as(usize, block_id) < layout_tree.boxes.items.len)
            &layout_tree.boxes.items[@as(usize, block_id)]
        else
            p_lbox;
        const b_cb = b_lbox.content_box;
        let block_is_rtl = is_rtl;
        if (b_lbox.dom_node != NULL_DOM_NODE) {
            if (bcv := td_getComputedValues(ctx.styles, b_lbox.dom_node)) {
                block_is_rtl = (bcv.inherited_box.direction == .Rtl);
            }
        }
        if (auto_x) {
            out.has_x = true;
            out.x = if (block_is_rtl) (b_cb.x + b_cb.width - box_w) else b_cb.x;
        }
        if (auto_y) {
            out.has_y = true;
            out.y = prev_b;
        }
    }
    return out;
}

fn td_applyClearToMax(cl: taffy.Clear, max_left_b: f32, has_left: bool, max_right_b: f32, has_right: bool, max_cleared_b: *f32, has_cleared: *bool) {
    if ((cl == .Both || cl == .Left) && has_left) {
        if (!has_cleared.* || max_left_b > max_cleared_b.*) {
            max_cleared_b.* = max_left_b;
            has_cleared.* = true;
        }
    }
    if ((cl == .Both || cl == .Right) && has_right) {
        if (!has_cleared.* || max_right_b > max_cleared_b.*) {
            max_cleared_b.* = max_right_b;
            has_cleared.* = true;
        }
    }
}

fn td_recordFloatBottom(
    layout_tree: *const MoliLayoutTree,
    fnode: *const BoxNode,
    max_left_b: *f32,
    has_left: *bool,
    max_right_b: *f32,
    has_right: *bool,
) {
    if (fnode.style.taffy_style.float != .None && fnode.dom_node != NULL_NODE) {
        const dom_idx: usize = @as(usize, fnode.dom_node);
        if (dom_idx < layout_tree.dom_to_box.items.len) {
            const clb = layout_tree.dom_to_box.items[dom_idx];
            if (clb != NULL_BOX && @as(usize, clb) < layout_tree.boxes.items.len) {
                const cbox = &layout_tree.boxes.items[@as(usize, clb)];
                const cb_end = cbox.border_box.y + cbox.border_box.height + cbox.margin.bottom;
                if (fnode.style.taffy_style.float == .Left) {
                    if (!has_left.* || cb_end > max_left_b.*) {
                        max_left_b.* = cb_end;
                        has_left.* = true;
                    }
                } else {
                    if (!has_right.* || cb_end > max_right_b.*) {
                        max_right_b.* = cb_end;
                        has_right.* = true;
                    }
                }
            }
        }
    }
}

pub fn td_effectiveBrClear(ctx: *const TaffyDriverCtx, bnode: *const BoxNode): taffy.Clear {
    if (bnode.style.taffy_style.clear != .None) return bnode.style.taffy_style.clear;
    if (bnode.dom_node != NULL_NODE && @as(usize, bnode.dom_node) < ctx.doc.nodes.items.len) {
        if (raw := ctx.doc.nodes.items[@as(usize, bnode.dom_node)].getAttribute("clear")) {
            if (td_eqlIgnoreCaseAscii(raw, "all") || td_eqlIgnoreCaseAscii(raw, "both")) return .Both;
            if (td_eqlIgnoreCaseAscii(raw, "left")) return .Left;
            if (td_eqlIgnoreCaseAscii(raw, "right")) return .Right;
        }
    }
    return .None;
}

pub fn td_maxClearedFloatBottom(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    box_id: u32,
): f32? {
    if (box_id == NULL_BOX_ID || @as(usize, box_id) >= ctx.box_tree.nodes.items.len) {
        return null;
    }
    let max_left_b: f32 = 0.0;
    let has_left = false;
    let max_right_b: f32 = 0.0;
    let has_right = false;
    let max_cleared_b: f32 = 0.0;
    let has_cleared = false;
    let has_clear_left = false;
    let has_clear_right = false;
    let cid = ctx.box_tree.nodes.items[@as(usize, box_id)].first_child;
    let guard: u32 = 0;
    while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len && guard < 4096) : (guard += 1) {
        const cnode = &ctx.box_tree.nodes.items[@as(usize, cid)];
        if (!cnode.style.out_of_flow || cnode.style.taffy_style.float != .None) {
            if (cnode.kind == .AnonymousBlock) {
                let gcid = cnode.first_child;
                let gguard: u32 = 0;
                while (gcid != NULL_BOX_ID && @as(usize, gcid) < ctx.box_tree.nodes.items.len && gguard < 4096) : (gguard += 1) {
                    const gnode = &ctx.box_tree.nodes.items[@as(usize, gcid)];
                    if (!gnode.style.out_of_flow || gnode.style.taffy_style.float != .None) {
                        if (gnode.kind == .Replaced && td_eqlIgnoreCaseAscii(gnode.tag_name, "br")) {
                            const gcl = td_effectiveBrClear(ctx, gnode);
                            if (gcl == .Both || gcl == .Left) has_clear_left = true;
                            if (gcl == .Both || gcl == .Right) has_clear_right = true;
                            td_applyClearToMax(gcl, max_left_b, has_left, max_right_b, has_right, &max_cleared_b, &has_cleared);
                        } else if (gnode.style.taffy_style.float != .None) {
                            td_recordFloatBottom(layout_tree, gnode, &max_left_b, &has_left, &max_right_b, &has_right);
                        }
                    }
                    gcid = gnode.next_sibling;
                }
            } else if (cnode.kind == .Replaced && td_eqlIgnoreCaseAscii(cnode.tag_name, "br")) {
                const ccl = td_effectiveBrClear(ctx, cnode);
                if (ccl == .Both || ccl == .Left) has_clear_left = true;
                if (ccl == .Both || ccl == .Right) has_clear_right = true;
                td_applyClearToMax(ccl, max_left_b, has_left, max_right_b, has_right, &max_cleared_b, &has_cleared);
            } else if (cnode.style.taffy_style.float != .None) {
                td_recordFloatBottom(layout_tree, cnode, &max_left_b, &has_left, &max_right_b, &has_right);
            }
        }
        cid = cnode.next_sibling;
    }
    if ((has_clear_left && !has_left) || (has_clear_right && !has_right)) {
        const pid = ctx.box_tree.nodes.items[@as(usize, box_id)].parent;
        if (pid != NULL_BOX_ID && @as(usize, pid) < ctx.box_tree.nodes.items.len) {
            let sib_left_b: f32 = 0.0;
            let has_sib_left = false;
            let sib_right_b: f32 = 0.0;
            let has_sib_right = false;
            let scid = ctx.box_tree.nodes.items[@as(usize, pid)].first_child;
            let sguard: u32 = 0;
            while (scid != NULL_BOX_ID && scid != box_id && @as(usize, scid) < ctx.box_tree.nodes.items.len && sguard < 4096) : (sguard += 1) {
                const snode = &ctx.box_tree.nodes.items[@as(usize, scid)];
                if (snode.style.taffy_style.float != .None) {
                    td_recordFloatBottom(layout_tree, snode, &sib_left_b, &has_sib_left, &sib_right_b, &has_sib_right);
                } else if (snode.kind == .AnonymousBlock) {
                    let gsid = snode.first_child;
                    let gguard: u32 = 0;
                    while (gsid != NULL_BOX_ID && @as(usize, gsid) < ctx.box_tree.nodes.items.len && gguard < 4096) : (gguard += 1) {
                        const gsnode = &ctx.box_tree.nodes.items[@as(usize, gsid)];
                        if (gsnode.style.taffy_style.float != .None) {
                            td_recordFloatBottom(layout_tree, gsnode, &sib_left_b, &has_sib_left, &sib_right_b, &has_sib_right);
                        }
                        gsid = gsnode.next_sibling;
                    }
                }
                scid = snode.next_sibling;
            }
            if (has_clear_left && !has_left && has_sib_left && (!has_cleared || sib_left_b > max_cleared_b)) {
                max_cleared_b = sib_left_b;
                has_cleared = true;
            }
            if (has_clear_right && !has_right && has_sib_right && (!has_cleared || sib_right_b > max_cleared_b)) {
                max_cleared_b = sib_right_b;
                has_cleared = true;
            }
        }
    }
    return if (has_cleared) max_cleared_b else null;
}

pub fn td_maxFloatedDescBottom(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    box_id: u32,
    depth: u32,
): f32? {
    if (box_id == NULL_BOX_ID || depth > 64) {
        return null;
    }
    let max_b: f32? = null;
    let cid = ctx.box_tree.nodes.items[@as(usize, box_id)].first_child;
    let guard: u32 = 0;
    while (cid != NULL_BOX_ID && guard < 4096) : (guard += 1) {
        const cnode = &ctx.box_tree.nodes.items[@as(usize, cid)];
        if (!cnode.style.out_of_flow) {
            if (cnode.style.taffy_style.float != .None) {
                if (cnode.dom_node != NULL_NODE) {
                    const dom_idx: usize = @as(usize, cnode.dom_node);
                    if (dom_idx < layout_tree.dom_to_box.items.len) {
                        const clb = layout_tree.dom_to_box.items[dom_idx];
                        if (clb != NULL_BOX && @as(usize, clb) < layout_tree.boxes.items.len) {
                            const cbox = &layout_tree.boxes.items[@as(usize, clb)];
                            const cb_end = cbox.border_box.y + cbox.border_box.height + cbox.margin.bottom;
                            if (cur_max := max_b) {
                                if (cb_end > cur_max) {
                                    max_b = cb_end;
                                }
                            } else {
                                max_b = cb_end;
                            }
                        }
                    }
                }
            } else if (cnode.style.display == .Inline || cnode.style.display == .Block || cnode.style.display == .ListItem || cnode.style.display == .FlowRoot) {
                if (cnode.style.overflow_y == .Visible) {
                    if (sub_b := td_maxFloatedDescBottom(ctx, layout_tree, cid, depth + 1)) {
                        if (cur_max := max_b) {
                            if (sub_b > cur_max) {
                                max_b = sub_b;
                            }
                        } else {
                            max_b = sub_b;
                        }
                    }
                }
            }
        }
        cid = cnode.next_sibling;
    }
    return max_b;
}
