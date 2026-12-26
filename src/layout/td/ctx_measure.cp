// src/layout/td/ctx_measure.cp
// Core TaffyDriverCtx state, public layout data types, text/list-marker measurement, and calc-size.

import { OwnedBytes, ManagedVec } from "cap:col";
import * as stylo from "cap:css/stylo";
import * as taffy from "taffy";
import { Document, NodeId, NodeType, NULL_NODE } from "../../dom/dom.cp";
import { LengthPercentageOrAuto } from "../../css/cascade.cp";
import { WebfontStyleMetrics } from "../../css/font_face.cp";
import { BoxTree, BoxNode, NULL_BOX_ID } from "../box_builder.cp";
import {
    measureInlineText,
    formatAndMeasureListMarker,
    normalizeWhitespace,
    TextWhiteSpaceCollapse,
    TextTransformMode,
    TextMeasureResult,
} from "../inline_text.cp";
import { MoliLayoutTree, LayoutRect, NULL_DOM_NODE } from "../layout_model.cp";

pub const NULL_TAFFY_NODE: u32 = 0xFFFF_FFFF;

pub const MAX_DRIVER_DEPTH: u32 = 256;

/// Tracks heap-owned slices created during a single layout pass for Taffy grid tracks
/// and named grid lines so that `taffy.Style` slices remain valid until `computeLayout` finishes.
pub struct OwnedGridSlices {
    track_slices: ManagedVec<[]taffy.TrackSizingFunction> = ManagedVec<[]taffy.TrackSizingFunction>.init(std.heap.c_allocator),
    line_slices: ManagedVec<[]taffy.NamedGridLine> = ManagedVec<[]taffy.NamedGridLine>.init(std.heap.c_allocator),
    str_slices: ManagedVec<[]u8> = ManagedVec<[]u8>.init(std.heap.c_allocator),
    area_row_slices: ManagedVec<[][]const u8> = ManagedVec<[][]const u8>.init(std.heap.c_allocator),

    fn deinit(*_, allocator: std.mem.Allocator) {
        let i: usize = 0;
        while (i < _.track_slices.items.len) : (i += 1) {
            unsafe { allocator.free(_.track_slices.items[i]); }
        }
        _.track_slices.deinit();

        let j: usize = 0;
        while (j < _.line_slices.items.len) : (j += 1) {
            unsafe { allocator.free(_.line_slices.items[j]); }
        }
        _.line_slices.deinit();

        let k: usize = 0;
        while (k < _.str_slices.items.len) : (k += 1) {
            unsafe { allocator.free(_.str_slices.items[k]); }
        }
        _.str_slices.deinit();

        let m: usize = 0;
        while (m < _.area_row_slices.items.len) : (m += 1) {
            unsafe { allocator.free(_.area_row_slices.items[m]); }
        }
        _.area_row_slices.deinit();
    }

    fn dupeTracks(*_, allocator: std.mem.Allocator, src: []const taffy.TrackSizingFunction): ([]const taffy.TrackSizingFunction)! {
        const dup = unsafe { allocator.dupe(taffy.TrackSizingFunction, src) }?;
        errdefer unsafe { allocator.free(dup); }
        _.track_slices.push(dup)?;
        return dup;
    }

    fn dupeLineNames(*_, allocator: std.mem.Allocator, src: []const taffy.NamedGridLine): ([]const taffy.NamedGridLine)! {
        const dup = unsafe { allocator.dupe(taffy.NamedGridLine, src) }?;
        errdefer unsafe { allocator.free(dup); }
        _.line_slices.push(dup)?;
        return dup;
    }

    fn dupeStr(*_, allocator: std.mem.Allocator, src: []const u8): ([]const u8)! {
        const dup = unsafe { allocator.dupe(u8, src) }?;
        errdefer unsafe { allocator.free(dup); }
        _.str_slices.push(dup)?;
        return dup;
    }

    fn takeStr(*_, allocator: std.mem.Allocator, owned_str: []u8): ([]const u8)! {
        errdefer unsafe { allocator.free(owned_str); }
        _.str_slices.push(owned_str)?;
        return owned_str;
    }

    fn dupeAreaRows(*_, allocator: std.mem.Allocator, src: []const []const u8): ([]const []const u8)! {
        const dup = unsafe { allocator.dupe([]const u8, src) }?;
        errdefer unsafe { allocator.free(dup); }
        _.area_row_slices.push(dup)?;
        return dup;
    }
}

/// Containing-block geometry state threaded down during viewport coordinate projection
/// (mirrors `positioned.rs` / `projection.rs`).
pub struct ContainingBlockState {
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
    SelfStart,
    SelfEnd,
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
    text_emphasis: u8 = 0,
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
    before_grid_area_raw: []const u8 = "",
    content_url: []const u8 = "",
    is_ahem: bool = false,
    is_monospace: bool = false,
    x_height_ratio: f32 = 0.50,
    is_flow_root: bool = false,
    is_list_item: bool = false,
    marker_resolved_content: []const u8 = "",
    marker_font_size_px: f32 = 0.0,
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
    column_fill_auto: bool = false,
    text_box_trim: u8 = 0,
    wf_ascent_ratio: f32 = 0.0,
    wf_descent_ratio: f32 = 0.0,
    wf_line_gap_ratio: f32 = 0.0,
}

/// Resolved CSS Grid column and row track sizes (in px) for `getComputedStyle`.
pub struct MoliGridUsedTracks {
    cols: [16]f32 = [0.0; 16],
    col_count: u8 = 0,
    rows: [16]f32 = [0.0; 16],
    row_count: u8 = 0,
    has_before_pseudo_rect: bool = false,
    before_pseudo_x: f32 = 0.0,
    before_pseudo_y: f32 = 0.0,
    before_pseudo_w: f32 = 0.0,
    before_pseudo_h: f32 = 0.0,
    has_list_marker_rect: bool = false,
    list_marker_x: f32 = 0.0,
    list_marker_y: f32 = 0.0,
    list_marker_w: f32 = 0.0,
    list_marker_h: f32 = 0.0,
    list_marker_outside: bool = false,
    list_marker_font_size: f32 = 0.0,
}

struct TextMeasureEntry {
    box_id: u32,
    text: []const u8,
    has_trailing_collapsible_space: bool,
}

pub struct ClearedPctHeight {
    tid: taffy.NodeId,
    pct: f32,
    stretched_box_id: u32,
    is_max_height: bool = false,
    replaced_auto_width: bool = false,
    aspect_ratio: f32? = null,
}

pub struct GridPctItemRecord {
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

pub struct GridBaselineItemRecord {
    grid_box_id: u32,
    item_box_id: u32,
    item_tid: taffy.NodeId,
    is_last_baseline: bool = false,
    is_row_axis: bool = false,
    is_content_baseline: bool = false,
}

pub struct ReplacedMeasureEntry {
    box_id: u32,
    intrinsic_w: f32,
    intrinsic_h: f32,
    aspect_ratio: f32?,
}

pub struct PseudoTextMeasureEntry {
    width: f32,
    height: f32,
    first_baseline: f32,
    last_baseline: f32,
}

/// Driver context bridging `BoxTree`, `taffy.TaffyTree`, and `MoliLayoutTree`.
pub struct CalcSizeContribEntry {
    tid: taffy.NodeId,
    min_w: f32,
    max_w: f32,
}

pub struct TaffyDriverCtx {
    allocator: std.mem.Allocator,
    doc: *const Document,
    styles: []const stylo.ComputedValues,
    grid_placements: []const MoliGridItemPlacement = [],
    grid_tracks_out: []MoliGridUsedTracks = [],
    sticky_sb: []const u8 = [],
    box_tree: *const BoxTree,
    taffy_tree: taffy.TaffyTree,
    box_to_taffy: ManagedVec<u32> = ManagedVec<u32>.init(std.heap.c_allocator),
    lbox_to_box: ManagedVec<u32> = ManagedVec<u32>.init(std.heap.c_allocator),
    box_row_wrapper: ManagedVec<u32> = ManagedVec<u32>.init(std.heap.c_allocator),
    box_flat_ifc_flex: ManagedVec<u32> = ManagedVec<u32>.init(std.heap.c_allocator),
    box_before_tid: ManagedVec<u32> = ManagedVec<u32>.init(std.heap.c_allocator),
    box_baseline: ManagedVec<f32> = ManagedVec<f32>.init(std.heap.c_allocator),
    box_line_height: ManagedVec<f32> = ManagedVec<f32>.init(std.heap.c_allocator),
    box_va_shift: ManagedVec<f32> = ManagedVec<f32>.init(std.heap.c_allocator),
    text_entries: ManagedVec<TextMeasureEntry> = ManagedVec<TextMeasureEntry>.init(std.heap.c_allocator),
    replaced_entries: ManagedVec<ReplacedMeasureEntry> = ManagedVec<ReplacedMeasureEntry>.init(std.heap.c_allocator),
    pseudo_text_entries: ManagedVec<PseudoTextMeasureEntry> = ManagedVec<PseudoTextMeasureEntry>.init(std.heap.c_allocator),
    cleared_pct_heights: ManagedVec<ClearedPctHeight> = ManagedVec<ClearedPctHeight>.init(std.heap.c_allocator),
    grid_pct_items: ManagedVec<GridPctItemRecord> = ManagedVec<GridPctItemRecord>.init(std.heap.c_allocator),
    grid_baseline_items: ManagedVec<GridBaselineItemRecord> = ManagedVec<GridBaselineItemRecord>.init(std.heap.c_allocator),
    multicol_boxes: ManagedVec<u32> = ManagedVec<u32>.init(std.heap.c_allocator),
    calc_size_contribs: ManagedVec<CalcSizeContribEntry> = ManagedVec<CalcSizeContribEntry>.init(std.heap.c_allocator),
    owned_grid: OwnedGridSlices = OwnedGridSlices{},
    viewport_w: f32 = 1280.0,
    viewport_h: f32 = 800.0,
    page_content_height: f32 = 0.0,
    doc_url: []const u8 = "",
    stats: TaffyBuildStats = TaffyBuildStats{},

    fn deinit(*_) {
        _.taffy_tree.deinit();
        _.box_to_taffy.deinit();
        _.lbox_to_box.deinit();
        _.box_row_wrapper.deinit();
        _.box_flat_ifc_flex.deinit();
        _.box_before_tid.deinit();
        _.box_baseline.deinit();
        _.box_line_height.deinit();
        _.box_va_shift.deinit();
        for (entry of _.text_entries.items) {
            unsafe { _.allocator.free(entry.text); }
        }
        _.text_entries.deinit();
        _.replaced_entries.deinit();
        _.pseudo_text_entries.deinit();
        _.cleared_pct_heights.deinit();
        _.grid_pct_items.deinit();
        _.grid_baseline_items.deinit();
        _.multicol_boxes.deinit();
        _.calc_size_contribs.deinit();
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

pub fn td_eqlIgnoreCaseAscii(a: []const u8, b: []const u8): bool {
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

pub fn td_isAsciiSpace(b: u8): bool {
    return b == ' ' || b == '\t' || b == '\n' || b == '\r' || b == 0x0C;
}

pub fn td_trimAscii(s: []const u8): []const u8 {
    let start: usize = 0;
    while (start < s.len && td_isAsciiSpace(s[start])) : (start += 1) {}
    let end: usize = s.len;
    while (end > start && td_isAsciiSpace(s[end - 1])) : (end -= 1) {}
    return s[start..end];
}

/// Parses a non-negative HTML dimension attribute such as `"300"`, `"300px"`, or `"120.5"`.
/// Rejects percentages (`%`) because percentage attributes depend on the containing block.
pub fn td_parseHtmlDimensionAttr(raw: []const u8): f32? {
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
pub fn td_parseUintAttr(raw: []const u8): u32 {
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

pub fn td_isFormControlTag(tag: []const u8): bool {
    return td_eqlIgnoreCaseAscii(tag, "input")
        || td_eqlIgnoreCaseAscii(tag, "button")
        || td_eqlIgnoreCaseAscii(tag, "textarea")
        || td_eqlIgnoreCaseAscii(tag, "select")
        || td_eqlIgnoreCaseAscii(tag, "progress")
        || td_eqlIgnoreCaseAscii(tag, "meter");
}

pub fn td_overflowClipsAxis(ov: stylo.OverflowKind): bool {
    return ov != .Visible;
}

fn td_mapWhiteSpaceCollapse(cv: *const stylo.ComputedValues): TextWhiteSpaceCollapse {
    return TextWhiteSpaceCollapse.fromStylo(cv.inherited_text.white_space);
}

fn td_mapTextTransform(cv: *const stylo.ComputedValues): TextTransformMode {
    return TextTransformMode.fromStylo(cv.text_extra.text_transform);
}

pub fn td_getComputedValues(styles: []const stylo.ComputedValues, dom_node: u32): (*const stylo.ComputedValues)? {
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

pub fn td_isWhitespaceOnly(s: []const u8): bool {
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

pub fn td_isAhemForDom(ctx: *const TaffyDriverCtx, dom_id: NodeId): bool {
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

fn td_measureAhemText(text: []const u8, font_size_px: f32, line_h: f32, max_w_opt: f32?, preserve_trailing_sp: bool, word_spacing_px: f32, break_all: bool): TextMeasureResult {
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
        if (break_all) {
            if (fsz > min_content_w) min_content_w = fsz;
            if (has_max_w && cur_line_w > 0.0 && cur_line_w + pending_sp_w + fsz > max_w + 0.01) {
                if (cur_line_w > max_line_w) max_line_w = cur_line_w;
                line_count += 1;
                cur_line_w = fsz;
                pending_sp_w = 0.0;
            } else {
                cur_line_w += pending_sp_w + fsz;
                pending_sp_w = 0.0;
            }
            uncon_line_w += uncon_sp_w + fsz;
            uncon_sp_w = 0.0;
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

pub fn td_measureLeafText(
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
        let break_all = (node.style.parley_style.word_break == .BreakAll || node.style.parley_style.overflow_wrap == .Anywhere);
        if (!break_all && owner_dom != NULL_NODE) {
            let wb_dom = owner_dom;
            if (@as(usize, wb_dom) < ctx.doc.nodes.items.len && ctx.doc.nodes.items[@as(usize, wb_dom)].node_type == NodeType.Text) {
                wb_dom = ctx.doc.nodes.items[@as(usize, wb_dom)].parent;
            }
            let wg: u32 = 0;
            while (wb_dom != NULL_NODE && @as(usize, wb_dom) < ctx.doc.nodes.items.len && wg < 16) : (wg += 1) {
                if (wcv := td_getComputedValues(ctx.styles, wb_dom)) {
                    if (wcv.text_extra.word_break == .BreakAll || wcv.text_extra.overflow_wrap == .Anywhere) {
                        break_all = true;
                        break;
                    }
                }
                wb_dom = ctx.doc.nodes.items[@as(usize, wb_dom)].parent;
            }
        }
        return td_measureAhemText(text, fsz, lh, max_w_opt, preserve_sp, node.style.parley_style.word_spacing, break_all);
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
            ps.wf_ascent_ratio = gp.wf_ascent_ratio;
            ps.wf_descent_ratio = gp.wf_descent_ratio;
            ps.wf_line_gap_ratio = gp.wf_line_gap_ratio;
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

pub fn td_nodeIsCollapsibleWs(ctx: *const TaffyDriverCtx, node: *const BoxNode): bool {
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
pub fn td_isInlineCollapsedEmpty(ctx: *const TaffyDriverCtx, node: *const BoxNode, depth: u32): bool {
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

pub fn td_isClosingPunctNoBreakBefore(cp: u32): bool {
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

pub fn td_firstUtf8Len(s: []const u8): usize {
    if (s.len == 0) return 0;
    const b0 = s[0];
    if (b0 < 0x80) return 1;
    if ((b0 & 0xE0) == 0xC0 && s.len >= 2) return 2;
    if ((b0 & 0xF0) == 0xE0 && s.len >= 3) return 3;
    if ((b0 & 0xF8) == 0xF0 && s.len >= 4) return 4;
    return 1;
}

pub fn td_decodeFirstUtf8Codepoint(s: []const u8): u32 {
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

pub fn td_nodeHasBeforeContent(ctx: *const TaffyDriverCtx, node: *const BoxNode): bool {
    if (node.is_anonymous || node.kind == .Replaced || node.kind == .Text || node.kind == .GeneratedContent || node.kind == .ListMarker) {
        return false;
    }
    if (node.dom_node == NULL_NODE) return false;
    const gp_idx: usize = @as(usize, node.dom_node);
    if (gp_idx >= ctx.grid_placements.len) return false;
    return ctx.grid_placements[gp_idx].has_before_content || ctx.grid_placements[gp_idx].before_content.len > 0;
}

pub fn td_nodeHasAfterContent(ctx: *const TaffyDriverCtx, node: *const BoxNode): bool {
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

pub fn td_isAtIfcStart(ctx: *const TaffyDriverCtx, box_id: u32): bool {
    return td_findAdjacentIfcLeaf(ctx, box_id, false, true) == NULL_BOX_ID;
}

pub fn td_isAtIfcEnd(ctx: *const TaffyDriverCtx, box_id: u32): bool {
    return td_findAdjacentIfcLeaf(ctx, box_id, true, true) == NULL_BOX_ID;
}

pub fn td_prevInIfcEndsWithWhitespace(ctx: *const TaffyDriverCtx, box_id: u32): bool {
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

fn td_isZeroLp(lp: taffy.LengthPercentage): bool {
    return lp.value == 0.0;
}

fn td_isZeroLpa(lpa: taffy.LengthPercentageAuto): bool {
    return lpa.isAuto() || lpa.value == 0.0;
}

fn td_collectFlatHorizIfcSubtree(
    ctx: *const TaffyDriverCtx,
    root_node: *const BoxNode,
    root_ahem: bool,
    root_mono: bool,
    parent_box: *const BoxNode,
    out_buf: *OwnedBytes,
    inline_el_count: *u32,
    text_piece_count: *u32,
    depth: u32,
): bool! {
    if (depth > 8) return false;
    const rps = root_node.style.parley_style;
    let cid = parent_box.first_child;
    let guard: u32 = 0;
    while (cid != NULL_BOX_ID && @as(usize, cid) < ctx.box_tree.nodes.items.len && guard < 256) : (guard += 1) {
        const cn = &ctx.box_tree.nodes.items[@as(usize, cid)];
        if (cn.style.out_of_flow || cn.style.position != .Static || cn.style.taffy_style.float != .None) {
            return false;
        }
        if (cn.kind == .Text) {
            if (cn.text_slice.len > 0) {
                out_buf.appendSlice(cn.text_slice)?;
                text_piece_count.* += 1;
            }
        } else if (cn.kind == .Inline && cn.style.display == .Inline && !cn.is_list_item) {
            const cts = cn.style.taffy_style;
            if (!td_isZeroLpa(cts.margin.left) || !td_isZeroLpa(cts.margin.right)
                || !td_isZeroLpa(cts.margin.top) || !td_isZeroLpa(cts.margin.bottom)
                || !td_isZeroLp(cts.padding.left) || !td_isZeroLp(cts.padding.right)
                || !td_isZeroLp(cts.padding.top) || !td_isZeroLp(cts.padding.bottom)
                || !td_isZeroLp(cts.border.left) || !td_isZeroLp(cts.border.right)
                || !td_isZeroLp(cts.border.top) || !td_isZeroLp(cts.border.bottom))
            {
                return false;
            }
            const cps = cn.style.parley_style;
            if (@abs(cps.font_size - rps.font_size) > 0.01
                || cps.line_height_is_normal != rps.line_height_is_normal
                || (!rps.line_height_is_normal && @abs(cps.line_height_px - rps.line_height_px) > 0.01)
                || cps.white_space != .Normal
                || cps.text_transform != rps.text_transform
                || @abs(cps.letter_spacing - rps.letter_spacing) > 0.01
                || @abs(cps.word_spacing - rps.word_spacing) > 0.01
                || cps.is_monospace != rps.is_monospace
                || cps.word_break != rps.word_break
                || cps.overflow_wrap != rps.overflow_wrap
                || cps.direction != .Ltr)
            {
                return false;
            }
            const c_dom = if (cn.dom_node != NULL_NODE) cn.dom_node else cn.owner_dom_node;
            if (c_dom != NULL_NODE) {
                if (@as(usize, c_dom) < ctx.grid_placements.len) {
                    const cgp = ctx.grid_placements[@as(usize, c_dom)];
                    if ((cgp.before_display != .None && (cgp.has_before_content || cgp.before_content.len > 0))
                        || (cgp.after_display != .None && (cgp.has_after_content || cgp.after_content.len > 0))
                        || cgp.is_ahem != root_ahem
                        || cgp.is_monospace != root_mono)
                    {
                        return false;
                    }
                }
                if (ccv := td_getComputedValues(ctx.styles, c_dom)) {
                    if (ccv.text_extra.vertical_align != .Baseline
                        || ccv.inherited_box.direction != .Ltr
                        || ccv.text_extra.unicode_bidi == .BidiOverride
                        || ccv.text_extra.unicode_bidi == .IsolateOverride)
                    {
                        return false;
                    }
                }
            }
            inline_el_count.* += 1;
            if (!td_collectFlatHorizIfcSubtree(ctx, root_node, root_ahem, root_mono, cn, out_buf, inline_el_count, text_piece_count, depth + 1)?) {
                return false;
            }
        } else {
            return false;
        }
        cid = cn.next_sibling;
    }
    return cid == NULL_BOX_ID;
}

/// If a horizontal IFC block contains only plain text and zero-chrome inline elements with
/// matching typography, builds a concatenated leaf `MeasureContext` so Taffy measures true
/// continuous inline line wrapping instead of flexing each `<span>` onto a separate line.
pub fn td_tryBuildFlatHorizIfcMeasure(
    ctx: *TaffyDriverCtx,
    box_id: u32,
    node: *const BoxNode,
): taffy.MeasureContext?! {
    const owner_dom = if (node.dom_node != NULL_NODE) node.dom_node else node.owner_dom_node;
    const root_ahem = td_isAhemForDom(ctx, owner_dom);
    let root_mono = node.style.parley_style.is_monospace;
    if (owner_dom != NULL_NODE && @as(usize, owner_dom) < ctx.grid_placements.len) {
        root_mono = ctx.grid_placements[@as(usize, owner_dom)].is_monospace;
    }
    let raw_buf = OwnedBytes.init(ctx.allocator);
    defer raw_buf.deinit();
    let inline_el_count: u32 = 0;
    let text_piece_count: u32 = 0;
    if (!td_collectFlatHorizIfcSubtree(ctx, node, root_ahem, root_mono, node, &raw_buf, &inline_el_count, &text_piece_count, 0)?) {
        return null;
    }
    if (inline_el_count == 0 || text_piece_count < 2 || raw_buf.items.len == 0) {
        return null;
    }
    const norm_slice = normalizeWhitespace(ctx.allocator, raw_buf.items, .Normal, node.style.parley_style.text_transform)?;
    defer unsafe { ctx.allocator.free(norm_slice); }
    let trimmed: []const u8 = norm_slice;
    if (trimmed.len > 0 && trimmed[0] == ' ') {
        trimmed = trimmed[1..];
    }
    if (trimmed.len > 0 && trimmed[trimmed.len - 1] == ' ') {
        trimmed = trimmed[0 .. trimmed.len - 1];
    }
    if (trimmed.len == 0) {
        return null;
    }
    const dup_text = unsafe { ctx.allocator.dupe(u8, trimmed) }?;
    const entry_idx = ctx.text_entries.items.len;
    ctx.text_entries.push(TextMeasureEntry{
        box_id: box_id,
        text: dup_text,
        has_trailing_collapsible_space: false,
    })?;
    return taffy.MeasureContext{
        user_data: unsafe { @intFromPtr(ctx) },
        tag: @as(u32, @intCast(entry_idx)),
        flags: 0,
    };
}

/// Prepares dynamic text measurement context for a `BoxKind.Text` or `BoxKind.GeneratedContent`
/// leaf box instead of hardcoding a fixed single-width size into `style.size`.
pub fn td_applyTextLeafMeasurement(
    ctx: *TaffyDriverCtx,
    box_id: u32,
    node: *const BoxNode,
): taffy.MeasureContext?! {
    const raw_text = node.text_slice;
    if (raw_text.len == 0) {
        return null;
    }

    // Normalize whitespace/text-transform when computed style is available.
    let owned_norm = OwnedBytes.init(ctx.allocator);
    defer owned_norm.deinit();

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
            owned_norm.appendSlice(norm_slice)?;
            unsafe { ctx.allocator.free(norm_slice); }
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
            unsafe { ctx.allocator.free(norm_slice); }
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

    const dup_text = unsafe { ctx.allocator.dupe(u8, text_to_measure) }?;
    const entry_idx = ctx.text_entries.items.len;
    ctx.text_entries.push(TextMeasureEntry{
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
pub fn td_getNodeWritingMode(ctx: *const TaffyDriverCtx, dom_id: NodeId): stylo.WritingMode {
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

pub fn td_toTaffyWritingMode(wm: stylo.WritingMode): taffy.WritingMode {
    return switch (wm) {
        .HorizontalTb => .HorizontalTb,
        .VerticalLr => .VerticalLr,
        .VerticalRl => .VerticalRl,
    };
}

fn td_measureTaffyNode(
    known_width: f32?,
    known_height: f32?,
    avail_width: taffy.AvailableSpace,
    avail_height: taffy.AvailableSpace,
    node_id: taffy.NodeId,
    context: taffy.MeasureContext?,
): taffy.Size<f32> {
    return td_measureTaffyNodeWithBaselines(
        known_width,
        known_height,
        avail_width,
        avail_height,
        node_id,
        context,
    ).size;
}

pub fn td_measureTaffyNodeWithBaselines(
    known_width: f32?,
    known_height: f32?,
    avail_width: taffy.AvailableSpace,
    avail_height: taffy.AvailableSpace,
    node_id: taffy.NodeId,
    context: taffy.MeasureContext?,
): taffy.LeafMeasureOutput {
    * = known_height;
    * = avail_height;
    * = node_id;
    const TSize = taffy.Size;
    const TOut = taffy.LeafMeasureOutput;
    let mc = taffy.MeasureContext{};
    if (c := context) {
        mc = c;
    } else {
        return TOut{ size: TSize<f32>{ width: 0.0, height: 0.0 } };
    }
    if (mc.user_data == 0) {
        return TOut{ size: TSize<f32>{ width: 0.0, height: 0.0 } };
    }
    const ctx: *TaffyDriverCtx = unsafe { @ptrFromInt(mc.user_data) };
    const entry_idx: usize = @as(usize, mc.tag);
    if (mc.flags == 1) {
        if (entry_idx >= ctx.replaced_entries.items.len) {
            return TOut{ size: TSize<f32>{ width: 0.0, height: 0.0 } };
        }
        const rep = ctx.replaced_entries.items[entry_idx];
        if (kw := known_width) {
            if (kh := known_height) {
                return TOut{ size: TSize<f32>{ width: kw, height: kh } };
            }
            if (r := rep.aspect_ratio) {
                if (r > 0.0) {
                    return TOut{ size: TSize<f32>{ width: kw, height: kw / r } };
                }
            }
            return TOut{ size: TSize<f32>{ width: kw, height: rep.intrinsic_h } };
        }
        if (kh := known_height) {
            if (r := rep.aspect_ratio) {
                if (r > 0.0) {
                    return TOut{ size: TSize<f32>{ width: kh * r, height: kh } };
                }
            }
            return TOut{ size: TSize<f32>{ width: rep.intrinsic_w, height: kh } };
        }
        return TOut{ size: TSize<f32>{ width: rep.intrinsic_w, height: rep.intrinsic_h } };
    }
    if (mc.flags == 2) {
        if (entry_idx >= ctx.pseudo_text_entries.items.len) {
            return TOut{ size: TSize<f32>{ width: 0.0, height: 0.0 } };
        }
        const p = ctx.pseudo_text_entries.items[entry_idx];
        return TOut{
            size: TSize<f32>{ width: p.width, height: p.height },
            first_baseline_y: p.first_baseline,
            last_baseline_y: p.last_baseline,
        };
    }
    if (entry_idx >= ctx.text_entries.items.len) {
        return TOut{ size: TSize<f32>{ width: 0.0, height: 0.0 } };
    }
    const entry = ctx.text_entries.items[entry_idx];
    const box_idx: usize = @as(usize, entry.box_id);
    if (box_idx >= ctx.box_tree.nodes.items.len) {
        return TOut{ size: TSize<f32>{ width: 0.0, height: 0.0 } };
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

    // Collapsible trailing spaces (e.g. `<span>333, </span><span>Col</span>`) must be
    // preserved during Definite/MaxContent measurement so inter-span word spacing is kept,
    // but must NOT inflate MinContent width (CSS Text §4.1.2 / CSS Sizing §3).
    const is_min_content_probe = if (is_vert_text)
        (known_height == null && avail_height.kind == .MinContent)
    else
        (known_width == null && avail_width.kind == .MinContent);
    let measured = TextMeasureResult{};
    if (entry.has_trailing_collapsible_space && !is_min_content_probe) {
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
        let out = TOut{ size: TSize<f32>{ width: h, height: w } };
        if (measured.line_count > 0) {
            const fsz_v = if (node.style.parley_style.font_size > 0.0) node.style.parley_style.font_size else 16.0;
            const lh_v = if (node.style.parley_style.line_height_is_normal) fsz_v else node.style.parley_style.line_height_px;
            const line_cnt_f: f32 = if (measured.line_count > 0) @as(f32, @floatFromInt(measured.line_count)) else 1.0;
            const col_w = if (node.style.parley_style.line_height_is_normal && h > 0.0)
                (h / line_cnt_f)
            else
                @min(lh_v, if (h > 0.0) h else lh_v);
            if (box_idx < ctx.box_line_height.items.len && col_w > 0.0) {
                ctx.box_line_height.items[box_idx] = col_w;
            }
            let is_sideways = false;
            let cur_dom_v = owner_dom;
            if (cur_dom_v != NULL_NODE && @as(usize, cur_dom_v) < ctx.doc.nodes.items.len && ctx.doc.nodes.items[@as(usize, cur_dom_v)].node_type == NodeType.Text) {
                const p_v = ctx.doc.nodes.items[@as(usize, cur_dom_v)].parent;
                if (p_v != NULL_NODE) cur_dom_v = p_v;
            }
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
            const first_off: f32 = if (is_sideways) (
                if (measured.first_baseline >= 0.0 && std.math.isFinite(measured.first_baseline) && measured.first_baseline <= col_w)
                    (col_w - @round(measured.first_baseline))
                else
                    (col_w * 0.2)
            ) else (col_w * 0.5);
            const last_bl_in_line: f32 = if (measured.line_count > 1)
                (measured.last_baseline - (h - col_w))
            else
                measured.last_baseline;
            const last_off: f32 = if (is_sideways) (
                if (last_bl_in_line >= 0.0 && std.math.isFinite(last_bl_in_line) && last_bl_in_line <= col_w)
                    (col_w - @round(last_bl_in_line))
                else
                    (col_w * 0.2)
            ) else (col_w * 0.5);
            if (text_wm == .VerticalRl) {
                out.first_baseline_x = @max(0.0, h - col_w + first_off);
                out.last_baseline_x = last_off;
            } else {
                out.first_baseline_x = first_off;
                out.last_baseline_x = @max(0.0, h - col_w + last_off);
            }
        }
        return out;
    }
    let out = TOut{ size: TSize<f32>{ width: w, height: h } };
    if (measured.line_count > 0) {
        out.first_baseline_y = measured.first_baseline;
        out.last_baseline_y = measured.last_baseline;
    }
    return out;
}

/// Measures a `BoxKind.ListMarker` leaf box using `formatAndMeasureListMarker`.
pub fn td_applyListMarkerMeasurement(
    ctx: *TaffyDriverCtx,
    box_id: u32,
    node: *const BoxNode,
    style: *taffy.Style,
): taffy.MeasureContext?! {
    let marker_buf: [64]u8 = [0; 64];
    let marker_ps = node.style.parley_style;
    marker_ps.white_space = .Pre;
    if (node.owner_dom_node != NULL_NODE) {
        const gp_idx: usize = @as(usize, node.owner_dom_node);
        if (gp_idx < ctx.grid_placements.len) {
            const gp = ctx.grid_placements[gp_idx];
            marker_ps.is_monospace = gp.is_monospace;
            marker_ps.webfont = gp.webfont;
            marker_ps.wf_ascent_ratio = gp.wf_ascent_ratio;
            marker_ps.wf_descent_ratio = gp.wf_descent_ratio;
            marker_ps.wf_line_gap_ratio = gp.wf_line_gap_ratio;
        }
    }
    const measured: TextMeasureResult = if (node.text_slice.len > 0)
        measureInlineText(node.text_slice, &marker_ps, null, 0)
    else
        formatAndMeasureListMarker(
            node.style.list_marker_type,
            node.list_index,
            &marker_ps,
            marker_buf[0..64],
        );
    ctx.stats.inline_runs += 1;
    if (measured.line_count > 0) {
        ctx.box_baseline.items[@as(usize, box_id)] = measured.first_baseline;
    }
    const marker_wm = td_getNodeWritingMode(ctx, node.owner_dom_node);
    const is_vert_marker = (marker_wm == .VerticalLr || marker_wm == .VerticalRl);
    const mw = if (measured.width > 0.0) measured.width else 0.0;
    const mh = if (measured.height > 0.0) measured.height else 0.0;
    if (is_vert_marker) {
        if (style.size.width.isAuto()) {
            style.size.width = taffy.Dimension.length(mh);
        }
        if (style.size.height.isAuto()) {
            style.size.height = taffy.Dimension.length(mw);
        }
        return null;
    }
    if (style.size.width.isAuto()) {
        style.size.width = taffy.Dimension.length(mw);
    }
    if (style.size.height.isAuto()) {
        style.size.height = taffy.Dimension.length(mh);
    }
    if (measured.line_count > 0) {
        const entry_idx = ctx.pseudo_text_entries.items.len;
        ctx.pseudo_text_entries.push(PseudoTextMeasureEntry{
            width: mw,
            height: mh,
            first_baseline: measured.first_baseline,
            last_baseline: measured.last_baseline,
        })?;
        return taffy.MeasureContext{
            user_data: unsafe { @intFromPtr(ctx) },
            tag: @as(u32, @intCast(entry_idx)),
            flags: 2,
        };
    }
    return null;
}

/// Updates non-track fields of an existing Taffy node's style in place without
/// triggering `TaffyStore.cloneStyleTracks` (which frees `owned_cols`/`owned_rows`
/// before cloning `style.grid_template_*`, causing a Use-After-Free when the caller
/// obtained `new_style` via `taffy_tree.style(tid)`).
pub fn td_setStylePreservingTracks(ctx: *TaffyDriverCtx, tid: taffy.NodeId, new_style: taffy.Style)! {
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

pub fn td_setStyleWithNewTracks(ctx: *TaffyDriverCtx, tid: taffy.NodeId, new_style: taffy.Style)! {
    const idx: usize = @as(usize, tid);
    if (idx < ctx.taffy_tree.store.nodes.len && !ctx.taffy_tree.store.nodes[idx].removed) {
        ctx.taffy_tree.store.nodes[idx].style = new_style;
        ctx.taffy_tree.store.markDirty(tid);
        return;
    }
    ctx.taffy_tree.setStyle(tid, new_style)?;
}

pub struct TdCalcSizeBasis {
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

pub struct TdCsMathParser {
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

pub fn td_csParseExpr(p: *TdCsMathParser): f64? {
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

pub fn td_calcSizeHasIntrinsicBasis(raw: []const u8, depth: u8): bool {
    if (depth > 32) return false;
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

pub fn td_calcSizeNeedsAutoFitContrib(raw: []const u8, depth: u8): bool {
    if (depth > 32) return false;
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

pub fn td_evalCalcSize(raw: []const u8, b: TdCalcSizeBasis, depth: u8): f32? {
    if (depth > 32) return null;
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

pub fn td_vifcBoxNodeForLbox(ctx: *const TaffyDriverCtx, lbox_id: u32): (*const BoxNode)? {
    if (@as(usize, lbox_id) >= ctx.lbox_to_box.items.len) return null;
    const bid = ctx.lbox_to_box.items[@as(usize, lbox_id)];
    if (bid == NULL_BOX_ID || @as(usize, bid) >= ctx.box_tree.nodes.items.len) return null;
    return &ctx.box_tree.nodes.items[@as(usize, bid)];
}

pub fn td_vifcIsIbSplitAnonBox(bnode: *const BoxNode): bool {
    return bnode.is_anonymous
        && bnode.kind == .AnonymousBlock
        && (bnode.anonymous_reason == .MixedFlowInlineRun || bnode.anonymous_reason == .InlineSplitContinuation)
        && bnode.owner_dom_node != NULL_NODE;
}

pub fn td_vifcDomIsDescendantOf(doc: *const Document, dom_id: u32, anc_dom: u32): bool {
    if (dom_id == NULL_DOM_NODE || anc_dom == NULL_DOM_NODE || dom_id == anc_dom) return false;
    let cur = dom_id;
    let g: u32 = 0;
    while (cur != NULL_NODE && @as(usize, cur) < doc.nodes.items.len && g < 16) : (g += 1) {
        const p = doc.nodes.items[@as(usize, cur)].parent;
        if (p == anc_dom) return true;
        if (p == cur) break;
        cur = p;
    }
    return false;
}

pub fn td_vifcParentHasIbSplitAnonChild(
    ctx: *const TaffyDriverCtx,
    layout_tree: *const MoliLayoutTree,
    parent_lbox_id: u32,
): bool {
    if (!layout_tree.isValidBox(parent_lbox_id)) return false;
    let cid = layout_tree.boxes.items[@as(usize, parent_lbox_id)].first_child;
    let guard: u32 = 0;
    while (layout_tree.isValidBox(cid) && guard < 4096) : (guard += 1) {
        if (bnode := td_vifcBoxNodeForLbox(ctx, cid)) {
            if (td_vifcIsIbSplitAnonBox(bnode)) return true;
        }
        const next_c = layout_tree.boxes.items[@as(usize, cid)].next_sibling;
        if (next_c == cid) break;
        cid = next_c;
    }
    return false;
}

pub fn td_shiftSubtreeXY(layout_tree: *MoliLayoutTree, box_id: u32, dx: f32, dy: f32, depth: u32) {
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

pub fn td_shiftSubtreeX(layout_tree: *MoliLayoutTree, box_id: u32, dx: f32, depth: u32) {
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

/// Computes the CSS Position 3 §2.1 padding-edge containing block rectangle formed by the
/// first and last fragments of a fragmented inline box, honoring writing mode and direction.
pub fn td_computeInlineCbRect(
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

pub fn td_applyGridBaselineAlignmentScoped(ctx: *TaffyDriverCtx, target_grid_box_id: u32): bool! {
    // Delegated natively to `cap:taffy` Pass 7a-3 (`AlignContent.Baseline` / `LastBaseline`).
    * = ctx;
    * = target_grid_box_id;
    return false;
}
