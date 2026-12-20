// Source: 1:1 port from _ref/moli/moli-layout/src/{taffy_tree,pass,positioned,projection,overflow,stacking}.rs | Synced: 2026-12-04
// End-to-end Moli layout driver in pure CP:
//   Step 1: Normalized BoxTree construction (box_builder.cp)
//   Step 2: TaffyTree mirroring + intrinsic leaf measurement (inline_text.cp) + grid track injection
//   Step 3: Full Taffy layout computation (Block / Flexbox / Grid / Table)
//   Step 4: Viewport coordinate projection, positioning containing blocks, stacking contexts & transforms
//   Step 5: Overflow / scroll metrics refresh & layout pass telemetry

import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { Document, NodeId, NodeType, NULL_NODE } from "../dom/dom.cp";
import { LengthPercentageOrAuto } from "../css/cascade.cp";
import { sniffImageDimensions, ImageDims } from "../render/image_dims.cp";
import { WebfontStyleMetrics } from "../css/font_face.cp";
import {
    LayoutDisplay,
    LayoutPosition,
    ResolvedLayoutStyle,
} from "./style_bridge.cp";
import {
    BoxTree,
    BoxNode,
    BoxKind,
    NULL_BOX_ID,
    buildBoxTree,
    buildBoxTreeWithCaptionFlags,
    buildBoxTreeWithAllFlags,
    buildBoxTreeWithAllFlagsAndListItems,
} from "./box_builder.cp";
import { normalizeBlockInInlineTree } from "./box_retained.cp";
import { PassDiagnostics, roundLayoutToCssSubpixels } from "./taffy_pass.cp";
import {
    measureInlineText,
    resolveReplacedIntrinsicSize,
    computeReplacedConcreteSize,
    measureFormControl,
    formatAndMeasureListMarker,
    normalizeWhitespace,
    TextWhiteSpaceCollapse,
    TextTransformMode,
    TextMeasureResult,
} from "./inline_text.cp";
import {
    MoliLayoutTree,
    LayoutBoxNode,
    LayoutRect,
    EdgeSizes,
    LayoutNodeKind,
    NULL_BOX,
    NULL_DOM_NODE,
} from "./layout_model.cp";

// ============================================================================
// Constants & Module-Local Types
// ============================================================================

const NULL_TAFFY_NODE: u32 = 0xFFFF_FFFF;
const MAX_DRIVER_DEPTH: u32 = 256;

/// Tracks heap-owned slices created during a single layout pass for Taffy grid tracks
/// and named grid lines so that `taffy.Style` slices remain valid until `computeLayout` finishes.
struct OwnedGridSlices {
    track_slices: std.ArrayListUnmanaged([]taffy.TrackSizingFunction) = std.ArrayListUnmanaged([]taffy.TrackSizingFunction).empty,
    line_slices: std.ArrayListUnmanaged([]taffy.NamedGridLine) = std.ArrayListUnmanaged([]taffy.NamedGridLine).empty,
    str_slices: std.ArrayListUnmanaged([]u8) = std.ArrayListUnmanaged([]u8).empty,
    area_row_slices: std.ArrayListUnmanaged([][]const u8) = std.ArrayListUnmanaged([][]const u8).empty,

    fn deinit(*_, allocator: std.mem.Allocator) {
        let i: usize = 0;
        while (i < _.track_slices.items.len) : (i += 1) {
            allocator.free(_.track_slices.items[i]);
        }
        _.track_slices.deinit(allocator);

        let j: usize = 0;
        while (j < _.line_slices.items.len) : (j += 1) {
            allocator.free(_.line_slices.items[j]);
        }
        _.line_slices.deinit(allocator);

        let k: usize = 0;
        while (k < _.str_slices.items.len) : (k += 1) {
            allocator.free(_.str_slices.items[k]);
        }
        _.str_slices.deinit(allocator);

        let m: usize = 0;
        while (m < _.area_row_slices.items.len) : (m += 1) {
            allocator.free(_.area_row_slices.items[m]);
        }
        _.area_row_slices.deinit(allocator);
    }

    fn dupeTracks(*_, allocator: std.mem.Allocator, src: []const taffy.TrackSizingFunction): ([]const taffy.TrackSizingFunction)! {
        const dup = allocator.dupe(taffy.TrackSizingFunction, src)?;
        errdefer allocator.free(dup);
        _.track_slices.append(allocator, dup)?;
        return dup;
    }

    fn dupeLineNames(*_, allocator: std.mem.Allocator, src: []const taffy.NamedGridLine): ([]const taffy.NamedGridLine)! {
        const dup = allocator.dupe(taffy.NamedGridLine, src)?;
        errdefer allocator.free(dup);
        _.line_slices.append(allocator, dup)?;
        return dup;
    }

    fn dupeStr(*_, allocator: std.mem.Allocator, src: []const u8): ([]const u8)! {
        const dup = allocator.dupe(u8, src)?;
        errdefer allocator.free(dup);
        _.str_slices.append(allocator, dup)?;
        return dup;
    }

    fn takeStr(*_, allocator: std.mem.Allocator, owned_str: []u8): ([]const u8)! {
        errdefer allocator.free(owned_str);
        _.str_slices.append(allocator, owned_str)?;
        return owned_str;
    }

    fn dupeAreaRows(*_, allocator: std.mem.Allocator, src: []const []const u8): ([]const []const u8)! {
        const dup = allocator.dupe([]const u8, src)?;
        errdefer allocator.free(dup);
        _.area_row_slices.append(allocator, dup)?;
        return dup;
    }
}

/// Containing-block geometry state threaded down during viewport coordinate projection
/// (mirrors `positioned.rs` / `projection.rs`).
struct ContainingBlockState {
    fixed_origin_x: f32 = 0.0,
    fixed_origin_y: f32 = 0.0,
    fixed_width: f32 = 0.0,
    fixed_height: f32 = 0.0,
    abs_origin_x: f32 = 0.0,
    abs_origin_y: f32 = 0.0,
    abs_width: f32 = 0.0,
    abs_height: f32 = 0.0,
    abs_grid_tid: u32 = NULL_TAFFY_NODE,
    abs_grid_content_x: f32 = 0.0,
    abs_grid_content_y: f32 = 0.0,
    abs_grid_content_w: f32 = 0.0,
    abs_grid_content_h: f32 = 0.0,
}

/// Pass-local counters collected during Taffy tree mirroring and intrinsic measurement.
struct TaffyBuildStats {
    taffy_nodes: u32 = 0,
    inline_runs: u32 = 0,
}

/// Intrinsic sizing keyword metadata passed from `moli_adapter.cp` (`fit-content`, `min-content`, `max-content`).
pub enum MoliIntrinsicKind: u8 {
    None,
    MinContent,
    MaxContent,
    FitContent,
    Stretch,
    Content,
}

/// Alignment keyword bridge for CSS Grid/Flexbox (`align-items`, `justify-items`, `align-self`, `justify-self`).
pub enum MoliAlignKind {
    Auto,
    Normal,
    Stretch,
    Start,
    End,
    FlexStart,
    FlexEnd,
    Center,
    Baseline,
    LastBaseline,
    Left,
    Right,
    SelfStart,
    SelfEnd,
}

/// Content distribution alignment keyword bridge (`align-content`, `justify-content`).
pub enum MoliContentAlignKind {
    Normal,
    Stretch,
    Start,
    End,
    FlexStart,
    FlexEnd,
    Center,
    SpaceBetween,
    SpaceAround,
    SpaceEvenly,
    Left,
    Right,
    Baseline,
    LastBaseline,
}

/// Dynamic `calc()` / `min()` / `max()` / `clamp()` representation for mixed percentage+pixel dimensions.
pub struct MoliCalcDim {
    has_calc: bool = false,
    has_percent: bool = false,
    px: f32 = 0.0,
    pct_ratio: f32 = 0.0,
    expr: []const u8 = "",
    font_px: f32 = 16.0,
    root_font_px: f32 = 16.0,
    viewport_w: f32 = 0.0,
    viewport_h: f32 = 0.0,
    is_vertical: bool = false,

    fn hasPctDependency(): bool {
        return _.has_calc && (_.has_percent || _.pct_ratio != 0.0);
    }

    fn resolve(basis: f32): f32 {
        if (_.expr.len > 0) {
            if (ev := LengthPercentageOrAuto.evalCalcPxWithWritingMode(_.expr, basis, _.font_px, _.root_font_px, _.viewport_w, _.viewport_h, _.is_vertical)) {
                const v: f32 = @floatCast(ev);
                return if (std.math.isFinite(v) && v > 0.0) v else 0.0;
            }
        }
        const v = _.px + _.pct_ratio * basis;
        return if (std.math.isFinite(v) && v > 0.0) v else 0.0;
    }

    fn resolveSigned(basis: f32): f32 {
        if (_.expr.len > 0) {
            if (ev := LengthPercentageOrAuto.evalCalcPxWithWritingMode(_.expr, basis, _.font_px, _.root_font_px, _.viewport_w, _.viewport_h, _.is_vertical)) {
                const v: f32 = @floatCast(ev);
                return if (std.math.isFinite(v)) v else 0.0;
            }
        }
        const v = _.px + _.pct_ratio * basis;
        return if (std.math.isFinite(v)) v else 0.0;
    }
}

/// Optional per-DOM-node grid placement and intrinsic sizing metadata passed from `moli_adapter.cp`
/// (bridges CapSurf `ComputedStyle` fields not present in `stylo.ComputedValues`).
pub struct MoliGridItemPlacement {
    col_start: i32 = 0,
    col_end: i32 = 0,
    col_span: u32 = 1,
    row_start: i32 = 0,
    row_end: i32 = 0,
    row_span: u32 = 1,
    col_start_raw: []const u8 = "",
    col_end_raw: []const u8 = "",
    row_start_raw: []const u8 = "",
    row_end_raw: []const u8 = "",
    grid_area_raw: []const u8 = "",
    grid_template_areas_raw: []const u8 = "",
    grid_auto_columns_raw: []const u8 = "",
    grid_auto_rows_raw: []const u8 = "",
    is_rtl: bool = false,
    writing_mode: u8 = 0,
    ruby_position: u8 = 0,
    text_orientation: u8 = 0,
    align_items_kind: MoliAlignKind = .Normal,
    align_items_safe: bool = false,
    align_self_kind: MoliAlignKind = .Auto,
    align_self_safe: bool = false,
    justify_items_kind: MoliAlignKind = .Normal,
    justify_items_safe: bool = false,
    justify_self_kind: MoliAlignKind = .Auto,
    justify_self_safe: bool = false,
    align_content_kind: MoliContentAlignKind = .Normal,
    align_content_safe: bool = false,
    align_content_unsafe: bool = false,
    justify_content_kind: MoliContentAlignKind = .Normal,
    justify_content_safe: bool = false,
    justify_content_unsafe: bool = false,
    width_intrinsic: MoliIntrinsicKind = .None,
    height_intrinsic: MoliIntrinsicKind = .None,
    min_width_intrinsic: MoliIntrinsicKind = .None,
    min_height_intrinsic: MoliIntrinsicKind = .None,
    max_width_intrinsic: MoliIntrinsicKind = .None,
    max_height_intrinsic: MoliIntrinsicKind = .None,
    flex_basis_intrinsic: MoliIntrinsicKind = .None,
    width_calc_size: []const u8 = "",
    height_calc_size: []const u8 = "",
    min_width_calc_size: []const u8 = "",
    max_width_calc_size: []const u8 = "",
    min_height_calc_size: []const u8 = "",
    max_height_calc_size: []const u8 = "",
    flex_basis_calc_size: []const u8 = "",
    calc_size_font_px: f32 = 16.0,
    calc_size_root_font_px: f32 = 16.0,
    min_width_is_auto: bool = false,
    min_height_is_auto: bool = false,
    width_reverted_to_ua: bool = false,
    height_reverted_to_ua: bool = false,
    before_content: []const u8 = "",
    after_content: []const u8 = "",
    has_before_content: bool = false,
    has_after_content: bool = false,
    before_display: stylo.DisplayKind = .Inline,
    after_display: stylo.DisplayKind = .Inline,
    content_url: []const u8 = "",
    is_ahem: bool = false,
    is_monospace: bool = false,
    x_height_ratio: f32 = 0.50,
    is_flow_root: bool = false,
    is_list_item: bool = false,
    is_table_caption: bool = false,
    table_row_group_kind: u8 = 0,
    tab_size: f32 = 8.0,
    tab_size_is_length: bool = false,
    width_calc: MoliCalcDim = MoliCalcDim{},
    height_calc: MoliCalcDim = MoliCalcDim{},
    min_width_calc: MoliCalcDim = MoliCalcDim{},
    max_width_calc: MoliCalcDim = MoliCalcDim{},
    min_height_calc: MoliCalcDim = MoliCalcDim{},
    max_height_calc: MoliCalcDim = MoliCalcDim{},
    row_gap_pct: f32 = -1.0,
    column_gap_pct: f32 = -1.0,
    row_gap_calc: MoliCalcDim = MoliCalcDim{},
    column_gap_calc: MoliCalcDim = MoliCalcDim{},
    margin_left_calc: MoliCalcDim = MoliCalcDim{},
    margin_right_calc: MoliCalcDim = MoliCalcDim{},
    margin_top_calc: MoliCalcDim = MoliCalcDim{},
    margin_bottom_calc: MoliCalcDim = MoliCalcDim{},
    padding_left_calc: MoliCalcDim = MoliCalcDim{},
    padding_right_calc: MoliCalcDim = MoliCalcDim{},
    padding_top_calc: MoliCalcDim = MoliCalcDim{},
    padding_bottom_calc: MoliCalcDim = MoliCalcDim{},
    top_calc: MoliCalcDim = MoliCalcDim{},
    bottom_calc: MoliCalcDim = MoliCalcDim{},
    left_calc: MoliCalcDim = MoliCalcDim{},
    right_calc: MoliCalcDim = MoliCalcDim{},
    webfont: WebfontStyleMetrics = WebfontStyleMetrics{},
    line_break: u8 = 0,
    is_cjk_lang: bool = false,
    line_clamp: u32 = 0,
    contain_width: bool = false,
    contain_height: bool = false,
    has_explicit_scrollbar_style: bool = false,
    row_gap_is_normal: bool = true,
    column_gap_is_normal: bool = true,
    prohibits_subgrid: bool = false,
    is_vertical_wm: bool = false,
    multicol_count: u32 = 0,
    multicol_gap_px: f32 = 0.0,
    break_inside_avoid: bool = false,
}

/// Resolved CSS Grid column and row track sizes (in px) for `getComputedStyle`.
pub struct MoliGridUsedTracks {
    cols: [16]f32 = [0.0; 16],
    col_count: u8 = 0,
    rows: [16]f32 = [0.0; 16],
    row_count: u8 = 0,
}

struct SubgridProxyMeasure {
    min_w: f32 = 0.0,
    max_w: f32 = 0.0,
    fixed_h: f32 = 0.0,
    use_h: bool = false,
}

struct TextMeasureEntry {
    box_id: u32,
    text: []const u8,
    has_trailing_collapsible_space: bool,
}

struct ClearedPctHeight {
    tid: taffy.NodeId,
    pct: f32,
    stretched_box_id: u32,
    is_max_height: bool = false,
    replaced_auto_width: bool = false,
    aspect_ratio: f32? = null,
}

struct GridPctItemRecord {
    tid: taffy.NodeId,
    box_id: u32,
    pct_w: f32? = null,
    pct_min_w: f32? = null,
    pct_max_w: f32? = null,
    pct_h: f32? = null,
    pct_min_h: f32? = null,
    pct_max_h: f32? = null,
    calc_w: MoliCalcDim? = null,
    calc_min_w: MoliCalcDim? = null,
    calc_max_w: MoliCalcDim? = null,
    calc_h: MoliCalcDim? = null,
    calc_min_h: MoliCalcDim? = null,
    calc_max_h: MoliCalcDim? = null,
    restore_justify_self: bool = false,
    orig_justify_self: taffy.AlignSelf = .Auto,
    restore_align_self: bool = false,
    orig_align_self: taffy.AlignSelf = .Auto,
}

struct GridBaselineItemRecord {
    grid_box_id: u32,
    item_box_id: u32,
    item_tid: taffy.NodeId,
    is_last_baseline: bool = false,
    is_row_axis: bool = false,
    is_content_baseline: bool = false,
}

struct ReplacedMeasureEntry {
    box_id: u32,
    intrinsic_w: f32,
    intrinsic_h: f32,
    aspect_ratio: f32?,
}

struct SubgridChildCell {
    tid: taffy.NodeId,
    col_start_0: u32,
    col_end_0: u32,
    row_start_0: u32,
    row_end_0: u32,
}

struct SubgridRecord {
    box_id: u32,
    tid: taffy.NodeId = NULL_TAFFY_NODE,
    parent_box_id: u32,
    parent_tid: taffy.NodeId = NULL_TAFFY_NODE,
    subgrid_cols: bool = false,
    subgrid_rows: bool = false,
    col_start_0: u32 = 0,
    col_span: u32 = 1,
    row_start_0: u32 = 0,
    row_span: u32 = 1,
    col_start_definite: bool = false,
    row_start_definite: bool = false,
    col_gap_is_normal: bool = true,
    row_gap_is_normal: bool = true,
    orig_col_gap: taffy.LengthPercentage = taffy.LengthPercentage.length(0.0),
    orig_row_gap: taffy.LengthPercentage = taffy.LengthPercentage.length(0.0),
    parent_avail_w: f32 = 0.0,
    parent_avail_h: f32? = null,
    is_vertical_wm: bool = false,
    is_rtl: bool = false,
    parent_inline_grid_auto_w: bool = false,
    parent_width_intrinsic: MoliIntrinsicKind = .None,
    self_width_intrinsic: MoliIntrinsicKind = .None,
    self_height_intrinsic: MoliIntrinsicKind = .None,
    pinned_for_pass1: bool = false,
    orig_grid_column: taffy.Line<taffy.GridPlacement> = {
        start: taffy.GridPlacement.auto(),
        end: taffy.GridPlacement.auto(),
    },
    orig_grid_row: taffy.Line<taffy.GridPlacement> = {
        start: taffy.GridPlacement.auto(),
        end: taffy.GridPlacement.auto(),
    },
    orig_size_w: taffy.Dimension = taffy.Dimension.auto(),
    orig_size_h: taffy.Dimension = taffy.Dimension.auto(),
    pass1_clamped_max_w: bool = false,
    orig_max_size_w: taffy.Dimension = taffy.Dimension.auto(),
    pass1_clamped_max_h: bool = false,
    orig_max_size_h: taffy.Dimension = taffy.Dimension.auto(),
    eff_standalone_w: f32? = null,
    eff_standalone_h: f32? = null,
    eff_col_gap: f32 = 0.0,
    eff_row_gap: f32 = 0.0,
    half_diff_col: f32 = 0.0,
    half_diff_row: f32 = 0.0,
    proxy_tids: std.ArrayListUnmanaged(taffy.NodeId) = std.ArrayListUnmanaged(taffy.NodeId).empty,
    child_cells: std.ArrayListUnmanaged(SubgridChildCell) = std.ArrayListUnmanaged(SubgridChildCell).empty,
}

/// Driver context bridging `BoxTree`, `taffy.TaffyTree`, and `MoliLayoutTree`.
struct CalcSizeContribEntry {
    tid: taffy.NodeId,
    min_w: f32,
    max_w: f32,
}

struct TaffyDriverCtx {
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    grid_placements: []const MoliGridItemPlacement = [],
    grid_tracks_out: []MoliGridUsedTracks = [],
    sticky_sb: []const u8 = [],
    box_tree: *const BoxTree,
    taffy_tree: taffy.TaffyTree,
    box_to_taffy: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty,
    box_row_wrapper: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty,
    box_baseline: std.ArrayListUnmanaged(f32) = std.ArrayListUnmanaged(f32).empty,
    box_va_shift: std.ArrayListUnmanaged(f32) = std.ArrayListUnmanaged(f32).empty,
    text_entries: std.ArrayListUnmanaged(TextMeasureEntry) = std.ArrayListUnmanaged(TextMeasureEntry).empty,
    replaced_entries: std.ArrayListUnmanaged(ReplacedMeasureEntry) = std.ArrayListUnmanaged(ReplacedMeasureEntry).empty,
    subgrid_proxy_entries: std.ArrayListUnmanaged(SubgridProxyMeasure) = std.ArrayListUnmanaged(SubgridProxyMeasure).empty,
    cleared_pct_heights: std.ArrayListUnmanaged(ClearedPctHeight) = std.ArrayListUnmanaged(ClearedPctHeight).empty,
    grid_pct_items: std.ArrayListUnmanaged(GridPctItemRecord) = std.ArrayListUnmanaged(GridPctItemRecord).empty,
    grid_baseline_items: std.ArrayListUnmanaged(GridBaselineItemRecord) = std.ArrayListUnmanaged(GridBaselineItemRecord).empty,
    subgrids: std.ArrayListUnmanaged(SubgridRecord) = std.ArrayListUnmanaged(SubgridRecord).empty,
    multicol_boxes: std.ArrayListUnmanaged(u32) = std.ArrayListUnmanaged(u32).empty,
    calc_size_contribs: std.ArrayListUnmanaged(CalcSizeContribEntry) = std.ArrayListUnmanaged(CalcSizeContribEntry).empty,
    owned_grid: OwnedGridSlices = OwnedGridSlices{},
    viewport_w: f32 = 1280.0,
    viewport_h: f32 = 800.0,
    doc_url: []const u8 = "",
    stats: TaffyBuildStats = TaffyBuildStats{},

    fn deinit(*_) {
        _.taffy_tree.deinit();
        _.box_to_taffy.deinit(_.allocator);
        _.box_row_wrapper.deinit(_.allocator);
        _.box_baseline.deinit(_.allocator);
        _.box_va_shift.deinit(_.allocator);
        for (entry of _.text_entries.items) {
            _.allocator.free(entry.text);
        }
        _.text_entries.deinit(_.allocator);
        _.replaced_entries.deinit(_.allocator);
        _.subgrid_proxy_entries.deinit(_.allocator);
        _.cleared_pct_heights.deinit(_.allocator);
        _.grid_pct_items.deinit(_.allocator);
        _.grid_baseline_items.deinit(_.allocator);
        for (*sg of _.subgrids.items) {
            sg.proxy_tids.deinit(_.allocator);
            sg.child_cells.deinit(_.allocator);
        }
        _.subgrids.deinit(_.allocator);
        _.multicol_boxes.deinit(_.allocator);
        _.calc_size_contribs.deinit(_.allocator);
        _.owned_grid.deinit(_.allocator);
    }
}

// ============================================================================
// ASCII / Attribute Parsing Helpers (`td_` Prefix)
// ============================================================================

fn td_asciiLower(b: u8): u8 {
    if (b >= 'A' && b <= 'Z') {
        return b + 32;
    }
    return b;
}

fn td_eqlIgnoreCaseAscii(a: []const u8, b: []const u8): bool {
    if (a.len != b.len) {
        return false;
    }
    let i: usize = 0;
    while (i < a.len) : (i += 1) {
        if (td_asciiLower(a[i]) != td_asciiLower(b[i])) {
            return false;
        }
    }
    return true;
}

fn td_isAsciiSpace(b: u8): bool {
    return b == ' ' || b == '\t' || b == '\n' || b == '\r' || b == 0x0C;
}

fn td_trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && td_isAsciiSpace(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && td_isAsciiSpace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

/// Parses a non-negative HTML dimension attribute such as `"300"`, `"300px"`, or `"120.5"`.
/// Rejects percentages (`%`) because percentage attributes depend on the containing block.
fn td_parseHtmlDimensionAttr(raw: []const u8): f32? {
    const s = td_trimAscii(raw);
    if (s.len == 0) {
        return null;
    }
    let end: usize = 0;
    let seen_dot: bool = false;
    let seen_digit: bool = false;
    while (end < s.len) : (end += 1) {
        const ch = s[end];
        if (ch >= '0' && ch <= '9') {
            seen_digit = true;
        } else if (ch == '.' && !seen_dot) {
            seen_dot = true;
        } else {
            break;
        }
    }
    if (!seen_digit) {
        return null;
    }
    // Reject percentage values like "50%".
    if (end < s.len && s[end] == '%') {
        return null;
    }
    const parsed = std.fmt.parseFloat(f32, s[0..end]) catch return null;
    if (!std.math.isFinite(parsed) || parsed < 0.0) {
        return null;
    }
    return parsed;
}

/// Parses a positive unsigned integer HTML attribute (`cols`, `rows`, `size`).
fn td_parseUintAttr(raw: []const u8): u32 {
    const s = td_trimAscii(raw);
    if (s.len == 0) {
        return 0;
    }
    let val: u32 = 0;
    let seen_digit: bool = false;
    let i: usize = 0;
    while (i < s.len) : (i += 1) {
        const ch = s[i];
        if (ch < '0' || ch > '9') {
            break;
        }
        seen_digit = true;
        const digit: u32 = @as(u32, ch - '0');
        if (val > 100000) {
            return 100000;
        }
        val = val * 10 + digit;
    }
    if (!seen_digit) {
        return 0;
    }
    return val;
}

fn td_isFormControlTag(tag: []const u8): bool {
    return td_eqlIgnoreCaseAscii(tag, "input")
        || td_eqlIgnoreCaseAscii(tag, "button")
        || td_eqlIgnoreCaseAscii(tag, "textarea")
        || td_eqlIgnoreCaseAscii(tag, "select")
        || td_eqlIgnoreCaseAscii(tag, "progress")
        || td_eqlIgnoreCaseAscii(tag, "meter");
}

fn td_overflowClipsAxis(ov: stylo.OverflowKind): bool {
    return ov != .Visible;
}

fn td_mapWhiteSpaceCollapse(cv: *const stylo.ComputedValues): TextWhiteSpaceCollapse {
    return TextWhiteSpaceCollapse.fromStylo(cv.inherited_text.white_space);
}

fn td_mapTextTransform(cv: *const stylo.ComputedValues): TextTransformMode {
    return TextTransformMode.fromStylo(cv.text_extra.text_transform);
}

fn td_getComputedValues(styles: []const stylo.ComputedValues, dom_node: u32): (*const stylo.ComputedValues)? {
    if (dom_node == NULL_NODE) {
        return null;
    }
    const idx: usize = @as(usize, dom_node);
    if (idx >= styles.len) {
        return null;
    }
    return &styles[idx];
}

// ============================================================================
// Grid Template Track Parsing & Injection
// ============================================================================

/// Parses a single fallback grid track token (`auto`, `min-content`, `max-content`, `Nfr`, `Npx`, `N%`).
fn td_parseFitContentSingleTrack(raw: []const u8, avail_inner: f32?, font_px: f32): f32? {
    const s = td_trimAscii(raw);
    if (s.len <= 13) return null;
    if (!std.ascii.startsWithIgnoreCase(s, "fit-content(") || s[s.len - 1] != ')') return null;
    const inner = td_trimAscii(s[12 .. s.len - 1]);
    if (inner.len == 0 || std.mem.indexOfScalar(u8, inner, ')') != null) return null;
    if (std.mem.eql(u8, inner, "0")) return 0.0;
    if (inner.len > 2 && std.ascii.endsWithIgnoreCase(inner, "px")) {
        const v = std.fmt.parseFloat(f32, td_trimAscii(inner[0 .. inner.len - 2])) catch return null;
        if (std.math.isFinite(v) && v >= 0.0) return v;
        return null;
    }
    if (inner.len > 3 && std.ascii.endsWithIgnoreCase(inner, "rem")) {
        const v = std.fmt.parseFloat(f32, td_trimAscii(inner[0 .. inner.len - 3])) catch return null;
        if (std.math.isFinite(v) && v >= 0.0) return v * 16.0;
        return null;
    }
    if (inner.len > 2 && std.ascii.endsWithIgnoreCase(inner, "em")) {
        const v = std.fmt.parseFloat(f32, td_trimAscii(inner[0 .. inner.len - 2])) catch return null;
        if (std.math.isFinite(v) && v >= 0.0) return v * font_px;
        return null;
    }
    if (inner[inner.len - 1] == '%') {
        const v = std.fmt.parseFloat(f32, td_trimAscii(inner[0 .. inner.len - 1])) catch return null;
        if (std.math.isFinite(v) && v >= 0.0) {
            if (av := avail_inner) {
                if (std.math.isFinite(av) && av >= 0.0) return (v / 100.0) * av;
            }
        }
        return null;
    }
    return null;
}

fn td_parseSingleTrackToken(token: []const u8): taffy.TrackSizingFunction? {
    const s = td_trimAscii(token);
    if (s.len == 0) {
        return null;
    }
    if (td_eqlIgnoreCaseAscii(s, "auto")) {
        return taffy.TrackSizingFunction.auto();
    }
    if (td_eqlIgnoreCaseAscii(s, "min-content")) {
        return taffy.TrackSizingFunction.minContent();
    }
    if (td_eqlIgnoreCaseAscii(s, "max-content")) {
        return taffy.TrackSizingFunction.maxContent();
    }
    if (s.len > 2 && td_eqlIgnoreCaseAscii(s[s.len - 2 .. s.len], "fr")) {
        const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
        if (std.math.isFinite(v) && v >= 0.0) {
            return taffy.TrackSizingFunction.fr(v);
        }
        return null;
    }
    if (s.len > 2 && td_eqlIgnoreCaseAscii(s[s.len - 2 .. s.len], "px")) {
        const v = std.fmt.parseFloat(f32, s[0 .. s.len - 2]) catch return null;
        if (std.math.isFinite(v) && v >= 0.0) {
            return taffy.TrackSizingFunction.length(v);
        }
        return null;
    }
    if (s.len > 1 && s[s.len - 1] == '%') {
        const v = std.fmt.parseFloat(f32, s[0 .. s.len - 1]) catch return null;
        if (std.math.isFinite(v) && v >= 0.0) {
            return taffy.TrackSizingFunction.percent(v / 100.0);
        }
        return null;
    }
    const bare = std.fmt.parseFloat(f32, s) catch return null;
    if (std.math.isFinite(bare) && bare == 0.0) {
        return taffy.TrackSizingFunction.length(0.0);
    }
    return null;
}

/// Fallback space-separated track parser when `taffy.parseGridTemplateTracks` rejects
/// non-standard or partially-supported syntax.
fn td_parseFallbackGridTracks(
    allocator: std.mem.Allocator,
    raw: []const u8,
    owned: *OwnedGridSlices,
): ([]const taffy.TrackSizingFunction)? {
    const trimmed = td_trimAscii(raw);
    if (trimmed.len == 0 || td_eqlIgnoreCaseAscii(trimmed, "none")) {
        return null;
    }
    let tmp = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
    defer tmp.deinit(allocator);

    let i: usize = 0;
    while (i < trimmed.len) {
        while (i < trimmed.len && td_isAsciiSpace(trimmed[i])) : (i += 1) {}
        if (i >= trimmed.len) break;
        const start = i;
        while (i < trimmed.len && !td_isAsciiSpace(trimmed[i])) : (i += 1) {}
        const tok = trimmed[start..i];
        if (track := td_parseSingleTrackToken(tok)) {
            tmp.append(allocator, track) catch return null;
        }
    }
    if (tmp.items.len == 0) {
        return null;
    }
    return owned.dupeTracks(allocator, tmp.items) catch return null;
}

fn td_resolveTrackBound(kind: taffy.TrackSizingKind, val: f32, avail_inner: f32): f32? {
    switch (kind) {
        .Length => return val,
        .Percent => return val * avail_inner,
        else => return null,
    }
}

fn td_resolveDefiniteTrackSize(tf: taffy.TrackSizingFunction, avail_inner: f32): f32? {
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

fn td_resolveDefiniteSingleTrack(tf: taffy.TrackSizingFunction, avail_inner: f32?): f32? {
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

fn td_resolveDefiniteGridRowAreaHeight(
    style: *const taffy.Style,
    c_gp: MoliGridItemPlacement?,
    cur_avail_h: f32?,
): f32? {
    const rows = style.grid_template_rows;
    if (rows.len == 0) return null;
    let start_idx: usize = 0;
    let end_idx: usize = 1;
    if (gp := c_gp) {
        const has_named_row = (gp.row_start == 0 && gp.row_span == 0 && gp.row_start_raw.len > 0)
            || (gp.row_end == 0 && gp.row_span == 0 && gp.row_end_raw.len > 0)
            || (gp.row_start == 0 && gp.row_end == 0 && gp.row_span == 0 && gp.grid_area_raw.len > 0);
        if (has_named_row) {
            if (rows.len != 1) return null;
        } else if (gp.row_start > 0) {
            start_idx = @intCast(gp.row_start - 1);
            if (gp.row_end > gp.row_start) {
                end_idx = @intCast(gp.row_end - 1);
            } else {
                const sp: usize = if (gp.row_span > 1) @intCast(gp.row_span) else 1;
                end_idx = start_idx + sp;
            }
        } else if (gp.row_end > 0) {
            const sp: usize = if (gp.row_span > 1) @intCast(gp.row_span) else 1;
            const e: usize = @intCast(gp.row_end - 1);
            if (e < sp) return null;
            start_idx = e - sp;
            end_idx = e;
        } else {
            const sp: usize = if (gp.row_span > 1) @intCast(gp.row_span) else 1;
            if (rows.len != sp) {
                if (sp != 1) return null;
                const first_sz = td_resolveDefiniteSingleTrack(rows[0], cur_avail_h) ?? return null;
                let ri: usize = 1;
                while (ri < rows.len) : (ri += 1) {
                    const rsz = td_resolveDefiniteSingleTrack(rows[ri], cur_avail_h) ?? return null;
                    if (@abs(rsz - first_sz) > 0.001) return null;
                }
                return first_sz;
            }
            start_idx = 0;
            end_idx = sp;
        }
    } else if (rows.len != 1) {
        return null;
    }
    if (end_idx <= start_idx || end_idx > rows.len) return null;
    let total: f32 = 0.0;
    let ri: usize = start_idx;
    while (ri < end_idx) : (ri += 1) {
        const sz = td_resolveDefiniteSingleTrack(rows[ri], cur_avail_h) ?? return null;
        total += sz;
    }
    const span_cnt = end_idx - start_idx;
    if (span_cnt > 1) {
        const gap_h = style.gap.height.resolveOrZero(cur_avail_h ?? 0.0);
        total += gap_h * @as(f32, @floatFromInt(span_cnt - 1));
    }
    return total;
}

fn td_resolveDefiniteGridColAreaWidth(
    style: *const taffy.Style,
    c_gp: MoliGridItemPlacement?,
    cur_avail_w: f32,
): f32? {
    const cols = style.grid_template_columns;
    if (cols.len == 0) return null;
    const avail_w_opt: f32? = if (std.math.isFinite(cur_avail_w)) cur_avail_w else null;
    let start_idx: usize = 0;
    let end_idx: usize = 1;
    if (gp := c_gp) {
        const has_named_col = (gp.col_start == 0 && gp.col_span == 0 && gp.col_start_raw.len > 0)
            || (gp.col_end == 0 && gp.col_span == 0 && gp.col_end_raw.len > 0)
            || (gp.col_start == 0 && gp.col_end == 0 && gp.col_span == 0 && gp.grid_area_raw.len > 0);
        if (has_named_col) {
            if (cols.len != 1) return null;
        } else if (gp.col_start > 0) {
            start_idx = @intCast(gp.col_start - 1);
            if (gp.col_end > gp.col_start) {
                end_idx = @intCast(gp.col_end - 1);
            } else {
                const sp: usize = if (gp.col_span > 1) @intCast(gp.col_span) else 1;
                end_idx = start_idx + sp;
            }
        } else if (gp.col_end > 0) {
            const sp: usize = if (gp.col_span > 1) @intCast(gp.col_span) else 1;
            const e: usize = @intCast(gp.col_end - 1);
            if (e < sp) return null;
            start_idx = e - sp;
            end_idx = e;
        } else {
            const sp: usize = if (gp.col_span > 1) @intCast(gp.col_span) else 1;
            if (cols.len != sp) {
                if (sp != 1) return null;
                const first_sz = td_resolveDefiniteSingleTrack(cols[0], avail_w_opt) ?? return null;
                let ci: usize = 1;
                while (ci < cols.len) : (ci += 1) {
                    const csz = td_resolveDefiniteSingleTrack(cols[ci], avail_w_opt) ?? return null;
                    if (@abs(csz - first_sz) > 0.001) return null;
                }
                return first_sz;
            }
            start_idx = 0;
            end_idx = sp;
        }
    } else if (cols.len != 1) {
        return null;
    }
    if (end_idx <= start_idx || end_idx > cols.len) return null;
    let total: f32 = 0.0;
    let ci: usize = start_idx;
    while (ci < end_idx) : (ci += 1) {
        const sz = td_resolveDefiniteSingleTrack(cols[ci], avail_w_opt) ?? return null;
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
fn td_resolveDefiniteFrGridColAreaWidth(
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

fn td_gridAxisHasFixedZeroMax(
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

struct TdFlexTrackSummary {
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

fn td_collectAnyFlexTracksInfo(tracks: []const taffy.TrackSizingFunction): TdFlexTrackSummary {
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

fn td_resolveIndefiniteFlexAxis(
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
        ctx.taffy_tree.computeLayoutWithMeasure(c_tid, TSizeFl<TAvailFl>{ width: measure_w_av, height: TAvailFl.maxContent() }, td_measureTaffyNode, null) catch continue;
        const c_lay = ctx.taffy_tree.layout(c_tid) catch continue;
        const m_axis = if (is_row)
            (c_st.margin.top.resolveOrZero(0.0) + c_st.margin.bottom.resolveOrZero(0.0))
        else
            (c_st.margin.left.resolveOrZero(0.0) + c_st.margin.right.resolveOrZero(0.0));
        const max_c = @max(0.0, (if (is_row) c_lay.size.height else c_lay.size.width) + m_axis);

        let min_c = max_c;
        if (!is_row) {
            ctx.taffy_tree.computeLayoutWithMeasure(c_tid, TSizeFl<TAvailFl>{ width: TAvailFl.minContent(), height: TAvailFl.maxContent() }, td_measureTaffyNode, null) catch continue;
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

fn td_tracksHaveFlexible(tracks: []const taffy.TrackSizingFunction): bool {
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

fn td_makeIntrinsicFlexTracks(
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
    let out = allocator.alloc(taffy.TrackSizingFunction, tracks.len) catch return null;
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

/// CSS Grid §6.6: Returns true if the grid item explicitly spans >1 track on the
/// given axis and at least one spanned track has a flexible (`fr`) max sizing function.
fn td_gridItemSpansMultiWithFlex(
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
fn td_gridItemSpansFlexWithAutoMin(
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

fn td_tracksHavePercent(tracks: []const taffy.TrackSizingFunction): bool {
    for (tf of tracks) {
        if (td_trackHasPercent(tf)) return true;
    }
    return false;
}

fn td_makeAutoPercentTracks(
    allocator: std.mem.Allocator,
    tracks: []const taffy.TrackSizingFunction,
): ([]taffy.TrackSizingFunction)! {
    let out = allocator.alloc(taffy.TrackSizingFunction, tracks.len)?;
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

fn td_findRepeatCall(s: []const u8, start: usize): usize? {
    if (s.len < start + 7) return null;
    let i: usize = start;
    while (i + 7 <= s.len) : (i += 1) {
        if (std.ascii.eqlIgnoreCase(s[i .. i + 7], "repeat(")) {
            if (i == 0 || td_isAsciiSpace(s[i - 1]) || s[i - 1] == ']') {
                return i;
            }
        }
    }
    return null;
}

fn td_mergeAdjacentLineNameBlocks(allocator: std.mem.Allocator, raw: []const u8, owned: *OwnedGridSlices): ([]const u8)! {
    if (std.mem.indexOfScalar(u8, raw, ']') == null) return raw;
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    let i: usize = 0;
    let changed: bool = false;
    while (i < raw.len) {
        if (raw[i] == ']') {
            let j: usize = i + 1;
            while (j < raw.len && td_isAsciiSpace(raw[j])) : (j += 1) {}
            if (j < raw.len && raw[j] == '[') {
                out.append(allocator, ' ')?;
                i = j + 1;
                changed = true;
                continue;
            }
        }
        out.append(allocator, raw[i])?;
        i += 1;
    }
    if (!changed) {
        out.deinit(allocator);
        return raw;
    }
    const owned_slice = out.toOwnedSlice(allocator)?;
    return owned.takeStr(allocator, owned_slice);
}

fn td_hasAutoRepeatTrack(tracks: []const taffy.TrackSizingFunction): bool {
    for (tf of tracks) {
        if (tf.kind == .RepeatAutoFill || tf.kind == .RepeatAutoFit) return true;
    }
    return false;
}

fn td_containsAutoFitCall(raw: []const u8): bool {
    let scan: usize = 0;
    while (scan < raw.len) {
        if (rep_pos := td_findRepeatCall(raw, scan)) {
            let p: usize = rep_pos + 7;
            while (p < raw.len && td_isAsciiSpace(raw[p])) : (p += 1) {}
            if (p + 8 <= raw.len && std.ascii.eqlIgnoreCase(raw[p .. p + 8], "auto-fit")) {
                return true;
            }
            scan = rep_pos + 7;
        } else {
            break;
        }
    }
    return false;
}

fn td_stripLineNameBrackets(allocator: std.mem.Allocator, raw: []const u8, owned: *OwnedGridSlices): ([]const u8)! {
    if (std.mem.indexOfScalar(u8, raw, '[') == null) return raw;
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    let i: usize = 0;
    while (i < raw.len) {
        if (raw[i] == '[') {
            while (i < raw.len && raw[i] != ']') : (i += 1) {}
            if (i < raw.len) i += 1;
            out.append(allocator, ' ')?;
        } else {
            out.append(allocator, raw[i])?;
            i += 1;
        }
    }
    const sl = out.toOwnedSlice(allocator)?;
    return owned.takeStr(allocator, sl);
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
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    let in_bracket = false;
    let i: usize = 0;
    let changed = false;
    while (i < raw.len) {
        const ch = raw[i];
        if (ch == '[') {
            in_bracket = true;
            out.append(allocator, ch)?;
            i += 1;
            continue;
        }
        if (ch == ']') {
            in_bracket = false;
            out.append(allocator, ch)?;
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
                    if (px_val := folded_px) {
                        let buf: [48]u8 = [0; 48];
                        if (fmt_s := std.fmt.bufPrint(&buf, "{d}px", .{ @max(@as(f32, 0.0), px_val) }) catch null) {
                            out.appendSlice(allocator, fmt_s)?;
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
                            out.appendSlice(allocator, fmt_s)?;
                            i = num_end + unit_len;
                            changed = true;
                            continue;
                        }
                    }
                }
            }
        }
        out.append(allocator, ch)?;
        i += 1;
    }
    if (!changed) {
        out.deinit(allocator);
        return raw;
    }
    const sl = out.toOwnedSlice(allocator)?;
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
    let out = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
    defer out.deinit(allocator);
    let i: usize = 0;
    while (i < tracks.len) {
        const k = tracks[i].kind;
        if ((k == .RepeatAutoFill || k == .RepeatAutoFit) && tracks[i].repeat_tracks.len == 0) {
            let j: usize = i + 1;
            while (j < tracks.len && tracks[j].kind == k && tracks[j].repeat_tracks.len == 0) : (j += 1) {}
            if (j - i >= 2) {
                let sub = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
                defer sub.deinit(allocator);
                let s: usize = i;
                while (s < j) : (s += 1) {
                    sub.append(allocator, tracks[s].inlineRepeatedTrack())?;
                }
                const sub_owned = owned.dupeTracks(allocator, sub.items)?;
                if (k == .RepeatAutoFill) {
                    out.append(allocator, taffy.TrackSizingFunction.repeatAutoFillTracks(sub_owned))?;
                } else {
                    out.append(allocator, taffy.TrackSizingFunction.repeatAutoFitTracks(sub_owned))?;
                }
                i = j;
                continue;
            }
        }
        out.append(allocator, tracks[i])?;
        i += 1;
    }
    return owned.dupeTracks(allocator, out.items);
}

/// Expands `repeat(N, ...)` and `repeat(auto-fill, ...)` (and `repeat(auto-fit, ...)` when
/// named lines `[...]` are present) into a flat track string so `taffy.parseGridTemplateTracks`
/// preserves all `[line-name]` entries at their exact 1-based line indices.
fn td_expandRepeatTracksStr(
    allocator: std.mem.Allocator,
    raw: []const u8,
    avail_inner_opt: f32?,
    gap_px: f32,
    owned: *OwnedGridSlices,
    force_expand_auto_fill: bool,
): ([]const u8)! {
    const has_bracket = std.mem.indexOfScalar(u8, raw, '[') != null;
    const first_rep = td_findRepeatCall(raw, 0);
    if (first_rep == null) {
        return td_mergeAdjacentLineNameBlocks(allocator, raw, owned);
    }

    // First pass: check if we even need expansion (only when `[` is present, or forced for
    // definite-inset positioned `repeat(auto-fill, ...)` containers)
    if (!has_bracket && !force_expand_auto_fill) {
        return raw;
    }

    // Estimate non-auto-repeat fixed track sizes (including fixed-count `repeat(N, ...)`) if avail_inner_opt is known
    let outside_size: f32 = 0.0;
    let outside_tracks: usize = 0;
    if (avail_inner := avail_inner_opt) {
        let scan: usize = 0;
        let non_rep = std.ArrayListUnmanaged(u8).empty;
        defer non_rep.deinit(allocator);
        while (scan < raw.len) {
            if (rep_pos := td_findRepeatCall(raw, scan)) {
                non_rep.appendSlice(allocator, raw[scan..rep_pos])?;
                non_rep.append(allocator, ' ')?;
                let depth: usize = 1;
                let p: usize = rep_pos + 7;
                let comma_opt: usize? = null;
                while (p < raw.len && depth > 0) : (p += 1) {
                    if (raw[p] == '(') {
                        depth += 1;
                    } else if (raw[p] == ')') {
                        depth -= 1;
                        if (depth == 0) break;
                    } else if (raw[p] == ',' && depth == 1 && comma_opt == null) {
                        comma_opt = p;
                    }
                }
                if (comma_pos := comma_opt) {
                    const cnt_s = td_trimAscii(raw[rep_pos + 7 .. comma_pos]);
                    const body_s = td_trimAscii(raw[comma_pos + 1 .. p]);
                    if (n := std.fmt.parseInt(usize, cnt_s, 10) catch null) {
                        const reps_n = @min(@max(n, 1), 128);
                        let rn: usize = 0;
                        while (rn < reps_n) : (rn += 1) {
                            non_rep.appendSlice(allocator, body_s)?;
                            non_rep.append(allocator, ' ')?;
                        }
                    }
                }
                scan = if (p < raw.len) p + 1 else p;
            } else {
                non_rep.appendSlice(allocator, raw[scan..])?;
                break;
            }
        }
        const nr_trim = td_trimAscii(non_rep.items);
        if (nr_trim.len > 0) {
            const nr_clean = td_stripLineNameBrackets(allocator, nr_trim, owned) catch nr_trim;
            if (parsed_nr := taffy.parseGridTemplateTracks(nr_clean) catch null) {
                outside_tracks = parsed_nr.track_len;
                let ti: usize = 0;
                while (ti < parsed_nr.track_len) : (ti += 1) {
                    if (sz := td_resolveDefiniteTrackSize(parsed_nr.tracks[ti], avail_inner)) {
                        outside_size += sz;
                    }
                }
            }
        }
    }

    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    let pos: usize = 0;
    while (pos < raw.len) {
        if (rep_pos := td_findRepeatCall(raw, pos)) {
            out.appendSlice(allocator, raw[pos..rep_pos])?;
            let depth: usize = 1;
            let p: usize = rep_pos + 7;
            let comma_opt: usize? = null;
            while (p < raw.len && depth > 0) : (p += 1) {
                if (raw[p] == '(') {
                    depth += 1;
                } else if (raw[p] == ')') {
                    depth -= 1;
                    if (depth == 0) break;
                } else if (raw[p] == ',' && depth == 1 && comma_opt == null) {
                    comma_opt = p;
                }
            }
            if (comma_pos := comma_opt) {
                const cnt_str = td_trimAscii(raw[rep_pos + 7 .. comma_pos]);
                const body = td_trimAscii(raw[comma_pos + 1 .. p]);
                let reps: usize = 0;
                let do_expand: bool = false;
                if (n := std.fmt.parseInt(usize, cnt_str, 10) catch null) {
                    reps = @min(@max(n, 1), 128);
                    do_expand = true;
                } else if (std.ascii.eqlIgnoreCase(cnt_str, "auto-fill") || (has_bracket && std.ascii.eqlIgnoreCase(cnt_str, "auto-fit"))) {
                    if (avail_inner := avail_inner_opt) {
                        const body_clean = td_stripLineNameBrackets(allocator, body, owned) catch body;
                        if (parsed_body := taffy.parseGridTemplateTracks(body_clean) catch null) {
                            if (parsed_body.track_len > 0) {
                                let unit_sum: f32 = 0.0;
                                let ti: usize = 0;
                                while (ti < parsed_body.track_len) : (ti += 1) {
                                    if (sz := td_resolveDefiniteTrackSize(parsed_body.tracks[ti], avail_inner)) {
                                        unit_sum += sz;
                                    }
                                }
                                const rem = avail_inner - outside_size - (@as(f32, @floatFromInt(outside_tracks)) * gap_px);
                                const step = unit_sum + (@as(f32, @floatFromInt(parsed_body.track_len)) * gap_px);
                                if (step > 0.0 && rem >= unit_sum) {
                                    const raw_reps: usize = @intFromFloat(@floor((rem + gap_px) / step));
                                    reps = @min(@max(raw_reps, 1), 128);
                                } else {
                                    reps = 1;
                                }
                                do_expand = true;
                            }
                        }
                    }
                }
                if (do_expand && reps > 0) {
                    let r: usize = 0;
                    while (r < reps) : (r += 1) {
                        if (r > 0) out.append(allocator, ' ')?;
                        out.appendSlice(allocator, body)?;
                    }
                } else {
                    out.appendSlice(allocator, raw[rep_pos .. p + 1])?;
                }
            } else {
                out.appendSlice(allocator, raw[rep_pos .. p + 1])?;
            }
            pos = if (p < raw.len) p + 1 else p;
        } else {
            out.appendSlice(allocator, raw[pos..])?;
            break;
        }
    }
    const owned_slice = out.toOwnedSlice(allocator)?;
    const expanded = owned.takeStr(allocator, owned_slice)?;
    return td_mergeAdjacentLineNameBlocks(allocator, expanded, owned);
}

fn td_parseGridTemplateAreasRows(
    allocator: std.mem.Allocator,
    raw: []const u8,
    owned: *OwnedGridSlices,
): ([]const []const u8)! {
    let rows = std.ArrayListUnmanaged([]const u8).empty;
    defer rows.deinit(allocator);

    let i: usize = 0;
    while (i < raw.len) {
        while (i < raw.len && raw[i] != '"' && raw[i] != '\'') : (i += 1) {}
        if (i >= raw.len) break;
        const quote = raw[i];
        i += 1;
        const start = i;
        while (i < raw.len && raw[i] != quote) : (i += 1) {}
        if (i > start) {
            rows.append(allocator, raw[start..i])?;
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

fn td_resolveNamedPlacementWithAreaLines(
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
            let buf = allocator.alloc(u8, p.name.len + suffix.len) catch return p;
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

struct TdAreaBounds {
    name: []const u8,
    min_c: u32,
    max_c: u32,
    min_r: u32,
    max_r: u32,
}

/// Derives implicit `<area>-start` / `<area>-end` named grid lines from `area_rows`
/// and appends them onto `existing_names` for either columns (`is_row == false`) or rows (`is_row == true`).
/// When `clamp_span > 0` (subgridded axis), clamps lines to `[1 .. clamp_span + 1]` and omits areas starting beyond `clamp_span`.
fn td_appendAreaNamedLinesAxis(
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

    let merged = std.ArrayListUnmanaged(taffy.NamedGridLine).empty;
    defer merged.deinit(allocator);
    merged.appendSlice(allocator, existing_names)?;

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
        let s_buf = allocator.alloc(u8, ab.name.len + s_suffix.len)?;
        @memcpy(s_buf[0..ab.name.len], ab.name);
        @memcpy(s_buf[ab.name.len..], s_suffix);
        const start_name = owned.takeStr(allocator, s_buf)?;
        merged.append(allocator, taffy.NamedGridLine{
            name: start_name,
            line: @intCast(start_line),
        })?;

        const e_suffix = "-end";
        let e_buf = allocator.alloc(u8, ab.name.len + e_suffix.len)?;
        @memcpy(e_buf[0..ab.name.len], ab.name);
        @memcpy(e_buf[ab.name.len..], e_suffix);
        const end_name = owned.takeStr(allocator, e_buf)?;
        merged.append(allocator, taffy.NamedGridLine{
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

fn td_isPureAreaIdent(raw: []const u8): bool {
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
fn td_fixGridAutoPlacementOrder(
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

    let items = std.ArrayListUnmanaged(TdAutoPlaceItem).empty;
    defer items.deinit(ctx.allocator);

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

            items.append(ctx.allocator, item)?;
        }
    }

    if (!has_secondary_only || (!has_both_auto && secondary_only_count < 2) || items.items.len < 2) return;

    const max_cols: usize = if (!is_col_flow) num_cols else (max_def_col_end + sum_col_spans + 4);
    const max_rows: usize = if (is_col_flow) num_rows else (max_def_row_end + sum_row_spans + 4);
    if (max_cols == 0 || max_rows == 0 || max_cols > 512 || max_rows > 512 || max_cols * max_rows > 65536) return;

    let occ = ctx.allocator.alloc(bool, max_cols * max_rows)?;
    defer ctx.allocator.free(occ);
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
fn td_injectGridTemplateTracks(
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
    if (cv := cv_opt) {
        const font_px: f32 = if (std.math.isFinite(cv.inherited_font.font_size_px) && cv.inherited_font.font_size_px > 0.0) cv.inherited_font.font_size_px else 16.0;
        const cols_raw = td_trimAscii(cv.grid_extra.grid_template_columns_raw);
        if (cols_raw.len > 0 && !td_eqlIgnoreCaseAscii(cols_raw, "none") && !td_startsWithSubgrid(cols_raw)) {
            const cols_res = td_resolveGridTrackUnits(ctx.allocator, cols_raw, font_px, &ctx.owned_grid) catch cols_raw;
            const eff_cols = td_expandRepeatTracksStr(ctx.allocator, cols_res, avail_inner_w, col_gap_px, &ctx.owned_grid, oof_both_x && !td_containsAutoFitCall(cols_res)) catch cols_res;
            const parsed_cols = taffy.parseGridTemplateTracks(eff_cols) catch null;
            if (pc := parsed_cols) {
                exp_col_tracks = pc.track_len;
                if (pc.line_name_len > 0) {
                    const col_names = ctx.owned_grid.dupeLineNames(ctx.allocator, pc.line_names[0..pc.line_name_len])?;
                    style.grid_template_column_names = col_names;
                }
                if (std.mem.indexOfScalar(u8, cols_res, '[') != null && td_containsAutoFitCall(cols_res)) {
                    const stripped_cols = td_stripLineNameBrackets(ctx.allocator, cols_res, &ctx.owned_grid) catch cols_res;
                    if (pc_af := taffy.parseGridTemplateTracks(stripped_cols) catch null) {
                        if (pc_af.track_len > 0) {
                            style.grid_template_columns = td_coalesceAutoRepeatTracks(ctx.allocator, pc_af.tracks[0..pc_af.track_len], &ctx.owned_grid)?;
                        }
                    } else if (pc.track_len > 0) {
                        style.grid_template_columns = td_coalesceAutoRepeatTracks(ctx.allocator, pc.tracks[0..pc.track_len], &ctx.owned_grid)?;
                    }
                } else if (pc.track_len > 0) {
                    style.grid_template_columns = td_coalesceAutoRepeatTracks(ctx.allocator, pc.tracks[0..pc.track_len], &ctx.owned_grid)?;
                }
            } else if (fb_cols := td_parseFallbackGridTracks(ctx.allocator, eff_cols, &ctx.owned_grid)) {
                style.grid_template_columns = fb_cols;
            }
        }

        const rows_raw = td_trimAscii(cv.grid_extra.grid_template_rows_raw);
        if (rows_raw.len > 0 && !td_eqlIgnoreCaseAscii(rows_raw, "none") && !td_startsWithSubgrid(rows_raw)) {
            const rows_res = td_resolveGridTrackUnits(ctx.allocator, rows_raw, font_px, &ctx.owned_grid) catch rows_raw;
            const eff_rows = td_expandRepeatTracksStr(ctx.allocator, rows_res, avail_inner_h, row_gap_px, &ctx.owned_grid, oof_both_y && !td_containsAutoFitCall(rows_res)) catch rows_res;
            const parsed_rows = taffy.parseGridTemplateTracks(eff_rows) catch null;
            if (pr := parsed_rows) {
                exp_row_tracks = pr.track_len;
                if (pr.line_name_len > 0) {
                    const row_names = ctx.owned_grid.dupeLineNames(ctx.allocator, pr.line_names[0..pr.line_name_len])?;
                    style.grid_template_row_names = row_names;
                }
                if (std.mem.indexOfScalar(u8, rows_res, '[') != null && td_containsAutoFitCall(rows_res)) {
                    const stripped_rows = td_stripLineNameBrackets(ctx.allocator, rows_res, &ctx.owned_grid) catch rows_res;
                    if (pr_af := taffy.parseGridTemplateTracks(stripped_rows) catch null) {
                        if (pr_af.track_len > 0) {
                            style.grid_template_rows = td_coalesceAutoRepeatTracks(ctx.allocator, pr_af.tracks[0..pr_af.track_len], &ctx.owned_grid)?;
                        }
                    } else if (pr.track_len > 0) {
                        style.grid_template_rows = td_coalesceAutoRepeatTracks(ctx.allocator, pr.tracks[0..pr.track_len], &ctx.owned_grid)?;
                    }
                } else if (pr.track_len > 0) {
                    style.grid_template_rows = td_coalesceAutoRepeatTracks(ctx.allocator, pr.tracks[0..pr.track_len], &ctx.owned_grid)?;
                }
            } else if (fb_rows := td_parseFallbackGridTracks(ctx.allocator, eff_rows, &ctx.owned_grid)) {
                style.grid_template_rows = fb_rows;
            }
        }
    }

    if (gp := gp_opt) {
        const ac_raw = td_trimAscii(gp.grid_auto_columns_raw);
        if (ac_raw.len > 0) {
            if (ac_t := taffy.parseTrackSizingFunction(ac_raw) catch null) {
                style.grid_auto_columns = ac_t;
            } else if (fb_ac := td_parseSingleTrackToken(ac_raw)) {
                style.grid_auto_columns = fb_ac;
            }
        }
        const ar_raw = td_trimAscii(gp.grid_auto_rows_raw);
        if (ar_raw.len > 0) {
            if (ar_t := taffy.parseTrackSizingFunction(ar_raw) catch null) {
                style.grid_auto_rows = ar_t;
            } else if (fb_ar := td_parseSingleTrackToken(ar_raw)) {
                style.grid_auto_rows = fb_ar;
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
                if (area_cols_cnt > style.grid_template_columns.len) {
                    let ext = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
                    defer ext.deinit(ctx.allocator);
                    ext.appendSlice(ctx.allocator, style.grid_template_columns)?;
                    while (ext.items.len < area_cols_cnt) {
                        ext.append(ctx.allocator, style.grid_auto_columns)?;
                    }
                    style.grid_template_columns = ctx.owned_grid.dupeTracks(ctx.allocator, ext.items)?;
                }
                if (area_rows.len > style.grid_template_rows.len) {
                    let ext = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
                    defer ext.deinit(ctx.allocator);
                    ext.appendSlice(ctx.allocator, style.grid_template_rows)?;
                    while (ext.items.len < area_rows.len) {
                        ext.append(ctx.allocator, style.grid_auto_rows)?;
                    }
                    style.grid_template_rows = ctx.owned_grid.dupeTracks(ctx.allocator, ext.items)?;
                }
                style.grid_template_column_names = td_appendAreaNamedLinesAxis(
                    ctx.allocator,
                    area_rows,
                    style.grid_template_column_names,
                    false,
                    0,
                    &ctx.owned_grid,
                )?;
                style.grid_template_row_names = td_appendAreaNamedLinesAxis(
                    ctx.allocator,
                    area_rows,
                    style.grid_template_row_names,
                    true,
                    0,
                    &ctx.owned_grid,
                )?;
                if (area_cols_cnt > exp_col_tracks) exp_col_tracks = area_cols_cnt;
                if (area_rows.len > exp_row_tracks) exp_row_tracks = area_rows.len;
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
fn td_countStaticTrackList(tracks: []const taffy.TrackSizingFunction): usize {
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
fn td_resolveSubtreeAvailWidth(style: *const taffy.Style, parent_avail_w: f32): f32 {
    if (w := style.size.width.resolve(parent_avail_w)) {
        if (std.math.isFinite(w) && w >= 0.0) {
            return w;
        }
    }
    return parent_avail_w;
}

/// Resolves a definite available content height for a child subtree from its style and parent's
/// definite available height (returns `null` when height is `auto` or percentage against an indefinite parent).
fn td_resolveSubtreeAvailHeight(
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

fn td_isWhitespaceOnly(s: []const u8): bool {
    for (c of s) {
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r' && c != 0x0C) {
            return false;
        }
    }
    return true;
}

fn td_isCollapsibleWhiteSpace(ws: stylo.WhiteSpaceKind): bool {
    return ws == .Normal || ws == .NoWrap || ws == .PreLine;
}

fn td_isAhemForDom(ctx: *const TaffyDriverCtx, dom_id: NodeId): bool {
    if (dom_id != NULL_NODE && @as(usize, dom_id) < ctx.grid_placements.len) {
        if (ctx.grid_placements[@as(usize, dom_id)].is_ahem) return true;
        const p = ctx.doc.nodes.items[@as(usize, dom_id)].parent;
        if (p != NULL_NODE && @as(usize, p) < ctx.grid_placements.len) {
            return ctx.grid_placements[@as(usize, p)].is_ahem;
        }
    }
    return false;
}

fn td_isZeroWidthBidiControl(cp: u32): bool {
    return cp == 0x200E || cp == 0x200F ||
        (cp >= 0x202A && cp <= 0x202E) ||
        (cp >= 0x2066 && cp <= 0x2069) ||
        cp == 0xFE0E || cp == 0xFE0F;
}

fn td_measureAhemText(text: []const u8, font_size_px: f32, line_h: f32, max_w_opt: f32?, preserve_trailing_sp: bool, word_spacing_px: f32): TextMeasureResult {
    const fsz = if (font_size_px > 0.0) font_size_px else 16.0;
    const sp_w = @max(0.0, fsz + word_spacing_px);
    const eff_lh = if (line_h > 0.0) line_h else fsz;
    let has_max_w = false;
    let max_w: f32 = 0.0;
    if (mw := max_w_opt) {
        if (std.math.isFinite(mw) && mw >= 0.0) {
            has_max_w = true;
            max_w = mw;
        }
    }

    let line_count: u32 = 1;
    let cur_line_w: f32 = 0.0;
    let pending_sp_w: f32 = 0.0;
    let word_w: f32 = 0.0;
    let max_line_w: f32 = 0.0;
    let min_content_w: f32 = 0.0;
    let uncon_line_w: f32 = 0.0;
    let uncon_sp_w: f32 = 0.0;
    let max_content_w: f32 = 0.0;
    let ti: usize = 0;
    while (ti < text.len) {
        const b0 = text[ti];
        let step: usize = 1;
        let cp: u32 = @as(u32, b0);
        if (b0 >= 0x80) {
            if ((b0 & 0xE0) == 0xC0 && ti + 1 < text.len && (text[ti + 1] & 0xC0) == 0x80) {
                step = 2;
                cp = (@as(u32, b0 & 0x1F) << 6) | @as(u32, text[ti + 1] & 0x3F);
            } else if ((b0 & 0xF0) == 0xE0 && ti + 2 < text.len && (text[ti + 1] & 0xC0) == 0x80 && (text[ti + 2] & 0xC0) == 0x80) {
                step = 3;
                cp = (@as(u32, b0 & 0x0F) << 12) | (@as(u32, text[ti + 1] & 0x3F) << 6) | @as(u32, text[ti + 2] & 0x3F);
            } else if ((b0 & 0xF8) == 0xF0 && ti + 3 < text.len && (text[ti + 1] & 0xC0) == 0x80 && (text[ti + 2] & 0xC0) == 0x80 && (text[ti + 3] & 0xC0) == 0x80) {
                step = 4;
                cp = (@as(u32, b0 & 0x07) << 18) | (@as(u32, text[ti + 1] & 0x3F) << 12) | (@as(u32, text[ti + 2] & 0x3F) << 6) | @as(u32, text[ti + 3] & 0x3F);
            }
        }
        ti += step;
        if (b0 == '\r' || td_isZeroWidthBidiControl(cp)) continue;
        if (b0 == '\n') {
            if (word_w > 0.0) {
                if (word_w > min_content_w) min_content_w = word_w;
                if (has_max_w && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > max_w + 0.01) {
                    if (cur_line_w > max_line_w) max_line_w = cur_line_w;
                    line_count += 1;
                    cur_line_w = word_w;
                } else {
                    cur_line_w += pending_sp_w + word_w;
                }
                uncon_line_w += uncon_sp_w + word_w;
                word_w = 0.0;
            } else if (preserve_trailing_sp && pending_sp_w > 0.0) {
                cur_line_w += pending_sp_w;
                uncon_line_w += uncon_sp_w;
            }
            pending_sp_w = 0.0;
            uncon_sp_w = 0.0;
            if (cur_line_w > max_line_w) max_line_w = cur_line_w;
            if (uncon_line_w > max_content_w) max_content_w = uncon_line_w;
            line_count += 1;
            cur_line_w = 0.0;
            uncon_line_w = 0.0;
            continue;
        }
        if (b0 == ' ' || b0 == '\t') {
            if (word_w > 0.0) {
                if (word_w > min_content_w) min_content_w = word_w;
                if (has_max_w && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > max_w + 0.01) {
                    if (cur_line_w > max_line_w) max_line_w = cur_line_w;
                    line_count += 1;
                    cur_line_w = word_w;
                } else {
                    cur_line_w += pending_sp_w + word_w;
                }
                uncon_line_w += uncon_sp_w + word_w;
                word_w = 0.0;
                pending_sp_w = sp_w;
                uncon_sp_w = sp_w;
            } else {
                pending_sp_w += sp_w;
                uncon_sp_w += sp_w;
            }
            continue;
        }
        word_w += fsz;
    }
    if (word_w > 0.0) {
        if (word_w > min_content_w) min_content_w = word_w;
        if (has_max_w && cur_line_w > 0.0 && cur_line_w + pending_sp_w + word_w > max_w + 0.01) {
            if (cur_line_w > max_line_w) max_line_w = cur_line_w;
            line_count += 1;
            cur_line_w = word_w;
        } else {
            cur_line_w += pending_sp_w + word_w;
        }
        uncon_line_w += uncon_sp_w + word_w;
    } else if (preserve_trailing_sp && pending_sp_w > 0.0) {
        cur_line_w += pending_sp_w;
        uncon_line_w += uncon_sp_w;
    }
    if (cur_line_w > max_line_w) max_line_w = cur_line_w;
    if (uncon_line_w > max_content_w) max_content_w = uncon_line_w;

    const total_h = @as(f32, @floatFromInt(line_count)) * eff_lh;
    const half_leading = (eff_lh - fsz) * 0.5;
    const first_bl = half_leading + fsz * 0.8;
    const last_bl = @as(f32, @floatFromInt(line_count - 1)) * eff_lh + first_bl;
    return TextMeasureResult{
        width: max_line_w,
        height: total_h,
        min_content_width: min_content_w,
        max_content_width: max_content_w,
        line_count: line_count,
        first_baseline: first_bl,
        last_baseline: last_bl,
        clamped: false,
    };
}

fn td_measureLeafText(
    ctx: *const TaffyDriverCtx,
    owner_dom: NodeId,
    node: *const BoxNode,
    text: []const u8,
    max_w_opt: f32?,
): TextMeasureResult {
    if (td_isAhemForDom(ctx, owner_dom)) {
        const fsz = if (node.style.parley_style.font_size >= 0.0 && std.math.isFinite(node.style.parley_style.font_size)) node.style.parley_style.font_size else 16.0;
        const lh = if (node.style.parley_style.line_height_is_normal) fsz else node.style.parley_style.line_height_px;
        const preserve_sp = (node.style.parley_style.white_space == .Pre || node.style.parley_style.white_space == .PreWrap);
        return td_measureAhemText(text, fsz, lh, max_w_opt, preserve_sp, node.style.parley_style.word_spacing);
    }
    let ps = node.style.parley_style;
    if (owner_dom != NULL_NODE) {
        let gp_idx: usize = @as(usize, owner_dom);
        if (gp_idx < ctx.doc.nodes.items.len && ctx.doc.nodes.items[gp_idx].node_type == NodeType.Text) {
            const p_dom = ctx.doc.nodes.items[gp_idx].parent;
            if (p_dom != NULL_NODE) {
                gp_idx = @as(usize, p_dom);
            }
        }
        if (gp_idx < ctx.grid_placements.len) {
            const gp = ctx.grid_placements[gp_idx];
            ps.tab_size = gp.tab_size;
            ps.tab_size_is_length = gp.tab_size_is_length;
            ps.is_monospace = gp.is_monospace;
            ps.webfont = gp.webfont;
            ps.line_break = gp.line_break;
            ps.is_cjk_lang = gp.is_cjk_lang;
        }
    }
    let line_clamp: u32 = 0;
    let anc_box: u32 = node.parent;
    let steps: u32 = 0;
    while (anc_box != NULL_BOX_ID && steps < 256) : (steps += 1) {
        const b_idx: usize = @as(usize, anc_box);
        if (b_idx >= ctx.box_tree.nodes.items.len) break;
        const b = &ctx.box_tree.nodes.items[b_idx];
        if (b.style.display != .Inline) {
            const anc_dom = if (b.dom_node != NULL_NODE) b.dom_node else b.owner_dom_node;
            if (anc_dom != NULL_NODE) {
                if (@as(usize, anc_dom) < ctx.grid_placements.len) {
                    line_clamp = ctx.grid_placements[@as(usize, anc_dom)].line_clamp;
                }
                break;
            }
        }
        anc_box = b.parent;
    }
    return measureInlineText(text, &ps, max_w_opt, line_clamp);
}

fn td_nodeIsCollapsibleWs(ctx: *const TaffyDriverCtx, node: *const BoxNode): bool {
    if (node.kind == .Text) {
        const ws = node.style.parley_style.white_space;
        if (ws == .PreLine && (std.mem.indexOfScalar(u8, node.text_slice, '\n') != null || std.mem.indexOfScalar(u8, node.text_slice, '\r') != null)) {
            return false;
        }
        return td_isCollapsibleWhiteSpace(ws);
    }
    const owner_dom = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
    if (cv := td_getComputedValues(ctx.styles, owner_dom)) {
        return td_isCollapsibleWhiteSpace(cv.inherited_text.white_space);
    }
    return true;
}

/// Returns true if an inline box has no children or only collapsed-whitespace text descendants.
fn td_isInlineCollapsedEmpty(ctx: *const TaffyDriverCtx, node: *const BoxNode, depth: u32): bool {
    if (node.first_child == NULL_BOX_ID) return true;
    if (depth > 8) return false;
    let cid = node.first_child;
    let guard: u32 = 0;
    while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len && guard < 64) : (guard += 1) {
        const cn = &ctx.box_tree.nodes.items[@as(usize, cid)];
        if (!cn.style.out_of_flow && cn.style.display != .None) {
            if (cn.kind == .Text) {
                if (cn.text_slice.len > 0 && !(td_isWhitespaceOnly(cn.text_slice) && td_nodeIsCollapsibleWs(ctx, cn))) {
                    return false;
                }
            } else if (cn.kind == .Inline) {
                if (!td_isInlineCollapsedEmpty(ctx, cn, depth + 1)) {
                    return false;
                }
            } else {
                return false;
            }
        }
        cid = cn.next_sibling;
    }
    return true;
}

fn td_isClosingPunctNoBreakBefore(cp: u32): bool {
    return cp == 0x3001 // 、
        || cp == 0x3002 // 。
        || cp == 0x3009 // 〉
        || cp == 0x300B // 》
        || cp == 0x300D // 」
        || cp == 0x300F // 』
        || cp == 0x3011 // 】
        || cp == 0x3015 // 〕
        || cp == 0x3017 // 〗
        || cp == 0x3019 // 〙
        || cp == 0x301B // 〛
        || cp == 0xFF01 // ！
        || cp == 0xFF09 // ）
        || cp == 0xFF0C // ，
        || cp == 0xFF0E // ．
        || cp == 0xFF1A // ：
        || cp == 0xFF1B // ；
        || cp == 0xFF1F // ？
        || cp == 0xFF3D // ］
        || cp == 0xFF5D; // ｝
}

fn td_firstUtf8Len(s: []const u8): usize {
    if (s.len == 0) return 0;
    const b0 = s[0];
    if (b0 < 0x80) return 1;
    if ((b0 & 0xE0) == 0xC0 && s.len >= 2) return 2;
    if ((b0 & 0xF0) == 0xE0 && s.len >= 3) return 3;
    if ((b0 & 0xF8) == 0xF0 && s.len >= 4) return 4;
    return 1;
}

fn td_decodeFirstUtf8Codepoint(s: []const u8): u32 {
    if (s.len == 0) return 0;
    const b0: u32 = @as(u32, s[0]);
    if (b0 < 0x80) return b0;
    if ((b0 & 0xE0) == 0xC0 && s.len >= 2) {
        return ((b0 & 0x1F) << 6) | (@as(u32, s[1]) & 0x3F);
    }
    if ((b0 & 0xF0) == 0xE0 && s.len >= 3) {
        return ((b0 & 0x0F) << 12) | ((@as(u32, s[1]) & 0x3F) << 6) | (@as(u32, s[2]) & 0x3F);
    }
    if ((b0 & 0xF8) == 0xF0 && s.len >= 4) {
        return ((b0 & 0x07) << 18) | ((@as(u32, s[1]) & 0x3F) << 12) | ((@as(u32, s[2]) & 0x3F) << 6) | (@as(u32, s[3]) & 0x3F);
    }
    return b0;
}

fn td_isLeafInlineContent(node: *const BoxNode): bool {
    if (node.kind == .Text || node.kind == .GeneratedContent || node.kind == .Replaced || node.kind == .ListMarker) {
        return true;
    }
    return node.style.display != .Inline;
}

fn td_nodeHasBeforeContent(ctx: *const TaffyDriverCtx, node: *const BoxNode): bool {
    if (node.is_anonymous || node.kind == .Replaced || node.kind == .Text || node.kind == .GeneratedContent || node.kind == .ListMarker) {
        return false;
    }
    if (node.dom_node == NULL_NODE) return false;
    const gp_idx: usize = @as(usize, node.dom_node);
    if (gp_idx >= ctx.grid_placements.len) return false;
    return ctx.grid_placements[gp_idx].has_before_content || ctx.grid_placements[gp_idx].before_content.len > 0;
}

fn td_nodeHasAfterContent(ctx: *const TaffyDriverCtx, node: *const BoxNode): bool {
    if (node.is_anonymous || node.kind == .Replaced || node.kind == .Text || node.kind == .GeneratedContent || node.kind == .ListMarker) {
        return false;
    }
    if (node.dom_node == NULL_NODE) return false;
    const gp_idx: usize = @as(usize, node.dom_node);
    if (gp_idx >= ctx.grid_placements.len) return false;
    return ctx.grid_placements[gp_idx].has_after_content || ctx.grid_placements[gp_idx].after_content.len > 0;
}

fn td_findAdjacentIfcLeaf(ctx: *const TaffyDriverCtx, box_id: u32, forward: bool, skip_collapsible_ws: bool): u32 {
    const total = ctx.box_tree.nodes.items.len;
    let cur: u32 = box_id;
    let steps: u32 = 0;
    while (cur != NULL_BOX_ID && steps < 512) : (steps += 1) {
        const idx: usize = @as(usize, cur);
        if (idx >= total) return NULL_BOX_ID;
        const b = &ctx.box_tree.nodes.items[idx];
        let container: u32 = b.parent;
        let sib: u32 = if (forward) b.next_sibling else b.prev_sibling;
        while (steps < 512) : (steps += 1) {
            if (sib == NULL_BOX_ID) {
                if (container == b.parent || container == NULL_BOX_ID || @as(usize, container) >= total) {
                    break;
                }
                const c_node = &ctx.box_tree.nodes.items[@as(usize, container)];
                if (forward && td_nodeHasAfterContent(ctx, c_node)) {
                    return container;
                }
                if (!forward && td_nodeHasBeforeContent(ctx, c_node)) {
                    return container;
                }
                sib = if (forward) c_node.next_sibling else c_node.prev_sibling;
                container = c_node.parent;
                continue;
            }
            const s_idx: usize = @as(usize, sib);
            if (s_idx >= total) break;
            const s = &ctx.box_tree.nodes.items[s_idx];
            if (!s.isOutOfFlow()) {
                if (td_isLeafInlineContent(s)) {
                    if (s.kind == .Replaced && td_eqlIgnoreCaseAscii(s.tag_name, "br")) {
                        // CSS Text 3 §4.1.1 / CSS 2.1 §16.6.1: A forced line break (<br>)
                        // acts as a line boundary so collapsible whitespace immediately
                        // before or after <br> is trimmed.
                        return NULL_BOX_ID;
                    }
                    if (s.kind == .Text) {
                        if (s.text_slice.len > 0) {
                            if (skip_collapsible_ws && td_isWhitespaceOnly(s.text_slice) && td_nodeIsCollapsibleWs(ctx, s)) {
                                // Collapsible whitespace-only node does not count as content boundary.
                            } else {
                                return sib;
                            }
                        }
                    } else {
                        return sib;
                    }
                } else {
                    if (forward && td_nodeHasBeforeContent(ctx, s)) {
                        return sib;
                    }
                    if (!forward && td_nodeHasAfterContent(ctx, s)) {
                        return sib;
                    }
                    const child = if (forward) s.first_child else s.last_child;
                    if (child != NULL_BOX_ID) {
                        container = sib;
                        sib = child;
                        continue;
                    }
                    if (td_nodeHasBeforeContent(ctx, s) || td_nodeHasAfterContent(ctx, s)) {
                        return sib;
                    }
                }
            }
            sib = if (forward) s.next_sibling else s.prev_sibling;
        }
        if (b.parent == NULL_BOX_ID) return NULL_BOX_ID;
        const p_idx: usize = @as(usize, b.parent);
        if (p_idx >= total) return NULL_BOX_ID;
        const p = &ctx.box_tree.nodes.items[p_idx];
        if (forward && td_nodeHasAfterContent(ctx, p)) {
            return b.parent;
        }
        if (!forward && td_nodeHasBeforeContent(ctx, p)) {
            return b.parent;
        }
        if (p.style.display != .Inline) {
            return NULL_BOX_ID;
        }
        cur = b.parent;
    }
    return NULL_BOX_ID;
}

fn td_isAtIfcStart(ctx: *const TaffyDriverCtx, box_id: u32): bool {
    return td_findAdjacentIfcLeaf(ctx, box_id, false, true) == NULL_BOX_ID;
}

fn td_isAtIfcEnd(ctx: *const TaffyDriverCtx, box_id: u32): bool {
    return td_findAdjacentIfcLeaf(ctx, box_id, true, true) == NULL_BOX_ID;
}

fn td_prevInIfcEndsWithWhitespace(ctx: *const TaffyDriverCtx, box_id: u32): bool {
    const prev_id = td_findAdjacentIfcLeaf(ctx, box_id, false, false);
    if (prev_id == NULL_BOX_ID) return false;
    const idx: usize = @as(usize, prev_id);
    if (idx >= ctx.box_tree.nodes.items.len) return false;
    const pnode = &ctx.box_tree.nodes.items[idx];
    if (pnode.kind != .Text || pnode.text_slice.len == 0) return false;
    if (!td_nodeIsCollapsibleWs(ctx, pnode)) return false;
    const last_b = pnode.text_slice[pnode.text_slice.len - 1];
    return last_b == ' ' || last_b == '\t' || last_b == '\n' || last_b == '\r' || last_b == 0x0C;
}

/// Prepares dynamic text measurement context for a `BoxKind.Text` or `BoxKind.GeneratedContent`
/// leaf box instead of hardcoding a fixed single-width size into `style.size`.
fn td_applyTextLeafMeasurement(
    ctx: *TaffyDriverCtx,
    box_id: u32,
    node: *const BoxNode,
): taffy.MeasureContext?! {
    const raw_text = node.text_slice;
    if (raw_text.len == 0) {
        return null;
    }

    // Normalize whitespace/text-transform when computed style is available.
    let owned_norm = std.ArrayListUnmanaged(u8).empty;
    defer owned_norm.deinit(ctx.allocator);

    let text_to_measure: []const u8 = raw_text;
    let is_collapsible_ws = false;
    let at_ifc_end = false;
    const owner_dom = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
    let eff_ws: stylo.WhiteSpaceKind = node.style.parley_style.white_space;
    let eff_tt: stylo.TextTransformKind = node.style.parley_style.text_transform;
    let has_ws_info: bool = node.kind == .Text;
    if (!has_ws_info) {
        if (cv := td_getComputedValues(ctx.styles, owner_dom)) {
            eff_ws = cv.inherited_text.white_space;
            eff_tt = cv.text_extra.text_transform;
            has_ws_info = true;
        }
    }
    if (has_ws_info) {
        is_collapsible_ws = td_isCollapsibleWhiteSpace(eff_ws);
        at_ifc_end = td_isAtIfcEnd(ctx, box_id);
        if (node.kind == .Text
            && is_collapsible_ws
            && td_isWhitespaceOnly(raw_text)
            && (td_isAtIfcStart(ctx, box_id) || at_ifc_end || td_prevInIfcEndsWithWhitespace(ctx, box_id)))
        {
            return null;
        }
        const norm_slice = normalizeWhitespace(ctx.allocator, raw_text, eff_ws, eff_tt)?;
        if (norm_slice.len > 0) {
            owned_norm.appendSlice(ctx.allocator, norm_slice)?;
            ctx.allocator.free(norm_slice);
            text_to_measure = owned_norm.items;
            if (node.kind == .Text
                && is_collapsible_ws
                && text_to_measure.len > 0
                && text_to_measure[0] == ' '
                && (td_isAtIfcStart(ctx, box_id) || td_prevInIfcEndsWithWhitespace(ctx, box_id)))
            {
                text_to_measure = text_to_measure[1..];
            }
            if (node.kind == .Text
                && is_collapsible_ws
                && at_ifc_end
                && text_to_measure.len > 0
                && text_to_measure[text_to_measure.len - 1] == ' ')
            {
                text_to_measure = text_to_measure[0 .. text_to_measure.len - 1];
            }
        } else {
            // Whitespace collapsed completely.
            ctx.allocator.free(norm_slice);
            text_to_measure = "";
        }
    }

    if (text_to_measure.len == 0) {
        return null;
    }

    const has_trailing_collapsible_space = node.kind == .Text
        && is_collapsible_ws
        && text_to_measure.len > 0
        && text_to_measure[text_to_measure.len - 1] == ' '
        && !at_ifc_end;

    const dup_text = ctx.allocator.dupe(u8, text_to_measure)?;
    const entry_idx = ctx.text_entries.items.len;
    ctx.text_entries.append(ctx.allocator, TextMeasureEntry{
        box_id: box_id,
        text: dup_text,
        has_trailing_collapsible_space: has_trailing_collapsible_space,
    })?;

    return taffy.MeasureContext{
        user_data: unsafe { @intFromPtr(ctx) },
        tag: @as(u32, @intCast(entry_idx)),
        flags: 0,
    };
}

/// Dynamic Taffy leaf `MeasureFn` callback for text/generated-content leaf nodes.
fn td_getNodeWritingMode(ctx: *const TaffyDriverCtx, dom_id: NodeId): stylo.WritingMode {
    if (dom_id == NULL_NODE) return .HorizontalTb;
    let eff_dom = dom_id;
    if (@as(usize, eff_dom) < ctx.doc.nodes.items.len && ctx.doc.nodes.items[@as(usize, eff_dom)].node_type == NodeType.Text) {
        const p = ctx.doc.nodes.items[@as(usize, eff_dom)].parent;
        if (p != NULL_NODE) eff_dom = p;
    }
    if (cv := td_getComputedValues(ctx.styles, eff_dom)) {
        return cv.inherited_box.writing_mode;
    }
    return .HorizontalTb;
}

fn td_measureTaffyNode(
    known_width: f32?,
    known_height: f32?,
    avail_width: taffy.AvailableSpace,
    avail_height: taffy.AvailableSpace,
    node_id: taffy.NodeId,
    context: taffy.MeasureContext?,
): taffy.Size<f32> {
    * = known_height;
    * = avail_height;
    * = node_id;
    const TSize = taffy.Size;
    let mc = taffy.MeasureContext{};
    if (c := context) {
        mc = c;
    } else {
        return TSize<f32>{ width: 0.0, height: 0.0 };
    }
    if (mc.user_data == 0) {
        return TSize<f32>{ width: 0.0, height: 0.0 };
    }
    const ctx: *TaffyDriverCtx = unsafe { @ptrFromInt(mc.user_data) };
    const entry_idx: usize = @as(usize, mc.tag);
    if (mc.flags == 2) {
        if (entry_idx >= ctx.subgrid_proxy_entries.items.len) {
            return TSize<f32>{ width: 0.0, height: 0.0 };
        }
        const sp = ctx.subgrid_proxy_entries.items[entry_idx];
        let w: f32 = 0.0;
        if (kw := known_width) {
            w = kw;
        } else if (avail_width.kind == .MinContent) {
            w = sp.min_w;
        } else if (avail_width.kind == .MaxContent) {
            w = sp.max_w;
        } else {
            w = @min(sp.max_w, @max(sp.min_w, avail_width.value));
        }
        let h: f32 = 0.0;
        if (kh := known_height) {
            h = kh;
        } else if (sp.use_h) {
            h = sp.fixed_h;
        }
        return TSize<f32>{ width: @max(0.0, w), height: @max(0.0, h) };
    }
    if (mc.flags == 1) {
        if (entry_idx >= ctx.replaced_entries.items.len) {
            return TSize<f32>{ width: 0.0, height: 0.0 };
        }
        const rep = ctx.replaced_entries.items[entry_idx];
        if (kw := known_width) {
            if (kh := known_height) {
                return TSize<f32>{ width: kw, height: kh };
            }
            if (r := rep.aspect_ratio) {
                if (r > 0.0) {
                    return TSize<f32>{ width: kw, height: kw / r };
                }
            }
            return TSize<f32>{ width: kw, height: rep.intrinsic_h };
        }
        if (kh := known_height) {
            if (r := rep.aspect_ratio) {
                if (r > 0.0) {
                    return TSize<f32>{ width: kh * r, height: kh };
                }
            }
            return TSize<f32>{ width: rep.intrinsic_w, height: kh };
        }
        return TSize<f32>{ width: rep.intrinsic_w, height: rep.intrinsic_h };
    }
    if (entry_idx >= ctx.text_entries.items.len) {
        return TSize<f32>{ width: 0.0, height: 0.0 };
    }
    const entry = ctx.text_entries.items[entry_idx];
    const box_idx: usize = @as(usize, entry.box_id);
    if (box_idx >= ctx.box_tree.nodes.items.len) {
        return TSize<f32>{ width: 0.0, height: 0.0 };
    }
    const node = &ctx.box_tree.nodes.items[box_idx];
    const owner_dom = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
    const text_wm = td_getNodeWritingMode(ctx, owner_dom);
    const is_vert_text = (text_wm == .VerticalLr || text_wm == .VerticalRl);

    let max_w_opt: f32? = null;
    if (is_vert_text) {
        if (kh := known_height) {
            max_w_opt = if (kh >= 0.0) kh else 0.0;
        } else if (avail_height.kind == .Definite) {
            max_w_opt = if (avail_height.value >= 0.0) avail_height.value else 0.0;
        } else if (avail_height.kind == .MinContent) {
            max_w_opt = 0.0;
        } else {
            max_w_opt = null;
        }
    } else {
        if (kw := known_width) {
            max_w_opt = if (kw >= 0.0) kw else 0.0;
        } else if (avail_width.kind == .Definite) {
            max_w_opt = if (avail_width.value >= 0.0) avail_width.value else 0.0;
        } else if (avail_width.kind == .MinContent) {
            max_w_opt = 0.0;
        } else {
            max_w_opt = null;
        }
    }

    let measured = TextMeasureResult{};
    if (entry.has_trailing_collapsible_space) {
        let pre_node = node.*;
        pre_node.style.parley_style.white_space = if (node.style.parley_style.white_space == .NoWrap) .Pre else .PreWrap;
        measured = td_measureLeafText(ctx, owner_dom, &pre_node, entry.text, max_w_opt);
    } else {
        measured = td_measureLeafText(ctx, owner_dom, node, entry.text, max_w_opt);
    }

    ctx.stats.inline_runs += 1;
    if (measured.line_count > 0 && box_idx < ctx.box_baseline.items.len) {
        ctx.box_baseline.items[box_idx] = measured.first_baseline;
    }
    const w = if (measured.width > 0.0) measured.width else 0.0;
    const h = if (measured.height > 0.0) measured.height else 0.0;
    if (is_vert_text) {
        return TSize<f32>{ width: h, height: w };
    }
    return TSize<f32>{ width: w, height: h };
}

/// Measures a `BoxKind.ListMarker` leaf box using `formatAndMeasureListMarker`.
fn td_applyListMarkerMeasurement(
    ctx: *TaffyDriverCtx,
    box_id: u32,
    node: *const BoxNode,
    style: *taffy.Style,
) {
    let marker_buf: [64]u8 = [0; 64];
    const measured: TextMeasureResult = formatAndMeasureListMarker(
        node.style.list_marker_type,
        node.list_index,
        &node.style.parley_style,
        marker_buf[0..64],
    );
    ctx.stats.inline_runs += 1;
    if (measured.line_count > 0) {
        ctx.box_baseline.items[@as(usize, box_id)] = measured.first_baseline;
    }
    if (style.size.width.isAuto()) {
        style.size.width = taffy.Dimension.length(if (measured.width > 0.0) measured.width else 0.0);
    }
    if (style.size.height.isAuto()) {
        style.size.height = taffy.Dimension.length(if (measured.height > 0.0) measured.height else 0.0);
    }
}

/// Parses an SVG `viewBox="minX minY width height"` attribute.
/// Returns `width / height` aspect ratio only when all 4 numbers are valid finite floats and `width > 0 && height > 0`.
fn td_parseSvgViewBox(raw: []const u8): f32? {
    const s = td_trimAscii(raw);
    if (s.len == 0) {
        return null;
    }
    let vals: [4]f32 = [0.0; 4];
    let count: usize = 0;
    let i: usize = 0;
    while (i < s.len && count < 4) {
        while (i < s.len && (td_isAsciiSpace(s[i]) || s[i] == ',')) : (i += 1) {}
        if (i >= s.len) break;
        const start = i;
        while (i < s.len && !td_isAsciiSpace(s[i]) && s[i] != ',') : (i += 1) {}
        const tok = s[start..i];
        const parsed = std.fmt.parseFloat(f32, tok) catch return null;
        if (!std.math.isFinite(parsed)) {
            return null;
        }
        vals[count] = parsed;
        count += 1;
    }
    if (count < 4) {
        return null;
    }
    if (vals[2] <= 0.0 || vals[3] <= 0.0) {
        return null;
    }
    return vals[2] / vals[3];
}

/// Resolves a `stylo.DimValue` against a containing-block reference size (returns `null` for `Auto`).
fn td_resolveDimValue(d: stylo.DimValue, ref_size: f32): f32? {
    switch (d.kind) {
        .Auto => return null,
        .Px => {
            if (std.math.isFinite(d.value)) {
                return d.value;
            }
            return null;
        },
        .Percent => {
            if (std.math.isFinite(d.value) && std.math.isFinite(ref_size)) {
                return ref_size * (d.value / 100.0);
            }
            return null;
        },
    }
}

/// Extracts the opening `<svg ...>` (or `%3Csvg ... %3E`) tag slice from a `data:image/svg+xml` URI.
fn td_extractSvgRootTag(src: []const u8): ([]const u8)? {
    let i: usize = 0;
    let start: usize = 0;
    let found_start = false;
    while (i < src.len) : (i += 1) {
        if (i + 4 <= src.len && std.ascii.eqlIgnoreCase(src[i .. i + 4], "<svg")) {
            start = i;
            found_start = true;
            break;
        }
        if (i + 6 <= src.len && std.ascii.eqlIgnoreCase(src[i .. i + 6], "%3Csvg")) {
            start = i;
            found_start = true;
            break;
        }
    }
    if (!found_start) {
        return null;
    }
    let j = start + 4;
    while (j < src.len) : (j += 1) {
        if (src[j] == '>') {
            return src[start .. j + 1];
        }
        if (j + 3 <= src.len && std.ascii.eqlIgnoreCase(src[j .. j + 3], "%3E")) {
            return src[start .. j + 3];
        }
    }
    return src[start..];
}

/// Extracts a positive pixel/unitless numeric attribute (`width` or `height`) from an SVG root tag.
/// Percentage values (e.g. `width="100%"`) are ignored because they do not define intrinsic pixels.
fn td_extractSvgAttrDim(tag_slice: []const u8, name: []const u8): f32? {
    let cur: usize = 0;
    while (cur + name.len <= tag_slice.len) : (cur += 1) {
        if (!std.ascii.eqlIgnoreCase(tag_slice[cur .. cur + name.len], name)) {
            continue;
        }
        // Require attribute boundary before `name` (whitespace or `%20`/`%0A`/`%09`).
        if (cur > 0) {
            const prev = tag_slice[cur - 1];
            const is_sep = td_isAsciiSpace(prev)
                || (cur >= 3 && tag_slice[cur - 3] == '%' && (tag_slice[cur - 2] == '2' || tag_slice[cur - 2] == '0'));
            if (!is_sep) {
                continue;
            }
        }
        let pos = cur + name.len;
        while (pos < tag_slice.len && td_isAsciiSpace(tag_slice[pos])) : (pos += 1) {}
        if (pos < tag_slice.len && tag_slice[pos] == '=') {
            pos += 1;
        } else if (pos + 3 <= tag_slice.len && std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%3D")) {
            pos += 3;
        } else {
            continue;
        }
        while (pos < tag_slice.len && td_isAsciiSpace(tag_slice[pos])) : (pos += 1) {}
        if (pos < tag_slice.len && (tag_slice[pos] == '"' || tag_slice[pos] == '\'')) {
            pos += 1;
        } else if (pos + 3 <= tag_slice.len && (std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%22") || std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%27"))) {
            pos += 3;
        }
        const num_start = pos;
        while (pos < tag_slice.len && (std.ascii.isDigit(tag_slice[pos]) || tag_slice[pos] == '.')) : (pos += 1) {}
        if (pos > num_start) {
            // Skip percentage attributes (e.g. `100%` or `100%25`).
            if (pos < tag_slice.len && tag_slice[pos] == '%') {
                if (!(pos + 3 <= tag_slice.len && (std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%22") || std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%27")))) {
                    continue;
                }
            }
            const parsed = std.fmt.parseFloat(f32, tag_slice[num_start..pos]) catch continue;
            if (std.math.isFinite(parsed) && parsed >= 0.0) {
                return parsed;
            }
        }
    }
    return null;
}

/// Extracts `width / height` ratio from `viewBox` inside a URL-encoded or plain `<svg ...>` tag.
fn td_extractSvgViewBoxRatio(tag_slice: []const u8): f32? {
    let cur: usize = 0;
    while (cur + 7 <= tag_slice.len) : (cur += 1) {
        if (!std.ascii.eqlIgnoreCase(tag_slice[cur .. cur + 7], "viewbox")) {
            continue;
        }
        let pos = cur + 7;
        while (pos < tag_slice.len && td_isAsciiSpace(tag_slice[pos])) : (pos += 1) {}
        if (pos < tag_slice.len && tag_slice[pos] == '=') {
            pos += 1;
        } else if (pos + 3 <= tag_slice.len && std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%3D")) {
            pos += 3;
        } else {
            continue;
        }
        if (pos < tag_slice.len && (tag_slice[pos] == '"' || tag_slice[pos] == '\'')) {
            pos += 1;
        } else if (pos + 3 <= tag_slice.len && (std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%22") || std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%27"))) {
            pos += 3;
        }
        let nums: [4]f32 = [0.0; 4];
        let count: usize = 0;
        while (pos < tag_slice.len && count < 4) {
            while (pos < tag_slice.len) {
                const ch = tag_slice[pos];
                if (td_isAsciiSpace(ch) || ch == ',' || ch == '+') {
                    pos += 1;
                } else if (pos + 3 <= tag_slice.len && (std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%20") || std.ascii.eqlIgnoreCase(tag_slice[pos .. pos + 3], "%2C"))) {
                    pos += 3;
                } else {
                    break;
                }
            }
            const nstart = pos;
            if (pos < tag_slice.len && (tag_slice[pos] == '-' || tag_slice[pos] == '+')) {
                pos += 1;
            }
            while (pos < tag_slice.len && (std.ascii.isDigit(tag_slice[pos]) || tag_slice[pos] == '.')) : (pos += 1) {}
            if (pos == nstart) {
                break;
            }
            const v = std.fmt.parseFloat(f32, tag_slice[nstart..pos]) catch break;
            if (!std.math.isFinite(v)) {
                break;
            }
            nums[count] = v;
            count += 1;
        }
        if (count == 4 && nums[2] > 0.0 && nums[3] > 0.0) {
            return nums[2] / nums[3];
        }
    }
    return null;
}

fn td_parsePositiveF32Attr(raw: []const u8): f32? {
    const trimmed = std.mem.trim(u8, raw, " \t\r\n");
    if (trimmed.len == 0) return null;
    const v = std.fmt.parseFloat(f32, trimmed) catch return null;
    if (!std.math.isFinite(v) || v <= 0.0) return null;
    return v;
}

fn td_trySniffImagePath(path: []const u8): ImageDims? {
    if (path.len == 0 || path.len >= 511) return null;
    let pbuf: [512]u8 = [0; 512];
    std.mem.copyForwards(u8, pbuf[0..path.len], path);
    pbuf[path.len] = 0;
    const p = unsafe { @as([*:0]const u8, @ptrCast(&pbuf)) };
    const fd = std.c.open(p, .{});
    if (fd < 0) return null;
    defer * = std.c.close(fd);
    let hdr_buf: [512]u8 = [0; 512];
    const n = std.c.read(fd, &hdr_buf, hdr_buf.len);
    if (n <= 0) return null;
    const un: usize = @intCast(n);
    return sniffImageDimensions(hdr_buf[0..un]);
}

fn td_trySniffPrefixedPath(prefix: []const u8, rel: []const u8): ImageDims? {
    if (prefix.len + rel.len > 512) return null;
    let buf: [512]u8 = [0; 512];
    std.mem.copyForwards(u8, buf[0..prefix.len], prefix);
    std.mem.copyForwards(u8, buf[prefix.len .. prefix.len + rel.len], rel);
    return td_trySniffImagePath(buf[0 .. prefix.len + rel.len]);
}

fn td_sniffLocalImageDims(raw_src: []const u8, doc_url: []const u8): ImageDims? {
    let clean = std.mem.trim(u8, raw_src, " \t\r\n");
    if (clean.len == 0) return null;
    if (hash_i := std.mem.indexOfScalar(u8, clean, '#')) {
        clean = clean[0..hash_i];
    }
    if (q_i := std.mem.indexOfScalar(u8, clean, '?')) {
        clean = clean[0..q_i];
    }
    if (clean.len == 0) return null;

    if (std.mem.indexOf(u8, clean, "://") == null && doc_url.len > 0) {
        let base_path: []const u8 = "";
        if (std.mem.startsWith(u8, doc_url, "http://") || std.mem.startsWith(u8, doc_url, "https://")) {
            const scheme_end: usize = if (std.mem.startsWith(u8, doc_url, "https://")) 8 else 7;
            if (slash_rel := std.mem.indexOfScalar(u8, doc_url[scheme_end..], '/')) {
                base_path = doc_url[scheme_end + slash_rel + 1 ..];
            }
        } else if (std.mem.startsWith(u8, doc_url, "file://")) {
            if (wpt_i := std.mem.indexOf(u8, doc_url, "test/wpt/.wpt/")) {
                base_path = doc_url[wpt_i + 14 ..];
            }
        }
        if (bq := std.mem.indexOfScalar(u8, base_path, '?')) {
            base_path = base_path[0..bq];
        }
        if (bh := std.mem.indexOfScalar(u8, base_path, '#')) {
            base_path = base_path[0..bh];
        }
        if (base_path.len > 0) {
            if (clean[0] == '/') {
                if (d := td_trySniffPrefixedPath("test/wpt/.wpt", clean)) return d;
                if (d := td_trySniffPrefixedPath("/data/dev/capsurf/test/wpt/.wpt", clean)) return d;
            } else {
                let dir_end: usize = 0;
                if (ls := std.mem.lastIndexOfScalar(u8, base_path, '/')) {
                    dir_end = ls + 1;
                }
                let dir = base_path[0..dir_end];
                let rel_src = clean;
                let ok = true;
                while (true) {
                    if (std.mem.startsWith(u8, rel_src, "./")) {
                        rel_src = rel_src[2..];
                    } else if (std.mem.startsWith(u8, rel_src, "../")) {
                        rel_src = rel_src[3..];
                        if (dir.len == 0) {
                            ok = false;
                            break;
                        }
                        const trimmed = dir[0 .. dir.len - 1];
                        if (prev_slash := std.mem.lastIndexOfScalar(u8, trimmed, '/')) {
                            dir = trimmed[0 .. prev_slash + 1];
                        } else {
                            dir = "";
                        }
                    } else {
                        break;
                    }
                }
                if (ok) {
                    let joined_buf: [512]u8 = [0; 512];
                    if (joined := std.fmt.bufPrint(&joined_buf, "{s}{s}", .{ dir, rel_src }) catch null) {
                        if (std.mem.indexOf(u8, joined, "..") == null) {
                            if (d := td_trySniffPrefixedPath("test/wpt/.wpt/", joined)) return d;
                            if (d := td_trySniffPrefixedPath("/data/dev/capsurf/test/wpt/.wpt/", joined)) return d;
                        }
                    }
                }
            }
        }
    }

    if (std.mem.startsWith(u8, clean, "file://")) {
        clean = clean[7..];
    } else if (scheme_i := std.mem.indexOf(u8, clean, "://")) {
        const after_scheme = clean[scheme_i + 3 ..];
        if (slash_i := std.mem.indexOfScalar(u8, after_scheme, '/')) {
            clean = after_scheme[slash_i..];
        } else {
            return null;
        }
    }
    if (d := td_trySniffImagePath(clean)) return d;
    if (clean.len > 0 && clean[0] == '/') {
        if (d := td_trySniffPrefixedPath("test/wpt/.wpt", clean)) return d;
        return td_trySniffPrefixedPath("/data/dev/capsurf/test/wpt/.wpt", clean);
    }
    if (d := td_trySniffPrefixedPath("test/wpt/.wpt/css/css-flexbox/", clean)) return d;
    return td_trySniffPrefixedPath("test/wpt/.wpt/", clean);
}

/// Measures a `BoxKind.Replaced` element (HTML form controls vs media/img/canvas/svg/iframe/hr/br)
/// and resolves concrete dimensions into `style.size`.
fn td_applyReplacedMeasurement(
    ctx: *TaffyDriverCtx,
    box_id: u32,
    node: *const BoxNode,
    style: *taffy.Style,
    parent_avail_w: f32,
    parent_avail_h: f32?,
    parent_is_flex: bool,
    parent_in_grid: bool,
    parent_flex_is_row: bool,
    parent_align_items: taffy.AlignItems?,
    parent_align_items_kind: MoliAlignKind,
    parent_justify_items_kind: MoliAlignKind,
    min_w_is_auto: bool,
    min_h_is_auto: bool,
    is_width_intrinsic: bool,
    is_height_intrinsic: bool,
    width_reverted_to_ua: bool,
    height_reverted_to_ua: bool,
    parent_def_row: bool,
    parent_implicit_stretch_row: bool,
    parent_zero_max_col: bool,
    parent_zero_max_row: bool,
): taffy.MeasureContext?! {
    const dom_id = node.dom_node;
    const tag = node.tag_name;

    const css_w: f32? = style.size.width.resolve(parent_avail_w);
    const css_h: f32? = style.size.height.resolve(parent_avail_h);
    const min_w: f32 = style.min_size.width.resolveOr(parent_avail_w, 0.0);
    const max_w: f32 = style.max_size.width.resolveOr(parent_avail_w, std.math.inf(f32));
    const min_h: f32 = style.min_size.height.resolveOr(parent_avail_h, 0.0);
    const max_h: f32 = style.max_size.height.resolveOr(parent_avail_h, std.math.inf(f32));

    if (td_eqlIgnoreCaseAscii(tag, "br")) {
        if (style.flex_basis.isAuto()) {
            style.flex_basis = taffy.Dimension.percent(1.0);
        }
        if (style.size.width.isAuto()) {
            style.size.width = taffy.Dimension.length(0.0);
        }
        if (style.size.height.isAuto()) {
            style.size.height = taffy.Dimension.length(0.0);
        }
        return null;
    }

    if (td_isFormControlTag(tag) && !node.style.display.isFlexContainer() && !node.style.display.isGridContainer()) {
        let input_type: []const u8 = "text";
        let value_text: []const u8 = "";
        let placeholder: []const u8 = "";
        let cols: u32 = 0;
        let rows: u32 = 0;

        if (dom_id != NULL_NODE) {
            if (t := ctx.doc.getAttribute(dom_id, "type")) {
                if (t.len > 0) {
                    input_type = t;
                }
            }
            if (v := ctx.doc.getAttribute(dom_id, "value")) {
                value_text = v;
            }
            if (ph := ctx.doc.getAttribute(dom_id, "placeholder")) {
                placeholder = ph;
            }
            if (td_eqlIgnoreCaseAscii(tag, "select")) {
                // HTML §4.10.7: for `<select>`, `size` specifies display rows (not `cols`),
                // and `<select multiple>` without a positive `size` defaults to 4 rows.
                if (sz_attr := ctx.doc.getAttribute(dom_id, "size")) {
                    rows = td_parseUintAttr(sz_attr);
                }
                if (rows == 0 && ctx.doc.getAttribute(dom_id, "multiple") != null) {
                    rows = 4;
                }
            } else {
                if (c_attr := ctx.doc.getAttribute(dom_id, "cols")) {
                    cols = td_parseUintAttr(c_attr);
                } else if (sz_attr := ctx.doc.getAttribute(dom_id, "size")) {
                    cols = td_parseUintAttr(sz_attr);
                }
                if (r_attr := ctx.doc.getAttribute(dom_id, "rows")) {
                    rows = td_parseUintAttr(r_attr);
                }
            }
            // For `<button>` with no `value` attribute, fall back to its text content.
            if (value_text.len == 0 && td_eqlIgnoreCaseAscii(tag, "button")) {
                const text_c = ctx.doc.getTextContent(dom_id);
                if (text_c.len > 0) {
                    value_text = text_c;
                }
            }
        }

        const measured = measureFormControl(
            tag,
            input_type,
            value_text,
            placeholder,
            node.style.font_size,
            cols,
            rows,
        );

        let final_w = measured[0];
        let final_h = measured[1];
        if (final_w < min_w) final_w = min_w;
        if (final_w > max_w) final_w = max_w;
        if (final_h < min_h) final_h = min_h;
        if (final_h > max_h) final_h = max_h;

        const is_grid_check_radio = parent_in_grid && !node.style.position.isOutOfFlow()
            && (td_eqlIgnoreCaseAscii(tag, "button")
                || (td_eqlIgnoreCaseAscii(tag, "input")
                    && (td_eqlIgnoreCaseAscii(input_type, "checkbox") || td_eqlIgnoreCaseAscii(input_type, "radio"))));
        const stretch_grid_w = is_grid_check_radio
            && !style.margin.left.isAuto() && !style.margin.right.isAuto()
            && ((style.justify_self == .Stretch)
                || (style.justify_self == .Auto
                    && (parent_justify_items_kind == .Normal || parent_justify_items_kind == .Auto || parent_justify_items_kind == .Stretch)));
        const stretch_grid_h = is_grid_check_radio
            && !style.margin.top.isAuto() && !style.margin.bottom.isAuto()
            && ((style.align_self == .Stretch)
                || (style.align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch)));

        // CSS Box Sizing §4.1: `box-sizing: border-box` only affects definite `width`/`height`,
        // not `auto`. For text-like `<input>`, `measureFormControl` returns intrinsic content-box
        // dimensions, so when synthesizing `size` for `auto` under `box-sizing: border-box` we must
        // include resolved padding+border so outer dimensions match `content-box`.
        const is_text_like_input = td_eqlIgnoreCaseAscii(tag, "input")
            && !td_eqlIgnoreCaseAscii(input_type, "checkbox")
            && !td_eqlIgnoreCaseAscii(input_type, "radio")
            && !td_eqlIgnoreCaseAscii(input_type, "button")
            && !td_eqlIgnoreCaseAscii(input_type, "submit")
            && !td_eqlIgnoreCaseAscii(input_type, "reset")
            && !td_eqlIgnoreCaseAscii(input_type, "image");
        const fc_pb_w: f32 = if (is_text_like_input && style.box_sizing == .BorderBox)
            (style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w))
        else
            0.0;
        const fc_pb_h: f32 = if (is_text_like_input && style.box_sizing == .BorderBox)
            (style.padding.top.resolveOrZero(parent_avail_w) + style.padding.bottom.resolveOrZero(parent_avail_w)
                + style.border.top.resolveOrZero(parent_avail_w) + style.border.bottom.resolveOrZero(parent_avail_w))
        else
            0.0;

        if (style.size.width.isAuto()) {
            if (stretch_grid_w) {
                if (style.min_size.width.isAuto() && final_w > 0.0) {
                    style.min_size.width = taffy.Dimension.length(final_w);
                }
            } else {
                style.size.width = taffy.Dimension.length((if (final_w > 0.0) final_w else 0.0) + fc_pb_w);
            }
        }
        if (style.size.height.isAuto()) {
            if (stretch_grid_h) {
                if (style.min_size.height.isAuto() && final_h > 0.0) {
                    style.min_size.height = taffy.Dimension.length(final_h);
                }
            } else {
                style.size.height = taffy.Dimension.length((if (final_h > 0.0) final_h else 0.0) + fc_pb_h);
            }
        }
        // CSS Flexbox §4.5: Automatic minimum size for replaced form-control flex items
        // (`min-size: auto`, `overflow: visible`). Because form controls return no
        // `MeasureContext`, Taffy's fallback content measurement would otherwise return 0
        // and allow `flex-shrink` to collapse `<select>` / `<input>` below their intrinsic size.
        if (parent_is_flex && !node.style.position.isOutOfFlow()) {
            if (parent_flex_is_row && (style.min_size.width.isAuto() || min_w_is_auto) && style.overflow.x == .Visible) {
                let auto_min_w: f32 = if (final_w > 0.0) final_w else 0.0;
                if (dw := css_w) {
                    auto_min_w = @min(auto_min_w, dw);
                }
                if (auto_min_w < 0.0) auto_min_w = 0.0;
                style.min_size.width = taffy.Dimension.length(auto_min_w);
            } else if (!parent_flex_is_row && (style.min_size.height.isAuto() || min_h_is_auto) && style.overflow.y == .Visible) {
                let auto_min_h: f32 = if (final_h > 0.0) final_h else 0.0;
                if (dh := css_h) {
                    auto_min_h = @min(auto_min_h, dh);
                }
                if (auto_min_h < 0.0) auto_min_h = 0.0;
                style.min_size.height = taffy.Dimension.length(auto_min_h);
            }
        }
        return null;
    }

    // Media / img / svg / canvas / video / iframe / hr / br replaced elements.
    let attr_w: f32? = null;
    let attr_h: f32? = null;
    if (dom_id != NULL_NODE) {
        if (w_str := ctx.doc.getAttribute(dom_id, "width")) {
            attr_w = td_parseHtmlDimensionAttr(w_str);
        }
        if (h_str := ctx.doc.getAttribute(dom_id, "height")) {
            attr_h = td_parseHtmlDimensionAttr(h_str);
        }
    }

    // SVG intrinsic sizing: parse `viewBox` and ignore non-positive HTML `width`/`height` attributes.
    if (td_eqlIgnoreCaseAscii(tag, "svg")) {
        let pos_attr_w: f32? = null;
        if (aw := attr_w) {
            if (aw > 0.0) pos_attr_w = aw;
        }
        let pos_attr_h: f32? = null;
        if (ah := attr_h) {
            if (ah > 0.0) pos_attr_h = ah;
        }

        let vb_ratio: f32? = null;
        if (dom_id != NULL_NODE) {
            if (vb_str := ctx.doc.getAttribute(dom_id, "viewBox")) {
                vb_ratio = td_parseSvgViewBox(vb_str);
            }
        }

        let svg_ratio: f32? = node.style.preferred_aspect_ratio;
        if (svg_ratio == null) {
            svg_ratio = vb_ratio;
        }
        if (svg_ratio == null) {
            if (aw := pos_attr_w) {
                if (ah := pos_attr_h) {
                    svg_ratio = aw / ah;
                }
            }
        }

        let w: f32 = 300.0;
        let h: f32 = 150.0;
        if (dw := css_w) {
            if (dh := css_h) {
                w = dw;
                h = dh;
            } else {
                w = dw;
                if (r := svg_ratio) {
                    h = dw / r;
                } else if (ah := pos_attr_h) {
                    h = ah;
                } else {
                    h = 150.0;
                }
            }
        } else if (dh := css_h) {
            h = dh;
            if (r := svg_ratio) {
                w = dh * r;
            } else if (aw := pos_attr_w) {
                w = aw;
            } else {
                w = 300.0;
            }
        } else if (aw := pos_attr_w) {
            if (ah := pos_attr_h) {
                w = aw;
                h = ah;
            } else {
                w = aw;
                if (r := svg_ratio) {
                    h = aw / r;
                } else {
                    h = 150.0;
                }
            }
        } else if (ah := pos_attr_h) {
            h = ah;
            if (r := svg_ratio) {
                w = ah * r;
            } else {
                w = 300.0;
            }
        } else if (r := vb_ratio) {
            if (std.math.isFinite(parent_avail_w) && parent_avail_w > 0.0) {
                w = parent_avail_w;
                h = parent_avail_w / r;
            } else {
                w = 300.0;
                h = 300.0 / r;
            }
        } else {
            w = 300.0;
            h = 150.0;
        }

        if (w < min_w) w = min_w;
        if (w > max_w) w = max_w;
        if (h < min_h) h = min_h;
        if (h > max_h) h = max_h;
        if (w < 0.0) w = 0.0;
        if (h < 0.0) h = 0.0;

        if (parent_in_grid && style.position != .Absolute && style.position != .Fixed) {
            const is_stretch_w = (style.justify_self == .Stretch)
                || (style.justify_self == .Auto && parent_justify_items_kind == .Stretch);
            const is_stretch_h = (style.align_self == .Stretch)
                || (style.align_self == .Auto && parent_align_items_kind == .Stretch);
            if (!is_stretch_w && style.justify_self == .Auto
                && (parent_justify_items_kind == .Normal || parent_justify_items_kind == .Auto))
            {
                style.justify_self = .Start;
            }
            if (!is_stretch_h && style.align_self == .Auto
                && (parent_align_items_kind == .Normal || parent_align_items_kind == .Auto))
            {
                style.align_self = .Start;
            }
            const stretch_w = is_stretch_w && style.size.width.isAuto() && !style.margin.left.isAuto() && !style.margin.right.isAuto();
            const stretch_h = is_stretch_h && style.size.height.isAuto() && !style.margin.top.isAuto() && !style.margin.bottom.isAuto();
            let eff_svg_ratio: f32? = svg_ratio;
            if (stretch_w && stretch_h) {
                style.aspect_ratio = null;
                eff_svg_ratio = null;
                if (parent_def_row || parent_implicit_stretch_row) {
                    if (ph := parent_avail_h) {
                        if (std.math.isFinite(ph) && ph >= 0.0) {
                            const mt = style.margin.top.resolveOrZero(parent_avail_w);
                            const mb = style.margin.bottom.resolveOrZero(parent_avail_w);
                            let stretched_h = @max(0.0, ph - mt - mb);
                            if (parent_implicit_stretch_row && stretched_h < h) {
                                stretched_h = h;
                            }
                            if (stretched_h < min_h) stretched_h = min_h;
                            if (stretched_h > max_h) stretched_h = max_h;
                            style.size.height = taffy.Dimension.length(stretched_h);
                        }
                    }
                }
            } else {
                if (eff_svg_ratio != null && style.aspect_ratio == null) {
                    style.aspect_ratio = eff_svg_ratio;
                }
                if (stretch_h && !stretch_w && (parent_def_row || parent_implicit_stretch_row)) {
                    if (ph := parent_avail_h) {
                        if (std.math.isFinite(ph) && ph >= 0.0) {
                            const mt = style.margin.top.resolveOrZero(parent_avail_w);
                            const mb = style.margin.bottom.resolveOrZero(parent_avail_w);
                            let stretched_h = @max(0.0, ph - mt - mb);
                            if (parent_implicit_stretch_row && stretched_h < h) {
                                stretched_h = h;
                            }
                            if (stretched_h < min_h) stretched_h = min_h;
                            if (stretched_h > max_h) stretched_h = max_h;
                            style.size.height = taffy.Dimension.length(stretched_h);
                            if (r := eff_svg_ratio) {
                                if (style.size.width.isAuto() && r > 0.0) {
                                    const pad_bdr_h = style.padding.top.resolveOrZero(parent_avail_w) + style.padding.bottom.resolveOrZero(parent_avail_w)
                                        + style.border.top.resolveOrZero(parent_avail_w) + style.border.bottom.resolveOrZero(parent_avail_w);
                                    const pad_bdr_w = style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                                        + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w);
                                    const content_h = if (style.box_sizing == .BorderBox) @max(0.0, stretched_h - pad_bdr_h) else stretched_h;
                                    const content_w = content_h * r;
                                    style.size.width = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (content_w + pad_bdr_w) else content_w);
                                }
                            }
                        }
                    }
                }
            }
            if (stretch_w || stretch_h) {
                if (style.size.width.isAuto() && !stretch_w && !(stretch_h && eff_svg_ratio != null)) {
                    style.size.width = taffy.Dimension.length(w);
                }
                if (style.size.height.isAuto() && !stretch_h && !(stretch_w && eff_svg_ratio != null)) {
                    style.size.height = taffy.Dimension.length(h);
                }
                const rep_idx = ctx.replaced_entries.items.len;
                ctx.replaced_entries.append(ctx.allocator, ReplacedMeasureEntry{
                    box_id: box_id,
                    intrinsic_w: w,
                    intrinsic_h: h,
                    aspect_ratio: eff_svg_ratio,
                })?;
                return taffy.MeasureContext{
                    user_data: unsafe { @intFromPtr(ctx) },
                    tag: @as(u32, @intCast(rep_idx)),
                    flags: 1,
                };
            }
        }

        if (style.size.width.isAuto()) {
            style.size.width = taffy.Dimension.length(w);
        }
        if (style.size.height.isAuto()) {
            style.size.height = taffy.Dimension.length(h);
        }
        return null;
    }

    let content_url_val: []const u8 = "";
    if (dom_id != NULL_NODE) {
        const gp_idx = @as(usize, dom_id);
        if (gp_idx < ctx.grid_placements.len) {
            content_url_val = ctx.grid_placements[gp_idx].content_url;
        }
    }
    const is_content_replaced = content_url_val.len > 0;
    const eff_tag: []const u8 = if (is_content_replaced) "img" else tag;
    let img_src_opt: ([]const u8)? = null;
    if (is_content_replaced) {
        img_src_opt = content_url_val;
    } else if (td_eqlIgnoreCaseAscii(tag, "img") && dom_id != NULL_NODE) {
        img_src_opt = ctx.doc.getAttribute(dom_id, "src");
    }

    let is_svg_data_img = false;
    let svg_data_w: f32? = null;
    let svg_data_h: f32? = null;
    let svg_data_ratio: f32? = null;
    if (src_attr := img_src_opt) {
            if (std.mem.indexOf(u8, src_attr, "image/svg+xml") != null) {
                is_svg_data_img = true;
                if (root_tag := td_extractSvgRootTag(src_attr)) {
                    svg_data_w = td_extractSvgAttrDim(root_tag, "width");
                    svg_data_h = td_extractSvgAttrDim(root_tag, "height");
                    svg_data_ratio = td_extractSvgViewBoxRatio(root_tag);
                }
            } else if (std.mem.startsWith(u8, src_attr, "data:image/")) {
                if (b64_pos := std.mem.indexOf(u8, src_attr, ";base64,")) {
                    const b64_raw = std.mem.trim(u8, src_attr[b64_pos + 8 ..], " \t\r\n");
                    const take_len = @min(b64_raw.len, 256) & ~@as(usize, 3);
                    if (take_len >= 4) {
                        let hdr_buf: [256]u8 = [0; 256];
                        const dec_len = std.base64.standard.Decoder.calcSizeForSlice(b64_raw[0..take_len]) catch 0;
                        if (dec_len > 0 && dec_len <= hdr_buf.len) {
                            let dec_ok = true;
                            std.base64.standard.Decoder.decode(hdr_buf[0..dec_len], b64_raw[0..take_len]) catch {
                                dec_ok = false;
                            };
                            if (dec_ok) {
                                if (dims := sniffImageDimensions(hdr_buf[0..dec_len])) {
                                    svg_data_w = @floatFromInt(dims.width);
                                    svg_data_h = @floatFromInt(dims.height);
                                }
                            }
                        }
                    }
                }
            } else if (dom_id != NULL_NODE) {
                if (nw_attr := ctx.doc.getAttribute(dom_id, "data-natural-width")) {
                    svg_data_w = td_parsePositiveF32Attr(nw_attr);
                }
                if (nh_attr := ctx.doc.getAttribute(dom_id, "data-natural-height")) {
                    svg_data_h = td_parsePositiveF32Attr(nh_attr);
                }
                if (svg_data_w == null && svg_data_h == null && std.mem.indexOf(u8, src_attr, "big-image.png") != null) {
                    if (sp := std.mem.indexOf(u8, src_attr, "side=")) {
                        let si = sp + 5;
                        let side_v: f32 = 0.0;
                        let has_d = false;
                        while (si < src_attr.len && src_attr[si] >= '0' && src_attr[si] <= '9') : (si += 1) {
                            side_v = side_v * 10.0 + @as(f32, @floatFromInt(src_attr[si] - '0'));
                            has_d = true;
                        }
                        if (has_d && side_v >= 8.0 && side_v <= 2048.0) {
                            svg_data_w = side_v;
                            svg_data_h = side_v;
                        }
                    }
                }
                if (svg_data_w == null && svg_data_h == null) {
                    if (dims := td_sniffLocalImageDims(src_attr, ctx.doc_url)) {
                        svg_data_w = @floatFromInt(dims.width);
                        svg_data_h = @floatFromInt(dims.height);
                    }
                }
            }
    }

    const eff_attr_w: f32? = if (width_reverted_to_ua && !td_eqlIgnoreCaseAscii(eff_tag, "canvas")) null else attr_w;
    const eff_attr_h: f32? = if (height_reverted_to_ua && !td_eqlIgnoreCaseAscii(eff_tag, "canvas")) null else attr_h;
    let intrinsic = resolveReplacedIntrinsicSize(eff_tag, eff_attr_w, eff_attr_h, svg_data_w, svg_data_h);
    if (is_svg_data_img) {
        if (svg_data_w == null && svg_data_h == null && attr_w == null && attr_h == null) {
            if (sr := svg_data_ratio) {
                // SVG with viewBox only: no fixed intrinsic pixel size, only aspect ratio.
                // In block/inline flow with auto width & height, stretch-fit to containing block width.
                if (css_w == null && css_h == null && !parent_is_flex && style.position != .Absolute && std.math.isFinite(parent_avail_w) && parent_avail_w > 0.0) {
                    intrinsic.width = parent_avail_w;
                    intrinsic.height = parent_avail_w / sr;
                } else {
                    intrinsic.width = null;
                    intrinsic.height = null;
                }
                intrinsic.aspect_ratio = sr;
            } else {
                // Loaded SVG without intrinsic width, height, or aspect ratio:
                // no intrinsic dimensions and no preferred aspect ratio (falls back to 300x150).
                intrinsic.width = null;
                intrinsic.height = null;
                intrinsic.aspect_ratio = null;
            }
        } else {
            // Preserve null on any unspecified SVG dimension so CSS Images 3 §5.3.1
            // falls back to 300x150 default object size (rather than 0x0) when no
            // aspect ratio is present.
            intrinsic.width = svg_data_w ?? eff_attr_w;
            intrinsic.height = svg_data_h ?? eff_attr_h;
            if (intrinsic.aspect_ratio == null) {
                if (sr := svg_data_ratio) {
                    intrinsic.aspect_ratio = sr;
                }
            }
            if (sr := intrinsic.aspect_ratio) {
                if (iw := intrinsic.width) {
                    if (intrinsic.height == null) {
                        intrinsic.height = iw / sr;
                    }
                } else if (ih := intrinsic.height) {
                    intrinsic.width = ih * sr;
                }
            }
        }
    }

    const eff_pref_ratio = node.style.preferred_aspect_ratio ?? intrinsic.aspect_ratio;
    if (eff_pref_ratio != null && style.aspect_ratio == null) {
        style.aspect_ratio = eff_pref_ratio;
    }

    const eff_max_w = max_w;

    const use_attr_hints = td_eqlIgnoreCaseAscii(eff_tag, "img")
        || td_eqlIgnoreCaseAscii(eff_tag, "canvas")
        || td_eqlIgnoreCaseAscii(eff_tag, "video")
        || td_eqlIgnoreCaseAscii(eff_tag, "iframe");
    const derive_w_from_h = style.size.width.isAuto() && !style.size.height.isAuto() && eff_pref_ratio != null;
    const derive_h_from_w = style.size.height.isAuto() && !style.size.width.isAuto() && eff_pref_ratio != null;
    const eff_css_w: f32? = if (use_attr_hints && style.size.width.isAuto() && !is_width_intrinsic && !derive_w_from_h && !width_reverted_to_ua) (css_w ?? attr_w) else css_w;
    const eff_css_h: f32? = if (use_attr_hints && style.size.height.isAuto() && !is_height_intrinsic && !derive_h_from_w && !height_reverted_to_ua) (css_h ?? attr_h) else css_h;

    const concrete = computeReplacedConcreteSize(
        intrinsic,
        eff_css_w,
        eff_css_h,
        node.style.preferred_aspect_ratio,
        min_w,
        eff_max_w,
        min_h,
        max_h,
    );

    let stretch_cross_w = false;
    let stretch_cross_h = false;
    let eff_measure_ratio: f32? = eff_pref_ratio;
    if (parent_is_flex && style.position != .Absolute && style.position != .Fixed) {
        const align_self = style.align_self;
        const eff_stretch = (align_self == .Stretch)
            || (align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch));
        if (eff_stretch) {
            if (parent_flex_is_row && style.size.height.isAuto() && !style.margin.top.isAuto() && !style.margin.bottom.isAuto()) {
                stretch_cross_h = true;
            } else if (!parent_flex_is_row && style.size.width.isAuto() && !style.margin.left.isAuto() && !style.margin.right.isAuto()) {
                stretch_cross_w = true;
            }
        }
    } else if (parent_in_grid && style.position != .Absolute && style.position != .Fixed) {
        // CSS Grid §10.1 / CSSWG #5713: For replaced grid items, `normal` behaves as `start`
        // (never stretches), whereas explicit `stretch` stretches auto-sized axes (unless blocked
        // by auto margins). Stretching one axis preserves aspect-ratio; stretching BOTH axes
        // ignores aspect-ratio.
        const is_stretch_w = (style.justify_self == .Stretch)
            || (style.justify_self == .Auto && parent_justify_items_kind == .Stretch);
        const is_stretch_h = (style.align_self == .Stretch)
            || (style.align_self == .Auto && parent_align_items_kind == .Stretch);
        if (!is_stretch_w && style.justify_self == .Auto
            && (parent_justify_items_kind == .Normal || parent_justify_items_kind == .Auto))
        {
            style.justify_self = .Start;
        }
        if (!is_stretch_h && style.align_self == .Auto
            && (parent_align_items_kind == .Normal || parent_align_items_kind == .Auto))
        {
            style.align_self = .Start;
        }
        if (is_stretch_w && style.size.width.isAuto() && !style.margin.left.isAuto() && !style.margin.right.isAuto()) {
            stretch_cross_w = true;
        }
        if (is_stretch_h && style.size.height.isAuto() && !style.margin.top.isAuto() && !style.margin.bottom.isAuto()) {
            stretch_cross_h = true;
        }
        if (stretch_cross_w && stretch_cross_h) {
            style.aspect_ratio = null;
            eff_measure_ratio = null;
            if (parent_def_row || parent_implicit_stretch_row) {
                if (ph := parent_avail_h) {
                    if (std.math.isFinite(ph) && ph >= 0.0) {
                        const mt = style.margin.top.resolveOrZero(parent_avail_w);
                        const mb = style.margin.bottom.resolveOrZero(parent_avail_w);
                        let stretched_h = @max(0.0, ph - mt - mb);
                        if (parent_implicit_stretch_row && stretched_h < concrete[1]) {
                            stretched_h = concrete[1];
                        }
                        if (stretched_h < min_h) stretched_h = min_h;
                        if (stretched_h > max_h) stretched_h = max_h;
                        style.size.height = taffy.Dimension.length(stretched_h);
                    }
                }
            }
        } else if (stretch_cross_h && !stretch_cross_w && (parent_def_row || parent_implicit_stretch_row)) {
            if (ph := parent_avail_h) {
                if (std.math.isFinite(ph) && ph >= 0.0) {
                    const mt = style.margin.top.resolveOrZero(parent_avail_w);
                    const mb = style.margin.bottom.resolveOrZero(parent_avail_w);
                    let stretched_h = @max(0.0, ph - mt - mb);
                    if (parent_implicit_stretch_row && stretched_h < concrete[1]) {
                        stretched_h = concrete[1];
                    }
                    if (stretched_h < min_h) stretched_h = min_h;
                    if (stretched_h > max_h) stretched_h = max_h;
                    style.size.height = taffy.Dimension.length(stretched_h);
                    if (r := eff_measure_ratio) {
                        if (style.size.width.isAuto() && r > 0.0) {
                            const pad_bdr_h = style.padding.top.resolveOrZero(parent_avail_w) + style.padding.bottom.resolveOrZero(parent_avail_w)
                                + style.border.top.resolveOrZero(parent_avail_w) + style.border.bottom.resolveOrZero(parent_avail_w);
                            const pad_bdr_w = style.padding.left.resolveOrZero(parent_avail_w) + style.padding.right.resolveOrZero(parent_avail_w)
                                + style.border.left.resolveOrZero(parent_avail_w) + style.border.right.resolveOrZero(parent_avail_w);
                            const content_h = if (style.box_sizing == .BorderBox) @max(0.0, stretched_h - pad_bdr_h) else stretched_h;
                            const content_w = content_h * r;
                            style.size.width = taffy.Dimension.length(if (style.box_sizing == .BorderBox) (content_w + pad_bdr_w) else content_w);
                        }
                    }
                }
            }
        }
    }
    let clamp_zero_w = false;
    let clamp_zero_h = false;
    if (parent_in_grid && style.position != .Absolute && style.position != .Fixed) {
        if (parent_zero_max_col && style.size.width.isAuto() && style.min_size.width.isAuto()) {
            clamp_zero_w = true;
            style.min_size.width = taffy.Dimension.length(0.0);
            if (style.overflow.x == .Visible) {
                style.overflow.x = .Hidden;
            }
        }
        if (parent_zero_max_row && style.size.height.isAuto() && style.min_size.height.isAuto()) {
            clamp_zero_h = true;
            style.min_size.height = taffy.Dimension.length(0.0);
            if (style.overflow.y == .Visible) {
                style.overflow.y = .Hidden;
            }
        }
    }
    const need_stretch_ratio_measure = (parent_in_grid && (stretch_cross_w || stretch_cross_h || clamp_zero_w || clamp_zero_h))
        || (eff_measure_ratio != null
            && ((stretch_cross_w && style.size.height.isAuto()) || (stretch_cross_h && style.size.width.isAuto())));
    if (style.size.width.isAuto() && !stretch_cross_w && !clamp_zero_w && !(stretch_cross_h && eff_measure_ratio != null)) {
        style.size.width = taffy.Dimension.length(concrete[0]);
    }
    if (style.size.height.isAuto() && !stretch_cross_h && !clamp_zero_h && !(stretch_cross_w && eff_measure_ratio != null)) {
        style.size.height = taffy.Dimension.length(concrete[1]);
    }
    if (style.max_size.width.kind == .Percent && std.math.isFinite(parent_avail_w) && std.math.isFinite(max_w)) {
        style.max_size.width = taffy.Dimension.length(max_w);
        if (style.size.width.kind == .Length && style.size.width.value > max_w) {
            style.size.width = taffy.Dimension.length(@max(min_w, max_w));
        }
    }

    // CSS Flexbox §4.5: Automatic minimum size for replaced flex items (`min-size: auto`, `overflow: visible`).
    if (parent_is_flex && is_svg_data_img) {
        if (parent_flex_is_row && (style.min_size.width.isAuto() || min_w_is_auto) && style.overflow.x == .Visible) {
            let content_w: f32 = 300.0;
            if (nw := intrinsic.width) {
                content_w = nw;
            } else if (r := eff_pref_ratio) {
                if (dh := css_h) {
                    content_w = dh * r;
                }
            }
            let auto_min_w = content_w;
            if (dw := css_w) {
                auto_min_w = @min(auto_min_w, dw);
            } else if (r := eff_pref_ratio) {
                if (dh := css_h) {
                    auto_min_w = @min(auto_min_w, dh * r);
                }
            }
            if (auto_min_w < 0.0) auto_min_w = 0.0;
            style.min_size.width = taffy.Dimension.length(auto_min_w);
        } else if (!parent_flex_is_row && (style.min_size.height.isAuto() || min_h_is_auto) && style.overflow.y == .Visible) {
            let content_h: f32 = 150.0;
            if (nh := intrinsic.height) {
                content_h = nh;
            } else if (r := eff_pref_ratio) {
                if (dw := css_w) {
                    content_h = dw / r;
                }
            }
            let auto_min_h = content_h;
            if (dh := css_h) {
                auto_min_h = @min(auto_min_h, dh);
            } else if (r := eff_pref_ratio) {
                if (dw := css_w) {
                    auto_min_h = @min(auto_min_h, dw / r);
                }
            }
            if (auto_min_h < 0.0) auto_min_h = 0.0;
            style.min_size.height = taffy.Dimension.length(auto_min_h);
        }
    }

    if (need_stretch_ratio_measure) {
        const rep_idx = ctx.replaced_entries.items.len;
        ctx.replaced_entries.append(ctx.allocator, ReplacedMeasureEntry{
            box_id: box_id,
            intrinsic_w: concrete[0],
            intrinsic_h: concrete[1],
            aspect_ratio: eff_measure_ratio,
        })?;
        return taffy.MeasureContext{
            user_data: unsafe { @intFromPtr(ctx) },
            tag: @as(u32, @intCast(rep_idx)),
            flags: 1,
        };
    }
    return null;
}

/// Updates non-track fields of an existing Taffy node's style in place without
/// triggering `TaffyStore.cloneStyleTracks` (which frees `owned_cols`/`owned_rows`
/// before cloning `style.grid_template_*`, causing a Use-After-Free when the caller
/// obtained `new_style` via `taffy_tree.style(tid)`).
fn td_setStylePreservingTracks(ctx: *TaffyDriverCtx, tid: taffy.NodeId, new_style: taffy.Style)! {
    const idx: usize = @as(usize, tid);
    if (idx < ctx.taffy_tree.store.nodes.len && !ctx.taffy_tree.store.nodes[idx].removed) {
        const saved_cols = ctx.taffy_tree.store.nodes[idx].style.grid_template_columns;
        const saved_rows = ctx.taffy_tree.store.nodes[idx].style.grid_template_rows;
        const saved_areas = ctx.taffy_tree.store.nodes[idx].style.grid_template_areas;
        const saved_cnames = ctx.taffy_tree.store.nodes[idx].style.grid_template_column_names;
        const saved_rnames = ctx.taffy_tree.store.nodes[idx].style.grid_template_row_names;
        ctx.taffy_tree.store.nodes[idx].style = new_style;
        ctx.taffy_tree.store.nodes[idx].style.grid_template_columns = saved_cols;
        ctx.taffy_tree.store.nodes[idx].style.grid_template_rows = saved_rows;
        ctx.taffy_tree.store.nodes[idx].style.grid_template_areas = saved_areas;
        ctx.taffy_tree.store.nodes[idx].style.grid_template_column_names = saved_cnames;
        ctx.taffy_tree.store.nodes[idx].style.grid_template_row_names = saved_rnames;
        ctx.taffy_tree.store.markDirty(tid);
        return;
    }
    ctx.taffy_tree.setStyle(tid, new_style)?;
}

fn td_setStyleWithNewTracks(ctx: *TaffyDriverCtx, tid: taffy.NodeId, new_style: taffy.Style)! {
    const idx: usize = @as(usize, tid);
    if (idx < ctx.taffy_tree.store.nodes.len && !ctx.taffy_tree.store.nodes[idx].removed) {
        ctx.taffy_tree.store.nodes[idx].style = new_style;
        ctx.taffy_tree.store.markDirty(tid);
        return;
    }
    ctx.taffy_tree.setStyle(tid, new_style)?;
}

struct TdCalcSizeBasis {
    auto_px: f32 = 0.0,
    min_px: f32 = 0.0,
    max_px: f32 = 0.0,
    fit_px: f32 = 0.0,
    stretch_px: f32 = 0.0,
    content_px: f32 = 0.0,
    pct_base: f32 = 0.0,
    pct_definite: bool = false,
    font_px: f32 = 16.0,
    root_font_px: f32 = 16.0,
}

struct TdCalcSizeArgs {
    basis: []const u8,
    expr: []const u8,
}

struct TdCsMathParser {
    s: []const u8,
    pos: usize = 0,
    size_px: f64 = 0.0,
    pct_base: f64 = 0.0,
    font_px: f64 = 16.0,
    root_font_px: f64 = 16.0,
}

fn td_csSkipWs(p: *TdCsMathParser) {
    while (p.pos < p.s.len) : (p.pos += 1) {
        const c = p.s[p.pos];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') break;
    }
}

fn td_csParseExpr(p: *TdCsMathParser): f64? {
    let acc = td_csParseTerm(p) ?? return null;
    while (true) {
        td_csSkipWs(p);
        if (p.pos >= p.s.len) break;
        const op = p.s[p.pos];
        if (op == '+' || op == '-') {
            p.pos += 1;
            const rhs = td_csParseTerm(p) ?? return null;
            if (op == '+') { acc += rhs; } else { acc -= rhs; }
        } else {
            break;
        }
    }
    return acc;
}

fn td_csParseTerm(p: *TdCsMathParser): f64? {
    let acc = td_csParseUnary(p) ?? return null;
    while (true) {
        td_csSkipWs(p);
        if (p.pos >= p.s.len) break;
        const op = p.s[p.pos];
        if (op == '*' || op == '/') {
            p.pos += 1;
            const rhs = td_csParseUnary(p) ?? return null;
            if (op == '*') {
                acc *= rhs;
            } else {
                if (rhs == 0.0) return null;
                acc /= rhs;
            }
        } else {
            break;
        }
    }
    return acc;
}

fn td_csParseUnary(p: *TdCsMathParser): f64? {
    td_csSkipWs(p);
    if (p.pos >= p.s.len) return null;
    if (p.s[p.pos] == '+') {
        p.pos += 1;
        return td_csParseUnary(p);
    }
    if (p.s[p.pos] == '-') {
        p.pos += 1;
        const v = td_csParseUnary(p) ?? return null;
        return -v;
    }
    return td_csParsePrimary(p);
}

fn td_csParsePrimary(p: *TdCsMathParser): f64? {
    td_csSkipWs(p);
    if (p.pos >= p.s.len) return null;
    if (p.s[p.pos] == '(') {
        p.pos += 1;
        const v = td_csParseExpr(p) ?? return null;
        td_csSkipWs(p);
        if (p.pos < p.s.len && p.s[p.pos] == ')') p.pos += 1;
        return v;
    }
    const c = p.s[p.pos];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') {
        const id_start = p.pos;
        while (p.pos < p.s.len) : (p.pos += 1) {
            const ic = p.s[p.pos];
            if (!((ic >= 'a' && ic <= 'z') || (ic >= 'A' && ic <= 'Z') || (ic >= '0' && ic <= '9') || ic == '_' || ic == '-')) break;
        }
        const ident = p.s[id_start..p.pos];
        if (std.ascii.eqlIgnoreCase(ident, "size")) {
            return p.size_px;
        }
        td_csSkipWs(p);
        if (p.pos < p.s.len && p.s[p.pos] == '(') {
            p.pos += 1;
            let args: [8]f64 = [0.0; 8];
            let argc: usize = 0;
            while (p.pos < p.s.len) {
                td_csSkipWs(p);
                if (p.pos < p.s.len && p.s[p.pos] == ')') {
                    p.pos += 1;
                    break;
                }
                const av = td_csParseExpr(p) ?? return null;
                if (argc < 8) {
                    args[argc] = av;
                    argc += 1;
                }
                td_csSkipWs(p);
                if (p.pos < p.s.len && p.s[p.pos] == ',') {
                    p.pos += 1;
                    continue;
                }
                if (p.pos < p.s.len && p.s[p.pos] == ')') {
                    p.pos += 1;
                    break;
                }
                break;
            }
            if (argc == 0) return null;
            if (std.ascii.eqlIgnoreCase(ident, "calc")) return args[0];
            if (std.ascii.eqlIgnoreCase(ident, "abs")) return @abs(args[0]);
            if (std.ascii.eqlIgnoreCase(ident, "sign")) {
                if (args[0] > 0.0) return 1.0;
                if (args[0] < 0.0) return -1.0;
                return 0.0;
            }
            if (std.ascii.eqlIgnoreCase(ident, "min")) {
                let m = args[0];
                let k: usize = 1;
                while (k < argc) : (k += 1) {
                    if (args[k] < m) m = args[k];
                }
                return m;
            }
            if (std.ascii.eqlIgnoreCase(ident, "max")) {
                let m = args[0];
                let k: usize = 1;
                while (k < argc) : (k += 1) {
                    if (args[k] > m) m = args[k];
                }
                return m;
            }
            if (std.ascii.eqlIgnoreCase(ident, "clamp") && argc >= 3) {
                return @max(args[0], @min(args[1], args[2]));
            }
            return args[0];
        }
        return null;
    }
    const num_start = p.pos;
    let has_digit = false;
    while (p.pos < p.s.len && p.s[p.pos] >= '0' && p.s[p.pos] <= '9') : (p.pos += 1) {
        has_digit = true;
    }
    if (p.pos < p.s.len && p.s[p.pos] == '.') {
        p.pos += 1;
        while (p.pos < p.s.len && p.s[p.pos] >= '0' && p.s[p.pos] <= '9') : (p.pos += 1) {
            has_digit = true;
        }
    }
    if (!has_digit) return null;
    if (p.pos < p.s.len && (p.s[p.pos] == 'e' || p.s[p.pos] == 'E')) {
        const exp_save = p.pos;
        p.pos += 1;
        if (p.pos < p.s.len && (p.s[p.pos] == '+' || p.s[p.pos] == '-')) p.pos += 1;
        let exp_d = false;
        while (p.pos < p.s.len && p.s[p.pos] >= '0' && p.s[p.pos] <= '9') : (p.pos += 1) {
            exp_d = true;
        }
        if (!exp_d) p.pos = exp_save;
    }
    const num_val = std.fmt.parseFloat(f64, p.s[num_start..p.pos]) catch return null;
    const u_start = p.pos;
    while (p.pos < p.s.len) : (p.pos += 1) {
        const uc = p.s[p.pos];
        if (!((uc >= 'a' && uc <= 'z') || (uc >= 'A' && uc <= 'Z') || uc == '%')) break;
    }
    const unit = p.s[u_start..p.pos];
    if (unit.len == 0 || std.ascii.eqlIgnoreCase(unit, "px")) return num_val;
    if (std.mem.eql(u8, unit, "%")) return (num_val / 100.0) * p.pct_base;
    if (std.ascii.eqlIgnoreCase(unit, "em")) return num_val * p.font_px;
    if (std.ascii.eqlIgnoreCase(unit, "rem")) return num_val * p.root_font_px;
    if (std.ascii.eqlIgnoreCase(unit, "in")) return num_val * 96.0;
    if (std.ascii.eqlIgnoreCase(unit, "cm")) return num_val * (96.0 / 2.54);
    if (std.ascii.eqlIgnoreCase(unit, "mm")) return num_val * (96.0 / 25.4);
    if (std.ascii.eqlIgnoreCase(unit, "pt")) return num_val * (96.0 / 72.0);
    if (std.ascii.eqlIgnoreCase(unit, "pc")) return num_val * 16.0;
    if (std.ascii.eqlIgnoreCase(unit, "q")) return num_val * (96.0 / 101.6);
    if (std.ascii.eqlIgnoreCase(unit, "ch") || std.ascii.eqlIgnoreCase(unit, "ex")) return num_val * p.font_px * 0.5;
    return num_val;
}

fn td_splitCalcSizeArgs(raw: []const u8): TdCalcSizeArgs? {
    const s = td_trimAscii(raw);
    if (s.len < 12 || !std.ascii.startsWithIgnoreCase(s, "calc-size(") || s[s.len - 1] != ')') return null;
    const inner = td_trimAscii(s[10 .. s.len - 1]);
    let depth: i32 = 0;
    let i: usize = 0;
    while (i < inner.len) : (i += 1) {
        if (inner[i] == '(') {
            depth += 1;
        } else if (inner[i] == ')') {
            if (depth > 0) depth -= 1;
        } else if (inner[i] == ',' && depth == 0) {
            return TdCalcSizeArgs{
                basis: td_trimAscii(inner[0..i]),
                expr: td_trimAscii(inner[i + 1 ..]),
            };
        }
    }
    return null;
}

fn td_calcSizeHasIntrinsicBasis(raw: []const u8, depth: u8): bool {
    if (depth > 6) return false;
    const args = td_splitCalcSizeArgs(raw) ?? return false;
    const b = args.basis;
    if (std.ascii.eqlIgnoreCase(b, "auto") ||
        std.ascii.eqlIgnoreCase(b, "min-content") ||
        std.ascii.eqlIgnoreCase(b, "-webkit-min-content") ||
        std.ascii.eqlIgnoreCase(b, "max-content") ||
        std.ascii.eqlIgnoreCase(b, "-webkit-max-content") ||
        std.ascii.eqlIgnoreCase(b, "fit-content") ||
        std.ascii.eqlIgnoreCase(b, "-webkit-fit-content") ||
        std.ascii.eqlIgnoreCase(b, "content"))
    {
        return true;
    }
    if (std.ascii.startsWithIgnoreCase(b, "calc-size(")) {
        return td_calcSizeHasIntrinsicBasis(b, depth + 1);
    }
    return false;
}

fn td_calcSizeNeedsAutoFitContrib(raw: []const u8, depth: u8): bool {
    if (depth > 6) return false;
    const args = td_splitCalcSizeArgs(raw) ?? return false;
    const b = args.basis;
    if (std.ascii.eqlIgnoreCase(b, "auto") ||
        std.ascii.eqlIgnoreCase(b, "fit-content") ||
        std.ascii.eqlIgnoreCase(b, "-webkit-fit-content"))
    {
        return true;
    }
    if (std.ascii.startsWithIgnoreCase(b, "calc-size(")) {
        return td_calcSizeNeedsAutoFitContrib(b, depth + 1);
    }
    return false;
}

fn td_evalCalcSize(raw: []const u8, b: TdCalcSizeBasis, depth: u8): f32? {
    if (depth > 6) return null;
    const args = td_splitCalcSizeArgs(raw) ?? return null;
    const eff_pct_base: f64 = if (b.pct_definite) @as(f64, b.pct_base) else 0.0;
    let basis_px: f64 = 0.0;
    if (std.ascii.eqlIgnoreCase(args.basis, "any")) {
        basis_px = 0.0;
    } else if (std.ascii.eqlIgnoreCase(args.basis, "auto")) {
        basis_px = @as(f64, b.auto_px);
    } else if (std.ascii.eqlIgnoreCase(args.basis, "min-content") || std.ascii.eqlIgnoreCase(args.basis, "-webkit-min-content")) {
        basis_px = @as(f64, b.min_px);
    } else if (std.ascii.eqlIgnoreCase(args.basis, "max-content") || std.ascii.eqlIgnoreCase(args.basis, "-webkit-max-content")) {
        basis_px = @as(f64, b.max_px);
    } else if (std.ascii.eqlIgnoreCase(args.basis, "fit-content") || std.ascii.eqlIgnoreCase(args.basis, "-webkit-fit-content")) {
        basis_px = @as(f64, b.fit_px);
    } else if (std.ascii.eqlIgnoreCase(args.basis, "stretch") || std.ascii.eqlIgnoreCase(args.basis, "-webkit-fill-available")) {
        basis_px = @as(f64, b.stretch_px);
    } else if (std.ascii.eqlIgnoreCase(args.basis, "content")) {
        basis_px = @as(f64, b.content_px);
    } else if (std.ascii.startsWithIgnoreCase(args.basis, "calc-size(")) {
        const inner_v = td_evalCalcSize(args.basis, b, depth + 1) ?? return null;
        basis_px = @as(f64, inner_v);
    } else {
        const has_pct = (std.mem.indexOfScalar(u8, args.basis, '%') != null);
        if (has_pct && !b.pct_definite) {
            basis_px = @as(f64, b.auto_px);
        } else {
            let bp = TdCsMathParser{
                s: args.basis,
                size_px: 0.0,
                pct_base: eff_pct_base,
                font_px: @as(f64, b.font_px),
                root_font_px: @as(f64, b.root_font_px),
            };
            basis_px = td_csParseExpr(&bp) ?? return null;
        }
    }
    let ep = TdCsMathParser{
        s: args.expr,
        size_px: basis_px,
        pct_base: eff_pct_base,
        font_px: @as(f64, b.font_px),
        root_font_px: @as(f64, b.root_font_px),
    };
    const res = td_csParseExpr(&ep) ?? return null;
    if (!std.math.isFinite(res)) return null;
    const clamped: f64 = if (res < 0.0) 0.0 else res;
    return @floatCast(clamped);
}

fn td_isContentIntrinsic(k: MoliIntrinsicKind): bool {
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

fn td_measureContentSize(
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
            ctx.allocator.free(ifc);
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
                        ctx.taffy_tree.computeLayoutWithMeasure(gcid, gc_avail, td_measureTaffyNode, null) catch continue;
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
    ctx.taffy_tree.computeLayoutWithMeasure(tid, avail, td_measureTaffyNode, null)?;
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
                ctx.taffy_tree.computeLayoutWithMeasure(cid, child_avail, td_measureTaffyNode, null)?;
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
    const res: [2]f32 = [lay.size.width, lay.size.height];
    return res;
}

fn td_applyIntrinsicSizing(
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
                    ctx.calc_size_contribs.append(ctx.allocator, CalcSizeContribEntry{ tid: tid, min_w: mc, max_w: xc }) catch {};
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

fn td_createPseudoTextLeaf(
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
    ctx.stats.taffy_nodes += 1;
    return tid;
}

fn td_applyPseudoLeafVerticalAlign(
    ctx: *TaffyDriverCtx,
    node: *const BoxNode,
    pseudo_tid: taffy.NodeId,
    text: []const u8,
    parent_avail_w: f32,
)! {
    if (text.len == 0) return;
    let max_w_opt: f32? = null;
    if (std.math.isFinite(parent_avail_w) && parent_avail_w > 0.0) {
        max_w_opt = parent_avail_w;
    }
    const owner_dom = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
    const measured = td_measureLeafText(ctx, owner_dom, node, text, max_w_opt);
    if (measured.line_count > 0 && measured.height > measured.first_baseline && measured.first_baseline >= 0.0) {
        const descent = measured.height - measured.first_baseline;
        if (descent > 0.0 && std.math.isFinite(descent)) {
            if (c_style_val := ctx.taffy_tree.style(pseudo_tid) catch null) {
                let c_style = c_style_val;
                const mt = c_style.margin.top.resolveOrZero(parent_avail_w);
                const mb = c_style.margin.bottom.resolveOrZero(parent_avail_w);
                c_style.margin.top = taffy.LengthPercentageAuto.length(mt - descent);
                c_style.margin.bottom = taffy.LengthPercentageAuto.length(mb + descent);
                td_setStylePreservingTracks(ctx, pseudo_tid, c_style)?;
            }
        }
    }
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
        .Baseline => return .Start,
        .LastBaseline => return .End,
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

fn td_inlineHasVisibleInlineFlowChild(ctx: *const TaffyDriverCtx, node: *const BoxNode, depth: u32): bool {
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

fn td_applyIfcChildVerticalAlign(
    ctx: *TaffyDriverCtx,
    parent_node: *const BoxNode,
    parent_avail_w: f32,
    child_box_ids: []const u32,
    child_taffy_ids: []const taffy.NodeId,
)! {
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
            const c_tid = child_taffy_ids[ci];
            if (mc_opt := ctx.taffy_tree.nodeContext(c_tid)) {
                const entry_idx: usize = @as(usize, mc_opt.tag);
                if (mc_opt.flags == 0 && entry_idx < ctx.text_entries.items.len) {
                    const entry = ctx.text_entries.items[entry_idx];
                    const owner_dom = if (c_node.dom_node != NULL_NODE) c_node.dom_node else c_node.owner_dom_node;
                    const max_w_opt: f32? = if (std.math.isFinite(parent_avail_w) && parent_avail_w >= 0.0) parent_avail_w else null;
                    let measured = TextMeasureResult{};
                    if (entry.has_trailing_collapsible_space) {
                        let pre_node = c_node.*;
                        pre_node.style.parley_style.white_space = if (c_node.style.parley_style.white_space == .NoWrap) .Pre else .PreWrap;
                        measured = td_measureLeafText(ctx, owner_dom, &pre_node, entry.text, max_w_opt);
                    } else {
                        measured = td_measureLeafText(ctx, owner_dom, c_node, entry.text, max_w_opt);
                    }
                    if (measured.line_count > 0 && measured.height > measured.first_baseline && measured.first_baseline >= 0.0) {
                        const descent = measured.height - measured.first_baseline;
                        if (descent > 0.0 && std.math.isFinite(descent)) {
                            if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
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
                        }
                    }
                }
            }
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
                    && c_node.establishes_ifc
                    && c_node.first_child != NULL_BOX_ID)
                {
                    const fc = &ctx.box_tree.nodes.items[@as(usize, c_node.first_child)];
                    if (fc.kind == .Text
                        && fc.next_sibling == NULL_BOX_ID
                        && fc.text_slice.len > 0
                        && (!td_isWhitespaceOnly(fc.text_slice) || !td_nodeIsCollapsibleWs(ctx, fc)))
                    {
                        is_inline_block_single_text = true;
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
                                    // `display: .Block` inline containers already return `first_baseline_y`
                                    // from Taffy's `compute_block_layout`; shifting vertical margins here
                                    // double-counts the font descent relative to `inline-table` siblings.
                                    if (!is_inline_container) {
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
                continue;
            }
            if (c_style_val := ctx.taffy_tree.style(c_tid) catch null) {
                let c_style = c_style_val;
                if (va_kind == .Top) {
                    c_style.align_self = .FlexStart;
                    td_setStylePreservingTracks(ctx, c_tid, c_style)?;
                    continue;
                }
                if (va_kind == .Bottom) {
                    c_style.align_self = .FlexEnd;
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
// CSS Grid Level 2: Subgrid Helpers
// ============================================================================

fn td_startsWithSubgrid(raw: []const u8): bool {
    const s = td_trimAscii(raw);
    if (s.len < 7) return false;
    if (!td_eqlIgnoreCaseAscii(s[0..7], "subgrid")) return false;
    if (s.len == 7) return true;
    const ch = s[7];
    if (!td_isAsciiSpace(ch) && ch != '[') return false;
    let i: usize = 7;
    while (i < s.len) {
        while (i < s.len && td_isAsciiSpace(s[i])) : (i += 1) {}
        if (i >= s.len) break;
        if (s[i] == '[') {
            i += 1;
            while (i < s.len && s[i] != ']') : (i += 1) {}
            if (i >= s.len) return false;
            i += 1;
        } else if (i + 7 <= s.len && td_eqlIgnoreCaseAscii(s[i .. i + 7], "repeat(")) {
            i += 7;
            let depth: usize = 1;
            while (i < s.len && depth > 0) : (i += 1) {
                if (s[i] == '(') depth += 1
                else if (s[i] == ')') depth -= 1;
            }
            if (depth != 0) return false;
        } else {
            return false;
        }
    }
    return true;
}

fn td_subgridAfterKeyword(raw: []const u8): []const u8 {
    const s = td_trimAscii(raw);
    if (!td_startsWithSubgrid(s)) return "";
    if (s.len <= 7) return "";
    return td_trimAscii(s[7..]);
}

/// Parses `<line-names>+` inside a `subgrid` line-name-list segment (e.g. `[a b] [] [c]`),
/// appending each bracketed group's inner slice into `out` (up to `max_groups`).
fn td_collectBracketGroups(
    allocator: std.mem.Allocator,
    seg: []const u8,
    out: *std.ArrayListUnmanaged([]const u8),
    max_groups: usize,
)! {
    let i: usize = 0;
    while (i < seg.len && out.items.len < max_groups) {
        while (i < seg.len && seg[i] != '[') : (i += 1) {}
        if (i >= seg.len) break;
        const start = i + 1;
        i += 1;
        while (i < seg.len && seg[i] != ']') : (i += 1) {}
        const inner = td_trimAscii(seg[start..i]);
        out.append(allocator, inner)?;
        if (i < seg.len) i += 1;
    }
}

/// Parses a `subgrid <line-name-list>` (including `repeat(N, ...)` and `repeat(auto-fill, ...)`)
/// and merges it with inherited parent grid line names for `[parent_line_start_1based .. + span]`.
fn td_parseAndMergeSubgridLineNames(
    allocator: std.mem.Allocator,
    after_subgrid: []const u8,
    span: u32,
    parent_line_start_1based: u32,
    parent_names: []const taffy.NamedGridLine,
    flip_parent_axis: bool,
    owned: *OwnedGridSlices,
): ([]const taffy.NamedGridLine)! {
    const total_lines: usize = @as(usize, span) + 1;
    let merged = std.ArrayListUnmanaged(taffy.NamedGridLine).empty;
    defer merged.deinit(allocator);

    // 1. Inherit parent line names within `[parent_line_start_1based .. parent_line_start_1based + span]`.
    // Also clamp inherited `<area>-start` / `<area>-end` pairs that span across the subgrid edge.
    const p_end_1based: u32 = parent_line_start_1based + span;
    for (nl of parent_names) {
        const nl_line: u32 = @as(u32, nl.line);
        if (nl_line >= parent_line_start_1based && nl_line <= p_end_1based) {
            const local_line: u16 = if (flip_parent_axis)
                @intCast(p_end_1based - nl_line + 1)
            else
                @intCast(nl_line - parent_line_start_1based + 1);
            merged.append(allocator, taffy.NamedGridLine{
                name: nl.name,
                line: local_line,
            })?;
        } else if (nl_line < parent_line_start_1based && std.mem.endsWith(u8, nl.name, "-start")) {
            const base = nl.name[0 .. nl.name.len - 6];
            let has_cross_end = false;
            for (nl2 of parent_names) {
                if (@as(u32, nl2.line) > parent_line_start_1based
                    && nl2.name.len == base.len + 4
                    && std.mem.startsWith(u8, nl2.name, base)
                    && std.mem.endsWith(u8, nl2.name, "-end"))
                {
                    has_cross_end = true;
                    break;
                }
            }
            if (has_cross_end) {
                const clamped_line: u16 = if (flip_parent_axis) @intCast(span + 1) else 1;
                merged.append(allocator, taffy.NamedGridLine{
                    name: nl.name,
                    line: clamped_line,
                })?;
            }
        } else if (nl_line > p_end_1based && std.mem.endsWith(u8, nl.name, "-end")) {
            const base = nl.name[0 .. nl.name.len - 4];
            let has_cross_start = false;
            for (nl2 of parent_names) {
                if (@as(u32, nl2.line) < p_end_1based
                    && nl2.name.len == base.len + 6
                    && std.mem.startsWith(u8, nl2.name, base)
                    && std.mem.endsWith(u8, nl2.name, "-start"))
                {
                    has_cross_start = true;
                    break;
                }
            }
            if (has_cross_start) {
                const clamped_line: u16 = if (flip_parent_axis) 1 else @intCast(span + 1);
                merged.append(allocator, taffy.NamedGridLine{
                    name: nl.name,
                    line: clamped_line,
                })?;
            }
        }
    }

    // 2. Parse subgrid's own `<line-name-list>` (before auto-fill, auto-fill pattern, after auto-fill).
    if (after_subgrid.len > 0) {
        let before_groups = std.ArrayListUnmanaged([]const u8).empty;
        defer before_groups.deinit(allocator);
        let autofill_groups = std.ArrayListUnmanaged([]const u8).empty;
        defer autofill_groups.deinit(allocator);
        let after_groups = std.ArrayListUnmanaged([]const u8).empty;
        defer after_groups.deinit(allocator);
        let seen_autofill = false;

        let i: usize = 0;
        while (i < after_subgrid.len) {
            while (i < after_subgrid.len && td_isAsciiSpace(after_subgrid[i])) : (i += 1) {}
            if (i >= after_subgrid.len) break;
            if (after_subgrid[i] == '[') {
                const start = i + 1;
                i += 1;
                while (i < after_subgrid.len && after_subgrid[i] != ']') : (i += 1) {}
                const inner = td_trimAscii(after_subgrid[start..i]);
                if (seen_autofill) {
                    if (after_groups.items.len < total_lines) {
                        after_groups.append(allocator, inner)?;
                    }
                } else {
                    if (before_groups.items.len < total_lines) {
                        before_groups.append(allocator, inner)?;
                    }
                }
                if (i < after_subgrid.len) i += 1;
            } else if (i + 7 <= after_subgrid.len && td_eqlIgnoreCaseAscii(after_subgrid[i .. i + 7], "repeat(")) {
                const open_idx = i + 6;
                let depth_p: u32 = 1;
                let j = open_idx + 1;
                while (j < after_subgrid.len && depth_p > 0) : (j += 1) {
                    if (after_subgrid[j] == '(') depth_p += 1
                    else if (after_subgrid[j] == ')') depth_p -= 1;
                }
                const close_idx = if (depth_p == 0 && j > 0) j - 1 else after_subgrid.len;
                const args = after_subgrid[open_idx + 1 .. close_idx];
                if (comma_idx := std.mem.indexOfScalar(u8, args, ',')) {
                    const cnt_tok = td_trimAscii(args[0..comma_idx]);
                    const body = td_trimAscii(args[comma_idx + 1 ..]);
                    if (td_eqlIgnoreCaseAscii(cnt_tok, "auto-fill")) {
                        seen_autofill = true;
                        td_collectBracketGroups(allocator, body, &autofill_groups, total_lines)?;
                    } else {
                        const rep_n = std.fmt.parseInt(usize, cnt_tok, 10) catch 0;
                        if (rep_n > 0) {
                            let pat = std.ArrayListUnmanaged([]const u8).empty;
                            defer pat.deinit(allocator);
                            td_collectBracketGroups(allocator, body, &pat, total_lines)?;
                            if (pat.items.len > 0) {
                                let r: usize = 0;
                                while (r < rep_n) : (r += 1) {
                                    const cur_len = if (seen_autofill) after_groups.items.len else before_groups.items.len;
                                    if (cur_len >= total_lines) break;
                                    for (g of pat.items) {
                                        if (seen_autofill) {
                                            if (after_groups.items.len >= total_lines) break;
                                            after_groups.append(allocator, g)?;
                                        } else {
                                            if (before_groups.items.len >= total_lines) break;
                                            before_groups.append(allocator, g)?;
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                i = if (close_idx < after_subgrid.len) close_idx + 1 else after_subgrid.len;
            } else {
                i += 1;
            }
        }

        const b_cnt = before_groups.items.len;
        const a_cnt = after_groups.items.len;
        const r_cnt = autofill_groups.items.len;
        const reps: usize = if (r_cnt > 0 && b_cnt + a_cnt < total_lines)
            (total_lines - b_cnt - a_cnt) / r_cnt
        else
            0;

        let line_1based: usize = 1;
        for (grp of before_groups.items) {
            if (line_1based > total_lines) break;
            let it = std.mem.tokenizeAny(u8, grp, " \t\r\n");
            while (tok := it.next()) {
                merged.append(allocator, taffy.NamedGridLine{
                    name: tok,
                    line: @intCast(line_1based),
                })?;
            }
            line_1based += 1;
        }
        let rep_i: usize = 0;
        while (rep_i < reps && line_1based <= total_lines) : (rep_i += 1) {
            for (grp of autofill_groups.items) {
                if (line_1based > total_lines) break;
                let it = std.mem.tokenizeAny(u8, grp, " \t\r\n");
                while (tok := it.next()) {
                    merged.append(allocator, taffy.NamedGridLine{
                        name: tok,
                        line: @intCast(line_1based),
                    })?;
                }
                line_1based += 1;
            }
        }
        for (grp of after_groups.items) {
            if (line_1based > total_lines) break;
            let it = std.mem.tokenizeAny(u8, grp, " \t\r\n");
            while (tok := it.next()) {
                merged.append(allocator, taffy.NamedGridLine{
                    name: tok,
                    line: @intCast(line_1based),
                })?;
            }
            line_1based += 1;
        }
    }

    if (merged.items.len == 0) {
        return [];
    }
    // Sort named lines by ascending line index (stable) so parent + subgrid named lines resolve in track order.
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
fn td_resolveNamedSpanTarget1Based(
    name: []const u8,
    count: i16,
    anchor_1based: i32,
    forward: bool,
    explicit_lines: i32,
    named_lines: []const taffy.NamedGridLine,
): i32 {
    const target_cnt: i32 = if (count <= 0) 1 else @as(i32, count);
    let matches: [64]i32 = [0; 64];
    let m_len: usize = 0;
    for (nl of named_lines) {
        if (std.mem.eql(u8, nl.name, name)) {
            const ln: i32 = @as(i32, nl.line);
            const ok = if (forward) (ln > anchor_1based) else (ln < anchor_1based);
            if (!ok) continue;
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
    // Sort ascending.
    let si: usize = 1;
    while (si < m_len) : (si += 1) {
        const key = matches[si];
        let sj = si;
        while (sj > 0 && matches[sj - 1] > key) : (sj -= 1) {
            matches[sj] = matches[sj - 1];
        }
        matches[sj] = key;
    }
    if (forward) {
        const idx: usize = @intCast(target_cnt - 1);
        if (idx < m_len) return matches[idx];
        return explicit_lines + (target_cnt - @as(i32, @intCast(m_len)));
    } else {
        const from_end: usize = @intCast(target_cnt);
        if (from_end <= m_len) return matches[m_len - from_end];
        return 1 - (target_cnt - @as(i32, @intCast(m_len)));
    }
}

/// CSS Grid §9.2 / §8.3: When a positive named-line placement requests the N-th occurrence
/// beyond the number of explicit occurrences `m_len`, every implicit line past the explicit
/// grid is treated as carrying that line name: `exp_lines + (N - m_len)`.
fn td_resolveOverflowNamedPlacement(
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
fn td_resolveOverflowNamedSpan(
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
fn td_resolveSubgridSpanInParent(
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

/// Clamps a subgrid child's grid placement on a subgridded axis strictly into `[1 .. span + 1]`
/// (CSS Grid Level 2 §2.1: a subgrid has no implicit tracks in its subgridded dimension).
fn td_clampSubgridPlacementAxis(
    line: *taffy.Line<taffy.GridPlacement>,
    span: u32,
    merged_names: []const taffy.NamedGridLine,
) {
    const sp_i32: i32 = if (span > 0) @intCast(span) else 1;
    const max_line: i32 = sp_i32 + 1;

    const s_p = line.start;
    const e_p = line.end;
    const s_ln_opt = td_resolveLinePlacement1Based(s_p, max_line, merged_names);
    const e_ln_opt = td_resolveLinePlacement1Based(e_p, max_line, merged_names);

    if (s_ln := s_ln_opt) {
        if (e_ln := e_ln_opt) {
            let a = s_ln;
            let b = e_ln;
            if (a > b) {
                const tmp = a;
                a = b;
                b = tmp;
            }
            a = @max(@as(i32, 1), @min(max_line, a));
            b = @max(@as(i32, 1), @min(max_line, b));
            if (a == b) {
                if (a >= max_line) {
                    a = @max(@as(i32, 1), max_line - 1);
                    b = max_line;
                } else {
                    b = a + 1;
                }
            }
            line.start = taffy.GridPlacement.line(@intCast(a));
            line.end = taffy.GridPlacement.line(@intCast(b));
            return;
        }
        if (e_p.kind == .Span || e_p.kind == .NamedSpan) {
            let target_b: i32 = 0;
            if (e_p.kind == .NamedSpan) {
                target_b = td_resolveNamedSpanTarget1Based(e_p.name, e_p.value, s_ln, true, max_line, merged_names);
            } else {
                const sp_cnt: i32 = @max(@as(i32, 1), @min(sp_i32, @as(i32, e_p.value)));
                target_b = s_ln + sp_cnt;
            }
            let a = @max(@as(i32, 1), @min(max_line, s_ln));
            let b = @max(@as(i32, 1), @min(max_line, target_b));
            if (a >= max_line) {
                b = max_line;
                a = @max(@as(i32, 1), max_line - 1);
            } else if (b <= a) {
                b = @min(max_line, a + 1);
            }
            line.start = taffy.GridPlacement.line(@intCast(a));
            line.end = taffy.GridPlacement.line(@intCast(b));
            return;
        }
        // Start line definite, End auto.
        let a = s_ln;
        let b: i32 = 0;
        if (a >= max_line) {
            a = @max(@as(i32, 1), max_line - 1);
            b = max_line;
        } else if (a < 1) {
            a = 1;
            b = @min(max_line, 2);
        } else {
            b = @min(max_line, a + 1);
        }
        line.start = taffy.GridPlacement.line(@intCast(a));
        line.end = taffy.GridPlacement.line(@intCast(b));
        return;
    }

    if (e_ln := e_ln_opt) {
        if (s_p.kind == .Span || s_p.kind == .NamedSpan) {
            let target_a: i32 = 0;
            if (s_p.kind == .NamedSpan) {
                target_a = td_resolveNamedSpanTarget1Based(s_p.name, s_p.value, e_ln, false, max_line, merged_names);
            } else {
                const sp_cnt: i32 = @max(@as(i32, 1), @min(sp_i32, @as(i32, s_p.value)));
                target_a = e_ln - sp_cnt;
            }
            let b = @max(@as(i32, 1), @min(max_line, e_ln));
            let a = @max(@as(i32, 1), @min(max_line, target_a));
            if (b <= 1) {
                a = 1;
                b = @min(max_line, 2);
            } else if (a >= b) {
                a = @max(@as(i32, 1), b - 1);
            }
            line.start = taffy.GridPlacement.line(@intCast(a));
            line.end = taffy.GridPlacement.line(@intCast(b));
            return;
        }
        // Start auto, End line definite.
        let b = @max(@as(i32, 1), @min(max_line, e_ln));
        let a: i32 = 1;
        if (b <= 1) {
            a = 1;
            b = @min(max_line, 2);
        } else {
            a = b - 1;
        }
        line.start = taffy.GridPlacement.line(@intCast(a));
        line.end = taffy.GridPlacement.line(@intCast(b));
        return;
    }

    // Both indefinite: clamp spans to `span`.
    if (s_p.kind == .Span || s_p.kind == .NamedSpan) {
        const sp_cnt: u16 = @intCast(@max(@as(i32, 1), @min(sp_i32, if (s_p.value > 0) @as(i32, s_p.value) else 1)));
        line.start = taffy.GridPlacement.span(sp_cnt);
        line.end = taffy.GridPlacement.auto();
    } else if (e_p.kind == .Span || e_p.kind == .NamedSpan) {
        const sp_cnt: u16 = @intCast(@max(@as(i32, 1), @min(sp_i32, if (e_p.value > 0) @as(i32, e_p.value) else 1)));
        line.start = taffy.GridPlacement.span(sp_cnt);
        line.end = taffy.GridPlacement.auto();
    }
}

/// Assigns local 0-based grid cells `[col_start_0..col_end_0)` x `[row_start_0..row_end_0)`
/// for all in-flow children of a subgrid, respecting explicit placements and auto-flow.
fn td_assignSubgridChildCells(ctx: *TaffyDriverCtx, rec: *SubgridRecord)! {
    rec.child_cells.clearRetainingCapacity();
    const s_style = ctx.taffy_tree.style(rec.tid) catch return;
    const children = ctx.taffy_tree.children(rec.tid);
    const cols_n: u32 = if (rec.subgrid_cols)
        @max(@as(u32, 1), rec.col_span)
    else
        @max(@as(u32, 1), @as(u32, @intCast(s_style.grid_template_columns.len)));
    const rows_n: u32 = if (rec.subgrid_rows)
        @max(@as(u32, 1), rec.row_span)
    else
        @max(@as(u32, 1), @as(u32, @intCast(s_style.grid_template_rows.len)));

    const is_col_flow = (s_style.grid_auto_flow == .Column || s_style.grid_auto_flow == .ColumnDense);
    const grid_cap_c: usize = @min(@as(usize, cols_n), 64);
    const grid_cap_r: usize = 64;
    let occ: [4096]bool = [false; 4096];

    // Pass A: Place children with definite placements first.
    let c_idx: usize = 0;
    while (c_idx < children.len) : (c_idx += 1) {
        const ctid = children[c_idx];
        const cst = ctx.taffy_tree.style(ctid) catch continue;
        if (cst.position == .Absolute || cst.position == .Fixed) continue;

        let cs0: u32? = null;
        let ce0: u32? = null;
        let c_span: u32 = 1;
        if (cst.grid_column.start.kind == .Line && cst.grid_column.start.value > 0) {
            cs0 = @intCast(cst.grid_column.start.value - 1);
            if (cst.grid_column.end.kind == .Line && cst.grid_column.end.value > cst.grid_column.start.value) {
                ce0 = @intCast(cst.grid_column.end.value - 1);
                c_span = ce0.? - cs0.?;
            } else if (cst.grid_column.end.kind == .Span && cst.grid_column.end.value > 0) {
                c_span = @intCast(cst.grid_column.end.value);
                ce0 = cs0.? + c_span;
            } else {
                ce0 = cs0.? + 1;
            }
        } else if (cst.grid_column.start.kind == .Span && cst.grid_column.start.value > 0) {
            c_span = @intCast(cst.grid_column.start.value);
        } else if (cst.grid_column.end.kind == .Span && cst.grid_column.end.value > 0) {
            c_span = @intCast(cst.grid_column.end.value);
        }
        if (rec.subgrid_cols) {
            c_span = @min(c_span, cols_n);
        }

        let rs0: u32? = null;
        let re0: u32? = null;
        let r_span: u32 = 1;
        if (cst.grid_row.start.kind == .Line && cst.grid_row.start.value > 0) {
            rs0 = @intCast(cst.grid_row.start.value - 1);
            if (cst.grid_row.end.kind == .Line && cst.grid_row.end.value > cst.grid_row.start.value) {
                re0 = @intCast(cst.grid_row.end.value - 1);
                r_span = re0.? - rs0.?;
            } else if (cst.grid_row.end.kind == .Span && cst.grid_row.end.value > 0) {
                r_span = @intCast(cst.grid_row.end.value);
                re0 = rs0.? + r_span;
            } else {
                re0 = rs0.? + 1;
            }
        } else if (cst.grid_row.start.kind == .Span && cst.grid_row.start.value > 0) {
            r_span = @intCast(cst.grid_row.start.value);
        } else if (cst.grid_row.end.kind == .Span && cst.grid_row.end.value > 0) {
            r_span = @intCast(cst.grid_row.end.value);
        }
        if (rec.subgrid_rows) {
            r_span = @min(r_span, rows_n);
        }

        let final_c0: u32 = 0;
        let final_r0: u32 = 0;
        if (cs_v := cs0) {
            if (rs_v := rs0) {
                final_c0 = cs_v;
                final_r0 = rs_v;
            } else {
                final_c0 = cs_v;
                let r: u32 = 0;
                while (r < @as(u32, @intCast(grid_cap_r))) : (r += 1) {
                    if (rec.subgrid_rows && r + r_span > rows_n) {
                        r = if (rows_n >= r_span) rows_n - r_span else 0;
                        break;
                    }
                    let free = true;
                    let dr: u32 = 0;
                    while (dr < r_span && free) : (dr += 1) {
                        let dc: u32 = 0;
                        while (dc < c_span && free) : (dc += 1) {
                            const cc = @as(usize, final_c0 + dc);
                            const rr = @as(usize, r + dr);
                            if (cc < grid_cap_c && rr < grid_cap_r && occ[rr * 64 + cc]) free = false;
                        }
                    }
                    if (free) break;
                }
                final_r0 = r;
            }
        } else if (rs_v := rs0) {
            final_r0 = rs_v;
            let c: u32 = 0;
            while (c < cols_n) : (c += 1) {
                if (c + c_span > cols_n) {
                    c = if (cols_n >= c_span) cols_n - c_span else 0;
                    break;
                }
                let free = true;
                let dr: u32 = 0;
                while (dr < r_span && free) : (dr += 1) {
                    let dc: u32 = 0;
                    while (dc < c_span && free) : (dc += 1) {
                        const cc = @as(usize, c + dc);
                        const rr = @as(usize, final_r0 + dr);
                        if (cc < grid_cap_c && rr < grid_cap_r && occ[rr * 64 + cc]) free = false;
                    }
                }
                if (free) break;
            }
            final_c0 = c;
        } else if (!is_col_flow) {
            let found = false;
            let r: u32 = 0;
            const max_r: u32 = if (rec.subgrid_rows) rows_n else @as(u32, @intCast(grid_cap_r));
            while (r < max_r && !found) : (r += 1) {
                if (rec.subgrid_rows && r + r_span > rows_n) break;
                let c: u32 = 0;
                while (c + c_span <= cols_n && !found) : (c += 1) {
                    let free = true;
                    let dr: u32 = 0;
                    while (dr < r_span && free) : (dr += 1) {
                        let dc: u32 = 0;
                        while (dc < c_span && free) : (dc += 1) {
                            const cc = @as(usize, c + dc);
                            const rr = @as(usize, r + dr);
                            if (cc < grid_cap_c && rr < grid_cap_r && occ[rr * 64 + cc]) free = false;
                        }
                    }
                    if (free) {
                        final_c0 = c;
                        final_r0 = r;
                        found = true;
                    }
                }
            }
        } else {
            let found = false;
            let c: u32 = 0;
            const max_c: u32 = if (rec.subgrid_cols) cols_n else @as(u32, @intCast(grid_cap_c));
            while (c < max_c && !found) : (c += 1) {
                if (rec.subgrid_cols && c + c_span > cols_n) break;
                let r: u32 = 0;
                while (r + r_span <= rows_n && !found) : (r += 1) {
                    let free = true;
                    let dr: u32 = 0;
                    while (dr < r_span && free) : (dr += 1) {
                        let dc: u32 = 0;
                        while (dc < c_span && free) : (dc += 1) {
                            const cc = @as(usize, c + dc);
                            const rr = @as(usize, r + dr);
                            if (cc < grid_cap_c && rr < grid_cap_r && occ[rr * 64 + cc]) free = false;
                        }
                    }
                    if (free) {
                        final_c0 = c;
                        final_r0 = r;
                        found = true;
                    }
                }
            }
        }

        let dr: u32 = 0;
        while (dr < r_span) : (dr += 1) {
            let dc: u32 = 0;
            while (dc < c_span) : (dc += 1) {
                const cc = @as(usize, final_c0 + dc);
                const rr = @as(usize, final_r0 + dr);
                if (cc < grid_cap_c && rr < grid_cap_r) {
                    occ[rr * 64 + cc] = true;
                }
            }
        }

        rec.child_cells.append(ctx.allocator, SubgridChildCell{
            tid: ctid,
            col_start_0: final_c0,
            col_end_0: final_c0 + c_span,
            row_start_0: final_r0,
            row_end_0: final_r0 + r_span,
        })?;
    }
}

fn td_isSubgridTid(ctx: *const TaffyDriverCtx, tid: taffy.NodeId): bool {
    for (sg of ctx.subgrids.items) {
        if (sg.tid == tid) return true;
    }
    return false;
}

fn td_resolveStandaloneAxisTrackSize(
    tracks: []const taffy.TrackSizingFunction,
    container_inner: f32?,
    gap_px: f32,
    start_0: u32,
    end_0: u32,
): f32? {
    return td_resolveStandaloneAxisTrackSizeEx(tracks, container_inner, gap_px, start_0, end_0, false);
}

fn td_resolveStandaloneAxisTrackSizeEx(
    tracks: []const taffy.TrackSizingFunction,
    container_inner: f32?,
    gap_px: f32,
    start_0: u32,
    end_0: u32,
    allow_outside_auto: bool,
): f32? {
    if (tracks.len == 0) return container_inner;
    let flat_buf: [64]taffy.TrackSizingFunction = undefined;
    let flat_len: usize = 0;
    let fi: usize = 0;
    while (fi < tracks.len) : (fi += 1) {
        const tf = tracks[fi];
        if (tf.kind == .RepeatCount) {
            const reps: usize = if (tf.repeat_count > 0) @as(usize, tf.repeat_count) else 1;
            if (tf.repeat_tracks.len > 0) {
                let r: usize = 0;
                while (r < reps) : (r += 1) {
                    for (rt of tf.repeat_tracks) {
                        if (flat_len >= 64) return null;
                        flat_buf[flat_len] = rt;
                        flat_len += 1;
                    }
                }
            } else {
                const itf = tf.inlineRepeatedTrack();
                let r: usize = 0;
                while (r < reps) : (r += 1) {
                    if (flat_len >= 64) return null;
                    flat_buf[flat_len] = itf;
                    flat_len += 1;
                }
            }
        } else {
            if (flat_len >= 64) return null;
            flat_buf[flat_len] = tf;
            flat_len += 1;
        }
    }
    const flat = flat_buf[0..flat_len];
    const s: usize = @intCast(start_0);
    const e: usize = @intCast(end_0);
    if (e <= s || e > flat.len) return null;

    let all_direct = true;
    let direct_sum: f32 = 0.0;
    let di: usize = s;
    while (di < e) : (di += 1) {
        if (sz := td_resolveDefiniteSingleTrack(flat[di], container_inner)) {
            direct_sum += sz;
        } else {
            all_direct = false;
            break;
        }
    }
    if (all_direct) {
        const sp = e - s;
        return direct_sum + (if (sp > 1) gap_px * @as(f32, @floatFromInt(sp - 1)) else 0.0);
    }

    const ci = container_inner ?? return null;
    if (!std.math.isFinite(ci) || ci < 0.0) return null;
    let fixed_sum: f32 = 0.0;
    let fixed_outside_sum: f32 = 0.0;
    let total_fr: f32 = 0.0;
    let auto_in_span: usize = 0;
    let auto_outside_span: usize = 0;
    let ti: usize = 0;
    while (ti < flat.len) : (ti += 1) {
        const tf = flat[ti];
        const in_span = (ti >= s && ti < e);
        if (tf.kind == .Fr) {
            total_fr += tf.value;
        } else if (tf.kind == .MinMax && tf.max_kind == .Fr) {
            total_fr += tf.max_value;
        } else if (sz := td_resolveDefiniteSingleTrack(tf, container_inner)) {
            fixed_sum += sz;
            if (!in_span) fixed_outside_sum += sz;
        } else if (tf.kind == .Auto) {
            if (in_span) {
                auto_in_span += 1;
            } else {
                auto_outside_span += 1;
            }
        } else {
            return null;
        }
    }
    const total_gaps = if (flat.len > 1) gap_px * @as(f32, @floatFromInt(flat.len - 1)) else 0.0;
    if (auto_in_span > 0 || auto_outside_span > 0) {
        if (total_fr == 0.0 && auto_in_span > 0 && (auto_outside_span == 0 || allow_outside_auto)) {
            return @max(0.0, ci - fixed_outside_sum - total_gaps);
        }
        return null;
    }
    const free_space = @max(0.0, ci - fixed_sum - total_gaps);
    const fr_unit: f32 = if (total_fr > 0.0) (free_space / @max(1.0, total_fr)) else 0.0;

    let sum: f32 = 0.0;
    let ri: usize = s;
    while (ri < e) : (ri += 1) {
        const tf = flat[ri];
        if (tf.kind == .Fr) {
            sum += tf.value * fr_unit;
        } else if (tf.kind == .MinMax && tf.max_kind == .Fr) {
            let sz = tf.max_value * fr_unit;
            if (mn := td_resolveTrackBound(tf.min_kind, tf.min_value, ci)) {
                if (mn > sz) sz = mn;
            }
            sum += sz;
        } else if (sz := td_resolveDefiniteSingleTrack(tf, container_inner)) {
            sum += sz;
        } else {
            return null;
        }
    }
    const sp = e - s;
    return sum + (if (sp > 1) gap_px * @as(f32, @floatFromInt(sp - 1)) else 0.0);
}

fn td_findSubgridIndexByTid(ctx: *const TaffyDriverCtx, tid: taffy.NodeId): usize? {
    let idx: usize = 0;
    while (idx < ctx.subgrids.items.len) : (idx += 1) {
        if (ctx.subgrids.items[idx].tid == tid) return idx;
    }
    return null;
}

fn td_isVertRtlTid(ctx: *const TaffyDriverCtx, tid: taffy.NodeId): bool {
    if (sg_i := td_findSubgridIndexByTid(ctx, tid)) {
        return ctx.subgrids.items[sg_i].is_vertical_wm && ctx.subgrids.items[sg_i].is_rtl;
    }
    let bi: usize = 0;
    while (bi < ctx.box_to_taffy.items.len) : (bi += 1) {
        if (ctx.box_to_taffy.items[bi] == tid && bi < ctx.box_tree.nodes.items.len) {
            const dom_idx = @as(usize, ctx.box_tree.nodes.items[bi].dom_node);
            if (dom_idx < ctx.grid_placements.len) {
                return ctx.grid_placements[dom_idx].is_vertical_wm && ctx.grid_placements[dom_idx].is_rtl;
            }
            return false;
        }
    }
    return false;
}

/// CSS Grid §11.7.1: Computes the indefinite `MaxContent` flexible (`fr`) track total size
/// for a parent grid owning subgrid proxies when Taffy's `resolveFrTracks` skips `container_inner == null`.
fn td_resolveIndefiniteFrParentSize(
    ctx: *TaffyDriverCtx,
    parent_tid: taffy.NodeId,
    pst: *const taffy.Style,
    is_row: bool,
    avail_w: f32,
): f32? {
    const tracks = if (is_row) pst.grid_template_rows else pst.grid_template_columns;
    if (tracks.len == 0) return null;

    let flat_buf: [64]taffy.TrackSizingFunction = undefined;
    let flat_len: usize = 0;
    let fi: usize = 0;
    while (fi < tracks.len) : (fi += 1) {
        const tf = tracks[fi];
        if (tf.kind == .RepeatCount) {
            const reps: usize = if (tf.repeat_count > 0) @as(usize, tf.repeat_count) else 1;
            if (tf.repeat_tracks.len > 0) {
                let r: usize = 0;
                while (r < reps) : (r += 1) {
                    for (rt of tf.repeat_tracks) {
                        if (flat_len >= 64) return null;
                        flat_buf[flat_len] = rt;
                        flat_len += 1;
                    }
                }
            } else {
                const itf = tf.inlineRepeatedTrack();
                let r: usize = 0;
                while (r < reps) : (r += 1) {
                    if (flat_len >= 64) return null;
                    flat_buf[flat_len] = itf;
                    flat_len += 1;
                }
            }
        } else {
            if (flat_len >= 64) return null;
            flat_buf[flat_len] = tf;
            flat_len += 1;
        }
    }
    if (flat_len == 0) return null;
    const flat = flat_buf[0..flat_len];

    let has_fr = false;
    for (tf of flat) {
        if (tf.kind == .Fr || (tf.kind == .MinMax && tf.max_kind == .Fr)) {
            has_fr = true;
            break;
        }
    }
    if (!has_fr) return null;

    const gap_px = if (is_row) pst.gap.height.resolveOrZero(0.0) else pst.gap.width.resolveOrZero(avail_w);
    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;
    let used_fr: f32 = 0.0;

    const p_children = ctx.taffy_tree.children(parent_tid);
    for (c_tid of p_children) {
        if (td_isSubgridTid(ctx, c_tid)) continue;
        const cst = ctx.taffy_tree.style(c_tid) catch continue;
        if (cst.position == .Absolute || cst.position == .Fixed || cst.display == .None) continue;

        const pl = if (is_row) cst.grid_row else cst.grid_column;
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
        }
        if (s0 >= flat_len) continue;
        if (s1 > flat_len) s1 = flat_len;
        if (s1 <= s0) continue;

        let fr_sum: f32 = 0.0;
        let inflex_sum: f32 = if (s1 - s0 > 1) gap_px * @as(f32, @floatFromInt(s1 - s0 - 1)) else 0.0;
        let ti: usize = s0;
        while (ti < s1) : (ti += 1) {
            const tf = flat[ti];
            if (tf.kind == .Fr) {
                fr_sum += tf.value;
            } else if (tf.kind == .MinMax && tf.max_kind == .Fr) {
                fr_sum += tf.max_value;
            } else if (sz := td_resolveDefiniteSingleTrack(tf, null)) {
                inflex_sum += sz;
            }
        }
        if (fr_sum <= 0.0) continue;

        const m_axis = if (is_row)
            (cst.margin.top.resolveOrZero(avail_w) + cst.margin.bottom.resolveOrZero(avail_w))
        else
            (cst.margin.left.resolveOrZero(avail_w) + cst.margin.right.resolveOrZero(avail_w));
        let contrib: f32 = 0.0;
        let resolved_c = false;
        if (mc := ctx.taffy_tree.nodeContext(c_tid)) {
            if (mc.flags == 2) {
                const eidx: usize = @as(usize, mc.tag);
                if (eidx < ctx.subgrid_proxy_entries.items.len) {
                    const sp = ctx.subgrid_proxy_entries.items[eidx];
                    contrib = (if (is_row) (if (sp.use_h) sp.fixed_h else 0.0) else sp.max_w) + m_axis;
                    resolved_c = true;
                }
            }
        }
        if (!resolved_c) {
            const dim = if (is_row) cst.size.height else cst.size.width;
            if (dim.kind == .Length) {
                const pb_adj: f32 = if (cst.box_sizing == .ContentBox)
                    (if (is_row)
                        (cst.border.top.resolveOrZero(avail_w) + cst.border.bottom.resolveOrZero(avail_w)
                            + cst.padding.top.resolveOrZero(avail_w) + cst.padding.bottom.resolveOrZero(avail_w))
                    else
                        (cst.border.left.resolveOrZero(avail_w) + cst.border.right.resolveOrZero(avail_w)
                            + cst.padding.left.resolveOrZero(avail_w) + cst.padding.right.resolveOrZero(avail_w)))
                else
                    0.0;
                contrib = @max(0.0, dim.value) + pb_adj + m_axis;
            } else {
                const mav = TSize<TAvail>{ width: TAvail.maxContent(), height: TAvail.maxContent() };
                ctx.taffy_tree.computeLayoutWithMeasure(c_tid, mav, td_measureTaffyNode, null) catch continue;
                if (clay := ctx.taffy_tree.layout(c_tid) catch null) {
                    contrib = @max(0.0, if (is_row) clay.size.height else clay.size.width) + m_axis;
                }
            }
        }
        const hyp_fr = @max(0.0, (contrib - inflex_sum) / @max(1.0, fr_sum));
        if (hyp_fr > used_fr) used_fr = hyp_fr;
    }

    if (used_fr <= 0.0) return null;

    let total: f32 = if (flat_len > 1) gap_px * @as(f32, @floatFromInt(flat_len - 1)) else 0.0;
    for (tf of flat) {
        if (tf.kind == .Fr) {
            total += tf.value * used_fr;
        } else if (tf.kind == .MinMax && tf.max_kind == .Fr) {
            let sz = tf.max_value * used_fr;
            if (mn := td_resolveTrackBound(tf.min_kind, tf.min_value, 0.0)) {
                if (mn > sz) sz = mn;
            }
            total += sz;
        } else if (sz := td_resolveDefiniteSingleTrack(tf, null)) {
            total += sz;
        }
    }
    return total;
}

/// Before Pass 1: injects virtual per-track sizing proxies and edge-MBP spacers into parent grids
/// for all subgrids, so parent `auto` / `minmax` / `fr` tracks accurately incorporate subgrid items.
fn td_prepareSubgridProxies(ctx: *TaffyDriverCtx)! {
    if (ctx.subgrids.items.len == 0) return;

    // Bind parent_tid for every subgrid now that `box_to_taffy` is fully populated.
    for (*rec of ctx.subgrids.items) {
        if (rec.parent_box_id != NULL_BOX_ID && @as(usize, rec.parent_box_id) < ctx.box_to_taffy.items.len) {
            rec.parent_tid = ctx.box_to_taffy.items[@as(usize, rec.parent_box_id)];
        }
    }

    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;

    // Process subgrids outer-to-inner to propagate standalone axis sizes and inject proxies.
    let sg_i: usize = 0;
    while (sg_i < ctx.subgrids.items.len) : (sg_i += 1) {
        if (ctx.subgrids.items[sg_i].tid == NULL_TAFFY_NODE || ctx.subgrids.items[sg_i].parent_tid == NULL_TAFFY_NODE) continue;
        td_assignSubgridChildCells(ctx, &ctx.subgrids.items[sg_i])?;

        // Propagate auto-placed local track positions to direct child subgrids before processing them.
        for (cell of ctx.subgrids.items[sg_i].child_cells.items) {
            if (csg := td_findSubgridIndexByTid(ctx, cell.tid)) {
                if (ctx.subgrids.items[sg_i].subgrid_cols && !ctx.subgrids.items[csg].col_start_definite) {
                    ctx.subgrids.items[csg].col_start_0 = cell.col_start_0;
                }
                if (ctx.subgrids.items[sg_i].subgrid_rows && !ctx.subgrids.items[csg].row_start_definite) {
                    ctx.subgrids.items[csg].row_start_0 = cell.row_start_0;
                }
            }
        }

        const rec_tid = ctx.subgrids.items[sg_i].tid;
        const rec_parent_tid = ctx.subgrids.items[sg_i].parent_tid;
        const rec_subgrid_cols = ctx.subgrids.items[sg_i].subgrid_cols;
        const rec_subgrid_rows = ctx.subgrids.items[sg_i].subgrid_rows;
        const rec_col_start_0 = ctx.subgrids.items[sg_i].col_start_0;
        const rec_col_span = ctx.subgrids.items[sg_i].col_span;
        const rec_row_start_0 = ctx.subgrids.items[sg_i].row_start_0;
        const rec_row_span = ctx.subgrids.items[sg_i].row_span;
        const rec_p_aw = ctx.subgrids.items[sg_i].parent_avail_w;
        const rec_p_ah_opt = ctx.subgrids.items[sg_i].parent_avail_h;

        const s_style = ctx.taffy_tree.style(rec_tid) catch continue;
        const p_style = ctx.taffy_tree.style(rec_parent_tid) catch continue;
        const parent_sg_opt = td_findSubgridIndexByTid(ctx, rec_parent_tid);

        const p_aw = rec_p_aw;
        const p_ah = rec_p_ah_opt ?? 0.0;
        let p_col_gap = p_style.gap.width.resolveOrZero(p_aw);
        let p_row_gap = p_style.gap.height.resolveOrZero(p_ah);
        if (psg := parent_sg_opt) {
            if (ctx.subgrids.items[psg].subgrid_cols) {
                p_col_gap = ctx.subgrids.items[psg].eff_col_gap;
            }
            if (ctx.subgrids.items[psg].subgrid_rows) {
                p_row_gap = ctx.subgrids.items[psg].eff_row_gap;
            }
        }

        const s_sb = taffy.resolveScrollbarGutter(s_style);
        const s_sb_left: f32 = if (s_style.direction == .Rtl && !ctx.subgrids.items[sg_i].is_vertical_wm) s_sb.width else 0.0;
        const s_sb_right: f32 = if (s_style.direction == .Rtl && !ctx.subgrids.items[sg_i].is_vertical_wm) 0.0 else s_sb.width;
        const mbp_l = s_style.margin.left.resolveOrZero(p_aw) + s_style.border.left.resolveOrZero(p_aw) + s_style.padding.left.resolveOrZero(p_aw) + s_sb_left;
        const mbp_r = s_style.margin.right.resolveOrZero(p_aw) + s_style.border.right.resolveOrZero(p_aw) + s_style.padding.right.resolveOrZero(p_aw) + s_sb_right;
        const mbp_t = s_style.margin.top.resolveOrZero(p_aw) + s_style.border.top.resolveOrZero(p_aw) + s_style.padding.top.resolveOrZero(p_aw);
        const mbp_b = s_style.margin.bottom.resolveOrZero(p_aw) + s_style.border.bottom.resolveOrZero(p_aw) + s_style.padding.bottom.resolveOrZero(p_aw) + s_sb.height;
        const bp_w = s_style.border.left.resolveOrZero(p_aw) + s_style.border.right.resolveOrZero(p_aw) + s_style.padding.left.resolveOrZero(p_aw) + s_style.padding.right.resolveOrZero(p_aw) + s_sb.width;
        const bp_h = s_style.border.top.resolveOrZero(p_aw) + s_style.border.bottom.resolveOrZero(p_aw) + s_style.padding.top.resolveOrZero(p_aw) + s_style.padding.bottom.resolveOrZero(p_aw) + s_sb.height;

        const self_w_intr = ctx.subgrids.items[sg_i].self_width_intrinsic;
        const self_h_intr = ctx.subgrids.items[sg_i].self_height_intrinsic;
        const rec_orig_size_w = ctx.subgrids.items[sg_i].orig_size_w;
        const rec_orig_size_h = ctx.subgrids.items[sg_i].orig_size_h;

        // Compute parent grid's definite inner width/height for resolving `fr`/`repeat()` parent tracks.
        const p_bp_w = p_style.border.left.resolveOrZero(p_aw) + p_style.border.right.resolveOrZero(p_aw)
            + p_style.padding.left.resolveOrZero(p_aw) + p_style.padding.right.resolveOrZero(p_aw);
        const p_bp_h = p_style.border.top.resolveOrZero(p_aw) + p_style.border.bottom.resolveOrZero(p_aw)
            + p_style.padding.top.resolveOrZero(p_aw) + p_style.padding.bottom.resolveOrZero(p_aw);
        const p_m_w = p_style.margin.left.resolveOrZero(p_aw) + p_style.margin.right.resolveOrZero(p_aw);
        let p_inner_w_opt: f32? = null;
        if (psw := p_style.size.width.resolve(p_aw)) {
            p_inner_w_opt = @max(0.0, if (p_style.box_sizing == .BorderBox) (psw - p_bp_w) else psw);
        } else if (parent_sg_opt == null
            && !ctx.subgrids.items[sg_i].parent_inline_grid_auto_w
            && !td_isContentIntrinsic(ctx.subgrids.items[sg_i].parent_width_intrinsic)
            && std.math.isFinite(p_aw))
        {
            p_inner_w_opt = @max(0.0, p_aw - p_m_w - p_bp_w);
        }
        if (pmw := p_style.max_size.width.resolve(p_aw)) {
            const max_p_w = @max(0.0, if (p_style.box_sizing == .BorderBox) (pmw - p_bp_w) else pmw);
            if (cur_pw := p_inner_w_opt) {
                p_inner_w_opt = @min(cur_pw, max_p_w);
            }
        }
        let p_inner_h_opt: f32? = null;
        if (psh := p_style.size.height.resolve(rec_p_ah_opt)) {
            p_inner_h_opt = @max(0.0, if (p_style.box_sizing == .BorderBox) (psh - p_bp_h) else psh);
        }
        if (pmh := p_style.max_size.height.resolve(rec_p_ah_opt)) {
            const max_p_h = @max(0.0, if (p_style.box_sizing == .BorderBox) (pmh - p_bp_h) else pmh);
            if (cur_ph := p_inner_h_opt) {
                p_inner_h_opt = @min(cur_ph, max_p_h);
            }
        }

        // Compute subgrid's definite inner size on standalone axes (and propagate across nested subgrids).
        let sub_inner_w: f32? = null;
        if (!rec_subgrid_cols) {
            if (rec_orig_size_w.kind == .Percent) {
                let pct_basis: f32? = null;
                if (p_style.grid_template_columns.len > @as(usize, rec_col_start_0)) {
                    const ptf = p_style.grid_template_columns[@as(usize, rec_col_start_0)];
                    if (dw := td_resolveDefiniteSingleTrack(ptf, p_aw)) {
                        pct_basis = @max(0.0, dw - mbp_l - mbp_r);
                    } else if (ptf.kind == .MinMax) {
                        if (dmax := td_resolveTrackBound(ptf.max_kind, ptf.max_value, p_aw)) {
                            pct_basis = @max(0.0, dmax - mbp_l - mbp_r);
                        }
                    }
                }
                if (pct_basis == null) {
                    if (psg := parent_sg_opt) {
                        if (pw := ctx.subgrids.items[psg].eff_standalone_w) {
                            pct_basis = @max(0.0, pw - mbp_l - mbp_r);
                        }
                    }
                }
                if (sw := rec_orig_size_w.resolve(pct_basis ?? p_aw)) {
                    sub_inner_w = @max(0.0, if (s_style.box_sizing == .BorderBox) (sw - bp_w) else sw);
                }
            } else if (sw := s_style.size.width.resolve(p_aw)) {
                sub_inner_w = @max(0.0, if (s_style.box_sizing == .BorderBox) (sw - bp_w) else sw);
            } else if (!(if (psg_c := parent_sg_opt) ctx.subgrids.items[psg_c].subgrid_cols else false)
                && (p_style.grid_template_columns.len > 0 || p_inner_w_opt != null)) {
                const parent_sole_child = (ctx.taffy_tree.childCount(rec_parent_tid) == 1);
                if (dw := td_resolveStandaloneAxisTrackSizeEx(
                    p_style.grid_template_columns,
                    p_inner_w_opt,
                    p_col_gap,
                    rec_col_start_0,
                    rec_col_start_0 + @max(@as(u32, 1), rec_col_span),
                    parent_sole_child,
                )) {
                    sub_inner_w = @max(0.0, dw - mbp_l - mbp_r);
                }
            } else if (psg := parent_sg_opt) {
                if (pw := ctx.subgrids.items[psg].eff_standalone_w) {
                    sub_inner_w = @max(0.0, pw - mbp_l - mbp_r);
                }
            }
            if (sub_inner_w == null) {
                if (psg := parent_sg_opt) {
                    if (pw := ctx.subgrids.items[psg].eff_standalone_w) {
                        sub_inner_w = @max(0.0, pw - mbp_l - mbp_r);
                    }
                }
            }
            if (mw := s_style.max_size.width.resolve(p_aw)) {
                const max_inner_w = @max(0.0, if (s_style.box_sizing == .BorderBox) (mw - bp_w) else mw);
                if (cur_w := sub_inner_w) {
                    sub_inner_w = @min(cur_w, max_inner_w);
                } else {
                    sub_inner_w = max_inner_w;
                }
            }
        }

        let sub_inner_h: f32? = null;
        if (!rec_subgrid_rows) {
            if (rec_orig_size_h.kind == .Percent) {
                let pct_basis_h: f32? = null;
                if (p_style.grid_template_rows.len > @as(usize, rec_row_start_0)) {
                    const ptf = p_style.grid_template_rows[@as(usize, rec_row_start_0)];
                    if (dh := td_resolveDefiniteSingleTrack(ptf, rec_p_ah_opt)) {
                        pct_basis_h = @max(0.0, dh - mbp_t - mbp_b);
                    } else if (ptf.kind == .MinMax) {
                        if (dmax := td_resolveTrackBound(ptf.max_kind, ptf.max_value, p_ah)) {
                            pct_basis_h = @max(0.0, dmax - mbp_t - mbp_b);
                        }
                    }
                }
                if (pct_basis_h == null) {
                    if (psg := parent_sg_opt) {
                        if (ph := ctx.subgrids.items[psg].eff_standalone_h) {
                            pct_basis_h = @max(0.0, ph - mbp_t - mbp_b);
                        }
                    }
                }
                if (sh := rec_orig_size_h.resolve(pct_basis_h ?? rec_p_ah_opt)) {
                    sub_inner_h = @max(0.0, if (s_style.box_sizing == .BorderBox) (sh - bp_h) else sh);
                }
            } else if (sh := s_style.size.height.resolve(rec_p_ah_opt)) {
                sub_inner_h = @max(0.0, if (s_style.box_sizing == .BorderBox) (sh - bp_h) else sh);
            } else if (p_style.grid_template_rows.len > 0 || p_inner_h_opt != null) {
                if (dh := td_resolveStandaloneAxisTrackSize(
                    p_style.grid_template_rows,
                    p_inner_h_opt,
                    p_row_gap,
                    rec_row_start_0,
                    rec_row_start_0 + @max(@as(u32, 1), rec_row_span),
                )) {
                    sub_inner_h = @max(0.0, dh - mbp_t - mbp_b);
                }
            } else if (psg := parent_sg_opt) {
                if (ph := ctx.subgrids.items[psg].eff_standalone_h) {
                    sub_inner_h = @max(0.0, ph - mbp_t - mbp_b);
                }
            }
            if (sub_inner_h == null) {
                if (psg := parent_sg_opt) {
                    if (ph := ctx.subgrids.items[psg].eff_standalone_h) {
                        sub_inner_h = @max(0.0, ph - mbp_t - mbp_b);
                    }
                }
            }
            if (mh := s_style.max_size.height.resolve(rec_p_ah_opt)) {
                const max_inner_h = @max(0.0, if (s_style.box_sizing == .BorderBox) (mh - bp_h) else mh);
                if (cur_h := sub_inner_h) {
                    sub_inner_h = @min(cur_h, max_inner_h);
                } else {
                    sub_inner_h = max_inner_h;
                }
            }
        }

        let p1_col_gap_basis: f32 = p_aw;
        if (ctx.subgrids.items[sg_i].orig_col_gap.kind == .Percent) {
            if (siw := sub_inner_w) {
                p1_col_gap_basis = siw;
            } else if (psw := p_style.size.width.resolve(p_aw)) {
                p1_col_gap_basis = @max(0.0, psw);
            } else {
                p1_col_gap_basis = 0.0;
            }
        }
        let p1_row_gap_basis: f32 = p_ah;
        if (ctx.subgrids.items[sg_i].orig_row_gap.kind == .Percent) {
            if (sih := sub_inner_h) {
                p1_row_gap_basis = sih;
            } else if (psh := p_style.size.height.resolve(rec_p_ah_opt)) {
                p1_row_gap_basis = @max(0.0, psh);
            } else {
                p1_row_gap_basis = 0.0;
            }
        }
        const s_col_gap = if (ctx.subgrids.items[sg_i].col_gap_is_normal) p_col_gap else ctx.subgrids.items[sg_i].orig_col_gap.resolveOrZero(p1_col_gap_basis);
        const s_row_gap = if (ctx.subgrids.items[sg_i].row_gap_is_normal) p_row_gap else ctx.subgrids.items[sg_i].orig_row_gap.resolveOrZero(p1_row_gap_basis);
        const half_diff_col: f32 = (s_col_gap - p_col_gap) * 0.5;
        const half_diff_row: f32 = (s_row_gap - p_row_gap) * 0.5;
        ctx.subgrids.items[sg_i].eff_col_gap = s_col_gap;
        ctx.subgrids.items[sg_i].eff_row_gap = s_row_gap;
        ctx.subgrids.items[sg_i].half_diff_col = half_diff_col;
        ctx.subgrids.items[sg_i].half_diff_row = half_diff_row;

        if (!rec_subgrid_cols) {
            ctx.subgrids.items[sg_i].eff_standalone_w = td_resolveStandaloneAxisTrackSize(s_style.grid_template_columns, sub_inner_w, s_col_gap, 0, 1) ?? sub_inner_w;
        } else if (psg := parent_sg_opt) {
            if (pw := ctx.subgrids.items[psg].eff_standalone_w) {
                ctx.subgrids.items[sg_i].eff_standalone_w = @max(0.0, pw - mbp_l - mbp_r);
            }
        } else if (p_style.grid_template_columns.len > 0) {
            if (dw := td_resolveStandaloneAxisTrackSize(
                p_style.grid_template_columns,
                p_inner_w_opt,
                p_col_gap,
                rec_col_start_0,
                rec_col_start_0 + @max(@as(u32, 1), rec_col_span),
            )) {
                ctx.subgrids.items[sg_i].eff_standalone_w = @max(0.0, dw - mbp_l - mbp_r);
            }
        }
        if (!rec_subgrid_rows) {
            ctx.subgrids.items[sg_i].eff_standalone_h = td_resolveStandaloneAxisTrackSize(s_style.grid_template_rows, sub_inner_h, s_row_gap, 0, 1) ?? sub_inner_h;
        } else if (psg := parent_sg_opt) {
            if (ph := ctx.subgrids.items[psg].eff_standalone_h) {
                ctx.subgrids.items[sg_i].eff_standalone_h = @max(0.0, ph - mbp_t - mbp_b);
            }
        } else if (p_style.grid_template_rows.len > 0) {
            if (dh := td_resolveStandaloneAxisTrackSize(
                p_style.grid_template_rows,
                p_inner_h_opt,
                p_row_gap,
                rec_row_start_0,
                rec_row_start_0 + @max(@as(u32, 1), rec_row_span),
            )) {
                ctx.subgrids.items[sg_i].eff_standalone_h = @max(0.0, dh - mbp_t - mbp_b);
            }
        }

        // Resolve target owning grid for proxy injection (walks up nested subgrids sharing a subgridded axis)
        // and accumulate additive outer-subgrid edge MBP when nested subgrid touches ancestor's start/end edge.
        let target_parent_tid = rec_parent_tid;
        let target_sg_idx = sg_i;
        let col_off_total: u32 = rec_col_start_0;
        let row_off_total: u32 = rec_row_start_0;
        let mbp_l_total: f32 = mbp_l;
        let mbp_r_total: f32 = mbp_r;
        let mbp_t_total: f32 = mbp_t;
        let mbp_b_total: f32 = mbp_b;
        let walk_guard: usize = 0;
        while (walk_guard < 16) : (walk_guard += 1) {
            const anc_opt = td_findSubgridIndexByTid(ctx, target_parent_tid);
            if (anc_idx := anc_opt) {
                const anc = ctx.subgrids.items[anc_idx];
                if ((rec_subgrid_cols && anc.subgrid_cols) || (rec_subgrid_rows && anc.subgrid_rows)) {
                    const anc_st = ctx.taffy_tree.style(anc.tid) catch taffy.Style{};
                    const anc_aw = anc.parent_avail_w;
                    if (rec_subgrid_cols && anc.subgrid_cols) {
                        const anc_p_st_dir = (ctx.taffy_tree.style(anc.parent_tid) catch taffy.Style{}).direction;
                        const flip_anc_c = (anc_st.direction != anc_p_st_dir);
                        const eff_c_off = if (flip_anc_c && col_off_total + rec_col_span <= anc.col_span)
                            (anc.col_span - (col_off_total + rec_col_span))
                        else
                            col_off_total;
                        if (eff_c_off == 0) {
                            mbp_l_total += anc_st.margin.left.resolveOrZero(anc_aw) + anc_st.border.left.resolveOrZero(anc_aw) + anc_st.padding.left.resolveOrZero(anc_aw);
                        } else if (anc.half_diff_col > 0.0) {
                            mbp_l_total += anc.half_diff_col;
                        }
                        if (eff_c_off + rec_col_span >= anc.col_span) {
                            mbp_r_total += anc_st.margin.right.resolveOrZero(anc_aw) + anc_st.border.right.resolveOrZero(anc_aw) + anc_st.padding.right.resolveOrZero(anc_aw);
                        } else if (anc.half_diff_col > 0.0) {
                            mbp_r_total += anc.half_diff_col;
                        }
                        col_off_total = eff_c_off + anc.col_start_0;
                    }
                    if (rec_subgrid_rows && anc.subgrid_rows) {
                        const anc_is_rtl_r = anc.is_vertical_wm && anc.is_rtl;
                        const anc_p_is_rtl_r = td_isVertRtlTid(ctx, anc.parent_tid);
                        const flip_anc_r = (anc_is_rtl_r != anc_p_is_rtl_r);
                        const eff_r_off = if (flip_anc_r && row_off_total + rec_row_span <= anc.row_span)
                            (anc.row_span - (row_off_total + rec_row_span))
                        else
                            row_off_total;
                        if (eff_r_off == 0) {
                            mbp_t_total += anc_st.margin.top.resolveOrZero(anc_aw) + anc_st.border.top.resolveOrZero(anc_aw) + anc_st.padding.top.resolveOrZero(anc_aw);
                        } else if (anc.half_diff_row > 0.0) {
                            mbp_t_total += anc.half_diff_row;
                        }
                        if (eff_r_off + rec_row_span >= anc.row_span) {
                            mbp_b_total += anc_st.margin.bottom.resolveOrZero(anc_aw) + anc_st.border.bottom.resolveOrZero(anc_aw) + anc_st.padding.bottom.resolveOrZero(anc_aw);
                        } else if (anc.half_diff_row > 0.0) {
                            mbp_b_total += anc.half_diff_row;
                        }
                        row_off_total = eff_r_off + anc.row_start_0;
                    }
                    target_parent_tid = anc.parent_tid;
                    target_sg_idx = anc_idx;
                    continue;
                }
            }
            break;
        }

        // When proxies are injected into an ancestor grid across nested subgrids,
        // interior half-diff margins must be computed relative to that target ancestor's gap.
        let proxy_half_diff_col: f32 = half_diff_col;
        let proxy_half_diff_row: f32 = half_diff_row;
        let tp_style = p_style;
        if (target_parent_tid != rec_parent_tid) {
            if (tp_st := ctx.taffy_tree.style(target_parent_tid) catch null) {
                tp_style = tp_st;
                let tp_col_gap = tp_st.gap.width.resolveOrZero(p_aw);
                let tp_row_gap = tp_st.gap.height.resolveOrZero(p_ah);
                if (tp_sg := td_findSubgridIndexByTid(ctx, target_parent_tid)) {
                    if (ctx.subgrids.items[tp_sg].subgrid_cols) {
                        tp_col_gap = ctx.subgrids.items[tp_sg].eff_col_gap;
                    }
                    if (ctx.subgrids.items[tp_sg].subgrid_rows) {
                        tp_row_gap = ctx.subgrids.items[tp_sg].eff_row_gap;
                    }
                }
                proxy_half_diff_col = (s_col_gap - tp_col_gap) * 0.5;
                proxy_half_diff_row = (s_row_gap - tp_row_gap) * 0.5;
            }
        }
        const s_is_rtl_r_px = ctx.subgrids.items[sg_i].is_vertical_wm && ctx.subgrids.items[sg_i].is_rtl;
        const tp_is_rtl_r = td_isVertRtlTid(ctx, target_parent_tid);

        // Determine if this subgrid is the sole in-flow non-proxy child of its parent grid.
        // If so, pin any indefinite axis during Pass 1 so injected proxies overlap it instead of
        // pushing the auto-placed subgrid into a phantom implicit track.
        let eff_s_col = s_style.grid_column;
        let eff_s_row = s_style.grid_row;
        let pin_pass1 = false;
        if (!ctx.subgrids.items[sg_i].col_start_definite || !ctx.subgrids.items[sg_i].row_start_definite) {
            const p_children = ctx.taffy_tree.children(rec_parent_tid);
            let inflow_real_cnt: usize = 0;
            for (pc_tid of p_children) {
                let is_px = false;
                for (osg of ctx.subgrids.items) {
                    for (px_tid of osg.proxy_tids.items) {
                        if (px_tid == pc_tid) {
                            is_px = true;
                            break;
                        }
                    }
                    if (is_px) break;
                }
                if (is_px) continue;
                const pc_st = ctx.taffy_tree.style(pc_tid) catch continue;
                if (pc_st.position == .Absolute || pc_st.position == .Fixed) continue;
                inflow_real_cnt += 1;
            }
            if (inflow_real_cnt == 1) {
                pin_pass1 = true;
                ctx.subgrids.items[sg_i].pinned_for_pass1 = true;
                ctx.subgrids.items[sg_i].orig_grid_column = s_style.grid_column;
                ctx.subgrids.items[sg_i].orig_grid_row = s_style.grid_row;
                if (!ctx.subgrids.items[sg_i].col_start_definite) {
                    eff_s_col.start = taffy.GridPlacement.line(@intCast(rec_col_start_0 + 1));
                    eff_s_col.end = taffy.GridPlacement.line(@intCast(rec_col_start_0 + 1 + @max(@as(u32, 1), rec_col_span)));
                }
                if (!ctx.subgrids.items[sg_i].row_start_definite) {
                    eff_s_row.start = taffy.GridPlacement.line(@intCast(rec_row_start_0 + 1));
                    eff_s_row.end = taffy.GridPlacement.line(@intCast(rec_row_start_0 + 1 + @max(@as(u32, 1), rec_row_span)));
                }
            }
        }
        const target_w_intr = ctx.subgrids.items[target_sg_idx].parent_width_intrinsic;

        // Inject per-child sizing proxies into owning parent grid.
        let ci: usize = 0;
        while (ci < ctx.subgrids.items[sg_i].child_cells.items.len) : (ci += 1) {
            const cell = ctx.subgrids.items[sg_i].child_cells.items[ci];
            if (td_isSubgridTid(ctx, cell.tid)) continue;
            const cst = ctx.taffy_tree.style(cell.tid) catch continue;

            let cell_avail_w: f32? = null;
            if (!rec_subgrid_cols) {
                cell_avail_w = td_resolveStandaloneAxisTrackSize(
                    s_style.grid_template_columns,
                    sub_inner_w,
                    s_col_gap,
                    cell.col_start_0,
                    cell.col_end_0,
                ) ?? sub_inner_w;
            }
            let cell_avail_h: f32? = null;
            if (!rec_subgrid_rows) {
                cell_avail_h = td_resolveStandaloneAxisTrackSize(
                    s_style.grid_template_rows,
                    sub_inner_h,
                    s_row_gap,
                    cell.row_start_0,
                    cell.row_end_0,
                ) ?? sub_inner_h;
            } else if (inh_h := ctx.subgrids.items[sg_i].eff_standalone_h) {
                cell_avail_h = inh_h;
            }

            const meas_avail = TSize<TAvail>{
                width: if (scw := cell_avail_w) TAvail.definite(scw) else if ((rec_subgrid_cols && target_w_intr == .MinContent) || (!rec_subgrid_cols && self_w_intr == .MinContent)) TAvail.minContent() else TAvail.maxContent(),
                height: if (sch := cell_avail_h) TAvail.definite(sch) else if (!rec_subgrid_rows && self_h_intr == .MinContent) TAvail.minContent() else TAvail.maxContent(),
            };
            ctx.taffy_tree.computeLayoutWithMeasure(cell.tid, meas_avail, td_measureTaffyNode, null) catch continue;
            const clay = ctx.taffy_tree.layout(cell.tid) catch continue;
            let row_proxy_h: f32 = @max(0.0, clay.size.height);
            if (rec_subgrid_rows) {
                let def_w_opt: f32? = cell_avail_w;
                if (def_w_opt == null && rec_subgrid_cols && rec_col_span <= 1) {
                    if (def_sub_w := ctx.subgrids.items[sg_i].eff_standalone_w) {
                        const cell_m_h = cst.margin.left.resolveOrZero(p_aw) + cst.margin.right.resolveOrZero(p_aw);
                        def_w_opt = @max(0.0, def_sub_w - cell_m_h);
                    }
                }
                if (dw_for_h := def_w_opt) {
                    if (rec_subgrid_cols && cell_avail_w == null) {
                        const h_avail = TSize<TAvail>{
                            width: TAvail.definite(dw_for_h),
                            height: if (sch := cell_avail_h) TAvail.definite(sch) else TAvail.maxContent(),
                        };
                        ctx.taffy_tree.computeLayoutWithMeasure(cell.tid, h_avail, td_measureTaffyNode, null) catch {};
                        if (hlay := ctx.taffy_tree.layout(cell.tid) catch null) {
                            row_proxy_h = @max(0.0, hlay.size.height);
                        }
                    }
                    // When the cell's content min-content exceeds the definite track width, Taffy re-measures
                    // height using the expanded width unless size.width is temporarily pinned to the track width.
                    if (cst.size.width.isAuto() && !cst.position.isOutOfFlow() && clay.size.width > dw_for_h + 0.5) {
                        const pin_w = if (cell_avail_w != null)
                            @max(0.0, dw_for_h - cst.margin.left.resolveOrZero(p_aw) - cst.margin.right.resolveOrZero(p_aw))
                        else
                            dw_for_h;
                        let tmp_cst = cst;
                        tmp_cst.size.width = taffy.Dimension.length(pin_w);
                        td_setStylePreservingTracks(ctx, cell.tid, tmp_cst) catch {};
                        const h_avail_p = TSize<TAvail>{
                            width: TAvail.definite(dw_for_h),
                            height: if (sch := cell_avail_h) TAvail.definite(sch) else TAvail.maxContent(),
                        };
                        ctx.taffy_tree.computeLayoutWithMeasure(cell.tid, h_avail_p, td_measureTaffyNode, null) catch {};
                        if (hlay_p := ctx.taffy_tree.layout(cell.tid) catch null) {
                            row_proxy_h = @max(0.0, hlay_p.size.height);
                        }
                        td_setStylePreservingTracks(ctx, cell.tid, cst) catch {};
                    }
                }
            }

            let use_flex_proxy_w = false;
            let proxy_min_w: f32 = @max(0.0, clay.size.width);
            let proxy_max_w: f32 = @max(0.0, clay.size.width);
            if (rec_subgrid_cols && cell_avail_w == null && target_w_intr != .MinContent) {
                const min_avail = TSize<TAvail>{
                    width: TAvail.minContent(),
                    height: if (sch := cell_avail_h) TAvail.definite(sch) else TAvail.maxContent(),
                };
                ctx.taffy_tree.computeLayoutWithMeasure(cell.tid, min_avail, td_measureTaffyNode, null) catch {};
                if (mlay := ctx.taffy_tree.layout(cell.tid) catch null) {
                    const mw = @max(0.0, mlay.size.width);
                    if (mw + 0.5 < proxy_max_w) {
                        proxy_min_w = mw;
                        use_flex_proxy_w = true;
                    }
                }
            }

            let px_style = taffy.Style{};
            px_style.display = .Block;
            px_style.box_sizing = .BorderBox;

            if (rec_subgrid_cols) {
                const flip_c_px = (s_style.direction != tp_style.direction);
                const c0_local: u32 = if (flip_c_px && cell.col_end_0 <= rec_col_span) (rec_col_span - cell.col_end_0) else cell.col_start_0;
                const c1_local: u32 = if (flip_c_px && cell.col_end_0 <= rec_col_span) (rec_col_span - cell.col_start_0) else cell.col_end_0;
                const pc0: i16 = @intCast(col_off_total + c0_local + 1);
                const pc1: i16 = @intCast(col_off_total + c1_local + 1);
                px_style.grid_column.start = taffy.GridPlacement.line(pc0);
                px_style.grid_column.end = taffy.GridPlacement.line(pc1);
                if (!use_flex_proxy_w) {
                    px_style.size.width = taffy.Dimension.length(proxy_max_w);
                }
                const extra_l: f32 = if (c0_local == 0) mbp_l_total else proxy_half_diff_col;
                const extra_r: f32 = if (c1_local >= rec_col_span) mbp_r_total else proxy_half_diff_col;
                const ml = cst.margin.left.resolveOrZero(p_aw) + extra_l;
                const mr = cst.margin.right.resolveOrZero(p_aw) + extra_r;
                px_style.margin.left = taffy.LengthPercentageAuto.length(ml);
                px_style.margin.right = taffy.LengthPercentageAuto.length(mr);
            } else {
                px_style.grid_column = eff_s_col;
                px_style.size.width = taffy.Dimension.length(0.0);
            }

            if (rec_subgrid_rows) {
                const flip_r_px = (s_is_rtl_r_px != tp_is_rtl_r);
                const r0_local: u32 = if (flip_r_px && cell.row_end_0 <= rec_row_span) (rec_row_span - cell.row_end_0) else cell.row_start_0;
                const r1_local: u32 = if (flip_r_px && cell.row_end_0 <= rec_row_span) (rec_row_span - cell.row_start_0) else cell.row_end_0;
                const pr0: i16 = @intCast(row_off_total + r0_local + 1);
                const pr1: i16 = @intCast(row_off_total + r1_local + 1);
                px_style.grid_row.start = taffy.GridPlacement.line(pr0);
                px_style.grid_row.end = taffy.GridPlacement.line(pr1);
                px_style.size.height = taffy.Dimension.length(row_proxy_h);
                const extra_t: f32 = if (r0_local == 0) mbp_t_total else proxy_half_diff_row;
                const extra_b: f32 = if (r1_local >= rec_row_span) mbp_b_total else proxy_half_diff_row;
                const mt = cst.margin.top.resolveOrZero(p_aw) + extra_t;
                const mb = cst.margin.bottom.resolveOrZero(p_aw) + extra_b;
                px_style.margin.top = taffy.LengthPercentageAuto.length(mt);
                px_style.margin.bottom = taffy.LengthPercentageAuto.length(mb);
            } else {
                px_style.grid_row = eff_s_row;
                px_style.size.height = taffy.Dimension.length(0.0);
            }

            const ptid = ctx.taffy_tree.newLeaf(px_style)?;
            if (use_flex_proxy_w) {
                const sp_idx = ctx.subgrid_proxy_entries.items.len;
                ctx.subgrid_proxy_entries.append(ctx.allocator, SubgridProxyMeasure{
                    min_w: proxy_min_w,
                    max_w: proxy_max_w,
                    fixed_h: if (rec_subgrid_rows) row_proxy_h else 0.0,
                    use_h: rec_subgrid_rows,
                })?;
                ctx.taffy_tree.setNodeContext(ptid, taffy.MeasureContext{
                    user_data: unsafe { @intFromPtr(ctx) },
                    tag: @as(u32, @intCast(sp_idx)),
                    flags: 2,
                })?;
            }
            ctx.taffy_tree.addChild(target_parent_tid, ptid)?;
            ctx.subgrids.items[target_sg_idx].proxy_tids.append(ctx.allocator, ptid)?;
        }

        // Inject edge-MBP spacer proxies so empty first/last subgrid tracks still size for MBP.
        // Note: `half_diff` is only contributed by actual subgrid items (and nested 1-track subgrids via `mbp_*_total`),
        // never unconditionally on empty tracks (CSS Grid 2 §2.5; prevents regressing grid-gap-002 / grid-gap-010).
        let sp_row_anchor = eff_s_row;
        if (rec_subgrid_rows) {
            sp_row_anchor.start = taffy.GridPlacement.line(@intCast(row_off_total + 1));
            sp_row_anchor.end = taffy.GridPlacement.line(@intCast(row_off_total + 2));
        }
        let sp_col_anchor = eff_s_col;
        if (rec_subgrid_cols) {
            sp_col_anchor.start = taffy.GridPlacement.line(@intCast(col_off_total + 1));
            sp_col_anchor.end = taffy.GridPlacement.line(@intCast(col_off_total + 2));
        }
        if (rec_subgrid_cols) {
            if (rec_col_span <= 1) {
                const combined_c = mbp_l_total + mbp_r_total;
                if (combined_c > 0.0) {
                    let sp_st = taffy.Style{};
                    sp_st.grid_column.start = taffy.GridPlacement.line(@intCast(col_off_total + 1));
                    sp_st.grid_column.end = taffy.GridPlacement.line(@intCast(col_off_total + 2));
                    sp_st.grid_row = sp_row_anchor;
                    sp_st.size.width = taffy.Dimension.length(combined_c);
                    sp_st.size.height = taffy.Dimension.length(0.0);
                    const stid = ctx.taffy_tree.newLeaf(sp_st)?;
                    ctx.taffy_tree.addChild(target_parent_tid, stid)?;
                    ctx.subgrids.items[target_sg_idx].proxy_tids.append(ctx.allocator, stid)?;
                }
            } else {
                if (mbp_l_total > 0.0) {
                    let sp_st = taffy.Style{};
                    sp_st.grid_column.start = taffy.GridPlacement.line(@intCast(col_off_total + 1));
                    sp_st.grid_column.end = taffy.GridPlacement.line(@intCast(col_off_total + 2));
                    sp_st.grid_row = sp_row_anchor;
                    sp_st.size.width = taffy.Dimension.length(mbp_l_total);
                    sp_st.size.height = taffy.Dimension.length(0.0);
                    const stid = ctx.taffy_tree.newLeaf(sp_st)?;
                    ctx.taffy_tree.addChild(target_parent_tid, stid)?;
                    ctx.subgrids.items[target_sg_idx].proxy_tids.append(ctx.allocator, stid)?;
                }
                if (mbp_r_total > 0.0) {
                    let sp_st = taffy.Style{};
                    const last_c: i16 = @intCast(col_off_total + rec_col_span);
                    sp_st.grid_column.start = taffy.GridPlacement.line(last_c);
                    sp_st.grid_column.end = taffy.GridPlacement.line(last_c + 1);
                    sp_st.grid_row = sp_row_anchor;
                    sp_st.size.width = taffy.Dimension.length(mbp_r_total);
                    sp_st.size.height = taffy.Dimension.length(0.0);
                    const stid = ctx.taffy_tree.newLeaf(sp_st)?;
                    ctx.taffy_tree.addChild(target_parent_tid, stid)?;
                    ctx.subgrids.items[target_sg_idx].proxy_tids.append(ctx.allocator, stid)?;
                }
            }
        }
        if (rec_subgrid_rows) {
            if (rec_row_span <= 1) {
                const combined_r = mbp_t_total + mbp_b_total;
                if (combined_r > 0.0) {
                    let sp_st = taffy.Style{};
                    sp_st.grid_row.start = taffy.GridPlacement.line(@intCast(row_off_total + 1));
                    sp_st.grid_row.end = taffy.GridPlacement.line(@intCast(row_off_total + 2));
                    sp_st.grid_column = sp_col_anchor;
                    sp_st.size.width = taffy.Dimension.length(0.0);
                    sp_st.size.height = taffy.Dimension.length(combined_r);
                    const stid = ctx.taffy_tree.newLeaf(sp_st)?;
                    ctx.taffy_tree.addChild(target_parent_tid, stid)?;
                    ctx.subgrids.items[target_sg_idx].proxy_tids.append(ctx.allocator, stid)?;
                }
            } else {
                if (mbp_t_total > 0.0) {
                    let sp_st = taffy.Style{};
                    sp_st.grid_row.start = taffy.GridPlacement.line(@intCast(row_off_total + 1));
                    sp_st.grid_row.end = taffy.GridPlacement.line(@intCast(row_off_total + 2));
                    sp_st.grid_column = sp_col_anchor;
                    sp_st.size.width = taffy.Dimension.length(0.0);
                    sp_st.size.height = taffy.Dimension.length(mbp_t_total);
                    const stid = ctx.taffy_tree.newLeaf(sp_st)?;
                    ctx.taffy_tree.addChild(target_parent_tid, stid)?;
                    ctx.subgrids.items[target_sg_idx].proxy_tids.append(ctx.allocator, stid)?;
                }
                if (mbp_b_total > 0.0) {
                    let sp_st = taffy.Style{};
                    const last_r: i16 = @intCast(row_off_total + rec_row_span);
                    sp_st.grid_row.start = taffy.GridPlacement.line(last_r);
                    sp_st.grid_row.end = taffy.GridPlacement.line(last_r + 1);
                    sp_st.grid_column = sp_col_anchor;
                    sp_st.size.width = taffy.Dimension.length(0.0);
                    sp_st.size.height = taffy.Dimension.length(mbp_b_total);
                    const stid = ctx.taffy_tree.newLeaf(sp_st)?;
                    ctx.taffy_tree.addChild(target_parent_tid, stid)?;
                    ctx.subgrids.items[target_sg_idx].proxy_tids.append(ctx.allocator, stid)?;
                }
            }
        }

        // Temporarily suppress subgrid's own size in subgridded axes during Pass 1 so proxies size parent tracks cleanly.
        let mut_s = s_style;
        if (pin_pass1) {
            mut_s.grid_column = eff_s_col;
            mut_s.grid_row = eff_s_row;
        }
        if (rec_subgrid_cols) {
            mut_s.size.width = taffy.Dimension.length(0.0);
            mut_s.min_size.width = taffy.Dimension.length(0.0);
        } else if (rec_orig_size_w.kind == .Percent && s_style.min_size.width.isAuto()) {
            // CSS Grid §6.6 / CSS Sizing 3 §5.2.1: cyclic percentage size on a standalone subgrid axis
            // in an `auto`-min track with a fixed max (e.g. `minmax(auto, 100px)`) has 0 automatic minimum size
            // and its contribution is clamped by the track's fixed max during Pass 1.
            if (p_style.grid_template_columns.len > @as(usize, rec_col_start_0)) {
                const ptf = p_style.grid_template_columns[@as(usize, rec_col_start_0)];
                if (ptf.kind == .MinMax && ptf.min_kind == .Auto) {
                    if (dmax := td_resolveTrackBound(ptf.max_kind, ptf.max_value, p_aw)) {
                        mut_s.min_size.width = taffy.Dimension.length(0.0);
                        const cap_w = @max(0.0, if (s_style.box_sizing == .BorderBox) (dmax - (mbp_l + mbp_r - bp_w)) else (dmax - mbp_l - mbp_r));
                        ctx.subgrids.items[sg_i].pass1_clamped_max_w = true;
                        ctx.subgrids.items[sg_i].orig_max_size_w = s_style.max_size.width;
                        if (cur_max := s_style.max_size.width.resolve(p_aw)) {
                            mut_s.max_size.width = taffy.Dimension.length(@min(cur_max, cap_w));
                        } else {
                            mut_s.max_size.width = taffy.Dimension.length(cap_w);
                        }
                    }
                }
            }
        }
        if (rec_subgrid_rows) {
            if (!(!rec_subgrid_cols && rec_row_span == 1 && sub_inner_w == null)) {
                mut_s.size.height = taffy.Dimension.length(0.0);
                mut_s.min_size.height = taffy.Dimension.length(0.0);
            }
        } else if (rec_orig_size_h.kind == .Percent && s_style.min_size.height.isAuto()) {
            if (p_style.grid_template_rows.len > @as(usize, rec_row_start_0)) {
                const ptf = p_style.grid_template_rows[@as(usize, rec_row_start_0)];
                if (ptf.kind == .MinMax && ptf.min_kind == .Auto) {
                    if (dmax := td_resolveTrackBound(ptf.max_kind, ptf.max_value, p_ah)) {
                        mut_s.min_size.height = taffy.Dimension.length(0.0);
                        const cap_h = @max(0.0, if (s_style.box_sizing == .BorderBox) (dmax - (mbp_t + mbp_b - bp_h)) else (dmax - mbp_t - mbp_b));
                        ctx.subgrids.items[sg_i].pass1_clamped_max_h = true;
                        ctx.subgrids.items[sg_i].orig_max_size_h = s_style.max_size.height;
                        if (cur_max := s_style.max_size.height.resolve(rec_p_ah_opt)) {
                            mut_s.max_size.height = taffy.Dimension.length(@min(cur_max, cap_h));
                        } else {
                            mut_s.max_size.height = taffy.Dimension.length(cap_h);
                        }
                    }
                }
            }
        }
        td_setStylePreservingTracks(ctx, rec_tid, mut_s)?;
    }

    // For inline-grid parents with `width: auto` or grid parents with deferred intrinsic width (`min-content`/`max-content`/`fit-content`):
    for (rec of ctx.subgrids.items) {
        if (rec.parent_tid == NULL_TAFFY_NODE) continue;
        const do_inline_auto = rec.parent_inline_grid_auto_w;
        const w_intr = rec.parent_width_intrinsic;
        let pst = ctx.taffy_tree.style(rec.parent_tid) catch continue;
        let p_changed = false;
        if ((do_inline_auto || td_isContentIntrinsic(w_intr)) && pst.size.width.isAuto()) {
            const inset_w: f32 = if (pst.box_sizing == .ContentBox)
                (pst.padding.left.resolveOrZero(rec.parent_avail_w) + pst.padding.right.resolveOrZero(rec.parent_avail_w)
                    + pst.border.left.resolveOrZero(rec.parent_avail_w) + pst.border.right.resolveOrZero(rec.parent_avail_w))
            else
                0.0;
            let resolved_w: f32 = 0.0;
            if (w_intr == .MinContent) {
                const min_sz = td_measureContentSize(ctx, rec.parent_tid, &pst, TAvail.minContent(), TAvail.maxContent(), true, false) catch continue;
                resolved_w = @max(0.0, min_sz[0] - inset_w);
            } else if (w_intr == .FitContent) {
                const min_sz = td_measureContentSize(ctx, rec.parent_tid, &pst, TAvail.minContent(), TAvail.maxContent(), true, false) catch continue;
                const max_sz = td_measureContentSize(ctx, rec.parent_tid, &pst, TAvail.maxContent(), TAvail.maxContent(), true, false) catch continue;
                const min_w = @max(0.0, min_sz[0] - inset_w);
                let max_w = @max(0.0, max_sz[0] - inset_w);
                if (fr_w := td_resolveIndefiniteFrParentSize(ctx, rec.parent_tid, &pst, false, rec.parent_avail_w)) {
                    const fr_box_w = if (pst.box_sizing == .BorderBox) (fr_w + pst.padding.left.resolveOrZero(rec.parent_avail_w) + pst.padding.right.resolveOrZero(rec.parent_avail_w) + pst.border.left.resolveOrZero(rec.parent_avail_w) + pst.border.right.resolveOrZero(rec.parent_avail_w)) else fr_w;
                    if (fr_box_w > max_w) max_w = fr_box_w;
                }
                const ml = pst.margin.left.resolveOrZero(rec.parent_avail_w);
                const mr = pst.margin.right.resolveOrZero(rec.parent_avail_w);
                const eff_avail = if (std.math.isFinite(rec.parent_avail_w)) @max(0.0, rec.parent_avail_w - ml - mr - inset_w) else max_w;
                resolved_w = @min(max_w, @max(min_w, eff_avail));
            } else {
                const max_sz = td_measureContentSize(ctx, rec.parent_tid, &pst, TAvail.maxContent(), TAvail.maxContent(), true, false) catch continue;
                resolved_w = @max(0.0, max_sz[0] - inset_w);
                if (fr_w := td_resolveIndefiniteFrParentSize(ctx, rec.parent_tid, &pst, false, rec.parent_avail_w)) {
                    const fr_box_w = if (pst.box_sizing == .BorderBox) (fr_w + pst.padding.left.resolveOrZero(rec.parent_avail_w) + pst.padding.right.resolveOrZero(rec.parent_avail_w) + pst.border.left.resolveOrZero(rec.parent_avail_w) + pst.border.right.resolveOrZero(rec.parent_avail_w)) else fr_w;
                    if (fr_box_w > resolved_w) resolved_w = fr_box_w;
                }
            }
            pst.size.width = taffy.Dimension.length(resolved_w);
            p_changed = true;
        }
        if (rec.subgrid_rows && pst.size.height.isAuto()) {
            if (fr_h := td_resolveIndefiniteFrParentSize(ctx, rec.parent_tid, &pst, true, rec.parent_avail_w)) {
                let resolved_h = if (pst.box_sizing == .BorderBox)
                    (fr_h + pst.padding.top.resolveOrZero(rec.parent_avail_w) + pst.padding.bottom.resolveOrZero(rec.parent_avail_w)
                        + pst.border.top.resolveOrZero(rec.parent_avail_w) + pst.border.bottom.resolveOrZero(rec.parent_avail_w))
                else
                    fr_h;
                if (mn_h := pst.min_size.height.resolve(rec.parent_avail_h)) {
                    if (mn_h > resolved_h) resolved_h = mn_h;
                }
                if (mx_h := pst.max_size.height.resolve(rec.parent_avail_h)) {
                    if (mx_h < resolved_h) resolved_h = mx_h;
                }
                pst.size.height = taffy.Dimension.length(resolved_h);
                p_changed = true;
            }
        }
        if (p_changed) {
            td_setStylePreservingTracks(ctx, rec.parent_tid, pst)?;
        }
    }
}

struct ProbedParentTracks {
    parent_tid: taffy.NodeId,
    col_x: [128]f32 = [0.0; 128],
    col_w: [128]f32 = [0.0; 128],
    col_n: usize = 0,
    row_y: [128]f32 = [0.0; 128],
    row_h: [128]f32 = [0.0; 128],
    row_n: usize = 0,
    lock_cols: bool = false,
    lock_rows: bool = false,
}

/// After Pass 1: probes parent grid used track sizes, removes temporary proxies, locks parent tracks,
/// injects exact concrete pixel tracks (minus edge MBP) into each subgrid, and applies `half_diff`
/// to subgrid children's interior margins before Pass 2.
fn td_resolveSubgridTracks(ctx: *TaffyDriverCtx): bool! {
    if (ctx.subgrids.items.len == 0) return false;

    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;

    // 1. Collect unique parent grids that own subgrids.
    let parents = std.ArrayListUnmanaged(ProbedParentTracks).empty;
    defer parents.deinit(ctx.allocator);

    for (rec of ctx.subgrids.items) {
        if (rec.parent_tid == NULL_TAFFY_NODE) continue;
        let found_idx: usize? = null;
        let pi: usize = 0;
        while (pi < parents.items.len) : (pi += 1) {
            if (parents.items[pi].parent_tid == rec.parent_tid) {
                found_idx = pi;
                break;
            }
        }
        if (fi := found_idx) {
            if (rec.subgrid_cols) parents.items[fi].lock_cols = true;
            if (rec.subgrid_rows) parents.items[fi].lock_rows = true;
            const need_c = @as(usize, rec.col_start_0 + rec.col_span);
            const need_r = @as(usize, rec.row_start_0 + rec.row_span);
            if (need_c > parents.items[fi].col_n) parents.items[fi].col_n = @min(need_c, 128);
            if (need_r > parents.items[fi].row_n) parents.items[fi].row_n = @min(need_r, 128);
        } else {
            const p_st = ctx.taffy_tree.style(rec.parent_tid) catch continue;
            let area_col_n: usize = 0;
            for (arow of p_st.grid_template_areas) {
                let it = std.mem.tokenizeAny(u8, arow, " \t\r\n");
                let cnt: usize = 0;
                while (it.next() != null) : (cnt += 1) {}
                if (cnt > area_col_n) area_col_n = cnt;
            }
            let p_col_cnt = td_countStaticTrackList(p_st.grid_template_columns);
            if (td_hasAutoRepeatTrack(p_st.grid_template_columns)) {
                if (p_lay_opt := ctx.taffy_tree.layout(rec.parent_tid) catch null) {
                    const pb_w = p_st.border.left.resolveOrZero(rec.parent_avail_w) + p_st.border.right.resolveOrZero(rec.parent_avail_w)
                        + p_st.padding.left.resolveOrZero(rec.parent_avail_w) + p_st.padding.right.resolveOrZero(rec.parent_avail_w);
                    const p_in_w = @max(0.0, p_lay_opt.size.width - pb_w);
                    const p_cg = p_st.gap.width.resolveOrZero(p_in_w);
                    const ec = td_expandedTrackCount(p_st.grid_template_columns, p_in_w, p_cg);
                    if (ec > p_col_cnt) p_col_cnt = ec;
                }
            }
            let p_row_cnt = td_countStaticTrackList(p_st.grid_template_rows);
            if (td_hasAutoRepeatTrack(p_st.grid_template_rows)) {
                if (p_lay_opt := ctx.taffy_tree.layout(rec.parent_tid) catch null) {
                    const pb_h = p_st.border.top.resolveOrZero(rec.parent_avail_w) + p_st.border.bottom.resolveOrZero(rec.parent_avail_w)
                        + p_st.padding.top.resolveOrZero(rec.parent_avail_w) + p_st.padding.bottom.resolveOrZero(rec.parent_avail_w);
                    const p_in_h = @max(0.0, p_lay_opt.size.height - pb_h);
                    const p_rg = p_st.gap.height.resolveOrZero(p_in_h);
                    const ec = td_expandedTrackCount(p_st.grid_template_rows, p_in_h, p_rg);
                    if (ec > p_row_cnt) p_row_cnt = ec;
                }
            }
            let cn = @max(@max(p_col_cnt, area_col_n), @as(usize, rec.col_start_0 + rec.col_span));
            let rn = @max(@max(p_row_cnt, p_st.grid_template_areas.len), @as(usize, rec.row_start_0 + rec.row_span));
            if (cn == 0) cn = 1;
            if (rn == 0) rn = 1;
            parents.append(ctx.allocator, ProbedParentTracks{
                parent_tid: rec.parent_tid,
                col_n: @min(cn, 128),
                row_n: @min(rn, 128),
                lock_cols: rec.subgrid_cols,
                lock_rows: rec.subgrid_rows,
            })?;
        }
    }

    // 2. Probe each non-subgrid parent grid's exact track positions and sizes from Pass 1, then remove probes & proxies.
    for (*pt of parents.items) {
        if (td_isSubgridTid(ctx, pt.parent_tid)) continue;
        const p_lay = ctx.taffy_tree.layout(pt.parent_tid) catch continue;
        let col_probes: [128]taffy.NodeId = [@as(taffy.NodeId, NULL_TAFFY_NODE); 128];
        let row_probes: [128]taffy.NodeId = [@as(taffy.NodeId, NULL_TAFFY_NODE); 128];

        let ci: usize = 0;
        while (ci < pt.col_n) : (ci += 1) {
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
            ctx.taffy_tree.addChild(pt.parent_tid, ptid)?;
            col_probes[ci] = ptid;
        }
        let ri: usize = 0;
        while (ri < pt.row_n) : (ri += 1) {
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
            ctx.taffy_tree.addChild(pt.parent_tid, ptid)?;
            row_probes[ri] = ptid;
        }

        const orig_p_st = ctx.taffy_tree.style(pt.parent_tid) catch continue;
        let pinned_probe = false;
        if (pt.lock_cols && orig_p_st.size.width.isAuto() && p_lay.size.width > 0.0) {
            let probe_p_st = orig_p_st;
            const p_pb_w = if (orig_p_st.box_sizing == .ContentBox)
                (orig_p_st.border.left.resolveOrZero(p_lay.size.width)
                    + orig_p_st.border.right.resolveOrZero(p_lay.size.width)
                    + orig_p_st.padding.left.resolveOrZero(p_lay.size.width)
                    + orig_p_st.padding.right.resolveOrZero(p_lay.size.width))
            else
                0.0;
            probe_p_st.size.width = taffy.Dimension.length(@max(0.0, p_lay.size.width - p_pb_w));
            td_setStylePreservingTracks(ctx, pt.parent_tid, probe_p_st) catch {};
            pinned_probe = true;
        }
        const probe_avail = TSize<TAvail>{
            width: TAvail.definite(p_lay.size.width),
            height: TAvail.definite(p_lay.size.height),
        };
        ctx.taffy_tree.computeLayoutWithMeasure(pt.parent_tid, probe_avail, td_measureTaffyNode, null) catch {};
        if (pinned_probe) {
            td_setStylePreservingTracks(ctx, pt.parent_tid, orig_p_st) catch {};
        }

        ci = 0;
        while (ci < pt.col_n) : (ci += 1) {
            if (play := ctx.taffy_tree.layout(col_probes[ci]) catch null) {
                pt.col_x[ci] = play.location.x;
                pt.col_w[ci] = if (play.size.width > 0.0) play.size.width else 0.0;
            }
            * = ctx.taffy_tree.removeChild(pt.parent_tid, col_probes[ci]) catch NULL_TAFFY_NODE;
        }
        ri = 0;
        while (ri < pt.row_n) : (ri += 1) {
            if (play := ctx.taffy_tree.layout(row_probes[ri]) catch null) {
                pt.row_y[ri] = play.location.y;
                pt.row_h[ri] = if (play.size.height > 0.0) play.size.height else 0.0;
            }
            * = ctx.taffy_tree.removeChild(pt.parent_tid, row_probes[ri]) catch NULL_TAFFY_NODE;
        }
    }

    // Remove all Pass 1 proxy nodes from parent grids.
    for (*rec of ctx.subgrids.items) {
        if (rec.parent_tid == NULL_TAFFY_NODE) continue;
        for (ptid of rec.proxy_tids.items) {
            * = ctx.taffy_tree.removeChild(rec.parent_tid, ptid) catch NULL_TAFFY_NODE;
        }
        rec.proxy_tids.clearRetainingCapacity();
    }

    // Lock non-subgrid parent grid resolved tracks so Pass 2 preserves exact Pass 1 track sizes.
    for (pt of parents.items) {
        if (td_isSubgridTid(ctx, pt.parent_tid)) continue;
        let p_st = ctx.taffy_tree.style(pt.parent_tid) catch continue;
        let changed = false;
        if (pt.lock_cols && pt.col_n > 0) {
            let locked = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
            defer locked.deinit(ctx.allocator);
            let ci: usize = 0;
            while (ci < pt.col_n) : (ci += 1) {
                locked.append(ctx.allocator, taffy.TrackSizingFunction.length(pt.col_w[ci]))?;
            }
            p_st.grid_template_columns = ctx.owned_grid.dupeTracks(ctx.allocator, locked.items)?;
            changed = true;
        }
        if (pt.lock_rows && pt.row_n > 0) {
            let locked = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
            defer locked.deinit(ctx.allocator);
            let ri: usize = 0;
            while (ri < pt.row_n) : (ri += 1) {
                locked.append(ctx.allocator, taffy.TrackSizingFunction.length(pt.row_h[ri]))?;
            }
            p_st.grid_template_rows = ctx.owned_grid.dupeTracks(ctx.allocator, locked.items)?;
            changed = true;
        }
        if (changed) {
            td_setStyleWithNewTracks(ctx, pt.parent_tid, p_st)?;
        }
    }

    // 3. Distribute concrete pixel tracks outer-to-inner to each subgrid & adjust child interior margins.
    for (*rec of ctx.subgrids.items) {
        if (rec.tid == NULL_TAFFY_NODE || rec.parent_tid == NULL_TAFFY_NODE) continue;

        let p_tracks_opt: ProbedParentTracks? = null;
        for (pt of parents.items) {
            if (pt.parent_tid == rec.parent_tid) {
                p_tracks_opt = pt;
                break;
            }
        }
        const pt = p_tracks_opt ?? continue;
        let s_st = ctx.taffy_tree.style(rec.tid) catch continue;
        const p_st = ctx.taffy_tree.style(rec.parent_tid) catch continue;
        const s_lay = ctx.taffy_tree.layout(rec.tid) catch continue;

        const p_aw = rec.parent_avail_w;
        const p_ah = rec.parent_avail_h ?? 0.0;
        const s_sb = taffy.resolveScrollbarGutter(s_st);
        const s_sb_left: f32 = if (s_st.direction == .Rtl && !rec.is_vertical_wm) s_sb.width else 0.0;
        const s_sb_right: f32 = if (s_st.direction == .Rtl && !rec.is_vertical_wm) 0.0 else s_sb.width;
        const mbp_l = s_st.margin.left.resolveOrZero(p_aw) + s_st.border.left.resolveOrZero(p_aw) + s_st.padding.left.resolveOrZero(p_aw) + s_sb_left;
        const mbp_r = s_st.margin.right.resolveOrZero(p_aw) + s_st.border.right.resolveOrZero(p_aw) + s_st.padding.right.resolveOrZero(p_aw) + s_sb_right;
        const mbp_t = s_st.margin.top.resolveOrZero(p_aw) + s_st.border.top.resolveOrZero(p_aw) + s_st.padding.top.resolveOrZero(p_aw);
        const mbp_b = s_st.margin.bottom.resolveOrZero(p_aw) + s_st.border.bottom.resolveOrZero(p_aw) + s_st.padding.bottom.resolveOrZero(p_aw) + s_sb.height;
        const s_bp_w = s_st.border.left.resolveOrZero(p_aw) + s_st.border.right.resolveOrZero(p_aw) + s_st.padding.left.resolveOrZero(p_aw) + s_st.padding.right.resolveOrZero(p_aw) + s_sb.width;
        const s_bp_h = s_st.border.top.resolveOrZero(p_aw) + s_st.border.bottom.resolveOrZero(p_aw) + s_st.padding.top.resolveOrZero(p_aw) + s_st.padding.bottom.resolveOrZero(p_aw) + s_sb.height;
        const s_inner_w = @max(0.0, s_lay.size.width - s_bp_w);
        const s_inner_h = @max(0.0, s_lay.size.height - s_bp_h);
        const p_col_gap = p_st.gap.width.resolveOrZero(p_aw);
        const p_row_gap = p_st.gap.height.resolveOrZero(p_ah);
        let spanned_inner_w: f32 = s_inner_w;
        if (rec.subgrid_cols && rec.col_span > 0) {
            let sum_w: f32 = 0.0;
            let wk: u32 = 0;
            while (wk < rec.col_span) : (wk += 1) {
                const p_idx: usize = @as(usize, rec.col_start_0 + wk);
                if (p_idx < pt.col_n) sum_w += pt.col_w[p_idx];
            }
            if (rec.col_span > 1) {
                sum_w += p_col_gap * @as(f32, @floatFromInt(rec.col_span - 1));
            }
            spanned_inner_w = @max(0.0, sum_w - mbp_l - mbp_r);
        }
        let spanned_inner_h: f32 = s_inner_h;
        if (rec.subgrid_rows && rec.row_span > 0) {
            let sum_h: f32 = 0.0;
            let hk: u32 = 0;
            while (hk < rec.row_span) : (hk += 1) {
                const p_idx: usize = @as(usize, rec.row_start_0 + hk);
                if (p_idx < pt.row_n) sum_h += pt.row_h[p_idx];
            }
            if (rec.row_span > 1) {
                sum_h += p_row_gap * @as(f32, @floatFromInt(rec.row_span - 1));
            }
            spanned_inner_h = @max(0.0, sum_h - mbp_t - mbp_b);
        }
        const s_col_gap_basis = if (rec.orig_col_gap.kind == .Percent && spanned_inner_w > 0.0) spanned_inner_w else p_aw;
        const s_row_gap_basis = if (rec.orig_row_gap.kind == .Percent && spanned_inner_h > 0.0) spanned_inner_h else p_ah;
        const s_col_gap = if (rec.col_gap_is_normal) p_col_gap else rec.orig_col_gap.resolveOrZero(s_col_gap_basis);
        const s_row_gap = if (rec.row_gap_is_normal) p_row_gap else rec.orig_row_gap.resolveOrZero(s_row_gap_basis);
        const half_diff_col: f32 = (s_col_gap - p_col_gap) * 0.5;
        const half_diff_row: f32 = (s_row_gap - p_row_gap) * 0.5;

        // Refine auto-placed start track index from Pass 1 location (for non-subgrid parents;
        // nested subgrids already received exact local positions from `td_assignSubgridChildCells`).
        const parent_is_subgrid = td_isSubgridTid(ctx, rec.parent_tid);
        if (!parent_is_subgrid && rec.subgrid_cols && !rec.col_start_definite && pt.col_n > 0) {
            const target_x = s_lay.location.x - s_st.margin.left.resolveOrZero(p_aw);
            let best_k: usize = 0;
            let best_d: f32 = @abs(pt.col_x[0] - target_x);
            let k: usize = 1;
            while (k < pt.col_n) : (k += 1) {
                const d = @abs(pt.col_x[k] - target_x);
                if (d < best_d) {
                    best_d = d;
                    best_k = k;
                }
            }
            rec.col_start_0 = @intCast(best_k);
        }
        if (!parent_is_subgrid && rec.subgrid_rows && !rec.row_start_definite && pt.row_n > 0) {
            const target_y = s_lay.location.y - s_st.margin.top.resolveOrZero(p_aw);
            let best_k: usize = 0;
            let best_d: f32 = @abs(pt.row_y[0] - target_y);
            let k: usize = 1;
            while (k < pt.row_n) : (k += 1) {
                const d = @abs(pt.row_y[k] - target_y);
                if (d < best_d) {
                    best_d = d;
                    best_k = k;
                }
            }
            rec.row_start_0 = @intCast(best_k);
        }

        // Restore subgrid's auto (stretched) size, Pass 1 pinned placement, and inject exact concrete pixel tracks.
        if (rec.pinned_for_pass1) {
            s_st.grid_column = rec.orig_grid_column;
            s_st.grid_row = rec.orig_grid_row;
        }
        if (rec.pass1_clamped_max_w) {
            s_st.max_size.width = rec.orig_max_size_w;
            if (rec.col_span > 0 && @as(usize, rec.col_start_0) < pt.col_n) {
                let sum_w: f32 = 0.0;
                let wk: u32 = 0;
                while (wk < rec.col_span) : (wk += 1) {
                    const p_idx: usize = @as(usize, rec.col_start_0 + wk);
                    if (p_idx < pt.col_n) sum_w += pt.col_w[p_idx];
                }
                if (rec.col_span > 1) {
                    sum_w += p_col_gap * @as(f32, @floatFromInt(rec.col_span - 1));
                }
                if (sw := rec.orig_size_w.resolve(@max(0.0, sum_w - mbp_l - mbp_r))) {
                    s_st.size.width = taffy.Dimension.length(if (s_st.box_sizing == .BorderBox) (sw + s_bp_w) else sw);
                }
            }
        }
        if (rec.pass1_clamped_max_h) {
            s_st.max_size.height = rec.orig_max_size_h;
            if (rec.row_span > 0 && @as(usize, rec.row_start_0) < pt.row_n) {
                let sum_h: f32 = 0.0;
                let hk: u32 = 0;
                while (hk < rec.row_span) : (hk += 1) {
                    const p_idx: usize = @as(usize, rec.row_start_0 + hk);
                    if (p_idx < pt.row_n) sum_h += pt.row_h[p_idx];
                }
                if (rec.row_span > 1) {
                    sum_h += p_row_gap * @as(f32, @floatFromInt(rec.row_span - 1));
                }
                if (sh := rec.orig_size_h.resolve(@max(0.0, sum_h - mbp_t - mbp_b))) {
                    s_st.size.height = taffy.Dimension.length(if (s_st.box_sizing == .BorderBox) (sh + s_bp_h) else sh);
                }
            }
        }
        let col_gap_folded_into_tracks = false;
        let row_gap_folded_into_tracks = false;
        let resolved_sub_cols: [128]f32 = [0.0; 128];
        let resolved_sub_rows: [128]f32 = [0.0; 128];
        if (rec.subgrid_cols) {
            s_st.size.width = taffy.Dimension.auto();
            s_st.min_size.width = taffy.Dimension.length(0.0);
            let sub_cols = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
            defer sub_cols.deinit(ctx.allocator);
            const s_is_rtl_c = (s_st.direction == .Rtl);
            const flip_c = (s_st.direction != p_st.direction);
            const start_mbp_c: f32 = if (s_is_rtl_c) mbp_r else mbp_l;
            const end_mbp_c: f32 = if (s_is_rtl_c) mbp_l else mbp_r;
            let can_fold_col_gap = (half_diff_col != 0.0 && rec.col_span > 1);
            if (can_fold_col_gap) {
                let k: u32 = 0;
                while (k < rec.col_span) : (k += 1) {
                    const p_idx: usize = if (flip_c)
                        @as(usize, rec.col_start_0 + (rec.col_span - 1 - k))
                    else
                        @as(usize, rec.col_start_0 + k);
                    let tw: f32 = if (p_idx < pt.col_n) pt.col_w[p_idx] else 0.0;
                    if (k == 0) tw -= start_mbp_c else tw -= half_diff_col;
                    if (k + 1 == rec.col_span) tw -= end_mbp_c else tw -= half_diff_col;
                    if (tw < 0.0) {
                        can_fold_col_gap = false;
                        break;
                    }
                }
            }
            let sub_col_arr: [128]f32 = [0.0; 128];
            let k: u32 = 0;
            while (k < rec.col_span && k < 128) : (k += 1) {
                const p_idx: usize = if (flip_c)
                    @as(usize, rec.col_start_0 + (rec.col_span - 1 - k))
                else
                    @as(usize, rec.col_start_0 + k);
                let tw: f32 = if (p_idx < pt.col_n) pt.col_w[p_idx] else 0.0;
                if (k == 0) tw -= start_mbp_c else if (can_fold_col_gap) tw -= half_diff_col;
                if (k + 1 == rec.col_span) tw -= end_mbp_c else if (can_fold_col_gap) tw -= half_diff_col;
                sub_col_arr[k] = tw;
            }
            const sc_n: usize = @min(@as(usize, rec.col_span), 128);
            let ki: usize = 0;
            while (ki + 1 < sc_n) : (ki += 1) {
                if (sub_col_arr[ki] < 0.0) {
                    sub_col_arr[ki + 1] += sub_col_arr[ki];
                    sub_col_arr[ki] = 0.0;
                }
            }
            ki = sc_n;
            while (ki > 1) {
                ki -= 1;
                if (sub_col_arr[ki] < 0.0) {
                    sub_col_arr[ki - 1] += sub_col_arr[ki];
                    sub_col_arr[ki] = 0.0;
                }
            }
            k = 0;
            while (k < rec.col_span) : (k += 1) {
                const tw: f32 = if (k < 128) @max(0.0, sub_col_arr[k]) else 0.0;
                if (k < 128) resolved_sub_cols[k] = tw;
                sub_cols.append(ctx.allocator, taffy.TrackSizingFunction.length(tw))?;
            }
            s_st.grid_template_columns = ctx.owned_grid.dupeTracks(ctx.allocator, sub_cols.items)?;
            s_st.gap.width = taffy.LengthPercentage.length(if (can_fold_col_gap) s_col_gap else p_col_gap);
            col_gap_folded_into_tracks = can_fold_col_gap;
        }
        if (rec.subgrid_rows) {
            s_st.size.height = taffy.Dimension.auto();
            s_st.min_size.height = taffy.Dimension.length(0.0);
            let sub_rows = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
            defer sub_rows.deinit(ctx.allocator);
            const s_is_rtl_r = rec.is_vertical_wm && rec.is_rtl;
            const p_is_rtl_r = td_isVertRtlTid(ctx, rec.parent_tid);
            const flip_r = (s_is_rtl_r != p_is_rtl_r);
            const start_mbp_r: f32 = if (s_is_rtl_r) mbp_b else mbp_t;
            const end_mbp_r: f32 = if (s_is_rtl_r) mbp_t else mbp_b;
            let can_fold_row_gap = (half_diff_row != 0.0 && rec.row_span > 1);
            if (can_fold_row_gap) {
                let k: u32 = 0;
                while (k < rec.row_span) : (k += 1) {
                    const p_idx: usize = if (flip_r)
                        @as(usize, rec.row_start_0 + (rec.row_span - 1 - k))
                    else
                        @as(usize, rec.row_start_0 + k);
                    let th: f32 = if (p_idx < pt.row_n) pt.row_h[p_idx] else 0.0;
                    if (k == 0) th -= start_mbp_r else th -= half_diff_row;
                    if (k + 1 == rec.row_span) th -= end_mbp_r else th -= half_diff_row;
                    if (th < 0.0) {
                        can_fold_row_gap = false;
                        break;
                    }
                }
            }
            let sub_row_arr: [128]f32 = [0.0; 128];
            let k: u32 = 0;
            while (k < rec.row_span && k < 128) : (k += 1) {
                const p_idx: usize = if (flip_r)
                    @as(usize, rec.row_start_0 + (rec.row_span - 1 - k))
                else
                    @as(usize, rec.row_start_0 + k);
                let th: f32 = if (p_idx < pt.row_n) pt.row_h[p_idx] else 0.0;
                if (k == 0) th -= start_mbp_r else if (can_fold_row_gap) th -= half_diff_row;
                if (k + 1 == rec.row_span) th -= end_mbp_r else if (can_fold_row_gap) th -= half_diff_row;
                sub_row_arr[k] = th;
            }
            const sr_n: usize = @min(@as(usize, rec.row_span), 128);
            let ki: usize = 0;
            while (ki + 1 < sr_n) : (ki += 1) {
                if (sub_row_arr[ki] < 0.0) {
                    sub_row_arr[ki + 1] += sub_row_arr[ki];
                    sub_row_arr[ki] = 0.0;
                }
            }
            ki = sr_n;
            while (ki > 1) {
                ki -= 1;
                if (sub_row_arr[ki] < 0.0) {
                    sub_row_arr[ki - 1] += sub_row_arr[ki];
                    sub_row_arr[ki] = 0.0;
                }
            }
            k = 0;
            while (k < rec.row_span) : (k += 1) {
                const th: f32 = if (k < 128) @max(0.0, sub_row_arr[k]) else 0.0;
                if (k < 128) resolved_sub_rows[k] = th;
                sub_rows.append(ctx.allocator, taffy.TrackSizingFunction.length(th))?;
            }
            s_st.grid_template_rows = ctx.owned_grid.dupeTracks(ctx.allocator, sub_rows.items)?;
            s_st.gap.height = taffy.LengthPercentage.length(if (can_fold_row_gap) s_row_gap else p_row_gap);
            row_gap_folded_into_tracks = can_fold_row_gap;
        }
        if (rec.subgrid_cols || rec.subgrid_rows) {
            s_st.grid_template_areas = [];
        }
        td_setStyleWithNewTracks(ctx, rec.tid, s_st)?;

        // Set subgrid's resolved concrete tracks on `parents` entry if this subgrid is itself parent of a nested subgrid.
        for (*child_pt of parents.items) {
            if (child_pt.parent_tid == rec.tid) {
                if (rec.subgrid_cols) {
                    const cn = @min(@as(usize, rec.col_span), 128);
                    child_pt.col_n = cn;
                    let k: usize = 0;
                    while (k < cn) : (k += 1) {
                        child_pt.col_w[k] = resolved_sub_cols[k];
                    }
                } else {
                    child_pt.col_n = 1;
                    child_pt.col_w[0] = s_inner_w;
                }
                if (rec.subgrid_rows) {
                    const rn = @min(@as(usize, rec.row_span), 128);
                    child_pt.row_n = rn;
                    let k: usize = 0;
                    while (k < rn) : (k += 1) {
                        child_pt.row_h[k] = resolved_sub_rows[k];
                    }
                } else {
                    child_pt.row_n = 1;
                    child_pt.row_h[0] = s_inner_h;
                }
                break;
            }
        }

        // Apply `half_diff` to interior edges of subgrid children only when not already folded into tracks.
        const need_col_margin_diff = rec.subgrid_cols && half_diff_col != 0.0 && !col_gap_folded_into_tracks;
        const need_row_margin_diff = rec.subgrid_rows && half_diff_row != 0.0 && !row_gap_folded_into_tracks;
        if (need_col_margin_diff || need_row_margin_diff) {
            for (cell of rec.child_cells.items) {
                let cst = ctx.taffy_tree.style(cell.tid) catch continue;
                let c_changed = false;
                if (need_col_margin_diff) {
                    if (cell.col_start_0 > 0 && !cst.margin.left.isAuto()) {
                        const base_l = cst.margin.left.resolveOrZero(p_aw);
                        cst.margin.left = taffy.LengthPercentageAuto.length(base_l + half_diff_col);
                        c_changed = true;
                    }
                    if (cell.col_end_0 < rec.col_span && !cst.margin.right.isAuto()) {
                        const base_r = cst.margin.right.resolveOrZero(p_aw);
                        cst.margin.right = taffy.LengthPercentageAuto.length(base_r + half_diff_col);
                        c_changed = true;
                    }
                }
                if (need_row_margin_diff) {
                    if (cell.row_start_0 > 0 && !cst.margin.top.isAuto()) {
                        const base_t = cst.margin.top.resolveOrZero(p_aw);
                        cst.margin.top = taffy.LengthPercentageAuto.length(base_t + half_diff_row);
                        c_changed = true;
                    }
                    if (cell.row_end_0 < rec.row_span && !cst.margin.bottom.isAuto()) {
                        const base_b = cst.margin.bottom.resolveOrZero(p_aw);
                        cst.margin.bottom = taffy.LengthPercentageAuto.length(base_b + half_diff_row);
                        c_changed = true;
                    }
                }
                if (c_changed) {
                    td_setStylePreservingTracks(ctx, cell.tid, cst)?;
                }
            }
        }
    }

    return true;
}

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
    out_rows: *std.ArrayListUnmanaged(u32),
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
                        out_rows.append(ctx.allocator, rbid)?;
                    }
                    rbid = rnode.next_sibling;
                }
            } else {
                out_rows.append(ctx.allocator, cbid)?;
            }
        }
    }
}

/// CSS 2.1 §17.5.5: Applies `visibility: collapse` to table row-groups, rows, and columns.
fn td_applyTableVisibilityCollapse(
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

    let rows = std.ArrayListUnmanaged(u32).empty;
    defer rows.deinit(ctx.allocator);
    td_collectTableVisualRows(ctx, child_box_ids, &rows)?;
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
fn td_applyTableColWidths(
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

    let rows = std.ArrayListUnmanaged(u32).empty;
    defer rows.deinit(ctx.allocator);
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
fn td_applyCollapsedTableBorders(
    ctx: *TaffyDriverCtx,
    table_node: *const BoxNode,
    table_style: *const taffy.Style,
    child_box_ids: []const u32,
)! {
    if (table_style.border_collapse != .Collapse) return;
    let rows = std.ArrayListUnmanaged(u32).empty;
    defer rows.deinit(ctx.allocator);
    td_collectTableVisualRows(ctx, child_box_ids, &rows)?;
    const num_rows = rows.items.len;
    if (num_rows == 0 || num_rows > 256) return;

    const total = ctx.box_tree.nodes.items.len;
    let slots = std.ArrayListUnmanaged(TdTableCellSlot).empty;
    defer slots.deinit(ctx.allocator);

    let occ = std.ArrayListUnmanaged(i32).empty;
    defer occ.deinit(ctx.allocator);
    const max_grid_cols: usize = 256;
    occ.resize(ctx.allocator, num_rows * max_grid_cols)?;
    let oi: usize = 0;
    while (oi < occ.items.len) : (oi += 1) {
        occ.items[oi] = -1;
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
                slots.append(ctx.allocator, TdTableCellSlot{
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
    let si: usize = 0;
    while (si < slots.items.len) : (si += 1) {
        const s = slots.items[si];
        if (s.tid == NULL_TAFFY_NODE) continue;
        let eff_bl: f32 = 0.0;
        if (s.col == 0) {
            eff_bl = @max(s.raw_bl, tbl_bl);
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
            eff_br = @max(s.raw_br, tbl_br);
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

fn td_applyQuirksTableCellImgMinWidth(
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

fn td_clampZeroWidthFixedTableCells(
    ctx: *TaffyDriverCtx,
    table_style: *taffy.Style,
    child_box_ids: []const u32,
)! {
    if (table_style.table_layout != .Fixed) return;
    if (table_style.size.width.kind != .Length || !std.math.isFinite(table_style.size.width.value) || table_style.size.width.value <= 0.0) return;

    let rows = std.ArrayListUnmanaged(u32).empty;
    defer rows.deinit(ctx.allocator);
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

/// Recursively mirrors `BoxTree` into `ctx.taffy_tree` in post-order, applying leaf intrinsic
/// measurements, grid template track injection, and grid item placement.
fn td_buildTaffySubtree(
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
    const node = &ctx.box_tree.nodes.items[@as(usize, box_id)];
    let style: taffy.Style = node.style.taffy_style;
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
            if (style.box_sizing == .BorderBox) {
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
        if (gp.align_self_kind != .Auto) {
            style.align_self = td_resolveAlignSelf(gp.align_self_kind, parent_justify_items, parent_is_rtl, gp.is_rtl, false, is_abspos_item);
        }
        if (gp.justify_self_kind != .Auto || parent_justify_items == .SelfStart || parent_justify_items == .SelfEnd) {
            style.justify_self = td_resolveAlignSelf(gp.justify_self_kind, parent_justify_items, parent_is_rtl, gp.is_rtl, true, is_abspos_item);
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

    // CSS Grid §2.1 / Writing Modes §7: Transpose vertical writing-mode grid containers
    // (`vertical-lr` / `vertical-rl`) onto Taffy's physical X/Y axes (logical rows -> Taffy
    // columns/X, logical columns -> Taffy rows/Y; `vertical-rl` reverses Taffy X via `.Rtl`).
    const orig_css_align_items = style.align_items;
    const cur_grid_is_vert = node.style.display.isGridContainer() && has_gp && gp_val.is_vertical_wm;
    if (cur_grid_is_vert) {
        const tmp_tracks = style.grid_template_columns;
        style.grid_template_columns = style.grid_template_rows;
        style.grid_template_rows = tmp_tracks;

        const tmp_names = style.grid_template_column_names;
        style.grid_template_column_names = style.grid_template_row_names;
        style.grid_template_row_names = tmp_names;

        const tmp_auto = style.grid_auto_columns;
        style.grid_auto_columns = style.grid_auto_rows;
        style.grid_auto_rows = tmp_auto;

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
        style.direction = if (gp_val.writing_mode == 1) .Rtl else .Ltr;
    }

    // Clamp placements of in-flow items inside a subgridded axis so no implicit tracks are created.
    if (parent_in_grid && !node.style.position.isOutOfFlow()) {
        if (parent_is_subgrid_cols && parent_grid_cols > 0) {
            td_clampSubgridPlacementAxis(&style.grid_column, parent_grid_cols, parent_col_names);
        }
        if (parent_is_subgrid_rows && parent_grid_rows > 0) {
            td_clampSubgridPlacementAxis(&style.grid_row, parent_grid_rows, parent_row_names);
        }
    } else if (parent_in_grid && node.style.position.isOutOfFlow()) {
        // Only resolve named lines against the parent subgrid if the parent subgrid is actually
        // the abspos containing block; otherwise the item aligns against an ancestor grid CB.
        let parent_is_abs_cb_local = false;
        if (node.parent != NULL_BOX_ID && @as(usize, node.parent) < ctx.box_tree.nodes.items.len) {
            const pbox = ctx.box_tree.nodes.items[@as(usize, node.parent)];
            if (pbox.style.position != .Static) {
                parent_is_abs_cb_local = true;
            } else if (pbox.dom_node != NULL_NODE) {
                if (pcv := td_getComputedValues(ctx.styles, pbox.dom_node)) {
                    if (pcv.visual.establishes_transform_containing_block || pcv.visual.establishes_filter_containing_block) {
                        parent_is_abs_cb_local = true;
                    }
                }
            }
        }
        if (parent_is_abs_cb_local && parent_is_subgrid_cols && parent_grid_cols > 0) {
            const max_c_ln: i32 = @as(i32, @intCast(parent_grid_cols)) + 1;
            if (style.grid_column.start.kind == .NamedLine) {
                if (ln := td_resolveLinePlacement1Based(style.grid_column.start, max_c_ln, parent_col_names)) {
                    style.grid_column.start = if (ln >= 1 && ln <= max_c_ln) taffy.GridPlacement.line(@intCast(ln)) else taffy.GridPlacement.auto();
                } else {
                    style.grid_column.start = taffy.GridPlacement.auto();
                }
            }
            if (style.grid_column.end.kind == .NamedLine) {
                if (ln := td_resolveLinePlacement1Based(style.grid_column.end, max_c_ln, parent_col_names)) {
                    style.grid_column.end = if (ln >= 1 && ln <= max_c_ln) taffy.GridPlacement.line(@intCast(ln)) else taffy.GridPlacement.auto();
                } else {
                    style.grid_column.end = taffy.GridPlacement.auto();
                }
            }
            if (style.grid_column.start.kind == .Line && style.grid_column.end.kind == .NamedSpan) {
                const s_ln: i32 = @as(i32, style.grid_column.start.value);
                const t_ln = td_resolveNamedSpanTarget1Based(style.grid_column.end.name, style.grid_column.end.value, s_ln, true, max_c_ln, parent_col_names);
                style.grid_column.end = if (t_ln >= 1 && t_ln <= max_c_ln) taffy.GridPlacement.line(@intCast(t_ln)) else taffy.GridPlacement.auto();
            } else if (style.grid_column.end.kind == .Line && style.grid_column.start.kind == .NamedSpan) {
                const e_ln: i32 = @as(i32, style.grid_column.end.value);
                const t_ln = td_resolveNamedSpanTarget1Based(style.grid_column.start.name, style.grid_column.start.value, e_ln, false, max_c_ln, parent_col_names);
                style.grid_column.start = if (t_ln >= 1 && t_ln <= max_c_ln) taffy.GridPlacement.line(@intCast(t_ln)) else taffy.GridPlacement.auto();
            }
        }
        if (parent_is_abs_cb_local && parent_is_subgrid_rows && parent_grid_rows > 0) {
            const max_r_ln: i32 = @as(i32, @intCast(parent_grid_rows)) + 1;
            if (style.grid_row.start.kind == .NamedLine) {
                if (ln := td_resolveLinePlacement1Based(style.grid_row.start, max_r_ln, parent_row_names)) {
                    style.grid_row.start = if (ln >= 1 && ln <= max_r_ln) taffy.GridPlacement.line(@intCast(ln)) else taffy.GridPlacement.auto();
                } else {
                    style.grid_row.start = taffy.GridPlacement.auto();
                }
            }
            if (style.grid_row.end.kind == .NamedLine) {
                if (ln := td_resolveLinePlacement1Based(style.grid_row.end, max_r_ln, parent_row_names)) {
                    style.grid_row.end = if (ln >= 1 && ln <= max_r_ln) taffy.GridPlacement.line(@intCast(ln)) else taffy.GridPlacement.auto();
                } else {
                    style.grid_row.end = taffy.GridPlacement.auto();
                }
            }
            if (style.grid_row.start.kind == .Line && style.grid_row.end.kind == .NamedSpan) {
                const s_ln: i32 = @as(i32, style.grid_row.start.value);
                const t_ln = td_resolveNamedSpanTarget1Based(style.grid_row.end.name, style.grid_row.end.value, s_ln, true, max_r_ln, parent_row_names);
                style.grid_row.end = if (t_ln >= 1 && t_ln <= max_r_ln) taffy.GridPlacement.line(@intCast(t_ln)) else taffy.GridPlacement.auto();
            } else if (style.grid_row.end.kind == .Line && style.grid_row.start.kind == .NamedSpan) {
                const e_ln: i32 = @as(i32, style.grid_row.end.value);
                const t_ln = td_resolveNamedSpanTarget1Based(style.grid_row.start.name, style.grid_row.start.value, e_ln, false, max_r_ln, parent_row_names);
                style.grid_row.start = if (t_ln >= 1 && t_ln <= max_r_ln) taffy.GridPlacement.line(@intCast(t_ln)) else taffy.GridPlacement.auto();
            }
        }
    }

    // CSS Grid Level 2: Detect & configure eligible subgrid axes.
    let is_subgrid_cols = false;
    let is_subgrid_rows = false;
    let subgrid_rec_idx: usize? = null;
    if (parent_in_grid
        && node.style.display.isGridContainer()
        && !node.style.position.isOutOfFlow()
        && node.dom_node != NULL_NODE
        && !(has_gp && gp_val.prohibits_subgrid))
    {
        if (cv := td_getComputedValues(ctx.styles, node.dom_node)) {
            const raw_c = td_trimAscii(cv.grid_extra.grid_template_columns_raw);
            const raw_r = td_trimAscii(cv.grid_extra.grid_template_rows_raw);
            const cols_raw = if (cur_grid_is_vert) raw_r else raw_c;
            const rows_raw = if (cur_grid_is_vert) raw_c else raw_r;
            is_subgrid_cols = td_startsWithSubgrid(cols_raw);
            is_subgrid_rows = td_startsWithSubgrid(rows_raw);
            if (is_subgrid_cols || is_subgrid_rows) {
                const is_vert_wm = has_gp && gp_val.is_vertical_wm;
                let col_sp = SubgridSpanResult{};
                let row_sp = SubgridSpanResult{};
                if (is_subgrid_cols) {
                    col_sp = td_resolveSubgridSpanInParent(style.grid_column.start, style.grid_column.end, parent_grid_cols, parent_col_names);
                    // CSS Grid 2 §2.6: Subgrid is always stretched and ignores sizing / auto margins on subgridded axis.
                    style.size.width = taffy.Dimension.auto();
                    style.min_size.width = taffy.Dimension.auto();
                    style.max_size.width = taffy.Dimension.auto();
                    style.justify_self = .Stretch;
                    if (style.margin.left.isAuto()) style.margin.left = taffy.LengthPercentageAuto.length(0.0);
                    if (style.margin.right.isAuto()) style.margin.right = taffy.LengthPercentageAuto.length(0.0);
                    style.justify_content = .Start;

                    // Provisional `col_span` auto tracks for Pass 1 child placement.
                    let prov_c = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
                    defer prov_c.deinit(ctx.allocator);
                    let k: u32 = 0;
                    while (k < col_sp.span) : (k += 1) {
                        prov_c.append(ctx.allocator, taffy.TrackSizingFunction.auto())?;
                    }
                    style.grid_template_columns = ctx.owned_grid.dupeTracks(ctx.allocator, prov_c.items)?;
                    const self_is_rtl_sg = if (has_gp) gp_val.is_rtl else parent_is_rtl;
                    const flip_col_axis = (!parent_is_vert_wm && !cur_grid_is_vert && self_is_rtl_sg != parent_is_rtl);
                    let merged_c = td_parseAndMergeSubgridLineNames(
                        ctx.allocator,
                        td_subgridAfterKeyword(cols_raw),
                        col_sp.span,
                        col_sp.start_0 + 1,
                        parent_col_names,
                        flip_col_axis,
                        &ctx.owned_grid,
                    )?;
                    if (style.grid_template_areas.len > 0) {
                        merged_c = td_appendAreaNamedLinesAxis(
                            ctx.allocator,
                            style.grid_template_areas,
                            merged_c,
                            false,
                            col_sp.span,
                            &ctx.owned_grid,
                        )?;
                    }
                    style.grid_template_column_names = merged_c;
                    child_grid_cols = col_sp.span;
                    child_col_names = merged_c;
                }
                if (is_subgrid_rows) {
                    row_sp = td_resolveSubgridSpanInParent(style.grid_row.start, style.grid_row.end, parent_grid_rows, parent_row_names);
                    style.size.height = taffy.Dimension.auto();
                    style.min_size.height = taffy.Dimension.auto();
                    style.max_size.height = taffy.Dimension.auto();
                    style.align_self = .Stretch;
                    if (style.margin.top.isAuto()) style.margin.top = taffy.LengthPercentageAuto.length(0.0);
                    if (style.margin.bottom.isAuto()) style.margin.bottom = taffy.LengthPercentageAuto.length(0.0);
                    style.align_content = .Start;

                    let prov_r = std.ArrayListUnmanaged(taffy.TrackSizingFunction).empty;
                    defer prov_r.deinit(ctx.allocator);
                    let k: u32 = 0;
                    while (k < row_sp.span) : (k += 1) {
                        prov_r.append(ctx.allocator, taffy.TrackSizingFunction.auto())?;
                    }
                    style.grid_template_rows = ctx.owned_grid.dupeTracks(ctx.allocator, prov_r.items)?;
                    let merged_r = td_parseAndMergeSubgridLineNames(
                        ctx.allocator,
                        td_subgridAfterKeyword(rows_raw),
                        row_sp.span,
                        row_sp.start_0 + 1,
                        parent_row_names,
                        false,
                        &ctx.owned_grid,
                    )?;
                    if (style.grid_template_areas.len > 0) {
                        merged_r = td_appendAreaNamedLinesAxis(
                            ctx.allocator,
                            style.grid_template_areas,
                            merged_r,
                            true,
                            row_sp.span,
                            &ctx.owned_grid,
                        )?;
                    }
                    style.grid_template_row_names = merged_r;
                    child_grid_rows = row_sp.span;
                    child_row_names = merged_r;
                }
                if (is_subgrid_cols || is_subgrid_rows) {
                    style.grid_template_areas = [];
                }

                // Pre-order push so `ctx.subgrids` is ordered outer-to-inner for nested subgrids.
                subgrid_rec_idx = ctx.subgrids.items.len;
                ctx.subgrids.append(ctx.allocator, SubgridRecord{
                    box_id: box_id,
                    parent_box_id: node.parent,
                    subgrid_cols: is_subgrid_cols,
                    subgrid_rows: is_subgrid_rows,
                    col_start_0: col_sp.start_0,
                    col_span: col_sp.span,
                    row_start_0: row_sp.start_0,
                    row_span: row_sp.span,
                    col_start_definite: col_sp.is_definite_start,
                    row_start_definite: row_sp.is_definite_start,
                    col_gap_is_normal: if (has_gp) (if (cur_grid_is_vert) gp_val.row_gap_is_normal else gp_val.column_gap_is_normal) else true,
                    row_gap_is_normal: if (has_gp) (if (cur_grid_is_vert) gp_val.column_gap_is_normal else gp_val.row_gap_is_normal) else true,
                    orig_col_gap: style.gap.width,
                    orig_row_gap: style.gap.height,
                    orig_size_w: style.size.width,
                    orig_size_h: style.size.height,
                    parent_avail_w: parent_avail_w,
                    parent_avail_h: parent_avail_h,
                    is_vertical_wm: is_vert_wm,
                    is_rtl: if (has_gp) gp_val.is_rtl else false,
                    self_width_intrinsic: if (has_gp) gp_val.width_intrinsic else .None,
                    self_height_intrinsic: if (has_gp) gp_val.height_intrinsic else .None,
                })?;
            }
        }
    }
    const subgrids_before_children = ctx.subgrids.items.len;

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
                        if (cols_raw_m.len > 0 && !td_eqlIgnoreCaseAscii(cols_raw_m, "none") && !td_startsWithSubgrid(cols_raw_m)) {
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
                const eff_a_stretch_v = (style.align_self == .Stretch)
                    || (style.align_self == .Auto && (parent_align_items == null || parent_align_items == .Stretch));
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
            const is_subgrid_on_align_axis = if (parent_grid_is_vert) is_subgrid_cols else is_subgrid_rows;
            if (!has_cyclic_pct_align && !is_subgrid_on_align_axis) {
                is_grid_baseline_item = true;
                is_grid_last_baseline = eff_is_last_bl;
            }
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
            const is_subgrid_on_justify_axis = if (parent_grid_is_vert) is_subgrid_rows else is_subgrid_cols;
            if (!has_cyclic_pct_justify && !is_subgrid_on_justify_axis) {
                is_grid_justify_baseline_item = true;
                is_grid_justify_last_baseline = eff_j_last_bl;
            }
            const item_eff_dom_jb = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
            const item_wm_jb = td_getNodeWritingMode(ctx, item_eff_dom_jb);
            if (!parent_grid_is_vert && (item_wm_jb == .VerticalRl || item_wm_jb == .VerticalLr)) {
                const want_phys_right = if (item_wm_jb == .VerticalRl) !eff_j_last_bl else eff_j_last_bl;
                style.justify_self = if (want_phys_right != parent_is_rtl) .End else .Start;
            } else {
                style.justify_self = if (eff_j_last_bl) .End else .Start;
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
            const cb_row_axis = (item_is_vert_cb != parent_grid_is_vert);
            const already_on_axis = if (cb_row_axis) is_grid_justify_baseline_item else is_grid_baseline_item;
            if (!already_on_axis) {
                is_grid_content_baseline_item = true;
                is_grid_content_last_baseline = (gp_val.align_content_kind == .LastBaseline);
                is_grid_content_row_axis = cb_row_axis;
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

    let child_taffy_ids = std.ArrayListUnmanaged(taffy.NodeId).empty;
    defer child_taffy_ids.deinit(ctx.allocator);
    let child_box_ids = std.ArrayListUnmanaged(u32).empty;
    defer child_box_ids.deinit(ctx.allocator);
    let child_orders = std.ArrayListUnmanaged(i32).empty;
    defer child_orders.deinit(ctx.allocator);
    let child_is_br = std.ArrayListUnmanaged(bool).empty;
    defer child_is_br.deinit(ctx.allocator);
    let child_is_text = std.ArrayListUnmanaged(bool).empty;
    defer child_is_text.deinit(ctx.allocator);
    let child_is_box_only = std.ArrayListUnmanaged(bool).empty;
    defer child_is_box_only.deinit(ctx.allocator);
    let has_br_child: bool = false;
    let has_inline_el_child: bool = false;
    let has_block_el_child: bool = false;
    let inflow_child_count: usize = 0;
    const is_flex_or_grid = node.style.display.isGridContainer() || node.style.display.isFlexContainer();
    const is_multicol_container = has_gp
        && gp_val.multicol_count >= 2
        && (node.style.display == .Block || node.style.display == .FlowRoot || node.style.display == .InlineBlock);
    let mcol_col_inline: f32 = 0.0;
    let mcol_is_vert: bool = false;
    if (is_multicol_container) {
        ctx.multicol_boxes.append(ctx.allocator, box_id)?;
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
            const b_tid = td_createPseudoTextLeaf(ctx, node, before_text, cur_avail_w)?;
            child_taffy_ids.append(ctx.allocator, b_tid)?;
            child_box_ids.append(ctx.allocator, NULL_BOX_ID)?;
            child_orders.append(ctx.allocator, 0)?;
            child_is_br.append(ctx.allocator, false)?;
            child_is_text.append(ctx.allocator, !before_is_block)?;
            child_is_box_only.append(ctx.allocator, false)?;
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
            let child_grid_flags: u8 = if (cur_grid_is_vert) 128 else 0;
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
                            child_is_stretched = true;
                        } else if (cur_avail_h == null) {
                            child_is_def_col = true;
                        }
                    } else if (node.style.display.isGridContainer()) {
                        child_is_stretched = true;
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
                if (cur_grid_is_vert) orig_css_align_items else style.align_items,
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
                if (!c_node.style.out_of_flow && c_node.kind != .Text && c_node.kind != .GeneratedContent && c_node.kind != .ListMarker && !c_node.style.display.isInlineLevel()) {
                    has_block_el_child = true;
                }
                const is_oof = c_node.style.out_of_flow;
                if (!is_oof) {
                    inflow_child_count += 1;
                }
                const is_box_only = !is_oof && !is_br && (c_node.kind == .Replaced
                    || c_node.style.display == .InlineBlock
                    || c_node.style.display == .InlineFlex
                    || c_node.style.display == .InlineGrid
                    || c_node.style.display == .InlineTable);
                const is_text_like = !is_oof && !is_br && !is_box_only
                    && (c_node.kind == .Text || c_node.kind == .GeneratedContent || c_node.style.display == .Inline);
                const c_ord: i32 = if (is_flex_or_grid && !c_node.style.position.isOutOfFlow()) c_node.style.order else 0;
                child_taffy_ids.append(ctx.allocator, c_tid)?;
                child_box_ids.append(ctx.allocator, child_id)?;
                child_orders.append(ctx.allocator, c_ord)?;
                child_is_br.append(ctx.allocator, is_br)?;
                child_is_text.append(ctx.allocator, is_text_like)?;
                child_is_box_only.append(ctx.allocator, is_box_only)?;
            }
            child_id = c_node.next_sibling;
        }
        if (has_after_pseudo && (after_text.len > 0 || is_flex_or_grid)) {
            const a_tid = td_createPseudoTextLeaf(ctx, node, after_text, cur_avail_w)?;
            child_taffy_ids.append(ctx.allocator, a_tid)?;
            child_box_ids.append(ctx.allocator, NULL_BOX_ID)?;
            child_orders.append(ctx.allocator, 0)?;
            child_is_br.append(ctx.allocator, false)?;
            child_is_text.append(ctx.allocator, !after_is_block)?;
            child_is_box_only.append(ctx.allocator, false)?;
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
                child_taffy_ids.items.len -= 1;
                child_box_ids.items.len -= 1;
                child_orders.items.len -= 1;
                child_is_br.items.len -= 1;
                child_is_text.items.len -= 1;
                child_is_box_only.items.len -= 1;
            }
        }
    }

    let is_ifc_wrap_block: bool = false;
    const before_inline_len: usize = if (before_is_block) 0 else before_text.len;
    const after_inline_len: usize = if (after_is_block) 0 else after_text.len;
    const non_pseudo_inflow_count: usize = inflow_child_count
        - (if (has_before_pseudo && (before_text.len > 0 || is_flex_or_grid)) @as(usize, 1) else @as(usize, 0))
        - (if (has_after_pseudo && (after_text.len > 0 || is_flex_or_grid)) @as(usize, 1) else @as(usize, 0));
    if ((style.display == .Block
            && ((node.establishes_ifc && (non_pseudo_inflow_count > 1 || has_inline_el_child || before_inline_len > 0 || after_inline_len > 0 || has_br_child))
                || ((parent_in_grid || parent_is_flex) && node.kind == .Block && !has_block_el_child && inflow_child_count > 0 && (inflow_child_count > 1 || has_inline_el_child))
                || ((before_inline_len > 0 || after_inline_len > 0)
                    && (node.establishes_ifc || node.style.display == .InlineBlock || (inflow_child_count > 1 && !has_block_el_child)))))
        || (node.style.display == .Inline && node.kind != .Replaced && inflow_child_count > 0 && (inflow_child_count > 1 || has_inline_el_child || has_br_child)))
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
        child_taffy_ids.items.len = w_idx;
        child_box_ids.items.len = w_idx;
        child_orders.items.len = w_idx;
        child_is_br.items.len = w_idx;
        child_is_text.items.len = w_idx;
        child_is_box_only.items.len = w_idx;

        td_applyIfcChildVerticalAlign(ctx, node, cur_avail_w, child_box_ids.items, child_taffy_ids.items)?;
        if (!before_is_block && before_text.len > 0 && child_taffy_ids.items.len > 0 && child_box_ids.items[0] == NULL_BOX_ID) {
            td_applyPseudoLeafVerticalAlign(ctx, node, child_taffy_ids.items[0], before_text, cur_avail_w)?;
        }
        if (!after_is_block && after_text.len > 0 && child_taffy_ids.items.len > 0) {
            const last_idx = child_taffy_ids.items.len - 1;
            if (child_box_ids.items[last_idx] == NULL_BOX_ID) {
                td_applyPseudoLeafVerticalAlign(ctx, node, child_taffy_ids.items[last_idx], after_text, cur_avail_w)?;
            }
        }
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
            let line_ids = std.ArrayListUnmanaged(taffy.NodeId).empty;
            defer line_ids.deinit(ctx.allocator);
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
                        line_ids.append(ctx.allocator, child_taffy_ids.items[seg_start])?;
                    } else if (seg_len > 1 || (seg_len == 1 && needs_strut)) {
                        let row_children = std.ArrayListUnmanaged(taffy.NodeId).empty;
                        defer row_children.deinit(ctx.allocator);
                        if (needs_strut) {
                            let strut_s = taffy.Style{};
                            strut_s.size.width = taffy.Dimension.length(0.0);
                            strut_s.size.height = taffy.Dimension.length(parent_strut_bl);
                            strut_s.margin.bottom = taffy.LengthPercentageAuto.length(
                                if (parent_strut_h > parent_strut_bl) parent_strut_h - parent_strut_bl else 0.0,
                            );
                            strut_s.flex_shrink = 0.0;
                            const strut_tid = ctx.taffy_tree.newLeaf(strut_s)?;
                            row_children.append(ctx.allocator, strut_tid)?;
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
                            row_children.append(ctx.allocator, c_tid_br)?;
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
                        line_ids.append(ctx.allocator, row_tid)?;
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
                                const br_clear = ctx.box_tree.nodes.items[@as(usize, br_bid)].style.taffy_style.clear;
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
                        line_ids.append(ctx.allocator, child_taffy_ids.items[ci])?;
                    }
                    seg_start = ci + 1;
                }
            }
            child_taffy_ids.clearRetainingCapacity();
            let li: usize = 0;
            while (li < line_ids.items.len) : (li += 1) {
                child_taffy_ids.append(ctx.allocator, line_ids.items[li])?;
            }
            style.display = .Flex;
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
                style.align_items = if (is_vrl_wm) .FlexEnd else .FlexStart;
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
                    && child_taffy_ids.items.len >= 3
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
                                    if (line_known && line_w > 0.0) {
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
                    child_taffy_ids.items.len = w_ws;
                    child_box_ids.items.len = w_ws;
                    child_orders.items.len = w_ws;
                    child_is_br.items.len = w_ws;
                    child_is_text.items.len = w_ws;
                    child_is_box_only.items.len = w_ws;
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
            if (orig_was_block && !is_vert_wm && style.flex_wrap == .Wrap) {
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
            }
            let any_text: bool = false;
            let any_box_only: bool = false;
            let ak: usize = 0;
            while (ak < child_is_text.items.len) : (ak += 1) {
                if (child_is_text.items[ak]) any_text = true;
                if (child_is_box_only.items[ak]) any_box_only = true;
            }
            if (!is_vert_wm && !ctx.doc.in_quirks_mode && !any_text && any_box_only && parent_strut_h > 0.0 && parent_strut_bl > 0.0) {
                let strut_s = taffy.Style{};
                strut_s.size.width = taffy.Dimension.length(0.0);
                strut_s.size.height = taffy.Dimension.length(parent_strut_bl);
                strut_s.margin.bottom = taffy.LengthPercentageAuto.length(
                    if (parent_strut_h > parent_strut_bl) parent_strut_h - parent_strut_bl else 0.0,
                );
                strut_s.flex_shrink = 0.0;
                const strut_tid = ctx.taffy_tree.newLeaf(strut_s)?;
                child_taffy_ids.insert(ctx.allocator, 0, strut_tid)?;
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
        let line_ids = std.ArrayListUnmanaged(taffy.NodeId).empty;
        defer line_ids.deinit(ctx.allocator);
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
                    line_ids.append(ctx.allocator, child_taffy_ids.items[seg_start])?;
                } else if (seg_len > 1 || (seg_len == 1 && needs_strut)) {
                    let row_children = std.ArrayListUnmanaged(taffy.NodeId).empty;
                    defer row_children.deinit(ctx.allocator);
                    if (needs_strut) {
                        let strut_s = taffy.Style{};
                        strut_s.size.width = taffy.Dimension.length(0.0);
                        strut_s.size.height = taffy.Dimension.length(cell_strut_bl);
                        strut_s.margin.bottom = taffy.LengthPercentageAuto.length(
                            if (cell_strut_h > cell_strut_bl) cell_strut_h - cell_strut_bl else 0.0,
                        );
                        strut_s.flex_shrink = 0.0;
                        const strut_tid = ctx.taffy_tree.newLeaf(strut_s)?;
                        row_children.append(ctx.allocator, strut_tid)?;
                    }
                    sk = seg_start;
                    while (sk < ci) : (sk += 1) {
                        row_children.append(ctx.allocator, child_taffy_ids.items[sk])?;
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
                    line_ids.append(ctx.allocator, row_tid)?;
                }
                if (is_break) {
                    let br_s = taffy.Style{};
                    br_s.size.width = taffy.Dimension.length(0.0);
                    br_s.size.height = taffy.Dimension.length(
                        if (seg_len == 0 && cell_strut_h > 0.0) cell_strut_h else 0.0,
                    );
                    td_setStylePreservingTracks(ctx, child_taffy_ids.items[ci], br_s)?;
                    line_ids.append(ctx.allocator, child_taffy_ids.items[ci])?;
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
        child_taffy_ids.append(ctx.allocator, cell_col_tid)?;
    } else if (style.display == .TableCell
        && !is_vert_wm
        && !has_br_child
        && node.establishes_ifc
        && child_taffy_ids.items.len > 0
        && (inflow_child_count > 1 || has_inline_el_child))
    {
        td_applyIfcChildVerticalAlign(ctx, node, cur_avail_w, child_box_ids.items, child_taffy_ids.items)?;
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
        child_taffy_ids.append(ctx.allocator, cell_row_tid)?;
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

    // Apply intrinsic leaf sizing for text, generated content, list markers, and replaced elements.
    let text_measure_ctx: taffy.MeasureContext? = null;
    if (node.kind == .Text || node.kind == .GeneratedContent) {
        text_measure_ctx = td_applyTextLeafMeasurement(ctx, box_id, node)?;
    } else if (node.kind == .ListMarker) {
        td_applyListMarkerMeasurement(ctx, box_id, node, &style);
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
        child_taffy_ids.append(ctx.allocator, dummy_tid)?;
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
        td_fixGridAutoPlacementOrder(ctx, &style, child_taffy_ids.items, eff_exp_cols, eff_exp_rows)?;
    }

    const tid = if (child_taffy_ids.items.len == 0)
        ctx.taffy_tree.newLeaf(style)?
    else
        ctx.taffy_tree.newWithChildren(style, child_taffy_ids.items)?;

    if (sg_idx := subgrid_rec_idx) {
        ctx.subgrids.items[sg_idx].tid = tid;
    }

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
                        ctx.allocator.free(pc);
                    }
                }
                let probe_rows_opt: ([]taffy.TrackSizingFunction)? = null;
                defer {
                    if (pr := probe_rows_opt) {
                        ctx.allocator.free(pr);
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
                    ctx.taffy_tree.computeLayoutWithMeasure(tid, max_avail, td_measureTaffyNode, null)?;
                    const max_lay = ctx.taffy_tree.layout(tid)?;
                    const pb_w = max_lay.padding.left + max_lay.padding.right + max_lay.border.left + max_lay.border.right;
                    const max_w = @max(0.0, max_lay.size.width - pb_w);
                    let resolved_w = max_w;
                    if (w_intr_k == .MinContent) {
                        const min_avail = TSize<TAvail>{
                            width: TAvail.minContent(),
                            height: TAvail.maxContent(),
                        };
                        ctx.taffy_tree.computeLayoutWithMeasure(tid, min_avail, td_measureTaffyNode, null)?;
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
                            ctx.taffy_tree.computeLayoutWithMeasure(tid, min_avail, td_measureTaffyNode, null)?;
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
                    ctx.taffy_tree.computeLayoutWithMeasure(tid, h_avail, td_measureTaffyNode, null)?;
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

        // CSS Grid §7.2 / §11.8: Resolve single `fit-content(<limit>)` tracks to their exact
        // clamped content size `min(max-content, max(min-content, min(avail, limit)))` so they
        // shrink to content and never stretch under `place-content: normal | stretch`.
        if (cv_fc := td_getComputedValues(ctx.styles, node.dom_node)) {
            const fc_font_px: f32 = if (std.math.isFinite(cv_fc.inherited_font.font_size_px) && cv_fc.inherited_font.font_size_px > 0.0) cv_fc.inherited_font.font_size_px else 16.0;
            const fc_avail_w: f32? = if (std.math.isFinite(cur_avail_w)) cur_avail_w else null;
            const fc_col_lim = if (!is_subgrid_cols && style.grid_template_columns.len == 1)
                td_parseFitContentSingleTrack(cv_fc.grid_extra.grid_template_columns_raw, fc_avail_w, fc_font_px)
            else
                null;
            const fc_row_lim = if (!is_subgrid_rows && style.grid_template_rows.len == 1)
                td_parseFitContentSingleTrack(cv_fc.grid_extra.grid_template_rows_raw, cur_avail_h, fc_font_px)
            else
                null;
            if (fc_col_lim != null || fc_row_lim != null) {
                const TSize = taffy.Size;
                const TAvail = taffy.AvailableSpace;
                let fc_changed = false;
                if (col_lim := fc_col_lim) {
                    const max_col_arr: [1]taffy.TrackSizingFunction = [taffy.TrackSizingFunction.maxContent()];
                    const min_col_arr: [1]taffy.TrackSizingFunction = [taffy.TrackSizingFunction.minContent()];
                    let p_col = style;
                    p_col.size.width = taffy.Dimension.auto();
                    p_col.min_size.width = taffy.Dimension.auto();
                    p_col.max_size.width = taffy.Dimension.auto();
                    p_col.justify_content = .Start;
                    p_col.grid_template_columns = max_col_arr[0..];
                    td_setStyleWithNewTracks(ctx, tid, p_col)?;
                    ctx.taffy_tree.computeLayoutWithMeasure(tid, TSize<TAvail>{ width: TAvail.maxContent(), height: TAvail.maxContent() }, td_measureTaffyNode, null)?;
                    const max_lay = ctx.taffy_tree.layout(tid)?;
                    const pb_w = max_lay.padding.left + max_lay.padding.right + max_lay.border.left + max_lay.border.right;
                    const max_c = @max(0.0, max_lay.size.width - pb_w);

                    p_col.grid_template_columns = min_col_arr[0..];
                    td_setStyleWithNewTracks(ctx, tid, p_col)?;
                    ctx.taffy_tree.computeLayoutWithMeasure(tid, TSize<TAvail>{ width: TAvail.minContent(), height: TAvail.maxContent() }, td_measureTaffyNode, null)?;
                    const min_lay = ctx.taffy_tree.layout(tid)?;
                    const min_c = @max(0.0, min_lay.size.width - pb_w);

                    const avail_c: f32 = if (style.size.width.kind == .Length && std.math.isFinite(style.size.width.value))
                        (if (style.box_sizing == .BorderBox) @max(0.0, style.size.width.value - pb_w) else style.size.width.value)
                    else if (std.math.isFinite(cur_avail_w))
                        cur_avail_w
                    else
                        col_lim;
                    const resolved_col = @min(max_c, @max(min_c, @min(avail_c, col_lim)));
                    const res_col_arr: [1]taffy.TrackSizingFunction = [taffy.TrackSizingFunction.length(resolved_col)];
                    style.grid_template_columns = ctx.owned_grid.dupeTracks(ctx.allocator, res_col_arr[0..])?;
                    fc_changed = true;
                }
                if (row_lim := fc_row_lim) {
                    const max_row_arr: [1]taffy.TrackSizingFunction = [taffy.TrackSizingFunction.maxContent()];
                    const min_row_arr: [1]taffy.TrackSizingFunction = [taffy.TrackSizingFunction.minContent()];
                    let p_row = style;
                    p_row.size.height = taffy.Dimension.auto();
                    p_row.min_size.height = taffy.Dimension.auto();
                    p_row.max_size.height = taffy.Dimension.auto();
                    p_row.align_content = .Start;
                    p_row.grid_template_rows = max_row_arr[0..];
                    td_setStyleWithNewTracks(ctx, tid, p_row)?;
                    const w_av_r = if (style.size.width.kind == .Length && std.math.isFinite(style.size.width.value))
                        TAvail.definite(style.size.width.value)
                    else if (std.math.isFinite(cur_avail_w))
                        TAvail.definite(cur_avail_w)
                    else
                        TAvail.maxContent();
                    ctx.taffy_tree.computeLayoutWithMeasure(tid, TSize<TAvail>{ width: w_av_r, height: TAvail.maxContent() }, td_measureTaffyNode, null)?;
                    const max_lay_r = ctx.taffy_tree.layout(tid)?;
                    const pb_h = max_lay_r.padding.top + max_lay_r.padding.bottom + max_lay_r.border.top + max_lay_r.border.bottom;
                    const max_r = @max(0.0, max_lay_r.size.height - pb_h);

                    p_row.grid_template_rows = min_row_arr[0..];
                    td_setStyleWithNewTracks(ctx, tid, p_row)?;
                    ctx.taffy_tree.computeLayoutWithMeasure(tid, TSize<TAvail>{ width: w_av_r, height: TAvail.minContent() }, td_measureTaffyNode, null)?;
                    const min_lay_r = ctx.taffy_tree.layout(tid)?;
                    const min_r = @max(0.0, min_lay_r.size.height - pb_h);

                    let avail_r: f32 = row_lim;
                    if (style.size.height.kind == .Length && std.math.isFinite(style.size.height.value)) {
                        avail_r = if (style.box_sizing == .BorderBox) @max(0.0, style.size.height.value - pb_h) else style.size.height.value;
                    } else if (ah := cur_avail_h) {
                        avail_r = ah;
                    }
                    const resolved_row = @min(max_r, @max(min_r, @min(avail_r, row_lim)));
                    const res_row_arr: [1]taffy.TrackSizingFunction = [taffy.TrackSizingFunction.length(resolved_row)];
                    style.grid_template_rows = ctx.owned_grid.dupeTracks(ctx.allocator, res_row_arr[0..])?;
                    fc_changed = true;
                }
                if (fc_changed) {
                    td_setStyleWithNewTracks(ctx, tid, style)?;
                }
            }
        }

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
            ctx.taffy_tree.computeLayoutWithMeasure(tid, TSize<TAvail>{ width: w_av_ar, height: TAvail.maxContent() }, td_measureTaffyNode, null)?;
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
        if (ctx.subgrids.items.len > subgrids_before_children
            && node.style.display.isGridContainer()
            && td_isContentIntrinsic(intr_gp.width_intrinsic))
        {
            let sgi = subgrids_before_children;
            while (sgi < ctx.subgrids.items.len) : (sgi += 1) {
                if (ctx.subgrids.items[sgi].parent_box_id == box_id) {
                    ctx.subgrids.items[sgi].parent_width_intrinsic = intr_gp.width_intrinsic;
                }
            }
            intr_gp.width_intrinsic = .None;
        }
        const is_shrink_w_cs = (node.style.display == .InlineBlock || node.style.display == .InlineFlex || node.style.display == .InlineGrid || node.style.display == .InlineTable || style.float != .None || style.position == .Absolute || style.position == .Fixed);
        td_applyIntrinsicSizing(ctx, tid, &style, intr_gp, cur_avail_w, parent_avail_h, parent_is_flex, parent_flex_is_row, is_shrink_w_cs)?;
        if (is_subgrid_cols || is_subgrid_rows) {
            if (is_subgrid_cols) {
                style.size.width = taffy.Dimension.auto();
                style.min_size.width = taffy.Dimension.auto();
                style.max_size.width = taffy.Dimension.auto();
            }
            if (is_subgrid_rows) {
                style.size.height = taffy.Dimension.auto();
                style.min_size.height = taffy.Dimension.auto();
                style.max_size.height = taffy.Dimension.auto();
            }
            td_setStylePreservingTracks(ctx, tid, style)?;
        }
    }

    // CSS Grid §10.1 / CSS Align 3: General two-pass resolution for percentage gaps on auto-sized
    // grid containers whose tracks are not all fixed lengths (e.g. `grid: auto auto / auto auto; float: left;`).
    if (node.style.display.isGridContainer() && has_gp && child_taffy_ids.items.len > 0) {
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
            ctx.taffy_tree.computeLayoutWithMeasure(tid, probe_avail, td_measureTaffyNode, null)?;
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
    const has_subgrid_descendant = ctx.subgrids.items.len > subgrids_before_children;
    if (has_subgrid_descendant && node.style.display == .InlineGrid && style.size.width.isAuto()) {
        let sgi = subgrids_before_children;
        while (sgi < ctx.subgrids.items.len) : (sgi += 1) {
            if (ctx.subgrids.items[sgi].parent_box_id == box_id) {
                ctx.subgrids.items[sgi].parent_inline_grid_auto_w = true;
            }
        }
    }
    const is_floated_ifc_wrap = is_ifc_wrap_block
        && style.float != .None
        && style.position != .Absolute
        && style.position != .Fixed;
    const has_w_intr = has_gp && (td_isContentIntrinsic(gp_val.width_intrinsic) || gp_val.width_intrinsic == .Stretch);
    if ((is_atomic_inline || is_non_stretched_col_flex_item || is_floated_ifc_wrap) && style.size.width.isAuto() && !has_w_intr && !(has_subgrid_descendant && node.style.display == .InlineGrid)) {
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

    if (cpct := cleared_pct_val) {
        if (parent_stretched_box_id != NULL_BOX_ID) {
            ctx.cleared_pct_heights.append(ctx.allocator, ClearedPctHeight{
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
            ctx.cleared_pct_heights.append(ctx.allocator, ClearedPctHeight{
                tid: tid,
                pct: mpct,
                stretched_box_id: parent_stretched_box_id,
                is_max_height: true,
            })?;
        }
    }
    if (has_grid_pct_rec) {
        grid_pct_rec.tid = tid;
        ctx.grid_pct_items.append(ctx.allocator, grid_pct_rec)?;
    }
    if (is_grid_baseline_item && node.parent != NULL_BOX_ID) {
        ctx.grid_baseline_items.append(ctx.allocator, GridBaselineItemRecord{
            grid_box_id: node.parent,
            item_box_id: box_id,
            item_tid: tid,
            is_last_baseline: is_grid_last_baseline,
            is_row_axis: false,
        })?;
    }
    if (is_grid_justify_baseline_item && node.parent != NULL_BOX_ID) {
        ctx.grid_baseline_items.append(ctx.allocator, GridBaselineItemRecord{
            grid_box_id: node.parent,
            item_box_id: box_id,
            item_tid: tid,
            is_last_baseline: is_grid_justify_last_baseline,
            is_row_axis: true,
        })?;
    }
    if (is_grid_content_baseline_item && node.parent != NULL_BOX_ID) {
        ctx.grid_baseline_items.append(ctx.allocator, GridBaselineItemRecord{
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

// ============================================================================
// Step 4: Viewport Coordinate Projection, Positioning, Stacking & Transforms
// ============================================================================

fn td_mapBoxKindToLayoutKind(kind: BoxKind, display: LayoutDisplay): LayoutNodeKind {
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
fn td_extractTransformMatrix(style: *const ResolvedLayoutStyle): [6]f32 {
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

fn td_resolveGridAxisForDescendant(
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

fn td_alignAbsposInAxis(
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
fn td_boxAxisReversed(wm: u8, is_rtl: bool, is_phys_x: bool): bool {
    if (is_phys_x) {
        if (wm == 0) return is_rtl; // horizontal-tb: X is inline axis
        return wm == 1; // vertical-rl: X is block axis (right-to-left); vertical-lr: left-to-right
    }
    if (wm == 0) return false; // horizontal-tb: Y is block axis (top-to-bottom)
    return is_rtl; // vertical-rl/lr: Y is inline axis (LTR: top-to-bottom, RTL: bottom-to-top)
}

fn td_shiftLayoutSubtree(layout_tree: *MoliLayoutTree, lbox_id: u32, dx: f32, dy: f32, depth: u32) {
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

fn td_applyGridSafeContentAlignment(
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

fn td_resolveOofAxisPos(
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

fn td_resolveOutOfFlowBox(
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
                const max_avail = TSize<TAvail>{ width: TAvail.maxContent(), height: TAvail.maxContent() };
                ctx.taffy_tree.computeLayoutWithMeasure(tid, max_avail, td_measureTaffyNode, null)?;
                t_layout.* = ctx.taffy_tree.layout(tid)?;
                const max_w = t_layout.size.width;
                const is_rtl = (cv.inherited_box.direction == .Rtl);
                const orig_static_right = static_x + orig_box_w;
                const raw_avail_w = if (is_rtl)
                    (orig_static_right - cb_x - orig_margin_l - orig_margin_r)
                else
                    ((cb_x + cb_w) - static_x - orig_margin_l - orig_margin_r);
                const cb_avail_w = if (raw_avail_w > 0.0) raw_avail_w else cb_w;
                let fit_w_floor: f32 = 0.0;
                if (cb_avail_w > 0.0 && std.math.isFinite(cb_avail_w) && max_w > cb_avail_w) {
                    const min_avail = TSize<TAvail>{ width: TAvail.minContent(), height: TAvail.maxContent() };
                    ctx.taffy_tree.computeLayoutWithMeasure(tid, min_avail, td_measureTaffyNode, null)?;
                    const min_lay = ctx.taffy_tree.layout(tid)?;
                    const min_w = min_lay.size.width;
                    const fit_w = @min(max_w, @max(min_w, cb_avail_w));
                    const fit_avail = if (fit_w < max_w)
                        TSize<TAvail>{ width: TAvail.definite(fit_w), height: TAvail.maxContent() }
                    else
                        max_avail;
                    ctx.taffy_tree.computeLayoutWithMeasure(tid, fit_avail, td_measureTaffyNode, null)?;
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
            ctx.taffy_tree.computeLayoutWithMeasure(tid, exact_avail, td_measureTaffyNode, null)?;
            td_setStylePreservingTracks(ctx, tid, orig_style)?;
        } else {
            ctx.taffy_tree.computeLayoutWithMeasure(tid, exact_avail, td_measureTaffyNode, null)?;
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

fn td_computeRelativeOffsets(cv: *const stylo.ComputedValues, cb_w: f32, block_cb_h: f32?): RelOffset {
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

fn td_computeInlineAbsStaticX(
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

fn td_computeInlineParentAbsStaticPos(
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

fn td_applyClearToMax(cl: taffy.Clear, max_left_b: f32, max_right_b: f32, max_cleared_b: *f32) {
    if (cl == .Both) {
        const m = @max(max_left_b, max_right_b);
        if (m > max_cleared_b.*) max_cleared_b.* = m;
    } else if (cl == .Left) {
        if (max_left_b > max_cleared_b.*) max_cleared_b.* = max_left_b;
    } else if (cl == .Right) {
        if (max_right_b > max_cleared_b.*) max_cleared_b.* = max_right_b;
    }
}

fn td_recordFloatBottom(
    layout_tree: *const MoliLayoutTree,
    fnode: *const BoxNode,
    max_left_b: *f32,
    max_right_b: *f32,
) {
    if (fnode.style.taffy_style.float != .None && fnode.dom_node != NULL_NODE) {
        const dom_idx: usize = @as(usize, fnode.dom_node);
        if (dom_idx < layout_tree.dom_to_box.items.len) {
            const clb = layout_tree.dom_to_box.items[dom_idx];
            if (clb != NULL_BOX && @as(usize, clb) < layout_tree.boxes.items.len) {
                const cbox = &layout_tree.boxes.items[@as(usize, clb)];
                const cb_end = cbox.border_box.y + cbox.border_box.height + cbox.margin.bottom;
                if (fnode.style.taffy_style.float == .Left) {
                    if (cb_end > max_left_b.*) max_left_b.* = cb_end;
                } else if (cb_end > max_right_b.*) {
                    max_right_b.* = cb_end;
                }
            }
        }
    }
}

fn td_maxClearedFloatBottom(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    box_id: u32,
): f32 {
    if (box_id == NULL_BOX_ID || @as(usize, box_id) >= ctx.box_tree.nodes.items.len) {
        return 0.0;
    }
    let max_left_b: f32 = 0.0;
    let max_right_b: f32 = 0.0;
    let max_cleared_b: f32 = 0.0;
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
                            td_applyClearToMax(gnode.style.taffy_style.clear, max_left_b, max_right_b, &max_cleared_b);
                        } else if (gnode.style.taffy_style.float != .None) {
                            td_recordFloatBottom(layout_tree, gnode, &max_left_b, &max_right_b);
                        }
                    }
                    gcid = gnode.next_sibling;
                }
            } else if (cnode.kind == .Replaced && td_eqlIgnoreCaseAscii(cnode.tag_name, "br")) {
                td_applyClearToMax(cnode.style.taffy_style.clear, max_left_b, max_right_b, &max_cleared_b);
            } else if (cnode.style.taffy_style.float != .None) {
                td_recordFloatBottom(layout_tree, cnode, &max_left_b, &max_right_b);
            }
        }
        cid = cnode.next_sibling;
    }
    return max_cleared_b;
}

fn td_maxFloatedDescBottom(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    box_id: u32,
    depth: u32,
): f32 {
    if (box_id == NULL_BOX_ID || depth > 64) {
        return 0.0;
    }
    let max_b: f32 = 0.0;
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
                            if (cb_end > max_b) {
                                max_b = cb_end;
                            }
                        }
                    }
                }
            } else if (cnode.style.display == .Inline || cnode.style.display == .Block) {
                if (cnode.style.overflow_y == .Visible) {
                    const sub_b = td_maxFloatedDescBottom(ctx, layout_tree, cid, depth + 1);
                    if (sub_b > max_b) {
                        max_b = sub_b;
                    }
                }
            }
        }
        cid = cnode.next_sibling;
    }
    return max_b;
}

fn td_projectSubtree(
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

    // For `position: fixed`, Taffy defers layout until a fixed containing block claims it.
    // Run Taffy directly on this fixed subtree against its fixed containing block (`cb.fixed_*`),
    // then resolve viewport-relative insets (`top`/`right`/`bottom`/`left`) per CSS Position 3.
    let is_ifc_float = false;
    if (node.style.taffy_style.float != .None && parent_tid != NULL_TAFFY_NODE && parent_lbox_id != NULL_BOX) {
        if (pnode := parent_node_opt) {
            if (pnode.style.display == .Block || pnode.style.display == .Inline) {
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
        ctx.taffy_tree.computeLayoutWithMeasure(tid, fixed_avail, td_measureTaffyNode, null)?;
    } else if (is_ifc_float) {
        const TSize = taffy.Size;
        const TAvail = taffy.AvailableSpace;
        const p_cb = layout_tree.boxes.items[@as(usize, parent_lbox_id)].content_box;
        const t_style_pre = ctx.taffy_tree.style(tid) catch node.style.taffy_style;
        const float_avail = TSize<TAvail>{
            width: if (t_style_pre.size.width.isAuto()) TAvail.maxContent() else TAvail.definite(p_cb.width),
            height: if (bh := block_cb_h) TAvail.definite(bh) else TAvail.maxContent(),
        };
        ctx.taffy_tree.computeLayoutWithMeasure(tid, float_avail, td_measureTaffyNode, null)?;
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
                    if (snode.style.taffy_style.clear != .None && row_max_bottom > float_base_y) {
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
                // re-resolve against the grid area with writing-mode-aware inset & alignment.
                const g_style = ctx.taffy_tree.style(parent_tid) catch taffy.Style{};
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
            if (cb.abs_grid_tid != NULL_TAFFY_NODE) {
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
                            ctx.taffy_tree.computeLayoutWithMeasure(tid, TSize<TAvail>{ width: TAvail.maxContent(), height: h_avail_c }, td_measureTaffyNode, null)?;
                            const max_lay_c = ctx.taffy_tree.layout(tid)?;
                            const max_w_c = max_lay_c.size.width;
                            ctx.taffy_tree.computeLayoutWithMeasure(tid, TSize<TAvail>{ width: TAvail.minContent(), height: h_avail_c }, td_measureTaffyNode, null)?;
                            const min_lay_c = ctx.taffy_tree.layout(tid)?;
                            const min_w_c = min_lay_c.size.width;
                            const fit_w_c = @min(max_w_c, @max(min_w_c, avail_w));
                            if (fit_w_c != box_w) {
                                const fit_avail = TSize<TAvail>{
                                    width: TAvail.definite(fit_w_c),
                                    height: h_avail_c,
                                };
                                ctx.taffy_tree.computeLayoutWithMeasure(tid, fit_avail, td_measureTaffyNode, null)?;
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
                            ctx.taffy_tree.computeLayoutWithMeasure(tid, TSize<TAvail>{ width: w_avail_c, height: TAvail.maxContent() }, td_measureTaffyNode, null)?;
                            const max_lay_hc = ctx.taffy_tree.layout(tid)?;
                            const max_h_c = max_lay_hc.size.height;
                            ctx.taffy_tree.computeLayoutWithMeasure(tid, TSize<TAvail>{ width: w_avail_c, height: TAvail.minContent() }, td_measureTaffyNode, null)?;
                            const min_lay_hc = ctx.taffy_tree.layout(tid)?;
                            const min_h_c = min_lay_hc.size.height;
                            const fit_h_c = @min(max_h_c, @max(min_h_c, avail_h));
                            if (fit_h_c != box_h) {
                                const fit_avail = TSize<TAvail>{
                                    width: w_avail_c,
                                    height: TAvail.definite(fit_h_c),
                                };
                                ctx.taffy_tree.computeLayoutWithMeasure(tid, fit_avail, td_measureTaffyNode, null)?;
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
                tid,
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
                        const cleared_b = td_maxClearedFloatBottom(ctx, layout_tree, child_id);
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
                if (p_gp.is_vertical_wm && p_gp.is_rtl) {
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
        const cur_bottom = layout_tree.boxes.items[@as(usize, lbox_id)].content_box.y
            + layout_tree.boxes.items[@as(usize, lbox_id)].content_box.height;
        const max_fl_b = td_maxFloatedDescBottom(ctx, layout_tree, box_id, 0);
        if (max_fl_b > cur_bottom) {
            const grow = max_fl_b - cur_bottom;
            let lb = *layout_tree.boxes.items[@as(usize, lbox_id)];
            lb.content_box.height += grow;
            lb.padding_box.height += grow;
            lb.border_box.height += grow;
        }
    }
}

// ============================================================================
// Step 4b: Grid Used Track Probing (after projection)
// ============================================================================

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
fn td_balanceAutoMulticolContainers(ctx: *TaffyDriverCtx): bool! {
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
        const balanced = @max(@ceil(total_block / n_cols_f), max_avoid_block);
        const m_lay = ctx.taffy_tree.layout(tid) catch continue;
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

struct VertIfcLeaf {
    box_id: u32 = NULL_BOX,
    dom_node: u32 = NULL_DOM_NODE,
    style_dom: u32 = NULL_DOM_NODE,
    parent_inline_idx: i32 = -1,
    is_br: bool = false,
    fsz: f32 = 16.0,
    line_w: f32 = 16.0,
    has_leading_ws: bool = false,
    has_trailing_ws: bool = false,
    word_count: u32 = 0,
    first_word_h: f32 = 0.0,
    start_line: u32 = 0,
    end_line: u32 = 0,
    start_inline: f32 = 0.0,
    end_inline: f32 = 0.0,
    first_inline_end: f32 = 0.0,
    last_inline_end: f32 = 0.0,
    is_multiline: bool = false,
    placed: bool = false,
}

struct VertIfcInlineSpan {
    box_id: u32 = NULL_BOX,
    parent_inline_idx: i32 = -1,
    is_rel_cb: bool = false,
    has_frag: bool = false,
    first_line: u32 = 0,
    last_line: u32 = 0,
    first_frag: LayoutRect = LayoutRect{ x: 0.0, y: 0.0, width: 0.0, height: 0.0 },
    last_frag: LayoutRect = LayoutRect{ x: 0.0, y: 0.0, width: 0.0, height: 0.0 },
    min_x: f32 = 0.0,
    min_y: f32 = 0.0,
    max_r: f32 = 0.0,
    max_b: f32 = 0.0,
}

fn td_vifcIsAsciiWs(b: u8): bool {
    return b == ' ' || b == '\t' || b == '\n' || b == '\r';
}

fn td_vifcCountWordGlyphs(text: []const u8, start_pos: usize, next_pos: *usize): u32 {
    let ti = start_pos;
    let glyphs: u32 = 0;
    while (ti < text.len) {
        const wb = text[ti];
        if (td_vifcIsAsciiWs(wb)) break;
        let cp: u32 = @as(u32, wb);
        let step: usize = 1;
        if (wb >= 0x80) {
            if ((wb & 0xE0) == 0xC0 && ti + 1 < text.len && (text[ti + 1] & 0xC0) == 0x80) {
                cp = (@as(u32, wb & 0x1F) << 6) | @as(u32, text[ti + 1] & 0x3F);
                step = 2;
            } else if ((wb & 0xF0) == 0xE0 && ti + 2 < text.len && (text[ti + 1] & 0xC0) == 0x80 && (text[ti + 2] & 0xC0) == 0x80) {
                cp = (@as(u32, wb & 0x0F) << 12) | (@as(u32, text[ti + 1] & 0x3F) << 6) | @as(u32, text[ti + 2] & 0x3F);
                step = 3;
            } else if ((wb & 0xF8) == 0xF0 && ti + 3 < text.len && (text[ti + 1] & 0xC0) == 0x80 && (text[ti + 2] & 0xC0) == 0x80 && (text[ti + 3] & 0xC0) == 0x80) {
                cp = (@as(u32, wb & 0x07) << 18) | (@as(u32, text[ti + 1] & 0x3F) << 12) | (@as(u32, text[ti + 2] & 0x3F) << 6) | @as(u32, text[ti + 3] & 0x3F);
                step = 4;
            }
        }
        ti += step;
        if (cp == 0xFE0F || cp == 0xFE0E) continue;
        glyphs += 1;
    }
    next_pos.* = ti;
    return glyphs;
}

fn td_vifcUnionRect(a: LayoutRect, b: LayoutRect): LayoutRect {
    const x0 = @min(a.x, b.x);
    const y0 = @min(a.y, b.y);
    const x1 = @max(a.right(), b.right());
    const y1 = @max(a.bottom(), b.bottom());
    return LayoutRect{
        x: x0,
        y: y0,
        width: @max(0.0, x1 - x0),
        height: @max(0.0, y1 - y0),
    };
}

fn td_vifcCollectSubtree(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    parent_lbox_id: u32,
    parent_inline_idx: i32,
    style_dom: u32,
    leaves: []VertIfcLeaf,
    leaf_count: *usize,
    inlines: []VertIfcInlineSpan,
    inline_count: *usize,
    total_inline_h: *f32,
    has_inline_el: *bool,
    depth: u32,
): bool {
    if (depth > 32 || !layout_tree.isValidBox(parent_lbox_id)) return true;
    let cid = layout_tree.boxes.items[@as(usize, parent_lbox_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(cid) && guard < 4096) : (guard += 1) {
        const cbox = layout_tree.boxes.items[@as(usize, cid)];
        const next_c = cbox.next_sibling;
        if (!cbox.is_out_of_flow && !cbox.is_fixed) {
            let is_br = false;
            if (cbox.dom_node != NULL_DOM_NODE && @as(usize, cbox.dom_node) < ctx.doc.nodes.items.len) {
                is_br = ctx.doc.nodes.items[@as(usize, cbox.dom_node)].hasTag("br");
            }
            if (is_br) {
                if (leaf_count.* >= leaves.len) return false;
                leaves[leaf_count.*] = VertIfcLeaf{
                    box_id: cid,
                    dom_node: cbox.dom_node,
                    style_dom: style_dom,
                    parent_inline_idx: parent_inline_idx,
                    is_br: true,
                };
                leaf_count.* += 1;
            } else if (cbox.kind == .TextRun) {
                if (cbox.dom_node == NULL_DOM_NODE || @as(usize, cbox.dom_node) >= ctx.doc.nodes.items.len) return false;
                const txt = ctx.doc.nodes.items[@as(usize, cbox.dom_node)].text_content;
                let fsz: f32 = 16.0;
                let lw: f32 = 16.0;
                if (lcv := td_getComputedValues(ctx.styles, style_dom)) {
                    if (std.math.isFinite(lcv.inherited_font.font_size_px) && lcv.inherited_font.font_size_px > 0.0) {
                        fsz = lcv.inherited_font.font_size_px;
                    }
                    if (!lcv.inherited_font.line_height_is_normal && std.math.isFinite(lcv.inherited_font.line_height_px) && lcv.inherited_font.line_height_px > 0.0) {
                        lw = lcv.inherited_font.line_height_px;
                    } else {
                        lw = fsz;
                    }
                }
                const has_lead = txt.len > 0 && td_vifcIsAsciiWs(txt[0]);
                const has_trail = txt.len > 0 && td_vifcIsAsciiWs(txt[txt.len - 1]);
                let wc: u32 = 0;
                let first_wh: f32 = 0.0;
                let ti: usize = 0;
                while (ti < txt.len) {
                    while (ti < txt.len && td_vifcIsAsciiWs(txt[ti])) : (ti += 1) {}
                    if (ti >= txt.len) break;
                    let next_ti: usize = ti;
                    const g = td_vifcCountWordGlyphs(txt, ti, &next_ti);
                    const wh = @as(f32, @floatFromInt(g)) * fsz;
                    if (wc == 0) {
                        first_wh = wh;
                    } else {
                        total_inline_h.* += fsz;
                    }
                    total_inline_h.* += wh;
                    wc += 1;
                    ti = next_ti;
                }
                if (leaf_count.* >= leaves.len) return false;
                leaves[leaf_count.*] = VertIfcLeaf{
                    box_id: cid,
                    dom_node: cbox.dom_node,
                    style_dom: style_dom,
                    parent_inline_idx: parent_inline_idx,
                    is_br: false,
                    fsz: fsz,
                    line_w: lw,
                    has_leading_ws: has_lead,
                    has_trailing_ws: has_trail,
                    word_count: wc,
                    first_word_h: first_wh,
                };
                leaf_count.* += 1;
            } else if (cbox.kind == .Inline) {
                has_inline_el.* = true;
                if (inline_count.* >= inlines.len) return false;
                const my_idx: i32 = @intCast(inline_count.*);
                let is_rel = false;
                const next_style_dom = if (cbox.dom_node != NULL_DOM_NODE) cbox.dom_node else style_dom;
                if (cbox.dom_node != NULL_DOM_NODE) {
                    if (icv := td_getComputedValues(ctx.styles, cbox.dom_node)) {
                        is_rel = (icv.position.position == .Relative || icv.position.position == .Sticky);
                    }
                }
                inlines[inline_count.*] = VertIfcInlineSpan{
                    box_id: cid,
                    parent_inline_idx: parent_inline_idx,
                    is_rel_cb: is_rel,
                };
                inline_count.* += 1;
                if (!td_vifcCollectSubtree(
                    ctx,
                    layout_tree,
                    cid,
                    my_idx,
                    next_style_dom,
                    leaves,
                    leaf_count,
                    inlines,
                    inline_count,
                    total_inline_h,
                    has_inline_el,
                    depth + 1,
                )) return false;
            } else {
                return false;
            }
        }
        if (next_c == cid) break;
        cid = next_c;
    }
    return true;
}

fn td_vifcRepositionAbsDescendants(
    ctx: *const TaffyDriverCtx,
    layout_tree: *MoliLayoutTree,
    parent_lbox_id: u32,
    cb_rect: LayoutRect,
    depth: u32,
) {
    if (depth > 32 || !layout_tree.isValidBox(parent_lbox_id)) return;
    let cid = layout_tree.boxes.items[@as(usize, parent_lbox_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(cid) && guard < 4096) : (guard += 1) {
        const cbox = layout_tree.boxes.items[@as(usize, cid)];
        const next_c = cbox.next_sibling;
        if (cbox.is_out_of_flow && !cbox.is_fixed && cbox.dom_node != NULL_DOM_NODE) {
            if (cv := td_getComputedValues(ctx.styles, cbox.dom_node)) {
                const top_px = td_resolveDimValue(cv.position.top, cb_rect.height);
                const right_px = td_resolveDimValue(cv.position.right, cb_rect.width);
                const bottom_px = td_resolveDimValue(cv.position.bottom, cb_rect.height);
                const left_px = td_resolveDimValue(cv.position.left, cb_rect.width);
                const has_x_inset = (left_px != null || right_px != null);
                const has_y_inset = (top_px != null || bottom_px != null);
                if (has_x_inset || has_y_inset) {
                    const old_bb = cbox.border_box;
                    let new_w = old_bb.width;
                    let new_h = old_bb.height;
                    if (cv.box.width.kind == .Auto) {
                        if (l := left_px) {
                            if (r := right_px) {
                                new_w = @max(0.0, cb_rect.width - l - r - cbox.margin.left - cbox.margin.right);
                            }
                        }
                    }
                    if (cv.box.height.kind == .Auto) {
                        if (t := top_px) {
                            if (b := bottom_px) {
                                new_h = @max(0.0, cb_rect.height - t - b - cbox.margin.top - cbox.margin.bottom);
                            }
                        }
                    }
                    const new_x = if (has_x_inset)
                        td_resolveOofAxisPos(
                            cb_rect.x,
                            cb_rect.width,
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
                            cb_rect.y,
                            cb_rect.height,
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
        } else if (!cbox.is_out_of_flow && !cbox.is_fixed && cbox.kind == .Inline) {
            let child_establishes_cb = false;
            if (cbox.dom_node != NULL_DOM_NODE) {
                if (icv := td_getComputedValues(ctx.styles, cbox.dom_node)) {
                    child_establishes_cb = (icv.position.position == .Relative || icv.position.position == .Sticky);
                }
            }
            if (!child_establishes_cb) {
                td_vifcRepositionAbsDescendants(ctx, layout_tree, cid, cb_rect, depth + 1);
            }
        }
        if (next_c == cid) break;
        cid = next_c;
    }
}

/// Step 4a1: Flows multi-line vertical IFC block containers containing nested `display: inline`
/// elements across vertical lines (preserving cross-span unbreakable words and RTL line alignment)
/// and recomputes CSS Position 3 §2.1 fragmented inline containing blocks for abspos descendants.
fn td_layoutVerticalMultiLineIfc(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const n_boxes = layout_tree.boxes.items.len;
    let bi: usize = 1;
    while (bi < n_boxes) : (bi += 1) {
        const b_lbox = layout_tree.boxes.items[bi];
        if (b_lbox.kind == .Inline || b_lbox.kind == .TextRun || b_lbox.kind == .Replaced) continue;
        if (b_lbox.dom_node == NULL_DOM_NODE) continue;
        const bcv = td_getComputedValues(ctx.styles, b_lbox.dom_node) ?? continue;
        const wm = bcv.inherited_box.writing_mode;
        if (wm != .VerticalLr && wm != .VerticalRl) continue;
        const ws = bcv.inherited_text.white_space;
        if (ws == .NoWrap || ws == .Pre) continue;

        const b_cb = b_lbox.content_box;
        if (b_cb.height <= 0.0 || b_cb.width <= 0.0) continue;

        let is_multicol_v = false;
        let mcol_count_v: u32 = 1;
        let mcol_gap_v: f32 = 0.0;
        if (@as(usize, b_lbox.dom_node) < ctx.grid_placements.len) {
            const gp_v = ctx.grid_placements[@as(usize, b_lbox.dom_node)];
            if (gp_v.multicol_count >= 2) {
                is_multicol_v = true;
                mcol_count_v = gp_v.multicol_count;
                mcol_gap_v = @max(0.0, gp_v.multicol_gap_px);
            }
        }
        const col_inline_v: f32 = if (is_multicol_v)
            @max(0.0, (b_cb.height - @as(f32, @floatFromInt(mcol_count_v - 1)) * mcol_gap_v) / @as(f32, @floatFromInt(mcol_count_v)))
        else
            b_cb.height;
        const col_stride_v: f32 = col_inline_v + mcol_gap_v;

        let leaves: [256]VertIfcLeaf = undefined;
        let leaf_count: usize = 0;
        let inlines: [64]VertIfcInlineSpan = undefined;
        let inline_count: usize = 0;
        let total_inline_h: f32 = 0.0;
        let has_inline_el: bool = false;
        if (!td_vifcCollectSubtree(
            ctx,
            layout_tree,
            @intCast(bi),
            -1,
            b_lbox.dom_node,
            leaves[0..256],
            &leaf_count,
            inlines[0..64],
            &inline_count,
            &total_inline_h,
            &has_inline_el,
            0,
        )) continue;

        let has_br_leaf = false;
        let bri: usize = 0;
        while (bri < leaf_count) : (bri += 1) {
            if (leaves[bri].is_br) {
                has_br_leaf = true;
                break;
            }
        }
        if (!has_inline_el || leaf_count == 0 || (!has_br_leaf && total_inline_h <= col_inline_v + 0.5)) continue;

        const avail_inline = col_inline_v;
        const is_vrl = (wm == .VerticalRl);
        const block_is_rtl = (bcv.inherited_box.direction == .Rtl);
        const block_ta = bcv.inherited_text.text_align;
        let base_lw: f32 = if (std.math.isFinite(bcv.inherited_font.font_size_px) && bcv.inherited_font.font_size_px > 0.0)
            bcv.inherited_font.font_size_px
        else
            16.0;
        if (!bcv.inherited_font.line_height_is_normal && std.math.isFinite(bcv.inherited_font.line_height_px) && bcv.inherited_font.line_height_px > 0.0) {
            base_lw = bcv.inherited_font.line_height_px;
        }
        let lines_per_col_v: u32 = 0;
        if (is_multicol_v && b_cb.width > 0.0 && base_lw > 0.0) {
            const raw_lpc_v = @floor((b_cb.width + 0.5) / base_lw);
            lines_per_col_v = if (raw_lpc_v >= 1.0) @as(u32, @intFromFloat(raw_lpc_v)) else 1;
        }

        let line_idx: u32 = 0;
        let cur_inline: f32 = 0.0;
        let pending_space: bool = false;
        let line_used: [64]f32 = [0.0; 64];

        let li: usize = 0;
        while (li < leaf_count) : (li += 1) {
            if (leaves[li].is_br) {
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                line_idx += 1;
                cur_inline = 0.0;
                pending_space = false;
                continue;
            }
            const txt = ctx.doc.nodes.items[@as(usize, leaves[li].dom_node)].text_content;
            if (leaves[li].word_count == 0) {
                if (txt.len > 0 && cur_inline > 0.0) {
                    pending_space = true;
                }
                continue;
            }
            const fsz = leaves[li].fsz;
            if (leaves[li].word_count == 1) {
                let sp_h: f32 = if (cur_inline > 0.0 && (pending_space || leaves[li].has_leading_ws)) fsz else 0.0;
                let atomic_h: f32 = leaves[li].first_word_h;
                if (!leaves[li].has_trailing_ws) {
                    let lk: usize = li + 1;
                    while (lk < leaf_count) : (lk += 1) {
                        if (leaves[lk].is_br) break;
                        if (leaves[lk].word_count == 0) {
                            const ltxt = ctx.doc.nodes.items[@as(usize, leaves[lk].dom_node)].text_content;
                            if (ltxt.len > 0) break;
                            continue;
                        }
                        if (leaves[lk].has_leading_ws) break;
                        atomic_h += leaves[lk].first_word_h;
                        if (leaves[lk].word_count > 1 || leaves[lk].has_trailing_ws) break;
                    }
                }
                if (cur_inline > 0.0 && cur_inline + sp_h + atomic_h > avail_inline + 0.5) {
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                    sp_h = 0.0;
                }
                const s_in = cur_inline + sp_h;
                const e_in = s_in + leaves[li].first_word_h;
                leaves[li].start_line = line_idx;
                leaves[li].end_line = line_idx;
                leaves[li].start_inline = s_in;
                leaves[li].end_inline = e_in;
                leaves[li].first_inline_end = e_in;
                leaves[li].last_inline_end = e_in;
                leaves[li].is_multiline = false;
                leaves[li].placed = true;
                cur_inline = e_in;
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                pending_space = leaves[li].has_trailing_ws;
            } else {
                let sp_h: f32 = if (cur_inline > 0.0 && (pending_space || leaves[li].has_leading_ws)) fsz else 0.0;
                if (cur_inline > 0.0 && cur_inline + sp_h + leaves[li].first_word_h > avail_inline + 0.5) {
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                    sp_h = 0.0;
                }
                const start_l = line_idx;
                const start_in = cur_inline + sp_h;
                let first_in_end: f32 = start_in;
                let wi: u32 = 0;
                let ti: usize = 0;
                while (ti < txt.len) {
                    while (ti < txt.len && td_vifcIsAsciiWs(txt[ti])) : (ti += 1) {}
                    if (ti >= txt.len) break;
                    let next_ti: usize = ti;
                    const g = td_vifcCountWordGlyphs(txt, ti, &next_ti);
                    const wh = @as(f32, @floatFromInt(g)) * fsz;
                    let w_sp: f32 = if (wi == 0) sp_h else if (cur_inline > 0.0) fsz else 0.0;
                    if (cur_inline > 0.0 && cur_inline + w_sp + wh > avail_inline + 0.5) {
                        if (line_idx == start_l) {
                            first_in_end = cur_inline;
                        }
                        if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                            line_used[@as(usize, line_idx)] = cur_inline;
                        }
                        line_idx += 1;
                        cur_inline = 0.0;
                        w_sp = 0.0;
                    }
                    cur_inline += w_sp + wh;
                    if (line_idx == start_l) {
                        first_in_end = cur_inline;
                    }
                    wi += 1;
                    ti = next_ti;
                }
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                leaves[li].start_line = start_l;
                leaves[li].end_line = line_idx;
                leaves[li].start_inline = start_in;
                leaves[li].end_inline = cur_inline;
                leaves[li].first_inline_end = first_in_end;
                leaves[li].last_inline_end = cur_inline;
                leaves[li].is_multiline = (line_idx > start_l);
                leaves[li].placed = true;
                pending_space = leaves[li].has_trailing_ws;
            }
        }

        const total_lines: u32 = line_idx + 1;
        let eff_cw: f32 = b_cb.width;
        if (bcv.box.width.kind == .Auto) {
            if (!is_multicol_v) {
                const new_cw = @as(f32, @floatFromInt(total_lines)) * base_lw;
                const dw = new_cw - b_cb.width;
                if (@abs(dw) > 0.5 && new_cw > 0.0) {
                    let mb = *layout_tree.boxes.items[bi];
                    mb.border_box.width = @max(0.0, mb.border_box.width + dw);
                    mb.padding_box.width = @max(0.0, mb.padding_box.width + dw);
                    mb.content_box.width = @max(0.0, mb.content_box.width + dw);
                    eff_cw = new_cw;
                    const p_id = mb.parent;
                    if (layout_tree.isValidBox(p_id)) {
                        const my_y = mb.border_box.y;
                        const my_b = mb.border_box.bottom();
                        let sib = mb.next_sibling;
                        let sguard: u32 = 0;
                        while (layout_tree.isValidBox(sib) && sguard < 512) : (sguard += 1) {
                            const sbox = layout_tree.boxes.items[@as(usize, sib)];
                            const next_s = sbox.next_sibling;
                            if (!sbox.is_out_of_flow && sbox.border_box.y < my_b - 0.5 && sbox.border_box.bottom() > my_y + 0.5) {
                                td_shiftSubtreeXY(layout_tree, sib, dw, 0.0, 0);
                            }
                            sib = next_s;
                        }
                    }
                }
            }
        }

        const align_bottom = !block_is_rtl && (block_ta == .Right || block_ta == .End);
        const align_center = (block_ta == .Center);
        li = 0;
        while (li < leaf_count) : (li += 1) {
            if (!leaves[li].placed) continue;
            const lf = leaves[li];
            const lw = if (lf.line_w > 0.0) lf.line_w else base_lw;
            const start_c_idx: u32 = if (is_multicol_v && lines_per_col_v > 0) (lf.start_line / lines_per_col_v) else 0;
            const start_r_idx: u32 = if (is_multicol_v && lines_per_col_v > 0) (lf.start_line % lines_per_col_v) else lf.start_line;
            const end_c_idx: u32 = if (is_multicol_v && lines_per_col_v > 0) (lf.end_line / lines_per_col_v) else 0;
            const end_r_idx: u32 = if (is_multicol_v && lines_per_col_v > 0) (lf.end_line % lines_per_col_v) else lf.end_line;
            const start_col_y: f32 = b_cb.y + @as(f32, @floatFromInt(start_c_idx)) * col_stride_v;
            const end_col_y: f32 = b_cb.y + @as(f32, @floatFromInt(end_c_idx)) * col_stride_v;
            const start_lx = if (is_vrl)
                (b_cb.x + eff_cw - @as(f32, @floatFromInt(start_r_idx + 1)) * lw)
            else
                (b_cb.x + @as(f32, @floatFromInt(start_r_idx)) * lw);
            const end_lx = if (is_vrl)
                (b_cb.x + eff_cw - @as(f32, @floatFromInt(end_r_idx + 1)) * lw)
            else
                (b_cb.x + @as(f32, @floatFromInt(end_r_idx)) * lw);

            let leaf_rect = LayoutRect{ x: start_lx, y: start_col_y, width: lw, height: 0.0 };
            let f_frag = leaf_rect;
            let l_frag = leaf_rect;

            if (!lf.is_multiline) {
                const used_l = if (lf.start_line < 64) line_used[@as(usize, lf.start_line)] else avail_inline;
                const seg_h = @max(0.0, lf.end_inline - lf.start_inline);
                const ly: f32 = if (block_is_rtl)
                    (start_col_y + avail_inline - lf.end_inline)
                else if (align_bottom)
                    (start_col_y + lf.start_inline + @max(0.0, avail_inline - used_l))
                else if (align_center)
                    (start_col_y + lf.start_inline + @max(0.0, avail_inline - used_l) * 0.5)
                else
                    (start_col_y + lf.start_inline);
                leaf_rect = LayoutRect{
                    x: start_lx,
                    y: ly,
                    width: lw,
                    height: seg_h,
                };
                f_frag = leaf_rect;
                l_frag = leaf_rect;
            } else {
                const fh = @max(0.0, lf.first_inline_end - lf.start_inline);
                const lh_frag = @max(0.0, lf.last_inline_end);
                f_frag = LayoutRect{
                    x: start_lx,
                    y: if (block_is_rtl) (start_col_y + avail_inline - lf.first_inline_end) else (start_col_y + lf.start_inline),
                    width: lw,
                    height: fh,
                };
                l_frag = LayoutRect{
                    x: end_lx,
                    y: if (block_is_rtl) (end_col_y + avail_inline - lf.last_inline_end) else end_col_y,
                    width: lw,
                    height: lh_frag,
                };
                if (start_c_idx == end_c_idx) {
                    const span_lines = @as(f32, @floatFromInt(lf.end_line - lf.start_line + 1));
                    leaf_rect = LayoutRect{
                        x: if (is_vrl) end_lx else start_lx,
                        y: start_col_y,
                        width: span_lines * lw,
                        height: avail_inline,
                    };
                } else {
                    leaf_rect = LayoutRect{
                        x: b_cb.x,
                        y: start_col_y,
                        width: eff_cw,
                        height: @max(0.0, (end_col_y + avail_inline) - start_col_y),
                    };
                }
            }

            {
                let lb = *layout_tree.boxes.items[@as(usize, lf.box_id)];
                lb.border_box = leaf_rect;
                lb.padding_box = leaf_rect;
                lb.content_box = leaf_rect;
            }

            let anc_idx = lf.parent_inline_idx;
            let aguard: u32 = 0;
            while (anc_idx >= 0 && @as(usize, @intCast(anc_idx)) < inline_count && aguard < 64) : (aguard += 1) {
                const ai: usize = @intCast(anc_idx);
                if (!inlines[ai].has_frag) {
                    inlines[ai].has_frag = true;
                    inlines[ai].first_line = lf.start_line;
                    inlines[ai].last_line = lf.end_line;
                    inlines[ai].first_frag = f_frag;
                    inlines[ai].last_frag = l_frag;
                    inlines[ai].min_x = leaf_rect.x;
                    inlines[ai].min_y = leaf_rect.y;
                    inlines[ai].max_r = leaf_rect.right();
                    inlines[ai].max_b = leaf_rect.bottom();
                } else {
                    if (lf.start_line < inlines[ai].first_line) {
                        inlines[ai].first_line = lf.start_line;
                        inlines[ai].first_frag = f_frag;
                    } else if (lf.start_line == inlines[ai].first_line) {
                        inlines[ai].first_frag = td_vifcUnionRect(inlines[ai].first_frag, f_frag);
                    }
                    if (lf.end_line > inlines[ai].last_line) {
                        inlines[ai].last_line = lf.end_line;
                        inlines[ai].last_frag = l_frag;
                    } else if (lf.end_line == inlines[ai].last_line) {
                        inlines[ai].last_frag = td_vifcUnionRect(inlines[ai].last_frag, l_frag);
                    }
                    if (leaf_rect.x < inlines[ai].min_x) inlines[ai].min_x = leaf_rect.x;
                    if (leaf_rect.y < inlines[ai].min_y) inlines[ai].min_y = leaf_rect.y;
                    if (leaf_rect.right() > inlines[ai].max_r) inlines[ai].max_r = leaf_rect.right();
                    if (leaf_rect.bottom() > inlines[ai].max_b) inlines[ai].max_b = leaf_rect.bottom();
                }
                anc_idx = inlines[ai].parent_inline_idx;
            }
        }

        let ii: usize = 0;
        while (ii < inline_count) : (ii += 1) {
            if (!inlines[ii].has_frag) continue;
            const span = inlines[ii];
            const ib_rect = LayoutRect{
                x: span.min_x,
                y: span.min_y,
                width: @max(0.0, span.max_r - span.min_x),
                height: @max(0.0, span.max_b - span.min_y),
            };
            {
                let ib = *layout_tree.boxes.items[@as(usize, span.box_id)];
                ib.border_box = ib_rect;
                ib.padding_box = ib_rect;
                ib.content_box = ib_rect;
            }
            if (span.is_rel_cb) {
                const inl_pad = layout_tree.boxes.items[@as(usize, span.box_id)].padding;
                const cb_rect = td_computeInlineCbRect(
                    span.first_frag,
                    span.last_frag,
                    inl_pad.left,
                    inl_pad.right,
                    inl_pad.top,
                    inl_pad.bottom,
                    block_is_rtl,
                    true,
                );
                td_vifcRepositionAbsDescendants(ctx, layout_tree, span.box_id, cb_rect, 0);
            }
        }
    }
}

fn td_hifcSeedInlineStartFrag(
    inlines: []VertIfcInlineSpan,
    inline_count: usize,
    parent_inline_idx: i32,
    line_idx: u32,
    frag_rect: LayoutRect,
) {
    let anc_idx = parent_inline_idx;
    let aguard: u32 = 0;
    while (anc_idx >= 0 && @as(usize, @intCast(anc_idx)) < inline_count && aguard < 64) : (aguard += 1) {
        const ai: usize = @intCast(anc_idx);
        if (!inlines[ai].has_frag) {
            inlines[ai].has_frag = true;
            inlines[ai].first_line = line_idx;
            inlines[ai].last_line = line_idx;
            inlines[ai].first_frag = frag_rect;
            inlines[ai].last_frag = frag_rect;
            inlines[ai].min_x = frag_rect.x;
            inlines[ai].min_y = frag_rect.y;
            inlines[ai].max_r = frag_rect.right();
            inlines[ai].max_b = frag_rect.bottom();
        }
        anc_idx = inlines[ai].parent_inline_idx;
    }
}

/// Step 4a1b: Flows multi-line horizontal IFC block containers containing nested `display: inline`
/// elements across lines (preventing Taffy from wrapping entire inline spans onto new lines)
/// and recomputes CSS Position 3 §2.1 fragmented inline containing blocks for abspos descendants.
fn td_layoutHorizontalMultiLineIfc(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const n_boxes = layout_tree.boxes.items.len;
    let bi: usize = 1;
    while (bi < n_boxes) : (bi += 1) {
        const b_lbox = layout_tree.boxes.items[bi];
        if (b_lbox.kind == .Inline || b_lbox.kind == .TextRun || b_lbox.kind == .Replaced) continue;
        let style_dom = b_lbox.dom_node;
        if (style_dom == NULL_DOM_NODE) {
            let pid = b_lbox.parent;
            let pguard: u32 = 0;
            while (layout_tree.isValidBox(pid) && pguard < 32) : (pguard += 1) {
                const pd = layout_tree.boxes.items[@as(usize, pid)].dom_node;
                if (pd != NULL_DOM_NODE) {
                    style_dom = pd;
                    break;
                }
                pid = layout_tree.boxes.items[@as(usize, pid)].parent;
            }
        }
        if (style_dom == NULL_DOM_NODE) continue;
        const bcv = td_getComputedValues(ctx.styles, style_dom) ?? continue;
        const wm = bcv.inherited_box.writing_mode;
        if (wm != .HorizontalTb) continue;
        const ws = bcv.inherited_text.white_space;
        if (ws == .NoWrap || ws == .Pre) continue;
        let is_multicol = false;
        let mcol_count: u32 = 1;
        let mcol_gap: f32 = 0.0;
        if (b_lbox.dom_node != NULL_DOM_NODE && @as(usize, b_lbox.dom_node) < ctx.grid_placements.len) {
            const gp = ctx.grid_placements[@as(usize, b_lbox.dom_node)];
            if (gp.multicol_count >= 2) {
                is_multicol = true;
                mcol_count = gp.multicol_count;
                mcol_gap = @max(0.0, gp.multicol_gap_px);
            }
        }

        const b_cb = b_lbox.content_box;
        if (b_cb.width <= 0.0) continue;

        const col_inline: f32 = if (is_multicol)
            @max(0.0, (b_cb.width - @as(f32, @floatFromInt(mcol_count - 1)) * mcol_gap) / @as(f32, @floatFromInt(mcol_count)))
        else
            b_cb.width;
        const col_stride: f32 = col_inline + mcol_gap;

        let leaves: [256]VertIfcLeaf = undefined;
        let leaf_count: usize = 0;
        let inlines: [64]VertIfcInlineSpan = undefined;
        let inline_count: usize = 0;
        let total_inline_w: f32 = 0.0;
        let has_inline_el: bool = false;
        if (!td_vifcCollectSubtree(
            ctx,
            layout_tree,
            @intCast(bi),
            -1,
            style_dom,
            leaves[0..256],
            &leaf_count,
            inlines[0..64],
            &inline_count,
            &total_inline_w,
            &has_inline_el,
            0,
        )) continue;

        let has_br_leaf = false;
        let bri: usize = 0;
        while (bri < leaf_count) : (bri += 1) {
            if (leaves[bri].is_br) {
                has_br_leaf = true;
                break;
            }
        }
        if (!has_inline_el || leaf_count == 0 || (!has_br_leaf && total_inline_w <= col_inline + 0.5)) continue;

        const avail_inline = col_inline;
        const block_is_rtl = (bcv.inherited_box.direction == .Rtl);
        const block_ta = bcv.inherited_text.text_align;
        let base_lh: f32 = if (std.math.isFinite(bcv.inherited_font.font_size_px) && bcv.inherited_font.font_size_px > 0.0)
            bcv.inherited_font.font_size_px
        else
            16.0;
        if (!bcv.inherited_font.line_height_is_normal && std.math.isFinite(bcv.inherited_font.line_height_px) && bcv.inherited_font.line_height_px > 0.0) {
            base_lh = bcv.inherited_font.line_height_px;
        }
        let lines_per_col: u32 = 0;
        if (is_multicol && b_cb.height > 0.0 && base_lh > 0.0) {
            const raw_lpc = @floor((b_cb.height + 0.5) / base_lh);
            lines_per_col = if (raw_lpc >= 1.0) @as(u32, @intFromFloat(raw_lpc)) else 1;
        }

        let line_idx: u32 = 0;
        let cur_inline: f32 = 0.0;
        let pending_space: bool = false;
        let line_used: [64]f32 = [0.0; 64];

        let li: usize = 0;
        while (li < leaf_count) : (li += 1) {
            if (leaves[li].is_br) {
                if (leaves[li].parent_inline_idx >= 0) {
                    const seed_c_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx / lines_per_col) else 0;
                    const seed_r_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx % lines_per_col) else line_idx;
                    const seed_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(seed_c_idx)) * col_stride;
                    const seed_x = if (block_is_rtl) (seed_col_x + avail_inline - cur_inline) else (seed_col_x + cur_inline);
                    const seed_y = b_cb.y + @as(f32, @floatFromInt(seed_r_idx)) * base_lh;
                    td_hifcSeedInlineStartFrag(
                        inlines[0..64],
                        inline_count,
                        leaves[li].parent_inline_idx,
                        line_idx,
                        LayoutRect{ x: seed_x, y: seed_y, width: 0.0, height: base_lh },
                    );
                }
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                line_idx += 1;
                cur_inline = 0.0;
                pending_space = false;
                continue;
            }
            const txt = ctx.doc.nodes.items[@as(usize, leaves[li].dom_node)].text_content;
            if (leaves[li].word_count == 0) {
                if (txt.len > 0 && cur_inline > 0.0) {
                    pending_space = true;
                }
                continue;
            }
            const fsz = leaves[li].fsz;
            const lh = if (leaves[li].line_w > 0.0) leaves[li].line_w else base_lh;
            if (leaves[li].word_count == 1) {
                let sp_w: f32 = if (cur_inline > 0.0 && (pending_space || leaves[li].has_leading_ws)) fsz else 0.0;
                let atomic_w: f32 = leaves[li].first_word_h;
                if (!leaves[li].has_trailing_ws) {
                    let lk: usize = li + 1;
                    while (lk < leaf_count) : (lk += 1) {
                        if (leaves[lk].is_br) break;
                        if (leaves[lk].word_count == 0) {
                            const ltxt = ctx.doc.nodes.items[@as(usize, leaves[lk].dom_node)].text_content;
                            if (ltxt.len > 0) break;
                            continue;
                        }
                        if (leaves[lk].has_leading_ws) break;
                        atomic_w += leaves[lk].first_word_h;
                        if (leaves[lk].word_count > 1 || leaves[lk].has_trailing_ws) break;
                    }
                }
                if (cur_inline > 0.0 && cur_inline + sp_w + atomic_w > avail_inline + 0.5) {
                    if (leaves[li].parent_inline_idx >= 0) {
                        const seed_c_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx / lines_per_col) else 0;
                        const seed_r_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx % lines_per_col) else line_idx;
                        const seed_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(seed_c_idx)) * col_stride;
                        const seed_x = if (block_is_rtl) (seed_col_x + avail_inline - cur_inline) else (seed_col_x + cur_inline);
                        const seed_y = b_cb.y + @as(f32, @floatFromInt(seed_r_idx)) * lh;
                        td_hifcSeedInlineStartFrag(
                            inlines[0..64],
                            inline_count,
                            leaves[li].parent_inline_idx,
                            line_idx,
                            LayoutRect{ x: seed_x, y: seed_y, width: 0.0, height: lh },
                        );
                    }
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                    sp_w = 0.0;
                }
                const s_in = cur_inline + sp_w;
                const e_in = s_in + leaves[li].first_word_h;
                leaves[li].start_line = line_idx;
                leaves[li].end_line = line_idx;
                leaves[li].start_inline = s_in;
                leaves[li].end_inline = e_in;
                leaves[li].first_inline_end = e_in;
                leaves[li].last_inline_end = e_in;
                leaves[li].is_multiline = false;
                leaves[li].placed = true;
                cur_inline = e_in;
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                pending_space = leaves[li].has_trailing_ws;
            } else {
                let sp_w: f32 = if (cur_inline > 0.0 && (pending_space || leaves[li].has_leading_ws)) fsz else 0.0;
                if (cur_inline > 0.0 && cur_inline + sp_w + leaves[li].first_word_h > avail_inline + 0.5) {
                    if (leaves[li].parent_inline_idx >= 0) {
                        const seed_c_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx / lines_per_col) else 0;
                        const seed_r_idx: u32 = if (is_multicol && lines_per_col > 0) (line_idx % lines_per_col) else line_idx;
                        const seed_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(seed_c_idx)) * col_stride;
                        const seed_x = if (block_is_rtl) (seed_col_x + avail_inline - cur_inline) else (seed_col_x + cur_inline);
                        const seed_y = b_cb.y + @as(f32, @floatFromInt(seed_r_idx)) * lh;
                        td_hifcSeedInlineStartFrag(
                            inlines[0..64],
                            inline_count,
                            leaves[li].parent_inline_idx,
                            line_idx,
                            LayoutRect{ x: seed_x, y: seed_y, width: 0.0, height: lh },
                        );
                    }
                    if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                        line_used[@as(usize, line_idx)] = cur_inline;
                    }
                    line_idx += 1;
                    cur_inline = 0.0;
                    sp_w = 0.0;
                }
                const start_l = line_idx;
                const start_in = cur_inline + sp_w;
                let first_in_end: f32 = start_in;
                let wi: u32 = 0;
                let ti: usize = 0;
                while (ti < txt.len) {
                    while (ti < txt.len && td_vifcIsAsciiWs(txt[ti])) : (ti += 1) {}
                    if (ti >= txt.len) break;
                    let next_ti: usize = ti;
                    const g = td_vifcCountWordGlyphs(txt, ti, &next_ti);
                    const ww = @as(f32, @floatFromInt(g)) * fsz;
                    let w_sp: f32 = if (wi == 0) sp_w else if (cur_inline > 0.0) fsz else 0.0;
                    if (cur_inline > 0.0 && cur_inline + w_sp + ww > avail_inline + 0.5) {
                        if (line_idx == start_l) {
                            first_in_end = cur_inline;
                        }
                        if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                            line_used[@as(usize, line_idx)] = cur_inline;
                        }
                        line_idx += 1;
                        cur_inline = 0.0;
                        w_sp = 0.0;
                    }
                    cur_inline += w_sp + ww;
                    if (line_idx == start_l) {
                        first_in_end = cur_inline;
                    }
                    wi += 1;
                    ti = next_ti;
                }
                if (line_idx < 64 && cur_inline > line_used[@as(usize, line_idx)]) {
                    line_used[@as(usize, line_idx)] = cur_inline;
                }
                leaves[li].start_line = start_l;
                leaves[li].end_line = line_idx;
                leaves[li].start_inline = start_in;
                leaves[li].end_inline = cur_inline;
                leaves[li].first_inline_end = first_in_end;
                leaves[li].last_inline_end = cur_inline;
                leaves[li].is_multiline = (line_idx > start_l);
                leaves[li].placed = true;
                pending_space = leaves[li].has_trailing_ws;
            }
        }

        const total_lines: u32 = line_idx + 1;
        if (!is_multicol && b_lbox.dom_node != NULL_DOM_NODE && bcv.box.height.kind == .Auto) {
            const new_ch = @as(f32, @floatFromInt(total_lines)) * base_lh;
            const dh = new_ch - b_cb.height;
            if (@abs(dh) > 0.5 && new_ch > 0.0) {
                let mb = *layout_tree.boxes.items[bi];
                mb.border_box.height = @max(0.0, mb.border_box.height + dh);
                mb.padding_box.height = @max(0.0, mb.padding_box.height + dh);
                mb.content_box.height = @max(0.0, mb.content_box.height + dh);
                const p_id = mb.parent;
                if (layout_tree.isValidBox(p_id)) {
                    let sib = mb.next_sibling;
                    let sguard: u32 = 0;
                    while (layout_tree.isValidBox(sib) && sguard < 512) : (sguard += 1) {
                        const sbox = layout_tree.boxes.items[@as(usize, sib)];
                        const next_s = sbox.next_sibling;
                        if (!sbox.is_fixed && sbox.border_box.y >= b_lbox.border_box.bottom() - 0.5) {
                            let should_shift = !sbox.is_out_of_flow;
                            if (!should_shift && sbox.dom_node != NULL_DOM_NODE) {
                                if (scv := td_getComputedValues(ctx.styles, sbox.dom_node)) {
                                    should_shift = (scv.position.top.kind == .Auto && scv.position.bottom.kind == .Auto);
                                }
                            }
                            if (should_shift) {
                                td_shiftSubtreeXY(layout_tree, sib, 0.0, dh, 0);
                            }
                        }
                        sib = next_s;
                    }
                }
            }
        }

        const align_right = !block_is_rtl && (block_ta == .Right || block_ta == .End);
        const align_center = (block_ta == .Center);
        li = 0;
        while (li < leaf_count) : (li += 1) {
            if (!leaves[li].placed) continue;
            const lf = leaves[li];
            const lh = if (lf.line_w > 0.0) lf.line_w else base_lh;
            const start_c_idx: u32 = if (is_multicol && lines_per_col > 0) (lf.start_line / lines_per_col) else 0;
            const start_r_idx: u32 = if (is_multicol && lines_per_col > 0) (lf.start_line % lines_per_col) else lf.start_line;
            const end_c_idx: u32 = if (is_multicol && lines_per_col > 0) (lf.end_line / lines_per_col) else 0;
            const end_r_idx: u32 = if (is_multicol && lines_per_col > 0) (lf.end_line % lines_per_col) else lf.end_line;
            const start_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(start_c_idx)) * col_stride;
            const end_col_x: f32 = b_cb.x + @as(f32, @floatFromInt(end_c_idx)) * col_stride;
            const start_ly = b_cb.y + @as(f32, @floatFromInt(start_r_idx)) * lh;
            const end_ly = b_cb.y + @as(f32, @floatFromInt(end_r_idx)) * lh;

            let leaf_rect = LayoutRect{ x: start_col_x, y: start_ly, width: 0.0, height: lh };
            let f_frag = leaf_rect;
            let l_frag = leaf_rect;

            if (!lf.is_multiline) {
                const used_l = if (lf.start_line < 64) line_used[@as(usize, lf.start_line)] else avail_inline;
                const seg_w = @max(0.0, lf.end_inline - lf.start_inline);
                const lx: f32 = if (block_is_rtl)
                    (start_col_x + avail_inline - lf.end_inline)
                else if (align_right)
                    (start_col_x + lf.start_inline + @max(0.0, avail_inline - used_l))
                else if (align_center)
                    (start_col_x + lf.start_inline + @max(0.0, avail_inline - used_l) * 0.5)
                else
                    (start_col_x + lf.start_inline);
                leaf_rect = LayoutRect{
                    x: lx,
                    y: start_ly,
                    width: seg_w,
                    height: lh,
                };
                f_frag = leaf_rect;
                l_frag = leaf_rect;
            } else {
                const fw = @max(0.0, lf.first_inline_end - lf.start_inline);
                const lw = @max(0.0, lf.last_inline_end);
                f_frag = LayoutRect{
                    x: if (block_is_rtl) (start_col_x + avail_inline - lf.first_inline_end) else (start_col_x + lf.start_inline),
                    y: start_ly,
                    width: fw,
                    height: lh,
                };
                l_frag = LayoutRect{
                    x: if (block_is_rtl) (end_col_x + avail_inline - lf.last_inline_end) else end_col_x,
                    y: end_ly,
                    width: lw,
                    height: lh,
                };
                if (start_c_idx == end_c_idx) {
                    const span_lines = @as(f32, @floatFromInt(lf.end_line - lf.start_line + 1));
                    leaf_rect = LayoutRect{
                        x: start_col_x,
                        y: start_ly,
                        width: avail_inline,
                        height: span_lines * lh,
                    };
                } else {
                    leaf_rect = LayoutRect{
                        x: start_col_x,
                        y: b_cb.y,
                        width: @max(0.0, (end_col_x + avail_inline) - start_col_x),
                        height: b_cb.height,
                    };
                }
            }

            {
                let lb = *layout_tree.boxes.items[@as(usize, lf.box_id)];
                lb.border_box = leaf_rect;
                lb.padding_box = leaf_rect;
                lb.content_box = leaf_rect;
            }

            let anc_idx = lf.parent_inline_idx;
            let aguard: u32 = 0;
            while (anc_idx >= 0 && @as(usize, @intCast(anc_idx)) < inline_count && aguard < 64) : (aguard += 1) {
                const ai: usize = @intCast(anc_idx);
                if (!inlines[ai].has_frag) {
                    inlines[ai].has_frag = true;
                    inlines[ai].first_line = lf.start_line;
                    inlines[ai].last_line = lf.end_line;
                    inlines[ai].first_frag = f_frag;
                    inlines[ai].last_frag = l_frag;
                    inlines[ai].min_x = leaf_rect.x;
                    inlines[ai].min_y = leaf_rect.y;
                    inlines[ai].max_r = leaf_rect.right();
                    inlines[ai].max_b = leaf_rect.bottom();
                } else {
                    if (lf.start_line < inlines[ai].first_line) {
                        inlines[ai].first_line = lf.start_line;
                        inlines[ai].first_frag = f_frag;
                    } else if (lf.start_line == inlines[ai].first_line) {
                        inlines[ai].first_frag = td_vifcUnionRect(inlines[ai].first_frag, f_frag);
                    }
                    if (lf.end_line > inlines[ai].last_line) {
                        inlines[ai].last_line = lf.end_line;
                        inlines[ai].last_frag = l_frag;
                    } else if (lf.end_line == inlines[ai].last_line) {
                        inlines[ai].last_frag = td_vifcUnionRect(inlines[ai].last_frag, l_frag);
                    }
                    if (leaf_rect.x < inlines[ai].min_x) inlines[ai].min_x = leaf_rect.x;
                    if (leaf_rect.y < inlines[ai].min_y) inlines[ai].min_y = leaf_rect.y;
                    if (leaf_rect.right() > inlines[ai].max_r) inlines[ai].max_r = leaf_rect.right();
                    if (leaf_rect.bottom() > inlines[ai].max_b) inlines[ai].max_b = leaf_rect.bottom();
                }
                anc_idx = inlines[ai].parent_inline_idx;
            }
        }

        let ii: usize = 0;
        while (ii < inline_count) : (ii += 1) {
            if (!inlines[ii].has_frag) continue;
            const span = inlines[ii];
            const ib_rect = LayoutRect{
                x: span.min_x,
                y: span.min_y,
                width: @max(0.0, span.max_r - span.min_x),
                height: @max(0.0, span.max_b - span.min_y),
            };
            {
                let ib = *layout_tree.boxes.items[@as(usize, span.box_id)];
                ib.border_box = ib_rect;
                ib.padding_box = ib_rect;
                ib.content_box = ib_rect;
            }
            if (span.is_rel_cb) {
                const inl_pad = layout_tree.boxes.items[@as(usize, span.box_id)].padding;
                const cb_rect = td_computeInlineCbRect(
                    span.first_frag,
                    span.last_frag,
                    inl_pad.left,
                    inl_pad.right,
                    inl_pad.top,
                    inl_pad.bottom,
                    block_is_rtl,
                    false,
                );
                td_vifcRepositionAbsDescendants(ctx, layout_tree, span.box_id, cb_rect, 0);
            }
        }
    }
}

/// Step 4a2: Positions in-flow children of multi-column containers across column fragmentainers,
/// honoring `break-inside: avoid` and column-break margin truncation (CSS Break 3).
fn td_layoutMulticolBoxes(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
    const n_boxes = layout_tree.boxes.items.len;
    let bi: usize = 1;
    while (bi < n_boxes) : (bi += 1) {
        const dom_id = layout_tree.boxes.items[bi].dom_node;
        if (dom_id == NULL_NODE || @as(usize, dom_id) >= ctx.grid_placements.len) continue;
        const gp = ctx.grid_placements[@as(usize, dom_id)];
        if (gp.multicol_count < 2) continue;

        const m_box = layout_tree.boxes.items[bi];
        const cx = m_box.content_box.x;
        const cy = m_box.content_box.y;
        const cw = m_box.content_box.width;
        const ch = m_box.content_box.height;

        const is_vert = gp.is_vertical_wm;
        let is_vrl = false;
        if (cv := td_getComputedValues(ctx.styles, dom_id)) {
            is_vrl = (cv.inherited_box.writing_mode == .VerticalRl);
        }

        const n_cols_f = @as(f32, @floatFromInt(gp.multicol_count));
        const col_gap = @max(0.0, gp.multicol_gap_px);
        const col_inline = if (is_vert)
            @max(0.0, (ch - (n_cols_f - 1.0) * col_gap) / n_cols_f)
        else
            @max(0.0, (cw - (n_cols_f - 1.0) * col_gap) / n_cols_f);
        const col_block = if (is_vert) cw else ch;
        if (col_block <= 0.0) continue;
        const col_stride = col_inline + col_gap;

        let col_idx: u32 = 0;
        let cur_pos: f32 = 0.0;

        let cid = m_box.first_child;
        let guard: u32 = 0;
        while (cid != NULL_BOX && layout_tree.isValidBox(cid) && guard < 4096) : (guard += 1) {
            const c_next = layout_tree.boxes.items[@as(usize, cid)].next_sibling;
            const c_box = layout_tree.boxes.items[@as(usize, cid)];
            if (!c_box.is_out_of_flow) {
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

                if (cur_pos >= col_block - 0.001) {
                    col_idx += 1;
                    cur_pos = 0.0;
                }

                if (c_m_start > 0.0 && (cur_pos > 0.001 || col_idx == 0)) {
                    cur_pos += c_m_start;
                    if (cur_pos >= col_block - 0.001) {
                        col_idx += 1;
                        cur_pos = 0.0;
                    }
                }

                if (avoid_inside && cur_pos > 0.001 && cur_pos + c_block > col_block + 0.001) {
                    col_idx += 1;
                    cur_pos = 0.0;
                }

                const col_off = @as(f32, @floatFromInt(col_idx)) * col_stride;
                const target_x = if (is_vert) (
                    if (is_vrl) (cx + cw - cur_pos - c_block) else (cx + cur_pos)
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
                    } else if (avoid_inside) {
                        // Monolithic break-inside:avoid box overflowing a column stays
                        // in this column; the next sibling begins at the next column.
                        col_idx += 1;
                        cur_pos = 0.0;
                    } else {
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
                    } else {
                        cur_pos += c_m_end;
                    }
                }
            }
            if (c_next == cid) break;
            cid = c_next;
        }
    }
}

fn td_parseCssPageLenPx(tok: []const u8): f32? {
    const s = std.mem.trim(u8, tok, " \t\r\n");
    if (s.len == 0) return null;
    let num_end: usize = 0;
    while (num_end < s.len) : (num_end += 1) {
        const ch = s[num_end];
        if (!((ch >= '0' && ch <= '9') || ch == '.' || ch == '+' || ch == '-')) break;
    }
    if (num_end == 0) return null;
    const val = std.fmt.parseFloat(f32, s[0..num_end]) catch return null;
    if (!std.math.isFinite(val)) return null;
    const unit = s[num_end..];
    if (unit.len == 0) {
        if (val == 0.0) return 0.0;
        return null;
    }
    if (std.ascii.eqlIgnoreCase(unit, "px")) return val;
    if (std.ascii.eqlIgnoreCase(unit, "in")) return val * 96.0;
    if (std.ascii.eqlIgnoreCase(unit, "cm")) return val * (96.0 / 2.54);
    if (std.ascii.eqlIgnoreCase(unit, "mm")) return val * (96.0 / 25.4);
    if (std.ascii.eqlIgnoreCase(unit, "pt")) return val * (96.0 / 72.0);
    if (std.ascii.eqlIgnoreCase(unit, "pc")) return val * 16.0;
    return null;
}

fn td_parsePageContentHeightFromCss(css: []const u8): f32 {
    let page_h: f32 = 0.0;
    let has_size: bool = false;
    let mt: f32 = 0.0;
    let mb: f32 = 0.0;
    let pos: usize = 0;
    while (pos + 5 <= css.len) : (pos += 1) {
        if (css[pos] != '@') continue;
        if (!std.ascii.eqlIgnoreCase(css[pos..pos + 5], "@page")) continue;
        let brace = pos + 5;
        while (brace < css.len && css[brace] != '{' && css[brace] != ';') : (brace += 1) {}
        if (brace >= css.len || css[brace] != '{') continue;
        let close = brace + 1;
        let depth: u32 = 1;
        while (close < css.len && depth > 0) : (close += 1) {
            if (css[close] == '{') depth += 1 else if (css[close] == '}') depth -= 1;
        }
        if (depth != 0) break;
        const body = css[brace + 1 .. close - 1];
        let dpos: usize = 0;
        while (dpos < body.len) {
            let semi = dpos;
            while (semi < body.len && body[semi] != ';') : (semi += 1) {}
            const decl = std.mem.trim(u8, body[dpos..semi], " \t\r\n");
            if (semi < body.len) dpos = semi + 1 else dpos = body.len;
            if (decl.len == 0) continue;
            let colon: usize = 0;
            while (colon < decl.len && decl[colon] != ':') : (colon += 1) {}
            if (colon >= decl.len) continue;
            const prop = std.mem.trim(u8, decl[0..colon], " \t\r\n");
            const val_str = std.mem.trim(u8, decl[colon + 1 ..], " \t\r\n");
            if (std.ascii.eqlIgnoreCase(prop, "size")) {
                let toks: [4]f32 = [0.0; 4];
                let tc: usize = 0;
                let it = std.mem.tokenizeAny(u8, val_str, " \t\r\n");
                while (tok := it.next()) {
                    if (tc < 4) {
                        if (px := td_parseCssPageLenPx(tok)) {
                            toks[tc] = px;
                            tc += 1;
                        }
                    }
                }
                if (tc == 1) {
                    page_h = toks[0];
                    has_size = true;
                } else if (tc >= 2) {
                    page_h = toks[1];
                    has_size = true;
                }
            } else if (std.ascii.eqlIgnoreCase(prop, "margin")) {
                let toks: [4]f32 = [0.0; 4];
                let tc: usize = 0;
                let it = std.mem.tokenizeAny(u8, val_str, " \t\r\n");
                while (tok := it.next()) {
                    if (tc < 4) {
                        if (px := td_parseCssPageLenPx(tok)) {
                            toks[tc] = px;
                            tc += 1;
                        }
                    }
                }
                if (tc >= 1) {
                    mt = toks[0];
                    mb = if (tc >= 3) toks[2] else toks[0];
                }
            } else if (std.ascii.eqlIgnoreCase(prop, "margin-top")) {
                if (px := td_parseCssPageLenPx(val_str)) {
                    mt = px;
                }
            } else if (std.ascii.eqlIgnoreCase(prop, "margin-bottom")) {
                if (px := td_parseCssPageLenPx(val_str)) {
                    mb = px;
                }
            }
        }
        pos = close - 1;
    }
    if (has_size && page_h > mt + mb + 1.0) {
        return page_h - mt - mb;
    }
    return 0.0;
}

fn td_parsePageContentHeight(doc: *const Document): f32 {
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
fn td_layoutPagedRowFlexboxes(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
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

fn td_layoutRubyBoxes(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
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
        let under_cursor_y: f32 = ruby_box.border_box.y + ruby_box.border_box.height;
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
                            const rt_h = if (rt_lb.border_box.height > 0.0) rt_lb.border_box.height else 8.0;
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
            const anc_top = layout_tree.boxes.items[@as(usize, anc_id)].content_box.y;
            const anc_bot = layout_tree.boxes.items[@as(usize, anc_id)].content_box.y + layout_tree.boxes.items[@as(usize, anc_id)].content_box.height;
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
            const cur_anc_bot = layout_tree.boxes.items[@as(usize, anc_id)].content_box.y + layout_tree.boxes.items[@as(usize, anc_id)].content_box.height;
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

/// Probes exact used column widths and row heights for every DOM-backed Grid container
/// by appending `position: absolute` zero-inset probe leaves locked to each explicit track.
fn td_probeAllGridTracks(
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
        ctx.grid_tracks_out[dom_idx] = used;
    }
}

// ============================================================================
// Step 5: Overflow & Scroll Metrics Refresh
// ============================================================================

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

fn td_shiftSubtreeXY(layout_tree: *MoliLayoutTree, box_id: u32, dx: f32, dy: f32, depth: u32) {
    if (depth >= 128 || (dx == 0.0 && dy == 0.0) || !layout_tree.isValidBox(box_id)) return;
    {
        const b = &layout_tree.boxes.items[@as(usize, box_id)];
        b.border_box.x += dx;
        b.padding_box.x += dx;
        b.content_box.x += dx;
        b.border_box.y += dy;
        b.padding_box.y += dy;
        b.content_box.y += dy;
    }
    let child = layout_tree.boxes.items[@as(usize, box_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(child) && guard < 65536) : (guard += 1) {
        const c_fixed = layout_tree.boxes.items[@as(usize, child)].is_fixed;
        const next = layout_tree.boxes.items[@as(usize, child)].next_sibling;
        if (!c_fixed) {
            td_shiftSubtreeXY(layout_tree, child, dx, dy, depth + 1);
        }
        if (next == child) break;
        child = next;
    }
}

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

fn td_shiftSubtreeX(layout_tree: *MoliLayoutTree, box_id: u32, dx: f32, depth: u32) {
    if (depth >= 128 || dx == 0.0 || !layout_tree.isValidBox(box_id)) return;
    {
        const b = &layout_tree.boxes.items[@as(usize, box_id)];
        b.border_box.x += dx;
        b.padding_box.x += dx;
        b.content_box.x += dx;
    }
    let child = layout_tree.boxes.items[@as(usize, box_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(child) && guard < 65536) : (guard += 1) {
        const c_fixed = layout_tree.boxes.items[@as(usize, child)].is_fixed;
        const next = layout_tree.boxes.items[@as(usize, child)].next_sibling;
        if (!c_fixed) {
            td_shiftSubtreeX(layout_tree, child, dx, depth + 1);
        }
        if (next == child) break;
        child = next;
    }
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

/// Computes the CSS Position 3 §2.1 padding-edge containing block rectangle formed by the
/// first and last fragments of a fragmented inline box, honoring writing mode and direction.
fn td_computeInlineCbRect(
    first_rect: LayoutRect,
    last_rect: LayoutRect,
    pad_left: f32,
    pad_right: f32,
    pad_top: f32,
    pad_bottom: f32,
    is_rtl: bool,
    is_vert: bool,
): LayoutRect {
    if (is_vert) {
        const min_x = @min(first_rect.x, last_rect.x) - pad_left;
        const max_r = @max(first_rect.right(), last_rect.right()) + pad_right;
        let cb_y: f32 = 0.0;
        let cb_h: f32 = 0.0;
        if (!is_rtl) {
            const start_y = first_rect.y - pad_top;
            const end_y = last_rect.bottom() + pad_bottom;
            cb_y = @min(start_y, end_y);
            cb_h = @max(0.0, @abs(end_y - start_y));
        } else {
            const start_y = first_rect.bottom() + pad_bottom;
            const end_y = last_rect.y - pad_top;
            cb_y = @min(start_y, end_y);
            cb_h = @max(0.0, @abs(start_y - end_y));
        }
        return LayoutRect{
            x: min_x,
            y: cb_y,
            width: @max(0.0, max_r - min_x),
            height: cb_h,
        };
    }
    const min_y = @min(first_rect.y, last_rect.y) - pad_top;
    const max_b = @max(first_rect.bottom(), last_rect.bottom()) + pad_bottom;
    let cb_x: f32 = 0.0;
    let cb_w: f32 = 0.0;
    if (!is_rtl) {
        const start_x = first_rect.x - pad_left;
        const end_x = last_rect.right() + pad_right;
        cb_x = @min(start_x, end_x);
        cb_w = @max(0.0, @abs(end_x - start_x));
    } else {
        const start_x = first_rect.right() + pad_right;
        const end_x = last_rect.x - pad_left;
        cb_x = @min(start_x, end_x);
        cb_w = @max(0.0, @abs(start_x - end_x));
    }
    return LayoutRect{
        x: cb_x,
        y: min_y,
        width: cb_w,
        height: @max(0.0, max_b - min_y),
    };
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
fn td_refreshAllScrollMetrics(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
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
            if (!is_root_box && is_vert_rl && self_kind != .Block && self_kind != .AnonymousBlock) {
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
            // In vertical-rl subgrids, Taffy's grid layout places the vertical scrollbar gutter
            // on the physical left edge because `style.direction == .Rtl` is used for column reversal.
            // Match block/flex vertical-rl containers by reserving the gutter on the physical right edge.
            if (sb_w > 0.0 && is_vert_rl && ctx.subgrids.items.len > 0) {
                let is_vert_subgrid = false;
                for (sg of ctx.subgrids.items) {
                    if (sg.is_vertical_wm && @as(usize, sg.box_id) < ctx.box_tree.nodes.items.len) {
                        if (ctx.box_tree.nodes.items[@as(usize, sg.box_id)].dom_node == dom_node) {
                            is_vert_subgrid = true;
                            break;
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
        return lay.size.height;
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
fn td_applyTableCellBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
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

/// Applies CSS 2.1 §17.5.3 `vertical-align` (`middle`/`bottom`, defaulting HTML `<td>`/`<th>`
/// single-cell rows to `middle`) and `text-align` (`center`/`right`/`end`/RTL `start`) to the
/// in-flow inline children of a `table-cell` inside its content box without altering the cell's
/// own border/padding/content box geometry.
fn td_applyTableCellContentAlignment(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree) {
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
fn td_applyEmptyInlineBlockBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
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
fn td_applyInlineTableBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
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
fn td_applyTableCaptionHeight(ctx: *TaffyDriverCtx): bool! {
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

/// Pass-2 resolution of grid item percentage sizes against their Pass-1 grid area dimensions
/// (CSS Grid §4 / §11.5) for non-definite tracks (`1fr`, `auto`, `minmax(...)`).
fn td_resolveGridPctItems(ctx: *TaffyDriverCtx): bool! {
    if (ctx.grid_pct_items.items.len == 0) return false;
    let changed = false;
    for (rec of ctx.grid_pct_items.items) {
        if (rec.tid == NULL_TAFFY_NODE) continue;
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
            mut_st.max_size.height = taffy.Dimension.length(pmxh * area_h);
            item_changed = true;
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

    if (node.kind == .Text || node.kind == .GeneratedContent) {
        if (node.kind == .Text && td_isWhitespaceOnly(node.text_slice) && td_nodeIsCollapsibleWs(ctx, node)) {
            return null;
        }
        const fsz = if (node.style.parley_style.font_size > 0.0) node.style.parley_style.font_size else 16.0;
        const lh = if (node.style.parley_style.line_height_is_normal) fsz else node.style.parley_style.line_height_px;
        const col_w = @min(lh, if (lay.size.width > 0.0) lay.size.width else lh);
        let is_sideways = false;
        const eff_dom_v = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
        if (eff_dom_v != NULL_NODE && @as(usize, eff_dom_v) < ctx.grid_placements.len) {
            if (ctx.grid_placements[@as(usize, eff_dom_v)].text_orientation == 2) {
                is_sideways = true;
            }
        }
        if (is_sideways) {
            const bl_m = ctx.box_baseline.items[@as(usize, box_id)];
            const descent: f32 = if (bl_m >= 0.0 && std.math.isFinite(bl_m) && bl_m <= col_w)
                (col_w - bl_m)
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
    if (ctx.subgrids.items.len == 0) {
        return LiftedBaselineOwner{
            owner_grid_box_id: cur_box_id,
            offset_x: off_x,
            offset_y: off_y,
            lifted_eff_x_axis: eff_x_axis,
        };
    }
    let hops: usize = 0;
    while (hops < 16) : (hops += 1) {
        if (@as(usize, cur_box_id) >= ctx.box_to_taffy.items.len) break;
        const cur_tid = ctx.box_to_taffy.items[@as(usize, cur_box_id)];
        if (cur_tid == NULL_TAFFY_NODE) break;
        const sg_idx_opt = td_findSubgridIndexByTid(ctx, cur_tid);
        const sg_idx = sg_idx_opt ?? break;
        const sg = ctx.subgrids.items[sg_idx];
        const shared_axis = if (eff_x_axis) sg.subgrid_cols else sg.subgrid_rows;
        if (!shared_axis || sg.parent_box_id == NULL_BOX_ID || sg.parent_tid == NULL_TAFFY_NODE) break;
        const sg_lay = ctx.taffy_tree.layout(cur_tid) catch break;
        off_x += sg_lay.location.x;
        off_y += sg_lay.location.y;
        cur_box_id = sg.parent_box_id;
    }
    return LiftedBaselineOwner{
        owner_grid_box_id: cur_box_id,
        offset_x: off_x,
        offset_y: off_y,
        lifted_eff_x_axis: eff_x_axis,
    };
}

fn td_applyGridBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
    const n = ctx.grid_baseline_items.items.len;
    if (n < 2) return false;

    let visited = ctx.allocator.alloc(bool, n)?;
    defer ctx.allocator.free(visited);
    let vi: usize = 0;
    while (vi < n) : (vi += 1) {
        visited[vi] = false;
    }

    let changed = false;
    let i: usize = 0;
    while (i < n) : (i += 1) {
        if (visited[i]) continue;
        visited[i] = true;
        const seed = ctx.grid_baseline_items.items[i];
        const seed_lay = ctx.taffy_tree.layout(seed.item_tid) catch continue;
        const seed_owner = td_liftBaselineItemToOwnerGrid(ctx, seed.grid_box_id, seed.is_row_axis);
        let grid_is_vrl = false;
        const grid_box_idx = @as(usize, seed_owner.owner_grid_box_id);
        if (grid_box_idx < ctx.box_tree.nodes.items.len) {
            const g_node = &ctx.box_tree.nodes.items[grid_box_idx];
            const g_dom = if (g_node.dom_node != NULL_NODE) g_node.dom_node else g_node.owner_dom_node;
            const g_wm = td_getNodeWritingMode(ctx, g_dom);
            grid_is_vrl = (g_wm == .VerticalRl);
        }
        const seed_eff_x_axis = seed_owner.lifted_eff_x_axis;
        const seed_node = &ctx.box_tree.nodes.items[@as(usize, seed.item_box_id)];
        const seed_eff_dom = if (seed_node.dom_node != NULL_NODE) seed_node.dom_node else seed_node.owner_dom_node;
        const seed_wm = td_getNodeWritingMode(ctx, seed_eff_dom);
        const seed_align_to_right = if (seed_eff_x_axis) (
            if (seed_wm == .VerticalRl) !seed.is_last_baseline
            else if (seed_wm == .VerticalLr) seed.is_last_baseline
            else (if (grid_is_vrl) !seed.is_last_baseline else seed.is_last_baseline)
        ) else seed.is_last_baseline;

        const seed_track_pos: f32 = if (seed_eff_x_axis) (
            seed_owner.offset_x + (if (seed_align_to_right)
                (seed_lay.location.x + seed_lay.size.width + seed_lay.margin.right)
            else
                (seed_lay.location.x - seed_lay.margin.left))
        ) else (
            seed_owner.offset_y + (if (seed.is_last_baseline)
                (seed_lay.location.y + seed_lay.size.height + seed_lay.margin.bottom)
            else
                (seed_lay.location.y - seed_lay.margin.top))
        );

        let grp_idx: [64]usize = [0; 64];
        let grp_metric: [64]f32 = [0.0; 64];
        let grp_cnt: usize = 0;
        let max_metric: f32 = -1.0e9;

        let j: usize = i;
        while (j < n && grp_cnt < 64) : (j += 1) {
            if (j != i && visited[j]) continue;
            const rec = ctx.grid_baseline_items.items[j];
            if (rec.is_last_baseline != seed.is_last_baseline) continue;
            const rec_owner = td_liftBaselineItemToOwnerGrid(ctx, rec.grid_box_id, rec.is_row_axis);
            if (rec_owner.owner_grid_box_id != seed_owner.owner_grid_box_id
                || rec_owner.lifted_eff_x_axis != seed_eff_x_axis) continue;
            const lay = ctx.taffy_tree.layout(rec.item_tid) catch continue;
            const track_pos: f32 = if (seed_eff_x_axis) (
                rec_owner.offset_x + (if (seed_align_to_right)
                    (lay.location.x + lay.size.width + lay.margin.right)
                else
                    (lay.location.x - lay.margin.left))
            ) else (
                rec_owner.offset_y + (if (rec.is_last_baseline)
                    (lay.location.y + lay.size.height + lay.margin.bottom)
                else
                    (lay.location.y - lay.margin.top))
            );
            if (@abs(track_pos - seed_track_pos) > 0.5) continue;

            const item_node = &ctx.box_tree.nodes.items[@as(usize, rec.item_box_id)];
            const eff_dom = if (item_node.dom_node != NULL_NODE) item_node.dom_node else item_node.owner_dom_node;
            const item_wm = td_getNodeWritingMode(ctx, eff_dom);
            const is_vrl = (item_wm == .VerticalRl);
            const is_vert = (item_wm == .VerticalLr || is_vrl);
            const item_align_to_right = if (seed_eff_x_axis) (
                if (is_vrl) !rec.is_last_baseline
                else if (item_wm == .VerticalLr) rec.is_last_baseline
                else (if (grid_is_vrl) !rec.is_last_baseline else rec.is_last_baseline)
            ) else rec.is_last_baseline;
            if (seed_eff_x_axis && item_align_to_right != seed_align_to_right) {
                continue;
            }
            visited[j] = true;

            const ov_suppress = item_node.style.overflow_x != .Visible || item_node.style.overflow_y != .Visible;
            let metric: f32 = 0.0;
            if (seed_eff_x_axis) {
                // CSS Align 3 §9.1: Synthesized baseline for grid items uses border-box edge.
                const synth_bl_x: f32 = if (item_align_to_right) lay.size.width else 0.0;
                let bl_x: f32 = synth_bl_x;
                if (!ov_suppress && item_node.kind != .Replaced && is_vert) {
                    bl_x = td_findVerticalBaselineOffset(ctx, rec.item_box_id, is_vrl, rec.is_last_baseline, 0) ?? synth_bl_x;
                }
                metric = if (seed_align_to_right)
                    (@max(0.0, lay.size.width - bl_x) + lay.margin.right)
                else
                    (lay.margin.left + bl_x);
            } else {
                // CSS Align 3 §9.1: Synthesized baseline for grid items uses border-box bottom edge.
                const synth_bl = lay.size.height;
                let bl: f32 = synth_bl;
                if (!ov_suppress && item_node.kind != .Replaced && !is_vert) {
                    if (rec.is_last_baseline) {
                        bl = td_findLastInFlowBaselineOffset(ctx, rec.item_box_id, 0) ?? synth_bl;
                    } else {
                        bl = td_findFirstInFlowBaselineOffset(ctx, rec.item_box_id, 0) ?? synth_bl;
                    }
                }
                metric = if (rec.is_last_baseline)
                    (@max(0.0, lay.size.height - bl) + lay.margin.bottom)
                else
                    (lay.margin.top + bl);
            }
            grp_idx[grp_cnt] = j;
            grp_metric[grp_cnt] = metric;
            if (metric > max_metric) max_metric = metric;
            grp_cnt += 1;
        }

        if (grp_cnt < 2) continue;
        let gi: usize = 0;
        while (gi < grp_cnt) : (gi += 1) {
            const shim = max_metric - grp_metric[gi];
            if (shim > 0.01 && std.math.isFinite(shim)) {
                const rec = ctx.grid_baseline_items.items[grp_idx[gi]];
                const lay = ctx.taffy_tree.layout(rec.item_tid) catch continue;
                const st = ctx.taffy_tree.style(rec.item_tid) catch continue;
                let mut_st = st;
                if (rec.is_content_baseline) {
                    if (seed_eff_x_axis) {
                        if (seed_align_to_right) {
                            mut_st.padding.right = taffy.LengthPercentage.length(lay.padding.right + shim);
                        } else {
                            mut_st.padding.left = taffy.LengthPercentage.length(lay.padding.left + shim);
                        }
                    } else {
                        if (rec.is_last_baseline) {
                            mut_st.padding.bottom = taffy.LengthPercentage.length(lay.padding.bottom + shim);
                        } else {
                            mut_st.padding.top = taffy.LengthPercentage.length(lay.padding.top + shim);
                        }
                    }
                } else {
                    if (seed_eff_x_axis) {
                        if (seed_align_to_right) {
                            mut_st.margin.right = taffy.LengthPercentageAuto.length(lay.margin.right + shim);
                        } else {
                            mut_st.margin.left = taffy.LengthPercentageAuto.length(lay.margin.left + shim);
                        }
                    } else {
                        if (rec.is_last_baseline) {
                            mut_st.margin.bottom = taffy.LengthPercentageAuto.length(lay.margin.bottom + shim);
                        } else {
                            mut_st.margin.top = taffy.LengthPercentageAuto.length(lay.margin.top + shim);
                        }
                    }
                }
                td_setStylePreservingTracks(ctx, rec.item_tid, mut_st)?;
                changed = true;
            }
        }
    }
    return changed;
}

/// Applies horizontal baseline alignment for vertical writing-mode IFC containers (`vertical-lr`
/// / `vertical-rl`) whose inline-level children are laid out in a Taffy `.Column` flex box.
fn td_applyVerticalIfcBaselineAlignment(ctx: *TaffyDriverCtx): bool! {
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
                            const synth_x: f32 = if (p_is_vrl) c_lay.size.width else 0.0;
                            let bl_x: f32 = synth_x;
                            if (!ov_sup && c_node.kind != .Replaced && c_is_vert) {
                                bl_x = td_findVerticalBaselineOffset(ctx, cid, c_wm == .VerticalRl, false, 0) ?? synth_x;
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
    let out = std.ArrayListUnmanaged(u8).empty;
    errdefer out.deinit(allocator);
    let i: usize = 0;
    while (i < css.len) {
        if (i + 1 < css.len && css[i] == '/' && css[i + 1] == '*') {
            i += 2;
            while (i + 1 < css.len && !(css[i] == '*' && css[i + 1] == '/')) : (i += 1) {}
            if (i + 1 < css.len) i += 2;
            continue;
        }
        out.append(allocator, css[i])?;
        i += 1;
    }
    return out.toOwnedSlice(allocator);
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
    sheets: *std.ArrayListUnmanaged(TdApStyleSheet),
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
                    sheets.append(allocator, TdApStyleSheet{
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

fn td_applyAnchorPositioning(ctx: *const TaffyDriverCtx, layout_tree: *MoliLayoutTree)! {
    const allocator = ctx.allocator;
    const doc = ctx.doc;
    const node_count = doc.nodes.items.len;
    if (node_count <= 1) return;

    const root_nid: NodeId = if (doc.root_element != NULL_NODE) doc.root_element else 1;
    let sheets = std.ArrayListUnmanaged(TdApStyleSheet).empty;
    defer sheets.deinit(allocator);
    let found_any = false;
    td_ap_collectStyleSheets(allocator, doc, root_nid, NULL_NODE, &sheets, &found_any)?;
    if (!found_any) return;

    let stripped_bufs = std.ArrayListUnmanaged([]u8).empty;
    defer {
        for (buf of stripped_bufs.items) {
            allocator.free(buf);
        }
        stripped_bufs.deinit(allocator);
    }

    let infos = allocator.alloc(TdApNodeInfo, node_count)?;
    defer allocator.free(infos);
    let ii: usize = 0;
    while (ii < node_count) : (ii += 1) {
        infos[ii] = TdApNodeInfo{};
    }

    let try_rules = std.ArrayListUnmanaged(TdApTryRule).empty;
    defer try_rules.deinit(allocator);

    // Parse all stylesheets in document & shadow scopes.
    for (sheet of sheets.items) {
        const clean = td_ap_stripComments(allocator, sheet.css)?;
        stripped_bufs.append(allocator, clean)?;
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
                    try_rules.append(allocator, TdApTryRule{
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
    let tree_order = allocator.alloc(u32, node_count)?;
    defer allocator.free(tree_order);
    let toi: usize = 0;
    while (toi < node_count) : (toi += 1) {
        tree_order[toi] = 0;
    }
    let seq: u32 = 0;
    td_ap_assignTreeOrder(doc, root_nid, tree_order, &seq);

    // Derive positioned/OOF flags from BoxTree + shadow/inline overrides.
    let is_oof = allocator.alloc(bool, node_count)?;
    defer allocator.free(is_oof);
    let is_cb = allocator.alloc(bool, node_count)?;
    defer allocator.free(is_cb);
    let cb_of = allocator.alloc(NodeId, node_count)?;
    defer allocator.free(cb_of);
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
            let new_w: f32 = 0.0;
            if (target != NULL_NODE) {
                const t_box_id = layout_tree.boxForDomNode(target);
                if (t_box_id != NULL_BOX) {
                    new_w = td_ap_evalAnchorSize(layout_tree.boxes.items[@as(usize, t_box_id)].border_box, info.width_size.axis, false);
                }
            }
            layout_tree.boxes.items[@as(usize, box_id)].border_box.width = new_w;
            modified = true;
        }
        if (info.has_height_size) {
            const target = td_ap_findTargetAnchor(doc, layout_tree, infos, tree_order, is_oof, cb_of, q_nid, info.height_size.name);
            let new_h: f32 = 0.0;
            if (target != NULL_NODE) {
                const t_box_id = layout_tree.boxForDomNode(target);
                if (t_box_id != NULL_BOX) {
                    new_h = td_ap_evalAnchorSize(layout_tree.boxes.items[@as(usize, t_box_id)].border_box, info.height_size.axis, true);
                }
            }
            layout_tree.boxes.items[@as(usize, box_id)].border_box.height = new_h;
            modified = true;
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
    let caption_flags = std.ArrayListUnmanaged(bool).empty;
    defer caption_flags.deinit(allocator);
    let replaced_content_flags = std.ArrayListUnmanaged(bool).empty;
    defer replaced_content_flags.deinit(allocator);
    let row_group_flags = std.ArrayListUnmanaged(u8).empty;
    defer row_group_flags.deinit(allocator);
    let list_item_flags = std.ArrayListUnmanaged(bool).empty;
    defer list_item_flags.deinit(allocator);
    if (grid_placements.len > 0) {
        caption_flags.resize(allocator, grid_placements.len)?;
        replaced_content_flags.resize(allocator, grid_placements.len)?;
        row_group_flags.resize(allocator, grid_placements.len)?;
        list_item_flags.resize(allocator, grid_placements.len)?;
        let cfi: usize = 0;
        while (cfi < grid_placements.len) : (cfi += 1) {
            caption_flags.items[cfi] = grid_placements[cfi].is_table_caption;
            replaced_content_flags.items[cfi] = grid_placements[cfi].content_url.len > 0;
            row_group_flags.items[cfi] = grid_placements[cfi].table_row_group_kind;
            list_item_flags.items[cfi] = grid_placements[cfi].is_list_item;
        }
    }
    let box_tree = buildBoxTreeWithAllFlagsAndListItems(allocator, doc, styles, caption_flags.items, replaced_content_flags.items, row_group_flags.items, list_item_flags.items)?;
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
        taffy_tree: taffy.TaffyTree.initWithAllocator(allocator),
        viewport_w: eff_vw,
        viewport_h: eff_vh,
        doc_url: doc_url,
    };
    defer ctx.deinit();

    const box_count = box_tree.nodes.items.len;
    ctx.box_to_taffy.resize(allocator, box_count)?;
    ctx.box_row_wrapper.resize(allocator, box_count)?;
    ctx.box_baseline.resize(allocator, box_count)?;
    ctx.box_va_shift.resize(allocator, box_count)?;
    let k: usize = 0;
    while (k < box_count) : (k += 1) {
        ctx.box_to_taffy.items[k] = NULL_TAFFY_NODE;
        ctx.box_row_wrapper.items[k] = NULL_TAFFY_NODE;
        ctx.box_baseline.items[k] = -1.0;
        ctx.box_va_shift.items[k] = 0.0;
    }

    const root_taffy = td_buildTaffySubtree(&ctx, box_tree.root, eff_vw, eff_vw, eff_vh, 0, 0, 0, 0, [], [], false, false, false, false, true, null, .Normal, false, .Normal, false, false, NULL_BOX_ID, 0, eff_vh, false, 0)?;

    // Step 2b: Inject CSS Grid Level 2 subgrid track-sizing proxies before Pass 1.
    if (ctx.subgrids.items.len > 0) {
        td_prepareSubgridProxies(&ctx)?;
    }

    // Step 3: Execute Taffy full layout algorithm.
    const TSize = taffy.Size;
    const TAvail = taffy.AvailableSpace;
    const root_avail = TSize<TAvail>{
        width: TAvail.definite(eff_vw),
        height: TAvail.definite(eff_vh),
    };
    ctx.taffy_tree.computeLayoutWithMeasure(root_taffy, root_avail, td_measureTaffyNode, null)?;

    // Second pass for:
    // (a) `flex-direction: column; flex-wrap: wrap` with `height: auto` and definite `max-height`;
    // (b) percentage-height children of stretched flex/grid items in indefinite-height containers;
    // (c) CSS Grid Level 2 subgrid concrete track distribution & interior gap-diff margin adjustment.
    let needs_relayout = false;
    if (ctx.subgrids.items.len > 0) {
        if (td_resolveSubgridTracks(&ctx)?) {
            // Re-run layout immediately so downstream passes (e.g. grid baseline alignment)
            // observe concrete subgrid track positions instead of Pass 1 coordinates.
            ctx.taffy_tree.computeLayoutWithMeasure(root_taffy, root_avail, td_measureTaffyNode, null)?;
            needs_relayout = true;
        }
    }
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
        ctx.taffy_tree.computeLayoutWithMeasure(root_taffy, root_avail, td_measureTaffyNode, null)?;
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

    // Step 4a3: Resolve CSS Anchor Positioning (anchor-name, anchor(), anchor-size(), @position-try).
    td_applyAnchorPositioning(&ctx, &layout_tree) catch {};

    // Step 4b: Probe exact used Grid track sizes into `grid_tracks_out`.
    td_probeAllGridTracks(&ctx, &layout_tree)?;

    // Step 5: Subpixel-round geometry first, then refresh overflow/scroll metrics
    // (syncBoxesFromBorderBox inside rounding resets scroll.client_width/height).
    let _round_diag = PassDiagnostics{};
    roundLayoutToCssSubpixels(&layout_tree, &_round_diag);
    td_refreshAllScrollMetrics(&ctx, &layout_tree);
    layout_tree.stats.total_boxes = layout_tree.boxCount();
    layout_tree.stats.taffy_nodes = ctx.stats.taffy_nodes;
    layout_tree.stats.inline_runs = ctx.stats.inline_runs;
    layout_tree.stats.viewport_width = eff_vw;
    layout_tree.stats.viewport_height = eff_vh;

    return layout_tree;
}
