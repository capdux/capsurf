// Source: 1:1 port from _ref/moli/moli-layout/src/{table,table/block,table/collapsed_borders,table/columns}.rs | Synced: 2026-12-04
// Pure CP CSS 2.1 Table layout engine: slot placement matrix, fixed/auto column sizing,
// row height distribution with rowspan support, and CSS 2.1 §17.6.2.1 collapsed border resolution.

import * as stylo from "cap:css/stylo";
import { ManagedVec } from "cap:col";
import { LayoutRect, EdgeSizes } from "./layout_model.cp";

// ============================================================================
// Constants
// ============================================================================

/// CSS 2.1 §17.6.2.1 border origin precedence (higher value wins).
pub const BORDER_ORIGIN_TABLE: u8 = 0;
pub const BORDER_ORIGIN_COL_GROUP: u8 = 1;
pub const BORDER_ORIGIN_COL: u8 = 2;
pub const BORDER_ORIGIN_ROW_GROUP: u8 = 3;
pub const BORDER_ORIGIN_ROW: u8 = 4;
pub const BORDER_ORIGIN_CELL: u8 = 5;

const MAX_TABLE_SPAN: u32 = 1024;
const DEFAULT_BORDER_COLOR: stylo.RgbaColor = stylo.RgbaColor{ r: 0, g: 0, b: 0, a: 255 };

// ============================================================================
// Core Data Structures
// ============================================================================

/// Single border edge participating in CSS 2.1 §17.6.2.1 collapsed border resolution.
pub struct TableBorderEdge {
    width: f32 = 0.0,
    style: stylo.BorderStyleKind = .None,
    color: stylo.RgbaColor = DEFAULT_BORDER_COLOR,
    origin_priority: u8 = 0,

    static fn none(): TableBorderEdge {
        return TableBorderEdge{
            width: 0.0,
            style: .None,
            color: DEFAULT_BORDER_COLOR,
            origin_priority: 0,
        };
    }

    fn canPaint(): bool {
        if (!std.math.isFinite(_.width) || _.width <= 0.0) {
            return false;
        }
        return _.style != .None && _.style != .Hidden;
    }

    fn effectiveWidth(): f32 {
        if (!_.canPaint()) {
            return 0.0;
        }
        return _.width;
    }
}

/// Input specification for one table cell participating in table layout.
pub struct TableCellSpec {
    box_id: u32,
    dom_node: u32,
    row: u32,
    col: u32,
    colspan: u32 = 1,
    rowspan: u32 = 1,
    min_width: f32 = 0.0,
    max_width: f32 = 0.0,
    preferred_width: f32? = null,
    preferred_height: f32? = null,
    min_height: f32 = 0.0,
    border_top: TableBorderEdge = TableBorderEdge{},
    border_right: TableBorderEdge = TableBorderEdge{},
    border_bottom: TableBorderEdge = TableBorderEdge{},
    border_left: TableBorderEdge = TableBorderEdge{},
}

/// Resolved layout geometry and final border edges for one table cell.
pub struct TableCellLayout {
    box_id: u32,
    dom_node: u32,
    row: u32,
    col: u32,
    colspan: u32,
    rowspan: u32,
    rect: LayoutRect,
    resolved_top: TableBorderEdge,
    resolved_right: TableBorderEdge,
    resolved_bottom: TableBorderEdge,
    resolved_left: TableBorderEdge,
}

/// Configuration for a single table layout pass.
pub struct TableLayoutConfig {
    available_width: f32 = 800.0,
    explicit_width: f32? = null,
    fixed_layout: bool = false,
    border_collapse: bool = false,
    border_spacing_x: f32 = 2.0,
    border_spacing_y: f32 = 2.0,
    caption_top_height: f32 = 0.0,
    caption_bottom_height: f32 = 0.0,
}

/// Pass-owned output of `computeTableLayout`.
pub struct TableLayoutResult {
    allocator: std.mem.Allocator,
    col_widths: ManagedVec<f32>,
    row_heights: ManagedVec<f32>,
    cells: ManagedVec<TableCellLayout>,
    table_width: f32 = 0.0,
    table_height: f32 = 0.0,
    num_rows: u32 = 0,
    num_cols: u32 = 0,

    fn deinit(*_) {
        _.col_widths.deinit();
        _.row_heights.deinit();
        _.cells.deinit();
    }
}

/// Internal placed cell record after resolving colspan/rowspan slot collisions.
struct PlacedCell {
    spec_index: usize,
    row: u32,
    col: u32,
    colspan: u32,
    rowspan: u32,
}

/// Internal collapsed border grid slot.
struct BorderGridSlot {
    occupied: bool = false,
    edge: TableBorderEdge = TableBorderEdge{},
}

// ============================================================================
// CSS 2.1 §17.6.2.1 Collapsed Border Conflict Resolution
// ============================================================================

/// Returns style precedence per CSS 2.1 §17.6.2.1:
/// `double > solid > dashed > dotted > ridge > outset > groove > inset > none`.
fn tblBorderStylePriority(style: stylo.BorderStyleKind): u8 {
    switch (style) {
        .None => return 0,
        .Dotted => return 4,
        .Dashed => return 5,
        .Solid => return 6,
        .Double => return 7,
        .Hidden => return 8,
    }
}

/// Resolves a conflict between two adjacent/overlapping border edges according to
/// CSS 2.1 §17.6.2.1:
/// 1. `hidden` suppresses all borders and wins unconditionally;
/// 2. `none` has the lowest priority;
/// 3. Wider border wins;
/// 4. Style precedence: `double > solid > dashed > dotted > ridge > outset > groove > inset`;
/// 5. Origin precedence: `cell > row > row-group > column > column-group > table` (`origin_priority`);
/// 6. Tie-breaker: first edge (`a`) wins.
pub fn resolveCollapsedBorderConflict(a: TableBorderEdge, b: TableBorderEdge): TableBorderEdge {
    // Rule 1: `hidden` suppresses any conflicting border.
    if (a.style == .Hidden) {
        return a;
    }
    if (b.style == .Hidden) {
        return b;
    }

    // Rule 2: `none` is the weakest border style.
    if (a.style == .None && b.style == .None) {
        return a;
    }
    if (a.style == .None) {
        return b;
    }
    if (b.style == .None) {
        return a;
    }

    // Rule 3: Wider border wins.
    const a_w = tblSanitizeNonNegative(a.width);
    const b_w = tblSanitizeNonNegative(b.width);
    if (a_w > b_w) {
        return a;
    }
    if (b_w > a_w) {
        return b;
    }

    // Rule 4: Style priority.
    const a_sp = tblBorderStylePriority(a.style);
    const b_sp = tblBorderStylePriority(b.style);
    if (a_sp > b_sp) {
        return a;
    }
    if (b_sp > a_sp) {
        return b;
    }

    // Rule 5: Origin priority (`cell > row > row-group > column > column-group > table`).
    if (a.origin_priority > b.origin_priority) {
        return a;
    }
    if (b.origin_priority > a.origin_priority) {
        return b;
    }

    // Rule 6: Equal precedence retains first edge.
    return a;
}

// ============================================================================
// Numeric & Geometry Helpers
// ============================================================================

fn tblSanitizeNonNegative(val: f32): f32 {
    if (!std.math.isFinite(val) || val < 0.0) {
        return 0.0;
    }
    return val;
}

fn tblClampSpan(span: u32): u32 {
    if (span == 0) {
        return 1;
    }
    if (span > MAX_TABLE_SPAN) {
        return MAX_TABLE_SPAN;
    }
    return span;
}

fn tblMaxF32(a: f32, b: f32): f32 {
    return if (a > b) a else b;
}

fn tblMinF32(a: f32, b: f32): f32 {
    return if (a < b) a else b;
}

fn tblSlotOverlaps(placed: []const PlacedCell, r: u32, c: u32, rspan: u32, cspan: u32): bool {
    const r_end = r + rspan;
    const c_end = c + cspan;
    let i: usize = 0;
    while (i < placed.len) : (i += 1) {
        const p = placed[i];
        const pr_end = p.row + p.rowspan;
        const pc_end = p.col + p.colspan;
        if (r < pr_end && r_end > p.row && c < pc_end && c_end > p.col) {
            return true;
        }
    }
    return false;
}

fn tblMergeBorderSlot(slot: *BorderGridSlot, incoming: TableBorderEdge) {
    if (!slot.occupied) {
        slot.occupied = true;
        slot.edge = incoming;
    } else {
        slot.edge = resolveCollapsedBorderConflict(slot.edge, incoming);
    }
}

fn tblCellIntrinsicMinWidth(spec: TableCellSpec): f32 {
    return tblSanitizeNonNegative(spec.min_width);
}

fn tblCellIntrinsicMaxWidth(spec: TableCellSpec): f32 {
    let w = tblMaxF32(tblSanitizeNonNegative(spec.min_width), tblSanitizeNonNegative(spec.max_width));
    if (pw := spec.preferred_width) {
        w = tblMaxF32(w, tblSanitizeNonNegative(pw));
    }
    return w;
}

fn tblCellRequiredHeight(spec: TableCellSpec): f32 {
    let h = tblSanitizeNonNegative(spec.min_height);
    if (ph := spec.preferred_height) {
        h = tblMaxF32(h, tblSanitizeNonNegative(ph));
    }
    return h;
}

// ============================================================================
// Column Width Distribution (Fixed & Auto)
// ============================================================================

fn tblComputeFixedColumnWidths(
    allocator: std.mem.Allocator,
    cells_in: []const TableCellSpec,
    placed: []const PlacedCell,
    num_cols: u32,
    spacing_x: f32,
    target_content_w: f32,
    out_widths: []f32,
)! {
    const ncol: usize = @as(usize, num_cols);
    let col_is_fixed_vec = ManagedVec<bool>.init(allocator);
    col_is_fixed_vec.reserve(ncol)?;
    let init_i: usize = 0;
    while (init_i < ncol) : (init_i += 1) {
        col_is_fixed_vec.appendAssumeCapacity(false);
        out_widths[init_i] = 0.0;
    }
    let col_is_fixed = col_is_fixed_vec.asMutSlice();

    let i: usize = 0;

    // CSS 2.1 §17.5.2.1: Fixed table layout inspects the first row's explicit widths.
    let ci: usize = 0;
    while (ci < placed.len) : (ci += 1) {
        const pc = placed[ci];
        if (pc.row != 0) {
            continue;
        }
        const spec = cells_in[pc.spec_index];
        if (pw := spec.preferred_width) {
            const clean_pw = tblSanitizeNonNegative(pw);
            const cspan_f: f32 = @as(f32, @floatFromInt(pc.colspan));
            const inner_sp = spacing_x * @as(f32, @floatFromInt(pc.colspan - 1));
            const usable = tblMaxF32(0.0, clean_pw - inner_sp);
            const per_col = usable / cspan_f;
            let k: u32 = 0;
            while (k < pc.colspan) : (k += 1) {
                const col_idx: usize = @as(usize, pc.col + k);
                if (col_idx < ncol) {
                    col_is_fixed[col_idx] = true;
                    out_widths[col_idx] = tblMaxF32(out_widths[col_idx], per_col);
                }
            }
        }
    }

    let fixed_sum: f32 = 0.0;
    let auto_count: u32 = 0;
    i = 0;
    while (i < ncol) : (i += 1) {
        if (col_is_fixed[i]) {
            fixed_sum += out_widths[i];
        } else {
            auto_count += 1;
        }
    }

    if (auto_count > 0) {
        const remaining = tblMaxF32(0.0, target_content_w - fixed_sum);
        const auto_share = remaining / @as(f32, @floatFromInt(auto_count));
        i = 0;
        while (i < ncol) : (i += 1) {
            if (!col_is_fixed[i]) {
                out_widths[i] = auto_share;
            }
        }
    } else if (target_content_w > fixed_sum) {
        if (fixed_sum > 0.0) {
            const scale = target_content_w / fixed_sum;
            i = 0;
            while (i < ncol) : (i += 1) {
                out_widths[i] *= scale;
            }
        } else {
            const share = target_content_w / @as(f32, @floatFromInt(num_cols));
            i = 0;
            while (i < ncol) : (i += 1) {
                out_widths[i] = share;
            }
        }
    }
}

fn tblComputeAutoColumnWidths(
    allocator: std.mem.Allocator,
    cells_in: []const TableCellSpec,
    placed: []const PlacedCell,
    num_cols: u32,
    spacing_x: f32,
    avail_content_w: f32,
    explicit_content_w: f32?,
    out_widths: []f32,
)! {
    const ncol: usize = @as(usize, num_cols);
    let col_min_vec = ManagedVec<f32>.init(allocator);
    let col_max_vec = ManagedVec<f32>.init(allocator);
    col_min_vec.reserve(ncol)?;
    col_max_vec.reserve(ncol)?;
    let init_i: usize = 0;
    while (init_i < ncol) : (init_i += 1) {
        col_min_vec.appendAssumeCapacity(0.0);
        col_max_vec.appendAssumeCapacity(0.0);
        out_widths[init_i] = 0.0;
    }
    let col_min = col_min_vec.asMutSlice();
    let col_max = col_max_vec.asMutSlice();

    let i: usize = 0;

    // Pass 1: Single-column cells (colspan == 1).
    let max_cspan: u32 = 1;
    let ci: usize = 0;
    while (ci < placed.len) : (ci += 1) {
        const pc = placed[ci];
        if (pc.colspan > max_cspan) {
            max_cspan = pc.colspan;
        }
        if (pc.colspan == 1) {
            const spec = cells_in[pc.spec_index];
            const col_idx: usize = @as(usize, pc.col);
            const c_min = tblCellIntrinsicMinWidth(spec);
            const c_max = tblCellIntrinsicMaxWidth(spec);
            if (col_idx < ncol) {
                col_min[col_idx] = tblMaxF32(col_min[col_idx], c_min);
                col_max[col_idx] = tblMaxF32(col_max[col_idx], c_max);
            }
        }
    }

    // Pass 2: Spanning cells (colspan > 1) processed in ascending span order.
    let span_len: u32 = 2;
    while (span_len <= max_cspan) : (span_len += 1) {
        ci = 0;
        while (ci < placed.len) : (ci += 1) {
            const pc = placed[ci];
            if (pc.colspan != span_len) {
                continue;
            }
            const spec = cells_in[pc.spec_index];
            const inner_sp = spacing_x * @as(f32, @floatFromInt(pc.colspan - 1));
            const eff_min = tblMaxF32(0.0, tblCellIntrinsicMinWidth(spec) - inner_sp);
            const eff_max = tblMaxF32(eff_min, tblCellIntrinsicMaxWidth(spec) - inner_sp);

            let sum_min: f32 = 0.0;
            let sum_max: f32 = 0.0;
            let k: u32 = 0;
            while (k < pc.colspan) : (k += 1) {
                const idx: usize = @as(usize, pc.col + k);
                if (idx < ncol) {
                    sum_min += col_min[idx];
                    sum_max += col_max[idx];
                }
            }

            if (eff_min > sum_min) {
                const extra_min = eff_min - sum_min;
                const cspan_f: f32 = @as(f32, @floatFromInt(pc.colspan));
                k = 0;
                while (k < pc.colspan) : (k += 1) {
                    const idx: usize = @as(usize, pc.col + k);
                    if (idx < ncol) {
                        if (sum_min > 0.0) {
                            col_min[idx] += extra_min * (col_min[idx] / sum_min);
                        } else if (sum_max > 0.0) {
                            col_min[idx] += extra_min * (col_max[idx] / sum_max);
                        } else {
                            col_min[idx] += extra_min / cspan_f;
                        }
                    }
                }
            }

            if (eff_max > sum_max) {
                const extra_max = eff_max - sum_max;
                const cspan_f: f32 = @as(f32, @floatFromInt(pc.colspan));
                k = 0;
                while (k < pc.colspan) : (k += 1) {
                    const idx: usize = @as(usize, pc.col + k);
                    if (idx < ncol) {
                        if (sum_max > 0.0) {
                            col_max[idx] += extra_max * (col_max[idx] / sum_max);
                        } else {
                            col_max[idx] += extra_max / cspan_f;
                        }
                    }
                }
            }

            k = 0;
            while (k < pc.colspan) : (k += 1) {
                const idx: usize = @as(usize, pc.col + k);
                if (idx < ncol && col_max[idx] < col_min[idx]) {
                    col_max[idx] = col_min[idx];
                }
            }
        }
    }

    // Pass 3: Resolve target content width and interpolate / expand column widths.
    let total_min: f32 = 0.0;
    let total_max: f32 = 0.0;
    i = 0;
    while (i < ncol) : (i += 1) {
        if (col_max[i] < col_min[i]) {
            col_max[i] = col_min[i];
        }
        total_min += col_min[i];
        total_max += col_max[i];
    }

    let used_w: f32 = 0.0;
    if (ecw := explicit_content_w) {
        used_w = tblMaxF32(total_min, ecw);
    } else {
        used_w = tblMaxF32(total_min, tblMinF32(total_max, avail_content_w));
    }

    if (used_w <= total_min) {
        i = 0;
        while (i < ncol) : (i += 1) {
            out_widths[i] = col_min[i];
        }
    } else if (used_w <= total_max && total_max > total_min) {
        const ratio = (used_w - total_min) / (total_max - total_min);
        i = 0;
        while (i < ncol) : (i += 1) {
            out_widths[i] = col_min[i] + (col_max[i] - col_min[i]) * ratio;
        }
    } else {
        // Expand proportionally beyond total_max (e.g. explicit_width > total_max).
        const extra = used_w - total_max;
        if (total_max > 0.0) {
            i = 0;
            while (i < ncol) : (i += 1) {
                out_widths[i] = col_max[i] + extra * (col_max[i] / total_max);
            }
        } else {
            const share = used_w / @as(f32, @floatFromInt(num_cols));
            i = 0;
            while (i < ncol) : (i += 1) {
                out_widths[i] = share;
            }
        }
    }
}

// ============================================================================
// Row Height Distribution
// ============================================================================

fn tblComputeRowHeights(
    cells_in: []const TableCellSpec,
    placed: []const PlacedCell,
    num_rows: u32,
    spacing_y: f32,
    out_heights: []f32,
) {
    const nrow: usize = @as(usize, num_rows);
    let r: usize = 0;
    while (r < nrow) : (r += 1) {
        out_heights[r] = 0.0;
    }

    // Pass 1: Single-row cells (rowspan == 1).
    let max_rspan: u32 = 1;
    let ci: usize = 0;
    while (ci < placed.len) : (ci += 1) {
        const pc = placed[ci];
        if (pc.rowspan > max_rspan) {
            max_rspan = pc.rowspan;
        }
        if (pc.rowspan == 1) {
            const spec = cells_in[pc.spec_index];
            const row_idx: usize = @as(usize, pc.row);
            if (row_idx < nrow) {
                const req_h = tblCellRequiredHeight(spec);
                out_heights[row_idx] = tblMaxF32(out_heights[row_idx], req_h);
            }
        }
    }

    // Pass 2: Spanning cells (rowspan > 1), distributing excess height to the last spanned row.
    let span_len: u32 = 2;
    while (span_len <= max_rspan) : (span_len += 1) {
        ci = 0;
        while (ci < placed.len) : (ci += 1) {
            const pc = placed[ci];
            if (pc.rowspan != span_len) {
                continue;
            }
            const spec = cells_in[pc.spec_index];
            const req_h = tblCellRequiredHeight(spec);
            let span_h: f32 = spacing_y * @as(f32, @floatFromInt(pc.rowspan - 1));
            let k: u32 = 0;
            while (k < pc.rowspan) : (k += 1) {
                const row_idx: usize = @as(usize, pc.row + k);
                if (row_idx < nrow) {
                    span_h += out_heights[row_idx];
                }
            }
            if (req_h > span_h) {
                const last_row: usize = @as(usize, pc.row + pc.rowspan - 1);
                if (last_row < nrow) {
                    out_heights[last_row] += req_h - span_h;
                }
            }
        }
    }
}

// ============================================================================
// Main Entry Point: computeTableLayout
// ============================================================================

/// Computes CSS 2.1 table layout for `cells_in` under `cfg`:
/// 1. Resolves cell grid placement with automatic `colspan`/`rowspan` slot collision avoidance;
/// 2. Distributes column widths (`table-layout: fixed` vs `auto`);
/// 3. Distributes row heights (including `rowspan > 1` surplus to the final spanned row);
/// 4. Resolves CSS 2.1 §17.6.2.1 collapsed borders when `border_collapse == true`;
/// 5. Produces exact cell `LayoutRect`s incorporating captions, border spacing, or collapsed struts.
pub fn computeTableLayout(
    allocator: std.mem.Allocator,
    cells_in: []const TableCellSpec,
    cfg: TableLayoutConfig,
): TableLayoutResult! {
    let result = TableLayoutResult{
        allocator: allocator,
        col_widths: ManagedVec<f32>.init(allocator),
        row_heights: ManagedVec<f32>.init(allocator),
        cells: ManagedVec<TableCellLayout>.init(allocator),
        table_width: 0.0,
        table_height: 0.0,
        num_rows: 0,
        num_cols: 0,
    };

    const caption_top = tblSanitizeNonNegative(cfg.caption_top_height);
    const caption_bottom = tblSanitizeNonNegative(cfg.caption_bottom_height);

    // Fast path for empty tables.
    if (cells_in.len == 0) {
        if (ew := cfg.explicit_width) {
            result.table_width = tblSanitizeNonNegative(ew);
        }
        result.table_height = caption_top + caption_bottom;
        return result;
    }

    // ------------------------------------------------------------------------
    // Stage 1: Automatic slot occupancy matrix (colspan / rowspan avoidance)
    // ------------------------------------------------------------------------
    let placed = ManagedVec<PlacedCell>.init(allocator);
    placed.reserve(cells_in.len)?;

    let num_rows: u32 = 0;
    let num_cols: u32 = 0;

    let idx: usize = 0;
    while (idx < cells_in.len) : (idx += 1) {
        const spec = cells_in[idx];
        const rspan = tblClampSpan(spec.rowspan);
        const cspan = tblClampSpan(spec.colspan);
        const r = spec.row;
        let c = spec.col;
        while (tblSlotOverlaps(placed.items, r, c, rspan, cspan)) {
            c += 1;
        }
        placed.appendAssumeCapacity(PlacedCell{
            spec_index: idx,
            row: r,
            col: c,
            colspan: cspan,
            rowspan: rspan,
        });
        if (r + rspan > num_rows) {
            num_rows = r + rspan;
        }
        if (c + cspan > num_cols) {
            num_cols = c + cspan;
        }
    }

    result.num_rows = num_rows;
    result.num_cols = num_cols;

    const nrow: usize = @as(usize, num_rows);
    const ncol: usize = @as(usize, num_cols);

    result.col_widths.reserve(ncol)?;
    let cw_init: usize = 0;
    while (cw_init < ncol) : (cw_init += 1) {
        result.col_widths.appendAssumeCapacity(0.0);
    }
    result.row_heights.reserve(nrow)?;
    let rh_init: usize = 0;
    while (rh_init < nrow) : (rh_init += 1) {
        result.row_heights.appendAssumeCapacity(0.0);
    }

    // ------------------------------------------------------------------------
    // Stage 2: Fixed vs Auto column width distribution
    // ------------------------------------------------------------------------
    const spacing_x: f32 = if (cfg.border_collapse) 0.0 else tblSanitizeNonNegative(cfg.border_spacing_x);
    const spacing_y: f32 = if (cfg.border_collapse) 0.0 else tblSanitizeNonNegative(cfg.border_spacing_y);
    const total_h_spacing = spacing_x * @as(f32, @floatFromInt(num_cols + 1));

    const avail_w = tblSanitizeNonNegative(cfg.available_width);
    const avail_content_w = tblMaxF32(0.0, avail_w - total_h_spacing);

    let explicit_content_w: f32? = null;
    if (ew := cfg.explicit_width) {
        explicit_content_w = tblMaxF32(0.0, tblSanitizeNonNegative(ew) - total_h_spacing);
    }

    if (cfg.fixed_layout) {
        let fixed_target = avail_content_w;
        if (ecw := explicit_content_w) {
            fixed_target = ecw;
        }
        tblComputeFixedColumnWidths(
            allocator,
            cells_in,
            placed.items,
            num_cols,
            spacing_x,
            fixed_target,
            result.col_widths.items,
        )?;
    } else {
        tblComputeAutoColumnWidths(
            allocator,
            cells_in,
            placed.items,
            num_cols,
            spacing_x,
            avail_content_w,
            explicit_content_w,
            result.col_widths.items,
        )?;
    }

    // ------------------------------------------------------------------------
    // Stage 3: Row height distribution (with rowspan support)
    // ------------------------------------------------------------------------
    tblComputeRowHeights(
        cells_in,
        placed.items,
        num_rows,
        spacing_y,
        result.row_heights.items,
    );

    // ------------------------------------------------------------------------
    // Stage 4: Collapsed border grid resolution (CSS 2.1 §17.6.2.1)
    // ------------------------------------------------------------------------
    let table_strut = EdgeSizes.zero();
    let h_edges_len: usize = 0;
    let v_edges_len: usize = 0;
    if (cfg.border_collapse) {
        h_edges_len = (nrow + 1) * ncol;
        v_edges_len = nrow * (ncol + 1);
    }

    let h_edges_vec = ManagedVec<BorderGridSlot>.init(allocator);
    let v_edges_vec = ManagedVec<BorderGridSlot>.init(allocator);
    if (h_edges_len > 0) {
        h_edges_vec.reserve(h_edges_len)?;
        let hi: usize = 0;
        while (hi < h_edges_len) : (hi += 1) {
            h_edges_vec.appendAssumeCapacity(BorderGridSlot{});
        }
    }
    if (v_edges_len > 0) {
        v_edges_vec.reserve(v_edges_len)?;
        let vi: usize = 0;
        while (vi < v_edges_len) : (vi += 1) {
            v_edges_vec.appendAssumeCapacity(BorderGridSlot{});
        }
    }
    let h_edges = h_edges_vec.asMutSlice();
    let v_edges = v_edges_vec.asMutSlice();

    if (cfg.border_collapse) {

        // Merge every cell's 4 edges into the shared horizontal/vertical border grid.
        let ci: usize = 0;
        while (ci < placed.items.len) : (ci += 1) {
            const pc = placed.items[ci];
            const spec = cells_in[pc.spec_index];
            const r_start: usize = @as(usize, pc.row);
            const r_end: usize = @as(usize, pc.row + pc.rowspan);
            const c_start: usize = @as(usize, pc.col);
            const c_end: usize = @as(usize, pc.col + pc.colspan);

            let c: usize = c_start;
            while (c < c_end) : (c += 1) {
                tblMergeBorderSlot(&h_edges[r_start * ncol + c], spec.border_top);
                tblMergeBorderSlot(&h_edges[r_end * ncol + c], spec.border_bottom);
            }
            let r: usize = r_start;
            while (r < r_end) : (r += 1) {
                tblMergeBorderSlot(&v_edges[r * (ncol + 1) + c_start], spec.border_left);
                tblMergeBorderSlot(&v_edges[r * (ncol + 1) + c_end], spec.border_right);
            }
        }

        // Compute outer collapsed table half-border struts (1:1 with moli `table_strut`).
        let c: usize = 0;
        while (c < ncol) : (c += 1) {
            const top_slot = h_edges[c];
            if (top_slot.occupied) {
                table_strut.top = tblMaxF32(table_strut.top, top_slot.edge.effectiveWidth() * 0.5);
            }
            const bot_slot = h_edges[nrow * ncol + c];
            if (bot_slot.occupied) {
                table_strut.bottom = tblMaxF32(table_strut.bottom, bot_slot.edge.effectiveWidth() * 0.5);
            }
        }
        let r: usize = 0;
        while (r < nrow) : (r += 1) {
            const left_slot = v_edges[r * (ncol + 1)];
            if (left_slot.occupied) {
                table_strut.left = tblMaxF32(table_strut.left, left_slot.edge.effectiveWidth() * 0.5);
            }
            const right_slot = v_edges[r * (ncol + 1) + ncol];
            if (right_slot.occupied) {
                table_strut.right = tblMaxF32(table_strut.right, right_slot.edge.effectiveWidth() * 0.5);
            }
        }
    }

    // ------------------------------------------------------------------------
    // Stage 5: Final cell geometry rectangles and overall table dimensions
    // ------------------------------------------------------------------------
    let col_x_vec = ManagedVec<f32>.init(allocator);
    col_x_vec.reserve(ncol)?;
    let row_y_vec = ManagedVec<f32>.init(allocator);
    row_y_vec.reserve(nrow)?;

    let x_cursor: f32 = if (cfg.border_collapse) table_strut.left else spacing_x;
    let c_idx: usize = 0;
    while (c_idx < ncol) : (c_idx += 1) {
        col_x_vec.appendAssumeCapacity(x_cursor);
        x_cursor += result.col_widths.items[c_idx] + spacing_x;
    }
    let col_x = col_x_vec.asSlice();
    let total_table_w = if (cfg.border_collapse) x_cursor + table_strut.right else x_cursor;
    if (ew := cfg.explicit_width) {
        const clean_ew = tblSanitizeNonNegative(ew);
        if (clean_ew > total_table_w) {
            total_table_w = clean_ew;
        }
    }
    result.table_width = total_table_w;

    let y_cursor: f32 = caption_top + (if (cfg.border_collapse) table_strut.top else spacing_y);
    let r_idx: usize = 0;
    while (r_idx < nrow) : (r_idx += 1) {
        row_y_vec.appendAssumeCapacity(y_cursor);
        y_cursor += result.row_heights.items[r_idx] + spacing_y;
    }
    let row_y = row_y_vec.asSlice();
    result.table_height = y_cursor + (if (cfg.border_collapse) table_strut.bottom else 0.0) + caption_bottom;

    result.cells.reserve(placed.items.len)?;

    let ci: usize = 0;
    while (ci < placed.items.len) : (ci += 1) {
        const pc = placed.items[ci];
        const spec = cells_in[pc.spec_index];
        const r_start: usize = @as(usize, pc.row);
        const r_end: usize = @as(usize, pc.row + pc.rowspan);
        const c_start: usize = @as(usize, pc.col);
        const c_end: usize = @as(usize, pc.col + pc.colspan);

        let cell_w: f32 = spacing_x * @as(f32, @floatFromInt(pc.colspan - 1));
        let c: usize = c_start;
        while (c < c_end) : (c += 1) {
            cell_w += result.col_widths.items[c];
        }

        let cell_h: f32 = spacing_y * @as(f32, @floatFromInt(pc.rowspan - 1));
        let r: usize = r_start;
        while (r < r_end) : (r += 1) {
            cell_h += result.row_heights.items[r];
        }

        let res_top = spec.border_top;
        let res_right = spec.border_right;
        let res_bottom = spec.border_bottom;
        let res_left = spec.border_left;

        if (cfg.border_collapse) {
            let has_top = false;
            let has_bottom = false;
            c = c_start;
            while (c < c_end) : (c += 1) {
                const ts = h_edges[r_start * ncol + c];
                if (ts.occupied) {
                    if (!has_top) {
                        res_top = ts.edge;
                        has_top = true;
                    } else {
                        res_top = resolveCollapsedBorderConflict(res_top, ts.edge);
                    }
                }
                const bs = h_edges[r_end * ncol + c];
                if (bs.occupied) {
                    if (!has_bottom) {
                        res_bottom = bs.edge;
                        has_bottom = true;
                    } else {
                        res_bottom = resolveCollapsedBorderConflict(res_bottom, bs.edge);
                    }
                }
            }

            let has_left = false;
            let has_right = false;
            r = r_start;
            while (r < r_end) : (r += 1) {
                const ls = v_edges[r * (ncol + 1) + c_start];
                if (ls.occupied) {
                    if (!has_left) {
                        res_left = ls.edge;
                        has_left = true;
                    } else {
                        res_left = resolveCollapsedBorderConflict(res_left, ls.edge);
                    }
                }
                const rs = v_edges[r * (ncol + 1) + c_end];
                if (rs.occupied) {
                    if (!has_right) {
                        res_right = rs.edge;
                        has_right = true;
                    } else {
                        res_right = resolveCollapsedBorderConflict(res_right, rs.edge);
                    }
                }
            }
        }

        result.cells.appendAssumeCapacity(TableCellLayout{
            box_id: spec.box_id,
            dom_node: spec.dom_node,
            row: pc.row,
            col: pc.col,
            colspan: pc.colspan,
            rowspan: pc.rowspan,
            rect: LayoutRect.new(col_x[c_start], row_y[r_start], cell_w, cell_h),
            resolved_top: res_top,
            resolved_right: res_right,
            resolved_bottom: res_bottom,
            resolved_left: res_left,
        });
    }

    return result;
}
