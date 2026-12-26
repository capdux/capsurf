// src/layout/td/grid.cp
// CSS Grid track sizing, flexible/percent tracks, named/subgrid resolution, auto-placement, and track probing.

import { OwnedBytes, ManagedVec } from "cap:col";
import * as css_grid from "cap:css/gridTemplate";
import * as taffy from "taffy";
import { NodeId, NULL_NODE } from "../../dom/dom.cp";
import { MoliLayoutTree, NULL_BOX } from "../layout_model.cp";
import {
    NULL_TAFFY_NODE,
    OwnedGridSlices,
    MoliGridItemPlacement,
    MoliGridUsedTracks,
    TaffyDriverCtx,
    td_eqlIgnoreCaseAscii,
    td_isAsciiSpace,
    td_trimAscii,
    td_getComputedValues,
    td_measureTaffyNodeWithBaselines,
    td_setStylePreservingTracks,
    TdCsMathParser,
    td_csParseExpr,
} from "./ctx_measure.cp";

/// Converts a `css_grid.GridTrackBreadth` into a resolved pixel limit for `fit-content(<limit>)`.
fn td_gridBreadthToFitContentPx(b: css_grid.GridTrackBreadth, avail_inner: f32?, font_px: f32): f32? {
    const v: f32 = @floatCast(b.value);
    if (!std.math.isFinite(v) || v < 0.0) return null;
    switch (b.unit) {
        .Px => return v,
        .Rem => return v * 16.0,
        .Em => return v * font_px,
        .Percent => {
            if (av := avail_inner) {
                if (std.math.isFinite(av) && av >= 0.0) return (v / 100.0) * av;
            }
            return null;
        },
        else => return null,
    }
}

/// Parses a single `fit-content(<limit>)` grid track using `cap:css/gridTemplate`.
fn td_parseFitContentSingleTrack(raw: []const u8, avail_inner: f32?, font_px: f32): f32? {
    let list = css_grid.parseGridTemplateTracks(std.heap.c_allocator, raw) catch return null;
    defer list.deinit();
    if (!list.isExplicit() || list.entryCount() != 1) return null;
    const entry = list.entryAt(0) orelse return null;
    if (entry.kind != .Track) return null;
    const lim = entry.sizing.fitContentLimit() orelse return null;
    return td_gridBreadthToFitContentPx(lim, avail_inner, font_px);
}

/// Converts a `css_grid.GridTrackBreadth` into a `taffy.TrackSizingFunction`.
fn td_cssBreadthToTaffy(b: css_grid.GridTrackBreadth, font_px: f32): taffy.TrackSizingFunction? {
    const v: f32 = @floatCast(b.value);
    switch (b.unit) {
        .Auto => return taffy.TrackSizingFunction.auto(),
        .MinContent => return taffy.TrackSizingFunction.minContent(),
        .MaxContent => return taffy.TrackSizingFunction.maxContent(),
        .Px => return if (std.math.isFinite(v) && v >= 0.0) taffy.TrackSizingFunction.length(v) else null,
        .Rem => return if (std.math.isFinite(v) && v >= 0.0) taffy.TrackSizingFunction.length(v * 16.0) else null,
        .Em => return if (std.math.isFinite(v) && v >= 0.0) taffy.TrackSizingFunction.length(v * font_px) else null,
        .Percent => return if (std.math.isFinite(v) && v >= 0.0) taffy.TrackSizingFunction.percent(v / 100.0) else null,
        .Fr => return if (std.math.isFinite(v) && v >= 0.0) taffy.TrackSizingFunction.fr(v) else null,
        else => return null,
    }
}

/// Converts a `css_grid.GridTrackSizingFunc` into a `taffy.TrackSizingFunction`.
fn td_cssSizingToTaffy(s: css_grid.GridTrackSizingFunc, font_px: f32): taffy.TrackSizingFunction? {
    switch (s.kind) {
        .Single => return td_cssBreadthToTaffy(s.breadth, font_px),
        .MinMax => {
            const mn = td_cssBreadthToTaffy(s.breadth, font_px) orelse return null;
            const mx = td_cssBreadthToTaffy(s.max_breadth, font_px) orelse return null;
            return taffy.TrackSizingFunction.minmax(mn, mx);
        },
        .FitContent => {
            const v: f32 = @floatCast(s.breadth.value);
            if (!std.math.isFinite(v) || v < 0.0) return null;
            return switch (s.breadth.unit) {
                .Px => taffy.TrackSizingFunction.fitContentPx(v),
                .Rem => taffy.TrackSizingFunction.fitContentPx(v * 16.0),
                .Em => taffy.TrackSizingFunction.fitContentPx(v * font_px),
                .Percent => taffy.TrackSizingFunction.fitContentPercent(v / 100.0),
                else => null,
            };
        },
    }
}

/// Parses `grid-auto-columns` / `grid-auto-rows` track list using `cap:css/gridTemplate`.
fn td_parseAutoTracksViaCss(
    allocator: std.mem.Allocator,
    raw: []const u8,
    font_px: f32,
    owned: *OwnedGridSlices,
): ([]const taffy.TrackSizingFunction)? {
    let list = css_grid.parseGridAutoTracks(allocator, raw) catch return null;
    defer list.deinit();
    if (!list.isExplicit() || list.entryCount() == 0) return null;
    let tmp = ManagedVec<taffy.TrackSizingFunction>.init(allocator);
    defer tmp.deinit();
    let i: usize = 0;
    while (i < list.entryCount()) : (i += 1) {
        const entry = list.entryAt(i) orelse continue;
        if (entry.kind != .Track) return null;
        if (tf := td_cssSizingToTaffy(entry.sizing, font_px)) {
            tmp.push(tf) catch return null;
        }
    }
    if (tmp.items.len == 0) return null;
    return owned.dupeTracks(allocator, tmp.items) catch return null;
}

pub fn td_resolveTrackBound(kind: taffy.TrackSizingKind, val: f32, avail_inner: f32): f32? {
    switch (kind) {
        .Length => return val,
        .Percent => return val * avail_inner,
        else => return null,
    }
}

pub fn td_resolveDefiniteTrackSize(tf: taffy.TrackSizingFunction, avail_inner: f32): f32? {
    if (tf.kind == .MinMax) {
        const max_px = td_resolveTrackBound(tf.max_kind, tf.max_value, avail_inner);
        const min_px = td_resolveTrackBound(tf.min_kind, tf.min_value, avail_inner);
        if (mx := max_px) {
            if (mn := min_px) {
                return if (mn > mx) mn else mx;
            }
            return mx;
        }
        return min_px;
    }
    return td_resolveTrackBound(tf.kind, tf.value, avail_inner);
}

pub fn td_resolveDefiniteSingleTrack(tf: taffy.TrackSizingFunction, avail_inner: f32?): f32? {
    if (tf.kind == .Length) return tf.value;
    if (tf.kind == .Percent) {
        if (av := avail_inner) {
            if (std.math.isFinite(av)) return tf.value * av;
        }
        return null;
    }
    if (tf.kind == .MinMax) {
        let min_px: f32? = null;
        if (tf.min_kind == .Length) {
            min_px = tf.min_value;
        } else if (tf.min_kind == .Percent) {
            if (av := avail_inner) {
                if (std.math.isFinite(av)) min_px = tf.min_value * av;
            }
        }
        let max_px: f32? = null;
        if (tf.max_kind == .Length) {
            max_px = tf.max_value;
        } else if (tf.max_kind == .Percent) {
            if (av := avail_inner) {
                if (std.math.isFinite(av)) max_px = tf.max_value * av;
            }
        }
        if (mn := min_px) {
            if (mx := max_px) {
                if (@abs(mn - mx) <= 0.001 || mn >= mx) return @max(mn, mx);
            }
        }
    }
    return null;
}

fn td_resolveExplicitGridLine1Based(line: i32, total_tracks: usize): i32? {
    if (line > 0) return line;
    if (line < 0) {
        const resolved = @as(i32, @intCast(total_tracks)) + 2 + line;
        if (resolved >= 1) return resolved;
        return null;
    }
    return null;
}

pub fn td_resolveDefiniteGridRowAreaHeight(
    style: *const taffy.Style,
    c_gp: MoliGridItemPlacement?,
    cur_avail_h: f32?,
): f32? {
    const rows = style.grid_template_rows;
    if (rows.len == 0) return null;
    const total_tracks = td_countStaticTrackList(rows);
    if (total_tracks == 0) return null;
    let start_idx: usize = 0;
    let end_idx: usize = 1;
    if (gp := c_gp) {
        const has_named_row = (gp.row_start == 0 && gp.row_span == 0 && gp.row_start_raw.len > 0)
            || (gp.row_end == 0 && gp.row_span == 0 && gp.row_end_raw.len > 0)
            || (gp.row_start == 0 && gp.row_end == 0 && gp.row_span == 0 && gp.grid_area_raw.len > 0);
        if (has_named_row) {
            if (total_tracks != 1) return null;
        } else {
            const rs_opt = td_resolveExplicitGridLine1Based(gp.row_start, total_tracks);
            const re_opt = td_resolveExplicitGridLine1Based(gp.row_end, total_tracks);
            if ((gp.row_start < 0 && rs_opt == null) || (gp.row_end < 0 && re_opt == null)) return null;
            if (rs := rs_opt) {
                if (re := re_opt) {
                    if (re > rs) {
                        start_idx = @intCast(rs - 1);
                        end_idx = @intCast(re - 1);
                    } else if (rs > re) {
                        start_idx = @intCast(re - 1);
                        end_idx = @intCast(rs - 1);
                    } else {
                        start_idx = @intCast(rs - 1);
                        const sp: usize = if (gp.row_span > 1) @intCast(gp.row_span) else 1;
                        end_idx = start_idx + sp;
                    }
                } else {
                    start_idx = @intCast(rs - 1);
                    const sp: usize = if (gp.row_span > 1) @intCast(gp.row_span) else 1;
                    end_idx = start_idx + sp;
                }
            } else if (re := re_opt) {
                const sp: usize = if (gp.row_span > 1) @intCast(gp.row_span) else 1;
                const e: usize = @intCast(re - 1);
                if (e < sp) return null;
                start_idx = e - sp;
                end_idx = e;
            } else {
                const sp: usize = if (gp.row_span > 1) @intCast(gp.row_span) else 1;
                if (total_tracks != sp) {
                    if (sp != 1) return null;
                    const first_tf = td_expandedTrackAt(rows, 0) ?? return null;
                    const first_sz = td_resolveDefiniteSingleTrack(first_tf, cur_avail_h) ?? return null;
                    let ri: usize = 1;
                    while (ri < total_tracks) : (ri += 1) {
                        const rtf = td_expandedTrackAt(rows, ri) ?? return null;
                        const rsz = td_resolveDefiniteSingleTrack(rtf, cur_avail_h) ?? return null;
                        if (@abs(rsz - first_sz) > 0.001) return null;
                    }
                    return first_sz;
                }
                start_idx = 0;
                end_idx = sp;
            }
        }
    } else if (total_tracks != 1) {
        return null;
    }
    if (end_idx <= start_idx || end_idx > total_tracks) return null;
    let total: f32 = 0.0;
    let ri: usize = start_idx;
    while (ri < end_idx) : (ri += 1) {
        const rtf = td_expandedTrackAt(rows, ri) ?? return null;
        const sz = td_resolveDefiniteSingleTrack(rtf, cur_avail_h) ?? return null;
        total += sz;
    }
    const span_cnt = end_idx - start_idx;
    if (span_cnt > 1) {
        const gap_h = style.gap.height.resolveOrZero(cur_avail_h ?? 0.0);
        total += gap_h * @as(f32, @floatFromInt(span_cnt - 1));
    }
    return total;
}

pub fn td_resolveDefiniteGridColAreaWidth(
    style: *const taffy.Style,
    c_gp: MoliGridItemPlacement?,
    cur_avail_w: f32,
): f32? {
    const cols = style.grid_template_columns;
    if (cols.len == 0) return null;
    const total_tracks = td_countStaticTrackList(cols);
    if (total_tracks == 0) return null;
    const avail_w_opt: f32? = if (std.math.isFinite(cur_avail_w)) cur_avail_w else null;
    let start_idx: usize = 0;
    let end_idx: usize = 1;
    if (gp := c_gp) {
        const has_named_col = (gp.col_start == 0 && gp.col_span == 0 && gp.col_start_raw.len > 0)
            || (gp.col_end == 0 && gp.col_span == 0 && gp.col_end_raw.len > 0)
            || (gp.col_start == 0 && gp.col_end == 0 && gp.col_span == 0 && gp.grid_area_raw.len > 0);
        if (has_named_col) {
            if (total_tracks != 1) return null;
        } else {
            const cs_opt = td_resolveExplicitGridLine1Based(gp.col_start, total_tracks);
            const ce_opt = td_resolveExplicitGridLine1Based(gp.col_end, total_tracks);
            if ((gp.col_start < 0 && cs_opt == null) || (gp.col_end < 0 && ce_opt == null)) return null;
            if (cs := cs_opt) {
                if (ce := ce_opt) {
                    if (ce > cs) {
                        start_idx = @intCast(cs - 1);
                        end_idx = @intCast(ce - 1);
                    } else if (cs > ce) {
                        start_idx = @intCast(ce - 1);
                        end_idx = @intCast(cs - 1);
                    } else {
                        start_idx = @intCast(cs - 1);
                        const sp: usize = if (gp.col_span > 1) @intCast(gp.col_span) else 1;
                        end_idx = start_idx + sp;
                    }
                } else {
                    start_idx = @intCast(cs - 1);
                    const sp: usize = if (gp.col_span > 1) @intCast(gp.col_span) else 1;
                    end_idx = start_idx + sp;
                }
            } else if (ce := ce_opt) {
                const sp: usize = if (gp.col_span > 1) @intCast(gp.col_span) else 1;
                const e: usize = @intCast(ce - 1);
                if (e < sp) return null;
                start_idx = e - sp;
                end_idx = e;
            } else {
                const sp: usize = if (gp.col_span > 1) @intCast(gp.col_span) else 1;
                if (total_tracks != sp) {
                    if (sp != 1) return null;
                    const first_tf = td_expandedTrackAt(cols, 0) ?? return null;
                    const first_sz = td_resolveDefiniteSingleTrack(first_tf, avail_w_opt) ?? return null;
                    let ci: usize = 1;
                    while (ci < total_tracks) : (ci += 1) {
                        const ctf = td_expandedTrackAt(cols, ci) ?? return null;
                        const csz = td_resolveDefiniteSingleTrack(ctf, avail_w_opt) ?? return null;
                        if (@abs(csz - first_sz) > 0.001) return null;
                    }
                    return first_sz;
                }
                start_idx = 0;
                end_idx = sp;
            }
        }
    } else if (total_tracks != 1) {
        return null;
    }
    if (end_idx <= start_idx || end_idx > total_tracks) return null;
    let total: f32 = 0.0;
    let ci: usize = start_idx;
    while (ci < end_idx) : (ci += 1) {
        const ctf = td_expandedTrackAt(cols, ci) ?? return null;
        const sz = td_resolveDefiniteSingleTrack(ctf, avail_w_opt) ?? return null;
        total += sz;
    }
    const span_cnt = end_idx - start_idx;
    if (span_cnt > 1) {
        const gap_w = style.gap.width.resolveOrZero(avail_w_opt ?? 0.0);
        total += gap_w * @as(f32, @floatFromInt(span_cnt - 1));
    }
    return total;
}

/// Resolves the exact column grid area width for a multi-track spanning item in a definite-width
/// grid whose columns are all either flexible (`fr`) or definite (`Length`/`Percent`).
/// Avoids Taffy's `batch.is_flex` using `min_content_contribution` instead of `minimum_contribution`
/// (CSS Grid §11.5.1 Step 2.4) when the grid container has a definite width.
pub fn td_resolveDefiniteFrGridColAreaWidth(
    style: *const taffy.Style,
    c_gp: MoliGridItemPlacement?,
    cur_avail_w: f32,
): f32? {
    if (style.size.width.isAuto() || !std.math.isFinite(cur_avail_w) || cur_avail_w < 0.0) return null;
    const cols = style.grid_template_columns;
    const total_tracks = td_countStaticTrackList(cols);
    if (total_tracks < 2) return null;

    let sum_fr: f32 = 0.0;
    let sum_fixed: f32 = 0.0;
    let ti: usize = 0;
    while (ti < total_tracks) : (ti += 1) {
        const tf = td_expandedTrackAt(cols, ti) ?? return null;
        if (fr_val := td_trackFlexFactor(tf)) {
            if (!std.math.isFinite(fr_val) || fr_val < 0.0) return null;
            sum_fr += fr_val;
        } else if (fix_val := td_resolveDefiniteSingleTrack(tf, cur_avail_w)) {
            if (!std.math.isFinite(fix_val) || fix_val < 0.0) return null;
            sum_fixed += fix_val;
        } else {
            return null;
        }
    }
    if (sum_fr <= 0.0) return null;

    const gp = c_gp ?? return null;
    let start_idx: usize = 0;
    let end_idx: usize = 0;
    if (gp.col_start > 0) {
        start_idx = @intCast(gp.col_start - 1);
        if (gp.col_end > gp.col_start) {
            end_idx = @intCast(gp.col_end - 1);
        } else if (gp.col_span > 1) {
            end_idx = start_idx + @as(usize, @intCast(gp.col_span));
        } else {
            return null;
        }
    } else if (gp.col_end > 0 && gp.col_span > 1) {
        const e: usize = @intCast(gp.col_end - 1);
        const sp: usize = @intCast(gp.col_span);
        if (e < sp) return null;
        start_idx = e - sp;
        end_idx = e;
    } else {
        return null;
    }
    if (end_idx <= start_idx + 1 || end_idx > total_tracks) return null;

    const gap_w = style.gap.width.resolveOrZero(cur_avail_w);
    const total_gaps = gap_w * @as(f32, @floatFromInt(total_tracks - 1));
    const free = @max(0.0, cur_avail_w - sum_fixed - total_gaps);
    const fr_unit = if (sum_fr >= 1.0) (free / sum_fr) else free;

    let total: f32 = 0.0;
    let ci: usize = start_idx;
    while (ci < end_idx) : (ci += 1) {
        const tf = td_expandedTrackAt(cols, ci) ?? return null;
        if (fr_val := td_trackFlexFactor(tf)) {
            total += fr_val * fr_unit;
        } else if (fix_val := td_resolveDefiniteSingleTrack(tf, cur_avail_w)) {
            total += fix_val;
        } else {
            return null;
        }
    }
    total += gap_w * @as(f32, @floatFromInt(end_idx - start_idx - 1));
    return total;
}

fn td_trackHasFixedZeroMax(tf: taffy.TrackSizingFunction): bool {
    return tf.kind == .MinMax && tf.min_kind == .Auto && tf.max_kind == .Length && tf.max_value == 0.0;
}

pub fn td_gridAxisHasFixedZeroMax(
    tracks: []const taffy.TrackSizingFunction,
    c_gp: MoliGridItemPlacement?,
    is_col: bool,
): bool {
    if (tracks.len == 0) return false;
    let start_idx: usize = 0;
    let end_idx: usize = 1;
    if (gp := c_gp) {
        const st_line = if (is_col) gp.col_start else gp.row_start;
        const en_line = if (is_col) gp.col_end else gp.row_end;
        const sp_raw = if (is_col) gp.col_span else gp.row_span;
        if (st_line > 0) {
            start_idx = @intCast(st_line - 1);
            if (en_line > st_line) {
                end_idx = @intCast(en_line - 1);
            } else {
                const sp: usize = if (sp_raw > 1) @intCast(sp_raw) else 1;
                end_idx = start_idx + sp;
            }
        } else {
            let ti: usize = 0;
            while (ti < tracks.len) : (ti += 1) {
                if (!td_trackHasFixedZeroMax(tracks[ti])) return false;
            }
            return true;
        }
    } else {
        let ti: usize = 0;
        while (ti < tracks.len) : (ti += 1) {
            if (!td_trackHasFixedZeroMax(tracks[ti])) return false;
        }
        return true;
    }
    if (end_idx <= start_idx || end_idx > tracks.len) return false;
    let ti: usize = start_idx;
    while (ti < end_idx) : (ti += 1) {
        if (!td_trackHasFixedZeroMax(tracks[ti])) return false;
    }
    return true;
}

pub struct TdFlexTrackSummary {
    all_flex: bool,
    has_flex: bool = false,
    count: usize,
    sum_fr: f32,
}

fn td_expandedTrackAt(tracks: []const taffy.TrackSizingFunction, target_idx: usize): taffy.TrackSizingFunction? {
    let cur: usize = 0;
    for (tf of tracks) {
        if (tf.kind == .RepeatCount) {
            const reps: usize = if (tf.repeat_count > 0) @as(usize, tf.repeat_count) else 1;
            const ulen: usize = if (tf.repeat_tracks.len > 0) tf.repeat_tracks.len else 1;
            const block_len = reps * ulen;
            if (target_idx < cur + block_len) {
                if (tf.repeat_tracks.len == 0) return null;
                return tf.repeat_tracks[(target_idx - cur) % ulen];
            }
            cur += block_len;
        } else {
            if (target_idx == cur) return tf;
            cur += 1;
        }
    }
    return null;
}

fn td_trackFlexFactor(tf: taffy.TrackSizingFunction): f32? {
    if (tf.kind == .Fr) return tf.value;
    if (tf.kind == .MinMax && tf.max_kind == .Fr) return tf.max_value;
    return null;
}

fn td_collectAllFlexTracksInfo(tracks: []const taffy.TrackSizingFunction): TdFlexTrackSummary {
    if (tracks.len == 0) return TdFlexTrackSummary{ all_flex: false, count: 0, sum_fr: 0.0 };
    let count: usize = 0;
    let sum_fr: f32 = 0.0;
    for (tf of tracks) {
        if (tf.kind == .RepeatCount) {
            const reps: usize = if (tf.repeat_count > 0) @as(usize, tf.repeat_count) else 1;
            if (tf.repeat_tracks.len == 0) return TdFlexTrackSummary{ all_flex: false, count: 0, sum_fr: 0.0 };
            let unit_fr: f32 = 0.0;
            for (rtf of tf.repeat_tracks) {
                if (fv := td_trackFlexFactor(rtf)) {
                    unit_fr += fv;
                } else {
                    return TdFlexTrackSummary{ all_flex: false, count: 0, sum_fr: 0.0 };
                }
            }
            count += reps * tf.repeat_tracks.len;
            sum_fr += unit_fr * @as(f32, @floatFromInt(reps));
        } else if (tf.kind == .RepeatAutoFill || tf.kind == .RepeatAutoFit) {
            return TdFlexTrackSummary{ all_flex: false, count: 0, sum_fr: 0.0 };
        } else {
            if (fv := td_trackFlexFactor(tf)) {
                count += 1;
                sum_fr += fv;
            } else {
                return TdFlexTrackSummary{ all_flex: false, count: 0, sum_fr: 0.0 };
            }
        }
    }
    return TdFlexTrackSummary{ all_flex: count > 0, has_flex: count > 0, count: count, sum_fr: sum_fr };
}

pub fn td_collectAnyFlexTracksInfo(tracks: []const taffy.TrackSizingFunction): TdFlexTrackSummary {
    if (tracks.len == 0) return TdFlexTrackSummary{ all_flex: false, has_flex: false, count: 0, sum_fr: 0.0 };
    let count: usize = 0;
    let sum_fr: f32 = 0.0;
    let all_flex = true;
    let has_flex = false;
    for (tf of tracks) {
        if (tf.kind == .RepeatCount) {
            const reps: usize = if (tf.repeat_count > 0) @as(usize, tf.repeat_count) else 1;
            if (tf.repeat_tracks.len > 0) {
                let unit_fr: f32 = 0.0;
                for (rtf of tf.repeat_tracks) {
                    if (fv := td_trackFlexFactor(rtf)) {
                        has_flex = true;
                        unit_fr += fv;
                    } else {
                        all_flex = false;
                    }
                }
                count += reps * tf.repeat_tracks.len;
                sum_fr += unit_fr * @as(f32, @floatFromInt(reps));
            } else {
                const itf = tf.inlineRepeatedTrack();
                if (fv := td_trackFlexFactor(itf)) {
                    has_flex = true;
                    sum_fr += fv * @as(f32, @floatFromInt(reps));
                } else {
                    all_flex = false;
                }
                count += reps;
            }
        } else if (tf.kind == .RepeatAutoFill || tf.kind == .RepeatAutoFit) {
            return TdFlexTrackSummary{ all_flex: false, has_flex: false, count: 0, sum_fr: 0.0 };
        } else {
            count += 1;
            if (fv := td_trackFlexFactor(tf)) {
                has_flex = true;
                sum_fr += fv;
            } else {
                all_flex = false;
            }
        }
    }
    if (count == 0 || !has_flex) {
        return TdFlexTrackSummary{ all_flex: false, has_flex: false, count: 0, sum_fr: 0.0 };
    }
    return TdFlexTrackSummary{ all_flex: all_flex, has_flex: true, count: count, sum_fr: sum_fr };
}

pub fn td_resolveIndefiniteFlexAxis(
    ctx: *TaffyDriverCtx,
    style: *taffy.Style,
    child_tids: []const taffy.NodeId,
    is_row: bool,
    sum_fr: f32,
    avail_w_for_row: taffy.AvailableSpace,
    cur_avail_w: f32,
    parent_avail_w: f32,
): bool! {
    const tracks = if (is_row) style.grid_template_rows else style.grid_template_columns;
    if (tracks.len == 0) return false;

    let flat_buf: [64]taffy.TrackSizingFunction = undefined;
    let flat_len: usize = 0;
    for (tf of tracks) {
        if (tf.kind == .RepeatCount) {
            const reps: usize = if (tf.repeat_count > 0) @as(usize, tf.repeat_count) else 1;
            if (tf.repeat_tracks.len > 0) {
                let r: usize = 0;
                while (r < reps) : (r += 1) {
                    for (rt of tf.repeat_tracks) {
                        if (flat_len >= 64) return false;
                        flat_buf[flat_len] = rt;
                        flat_len += 1;
                    }
                }
            } else {
                const itf = tf.inlineRepeatedTrack();
                let r: usize = 0;
                while (r < reps) : (r += 1) {
                    if (flat_len >= 64) return false;
                    flat_buf[flat_len] = itf;
                    flat_len += 1;
                }
            }
        } else if (tf.kind == .RepeatAutoFill || tf.kind == .RepeatAutoFit) {
            return false;
        } else {
            if (flat_len >= 64) return false;
            flat_buf[flat_len] = tf;
            flat_len += 1;
        }
    }
    if (flat_len == 0) return false;
    const flat = flat_buf[0..flat_len];

    let base: [64]f32 = [0.0; 64];
    let max_lim: [64]f32 = [std.math.inf(f32); 64];
    let ti_init: usize = 0;
    while (ti_init < flat_len) : (ti_init += 1) {
        const tf = flat[ti_init];
        if (tf.kind == .Length) {
            const lv = @max(0.0, tf.value);
            base[ti_init] = lv;
            max_lim[ti_init] = lv;
        } else if (tf.kind == .MinMax) {
            if (tf.min_kind == .Length) {
                base[ti_init] = @max(0.0, tf.min_value);
            }
            if (tf.max_kind == .Length) {
                max_lim[ti_init] = @max(base[ti_init], tf.max_value);
            }
        }
    }

    const gap_px = if (is_row) style.gap.height.resolveOrZero(0.0) else style.gap.width.resolveOrZero(0.0);
    const TSizeFl = taffy.Size;
    const TAvailFl = taffy.AvailableSpace;

    let item_s0: [64]usize = [0; 64];
    let item_s1: [64]usize = [0; 64];
    let item_contrib: [64]f32 = [0.0; 64];
    let item_cnt: usize = 0;
    let auto_cursor: usize = 0;
    const single_cross_axis = if (is_row) (td_countStaticTrackList(style.grid_template_columns) <= 1) else (td_countStaticTrackList(style.grid_template_rows) <= 1);

    for (c_tid of child_tids) {
        const c_st = ctx.taffy_tree.style(c_tid) catch continue;
        if (c_st.position.isOutOfFlow() || c_st.display == .None) continue;

        const pl = if (is_row) c_st.grid_row else c_st.grid_column;
        let s0: usize = 0;
        let s1: usize = 1;
        if (pl.start.kind == .Line && pl.start.value > 0) {
            s0 = @intCast(pl.start.value - 1);
            if (pl.end.kind == .Line && pl.end.value > pl.start.value) {
                s1 = @intCast(pl.end.value - 1);
            } else if (pl.end.kind == .Span && pl.end.value > 0) {
                s1 = s0 + @as(usize, @intCast(pl.end.value));
            } else {
                s1 = s0 + 1;
            }
        } else if (pl.start.kind == .Span && pl.start.value > 0) {
            s0 = 0;
            s1 = @intCast(pl.start.value);
        } else if (pl.end.kind == .Line && pl.end.value > 1) {
            s1 = @intCast(pl.end.value - 1);
            s0 = if (s1 > 0) s1 - 1 else 0;
        } else if (single_cross_axis && flat_len > 1) {
            s0 = @min(auto_cursor, flat_len - 1);
            s1 = s0 + 1;
            auto_cursor += 1;
        }
        if (s0 >= flat_len) continue;
        if (s1 > flat_len) s1 = flat_len;
        if (s1 <= s0) continue;

        let eff_w_av = avail_w_for_row;
        if (is_row) {
            if (col_w := td_resolveDefiniteGridColAreaWidth(style, null, cur_avail_w)) {
                eff_w_av = TAvailFl.definite(col_w);
            }
        }

        const measure_w_av = if (is_row) eff_w_av else TAvailFl.maxContent();
        ctx.taffy_tree.computeLayoutWithBaselines(c_tid, TSizeFl<TAvailFl>{ width: measure_w_av, height: TAvailFl.maxContent() }, td_measureTaffyNodeWithBaselines, null) catch continue;
        const c_lay = ctx.taffy_tree.layout(c_tid) catch continue;
        const m_axis = if (is_row)
            (c_st.margin.top.resolveOrZero(0.0) + c_st.margin.bottom.resolveOrZero(0.0))
        else
            (c_st.margin.left.resolveOrZero(0.0) + c_st.margin.right.resolveOrZero(0.0));
        const max_c = @max(0.0, (if (is_row) c_lay.size.height else c_lay.size.width) + m_axis);

        let min_c = max_c;
        if (!is_row) {
            ctx.taffy_tree.computeLayoutWithBaselines(c_tid, TSizeFl<TAvailFl>{ width: TAvailFl.minContent(), height: TAvailFl.maxContent() }, td_measureTaffyNodeWithBaselines, null) catch continue;
            if (c_min_lay := ctx.taffy_tree.layout(c_tid) catch null) {
                min_c = @max(0.0, c_min_lay.size.width + m_axis);
            }
        }

        if (s1 == s0 + 1) {
            const tf = flat[s0];
            if (td_trackFlexFactor(tf) != null) {
                if (tf.kind == .MinMax) {
                    if (tf.min_kind == .MinContent || tf.min_kind == .Auto) {
                        if (min_c > base[s0]) base[s0] = min_c;
                    } else if (tf.min_kind == .MaxContent) {
                        if (max_c > base[s0]) base[s0] = max_c;
                    }
                }
            } else {
                if (tf.kind == .MinContent) {
                    if (min_c > base[s0]) base[s0] = min_c;
                } else if (tf.kind == .MaxContent || tf.kind == .Auto) {
                    if (max_c > base[s0]) base[s0] = max_c;
                } else if (tf.kind == .MinMax) {
                    if (tf.min_kind == .MinContent || tf.min_kind == .Auto) {
                        if (min_c > base[s0]) base[s0] = min_c;
                    } else if (tf.min_kind == .MaxContent) {
                        if (max_c > base[s0]) base[s0] = max_c;
                    }
                    if (tf.max_kind == .MaxContent || tf.max_kind == .Auto) {
                        if (max_c > base[s0]) base[s0] = max_c;
                    } else if (tf.max_kind == .Length) {
                        base[s0] = @min(@max(base[s0], min_c), max_lim[s0]);
                    }
                }
            }
        }

        if (item_cnt < 64) {
            item_s0[item_cnt] = s0;
            item_s1[item_cnt] = s1;
            item_contrib[item_cnt] = max_c;
            item_cnt += 1;
        }
    }

    let used_fr: f32 = 0.0;
    let ti_u: usize = 0;
    while (ti_u < flat_len) : (ti_u += 1) {
        if (fv := td_trackFlexFactor(flat[ti_u])) {
            const cand = if (fv > 1.0) (base[ti_u] / fv) else base[ti_u];
            if (cand > used_fr) used_fr = cand;
        }
    }

    let ii: usize = 0;
    while (ii < item_cnt) : (ii += 1) {
        const s0 = item_s0[ii];
        const s1 = item_s1[ii];
        let fr_sum: f32 = 0.0;
        let inflex_sum: f32 = if (s1 - s0 > 1) gap_px * @as(f32, @floatFromInt(s1 - s0 - 1)) else 0.0;
        let t: usize = s0;
        while (t < s1) : (t += 1) {
            if (fv := td_trackFlexFactor(flat[t])) {
                fr_sum += fv;
            } else {
                inflex_sum += base[t];
            }
        }
        if (fr_sum > 0.0) {
            const hyp_fr = @max(0.0, (item_contrib[ii] - inflex_sum) / @max(1.0, fr_sum));
            if (hyp_fr > used_fr) used_fr = hyp_fr;
        }
    }

    const total_gaps: f32 = if (flat_len > 1) gap_px * @as(f32, @floatFromInt(flat_len - 1)) else 0.0;
    let pass1_sz: f32 = total_gaps;
    let ti_p: usize = 0;
    while (ti_p < flat_len) : (ti_p += 1) {
        if (fv := td_trackFlexFactor(flat[ti_p])) {
            pass1_sz += @max(base[ti_p], used_fr * fv);
        } else {
            pass1_sz += base[ti_p];
        }
    }

    const pb = if (is_row)
        (style.padding.top.resolveOrZero(parent_avail_w) + style.padding.bottom.resolveOrZero(parent_avail_w)
            + style.border.top.resolveOrZero(parent_avail_w) + style.border.bottom.resolveOrZero(parent_avail_w))
    else
        (style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
            + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w));
    const max_dim = if (is_row) style.max_size.height else style.max_size.width;
    const min_dim = if (is_row) style.min_size.height else style.min_size.width;
    if (max_dim.kind == .Length && std.math.isFinite(max_dim.value)) {
        const mx_c = if (style.box_sizing == .BorderBox) @max(0.0, max_dim.value - pb) else max_dim.value;
        if (pass1_sz > mx_c) pass1_sz = mx_c;
    }
    if (min_dim.kind == .Length && std.math.isFinite(min_dim.value)) {
        const mn_c = if (style.box_sizing == .BorderBox) @max(0.0, min_dim.value - pb) else min_dim.value;
        if (pass1_sz < mn_c) pass1_sz = mn_c;
    }

    let has_nonflex_minmax_len = false;
    let ti_m: usize = 0;
    while (ti_m < flat_len) : (ti_m += 1) {
        const tf = flat[ti_m];
        if (td_trackFlexFactor(tf) == null && tf.kind == .MinMax && tf.max_kind == .Length) {
            has_nonflex_minmax_len = true;
            break;
        }
    }

    if (sum_fr < 0.9999 || has_nonflex_minmax_len) {
        let frozen: [64]bool = [false; 64];
        let sz: [64]f32 = [0.0; 64];
        let flex_cnt: usize = 0;
        let ti_f: usize = 0;
        while (ti_f < flat_len) : (ti_f += 1) {
            sz[ti_f] = base[ti_f];
            if (td_trackFlexFactor(flat[ti_f]) != null) {
                frozen[ti_f] = false;
                flex_cnt += 1;
            } else {
                frozen[ti_f] = true;
            }
        }
        let iter: usize = 0;
        while (iter < flex_cnt + 2) : (iter += 1) {
            let rem_fr: f32 = 0.0;
            let used_fixed: f32 = total_gaps;
            let k: usize = 0;
            while (k < flat_len) : (k += 1) {
                if (!frozen[k]) {
                    rem_fr += td_trackFlexFactor(flat[k]) ?? 0.0;
                } else {
                    used_fixed += sz[k];
                }
            }
            if (rem_fr <= 0.0) break;
            const free_space = @max(0.0, pass1_sz - used_fixed);
            const fr_unit = free_space / @max(1.0, rem_fr);
            let froze_any = false;
            k = 0;
            while (k < flat_len) : (k += 1) {
                if (!frozen[k]) {
                    const fv = td_trackFlexFactor(flat[k]) ?? 0.0;
                    if (fr_unit * fv < sz[k] - 0.0001) {
                        frozen[k] = true;
                        froze_any = true;
                    }
                }
            }
            if (!froze_any) {
                k = 0;
                while (k < flat_len) : (k += 1) {
                    if (!frozen[k]) {
                        const fv = td_trackFlexFactor(flat[k]) ?? 0.0;
                        const cand = fr_unit * fv;
                        if (cand > sz[k]) sz[k] = cand;
                    }
                }
                break;
            }
        }
        let out_tracks: [128]taffy.TrackSizingFunction = undefined;
        let ti_o: usize = 0;
        while (ti_o < flat_len) : (ti_o += 1) {
            if (td_trackFlexFactor(flat[ti_o]) != null) {
                out_tracks[ti_o] = taffy.TrackSizingFunction.length(sz[ti_o]);
            } else {
                out_tracks[ti_o] = flat[ti_o];
            }
        }
        const duped = ctx.owned_grid.dupeTracks(ctx.allocator, out_tracks[0..flat_len])?;
        if (is_row) {
            style.grid_template_rows = duped;
        } else {
            style.grid_template_columns = duped;
        }
        return true;
    }

    const final_dim = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (pass1_sz + pb) else pass1_sz);
    if (is_row) {
        style.size.height = final_dim;
    } else {
        style.size.width = final_dim;
    }
    return true;
}

pub fn td_tracksHaveFlexible(tracks: []const taffy.TrackSizingFunction): bool {
    for (tf of tracks) {
        if (td_trackIsFlexible(tf)) return true;
        if (tf.kind == .RepeatCount) {
            for (rtf of tf.repeat_tracks) {
                if (td_trackIsFlexible(rtf)) return true;
            }
        }
    }
    return false;
}

pub fn td_makeIntrinsicFlexTracks(
    allocator: std.mem.Allocator,
    tracks: []const taffy.TrackSizingFunction,
    is_min_content: bool,
): ([]taffy.TrackSizingFunction)? {
    let has_any = false;
    let all_ge_one = true;
    for (tf of tracks) {
        if (tf.kind == .RepeatCount || tf.kind == .RepeatAutoFill || tf.kind == .RepeatAutoFit) {
            return null;
        }
        if (fv := td_trackFlexFactor(tf)) {
            has_any = true;
            if (fv < 1.0 - 0.0001) all_ge_one = false;
        }
    }
    if (!has_any) return null;
    if (!is_min_content && !all_ge_one) return null;
    let out = unsafe { allocator.alloc(taffy.TrackSizingFunction, tracks.len) } catch return null;
    let i: usize = 0;
    while (i < tracks.len) : (i += 1) {
        let tf = tracks[i];
        if (is_min_content) {
            if (tf.kind == .Fr) {
                tf = taffy.TrackSizingFunction.auto();
            } else if (tf.kind == .MinMax && tf.max_kind == .Fr) {
                if (tf.min_kind == .Length) {
                    tf = taffy.TrackSizingFunction.length(tf.min_value);
                } else if (tf.min_kind == .MinContent) {
                    tf = taffy.TrackSizingFunction.minContent();
                } else if (tf.min_kind == .MaxContent) {
                    tf = taffy.TrackSizingFunction.maxContent();
                } else if (tf.min_kind == .Auto) {
                    tf = taffy.TrackSizingFunction.auto();
                }
            }
        } else {
            if (tf.kind == .Fr) {
                tf = taffy.TrackSizingFunction.maxContent();
            } else if (tf.kind == .MinMax && tf.max_kind == .Fr) {
                tf.max_kind = .MaxContent;
                tf.max_value = 0.0;
            }
        }
        out[i] = tf;
    }
    return out;
}

fn td_trackIsFlexible(tf: taffy.TrackSizingFunction): bool {
    if (tf.kind == .Fr) return true;
    if (tf.kind == .MinMax && tf.max_kind == .Fr) return true;
    return false;
}

fn td_trackIsAuto(tf: taffy.TrackSizingFunction): bool {
    if (tf.kind == .Auto) return true;
    if (tf.kind == .MinMax && (tf.min_kind == .Auto || tf.max_kind == .Auto)) return true;
    return false;
}

fn td_tracksHaveAuto(tracks: []const taffy.TrackSizingFunction): bool {
    if (tracks.len == 0) return true;
    for (tf of tracks) {
        if (td_trackIsAuto(tf)) return true;
        if (tf.kind == .RepeatCount || tf.kind == .RepeatAutoFill || tf.kind == .RepeatAutoFit) {
            for (rtf of tf.repeat_tracks) {
                if (td_trackIsAuto(rtf)) return true;
            }
        }
    }
    return false;
}

/// CSS Grid §6.6: Returns true if the grid item explicitly spans >1 track on the
/// given axis and at least one spanned track has a flexible (`fr`) max sizing function.
pub fn td_gridItemSpansMultiWithFlex(
    tracks: []const taffy.TrackSizingFunction,
    c_gp: MoliGridItemPlacement?,
    is_col: bool,
): bool {
    const total_tracks = td_countStaticTrackList(tracks);
    if (total_tracks < 2) return false;
    const gp = c_gp ?? return false;
    const st_line = if (is_col) gp.col_start else gp.row_start;
    const en_line = if (is_col) gp.col_end else gp.row_end;
    const sp_raw = if (is_col) gp.col_span else gp.row_span;
    let start_idx: usize = 0;
    let end_idx: usize = 0;
    if (st_line > 0) {
        start_idx = @intCast(st_line - 1);
        if (en_line > st_line) {
            end_idx = @intCast(en_line - 1);
        } else if (sp_raw > 1) {
            end_idx = start_idx + @as(usize, @intCast(sp_raw));
        } else {
            return false;
        }
    } else if (sp_raw > 1) {
        // When start is auto, only return true if ALL possible spans include a flex track
        // (e.g. all tracks are flexible).
        let ti: usize = 0;
        while (ti < total_tracks) : (ti += 1) {
            const tf_opt = td_expandedTrackAt(tracks, ti);
            if (tf := tf_opt) {
                if (!td_trackIsFlexible(tf)) return false;
            } else {
                return false;
            }
        }
        return true;
    } else {
        return false;
    }
    if (end_idx <= start_idx + 1) return false;
    const clamped_end = @min(end_idx, total_tracks);
    let ti: usize = start_idx;
    while (ti < clamped_end) : (ti += 1) {
        if (tf := td_expandedTrackAt(tracks, ti)) {
            if (td_trackIsFlexible(tf)) return true;
        }
    }
    return false;
}

/// CSS Grid §11.5.1 Step 2.4: Returns true if an item spans >1 track on `tracks`,
/// crosses at least one flexible (`fr`) track, and no spanned track has an intrinsic
/// (`min-content` / `max-content`) min-sizing function. Under a `min-content` container
/// constraint, such an item contributes only its minimum contribution to flexible tracks.
pub fn td_gridItemSpansFlexWithAutoMin(
    tracks: []const taffy.TrackSizingFunction,
    start_p: taffy.GridPlacement,
    end_p: taffy.GridPlacement,
): bool {
    const total_tracks = td_countStaticTrackList(tracks);
    if (total_tracks < 2) return false;
    let start_idx: usize = 0;
    let end_idx: usize = 0;
    if (start_p.kind == .Line && start_p.value > 0) {
        start_idx = @intCast(start_p.value - 1);
        if (end_p.kind == .Line && end_p.value > start_p.value) {
            end_idx = @intCast(end_p.value - 1);
        } else if (end_p.kind == .Span && end_p.value > 1) {
            end_idx = start_idx + @as(usize, @intCast(end_p.value));
        } else {
            return false;
        }
    } else if ((start_p.kind == .Span && start_p.value > 1) || (end_p.kind == .Span && end_p.value > 1)) {
        let ti: usize = 0;
        while (ti < total_tracks) : (ti += 1) {
            const tf_opt = td_expandedTrackAt(tracks, ti);
            if (tf := tf_opt) {
                if (!td_trackIsFlexible(tf)) return false;
                if (tf.kind == .MinMax && tf.min_kind != .Auto) return false;
            } else {
                return false;
            }
        }
        return true;
    } else {
        return false;
    }
    if (end_idx <= start_idx + 1) return false;
    const clamped_end = @min(end_idx, total_tracks);
    let has_flex = false;
    let ti: usize = start_idx;
    while (ti < clamped_end) : (ti += 1) {
        if (tf := td_expandedTrackAt(tracks, ti)) {
            if (tf.kind == .MinMax && (tf.min_kind == .MinContent || tf.min_kind == .MaxContent)) {
                return false;
            }
            if (td_trackIsFlexible(tf)) has_flex = true;
        }
    }
    return has_flex;
}

fn td_trackHasPercent(tf: taffy.TrackSizingFunction): bool {
    if (tf.kind == .Percent) return true;
    if (tf.kind == .MinMax && (tf.min_kind == .Percent || tf.max_kind == .Percent)) return true;
    return false;
}

pub fn td_tracksHavePercent(tracks: []const taffy.TrackSizingFunction): bool {
    for (tf of tracks) {
        if (td_trackHasPercent(tf)) return true;
    }
    return false;
}

pub fn td_makeAutoPercentTracks(
    allocator: std.mem.Allocator,
    tracks: []const taffy.TrackSizingFunction,
): ([]taffy.TrackSizingFunction)! {
    let out = unsafe { allocator.alloc(taffy.TrackSizingFunction, tracks.len) }?;
    let i: usize = 0;
    while (i < tracks.len) : (i += 1) {
        let tf = tracks[i];
        if (tf.kind == .Percent) {
            tf = taffy.TrackSizingFunction.auto();
        } else if (tf.kind == .MinMax) {
            if (tf.min_kind == .Percent) {
                tf.min_kind = .Auto;
                tf.min_value = 0.0;
            }
            if (tf.max_kind == .Percent) {
                tf.max_kind = .Auto;
                tf.max_value = 0.0;
            }
        }
        out[i] = tf;
    }
    return out;
}

pub fn td_hasAutoRepeatTrack(tracks: []const taffy.TrackSizingFunction): bool {
    for (tf of tracks) {
        if (tf.kind == .RepeatAutoFill || tf.kind == .RepeatAutoFit) return true;
    }
    return false;
}

fn td_resolveGridTrackUnits(allocator: std.mem.Allocator, raw: []const u8, font_px: f32, owned: *OwnedGridSlices): ([]const u8)! {
    let has_em = false;
    let has_calc = false;
    let k: usize = 0;
    while (k + 1 < raw.len) : (k += 1) {
        if ((raw[k] == 'e' || raw[k] == 'E') && (raw[k + 1] == 'm' || raw[k + 1] == 'M')) {
            has_em = true;
        }
        if (!has_calc && k + 5 <= raw.len && std.ascii.eqlIgnoreCase(raw[k .. k + 5], "calc(")) {
            has_calc = true;
        }
        if (has_em && has_calc) break;
    }
    if (!has_em && !has_calc) return raw;
    let out = OwnedBytes.init(allocator);
    errdefer out.deinit();
    let in_bracket = false;
    let i: usize = 0;
    let changed = false;
    while (i < raw.len) {
        const ch = raw[i];
        if (ch == '[') {
            in_bracket = true;
            out.appendByte(ch)?;
            i += 1;
            continue;
        }
        if (ch == ']') {
            in_bracket = false;
            out.appendByte(ch)?;
            i += 1;
            continue;
        }
        if (!in_bracket && has_calc && i + 5 <= raw.len && std.ascii.eqlIgnoreCase(raw[i .. i + 5], "calc(")) {
            const prev_ok = (i == 0 || td_isAsciiSpace(raw[i - 1]) || raw[i - 1] == '(' || raw[i - 1] == ',' || raw[i - 1] == ']');
            if (prev_ok) {
                let depth_c: usize = 1;
                let j: usize = i + 5;
                while (j < raw.len && depth_c > 0) : (j += 1) {
                    if (raw[j] == '(') {
                        depth_c += 1;
                    } else if (raw[j] == ')') {
                        depth_c -= 1;
                    }
                }
                if (depth_c == 0 && j > i + 5) {
                    const inner = td_trimAscii(raw[i + 5 .. j - 1]);
                    let folded_px: f32? = null;
                    if (inner.len > 3 && std.ascii.eqlIgnoreCase(inner[inner.len - 3 ..], "rem")) {
                        if (v := std.fmt.parseFloat(f32, td_trimAscii(inner[0 .. inner.len - 3])) catch null) {
                            folded_px = v * 16.0;
                        }
                    } else if (inner.len > 2 && std.ascii.eqlIgnoreCase(inner[inner.len - 2 ..], "em")) {
                        if (v := std.fmt.parseFloat(f32, td_trimAscii(inner[0 .. inner.len - 2])) catch null) {
                            folded_px = v * font_px;
                        }
                    } else if (inner.len > 2 && std.ascii.eqlIgnoreCase(inner[inner.len - 2 ..], "px")) {
                        if (v := std.fmt.parseFloat(f32, td_trimAscii(inner[0 .. inner.len - 2])) catch null) {
                            folded_px = v;
                        }
                    } else if (v := std.fmt.parseFloat(f32, inner) catch null) {
                        if (v == 0.0) {
                            folded_px = 0.0;
                        }
                    }
                    if (folded_px == null && std.mem.indexOfScalar(u8, inner, '%') == null) {
                        let ep = TdCsMathParser{
                            s: inner,
                            size_px: 0.0,
                            pct_base: 0.0,
                            font_px: @as(f64, font_px),
                            root_font_px: 16.0,
                        };
                        if (res := td_csParseExpr(&ep)) {
                            if (std.math.isFinite(res)) {
                                folded_px = @floatCast(if (res < 0.0) @as(f64, 0.0) else res);
                            }
                        }
                    }
                    if (px_val := folded_px) {
                        let buf: [48]u8 = [0; 48];
                        if (fmt_s := std.fmt.bufPrint(&buf, "{d}px", .{ @max(@as(f32, 0.0), px_val) }) catch null) {
                            out.appendSlice(fmt_s)?;
                            i = j;
                            changed = true;
                            continue;
                        }
                    }
                }
            }
        }
        if (!in_bracket && ((ch >= '0' && ch <= '9') || ch == '.')) {
            const prev_ok = (i == 0 || td_isAsciiSpace(raw[i - 1]) || raw[i - 1] == '(' || raw[i - 1] == ',' || raw[i - 1] == ']');
            if (prev_ok) {
                let num_end = i;
                while (num_end < raw.len && ((raw[num_end] >= '0' && raw[num_end] <= '9') || raw[num_end] == '.')) : (num_end += 1) {}
                let unit_len: usize = 0;
                let mult: f32 = 0.0;
                if (num_end + 3 <= raw.len && std.ascii.eqlIgnoreCase(raw[num_end .. num_end + 3], "rem")) {
                    const after = num_end + 3;
                    if (after == raw.len || td_isAsciiSpace(raw[after]) || raw[after] == ')' || raw[after] == ',' || raw[after] == '[') {
                        unit_len = 3;
                        mult = 16.0;
                    }
                } else if (num_end + 2 <= raw.len && std.ascii.eqlIgnoreCase(raw[num_end .. num_end + 2], "em")) {
                    const after = num_end + 2;
                    if (after == raw.len || td_isAsciiSpace(raw[after]) || raw[after] == ')' || raw[after] == ',' || raw[after] == '[') {
                        unit_len = 2;
                        mult = font_px;
                    }
                }
                if (unit_len > 0) {
                    if (val := std.fmt.parseFloat(f32, raw[i..num_end]) catch null) {
                        let buf: [48]u8 = [0; 48];
                        if (fmt_s := std.fmt.bufPrint(&buf, "{d}px", .{ val * mult }) catch null) {
                            out.appendSlice(fmt_s)?;
                            i = num_end + unit_len;
                            changed = true;
                            continue;
                        }
                    }
                }
            }
        }
        out.appendByte(ch)?;
        i += 1;
    }
    if (!changed) {
        out.deinit();
        return raw;
    }
    const sl = out.toOwnedSlice()?;
    return owned.takeStr(allocator, sl);
}

fn td_coalesceAutoRepeatTracks(
    allocator: std.mem.Allocator,
    tracks: []const taffy.TrackSizingFunction,
    owned: *OwnedGridSlices,
): ([]const taffy.TrackSizingFunction)! {
    let needs_coalesce = false;
    let ci: usize = 0;
    while (ci + 1 < tracks.len) : (ci += 1) {
        const k = tracks[ci].kind;
        if ((k == .RepeatAutoFill || k == .RepeatAutoFit) && tracks[ci].repeat_tracks.len == 0
            && tracks[ci + 1].kind == k && tracks[ci + 1].repeat_tracks.len == 0)
        {
            needs_coalesce = true;
            break;
        }
    }
    if (!needs_coalesce) {
        return owned.dupeTracks(allocator, tracks);
    }
    let out = ManagedVec<taffy.TrackSizingFunction>.init(allocator);
    defer out.deinit();
    let i: usize = 0;
    while (i < tracks.len) {
        const k = tracks[i].kind;
        if ((k == .RepeatAutoFill || k == .RepeatAutoFit) && tracks[i].repeat_tracks.len == 0) {
            let j: usize = i + 1;
            while (j < tracks.len && tracks[j].kind == k && tracks[j].repeat_tracks.len == 0) : (j += 1) {}
            if (j - i >= 2) {
                let sub = ManagedVec<taffy.TrackSizingFunction>.init(allocator);
                defer sub.deinit();
                let s: usize = i;
                while (s < j) : (s += 1) {
                    sub.push(tracks[s].inlineRepeatedTrack())?;
                }
                const sub_owned = owned.dupeTracks(allocator, sub.items)?;
                if (k == .RepeatAutoFill) {
                    out.push(taffy.TrackSizingFunction.repeatAutoFillTracks(sub_owned))?;
                } else {
                    out.push(taffy.TrackSizingFunction.repeatAutoFitTracks(sub_owned))?;
                }
                i = j;
                continue;
            }
        }
        out.push(tracks[i])?;
        i += 1;
    }
    return owned.dupeTracks(allocator, out.items);
}

struct TdParsedTemplateResult {
    tracks: []const taffy.TrackSizingFunction = [],
    line_names: []const taffy.NamedGridLine = [],
    exp_track_count: usize = 0,
}

fn td_appendCssLineNamesAt(
    allocator: std.mem.Allocator,
    list: css_grid.GridTemplateTrackList,
    ln: css_grid.GridLineNames,
    line_1based: u32,
    out_names: *ManagedVec<taffy.NamedGridLine>,
    owned: *OwnedGridSlices,
)! {
    let i: usize = 0;
    const cnt = list.lineNameCount(ln);
    while (i < cnt) : (i += 1) {
        const name_raw = list.lineNameAt(ln, i);
        if (name_raw.len == 0) continue;
        const name_owned = owned.dupeStr(allocator, name_raw)?;
        out_names.push(taffy.NamedGridLine{
            name: name_owned,
            line: @intCast(line_1based),
        })?;
    }
}

fn td_listHasNamedLines(list: css_grid.GridTemplateTrackList): bool {
    let i: usize = 0;
    while (i < list.lineSlotCount()) : (i += 1) {
        if (!list.lineSlotAt(i).isEmpty()) return true;
    }
    let j: usize = 0;
    while (j < list.entryCount()) : (j += 1) {
        const entry = list.entryAt(j) orelse continue;
        if (entry.kind == .Repeat) {
            const inner_lns = list.repeatLineNamesOf(entry);
            let k: usize = 0;
            while (k < inner_lns.len) : (k += 1) {
                if (!inner_lns[k].isEmpty()) return true;
            }
        }
    }
    return false;
}

/// Parses a CSS grid template track list via `cap:css/gridTemplate` and expands repeat()
/// entries into `taffy.TrackSizingFunction` + 1-based `taffy.NamedGridLine` slices owned by `owned`.
fn td_parseGridTemplateViaCss(
    allocator: std.mem.Allocator,
    raw: []const u8,
    font_px: f32,
    avail_inner_opt: f32?,
    gap_px: f32,
    owned: *OwnedGridSlices,
    oof_both_axis: bool,
): TdParsedTemplateResult? {
    let list = css_grid.parseGridTemplateTracks(allocator, raw) catch return null;
    defer list.deinit();
    if (!list.isExplicit() || list.entryCount() == 0) return null;

    const has_auto_fit = list.hasAutoFit();
    const has_brackets = td_listHasNamedLines(list);
    const force_expand_auto_fill = oof_both_axis && !has_auto_fit;
    const expand_auto_fill = has_brackets || force_expand_auto_fill;
    if (list.hasAutoRepeat() && !expand_auto_fill) return null;

    let outside_size: f32 = 0.0;
    let outside_tracks: usize = 0;
    if (avail_inner := avail_inner_opt) {
        if (expand_auto_fill) {
            let ei: usize = 0;
            while (ei < list.entryCount()) : (ei += 1) {
                const entry = list.entryAt(ei) orelse continue;
                if (entry.kind == .Track) {
                    outside_tracks += 1;
                    if (tf := td_cssSizingToTaffy(entry.sizing, font_px)) {
                        if (sz := td_resolveDefiniteTrackSize(tf, avail_inner)) {
                            outside_size += sz;
                        }
                    }
                } else if (entry.repeat_kind.isFixed()) {
                    const r_tracks = list.repeatTracksOf(entry);
                    const reps_n = @min(@max(@as(usize, entry.repeat_kind.count), 1), 128);
                    let u_sum: f32 = 0.0;
                    let ti: usize = 0;
                    while (ti < r_tracks.len) : (ti += 1) {
                        if (tf := td_cssSizingToTaffy(r_tracks[ti], font_px)) {
                            if (sz := td_resolveDefiniteTrackSize(tf, avail_inner)) {
                                u_sum += sz;
                            }
                        }
                    }
                    outside_tracks += reps_n * r_tracks.len;
                    outside_size += u_sum * @as(f32, @floatFromInt(reps_n));
                }
            }
        }
    }

    let out_tracks = ManagedVec<taffy.TrackSizingFunction>.init(allocator);
    defer out_tracks.deinit();
    let out_names = ManagedVec<taffy.NamedGridLine>.init(allocator);
    defer out_names.deinit();
    let out_tracks_af = ManagedVec<taffy.TrackSizingFunction>.init(allocator);
    defer out_tracks_af.deinit();

    let line_idx: u32 = 1;
    let exp_count: usize = 0;

    // Leading line names before entry 0.
    td_appendCssLineNamesAt(allocator, list, list.lineSlotAt(0), line_idx, *out_names, owned) catch return null;

    let ei: usize = 0;
    while (ei < list.entryCount()) : (ei += 1) {
        const entry = list.entryAt(ei) orelse continue;
        if (entry.kind == .Track) {
            const tf = td_cssSizingToTaffy(entry.sizing, font_px) orelse return null;
            out_tracks.push(tf) catch return null;
            if (has_brackets && has_auto_fit) out_tracks_af.push(tf) catch return null;
            line_idx += 1;
            exp_count += 1;
        } else {
            const r_tracks = list.repeatTracksOf(entry);
            if (r_tracks.len == 0) {
                td_appendCssLineNamesAt(allocator, list, list.lineSlotAt(ei + 1), line_idx, *out_names, owned) catch return null;
                continue;
            }
            const inner_lns = list.repeatLineNamesOf(entry);
            let sub = ManagedVec<taffy.TrackSizingFunction>.init(allocator);
            defer sub.deinit();
            let ti: usize = 0;
            while (ti < r_tracks.len) : (ti += 1) {
                const tf = td_cssSizingToTaffy(r_tracks[ti], font_px) orelse return null;
                sub.push(tf) catch return null;
            }

            if (entry.repeat_kind.isFixed()) {
                const reps = @min(@max(@as(usize, entry.repeat_kind.count), 1), 128);
                if (has_brackets) {
                    let r: usize = 0;
                    while (r < reps) : (r += 1) {
                        let k: usize = 0;
                        while (k < sub.items.len) : (k += 1) {
                            if (k < inner_lns.len) {
                                td_appendCssLineNamesAt(allocator, list, inner_lns[k], line_idx, *out_names, owned) catch return null;
                            }
                            out_tracks.push(sub.items[k]) catch return null;
                            if (has_auto_fit) out_tracks_af.push(sub.items[k]) catch return null;
                            line_idx += 1;
                            exp_count += 1;
                        }
                        if (sub.items.len < inner_lns.len) {
                            td_appendCssLineNamesAt(allocator, list, inner_lns[sub.items.len], line_idx, *out_names, owned) catch return null;
                        }
                    }
                } else {
                    const sub_owned = owned.dupeTracks(allocator, sub.items) catch return null;
                    out_tracks.push(taffy.TrackSizingFunction.repeatTracks(@as(u16, @intCast(reps)), sub_owned)) catch return null;
                    exp_count += reps * sub.items.len;
                    line_idx += @as(u32, @intCast(reps * sub.items.len));
                }
            } else {
                const is_af = entry.repeat_kind.isAutoFit();
                if (has_brackets && is_af) {
                    const sub_owned = owned.dupeTracks(allocator, sub.items) catch return null;
                    out_tracks_af.push(taffy.TrackSizingFunction.repeatAutoFitTracks(sub_owned)) catch return null;
                }
                let reps: usize = 0;
                let did_expand = false;
                if (expand_auto_fill) {
                    if (avail_inner := avail_inner_opt) {
                        let unit_sum: f32 = 0.0;
                        let k: usize = 0;
                        while (k < sub.items.len) : (k += 1) {
                            if (sz := td_resolveDefiniteTrackSize(sub.items[k], avail_inner)) {
                                unit_sum += sz;
                            }
                        }
                        const rem = avail_inner - outside_size - (@as(f32, @floatFromInt(outside_tracks)) * gap_px);
                        const step = unit_sum + (@as(f32, @floatFromInt(sub.items.len)) * gap_px);
                        if (step > 0.0 && rem >= unit_sum) {
                            const raw_reps: usize = @intFromFloat(@floor((rem + gap_px) / step));
                            reps = @min(@max(raw_reps, 1), 128);
                        } else {
                            reps = 1;
                        }
                        did_expand = true;
                    }
                }
                if (did_expand && reps > 0) {
                    let r: usize = 0;
                    while (r < reps) : (r += 1) {
                        let k: usize = 0;
                        while (k < sub.items.len) : (k += 1) {
                            if (has_brackets && k < inner_lns.len) {
                                td_appendCssLineNamesAt(allocator, list, inner_lns[k], line_idx, *out_names, owned) catch return null;
                            }
                            out_tracks.push(sub.items[k]) catch return null;
                            line_idx += 1;
                            exp_count += 1;
                        }
                        if (has_brackets && sub.items.len < inner_lns.len) {
                            td_appendCssLineNamesAt(allocator, list, inner_lns[sub.items.len], line_idx, *out_names, owned) catch return null;
                        }
                    }
                } else {
                    const sub_owned = owned.dupeTracks(allocator, sub.items) catch return null;
                    if (is_af) {
                        out_tracks.push(taffy.TrackSizingFunction.repeatAutoFitTracks(sub_owned)) catch return null;
                    } else {
                        out_tracks.push(taffy.TrackSizingFunction.repeatAutoFillTracks(sub_owned)) catch return null;
                    }
                    exp_count += 1;
                    line_idx += 1;
                }
            }
        }
        // Trailing line names after this entry.
        td_appendCssLineNamesAt(allocator, list, list.lineSlotAt(ei + 1), line_idx, *out_names, owned) catch return null;
    }

    const chosen_tracks = if (has_brackets && has_auto_fit && out_tracks_af.items.len > 0)
        td_coalesceAutoRepeatTracks(allocator, out_tracks_af.items, owned) catch return null
    else
        td_coalesceAutoRepeatTracks(allocator, out_tracks.items, owned) catch return null;

    const final_names = if (out_names.items.len > 0)
        owned.dupeLineNames(allocator, out_names.items) catch return null
    else
        [];

    return TdParsedTemplateResult{
        tracks: chosen_tracks,
        line_names: final_names,
        exp_track_count: exp_count,
    };
}

fn td_parseGridTemplateAreasRows(
    allocator: std.mem.Allocator,
    raw: []const u8,
    owned: *OwnedGridSlices,
): ([]const []const u8)! {
    let rows = ManagedVec<[]const u8>.init(allocator);
    defer rows.deinit();

    let i: usize = 0;
    while (i < raw.len) {
        while (i < raw.len && raw[i] != '"' && raw[i] != '\'') : (i += 1) {}
        if (i >= raw.len) break;
        const quote = raw[i];
        i += 1;
        const start = i;
        while (i < raw.len && raw[i] != quote) : (i += 1) {}
        if (i > start) {
            rows.push(raw[start..i])?;
        }
        if (i < raw.len) i += 1;
    }
    if (rows.items.len == 0) {
        return [];
    }
    return owned.dupeAreaRows(allocator, rows.items);
}

fn td_hasNamedLine(names: []const taffy.NamedGridLine, target: []const u8): bool {
    for (nl of names) {
        if (std.mem.eql(u8, nl.name, target)) return true;
    }
    return false;
}

pub fn td_resolveNamedPlacementWithAreaLines(
    allocator: std.mem.Allocator,
    raw: []const u8,
    is_end: bool,
    named_lines: []const taffy.NamedGridLine,
    owned: *OwnedGridSlices,
): taffy.GridPlacement? {
    const p = taffy.parseGridPlacement(raw) catch return null;
    if (p.kind == .NamedLine) {
        const is_bare_ident = td_isPureAreaIdent(td_trimAscii(raw));
        if (is_bare_ident || !td_hasNamedLine(named_lines, p.name)) {
            const suffix: []const u8 = if (is_end) "-end" else "-start";
            let buf = unsafe { allocator.alloc(u8, p.name.len + suffix.len) } catch return p;
            @memcpy(buf[0..p.name.len], p.name);
            @memcpy(buf[p.name.len..], suffix);
            const full_name = owned.takeStr(allocator, buf) catch return p;
            if (td_hasNamedLine(named_lines, full_name)) {
                return taffy.GridPlacement.namedLine(full_name, p.value);
            }
        }
    }
    return p;
}

/// Derives implicit `<area>-start` / `<area>-end` named grid lines from `areas_raw`
/// using `cap:css/gridTemplate.parseGridTemplateAreas` and appends them onto `existing_names`
/// for either columns (`is_row == false`) or rows (`is_row == true`).
/// When `clamp_span > 0` (subgridded axis), clamps lines to `[1 .. clamp_span + 1]` and omits areas starting beyond `clamp_span`.
struct TdAreaBounds {
    name: []const u8,
    min_c: u32,
    max_c: u32,
    min_r: u32,
    max_r: u32,
}

fn td_appendAreaNamedLinesFromRows(
    allocator: std.mem.Allocator,
    area_rows: []const []const u8,
    existing_names: []const taffy.NamedGridLine,
    is_row: bool,
    clamp_span: u32,
    owned: *OwnedGridSlices,
): ([]const taffy.NamedGridLine)! {
    if (area_rows.len == 0) return existing_names;

    let areas: [64]TdAreaBounds = undefined;
    let a_len: usize = 0;

    let r_idx: u32 = 0;
    while (@as(usize, r_idx) < area_rows.len) : (r_idx += 1) {
        let it = std.mem.tokenizeAny(u8, area_rows[@as(usize, r_idx)], " \t\r\n");
        let c_idx: u32 = 0;
        while (tok := it.next()) : (c_idx += 1) {
            if (tok.len == 0 || tok[0] == '.') continue;
            let found_i: usize? = null;
            let k: usize = 0;
            while (k < a_len) : (k += 1) {
                if (std.mem.eql(u8, areas[k].name, tok)) {
                    found_i = k;
                    break;
                }
            }
            if (fi := found_i) {
                if (c_idx < areas[fi].min_c) areas[fi].min_c = c_idx;
                if (c_idx > areas[fi].max_c) areas[fi].max_c = c_idx;
                if (r_idx < areas[fi].min_r) areas[fi].min_r = r_idx;
                if (r_idx > areas[fi].max_r) areas[fi].max_r = r_idx;
            } else if (a_len < 64) {
                areas[a_len] = TdAreaBounds{
                    name: tok,
                    min_c: c_idx,
                    max_c: c_idx,
                    min_r: r_idx,
                    max_r: r_idx,
                };
                a_len += 1;
            }
        }
    }
    if (a_len == 0) return existing_names;

    let merged = ManagedVec<taffy.NamedGridLine>.init(allocator);
    defer merged.deinit();
    merged.appendSlice(existing_names)?;

    let k: usize = 0;
    while (k < a_len) : (k += 1) {
        const ab = areas[k];
        const min_t = if (is_row) ab.min_r else ab.min_c;
        const max_t = if (is_row) ab.max_r else ab.max_c;
        if (clamp_span > 0 && min_t >= clamp_span) continue;
        const start_line: u32 = min_t + 1;
        let end_line: u32 = max_t + 2;
        if (clamp_span > 0 && end_line > clamp_span + 1) {
            end_line = clamp_span + 1;
        }
        const s_suffix = "-start";
        let s_buf = unsafe { allocator.alloc(u8, ab.name.len + s_suffix.len) }?;
        @memcpy(s_buf[0..ab.name.len], ab.name);
        @memcpy(s_buf[ab.name.len..], s_suffix);
        const start_name = owned.takeStr(allocator, s_buf)?;
        merged.push(taffy.NamedGridLine{
            name: start_name,
            line: @intCast(start_line),
        })?;

        const e_suffix = "-end";
        let e_buf = unsafe { allocator.alloc(u8, ab.name.len + e_suffix.len) }?;
        @memcpy(e_buf[0..ab.name.len], ab.name);
        @memcpy(e_buf[ab.name.len..], e_suffix);
        const end_name = owned.takeStr(allocator, e_buf)?;
        merged.push(taffy.NamedGridLine{
            name: end_name,
            line: @intCast(end_line),
        })?;
    }

    if (merged.items.len == existing_names.len) return existing_names;
    let si: usize = 1;
    while (si < merged.items.len) : (si += 1) {
        const key = merged.items[si];
        let sj: usize = si;
        while (sj > 0 && merged.items[sj - 1].line > key.line) : (sj -= 1) {
            merged.items[sj] = merged.items[sj - 1];
        }
        merged.items[sj] = key;
    }
    return owned.dupeLineNames(allocator, merged.items);
}

fn td_appendAreaNamedLinesAxis(
    allocator: std.mem.Allocator,
    areas_raw: []const u8,
    area_rows: []const []const u8,
    existing_names: []const taffy.NamedGridLine,
    is_row: bool,
    clamp_span: u32,
    owned: *OwnedGridSlices,
): ([]const taffy.NamedGridLine)! {
    if (areas_raw.len == 0) return existing_names;
    let parsed = css_grid.parseGridTemplateAreas(allocator, areas_raw) catch {
        return td_appendAreaNamedLinesFromRows(allocator, area_rows, existing_names, is_row, clamp_span, owned);
    };
    defer parsed.deinit();
    if (parsed.isNone() || parsed.areaCount() == 0) {
        return td_appendAreaNamedLinesFromRows(allocator, area_rows, existing_names, is_row, clamp_span, owned);
    }

    const pool = parsed.text_pool.asSlice();
    let merged = ManagedVec<taffy.NamedGridLine>.init(allocator);
    defer merged.deinit();
    merged.appendSlice(existing_names)?;

    let k: usize = 0;
    while (k < parsed.areas.items.len) : (k += 1) {
        const ab = parsed.areas.items[k];
        const area_name = (css_grid.GridStrSpan{ off: ab.name_off, len: ab.name_len }).slice(pool);
        if (area_name.len == 0) continue;
        const start_line: u32 = if (is_row) ab.row_start else ab.col_start;
        let end_line: u32 = if (is_row) ab.row_end else ab.col_end;
        const min_t: u32 = if (start_line > 0) start_line - 1 else 0;
        if (clamp_span > 0 && min_t >= clamp_span) continue;
        if (clamp_span > 0 && end_line > clamp_span + 1) {
            end_line = clamp_span + 1;
        }
        const s_suffix = "-start";
        let s_buf = unsafe { allocator.alloc(u8, area_name.len + s_suffix.len) }?;
        @memcpy(s_buf[0..area_name.len], area_name);
        @memcpy(s_buf[area_name.len..], s_suffix);
        const start_name = owned.takeStr(allocator, s_buf)?;
        merged.push(taffy.NamedGridLine{
            name: start_name,
            line: @intCast(start_line),
        })?;

        const e_suffix = "-end";
        let e_buf = unsafe { allocator.alloc(u8, area_name.len + e_suffix.len) }?;
        @memcpy(e_buf[0..area_name.len], area_name);
        @memcpy(e_buf[area_name.len..], e_suffix);
        const end_name = owned.takeStr(allocator, e_buf)?;
        merged.push(taffy.NamedGridLine{
            name: end_name,
            line: @intCast(end_line),
        })?;
    }

    if (merged.items.len == existing_names.len) return existing_names;
    // Sort named lines by ascending line index (stable) so inherited + area named lines resolve in track order.
    let si: usize = 1;
    while (si < merged.items.len) : (si += 1) {
        const key = merged.items[si];
        let sj: usize = si;
        while (sj > 0 && merged.items[sj - 1].line > key.line) : (sj -= 1) {
            merged.items[sj] = merged.items[sj - 1];
        }
        merged.items[sj] = key;
    }
    return owned.dupeLineNames(allocator, merged.items);
}

pub fn td_isPureAreaIdent(raw: []const u8): bool {
    if (raw.len == 0) return false;
    let i: usize = 0;
    while (i < raw.len) : (i += 1) {
        const ch = raw[i];
        if (ch == '/' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') return false;
    }
    return true;
}

struct TdAutoPlaceItem {
    tid: taffy.NodeId,
    col_start: usize = 0,
    col_end: usize = 1,
    col_span: usize = 1,
    row_start: usize = 0,
    row_end: usize = 1,
    row_span: usize = 1,
    has_col: bool = false,
    has_row: bool = false,
}

fn td_autoPlaceIsFree(
    occ: []const bool,
    stride: usize,
    max_rows: usize,
    c0: usize,
    r0: usize,
    cs: usize,
    rs: usize,
): bool {
    if (c0 + cs > stride || r0 + rs > max_rows) return false;
    let r = r0;
    while (r < r0 + rs) : (r += 1) {
        let c = c0;
        while (c < c0 + cs) : (c += 1) {
            if (occ[r * stride + c]) return false;
        }
    }
    return true;
}

fn td_autoPlaceMark(
    occ: []bool,
    stride: usize,
    max_rows: usize,
    c0: usize,
    r0: usize,
    cs: usize,
    rs: usize,
) {
    let r = r0;
    while (r < r0 + rs && r < max_rows) : (r += 1) {
        let c = c0;
        while (c < c0 + cs && c < stride) : (c += 1) {
            occ[r * stride + c] = true;
        }
    }
}

/// Implements CSS Grid §8.5 auto-placement ordering when a grid mixes items locked
/// on the secondary axis only (e.g. `has_col && !has_row` in row flow) with fully-auto
/// items (`!has_col && !has_row`). Taffy's built-in Pass 2b places both definite-row and
/// definite-column items before auto items, violating §8.5 step 4 DOM-order placement.
pub fn td_fixGridAutoPlacementOrder(
    ctx: *TaffyDriverCtx,
    grid_style: *const taffy.Style,
    child_tids: []const taffy.NodeId,
    exp_cols_override: u32,
    exp_rows_override: u32,
): ! {
    if (child_tids.len < 2) return;
    const is_col_flow = (grid_style.grid_auto_flow == .Column || grid_style.grid_auto_flow == .ColumnDense);
    const is_dense = (grid_style.grid_auto_flow == .RowDense || grid_style.grid_auto_flow == .ColumnDense);
    const exp_cols: u32 = if (exp_cols_override > 0) exp_cols_override else @intCast(grid_style.grid_template_columns.len);
    const exp_rows: u32 = if (exp_rows_override > 0) exp_rows_override else @intCast(grid_style.grid_template_rows.len);

    let items = ManagedVec<TdAutoPlaceItem>.init(ctx.allocator);
    defer items.deinit();

    let has_secondary_only = false;
    let secondary_only_count: usize = 0;
    let has_both_auto = false;
    let num_cols: usize = if (exp_cols > 0) @intCast(exp_cols) else 1;
    let num_rows: usize = if (exp_rows > 0) @intCast(exp_rows) else 1;
    let sum_col_spans: usize = 0;
    let sum_row_spans: usize = 0;
    let max_def_col_end: usize = num_cols;
    let max_def_row_end: usize = num_rows;

    for (tid of child_tids) {
        const c_style_opt = ctx.taffy_tree.style(tid) catch null;
        if (c_style := c_style_opt) {
            if (c_style.position == .Absolute || c_style.position == .Fixed) continue;
            // Let taffy handle grid-area shorthand or unresolved negative lines on implicit grids.
            if (c_style.grid_area.len > 0) return;
            if (exp_cols == 0) {
                if ((c_style.grid_column.start.kind == .Line && c_style.grid_column.start.value < 0)
                    || (c_style.grid_column.end.kind == .Line && c_style.grid_column.end.value < 0))
                {
                    return;
                }
            }
            if (exp_rows == 0) {
                if ((c_style.grid_row.start.kind == .Line && c_style.grid_row.start.value < 0)
                    || (c_style.grid_row.end.kind == .Line && c_style.grid_row.end.value < 0))
                {
                    return;
                }
            }

            const cr = td_resolveSubgridSpanInParent(
                c_style.grid_column.start,
                c_style.grid_column.end,
                exp_cols,
                grid_style.grid_template_column_names,
            );
            const rr = td_resolveSubgridSpanInParent(
                c_style.grid_row.start,
                c_style.grid_row.end,
                exp_rows,
                grid_style.grid_template_row_names,
            );

            const cs: usize = if (cr.span > 0) @intCast(cr.span) else 1;
            const rs: usize = if (rr.span > 0) @intCast(rr.span) else 1;
            const c0: usize = @intCast(cr.start_0);
            const r0: usize = @intCast(rr.start_0);

            const item = TdAutoPlaceItem{
                tid: tid,
                col_start: c0,
                col_end: c0 + cs,
                col_span: cs,
                row_start: r0,
                row_end: r0 + rs,
                row_span: rs,
                has_col: cr.is_definite_start,
                has_row: rr.is_definite_start,
            };

            if (!is_col_flow && item.has_col && !item.has_row) {
                has_secondary_only = true;
                secondary_only_count += 1;
            }
            if (is_col_flow && item.has_row && !item.has_col) {
                has_secondary_only = true;
                secondary_only_count += 1;
            }
            if (!item.has_col && !item.has_row) has_both_auto = true;

            if (item.has_col && item.col_end > num_cols) num_cols = item.col_end;
            if (item.has_row && item.row_end > num_rows) num_rows = item.row_end;
            if (cs > num_cols) num_cols = cs;
            if (rs > num_rows) num_rows = rs;
            if (item.has_col && item.col_end > max_def_col_end) max_def_col_end = item.col_end;
            if (item.has_row && item.row_end > max_def_row_end) max_def_row_end = item.row_end;
            sum_col_spans += cs;
            sum_row_spans += rs;

            items.push(item)?;
        }
    }

    if (!has_secondary_only || (!has_both_auto && secondary_only_count < 2) || items.items.len < 2) return;

    const max_cols: usize = if (!is_col_flow) num_cols else (max_def_col_end + sum_col_spans + 4);
    const max_rows: usize = if (is_col_flow) num_rows else (max_def_row_end + sum_row_spans + 4);
    if (max_cols == 0 || max_rows == 0 || max_cols > 512 || max_rows > 512 || max_cols * max_rows > 65536) return;

    let occ = unsafe { ctx.allocator.alloc(bool, max_cols * max_rows) }?;
    defer unsafe { ctx.allocator.free(occ); }
    @memset(occ, false);

    // Step 1: Place items definite on both axes.
    for (it of items.items) {
        if (it.has_col && it.has_row) {
            td_autoPlaceMark(occ, max_cols, max_rows, it.col_start, it.row_start, it.col_span, it.row_span);
        }
    }

    // Step 2: Place items definite on the primary axis only.
    if (!is_col_flow) {
        for (*it of items.items) {
            if (it.has_row && !it.has_col) {
                let c: usize = 0;
                while (c + it.col_span <= max_cols) : (c += 1) {
                    if (td_autoPlaceIsFree(occ, max_cols, max_rows, c, it.row_start, it.col_span, it.row_span)) {
                        it.col_start = c;
                        it.col_end = c + it.col_span;
                        it.has_col = true;
                        td_autoPlaceMark(occ, max_cols, max_rows, c, it.row_start, it.col_span, it.row_span);
                        if (it.col_end > num_cols) num_cols = it.col_end;
                        break;
                    }
                }
            }
        }
    } else {
        for (*it of items.items) {
            if (it.has_col && !it.has_row) {
                let r: usize = 0;
                while (r + it.row_span <= max_rows) : (r += 1) {
                    if (td_autoPlaceIsFree(occ, max_cols, max_rows, it.col_start, r, it.col_span, it.row_span)) {
                        it.row_start = r;
                        it.row_end = r + it.row_span;
                        it.has_row = true;
                        td_autoPlaceMark(occ, max_cols, max_rows, it.col_start, r, it.col_span, it.row_span);
                        if (it.row_end > num_rows) num_rows = it.row_end;
                        break;
                    }
                }
            }
        }
    }

    // Step 4: Place remaining items in DOM order with sparse/dense cursor.
    let cur_c: usize = 0;
    let cur_r: usize = 0;
    if (!is_col_flow) {
        for (*it of items.items) {
            if (it.has_col && it.has_row) continue;
            if (is_dense) {
                cur_c = 0;
                cur_r = 0;
            }
            if (it.has_col && !it.has_row) {
                // Locked column, auto row.
                let search_r: usize = cur_r;
                if (!is_dense && it.col_start < cur_c) {
                    search_r += 1;
                }
                let r: usize = search_r;
                while (r + it.row_span <= max_rows) : (r += 1) {
                    if (td_autoPlaceIsFree(occ, max_cols, max_rows, it.col_start, r, it.col_span, it.row_span)) {
                        it.row_start = r;
                        it.row_end = r + it.row_span;
                        it.has_row = true;
                        td_autoPlaceMark(occ, max_cols, max_rows, it.col_start, r, it.col_span, it.row_span);
                        if (it.row_end > num_rows) num_rows = it.row_end;
                        cur_r = r;
                        cur_c = it.col_end;
                        if (cur_c >= num_cols) {
                            cur_c = 0;
                            cur_r += 1;
                        }
                        break;
                    }
                }
            } else {
                // Both auto.
                let placed = false;
                let r: usize = cur_r;
                while (r + it.row_span <= max_rows && !placed) : (r += 1) {
                    let c: usize = if (r == cur_r) cur_c else 0;
                    while (c + it.col_span <= num_cols) : (c += 1) {
                        if (td_autoPlaceIsFree(occ, max_cols, max_rows, c, r, it.col_span, it.row_span)) {
                            it.col_start = c;
                            it.col_end = c + it.col_span;
                            it.row_start = r;
                            it.row_end = r + it.row_span;
                            it.has_col = true;
                            it.has_row = true;
                            td_autoPlaceMark(occ, max_cols, max_rows, c, r, it.col_span, it.row_span);
                            if (it.row_end > num_rows) num_rows = it.row_end;
                            cur_r = r;
                            cur_c = it.col_end;
                            if (cur_c >= num_cols) {
                                cur_c = 0;
                                cur_r += 1;
                            }
                            placed = true;
                            break;
                        }
                    }
                }
            }
        }
    } else {
        for (*it of items.items) {
            if (it.has_col && it.has_row) continue;
            if (is_dense) {
                cur_c = 0;
                cur_r = 0;
            }
            if (it.has_row && !it.has_col) {
                // Locked row, auto column.
                let search_c: usize = cur_c;
                if (!is_dense && it.row_start < cur_r) {
                    search_c += 1;
                }
                let c: usize = search_c;
                while (c + it.col_span <= max_cols) : (c += 1) {
                    if (td_autoPlaceIsFree(occ, max_cols, max_rows, c, it.row_start, it.col_span, it.row_span)) {
                        it.col_start = c;
                        it.col_end = c + it.col_span;
                        it.has_col = true;
                        td_autoPlaceMark(occ, max_cols, max_rows, c, it.row_start, it.col_span, it.row_span);
                        if (it.col_end > num_cols) num_cols = it.col_end;
                        cur_c = c;
                        cur_r = it.row_end;
                        if (cur_r >= num_rows) {
                            cur_r = 0;
                            cur_c += 1;
                        }
                        break;
                    }
                }
            } else {
                // Both auto.
                let placed = false;
                let c: usize = cur_c;
                while (c + it.col_span <= max_cols && !placed) : (c += 1) {
                    let r: usize = if (c == cur_c) cur_r else 0;
                    while (r + it.row_span <= num_rows) : (r += 1) {
                        if (td_autoPlaceIsFree(occ, max_cols, max_rows, c, r, it.col_span, it.row_span)) {
                            it.col_start = c;
                            it.col_end = c + it.col_span;
                            it.row_start = r;
                            it.row_end = r + it.row_span;
                            it.has_col = true;
                            it.has_row = true;
                            td_autoPlaceMark(occ, max_cols, max_rows, c, r, it.col_span, it.row_span);
                            if (it.col_end > num_cols) num_cols = it.col_end;
                            cur_c = c;
                            cur_r = it.row_end;
                            if (cur_r >= num_rows) {
                                cur_r = 0;
                                cur_c += 1;
                            }
                            placed = true;
                            break;
                        }
                    }
                }
            }
        }
    }

    // Write back concrete 1-based line placements for all placed items.
    for (it of items.items) {
        if (!it.has_col || !it.has_row) continue;
        if (c_style_val := ctx.taffy_tree.style(it.tid) catch null) {
            let cs = c_style_val;
            cs.grid_column.start = taffy.GridPlacement.line(@intCast(it.col_start + 1));
            cs.grid_column.end = taffy.GridPlacement.line(@intCast(it.col_end + 1));
            cs.grid_row.start = taffy.GridPlacement.line(@intCast(it.row_start + 1));
            cs.grid_row.end = taffy.GridPlacement.line(@intCast(it.row_end + 1));
            td_setStylePreservingTracks(ctx, it.tid, cs)?;
        }
    }
}

struct TdGridExplicitLines {
    cols: u32 = 0,
    rows: u32 = 0,
}

/// Parses CSS `grid-template-columns`, `grid-template-rows`, `grid-template-areas`,
/// `grid-auto-columns`, and `grid-auto-rows` and attaches heap-owned slices to `style`.
/// Returns the true 1-based explicit line counts (including expanded `auto-fit` repeat counts
/// when named lines `[...]` are present).
pub fn td_injectGridTemplateTracks(
    ctx: *TaffyDriverCtx,
    style: *taffy.Style,
    dom_node: u32,
    gp_opt: MoliGridItemPlacement?,
    parent_avail_w: f32,
    parent_avail_h: f32?,
    is_inline_grid: bool,
): TdGridExplicitLines! {
    let avail_inner_w: f32? = td_resolveSubtreeAvailWidth(style, parent_avail_w);
    if (style.size.width.isAuto()) {
        if (is_inline_grid) {
            avail_inner_w = null;
        } else if (std.math.isFinite(parent_avail_w)) {
            const pad_l = style.padding.left.resolveOrZero(parent_avail_w);
            const pad_r = style.padding.right.resolveOrZero(parent_avail_w);
            const bdr_l = style.border.left.resolveOrZero(parent_avail_w);
            const bdr_r = style.border.right.resolveOrZero(parent_avail_w);
            const mar_l = style.margin.left.resolveOrZero(parent_avail_w);
            const mar_r = style.margin.right.resolveOrZero(parent_avail_w);
            let inset_lr: f32 = 0.0;
            if ((style.position == .Absolute || style.position == .Fixed)
                && !style.inset.left.isAuto() && !style.inset.right.isAuto())
            {
                inset_lr = style.inset.left.resolveOrZero(parent_avail_w) + style.inset.right.resolveOrZero(parent_avail_w);
            }
            const w = parent_avail_w - inset_lr - pad_l - pad_r - bdr_l - bdr_r - mar_l - mar_r;
            avail_inner_w = if (w > 0.0) w else 0.0;
        } else {
            avail_inner_w = null;
        }
    } else if (w_val := avail_inner_w) {
        if (style.box_sizing == .BorderBox) {
            const pad_l = style.padding.left.resolveOrZero(parent_avail_w);
            const pad_r = style.padding.right.resolveOrZero(parent_avail_w);
            const bdr_l = style.border.left.resolveOrZero(parent_avail_w);
            const bdr_r = style.border.right.resolveOrZero(parent_avail_w);
            const inner = w_val - pad_l - pad_r - bdr_l - bdr_r;
            avail_inner_w = if (inner > 0.0) inner else 0.0;
        }
    }
    let avail_inner_h: f32? = td_resolveSubtreeAvailHeight(style, parent_avail_w, parent_avail_h);
    if (avail_inner_h == null) {
        if (min_h_raw := style.min_size.height.resolve(parent_avail_h)) {
            if (max_h_raw := style.max_size.height.resolve(parent_avail_h)) {
                if (std.math.isFinite(min_h_raw) && std.math.isFinite(max_h_raw) && min_h_raw >= max_h_raw) {
                    let eff_h = min_h_raw;
                    if (style.box_sizing == .BorderBox) {
                        const pad_t = style.padding.top.resolveOrZero(parent_avail_w);
                        const pad_b = style.padding.bottom.resolveOrZero(parent_avail_w);
                        const bdr_t = style.border.top.resolveOrZero(parent_avail_w);
                        const bdr_b = style.border.bottom.resolveOrZero(parent_avail_w);
                        const inner = eff_h - pad_t - pad_b - bdr_t - bdr_b;
                        eff_h = if (inner > 0.0) inner else 0.0;
                    }
                    avail_inner_h = eff_h;
                }
            }
        }
    }
    const col_gap_px: f32 = if (aw := avail_inner_w) style.gap.width.resolveOrZero(aw) else 0.0;
    const row_gap_px: f32 = if (ah := avail_inner_h) style.gap.height.resolveOrZero(ah) else 0.0;
    let exp_col_tracks: usize = 0;
    let exp_row_tracks: usize = 0;

    const oof_both_x = (style.position == .Absolute || style.position == .Fixed)
        && style.size.width.isAuto()
        && !style.inset.left.isAuto() && !style.inset.right.isAuto()
        && avail_inner_w != null;
    const oof_both_y = (style.position == .Absolute || style.position == .Fixed)
        && style.size.height.isAuto()
        && !style.inset.top.isAuto() && !style.inset.bottom.isAuto()
        && avail_inner_h != null;

    const cv_opt = td_getComputedValues(ctx.styles, dom_node);
    let font_px: f32 = 16.0;
    let cols_is_subgrid = false;
    let rows_is_subgrid = false;
    if (cv := cv_opt) {
        font_px = if (std.math.isFinite(cv.inherited_font.font_size_px) && cv.inherited_font.font_size_px > 0.0) cv.inherited_font.font_size_px else 16.0;
        const cols_raw = td_trimAscii(cv.grid_extra.grid_template_columns_raw);
        cols_is_subgrid = taffy.isSubgridTemplate(cols_raw);
        if (cols_raw.len > 0 && !td_eqlIgnoreCaseAscii(cols_raw, "none") && !cols_is_subgrid) {
            const cols_res = td_resolveGridTrackUnits(ctx.allocator, cols_raw, font_px, &ctx.owned_grid) catch cols_raw;
            if (pc_css := td_parseGridTemplateViaCss(ctx.allocator, cols_res, font_px, avail_inner_w, col_gap_px, &ctx.owned_grid, oof_both_x)) {
                exp_col_tracks = pc_css.exp_track_count;
                if (pc_css.line_names.len > 0) {
                    style.grid_template_column_names = pc_css.line_names;
                }
                if (pc_css.tracks.len > 0) {
                    style.grid_template_columns = pc_css.tracks;
                }
            } else if (pc := taffy.parseGridTemplateTracks(cols_res) catch null) {
                exp_col_tracks = pc.track_len;
                if (pc.line_name_len > 0) {
                    style.grid_template_column_names = ctx.owned_grid.dupeLineNames(ctx.allocator, pc.line_names[0..pc.line_name_len])?;
                }
                if (pc.track_len > 0) {
                    style.grid_template_columns = td_coalesceAutoRepeatTracks(ctx.allocator, pc.tracks[0..pc.track_len], &ctx.owned_grid)?;
                }
            }
        }

        const rows_raw = td_trimAscii(cv.grid_extra.grid_template_rows_raw);
        rows_is_subgrid = taffy.isSubgridTemplate(rows_raw);
        if (rows_raw.len > 0 && !td_eqlIgnoreCaseAscii(rows_raw, "none") && !rows_is_subgrid) {
            const rows_res = td_resolveGridTrackUnits(ctx.allocator, rows_raw, font_px, &ctx.owned_grid) catch rows_raw;
            if (pr_css := td_parseGridTemplateViaCss(ctx.allocator, rows_res, font_px, avail_inner_h, row_gap_px, &ctx.owned_grid, oof_both_y)) {
                exp_row_tracks = pr_css.exp_track_count;
                if (pr_css.line_names.len > 0) {
                    style.grid_template_row_names = pr_css.line_names;
                }
                if (pr_css.tracks.len > 0) {
                    style.grid_template_rows = pr_css.tracks;
                }
            } else if (pr := taffy.parseGridTemplateTracks(rows_res) catch null) {
                exp_row_tracks = pr.track_len;
                if (pr.line_name_len > 0) {
                    style.grid_template_row_names = ctx.owned_grid.dupeLineNames(ctx.allocator, pr.line_names[0..pr.line_name_len])?;
                }
                if (pr.track_len > 0) {
                    style.grid_template_rows = td_coalesceAutoRepeatTracks(ctx.allocator, pr.tracks[0..pr.track_len], &ctx.owned_grid)?;
                }
            }
        }
    }

    if (gp := gp_opt) {
        const ac_raw = td_trimAscii(gp.grid_auto_columns_raw);
        if (ac_raw.len > 0) {
            if (ac_css := td_parseAutoTracksViaCss(ctx.allocator, ac_raw, font_px, &ctx.owned_grid)) {
                style.grid_auto_columns_list = ac_css;
                style.grid_auto_columns = ac_css[0];
            } else if (pr := taffy.parseGridTemplateTracks(ac_raw) catch null) {
                if (pr.track_len > 0) {
                    const ac_list = ctx.owned_grid.dupeTracks(ctx.allocator, pr.tracks[0..pr.track_len])?;
                    style.grid_auto_columns_list = ac_list;
                    style.grid_auto_columns = ac_list[0];
                }
            } else if (ac_t := taffy.parseTrackSizingFunction(ac_raw) catch null) {
                style.grid_auto_columns = ac_t;
            }
        }
        const ar_raw = td_trimAscii(gp.grid_auto_rows_raw);
        if (ar_raw.len > 0) {
            if (ar_css := td_parseAutoTracksViaCss(ctx.allocator, ar_raw, font_px, &ctx.owned_grid)) {
                style.grid_auto_rows_list = ar_css;
                style.grid_auto_rows = ar_css[0];
            } else if (pr := taffy.parseGridTemplateTracks(ar_raw) catch null) {
                if (pr.track_len > 0) {
                    const ar_list = ctx.owned_grid.dupeTracks(ctx.allocator, pr.tracks[0..pr.track_len])?;
                    style.grid_auto_rows_list = ar_list;
                    style.grid_auto_rows = ar_list[0];
                }
            } else if (ar_t := taffy.parseTrackSizingFunction(ar_raw) catch null) {
                style.grid_auto_rows = ar_t;
            }
        }
        const areas_raw = td_trimAscii(gp.grid_template_areas_raw);
        if (areas_raw.len > 0 && !td_eqlIgnoreCaseAscii(areas_raw, "none")) {
            const area_rows = td_parseGridTemplateAreasRows(ctx.allocator, areas_raw, &ctx.owned_grid)?;
            if (area_rows.len > 0) {
                style.grid_template_areas = area_rows;
                let area_cols_cnt: usize = 0;
                let ait = std.mem.tokenizeAny(u8, area_rows[0], " \t\r\n");
                while (ait.next() != null) {
                    area_cols_cnt += 1;
                }
                if (!cols_is_subgrid) {
                    if (area_cols_cnt > style.grid_template_columns.len) {
                        let ext = ManagedVec<taffy.TrackSizingFunction>.init(ctx.allocator);
                        defer ext.deinit();
                        ext.appendSlice(style.grid_template_columns)?;
                        while (ext.items.len < area_cols_cnt) {
                            ext.push(style.grid_auto_columns)?;
                        }
                        style.grid_template_columns = ctx.owned_grid.dupeTracks(ctx.allocator, ext.items)?;
                    }
                    style.grid_template_column_names = td_appendAreaNamedLinesAxis(
                        ctx.allocator,
                        areas_raw,
                        area_rows,
                        style.grid_template_column_names,
                        false,
                        0,
                        &ctx.owned_grid,
                    )?;
                    if (area_cols_cnt > exp_col_tracks) exp_col_tracks = area_cols_cnt;
                }
                if (!rows_is_subgrid) {
                    if (area_rows.len > style.grid_template_rows.len) {
                        let ext = ManagedVec<taffy.TrackSizingFunction>.init(ctx.allocator);
                        defer ext.deinit();
                        ext.appendSlice(style.grid_template_rows)?;
                        while (ext.items.len < area_rows.len) {
                            ext.push(style.grid_auto_rows)?;
                        }
                        style.grid_template_rows = ctx.owned_grid.dupeTracks(ctx.allocator, ext.items)?;
                    }
                    style.grid_template_row_names = td_appendAreaNamedLinesAxis(
                        ctx.allocator,
                        areas_raw,
                        area_rows,
                        style.grid_template_row_names,
                        true,
                        0,
                        &ctx.owned_grid,
                    )?;
                    if (area_rows.len > exp_row_tracks) exp_row_tracks = area_rows.len;
                }
            }
        }
    }
    const static_col_tracks = td_countStaticTrackList(style.grid_template_columns);
    let final_col_tracks = if (static_col_tracks > exp_col_tracks) static_col_tracks else exp_col_tracks;
    if (td_hasAutoRepeatTrack(style.grid_template_columns)) {
        if (aw := avail_inner_w) {
            if (std.math.isFinite(aw)) {
                const exp_cnt = td_expandedTrackCount(style.grid_template_columns, aw, col_gap_px);
                if (exp_cnt > final_col_tracks) final_col_tracks = exp_cnt;
            }
        }
    }
    const static_row_tracks = td_countStaticTrackList(style.grid_template_rows);
    let final_row_tracks = if (static_row_tracks > exp_row_tracks) static_row_tracks else exp_row_tracks;
    if (td_hasAutoRepeatTrack(style.grid_template_rows)) {
        if (ah := avail_inner_h) {
            if (std.math.isFinite(ah)) {
                const exp_cnt = td_expandedTrackCount(style.grid_template_rows, ah, row_gap_px);
                if (exp_cnt > final_row_tracks) final_row_tracks = exp_cnt;
            }
        }
    }
    return TdGridExplicitLines{
        cols: if (final_col_tracks > 0) @intCast(final_col_tracks + 1) else 0,
        rows: if (final_row_tracks > 0) @intCast(final_row_tracks + 1) else 0,
    };
}

/// Counts total explicit tracks in a track list, expanding static `RepeatCount` entries.
pub fn td_countStaticTrackList(tracks: []const taffy.TrackSizingFunction): usize {
    let total: usize = 0;
    for (tf of tracks) {
        if (tf.kind == .RepeatCount) {
            const reps: usize = if (tf.repeat_count > 0) @as(usize, tf.repeat_count) else 1;
            const ulen: usize = if (tf.repeat_tracks.len > 0) tf.repeat_tracks.len else 1;
            total += reps * ulen;
        } else {
            total += 1;
        }
    }
    return total;
}

// ============================================================================
// Step 2: Leaf Intrinsic Measurement (Text / ListMarker / Replaced / Form)
// ============================================================================

/// Resolves an estimated available width for a child subtree from its style and parent's available width.
pub fn td_resolveSubtreeAvailWidth(style: *const taffy.Style, parent_avail_w: f32): f32 {
    if (w := style.size.width.resolve(parent_avail_w)) {
        if (std.math.isFinite(w) && w >= 0.0) {
            return w;
        }
    }
    if (std.math.isFinite(parent_avail_w)) {
        const pad_l = style.padding.left.resolveOrZero(parent_avail_w);
        const pad_r = style.padding.right.resolveOrZero(parent_avail_w);
        const bdr_l = style.border.left.resolveOrZero(parent_avail_w);
        const bdr_r = style.border.right.resolveOrZero(parent_avail_w);
        const mar_l = style.margin.left.resolveOrZero(parent_avail_w);
        const mar_r = style.margin.right.resolveOrZero(parent_avail_w);
        return @max(0.0, parent_avail_w - pad_l - pad_r - bdr_l - bdr_r - mar_l - mar_r);
    }
    return parent_avail_w;
}

/// Resolves a definite available content height for a child subtree from its style and parent's
/// definite available height (returns `null` when height is `auto` or percentage against an indefinite parent).
pub fn td_resolveSubtreeAvailHeight(
    style: *const taffy.Style,
    parent_avail_w: f32,
    parent_avail_h: f32?,
): f32? {
    if (h := style.size.height.resolve(parent_avail_h)) {
        if (std.math.isFinite(h) && h >= 0.0) {
            if (style.box_sizing == .BorderBox) {
                const pad_t = style.padding.top.resolveOrZero(parent_avail_w);
                const pad_b = style.padding.bottom.resolveOrZero(parent_avail_w);
                const bdr_t = style.border.top.resolveOrZero(parent_avail_w);
                const bdr_b = style.border.bottom.resolveOrZero(parent_avail_w);
                const inner = h - pad_t - pad_b - bdr_t - bdr_b;
                return if (inner > 0.0) inner else 0.0;
            }
            return h;
        }
    } else if ((style.position == .Absolute || style.position == .Fixed)
        && !style.inset.top.isAuto() && !style.inset.bottom.isAuto())
    {
        if (ph := parent_avail_h) {
            if (std.math.isFinite(ph) && ph >= 0.0) {
                const top_px = style.inset.top.resolveOrZero(ph);
                const bot_px = style.inset.bottom.resolveOrZero(ph);
                const mar_t = style.margin.top.resolveOrZero(parent_avail_w);
                const mar_b = style.margin.bottom.resolveOrZero(parent_avail_w);
                const pad_t = style.padding.top.resolveOrZero(parent_avail_w);
                const pad_b = style.padding.bottom.resolveOrZero(parent_avail_w);
                const bdr_t = style.border.top.resolveOrZero(parent_avail_w);
                const bdr_b = style.border.bottom.resolveOrZero(parent_avail_w);
                const inner = ph - top_px - bot_px - mar_t - mar_b - pad_t - pad_b - bdr_t - bdr_b;
                return if (inner > 0.0) inner else 0.0;
            }
        }
    }
    return null;
}

struct SubgridSpanResult {
    start_0: u32 = 0,
    span: u32 = 1,
    is_definite_start: bool = false,
}

/// Resolves a named grid line `(name, nth)` against `named_lines` and `explicit_lines` (1-based `1..=explicit_lines`).
/// Returns a 1-based line number (which may be `> explicit_lines` or `< 1` if implicit).
fn td_resolveNamedLine1Based(
    name: []const u8,
    nth: i16,
    explicit_lines: i32,
    named_lines: []const taffy.NamedGridLine,
): i32 {
    let matches: [64]i32 = [0; 64];
    let m_len: usize = 0;
    for (nl of named_lines) {
        if (std.mem.eql(u8, nl.name, name)) {
            const ln: i32 = @as(i32, nl.line);
            let dup = false;
            let k: usize = 0;
            while (k < m_len) : (k += 1) {
                if (matches[k] == ln) {
                    dup = true;
                    break;
                }
            }
            if (!dup && m_len < 64) {
                matches[m_len] = ln;
                m_len += 1;
            }
        }
    }
    // Insertion sort matches ascending.
    let si: usize = 1;
    while (si < m_len) : (si += 1) {
        const key = matches[si];
        let sj = si;
        while (sj > 0 && matches[sj - 1] > key) : (sj -= 1) {
            matches[sj] = matches[sj - 1];
        }
        matches[sj] = key;
    }

    const eff_nth: i32 = if (nth == 0) 1 else @as(i32, nth);
    if (eff_nth > 0) {
        const idx: usize = @intCast(eff_nth - 1);
        if (idx < m_len) {
            return matches[idx];
        }
        const extra: i32 = eff_nth - @as(i32, @intCast(m_len));
        return explicit_lines + extra;
    } else {
        const from_end: usize = @intCast(-eff_nth);
        if (from_end <= m_len) {
            return matches[m_len - from_end];
        }
        const extra: i32 = @as(i32, @intCast(from_end - m_len));
        return 1 - extra;
    }
}

/// Searches for the `count`-th named line matching `name` strictly after (or before) `anchor_1based`.
/// Delegates directly to `cap:taffy`'s `resolveSubgridNamedSpan1Based` (100% identical behavior).
fn td_resolveNamedSpanTarget1Based(
    name: []const u8,
    count: i16,
    anchor_1based: i32,
    forward: bool,
    explicit_lines: i32,
    named_lines: []const taffy.NamedGridLine,
): i32 {
    return taffy.resolveSubgridNamedSpan1Based(name, count, anchor_1based, forward, explicit_lines, named_lines, [], false);
}

/// CSS Grid §9.2 / §8.3: When a positive named-line placement requests the N-th occurrence
/// beyond the number of explicit occurrences `m_len`, every implicit line past the explicit
/// grid is treated as carrying that line name: `exp_lines + (N - m_len)`.
pub fn td_resolveOverflowNamedPlacement(
    p: *taffy.GridPlacement,
    exp_lines: i32,
    named_lines: []const taffy.NamedGridLine,
) {
    if (exp_lines < 1) return;
    if (p.kind != .NamedLine || p.value < 0) return;
    let matches: [64]i32 = [0; 64];
    let m_len: usize = 0;
    for (nl of named_lines) {
        if (std.mem.eql(u8, nl.name, p.name)) {
            const ln: i32 = @as(i32, nl.line);
            let dup = false;
            let k: usize = 0;
            while (k < m_len) : (k += 1) {
                if (matches[k] == ln) {
                    dup = true;
                    break;
                }
            }
            if (!dup && m_len < 64) {
                matches[m_len] = ln;
                m_len += 1;
            }
        }
    }
    const eff_nth: i32 = if (p.value == 0) 1 else @as(i32, p.value);
    if (eff_nth > @as(i32, @intCast(m_len))) {
        const target: i32 = exp_lines + (eff_nth - @as(i32, @intCast(m_len)));
        p.* = taffy.GridPlacement.line(@intCast(target));
    }
}

/// CSS Grid §9.2 / §8.3: When a `span N <name>` end placement starting from a definite
/// positive line runs past all explicit occurrences of `<name>` strictly after `start_p`,
/// resolve it into implicit lines past the explicit grid.
pub fn td_resolveOverflowNamedSpan(
    start_p: taffy.GridPlacement,
    end_p: *taffy.GridPlacement,
    exp_lines: i32,
    named_lines: []const taffy.NamedGridLine,
) {
    if (exp_lines < 1) return;
    if (start_p.kind != .Line || start_p.value <= 0) return;
    if (end_p.kind != .NamedSpan) return;
    const s_ln: i32 = @as(i32, start_p.value);
    let matches: [64]i32 = [0; 64];
    let m_len: usize = 0;
    for (nl of named_lines) {
        if (std.mem.eql(u8, nl.name, end_p.name)) {
            const ln: i32 = @as(i32, nl.line);
            if (ln <= s_ln) continue;
            let dup = false;
            let k: usize = 0;
            while (k < m_len) : (k += 1) {
                if (matches[k] == ln) {
                    dup = true;
                    break;
                }
            }
            if (!dup && m_len < 64) {
                matches[m_len] = ln;
                m_len += 1;
            }
        }
    }
    const target_cnt: i32 = if (end_p.value <= 0) 1 else @as(i32, end_p.value);
    if (target_cnt > @as(i32, @intCast(m_len))) {
        const extra: i32 = target_cnt - @as(i32, @intCast(m_len));
        const target: i32 = if (s_ln >= exp_lines) (s_ln + extra) else (exp_lines + extra);
        end_p.* = taffy.GridPlacement.line(@intCast(target));
    }
}

fn td_resolveLinePlacement1Based(
    p: taffy.GridPlacement,
    explicit_lines: i32,
    named_lines: []const taffy.NamedGridLine,
): i32? {
    if (p.kind == .Line) {
        const v: i32 = @as(i32, p.value);
        if (v > 0) return v;
        if (v < 0) return explicit_lines + 1 + v;
        return null;
    }
    if (p.kind == .NamedLine) {
        return td_resolveNamedLine1Based(p.name, p.value, explicit_lines, named_lines);
    }
    return null;
}

/// Resolves a subgrid's track placement `[start_0, span)` inside its parent grid.
pub fn td_resolveSubgridSpanInParent(
    start_p: taffy.GridPlacement,
    end_p: taffy.GridPlacement,
    parent_explicit_tracks: u32,
    parent_named_lines: []const taffy.NamedGridLine,
): SubgridSpanResult {
    const exp_tracks: i32 = if (parent_explicit_tracks > 0) @intCast(parent_explicit_tracks) else 1;
    const exp_lines: i32 = exp_tracks + 1;
    const s_line_opt = td_resolveLinePlacement1Based(start_p, exp_lines, parent_named_lines);
    const e_line_opt = td_resolveLinePlacement1Based(end_p, exp_lines, parent_named_lines);

    if (s_ln := s_line_opt) {
        if (e_ln := e_line_opt) {
            let a = s_ln;
            let b = e_ln;
            if (a > b) {
                const tmp = a;
                a = b;
                b = tmp;
            }
            const start_0: u32 = if (a >= 1) @intCast(a - 1) else 0;
            const span: u32 = if (b > a) @intCast(b - a) else 1;
            return SubgridSpanResult{ start_0: start_0, span: span, is_definite_start: true };
        }
        if (end_p.kind == .Span) {
            const sp: u32 = if (end_p.value > 0) @intCast(end_p.value) else 1;
            const start_0: u32 = if (s_ln >= 1) @intCast(s_ln - 1) else 0;
            return SubgridSpanResult{ start_0: start_0, span: sp, is_definite_start: true };
        }
        if (end_p.kind == .NamedSpan) {
            const e_ln = td_resolveNamedSpanTarget1Based(end_p.name, end_p.value, s_ln, true, exp_lines, parent_named_lines);
            const start_0: u32 = if (s_ln >= 1) @intCast(s_ln - 1) else 0;
            const span: u32 = if (e_ln > s_ln) @intCast(e_ln - s_ln) else 1;
            return SubgridSpanResult{ start_0: start_0, span: span, is_definite_start: true };
        }
        const start_0: u32 = if (s_ln >= 1) @intCast(s_ln - 1) else 0;
        return SubgridSpanResult{ start_0: start_0, span: 1, is_definite_start: true };
    }

    if (e_ln := e_line_opt) {
        if (start_p.kind == .Span) {
            const sp: i32 = if (start_p.value > 0) @as(i32, start_p.value) else 1;
            const a = e_ln - sp;
            const start_0: u32 = if (a >= 1) @intCast(a - 1) else 0;
            return SubgridSpanResult{ start_0: start_0, span: @intCast(sp), is_definite_start: true };
        }
        if (start_p.kind == .NamedSpan) {
            const s_ln = td_resolveNamedSpanTarget1Based(start_p.name, start_p.value, e_ln, false, exp_lines, parent_named_lines);
            const start_0: u32 = if (s_ln >= 1) @intCast(s_ln - 1) else 0;
            const span: u32 = if (e_ln > s_ln) @intCast(e_ln - s_ln) else 1;
            return SubgridSpanResult{ start_0: start_0, span: span, is_definite_start: true };
        }
        const a = e_ln - 1;
        const start_0: u32 = if (a >= 1) @intCast(a - 1) else 0;
        return SubgridSpanResult{ start_0: start_0, span: 1, is_definite_start: true };
    }

    // Indefinite start: check span on either side.
    if (start_p.kind == .Span || start_p.kind == .NamedSpan) {
        const sp: u32 = if (start_p.value > 0) @intCast(start_p.value) else 1;
        return SubgridSpanResult{ start_0: 0, span: sp, is_definite_start: false };
    }
    if (end_p.kind == .Span || end_p.kind == .NamedSpan) {
        const sp: u32 = if (end_p.value > 0) @intCast(end_p.value) else 1;
        return SubgridSpanResult{ start_0: 0, span: sp, is_definite_start: false };
    }
    return SubgridSpanResult{ start_0: 0, span: 1, is_definite_start: false };
}

fn td_expandedTrackCount(
    tracks: []const taffy.TrackSizingFunction,
    inner_size: f32,
    gap_px: f32,
): usize {
    let total: usize = 0;
    let non_auto_sum: f32 = 0.0;
    let non_auto_cnt: usize = 0;
    let auto_idx_opt: usize? = null;
    let auto_cnt: usize = 0;

    let i: usize = 0;
    while (i < tracks.len) : (i += 1) {
        const tf = tracks[i];
        if (tf.kind == .RepeatAutoFill || tf.kind == .RepeatAutoFit) {
            auto_idx_opt = i;
            auto_cnt += 1;
        } else if (tf.kind == .RepeatCount) {
            const reps: usize = if (tf.repeat_count > 0) @as(usize, tf.repeat_count) else 1;
            const ulen: usize = if (tf.repeat_tracks.len > 0) tf.repeat_tracks.len else 1;
            non_auto_cnt += reps * ulen;
            if (tf.repeat_tracks.len > 0) {
                for (st of tf.repeat_tracks) {
                    if (sz := td_resolveDefiniteTrackSize(st, inner_size)) {
                        non_auto_sum += sz * @as(f32, @floatFromInt(reps));
                    }
                }
            } else if (sz := td_resolveDefiniteTrackSize(tf.inlineRepeatedTrack(), inner_size)) {
                non_auto_sum += sz * @as(f32, @floatFromInt(reps));
            }
        } else {
            non_auto_cnt += 1;
            if (sz := td_resolveDefiniteTrackSize(tf, inner_size)) {
                non_auto_sum += sz;
            }
        }
    }
    total = non_auto_cnt;
    if (auto_cnt == 1) {
        if (aidx := auto_idx_opt) {
            const rtf = tracks[aidx];
            const ulen: usize = if (rtf.repeat_tracks.len > 0) rtf.repeat_tracks.len else 1;
            let rep_sum: f32 = 0.0;
            if (rtf.repeat_tracks.len > 0) {
                for (st of rtf.repeat_tracks) {
                    if (sz := td_resolveDefiniteTrackSize(st, inner_size)) {
                        rep_sum += sz;
                    }
                }
            } else if (sz := td_resolveDefiniteTrackSize(rtf.inlineRepeatedTrack(), inner_size)) {
                rep_sum = sz;
            }
            let reps: usize = 1;
            const step = rep_sum + @as(f32, @floatFromInt(ulen)) * gap_px;
            if (step > 0.0001 && std.math.isFinite(inner_size)) {
                const first_cnt = non_auto_cnt + ulen;
                const first_gaps: usize = if (first_cnt > 0) first_cnt - 1 else 0;
                const first_used = non_auto_sum + rep_sum + @as(f32, @floatFromInt(first_gaps)) * gap_px;
                if (inner_size >= first_used) {
                    const extra_f = @floor((inner_size - first_used + 0.01) / step);
                    if (extra_f > 0.0) {
                        reps = 1 + @as(usize, @intFromFloat(extra_f));
                    }
                }
            }
            total += reps * ulen;
        }
    } else if (auto_cnt > 1) {
        total += auto_cnt;
    }
    return total;
}

/// Probes exact used column widths and row heights for every DOM-backed Grid container
/// by appending `position: absolute` zero-inset probe leaves locked to each explicit track.
pub fn td_probeAllGridTracks(
    ctx: *TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
)! {
    if (ctx.grid_tracks_out.len == 0) {
        return;
    }
    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;

    let bi: usize = 1;
    while (bi < ctx.box_tree.nodes.items.len) : (bi += 1) {
        const node = &ctx.box_tree.nodes.items[bi];
        if (node.is_anonymous || node.dom_node == NULL_NODE || !node.style.display.isGridContainer()) {
            continue;
        }
        const dom_idx: usize = @as(usize, node.dom_node);
        if (dom_idx >= ctx.grid_tracks_out.len) {
            continue;
        }
        const tid = ctx.box_to_taffy.items[bi];
        if (tid == NULL_TAFFY_NODE) {
            continue;
        }
        if (dom_idx >= layout_tree.dom_to_box.items.len) {
            continue;
        }
        const lbox_id = layout_tree.dom_to_box.items[dom_idx];
        if (lbox_id == NULL_BOX || @as(usize, lbox_id) >= layout_tree.boxes.items.len) {
            continue;
        }
        const lbox = &layout_tree.boxes.items[@as(usize, lbox_id)];
        const box_w = lbox.border_box.width;
        const box_h = lbox.border_box.height;

        const g_style = ctx.taffy_tree.style(tid) catch continue;
        const col_gap_px = g_style.gap.width.resolveOrZero(lbox.content_box.width);
        const row_gap_px = g_style.gap.height.resolveOrZero(lbox.content_box.height);
        const exp_cols = td_expandedTrackCount(g_style.grid_template_columns, lbox.content_box.width, col_gap_px);
        const exp_rows = td_expandedTrackCount(g_style.grid_template_rows, lbox.content_box.height, row_gap_px);
        const child_cnt = ctx.taffy_tree.childCount(tid);

        let col_n: usize = @min(exp_cols, 16);
        if (col_n == 0 && child_cnt > 0) {
            col_n = 1;
        }
        let row_n: usize = @min(exp_rows, 16);
        if (row_n == 0 && child_cnt > 0) {
            row_n = 1;
        }
        if (col_n == 0 && row_n == 0) {
            continue;
        }

        let col_probes: [16]taffy.NodeId = [@as(taffy.NodeId, NULL_TAFFY_NODE); 16];
        let row_probes: [16]taffy.NodeId = [@as(taffy.NodeId, NULL_TAFFY_NODE); 16];

        let ci: usize = 0;
        while (ci < col_n) : (ci += 1) {
            let p_style = taffy.Style{};
            p_style.position = .Absolute;
            p_style.inset.left = taffy.LengthPercentageAuto.length(0.0);
            p_style.inset.right = taffy.LengthPercentageAuto.length(0.0);
            p_style.inset.top = taffy.LengthPercentageAuto.length(0.0);
            p_style.inset.bottom = taffy.LengthPercentageAuto.length(0.0);
            const c_line: i16 = @intCast(ci + 1);
            p_style.grid_column.start = taffy.GridPlacement.line(c_line);
            p_style.grid_column.end = taffy.GridPlacement.line(c_line + 1);
            const ptid = ctx.taffy_tree.newLeaf(p_style)?;
            ctx.taffy_tree.addChild(tid, ptid)?;
            col_probes[ci] = ptid;
        }

        let ri: usize = 0;
        while (ri < row_n) : (ri += 1) {
            let p_style = taffy.Style{};
            p_style.position = .Absolute;
            p_style.inset.left = taffy.LengthPercentageAuto.length(0.0);
            p_style.inset.right = taffy.LengthPercentageAuto.length(0.0);
            p_style.inset.top = taffy.LengthPercentageAuto.length(0.0);
            p_style.inset.bottom = taffy.LengthPercentageAuto.length(0.0);
            const r_line: i16 = @intCast(ri + 1);
            p_style.grid_row.start = taffy.GridPlacement.line(r_line);
            p_style.grid_row.end = taffy.GridPlacement.line(r_line + 1);
            const ptid = ctx.taffy_tree.newLeaf(p_style)?;
            ctx.taffy_tree.addChild(tid, ptid)?;
            row_probes[ri] = ptid;
        }

        if (g_style.position == .Absolute || g_style.position == .Fixed) {
            let need_probe_size_override = false;
            let probe_g_style = g_style;
            if (probe_g_style.size.width.isAuto() && !probe_g_style.inset.left.isAuto() && !probe_g_style.inset.right.isAuto()) {
                probe_g_style.size.width = taffy.Dimension.length(if (probe_g_style.box_sizing == .BorderBox) box_w else lbox.content_box.width);
                need_probe_size_override = true;
            }
            if (probe_g_style.size.height.isAuto() && !probe_g_style.inset.top.isAuto() && !probe_g_style.inset.bottom.isAuto()) {
                probe_g_style.size.height = taffy.Dimension.length(if (probe_g_style.box_sizing == .BorderBox) box_h else lbox.content_box.height);
                need_probe_size_override = true;
            }
            if (need_probe_size_override) {
                td_setStylePreservingTracks(ctx, tid, probe_g_style)?;
            }
        }

        const probe_avail = TSize<TAvail>{
            width: TAvail.definite(box_w),
            height: TAvail.definite(box_h),
        };
        ctx.taffy_tree.computeLayout(tid, probe_avail)?;

        let used = MoliGridUsedTracks{};
        ci = 0;
        while (ci < col_n) : (ci += 1) {
            const play = ctx.taffy_tree.layout(col_probes[ci])?;
            used.cols[ci] = if (play.size.width > 0.0) play.size.width else 0.0;
        }
        used.col_count = @intCast(col_n);

        ri = 0;
        while (ri < row_n) : (ri += 1) {
            const play = ctx.taffy_tree.layout(row_probes[ri])?;
            used.rows[ri] = if (play.size.height > 0.0) play.size.height else 0.0;
        }
        used.row_count = @intCast(row_n);

        if (dom_idx < ctx.grid_placements.len && ctx.grid_placements[dom_idx].is_vertical_wm) {
            const tmp_cols = used.cols;
            const tmp_cc = used.col_count;
            used.cols = used.rows;
            used.col_count = used.row_count;
            used.rows = tmp_cols;
            used.row_count = tmp_cc;
        }
        const prev_gt = ctx.grid_tracks_out[dom_idx];
        used.has_before_pseudo_rect = prev_gt.has_before_pseudo_rect;
        used.before_pseudo_x = prev_gt.before_pseudo_x;
        used.before_pseudo_y = prev_gt.before_pseudo_y;
        used.before_pseudo_w = prev_gt.before_pseudo_w;
        used.before_pseudo_h = prev_gt.before_pseudo_h;
        used.has_list_marker_rect = prev_gt.has_list_marker_rect;
        used.list_marker_x = prev_gt.list_marker_x;
        used.list_marker_y = prev_gt.list_marker_y;
        used.list_marker_w = prev_gt.list_marker_w;
        used.list_marker_h = prev_gt.list_marker_h;
        used.list_marker_outside = prev_gt.list_marker_outside;
        used.list_marker_font_size = prev_gt.list_marker_font_size;
        ctx.grid_tracks_out[dom_idx] = used;
    }
}

// ============================================================================
// Step 5: Overflow & Scroll Metrics Refresh
// ============================================================================
